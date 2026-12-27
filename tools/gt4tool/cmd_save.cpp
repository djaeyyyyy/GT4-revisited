// gt4tool save: Gran Turismo 4's saved game on a memory card (docs/formats/save.md).
//
//   gt4tool save <disc> show <card folder>          the game in a card's folder (the disc's save folder, as BASCUS-97328GAMEDATA/, inside it)
//   gt4tool save <disc> payload <card folder> <out>  the game data file's payload, unscrambled
//   gt4tool save <disc> new <out>                    a new game's payload as the program's constructors make it
//   gt4tool save <disc> card <card folder> [name]    a new game saved in a card's folder
//   gt4tool save <disc> import <card image> <card folder>          the game's folder of a .ps2 / .mcd card image into a card folder
//   gt4tool save <disc> export <card folder> <out image> [base image]  the card folder's game into a card image (another card's other saves kept)
//   gt4tool save <disc> add-cars <card folder> <car label>...      the cars put in the game's garage, as the save editor does
//                                                                  (<label>@<part type>:<category>... with those parts fitted,
//                                                                  <label>@? lists its parts)
//   gt4tool save <disc> progress <data folder> [name] [credits] [key=value...]  a new game played forward through the menus (cars
//                                                    bought, every license passed, events won, the presents given) and saved in
//                                                    <data folder>/memorycard; the keys change the plan (cars, lists, notwon,
//                                                    completion, skip, driven, licenses, presents, bspec, bspec_courses, races, option.<name>)
//   gt4tool save <disc> diff <card folder> <card folder>  two saved games field by field, then the payloads' bytes that differ

#include "base/config.h"
#include "gt4r/disc/disc.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/menu/game_progress.h"
#include "gt4r/menu/program_tables.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/menu/save_editor.h"
#include "gt4r/save/card_image.h"
#include "gt4r/save/codec.h"
#include "gt4r/save/memory_card.h"
#include "gt4r/save/save_edit.h"

#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <fstream>
#include <set>

using namespace gt4r;

namespace gt4tool {

menu::FileReader disc_reader(Disc& disc);   // cmd_menu.cpp
menu::FolderLister disc_lister(Disc& disc); // cmd_menu.cpp

namespace {

db::SpecDb open_db(Disc& disc) {
    auto read = [&disc](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = disc.volume().find(path);
        if (!e) return std::nullopt;
        return disc.volume().read(*e);
    };
    auto list = [&disc](const std::string& dir) {
        std::vector<std::string> out;
        const std::string folder = !dir.empty() && dir.back() == '/' ? dir : dir + "/";
        for (const gt3r::Volume::Entry& e : disc.volume().entries()) {
            if (e.path.compare(0, folder.size(), folder) != 0) continue;
            const size_t slash = e.path.find('/', folder.size());
            std::string name = e.path.substr(folder.size(), slash == std::string::npos ? slash : slash + 1 - folder.size());
            if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(std::move(name));
        }
        return out;
    };
    return db::SpecDb(read, list, "american");
}

bool write_file(const std::string& path, ByteSpan b) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    return bool(out);
}

// The game data file in the save's folder: it has the folder's name.
std::string game_file(const save::GameSave& card) {
    std::string folder = card.folder();
    while (!folder.empty() && folder.back() == '/') folder.pop_back();
    return card.folder() + folder.substr(folder.find_last_of('/') + 1);
}

// A car record's byte place by name (save.md "The car record").
std::string record_field(size_t o) {
    char b[64];
    if (o < 3 * menu::CarRecord::kSheet) std::snprintf(b, sizeof b, "sheet %c +0x%03zX", char('A' + o / menu::CarRecord::kSheet), o % menu::CarRecord::kSheet);
    else if (o < 0x488) std::snprintf(b, sizeof b, "wheel of tire category %zu", (o - 0x468) / 8);
    else if (o < 0x48C) std::snprintf(b, sizeof b, "sheet in use");
    else if (o < 0x498) std::snprintf(b, sizeof b, "parts owned, byte %zu", o - 0x48C);
    else {
        static const char* const names[] = {"odometer", "engine distance", "oil distance", "dirt", "body distance", "no wear"};
        std::snprintf(b, sizeof b, "%s", names[std::min<size_t>((o - 0x498) / 4, 5)]);
    }
    return b;
}

std::string option_text(const menu::OptionValue& v) {
    if (const auto* i = std::get_if<s32>(&v)) return std::to_string(*i);
    if (const auto* f = std::get_if<float>(&v)) return std::to_string(*f);
    return "\"" + std::get<std::string>(v) + "\"";
}

// Distinguish an opponent's tuned ENEMY_CARS row from another entry for the same stock car.
std::string series_entry(const menu::GameState::Series& series, size_t index, const save::Codes& codes) {
    if (index >= series.entrants.size()) return "-";
    const auto& e = series.entrants[index];
    char raw[18];
    std::snprintf(raw, sizeof raw, "%016llX", static_cast<unsigned long long>(e.code));
    return std::string(raw) + " " + codes.label(e.code) + " paint " + std::to_string(e.paint) + " points " + std::to_string(e.points);
}

// Two saved games field by field (each difference a line), then the bytes of the two game data payloads no field above names.
int save_diff(Disc& disc, const std::string& folder_a, const std::string& folder_b) {
    db::SpecDb db = open_db(disc);
    const save::Codes codes = save::database_codes(db);
    save::GameSave ca(folder_a, codes, {}, disc.info().product), cb(folder_b, codes, {}, disc.info().product);
    menu::GameState a, b;
    if (const save::Result r = ca.load(a); r != save::Result::Ok) return std::fprintf(stderr, "%s: %s\n", folder_a.c_str(), save::result_name(r)), 1;
    if (const save::Result r = cb.load(b); r != save::Result::Ok) return std::fprintf(stderr, "%s: %s\n", folder_b.c_str(), save::result_name(r)), 1;
    int n = 0;
    const auto diff = [&n](const std::string& what, const std::string& x, const std::string& y) {
        if (x != y) std::printf("%s: %s | %s\n", what.c_str(), x.c_str(), y.c_str()), ++n;
    };
    const auto num = [](long long v) { return std::to_string(v); };
    diff("name", a.username, b.username), diff("credits", num(a.money), num(b.money)), diff("today", num(a.today), num(b.today));
    diff("menu project", a.major_menu_project, b.major_menu_project);
    diff("menu page", a.major_menu_page, b.major_menu_page);
    diff("menu widget", a.major_menu_widget, b.major_menu_widget);
    diff("score", num(a.score), num(b.score)), diff("prize credits", num(a.total_prize_money), num(b.total_prize_money));
    diff("prize cars", num(a.total_prize_cars), num(b.total_prize_cars));
    diff("A-spec distance", num(a.aspec_distance), num(b.aspec_distance)), diff("B-spec distance", num(a.bspec_distance), num(b.bspec_distance));
    diff("diary days", num(long(a.diary.size())), num(long(b.diary.size())));
    const auto day = [](const menu::DayEvent& e) {
        char t[96];
        std::snprintf(t, sizeof t, "kind %u %u %u %u word %u code %016llX", e.type, e.b1, e.b2, e.b3, e.word, static_cast<unsigned long long>(e.code));
        return std::string(t);
    };
    for (size_t i = 1; i <= std::min<size_t>(32, std::max(a.diary.size(), b.diary.size())); ++i)
        diff("diary, day " + std::to_string(i) + " from the last", i <= a.diary.size() ? day(a.diary[a.diary.size() - i]) : "-",
             i <= b.diary.size() ? day(b.diary[b.diary.size() - i]) : "-");
    diff("car driven (place)", num(a.riding_car), num(b.riding_car));
    for (size_t i = 0; i < std::max(a.garage.size(), b.garage.size()); ++i) {
        const menu::GarageEntry none;
        const menu::GarageEntry& x = i < a.garage.size() ? a.garage[i] : none;
        const menu::GarageEntry& y = i < b.garage.size() ? b.garage[i] : none;
        if (!x.used && !y.used) continue;
        const std::string p = "garage " + std::to_string(i) + " (" + (x.used ? x.car : y.car) + ") ";
        diff(p + "used", num(x.used), num(y.used)), diff(p + "car", x.car, y.car), diff(p + "paint", num(x.paint), num(y.paint));
        diff(p + "power", num(x.power), num(y.power)), diff(p + "weight", num(x.weight), num(y.weight)), diff(p + "day", num(x.day), num(y.day));
        diff(p + "odometer it came with", num(x.odometer), num(y.odometer)), diff(p + "order of driving", num(x.ride_rank), num(y.ride_rank));
        diff(p + "kept bits", num((long long)x.kept_flags), num((long long)y.kept_flags));
        diff(p + "day's top byte", num(x.kept_day), num(y.kept_day)), diff(p + "rank word's bits", num((long long)x.kept_rank), num((long long)y.kept_rank));
        diff(p + "has a record", num(x.record.has_value()), num(y.record.has_value()));
        if (!x.record || !y.record) continue;
        for (size_t o = 0; o < menu::CarRecord::kSize;) {
            if (x.record->bytes[o] == y.record->bytes[o]) {
                ++o;
                continue;
            }
            const size_t w = o & ~size_t(3);
            char t[2][16];
            std::snprintf(t[0], 16, "%08X", x.record->u32at(w)), std::snprintf(t[1], 16, "%08X", y.record->u32at(w));
            char at[32];
            std::snprintf(at, sizeof at, "record +0x%03zX ", w);
            diff(p + at + record_field(w), t[0], t[1]);
            o = w + 4;
        }
    }
    for (size_t i = 0; i < a.race_units.size(); ++i) {
        char t[2][16];
        std::snprintf(t[0], 16, "%08X", a.race_units[i]), std::snprintf(t[1], 16, "%08X", b.race_units[i]);
        diff("race unit " + std::to_string(i), t[0], t[1]);
    }
    // A ranking's code includes the wall clock. Report it separately from the result, even if
    // the two drives earned the same medal on the same day with the same car and time.
    const auto& x = a.license_record;
    const auto& y = b.license_record;
    diff("license record size", num(x.size()), num(y.size()));
    for (size_t i = 0; i < std::min(x.size(), y.size()) / menu::kLicenseUnit; ++i) {
        for (size_t j = 0; j < 10; ++j) {
            const size_t at = i * menu::kLicenseUnit + j * 0x2C;
            if (std::equal(x.begin() + at, x.begin() + at + 0x2C, y.begin() + at)) continue;
            const std::string p = "license unit " + num(i) + " rank " + num(j + 1) + " ";
            diff(p + "time (ms)", num(rd32(x, at)), num(rd32(y, at)));
            diff(p + "date", num(rd32(x, at + 4)), num(rd32(y, at + 4)));
            diff(p + "result", num(x[at + 8]), num(y[at + 8]));
            if (!std::equal(x.begin() + at + 9, x.begin() + at + 41, y.begin() + at + 9))
                std::printf("%spass code differs\n", p.c_str()), ++n;
        }
    }
    for (size_t i = 0; i < a.presents.size(); ++i) diff("presents word " + std::to_string(i), num(a.presents[i]), num(b.presents[i]));
    for (size_t i = 0; i < a.used_sold.size(); ++i) diff("used cars sold word " + std::to_string(i), num(a.used_sold[i]), num(b.used_sold[i]));
    diff("used cars' week", num(a.used_week), num(b.used_week));
    const auto list = [](const auto& c) {
        std::string s;
        for (const std::string& x : c) s += (s.empty() ? "" : " ") + x;
        return s;
    };
    diff("Arcade cars", num(long(a.available_cars.size())), num(long(b.available_cars.size())));
    for (const std::string& c : a.available_cars) if (!b.available_cars.count(c)) diff("Arcade car", c, "-");
    for (const std::string& c : b.available_cars) if (!a.available_cars.count(c)) diff("Arcade car", "-", c);
    diff("Arcade courses", list(a.available_courses), list(b.available_courses)), diff("all in Arcade", num(a.all_available), num(b.all_available));
    diff("favorite cars", list(a.favorite_cars), list(b.favorite_cars)), diff("favorite courses", list(a.favorite_courses), list(b.favorite_courses));
    diff("championship left", a.suspended_racecode, b.suspended_racecode);
    diff("championship races run", num(a.series.races_run), num(b.series.races_run));
    diff("championship race count", num(a.series.race_count), num(b.series.race_count));
    for (size_t i = 0; i < std::max(a.series.entrants.size(), b.series.entrants.size()); ++i)
        diff("championship entry " + num(i), series_entry(a.series, i, codes), series_entry(b.series, i, codes));
    std::set<std::string> names;
    for (const auto& [k, v] : a.options) names.insert(k);
    for (const auto& [k, v] : b.options) names.insert(k);
    for (const std::string& k : names) {
        const auto x = a.options.find(k), y = b.options.find(k);
        diff("option " + k, x == a.options.end() ? "-" : option_text(x->second), y == b.options.end() ? "-" : option_text(y->second));
    }
    // The payloads' bytes, in the release's layout: ranges that differ (the fields above included).
    std::ifstream ia(game_file(ca), std::ios::binary), ib(game_file(cb), std::ios::binary);
    const Bytes fa((std::istreambuf_iterator<char>(ia)), {}), fb((std::istreambuf_iterator<char>(ib)), {});
    const std::optional<Bytes> pa = save::unscramble(fa, 0), pb = save::unscramble(fb, 0);
    if (pa && pb) {
        size_t ranges = 0;
        for (size_t o = 0x10; o < std::min(pa->size(), pb->size());) {
            if ((*pa)[o] == (*pb)[o]) {
                ++o;
                continue;
            }
            size_t e = o;
            while (e < pa->size() && e < pb->size() && e < o + 64 && (*pa)[e] != (*pb)[e]) ++e;
            if (ranges++ < 200) {
                std::printf("payload 0x%05zX .. 0x%05zX differs:", o, e);
                for (size_t i = o; i < e; ++i) std::printf(" %02X", (*pa)[i]);
                std::printf(" /");
                for (size_t i = o; i < e; ++i) std::printf(" %02X", (*pb)[i]);
                std::printf("\n");
            }
            o = e;
        }
        if (pa->size() != pb->size()) {
            diff("payload size", num(pa->size()), num(pb->size()));
            ++ranges;
        }
        std::printf("payload: %zu ranges differ\n", ranges);
    }
    std::printf("%d differences\n", n);
    return 0;
}

} // namespace

int cmd_save(Disc& disc, const std::vector<std::string>& a) {
    const std::string what = a[0];
    if (what == "new" && a.size() >= 2) {
        db::SpecDb db = open_db(disc);
        const menu::GameState fresh;
        const Bytes payload = save::write_release(fresh, save::database_codes(db), save::layout_of_product(disc.info().product));
        return write_file(a[1], payload) ? 0 : 1;
    }
    if (what == "card" && a.size() >= 2) {
        db::SpecDb db = open_db(disc);
        auto read = [&disc](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = disc.volume().find(path);
            if (!e) return std::nullopt;
            return disc.volume().read(*e);
        };
        save::GameSave card(a[1], save::database_codes(db), read, disc.info().product);
        menu::GameState s;
        s.username = a.size() >= 3 ? a[2] : "Player", s.money = 10000;
        const save::Result r = card.save_new(s, "Game Data");
        std::printf("%s: %s\n", card.folder().c_str(), save::result_name(r));
        return r == save::Result::Ok ? 0 : 1;
    }
    if (what == "progress" && a.size() >= 2) {
        menu::Runtime::Config config;
        config.list = disc_lister(disc);
        config.program = [&disc] { return disc.read_program(); };
        const std::vector<std::string> languages = menu::project_languages(config.list, "boot");
        if (!languages.empty()) config.language = languages[0];
        config.data_dir = a[1];
        config.console_card = true;
        config.region = disc.info().region, config.product = disc.info().product;
        menu::Runtime rt(disc_reader(disc), config);
        rt.console_wide_mode = true; // Run the console's menus to prepare the card.
        menu::ProgressPlan plan = menu::default_progress_plan(rt);
        // [name] [credits], then the plan's other fields as key=value (lists by commas): cars=<label[:paint]>,..
        // lists=<event list>,.. notwon=<event>,.. completion=<per mille> skip=<event list>,.. driven=<label>
        // licenses=<category>,.. presents=0|1 bspec=<percent> bspec_courses=<percent>
        // races=<event>:<race from 1>[:<place from 1>],..
        // option.<name>=<text> (a whole number is kept as one).
        const auto split = [](const std::string& v) {
            std::vector<std::string> out;
            for (size_t at = 0; at <= v.size() && !v.empty();) {
                const size_t comma = std::min(v.find(',', at), v.size());
                if (comma > at) out.push_back(v.substr(at, comma - at));
                at = comma + 1;
            }
            return out;
        };
        size_t positional = 0;
        for (size_t i = 2; i < a.size(); ++i) {
            const size_t eq = a[i].find('=');
            if (eq == std::string::npos) {
                if (positional++ == 0) plan.name = a[i];
                else plan.credits = std::atoll(a[i].c_str());
                continue;
            }
            const std::string key = a[i].substr(0, eq), value = a[i].substr(eq + 1);
            if (key == "cars") {
                plan.cars.clear();
                for (const std::string& c : split(value)) {
                    const size_t colon = c.find(':');
                    plan.cars.emplace_back(c.substr(0, colon), colon == std::string::npos ? 0 : std::atoi(c.c_str() + colon + 1));
                }
            } else if (key == "lists") plan.event_lists = split(value);
            else if (key == "notwon") plan.events_not_won = split(value);
            else if (key == "completion") plan.completion_permille = std::atoi(value.c_str());
            else if (key == "skip") plan.fill_lists_skipped = split(value);
            else if (key == "driven") plan.driven = value;
            else if (key == "licenses") plan.licenses = split(value);
            else if (key == "presents") plan.presents = value != "0";
            else if (key == "bspec") plan.bspec_percent = std::atoi(value.c_str());
            else if (key == "bspec_courses") plan.bspec_courses_percent = std::atoi(value.c_str());
            else if (key == "races")
                for (const std::string& one : split(value)) { // <event>:<race from 1>[:<place from 1>]
                    std::vector<std::string> f;
                    for (size_t at = 0;;) {
                        const size_t colon = one.find(':', at);
                        f.push_back(one.substr(at, colon == std::string::npos ? std::string::npos : colon - at));
                        if (colon == std::string::npos) break;
                        at = colon + 1;
                    }
                    menu::ProgressPlan::RaceRun run;
                    run.event = f[0];
                    run.race = f.size() > 1 ? std::atoi(f[1].c_str()) - 1 : 0;
                    run.place = f.size() > 2 ? std::atoi(f[2].c_str()) - 1 : 0;
                    plan.races.push_back(run);
                }
            else if (key.rfind("option.", 0) == 0) {
                char* end = nullptr;
                const long n = std::strtol(value.c_str(), &end, 10);
                if (!value.empty() && end && *end == 0) plan.options[key.substr(7)] = s32(n);
                else plan.options[key.substr(7)] = value;
            } else {
                std::fprintf(stderr, "error: unknown plan key %s\n", key.c_str());
                return 1;
            }
        }
        const menu::ProgressReport r = menu::play_progress(rt, plan);
        for (const std::string& line : r.steps) std::printf("%s\n", line.c_str());
        if (!r.ok) std::fprintf(stderr, "error: %s\n", r.error.c_str());
        return r.ok ? 0 : 1;
    }
    if (what == "add-cars" && a.size() >= 3) { // (each in its first paint; the last one is the car driven)
        db::SpecDb db = open_db(disc);
        std::string why;
        const std::string product = disc.info().product;
        const auto place = save::edit_place(a[1], product, &why);
        std::optional<save::SaveDocument> doc = place ? save::SaveDocument::open(*place, save::database_codes(db), product, &why) : std::nullopt;
        if (!doc) {
            std::fprintf(stderr, "error: %s\n", why.c_str());
            return 1;
        }
        menu::Runtime::Config config;
        config.list = disc_lister(disc);
        config.program = [&disc] { return disc.read_program(); };
        config.region = disc.info().region, config.product = product;
        menu::SaveEditor editor(disc_reader(disc), config);
        editor.start(doc->state);
        for (size_t i = 2; i < a.size(); ++i) {
            // "<label>@<type>:<category>@...": with those parts fitted ("<label>@?": its parts listed)
            const std::vector<std::string_view> pieces = gt3r::split(a[i], '@');
            const std::string label(pieces[0]);
            const int slot = editor.add_car(label, 0);
            std::printf("%s: %s\n", label.c_str(), slot < 0 ? "not added" : ("place " + std::to_string(slot)).c_str());
            if (slot < 0) continue;
            editor.set_active(slot);
            for (size_t k = 1; k < pieces.size(); ++k) {
                if (pieces[k] == "?") {
                    for (const menu::SaveEditor::PartKind& kind : editor.parts(slot)) {
                        std::printf("  part %d %s:", kind.type, kind.name.c_str());
                        for (const menu::SaveEditor::PartOption& o : kind.options) std::printf(" %d=%s%s", o.category, o.name.c_str(), o.fitted ? "*" : "");
                        std::printf("\n");
                    }
                    continue;
                }
                int type = 0, category = 0;
                if (std::sscanf(std::string(pieces[k]).c_str(), "%d:%d", &type, &category) == 2) editor.fit_part(slot, type, category);
            }
        }
        doc->state = editor.state();
        const save::SaveDocument::Written w = doc->write("");
        if (!w.ok) std::fprintf(stderr, "error: %s\n", w.message.c_str());
        return w.ok ? 0 : 1;
    }
    if (what == "import" && a.size() >= 3) {
        std::ifstream in(a[1], std::ios::binary);
        const Bytes image((std::istreambuf_iterator<char>(in)), {});
        const save::CardImageResult r = save::import_card(image, a[2], disc.info().product);
        for (const std::string& f : r.folders) std::printf("on the card: %s\n", f.c_str());
        std::printf("%s\n", r.message.c_str());
        return r.ok ? 0 : 1;
    }
    if (what == "export" && a.size() >= 3) {
        std::optional<Bytes> base;
        if (a.size() >= 4) {
            std::ifstream in(a[3], std::ios::binary);
            base = Bytes((std::istreambuf_iterator<char>(in)), {});
        }
        std::string why;
        const Bytes image = base ? save::export_card(a[1], ByteSpan(*base), &why, disc.info().product) : save::export_card(a[1], std::nullopt, &why, disc.info().product);
        if (image.empty()) {
            std::fprintf(stderr, "error: %s\n", why.c_str());
            return 1;
        }
        std::printf("%s: %zu bytes\n", a[2].c_str(), image.size());
        return write_file(a[2], image) ? 0 : 1;
    }
    if ((what == "show" || what == "payload") && a.size() >= 2) {
        db::SpecDb db = open_db(disc);
        save::GameSave card(a[1], save::database_codes(db), {}, disc.info().product);
        if (what == "payload") {
            std::ifstream in(game_file(card), std::ios::binary);
            const Bytes file((std::istreambuf_iterator<char>(in)), {});
            const std::optional<Bytes> p = save::unscramble(file, 0);
            if (!p) {
                std::fprintf(stderr, "error: the game data file does not decode\n");
                return 1;
            }
            return a.size() >= 3 && write_file(a[2], *p) ? 0 : 1;
        }
        menu::GameState s;
        const save::Result r = card.load(s);
        std::printf("load: %s\n", save::result_name(r));
        if (r != save::Result::Ok) return 1;
        std::printf("player %s, credits %lld, day %u (game day %u), %zu diary days\n", s.username.c_str(), static_cast<long long>(s.money), s.today,
                    s.today - menu::GameState::kFirstDay, s.diary.size());
        if (s.suspended) {
            const auto codes = save::database_codes(db);
            std::printf("championship %s, completed %d of %d\n", s.series.label.c_str(), s.series.races_run, s.series.race_count);
            for (size_t i = 0; i < s.series.entrants.size(); ++i)
                std::printf("  entry %zu %s\n", i, series_entry(s.series, i, codes).c_str());
        }
        std::printf("garage: %d cars, driving place %d, key %08X, serial %u\n", s.garage_count(), s.riding_car, s.garage_key, s.garage_serial);
        for (size_t i = 0; i < s.garage.size(); ++i) {
            const menu::GarageEntry& e = s.garage[i];
            if (!e.used) continue;
            std::printf("  %4zu %-32s paint %2d  %6.1f PS %5u kg  %8.1f km  rank %d%s\n", i, e.car.c_str(), e.paint, e.power / 100.0, e.weight,
                        (e.record ? e.record->odometer() : e.odometer) / 1000.0, e.ride_rank, e.record ? "  (record)" : "");
        }
        // The game written again from the state: the same payload when every block is understood or kept.
        {
            std::ifstream in(game_file(card), std::ios::binary);
            const Bytes file((std::istreambuf_iterator<char>(in)), {});
            const std::optional<Bytes> p = save::unscramble(file, 0);
            menu::GameState t = s;
            const size_t at = 0x135F8 + (save::layout_of_product(disc.info().product) == save::Layout::OnlineTest ? save::kTestGarageShift : 0);
            t.garage_serial = p && p->size() >= at + 4 ? u32((*p)[at] | (*p)[at + 1] << 8 | (*p)[at + 2] << 16 | (*p)[at + 3] << 24) : 0;
            const Bytes again = card.payload(t);
            std::printf("written again: %s\n", p && again.size() <= p->size() && std::equal(again.begin(), again.end(), p->begin()) ? "the same bytes" : "different");
        }
        std::printf("available: %zu cars, %zu courses%s; favorites %zu cars, %zu courses\n", s.available_cars.size(), s.available_courses.size(),
                    s.all_available ? " (all)" : "", s.favorite_cars.size(), s.favorite_courses.size());
        return 0;
    }
    if (what == "diff" && a.size() >= 3) return save_diff(disc, a[1], a[2]);
    std::fprintf(stderr, "usage: gt4tool save <disc> show <card folder> | payload <card folder> <out> | new <out> | card <card folder> [name] | import <card image> <card folder> | export <card folder> <out image> [base image] | add-cars <card folder> <car label>... | progress <data folder> [name] [credits] [key=value...] | diff <card folder> <card folder>\n");
    return 2;
}

} // namespace gt4tool
