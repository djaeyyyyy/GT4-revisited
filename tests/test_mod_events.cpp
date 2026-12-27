// Mod events (formats/db/mod_events.h, menu/mod_event_lists.cpp): a file in GT3 Revisited's format read into this game's
// RACE rows, halls and records.

#include "menu_run_flow.h"

#include "base/file.h"
#include "formats/png_reader.h"
#include "formats/png_writer.h"
#include "base/game_random.h"
#include "game/data/mod_events.h"
#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/db/mod_events.h"
#include "vfs/mod_archive.h"
#include "gt4r/formats/db/race_events.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/game_progress.h"
#include "gt4r/menu/prize_roulette.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/sim/ai/grid.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>

using script::Value;

namespace {

// A Flow whose mods list names one event file with `text`.
struct ModEventFlow {
    std::filesystem::path dir;
    std::unique_ptr<Flow> f;
    bool keep = false; // the folder left for the next flow
    // `extra`: more lines of the mods' list (another mod's files).
    ModEventFlow(Disc& disc, const std::string& name, const std::string& text, bool fresh = true, const std::string& extra = {}) {
        dir = std::filesystem::temp_directory_path() / ("gt4r_test_mod_event_" + name);
        if (fresh) std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir / "m" / "events");
        const std::filesystem::path ini = dir / "m" / "events" / (name + ".ini");
        std::ofstream(ini) << text;
        const std::string list = extra + "m\t" + ini.string() + "\n";
        Disc* d = &disc;
        f = std::make_unique<Flow>(disc, "US", (dir / "data").string(), true, std::string(), std::string(),
                                   [d, list](const std::string& path) -> std::optional<Bytes> {
                                       if (path == "mods/.cars") return Bytes(list.begin(), list.end());
                                       const gt3r::Volume::Entry* e = d->volume().find(path);
                                       return e ? std::optional<Bytes>(d->volume().read(*e)) : std::nullopt;
                                   });
    }
    ~ModEventFlow() {
        f.reset();
        std::error_code ec;
        if (!keep) std::filesystem::remove_all(dir, ec);
    }
    ByteSpan row(const std::string& label) {
        const std::shared_ptr<menu::GameNatives> n = menu::natives_of(*f->rt);
        return n ? n->db().row("RACE", label) : ByteSpan();
    }
    bool won(const std::string& code) {
        script::Vm& vm = f->rt->vm();
        const Value a[1] = {Value::string(code)};
        return vm.call(vm.lookup("GTmodeProject::wonRace"), a).truthy();
    }
};

menu::RaceResult first_place(const std::string& race, menu::RaceResult::Kind kind) {
    menu::RaceResult r;
    r.kind = kind, r.race = race, r.finished = true, r.place = 0, r.time_ms = 60'000, r.distance_m = 2'000, r.score = 20;
    for (int i = 0; i < 6; ++i) {
        menu::RaceResult::Finisher c;
        c.entry = i, c.car = "civic_sir2_92", c.time_ms = 60'000 + u32(i) * 1'000, c.finished = true;
        r.order.push_back(c);
    }
    return r;
}

} // namespace

// The league a GT3 Revisited file names, as this game's halls.
TEST(mod_event_halls) {
    CHECK(db::mod_event_hall("r/beginner/beginner") == db::ModEventHall::Beginner);
    CHECK(db::mod_event_hall("r/amateur/amateur") == db::ModEventHall::Beginner);
    CHECK(db::mod_event_hall("") == db::ModEventHall::Beginner);
    CHECK(db::mod_event_hall("r/pro/pro") == db::ModEventHall::Professional);
    CHECK(db::mod_event_hall("professional") == db::ModEventHall::Professional);
    CHECK(db::mod_event_hall("Extreme") == db::ModEventHall::Extreme);
}

TEST(disc_mod_event_destinations) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    struct Destination { std::string league, list, prefix; };
    const std::vector<Destination> destinations{
             {"japanese", "JapaneseRaceEvents", "jp"}, {"american", "AmericanRaceEvents", "us"},
             {"european", "EuropeanRaceEvents", "eu"}, {"endurance", "EnduranceEvents", "en"},
             {"rally", "RallyEvents", "rh"}, {"dealer:nissan", "nissanEvents", "jp"}, {"dealer:ford", "fordEvents", "jp"}};
    auto enter = [&](const Destination& dest, bool championship) {
        ModEventFlow m(*disc, "cup", "[event]\ntitle = Cup\nleague = " + dest.league +
                       "\nchampionship = " + (championship ? "yes" : "no") + "\n[field]\nopponents = civic_sir2_92\n"
                       "[race1]\ncourse = tsukuba\nlaps = 1\n[race2]\ncourse = mini\nlaps = 1\n");
        CHECK(m.f->gt_mode_with_a_car());
        auto& vm = m.f->rt->vm();
        const std::string stem = dest.prefix + "_x_m_cup";
        const std::string base = stem + (championship ? "_02" : "_00");
        const Value code[] = {Value::string(base + "00")};
        const Value title[] = {Value::string(dest.list)};
        const Value page = vm.lookup("GTmodeProject::EventData::" + dest.list);
        const Value all = vm.lookup("GTmodeProject::EventData::AllEvents");
        CHECK(page.items() && page.items()->size() >= 2 && all.items());
        if (!page.items() || page.items()->size() < 2 || !all.items()) return;
        const auto key = vm.call(vm.lookup("GTmodeProject::getEventTitle"), title).to_string();
        CHECK(key == page.items()->front().to_string());
        CHECK(vm.attribute(page.items()->back(), "race_code").to_string() == code[0].to_string());
        size_t copies = 0;
        for (const Value& list : *all.items())
            if (list.items())
                for (size_t j = 1; j < list.items()->size(); ++j)
                    if (vm.attribute((*list.items())[j], "race_code").to_string() == code[0].to_string()) ++copies;
        CHECK(copies == 1);
        CHECK(vm.call(vm.lookup("GTmodeProject::isChampionship"), code).truthy() == championship);
        CHECK(!m.row(base + "01").empty() && !m.row(base + "02").empty());
        const auto& events = menu::natives_of(*m.f->rt)->db().db->mod_events();
        const auto flyer = events.picture("piece/event_flyer/ts_" + stem + ".img");
        CHECK(flyer && disc->volume().find(flyer->disc));
        // The stand-in flyer is the base race's own (the Sunday Cup's for the halls that copy it), never another series'.
        CHECK(flyer && flyer->disc != "piece/event_flyer/ts_jp_nissan_gtr.img");
        if (flyer) std::printf("    stand-in flyer %s\n", flyer->disc.c_str());
        Flow& f = *m.f;
        if (dest.league == "endurance" || dest.league == "rally") {
            // Its base is the disc's first race of the hall run by laps (no time limit): its drivers' pace, no time limit.
            const std::string prefix = dest.prefix + "_";
            db::SpecDb& sdb = *menu::natives_of(*m.f->rt)->db().db;
            const db::Labels* labels = sdb.labels("RACE");
            const db::Table* table = sdb.table("RACE");
            std::optional<u32> first;
            for (const auto& [label, id] : labels->entries) {
                const ByteSpan r = table->row(id);
                if (label.rfind(prefix, 0) == 0 && r.size() > 0x63 && (r[0x18] | r[0x19] << 8) == 0 && r[0x43] > 0 && (!first || id < *first))
                    first = id;
            }
            const ByteSpan made = m.row(base + "01");
            CHECK(first && made.size() > 0x63 && (made[0x18] | made[0x19] << 8) == 0);
            if (first && made.size() > 0x63) {
                const ByteSpan from = table->row(*first);
                CHECK(std::equal(from.begin() + 0x57, from.begin() + 0x63, made.begin() + 0x57));
                const std::string* name = labels->label(*first);
                std::printf("    %s base %s\n", dest.league.c_str(), name ? name->c_str() : "?");
                // Its flyer: the base race's series' (rh_assisi_e_0001: ts_rh_assisi_e.img).
                CHECK(name && flyer && flyer->disc == "piece/event_flyer/ts_" + name->substr(0, name->rfind('_')) + ".img");
            }
            if (dest.league == "endurance") {
                f.rt->game().race_units.fill(2); // first place in the disc events: unlock Endurance
                CHECK(menu::completion_permille(*f.rt) >= 250);
            }
        }
        if (dest.league.starts_with("dealer:")) {
            f.map_focus(dest.league == "dealer:ford" ? "DealerUSA" : "DealerJapan");
            f.press({menu::Key::Accept});
            CHECK(f.focus_on(dest.league.substr(7)));
            f.press({menu::Key::Accept});
            CHECK(f.page() == "DealerRoot" && f.focus_on("Event"));
        } else {
            f.map_focus(key == "EnduranceHall" ? "Endurance" : key == "RallyHall" ? "Rally" : key);
        }
        f.press({menu::Key::Accept});
        CHECK(f.page() == "EventHallRoot");
        if (f.page() == "EventHallRoot") {
            for (size_t j = 2; j < page.items()->size(); ++j) f.press({menu::Key::Down});
            f.press({menu::Key::Accept});
            CHECK(f.page() == "EventInfoDialog" && f.text_of("label") == "Cup");
        }
        std::printf("  %s -> %s (%s): %s, AllEvents x%zu, %s [%s]\n", dest.league.c_str(), dest.list.c_str(), key.c_str(),
                    stem.c_str(), copies, f.page().c_str(), f.text_of("label").c_str());
        for (int i = 0; i < 6 && !f.rt->race_request(); ++i) f.press({menu::Key::Accept});
        const auto request = f.rt->race_request();
        std::printf("    %s: %s\n", request ? request->sequence.c_str() : f.page().c_str(),
                    request ? request->race.c_str() : f.text_of("message").c_str());
        CHECK(request && request->sequence == (championship ? "championship" : "solo_event") &&
              request->race == base + (championship ? "00" : "01"));
        CHECK(f.clean());
    };
    for (const Destination& dest : destinations) {
        enter(dest, true);
        enter(dest, false);
    }
}

// The tire rule's three states this game reads apart (the format's keys are GT3 Revisited's, tested there): no key, the
// course's (-1); `any` (0); a rule. Each is written back as it was read, a limit cleared in the creator stays cleared, and a
// value the reader does not take is warned about once.
TEST(mod_event_limits_keys) {
    std::string error;
    const std::optional<gt3r::data::ModEventDef> none = gt3r::data::parse_mod_event("[event]\ntitle = T\n[race1]\ncourse = tsukuba\n", "t", &error);
    const std::optional<gt3r::data::ModEventDef> any = gt3r::data::parse_mod_event("[event]\ntitle = T\n[entry]\ntires = any\n[race1]\ncourse = tsukuba\n", "t", &error);
    const std::optional<gt3r::data::ModEventDef> snow = gt3r::data::parse_mod_event("[event]\ntitle = T\n[entry]\ntires = snow\n[race1]\ncourse = tsukuba\n", "t", &error);
    CHECK(none && none->limits.tires == -1 && any && any->limits.tires == 0 && snow && snow->limits.tires == 4);
    for (const auto* d : {&none, &any, &snow})
        if (*d) {
            const std::optional<gt3r::data::ModEventDef> back = gt3r::data::parse_mod_event(gt3r::data::format_mod_event(**d), "t", &error);
            CHECK(back && back->limits.tires == (*d)->limits.tires);
        }
    // Cleared (the creator's "Any car"): no limit comes back on save.
    if (snow) {
        gt3r::data::ModEventDef d = *snow;
        d.limits.min_power = 300, d.limits.time_limits = {60};
        const std::optional<gt3r::data::ModEventDef> set = gt3r::data::parse_mod_event(gt3r::data::format_mod_event(d), "t", &error);
        CHECK(set && set->limits.min_power == 300 && set->limits.time_limit(0) == 60);
        if (set) {
            d = *set;
            const std::vector<int> times = d.limits.time_limits;
            d.limits = {}, d.limits.time_limits = times;
            const std::string text = gt3r::data::format_mod_event(d);
            const std::optional<gt3r::data::ModEventDef> cleared = gt3r::data::parse_mod_event(text, "t", &error);
            CHECK(text.find("tires") == std::string::npos && text.find("min_power") == std::string::npos);
            CHECK(cleared && cleared->limits.tires == -1 && !cleared->limits.any_entry() && cleared->limits.time_limit(0) == 60);
        }
    }
    // A tire rule it does not take: the course's, with one warning.
    std::vector<std::string> warnings;
    const std::optional<gt3r::data::ModEventDef> bad =
        gt3r::data::parse_mod_event("[event]\ntitle = T\n[entry]\ntires = racing\n[race1]\ncourse = tsukuba\n", "t", &error, &warnings);
    CHECK(bad && bad->limits.tires == -1 && warnings.size() == 1);
}

// The entry limits and the time limit in the race's row, as the disc's own rows hold them; the event page refuses a car outside
// a limit (the game's own check, `getViolatedRegulatoin`) and takes one inside them all.
TEST(disc_mod_event_entry_limits_and_time_limit) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const std::string races = "[field]\nopponents = civic_sir2_92\n[race1]\ncourse = tsukuba\nlaps = 2\n";
    {
        ModEventFlow m(*disc, "lim", "[event]\ntitle = Lim\n[entry]\ntires = snow\nyears = 1970-1979\nmin_power = 500\nmax_weight = 1000\n"
                                     "max_length = 3400\ncountry = uk\n" + races + "[race2]\ncourse = mini\ntime_limit = 240\n");
        CHECK(m.f->gt_mode_with_a_car());
        const ByteSpan r1 = m.row("am_x_m_lim_0001"), r2 = m.row("am_x_m_lim_0002");
        CHECK(r1.size() > 0x96 && r2.size() > 0x96);
        if (r1.size() > 0x96 && r2.size() > 0x96) {
            CHECK(r1[0x4A] == 4 && (r1[0x38] | r1[0x39] << 8) == 1970 && (r1[0x3A] | r1[0x3B] << 8) == 1979);
            CHECK(r1[0x92] == 50 && r1[0x94] == 100 && r1[0x95] == 34 && r1[0x96] == 3);
            CHECK(r1[0x43] == 2 && (r1[0x18] | r1[0x19] << 8) == 0);
            CHECK(r2[0x43] == 0 && (r2[0x18] | r2[0x19] << 8) == 240); // (as en_nur4h_0001: 240 minutes, no laps)
        }
    }
    // Without a tires key each race asks for its course's tires, as the disc's rally races do: dirt tires on a dirt course
    // (COURSE +0x10 2), snow tires on snow (3), none on tarmac; `tires = any` none anywhere.
    for (const char* tires : {"", "tires = any\n"}) {
        ModEventFlow m(*disc, "surf", std::string("[event]\ntitle = Surf\n[entry]\n") + tires + "[field]\nopponents = civic_sir2_92\n"
                                      "[race1]\ncourse = grandcanyon\n[race2]\ncourse = icerace\n[race3]\ncourse = tsukuba\n");
        CHECK(m.f->gt_mode_with_a_car());
        const ByteSpan a = m.row("am_x_m_surf_0001"), b = m.row("am_x_m_surf_0002"), c = m.row("am_x_m_surf_0003");
        CHECK(a.size() > 0x4A && b.size() > 0x4A && c.size() > 0x4A);
        if (a.size() > 0x4A && b.size() > 0x4A && c.size() > 0x4A) {
            std::printf("  %s: dirt %d, snow %d, tarmac %d\n", *tires ? "tires = any" : "no tires key", a[0x4A], b[0x4A], c[0x4A]);
            CHECK(*tires ? a[0x4A] == 0 && b[0x4A] == 0 : a[0x4A] == 3 && b[0x4A] == 4);
            CHECK(c[0x4A] == 0);
        }
    }
    // The car of gt_mode_with_a_car (an Alfa Romeo as sold: Italian, on its standard tires) at a Beginner Hall event with one limit.
    auto enters = [&](const std::string& name, const std::string& entry) {
        ModEventFlow m(*disc, name, "[event]\ntitle = Lim\n[entry]\n" + entry + "\n" + races);
        if (!m.f->gt_mode_with_a_car()) return std::string("no car");
        Flow& f = *m.f;
        f.map_focus("BeginnerHall");
        f.press({menu::Key::Accept});
        const Value page = f.rt->vm().lookup("GTmodeProject::EventData::BeginnerHallEvents");
        if (f.page() != "EventHallRoot" || !page.items()) return "hall: " + f.page();
        for (size_t j = 2; j < page.items()->size(); ++j) f.press({menu::Key::Down});
        f.press({menu::Key::Accept});
        if (f.page() != "EventInfoDialog") return "event: " + f.page();
        for (int i = 0; i < 6 && !f.rt->race_request(); ++i) f.press({menu::Key::Accept});
        const auto request = f.rt->race_request();
        const std::string out = request ? std::string("entered") : "refused (" + f.page() + ")";
        std::string shown = entry;
        for (size_t at; (at = shown.find('\n')) != std::string::npos;) shown.replace(at, 1, ", ");
        std::printf("  %s: %s\n", shown.c_str(), out.c_str());
        return out;
    };
    CHECK(enters("lim_ok", "tires = sports\nyears = 1950-2010\nmin_power = 50\nmax_weight = 2500\nmax_length = 6000\ncountry = italy") == "entered");
    for (const char* entry : {"tires = snow", "tires = dirt", "years = -1950", "min_power = 1000", "max_weight = 500", "max_length = 3000", "country = japan"})
        CHECK(enters("lim_no", entry).rfind("refused", 0) == 0);
}

// The entry rules in this game's numbering (getNeedDrivetrain 1 FR, 2 FF; no R license), the league's hall, and a single
// race's win kept (wonRace), as a championship's are.
TEST(disc_mod_event_rules_and_single_race_record) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    ModEventFlow m(*disc, "ff_cup",
                   "[event]\ntitle = FF Cup\nleague = r/pro/pro\nprizes = 1000, 500\n"
                   "[entry]\nlicense = r\ndrivetrain = ff\naspiration = turbo\n"
                   "[field]\nopponents = civic_sir2_92\n"
                   "[race1]\ncourse = tsukuba\nlaps = 1\n[race2]\ncourse = mini\nlaps = 1\n");
    CHECK(m.f->gt_mode_with_a_car());
    const std::string race1 = "pr_x_m_ff_cup_0001";
    const ByteSpan r = m.row(race1);
    CHECK(r.size() > 0x49);
    if (r.size() > 0x49) {
        std::printf("  %s: license %d drivetrain %d aspiration %d\n", race1.c_str(), r[0x45], r[0x46], r[0x48]);
        CHECK(r[0x45] == 5 && r[0x46] == 2 && r[0x48] == 2);
    }
    // Listed in the Professional Hall.
    script::Vm& vm = m.f->rt->vm();
    bool listed = false;
    if (const std::vector<Value>* items = vm.lookup("GTmodeProject::EventData::ProfessionalHallEvents").items())
        for (size_t i = 1; i < items->size(); ++i)
            listed = listed || vm.attribute((*items)[i], "race_code").to_string() == "pr_x_m_ff_cup_0000";
    CHECK(listed);
    // Each race won: its record (the script's race_record unit) says first place; both won, the event is won (wonRace).
    menu::GameState& g = m.f->rt->game();
    const Value record = vm.attribute(vm.lookup("game"), "race_record");
    auto result = [&](const std::string& code) {
        const Value a[1] = {Value::string(code)};
        const Value unit = vm.call(vm.attribute(record, "getUnit"), a);
        return unit.is_nil() ? std::string("nil") : vm.attribute(unit, "result").to_string();
    };
    CHECK(result(race1) == "NONE" && !m.won("pr_x_m_ff_cup_0000"));
    for (const char* race : {"pr_x_m_ff_cup_0001", "pr_x_m_ff_cup_0002"}) {
        g.race_session = {}, g.race_session.sequence = "solo_event", g.race_session.best_place = 99;
        m.f->rt->race_finished(first_place(race, menu::RaceResult::Kind::Event));
        std::printf("  %s: result %s\n", race, result(race).c_str());
        CHECK(result(race) == "1");
    }
    CHECK(m.won("pr_x_m_ff_cup_0000"));
    CHECK(m.f->clean());
}

// A mod event counts for nothing of the game's progress: a game played forward has the same completion with one in the
// Beginner Hall, won or not, and the Gran Turismo World Championship stays open without it won.
TEST(disc_mod_event_outside_completion) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    int plain = -1;
    {
        ModEventFlow m(*disc, "none", "");
        menu::play_progress(*m.f->rt, menu::default_progress_plan(*m.f->rt));
        plain = menu::completion_permille(*m.f->rt);
    }
    ModEventFlow m(*disc, "cup",
                   "[event]\ntitle = Cup\nleague = r/beginner/beginner\nprizes = 1000\n[field]\nopponents = civic_sir2_92\n"
                   "[race1]\ncourse = tsukuba\nlaps = 1\n[race2]\ncourse = mini\nlaps = 1\n");
    const menu::ProgressReport r = menu::play_progress(*m.f->rt, menu::default_progress_plan(*m.f->rt));
    CHECK(r.ok);
    script::Vm& vm = m.f->rt->vm();
    auto can = [&vm](const char* fn) { return vm.call(vm.lookup(std::string("GTmodeProject::") + fn), {}).truthy(); };
    const int won = menu::completion_permille(*m.f->rt);
    m.f->rt->game().mod_race_units.clear(); // (its records gone)
    const int not_won = menu::completion_permille(*m.f->rt);
    std::printf("  completion %d per mille without the event, %d with it won, %d with it not\n", plain, won, not_won);
    CHECK(plain >= 250 && won == plain && not_won == plain);
    // (Spec II's Extreme Hall asks for the International B license alone, and the game played forward has it.)
    CHECK(can("canEntryEndurance") && can("canEntryGTWorldChamp") && can("canEntryExtreme") == test::spec_ii(*disc));
    // The lists have the event again after the script's judging.
    bool listed = false;
    if (const std::vector<Value>* items = vm.lookup("GTmodeProject::EventData::BeginnerHallEvents").items())
        for (size_t i = 1; i < items->size(); ++i) listed = listed || vm.attribute((*items)[i], "race_code").to_string() == "am_x_m_cup_0000";
    CHECK(listed && m.f->clean());
}

// A mod event's results are kept with the saved game: a game played forward (its events won, the mod's among them) and saved
// has them again when the next start loads it, in the file beside the save.
TEST(disc_mod_event_records_saved) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const std::string text = "[event]\ntitle = Cup\nleague = r/beginner/beginner\nchampionship = yes\nprizes = 1000\nbonus = 5000\n"
                             "[field]\nopponents = civic_sir2_92\n[race1]\ncourse = tsukuba\nlaps = 1\n[race2]\ncourse = mini\nlaps = 1\n";
    std::map<std::string, u32> played;
    {
        ModEventFlow m(*disc, "saved", text);
        m.keep = true;
        const menu::ProgressReport r = menu::play_progress(*m.f->rt, menu::default_progress_plan(*m.f->rt));
        CHECK(r.ok && m.won("am_x_m_saved_0200"));
        played = m.f->rt->game().mod_race_units;
    }
    ModEventFlow m(*disc, "saved", text, false);
    m.f->rt->boot();
    m.f->rt->start_project(m.f->rt->first_project());
    m.f->rt->settle();
    for (int i = 0; i < 6 && !m.f->rt->finished(); ++i) m.f->press({m.f->page() == "MovieRoot" ? menu::Key::Start : menu::Key::Accept});
    const menu::GameState& g = m.f->rt->game();
    std::printf("  %zu records played, %zu loaded\n", played.size(), g.mod_race_units.size());
    CHECK(m.f->rt->finished() && !played.empty() && g.mod_race_units == played);
    script::Vm& vm = m.f->rt->vm();
    const Value a[1] = {Value::string("am_x_m_saved_0200")};
    const Value unit = vm.call(vm.attribute(vm.attribute(vm.lookup("game"), "race_record"), "getUnit"), a);
    CHECK(!unit.is_nil() && vm.attribute(unit, "result").to_string() == "1");
    std::filesystem::path file;
    for (const auto& e : std::filesystem::recursive_directory_iterator(m.dir / "data"))
        if (e.path().extension() == ".modevents") file = e.path();
    CHECK(!file.empty());
    if (!file.empty()) {
        std::ifstream in(file);
        const std::string all((std::istreambuf_iterator<char>(in)), {});
        CHECK(all.find("am_x_m_saved_0200") != std::string::npos);
    }
    CHECK(m.f->clean());
}

// The opponents: a car label the car as sold (its own parts set, no settings), an ENEMY_CARS label that opponent of the disc,
// `tune:` the car with the tune's parts; a single race's own lineup its own pool. The drivers' pace from the Arcade race of the
// skill, tire wear and catch-up off, the start and grid asked, and the hall's first race the base of a file that names none.
TEST(disc_mod_event_opponents_and_race_rules) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    ModEventFlow m(*disc, "opp",
                   "[event]\ntitle = Opponents\nleague = professional\nprizes = 1000\n"
                   "[field]\nopponents = civic_sir2_92:2, gt4sample_megane_20_ide_00, tune:hot:1, no_such_car\n"
                   "[tune:hot]\ncar = lancer_ex_1800gsr_ic_turbo_83\nparts = sus_semi_racing, tbk_2, tir_r3, ayc_on\n"
                   "[race1]\ncourse = tsukuba\nlaps = 1\nskill = hard\nstart = rolling\ntire_wear = off\ncatch_up = off\ngrid = listed\nplace = 1\n"
                   "[race2]\ncourse = tsukuba\nlaps = 1\nskill = easy\nopponents = civic_sir2_92\n"
                   "[race3]\ncourse = tsukuba\nlaps = 1\n"
                   "[race4]\ncourse = tsukuba\nlaps = 1\ncars = 0\n");
    CHECK(m.f->gt_mode_with_a_car());
    const std::shared_ptr<menu::GameNatives> n = menu::natives_of(*m.f->rt);
    db::SpecDb& sdb = *n->db().db;
    const db::RaceEvents events(sdb, [](const std::string&) { return std::optional<Bytes>(); });
    auto pool = [&](const std::string& code) {
        const std::optional<db::RaceEvent> e = events.event(code);
        return e ? events.pool(*e) : std::vector<db::Opponent>();
    };
    const std::vector<db::Opponent> field = pool("pr_x_m_opp_0001");
    for (const db::Opponent& o : field) std::printf("  field: %s %s parts %s settings %08X paint %d\n", o.enemy.c_str(), o.car.c_str(), o.parts.c_str(), o.param_id, o.paint);
    CHECK(field.size() == 3);
    if (field.size() == 3) {
        const db::Table* cars = sdb.table("GENERIC_CAR");
        const ByteSpan civic = cars->row(*sdb.labels("GENERIC_CAR")->id("civic_sir2_92"));
        CHECK(field[0].car == "civic_sir2_92" && field[0].parts_id == u32(civic[0] | civic[1] << 8 | civic[2] << 16 | u32(civic[3]) << 24) &&
              field[0].param_id == 0xFFFFFFFFu && field[0].paint == 2);
        CHECK(field[1].enemy == "gt4sample_megane_20_ide_00");
        CHECK(field[2].car == "lancer_ex_1800gsr_ic_turbo_83" && field[2].paint == 1);
        // The tune's set: the car's own but its suspension, turbine kit and tires.
        const ByteSpan lancer = cars->row(*sdb.labels("GENERIC_CAR")->id("lancer_ex_1800gsr_ic_turbo_83"));
        const ByteSpan own = sdb.table("DEFAULT_PARTS")->row(u32(lancer[0] | lancer[1] << 8 | lancer[2] << 16 | u32(lancer[3]) << 24));
        const ByteSpan tuned = sdb.table("DEFAULT_PARTS")->row(field[2].parts_id);
        std::vector<int> changed;
        for (size_t t = 1; t <= 26 && own.size() >= 208 && tuned.size() >= 208; ++t)
            if (!std::equal(own.begin() + 8 * (t - 1), own.begin() + 8 * t, tuned.begin() + 8 * (t - 1))) changed.push_back(int(t));
        std::printf("  tune: types changed");
        for (int t : changed) std::printf(" %d", t);
        std::printf("\n");
        CHECK((changed == std::vector<int>{3, 14, 25, 26}));
    }
    const std::vector<db::Opponent> own = pool("pr_x_m_opp_0002");
    CHECK(own.size() == 1 && own[0].car == "civic_sir2_92");
    const db::ModEventStatus* st = nullptr;
    for (const db::ModEventStatus& s : sdb.mod_events().statuses()) st = &s;
    CHECK(st && st->loaded());
    if (st) {
        for (const std::string& w : st->warnings) std::printf("  warning: %s\n", w.c_str());
        auto warned = [&](const char* about) {
            return std::any_of(st->warnings.begin(), st->warnings.end(), [about](const std::string& w) { return w.find(about) != std::string::npos; });
        };
        CHECK(warned("ayc_on") && warned("no_such_car"));
    }
    // The pace: Arcade's Hard (and Easy) race's percents; race 3 the base's, the Clubman Cup's first.
    const ByteSpan r1 = m.row("pr_x_m_opp_0001"), r2 = m.row("pr_x_m_opp_0002"), r3 = m.row("pr_x_m_opp_0003");
    const ByteSpan hard = m.row("formula_h"), easy = m.row("formula"), clubman = m.row("pr_clubman_0001");
    auto pace = [](ByteSpan a, ByteSpan b) { return a.size() > 0x6A && b.size() > 0x6A && std::equal(a.begin() + 0x57, a.begin() + 0x63, b.begin() + 0x57); };
    for (const ByteSpan row : {r1, hard, r2, easy, r3, clubman, m.row("am_sunday_0001")}) {
        std::printf("  pace:");
        for (size_t i = 0x57; i < 0x63 && i < row.size(); ++i) std::printf(" %d", row[i]);
        std::printf("\n");
    }
    CHECK(pace(r1, hard) && pace(r2, easy) && pace(r3, clubman) && !pace(r3, m.row("am_sunday_0001")));
    CHECK(r1.size() > 0x6A && r1[0x4F] == 0 && std::all_of(r1.begin() + 0x65, r1.begin() + 0x6B, [](u8 b) { return b == 0; }));
    const db::ModRaceRules* rules = sdb.mod_events().rules("pr_x_m_opp_0001");
    CHECK(rules && rules->start == 1 && rules->grid == 1 && rules->place == 1);
    const db::ModRaceRules* plain = sdb.mod_events().rules("pr_x_m_opp_0003");
    CHECK(plain && plain->start == -1 && plain->grid == 0 && plain->place == 0);
    // `cars = 0`: a grid of the player alone; without `cars`, the game's six.
    const std::optional<db::RaceEvent> alone = events.event("pr_x_m_opp_0004"), six = events.event("pr_x_m_opp_0003");
    CHECK(alone && alone->grid == 1 && six && six->grid == 6);
    if (alone) {
        menu::RaceRequest q;
        q.race = alone->label, q.car = "civic_sir2_92";
        const std::vector<sim::ai::GridEntry> grid = sim::ai::grid_for(events, q, 1u);
        CHECK(grid.size() == 1 && grid[0].player);
    }
    CHECK(m.f->clean());
}

// A championship's own points, and its prize car: on PresentData's lists as the disc's events' cars, given by the map's present
// page once the championship is won, its mark kept with the event's records.
TEST(disc_mod_event_points_and_prize_car) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    ModEventFlow m(*disc, "prize",
                   "[event]\ntitle = Prize\nleague = r/beginner/beginner\nchampionship = yes\nprizes = 1000\nbonus = 5000\n"
                   "prize_cars = lancer_ex_1800gsr_ic_turbo_83:0\npoints = 25, 18, 15\n"
                   "[field]\nopponents = civic_sir2_92\n[race1]\ncourse = tsukuba\nlaps = 1\n[race2]\ncourse = mini\nlaps = 1\n");
    const menu::ProgressReport r = menu::play_progress(*m.f->rt, menu::default_progress_plan(*m.f->rt));
    if (!r.ok) std::printf("  error: %s\n", r.error.c_str());
    const std::shared_ptr<menu::GameNatives> n = menu::natives_of(*m.f->rt);
    CHECK(menu::championship_points(n->db(), 0, "am_x_m_prize_0201") == 25 && menu::championship_points(n->db(), 2, "am_x_m_prize_0200") == 15 &&
          menu::championship_points(n->db(), 3, "am_x_m_prize_0201") == 0 && menu::championship_points(n->db(), 0, "am_sunday_0501") == 10);
    script::Vm& vm = m.f->rt->vm();
    const std::vector<Value>* detail = vm.lookup("GTmodeProject::PresentData::detail_carlist").items();
    const std::vector<Value>* content = vm.lookup("GTmodeProject::PresentData::content_carlist").items();
    CHECK(detail && content && !detail->empty() && detail->back().to_string() == "am_x_m_prize_0200" && content->back().to_string() == "lancer_ex_1800gsr_ic_turbo_83");
    CHECK(n->mod_presents.size() == 1 && detail && n->disc_presents + 1 == detail->size());
    const menu::GameState& g = m.f->rt->game();
    bool got = false;
    for (const menu::GarageEntry& e : g.garage) got = got || (e.used && e.car == "lancer_ex_1800gsr_ic_turbo_83");
    std::printf("  won %d, prize car got %d, mark %d\n", int(m.won("am_x_m_prize_0200")), int(got), int(g.mod_race_units.count("present:am_x_m_prize_0200")));
    CHECK(r.ok && m.won("am_x_m_prize_0200") && got && g.mod_race_units.count("present:am_x_m_prize_0200"));
    CHECK(m.f->clean());
}

// Two to four prize cars: one of them drawn at each win (menu/prize_roulette.h), whatever is on the list; a championship's and
// a one-race event's come with every win, single races of more than one race give one car.
TEST(disc_mod_event_prize_roulette) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const std::vector<std::string> cars{"lancer_ex_1800gsr_ic_turbo_83", "civic_sir2_92", "_147_20_twinspark_02"};
    auto text = [&](bool championship, int races) {
        std::string s = std::string("[event]\ntitle = Roulette\nleague = r/beginner/beginner\nchampionship = ") + (championship ? "yes" : "no") +
                        "\nprizes = 1000\nprize_cars = " + cars[0] + ":0, " + cars[1] + ", " + cars[2] + "\n[field]\nopponents = civic_sir2_92\n";
        for (int i = 1; i <= races; ++i) s += "[race" + std::to_string(i) + "]\ncourse = tsukuba\nlaps = 1\n";
        return s;
    };
    // The present page run over wins of the event, each as the race leaves it.
    auto wins = [&](bool championship, const std::string& item, const std::string& race, int times) {
        ModEventFlow m(*disc, "roulette", text(championship, 1));
        CHECK(m.f->gt_mode_with_a_car());
        menu::GameState& g = m.f->rt->game();
        std::map<std::string, int> got;
        int given = 0;
        // What a get_car stopped before its end leaves (its sync and its music held): the next one lets go of it.
        const std::shared_ptr<void> stale = std::make_shared<int>(0);
        m.f->rt->hold_streams(stale), m.f->rt->hold_next_sync([] { return false; });
        for (int i = 0; i < times; ++i) {
            const size_t before = g.garage.size();
            u32& w = g.mod_race_units.emplace(championship ? item : race, 0xFFF0u).first->second;
            w = (w & 0xF000u) | (championship ? 2u : 1u); // (its kind, first as best and as last)
            script::Vm& vm = m.f->rt->vm();
            const Value list = vm.call(vm.lookup("GTmodeProject::PresentRoot::makeEntitledPresentListByProject"), {});
            CHECK(list.items() && list.items()->size() == 1);
            if (!list.items() || list.items()->empty()) break;
            const Value column = vm.call(vm.lookup("GTmodeProject::PresentRoot::makeColumn"), std::vector<Value>{list.items()->front()});
            CHECK(column.items() && column.items()->size() == 5);
            if (!column.items() || column.items()->size() != 5) break;
            std::vector<Value> args{m.f->rt->context()};
            args.insert(args.end(), column.items()->begin(), column.items()->end());
            vm.call(vm.lookup("GTmodeProject::PresentRoot::CarPane::get_car"), args);
            CHECK(g.garage.size() == before + 1);
            if (g.garage.size() != before + 1) break;
            const std::string& car = g.garage.back().car;
            CHECK(std::find(cars.begin(), cars.end(), car) != cars.end());
            CHECK(car != cars[0] || g.garage.back().paint == 0);
            // The page shows the car it gives.
            CHECK(vm.attribute(vm.lookup("GTmodeProject::PresentRoot::CarPane::CarFace"), "car_code").to_string() == car);
            // get_car over (here without its waits): nothing of the roulette is left on the face, the next sync or the music.
            const auto face = vm.lookup("GTmodeProject::PresentRoot::CarPane::CarFace").as<menu::LiveWidget>();
            CHECK(face && !menu::prize_roulette_of(*face));
            CHECK(!m.f->rt->sync_held() && !m.f->rt->streams_held());
            ++got[car], ++given;
            // Nothing more until the next win.
            const Value none = vm.call(vm.lookup("GTmodeProject::PresentRoot::makeEntitledPresentListByProject"), {});
            CHECK(none.items() && none.items()->empty());
        }
        for (const auto& [car, n] : got) std::printf("  %s: %s %d of %d\n", item.c_str(), car.c_str(), n, given);
        CHECK(given == times && got.size() == cars.size());
        CHECK(m.f->clean());
    };
    wins(true, "am_x_m_roulette_0100", "", 30);
    wins(false, "am_x_m_roulette_0001", "am_x_m_roulette_0001", 30);

    ModEventFlow m(*disc, "roulette", text(false, 2));
    CHECK(m.f->gt_mode_with_a_car()); // (the events are read with the database)
    const auto& series = menu::natives_of(*m.f->rt)->db().db->mod_events().series();
    CHECK(series.size() == 1 && series[0].prize_cars.size() == 1 && series[0].prize_cars[0].first == cars[0]);
}

// Gran Turismo 4 Spec II's prize car randomizer (its settings' `r`, bit 0) puts a car of its own in the place of the one get_car is
// given. With it off the page gives a car of the event's; with it on, Spec II's draw, and no roulette over cars that are not given.
TEST(disc_spec_ii_prize_roulette_and_randomizer) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    const std::vector<std::string> cars{"lancer_ex_1800gsr_ic_turbo_83", "civic_sir2_92", "_147_20_twinspark_02", "focus_rs_02"};
    ModEventFlow m(*disc, "roulette_s2",
                   "[event]\ntitle = Roulette\nleague = r/beginner/beginner\nchampionship = yes\nprizes = 1000\nprize_cars = " + cars[0] + ", " +
                       cars[1] + ", " + cars[2] + ", " + cars[3] + "\n[field]\nopponents = civic_sir2_92\n[race1]\ncourse = tsukuba\nlaps = 1\n");
    CHECK(m.f->gt_mode_with_a_car());
    menu::GameState& g = m.f->rt->game();
    g.username = "GT4R";
    script::Vm& vm = m.f->rt->vm();
    const std::shared_ptr<script::Reference> flag = vm.member(vm.lookup("GTmodeProject"), "randomizer_flag");
    CHECK(flag != nullptr);
    if (!flag) return;
    const std::string item = "am_x_m_roulette_s2_0100";
    for (const int randomizers : {0, 1, 2, 3}) { // (bit 1: the tracks', nothing to do with the prize cars)
        flag->set(vm, Value::integer(randomizers));
        std::map<std::string, int> got;
        const auto notes = [&] {
            const auto& log = m.f->rt->log();
            return int(std::count_if(log.begin(), log.end(), [](const std::string& line) { return line.find("prize roulette: ") != std::string::npos; }));
        };
        const int before_these = notes();
        for (int i = 0; i < 30; ++i) {
            u32& w = g.mod_race_units.emplace(item, 0xFFF0u).first->second;
            w = (w & 0xF000u) | 2u;
            const size_t before = g.garage.size();
            const std::vector<Value> args{m.f->rt->context(), Value::string("win"), Value::string(item), Value::string("car"), Value::string(cars[0]), Value::string("-")};
            vm.call(vm.lookup("GTmodeProject::PresentRoot::CarPane::get_car"), args);
            CHECK(g.garage.size() == before + 1);
            if (g.garage.size() != before + 1) return;
            const Value face = vm.lookup("GTmodeProject::PresentRoot::CarPane::CarFace");
            CHECK(vm.attribute(face, "car_code").to_string() == g.garage.back().car);
            ++got[g.garage.back().car];
        }
        int of_the_event = 0;
        const int roulettes = notes() - before_these;
        for (const auto& [car, n] : got) {
            std::printf("  r=%d: %s %d\n", randomizers, car.c_str(), n);
            if (std::find(cars.begin(), cars.end(), car) != cars.end()) of_the_event += n;
        }
        std::printf("  r=%d: %d of the event's cars, %d roulettes\n", randomizers, of_the_event, roulettes);
        // (Spec II draws by the player's name and the event: the same car at every win.)
        if (randomizers & 1) CHECK(got.size() == 1 && of_the_event == 0 && roulettes == 0);
        else CHECK(got.size() == cars.size() && of_the_event == 30 && roulettes == 30);
    }
    CHECK(m.f->clean());

    // An event of one race, won again after a first car: with the randomizer nothing more (as an event with one prize car),
    // without it the roulette runs at every win.
    ModEventFlow o(*disc, "roulette_s2",
                   "[event]\ntitle = Roulette\nleague = r/beginner/beginner\nprizes = 1000\nprize_cars = " + cars[0] + ", " + cars[1] +
                       "\n[field]\nopponents = civic_sir2_92\n[race1]\ncourse = tsukuba\nlaps = 1\n");
    CHECK(o.f->gt_mode_with_a_car());
    script::Vm& ovm = o.f->rt->vm();
    const std::shared_ptr<script::Reference> oflag = ovm.member(ovm.lookup("GTmodeProject"), "randomizer_flag");
    CHECK(oflag != nullptr);
    if (!oflag) return;
    const auto presents_of_a_win = [&](int randomizers) {
        oflag->set(ovm, Value::integer(randomizers));
        u32& w = o.f->rt->game().mod_race_units.emplace("am_x_m_roulette_s2_0001", 0xFFF0u).first->second;
        w = (w & 0xF000u) | 1u;
        const Value list = ovm.call(ovm.lookup("GTmodeProject::PresentRoot::makeEntitledPresentListByProject"), {});
        return list.items() ? int(list.items()->size()) : -1;
    };
    CHECK(presents_of_a_win(1) == 1 && presents_of_a_win(1) == 0);
    CHECK(presents_of_a_win(0) == 1 && presents_of_a_win(0) == 1);
    CHECK(o.f->clean());
}

// The roulette as the present page waits for it: with a drawer, until it is over; it stops on the car drawn.
TEST(prize_roulette_stops_on_the_car_won) {
    for (int count = 2; count <= 4; ++count)
        for (int won = 0; won < count; ++won) {
            menu::PrizeRoulette r;
            r.cars.assign(size_t(count), {"car", 0}), r.won = won;
            std::array<gt3r::game::CarGetRoulette::Size, 4> sizes{};
            for (auto& z : sizes) z = {4500, 1400};
            gt3r::GameRandom random;
            r.wheel.start(count, won, sizes, random);
            for (int i = 0; i < 100; ++i) r.step();
            CHECK(!r.over && r.wheel.state == 0); // (its cars are still loading)
            r.ready = true;
            int pictures = 0;
            int landed = 0, revealed = 0;
            while (!r.over && pictures < 2000) {
                r.step(), ++pictures;
                if (r.wheel.state < 5 && r.wheel.shown() != won) landed = pictures + 1;
                if (!revealed && r.revealing()) revealed = pictures;
            }
            // With its music, whatever the cars and the one won: stopped within the drum roll, revealed as it ends.
            std::printf("  %d cars, %d won: the light there at %d, alone at %d, over at %d\n", count, won + 1, landed, revealed, pictures);
            CHECK(landed < 165 && std::abs(revealed - menu::PrizeRoulette::kRevealAt) <= 1);
            CHECK(r.over && r.wheel.shown() == won && r.blend() == 1 && r.shade() == 1 && pictures < 300);
        }
}

// A car pack and an event pack: a mod car at no dealer (`for_sale = no`) in one mod, the prize car of an event in another;
// winning the event gives it.
TEST(disc_mod_event_prize_car_of_another_mod) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const std::filesystem::path cars = std::filesystem::temp_directory_path() / "gt4r_test_mod_event_carpack" / "cars";
    std::filesystem::create_directories(cars);
    const std::string car = "[car]\nlabel = gt4r_test_prize_26\nname = Prize Test `26\nmaker = Alfa Romeo\nprice = 23456\n"
                            "donor = _147_20_twinspark_02\n[dealer]\nfor_sale = no\n";
    std::ofstream(cars / "gt4r_test_prize_26.ini") << car;
    ModEventFlow m(*disc, "prize2",
                   "[event]\ntitle = Prize\nleague = r/beginner/beginner\nchampionship = yes\nprizes = 1000\n"
                   "prize_cars = gt4r_test_prize_26\n[field]\nopponents = civic_sir2_92\n[race1]\ncourse = tsukuba\nlaps = 1\n",
                   true, "carpack\t" + (cars / "gt4r_test_prize_26.ini").string() + "\n");
    const menu::ProgressReport r = menu::play_progress(*m.f->rt, menu::default_progress_plan(*m.f->rt));
    if (!r.ok) std::printf("  error: %s\n", r.error.c_str());
    script::Vm& vm = m.f->rt->vm();
    bool at_dealer = false;
    if (const std::vector<Value>* list = vm.lookup("GTmodeProject::NewCarData::alfaromeo_carlist").items())
        for (const Value& v : *list) at_dealer = at_dealer || v.to_string() == "gt4r_test_prize_26";
    const menu::GameState& g = m.f->rt->game();
    bool got = false;
    for (const menu::GarageEntry& e : g.garage) got = got || (e.used && e.car == "gt4r_test_prize_26");
    std::printf("  at a dealer %d, won %d, prize car got %d\n", int(at_dealer), int(m.won("am_x_m_prize2_0100")), int(got));
    CHECK(r.ok && !at_dealer && m.won("am_x_m_prize2_0100") && got && m.f->clean());
    std::error_code ec;
    std::filesystem::remove_all(cars.parent_path(), ec);
}

// The Event creator's files (formats/db/mod_events.h): a file name from a title, a picture fitted to the banner, and an event
// exported as a .zip that the Mods page's installer takes, read back as it was.
TEST(mod_event_creator_files) {
    CHECK(db::mod_event_id("Sunday Morning Cup!") == "sunday_morning_cup");
    CHECK(db::mod_event_id("  ") == "event" && db::mod_event_id("Caf\xC3\xA9 Race") == "caf_race");
    CHECK(db::mod_event_id(std::string(40, 'a')).size() == 32);
    CHECK(std::string(db::mod_event_league(db::ModEventHall::Extreme)) == "extreme");
    for (db::ModEventHall h : {db::ModEventHall::Beginner, db::ModEventHall::Professional, db::ModEventHall::Extreme})
        CHECK(db::mod_event_hall(db::mod_event_league(h)) == h);

    // A tall picture covers the banner: cropped to its shape, centered.
    std::vector<u32> px(100 * 300, 0xFF0000FFu);
    for (size_t y = 140; y < 160; ++y)
        for (size_t x = 0; x < 100; ++x) px[y * 100 + x] = 0xFF00FF00u;
    const std::optional<Bytes> banner = db::mod_event_picture(gt3r::encode_png(100, 300, px), db::kModEventPictureW, db::kModEventPictureH);
    CHECK(banner.has_value());
    if (banner) {
        const gt3r::PngImage img = gt3r::decode_png(*banner);
        CHECK(img.width == 640 && img.height == 285);
        CHECK(img.rgba[size_t(142) * 640 + 320] == 0xFF00FF00u && img.rgba[320] == 0xFF0000FFu);
    }
    std::string why;
    CHECK(!db::mod_event_picture(Bytes{1, 2, 3}, 10, 10, &why) && !why.empty());

    gt3r::data::ModEventDef d;
    d.title = "Export Cup", d.description = "Two races", d.league = "professional", d.championship = true;
    d.prizes = {9000, 5000, 3000, 2000, 1000, 500}, d.bonus = 20000, d.points = {12, 9, 7, 5, 3, 1};
    d.prize_cars = {{"civic_sir2_92", 1}};
    d.field = {{"civic_sir2_92", 2}, {"tune:hot", 0xFFFFFFFFu}};
    d.tunes = {{"hot", "lancer_ex_1800gsr_ic_turbo_83", {"nat_1", "tir_r3"}}};
    gt3r::data::ModEventRace r;
    r.course = "tsukuba", r.laps = 4, r.skill = 1, r.start = 1, r.grid = 1, r.place = 1;
    d.races = {r, r};
    d.limits.tires = 3, d.limits.year_from = 1970, d.limits.year_to = 1979, d.limits.min_power = 200, d.limits.max_weight = 1200;
    d.limits.max_length = 4200, d.limits.country = 7, d.limits.time_limits = {0, 90};
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r_test_event_creator_zip";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "mods");
    const Bytes zip = db::mod_event_zip(d, "export_cup", banner, std::nullopt);
    CHECK(gt3r::write_host_file((dir / "export_cup.zip").string(), zip));
    std::string err;
    const std::unique_ptr<gt3r::ZipArchive> z = gt3r::ZipArchive::open((dir / "export_cup.zip").string(), &err);
    CHECK(z != nullptr);
    if (z) {
        const std::optional<gt3r::ModArchivePlan> plan = gt3r::plan_mod_install(*z, "export_cup.zip", (dir / "mods").string(), &err);
        CHECK(plan && plan->mods.size() == 1 && plan->mods[0].id == "export_cup" && plan->mods[0].name == "Export Cup");
        if (plan) CHECK(gt3r::install_mod_archive(*z, *plan, (dir / "mods").string(), (dir / "staging").string(), nullptr, &err));
    }
    std::vector<std::string> failed;
    const std::vector<gt3r::data::ModEventDef> back = db::read_mod_event_folder((dir / "mods" / "export_cup").string(), &failed);
    CHECK(failed.empty() && back.size() == 1);
    if (back.size() == 1) {
        const gt3r::data::ModEventDef& b = back[0];
        CHECK(b.id == "export_cup" && b.title == d.title && b.description == d.description && b.league == d.league && b.championship);
        CHECK(b.prizes == d.prizes && b.bonus == d.bonus && b.points == d.points && b.prize_cars.size() == 1 && b.prize_cars[0].paint == 1);
        CHECK(b.field.size() == 2 && b.field[0].color == 2 && b.field[1].label == "tune:hot" && b.tunes.size() == 1 && b.tunes[0].parts == d.tunes[0].parts);
        CHECK(b.races.size() == 2 && b.races[1].laps == 4 && b.races[1].skill == 1 && b.races[1].start == 1 && b.races[1].grid == 1 && b.races[1].place == 1);
        CHECK(b.picture == "pictures/export_cup.png" && b.icon.empty());
        const gt3r::data::ModEventLimits& l = back[0].limits;
        CHECK(l.tires == 3 && l.year_from == 1970 && l.year_to == 1979 && l.min_power == 200 && l.max_weight == 1200 && l.max_length == 4200 &&
              l.country == 7 && l.time_limit(0) == 0 && l.time_limit(1) == 90);
        CHECK(std::filesystem::exists(dir / "mods" / "export_cup" / "pictures" / "export_cup.png"));
    }
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

// What the Event creator offers on the disc: a part of every category the shops have for a car, each that fits it, and an event
// made of them (as the creator writes it) loaded with no warning.
TEST(disc_mod_event_creator_choices) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const std::string car = "lancer_ex_1800gsr_ic_turbo_83";
    std::vector<std::string> parts;
    {
        ModEventFlow m(*disc, "none", "");
        CHECK(m.f->gt_mode_with_a_car());
        const std::shared_ptr<menu::GameNatives> n = menu::natives_of(*m.f->rt);
        db::SpecDb& sdb = *n->db().db;
        size_t offered = 0;
        for (const db::ModTuneCategory& c : db::mod_tune_categories()) {
            CHECK(!c.items.empty());
            for (const auto& [item, stage] : c.items) {
                CHECK(!stage.empty());
                if (db::mod_tune_item_fits(sdb, car, item)) {
                    if (offered++ == 0 || parts.empty() || parts.back().substr(0, 3) != item.substr(0, 3)) parts.push_back(item);
                }
            }
        }
        std::printf("  %zu parts fit %s; one each:", offered, car.c_str());
        for (const std::string& p : parts) std::printf(" %s", p.c_str());
        std::printf("\n");
        CHECK(parts.size() >= 10);
        CHECK(!db::mod_tune_item_fits(sdb, car, "ayc_on") && !db::mod_tune_item_fits(sdb, "no_such_car", "nat_1"));
    }
    gt3r::data::ModEventDef d;
    d.id = "made", d.title = "Made", d.league = db::mod_event_league(db::ModEventHall::Beginner);
    d.prizes = {5000, 3000, 2000, 1000, 500, 250};
    d.field = {{"gt4sample_megane_20_ide_00", 0xFFFFFFFFu}, {"tune:" + car + "_1", 0}, {"civic_sir2_92", 1}};
    d.tunes = {{car + "_1", car, parts}};
    gt3r::data::ModEventRace r;
    r.course = "tsukuba", r.laps = 2, r.cars = 3;
    d.races = {r};
    ModEventFlow m(*disc, "made", gt3r::data::format_mod_event(d));
    CHECK(m.f->gt_mode_with_a_car());
    const std::shared_ptr<menu::GameNatives> n = menu::natives_of(*m.f->rt);
    const db::ModEventStatus* st = nullptr;
    for (const db::ModEventStatus& s : n->db().db->mod_events().statuses()) st = &s;
    CHECK(st && st->loaded() && st->warnings.empty());
    if (st)
        for (const std::string& w : st->warnings) std::printf("  warning: %s\n", w.c_str());
    const ByteSpan row = m.row("am_x_m_made_0001");
    CHECK(row.size() > 0x43 && row[0x3E] == 4 && row[0x43] == 2);
    CHECK(m.f->clean());
}

// A championship of a lap race and a timed race: each race's row keeps its own length (race 1 its laps, race 2 its minutes
// with no laps).
TEST(mod_event_championship_time_limit_disc) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no GT4 disc");
    gt3r::data::ModEventDef d;
    d.id = "timedchamp", d.title = "Timed Champ", d.league = db::mod_event_league(db::ModEventHall::Beginner);
    d.championship = true;
    d.prizes = {5000, 3000, 2000, 1000, 500, 250};
    gt3r::data::ModEventRace r1, r2;
    r1.course = "tsukuba", r1.laps = 3, r1.cars = 5;
    r2.course = "tsukuba", r2.laps = 2, r2.cars = 5;
    d.races = {r1, r2};
    d.limits.time_limits = {0, 30};
    ModEventFlow m(*disc, "timedchamp", gt3r::data::format_mod_event(d));
    CHECK(m.f->gt_mode_with_a_car());
    const ByteSpan one = m.row("am_x_m_timedchamp_0201"), two = m.row("am_x_m_timedchamp_0202");
    CHECK(one.size() > 0x43 && (one[0x18] | one[0x19] << 8) == 0 && one[0x43] == 3);
    CHECK(two.size() > 0x43 && (two[0x18] | two[0x19] << 8) == 30 && two[0x43] == 0);
    CHECK(m.f->clean());
}

// A one-make event of a maker no car has: no dealer page lists it, and its status says so; a maker with cars has no such warning.
TEST(mod_event_dealer_without_cars_disc) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no GT4 disc");
    for (const char* key : {"ford", "nosuchmaker"}) {
        const std::string text = std::string("[event]\ntitle = One\nleague = dealer:") + key +
                                 "\n[field]\nopponents = civic_sir2_92\n[race1]\ncourse = tsukuba\nlaps = 2\n";
        ModEventFlow m(*disc, std::string("dealer_") + key, text);
        CHECK(m.f->gt_mode_with_a_car());
        const std::shared_ptr<menu::GameNatives> n = menu::natives_of(*m.f->rt);
        const db::ModEventStatus* st = nullptr;
        for (const db::ModEventStatus& s : n->db().db->mod_events().statuses()) st = &s;
        CHECK(st && st->loaded());
        const bool warned = st && std::any_of(st->warnings.begin(), st->warnings.end(),
                                              [](const std::string& w) { return w.find("no dealer lists the event") != std::string::npos; });
        CHECK(warned == (std::string(key) == "nosuchmaker"));
        CHECK(m.f->clean());
    }
}

TEST(mod_event_level_and_localized_ini) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    {
        ModEventFlow m(*disc, "edge",
                       "[event]\n"
                       "title = Edge of the Road\n"
                       "title.es = Borde del camino\n"
                       "TITLE.fr = Bord de la route\n"
                       "title.US = \n"
                       "description = Default description\n"
                       "description.ES = Descripcion en espanol\n"
                       "description.gb = British description ; inline comment\n"
                       "level = Hard\n"
                       "league = rally\n"
                       "[field]\nopponents = civic_sir2_92\n"
                       "[race1]\ncourse = grandcanyon\nlaps = 2\n");
        CHECK(m.f->gt_mode_with_a_car());
        const auto& ev = menu::natives_of(*m.f->rt)->db().db->mod_events();
        CHECK(ev.series().size() == 1 && ev.statuses().size() == 1);
        if (ev.series().size() == 1) {
            const db::ModEventSeries& s = ev.series()[0];
            CHECK(s.level == "hard");
            CHECK(s.series == "rh_x_m_edge_h");
            CHECK(s.titles.size() == 2);
            CHECK(s.titles.at("ES") == "Borde del camino");
            CHECK(s.titles.at("FR") == "Bord de la route");
            CHECK(s.descriptions.size() == 2);
            CHECK(s.descriptions.at("ES") == "Descripcion en espanol");
            CHECK(s.descriptions.at("GB") == "British description");
            CHECK(ev.statuses()[0].warnings.empty());
        }
    }
    {
        ModEventFlow m(*disc, "bad",
                       "[event]\n"
                       "title = Bad Level\n"
                       "level = extreme\n"
                       "league = rally\n"
                       "[field]\nopponents = civic_sir2_92\n"
                       "[race1]\ncourse = grandcanyon\nlaps = 2\n");
        CHECK(m.f->gt_mode_with_a_car());
        const auto& ev = menu::natives_of(*m.f->rt)->db().db->mod_events();
        CHECK(ev.series().size() == 1 && ev.statuses().size() == 1);
        if (ev.series().size() == 1) {
            const db::ModEventSeries& b = ev.series()[0];
            CHECK(b.level.empty());
            CHECK(b.series == "rh_x_m_bad");
            CHECK(std::any_of(ev.statuses()[0].warnings.begin(), ev.statuses()[0].warnings.end(),
                              [](const std::string& w) { return w.find("unknown level") != std::string::npos; }));
        }
    }
}

TEST(mod_event_series_stem_level) {
    // Empty level keeps legacy behavior verbatim.
    CHECK(db::series_stem("rally", "m", "edge_e") == "rh_x_m_edge_x");
    CHECK(db::series_stem("rally", "m", "edge_n") == "rh_x_m_edge_x");
    CHECK(db::series_stem("rally", "m", "edge_h") == "rh_x_m_edge_x");
    const std::string long_legacy = db::series_stem("rally", "enth_rally", "super_long_rally_event_name");
    CHECK(long_legacy.size() == 26);

    // Non-empty level preserves suffix and strips existing _e/_n/_h before appending.
    CHECK(db::series_stem("rally", "m", "edge", "easy") == "rh_x_m_edge_e");
    CHECK(db::series_stem("rally", "m", "edge", "normal") == "rh_x_m_edge_n");
    CHECK(db::series_stem("rally", "m", "edge", "hard") == "rh_x_m_edge_h");
    CHECK(db::series_stem("rally", "m", "edge_e", "easy") == "rh_x_m_edge_e");
    CHECK(db::series_stem("rally", "m", "edge_n", "hard") == "rh_x_m_edge_h");

    // Long names truncate base to 24 chars (16 + '_' + 7 hex) and append _e/_n/_h (total 26).
    const std::string raw = "rh_x_enth_rally_super_long_rally_event_name";
    char expected_tail[16];
    std::snprintf(expected_tail, sizeof expected_tail, "_%07x", db::mod_row_id(raw, "SERIES", 0) & 0x0FFFFFFFu);
    const std::string expected_hard = raw.substr(0, 16) + expected_tail + "_h";
    const std::string got_hard = db::series_stem("rally", "enth_rally", "super_long_rally_event_name_e", "hard");
    CHECK(got_hard.size() == 26);
    CHECK(got_hard == expected_hard);
    CHECK(got_hard.ends_with("_h"));

    // Long names of one mod: each level its own hashed base, stable from build to build.
    CHECK(db::series_stem("rally", "enth_rally", "11_edge_facil", "easy") == "rh_x_enth_rally__41a1b0b_e");
    CHECK(db::series_stem("rally", "enth_rally", "21_edge_normal", "normal") == "rh_x_enth_rally__b4faeb2_n");
    CHECK(db::series_stem("rally", "enth_rally", "31_edge_dificil", "hard") == "rh_x_enth_rally__399cbf4_h");
}

TEST(mod_event_translate_localized) {
    menu::RuntimeConfig cfg;
    cfg.language = "ES";
    menu::Runtime rt([](const std::string&) { return std::optional<Bytes>(); }, cfg);
    rt.add_text("EventName", "k", "Default Title");
    rt.add_localized_text("EventName", "k", "es", "Titulo ES");
    rt.add_localized_text("EventName", "k", "us", "Title US");

    const Value nil;
    CHECK(rt.translate(nil, "EventName", "k") == "Titulo ES");
    rt.set_language("US");
    CHECK(rt.translate(nil, "EventName", "k") == "Title US");
    rt.set_language("GB");
    CHECK(rt.translate(nil, "EventName", "k") == "Title US"); // GB -> US fallback
    rt.set_language("FR");
    CHECK(rt.translate(nil, "EventName", "k") == "Default Title"); // fallback to add_text

    // US -> GB fallback when only GB is defined.
    rt.add_text("EventInfo", "k", "Default Info");
    rt.add_localized_text("EventInfo", "k", "GB", "Info GB");
    rt.set_language("US");
    CHECK(rt.translate(nil, "EventInfo", "k") == "Info GB");
    rt.set_language("DE");
    CHECK(rt.translate(nil, "EventInfo", "k") == "Default Info");
}

TEST(disc_mod_event_level_and_localized) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    ModEventFlow m(*disc, "edge_h",
                   "[event]\n"
                   "title = Edge of the Road\n"
                   "title.ES = Borde del camino\n"
                   "title.US = Edge Road US\n"
                   "description = Default Desc\n"
                   "description.ES = Descripci\xC3\xB3n ES\n"
                   "level = hard\n"
                   "league = rally\n"
                   "[field]\nopponents = civic_sir2_92\n"
                   "[race1]\ncourse = grandcanyon\nlaps = 1\n");
    CHECK(m.f->gt_mode_with_a_car());
    script::Vm& vm = m.f->rt->vm();
    const std::string stem = "rh_x_m_edge_h";
    const std::string code = stem + "_0001";
    const Value level_args[1] = {Value::string(code)};
    const Value level = vm.call(vm.lookup("GTmodeProject::getEventLevelByRaceCode"), level_args);
    CHECK(level.kind == script::Kind::String && level.as_string() == "h");

    const Value text_args[3] = {m.f->rt->context(), vm.lookup("GTmodeProject::EventHallRoot"), Value::string(code)};
    const Value name_fn = vm.lookup("GTmodeProject::getEventNameByRaceCode");
    const Value title_fn = vm.lookup("GTmodeProject::getEventNameByRaceCodeForTitle");
    const Value desc_fn = vm.lookup("GTmodeProject::getEventDescriptionByRaceCode");
    auto check_lang = [&](const char* lang, const char* expected_name, const char* expected_desc) {
        m.f->rt->set_language(lang);
        const Value name = vm.call(name_fn, text_args);
        const Value title = vm.call(title_fn, text_args);
        const Value desc = vm.call(desc_fn, text_args);
        CHECK(name.to_string() == expected_name);
        CHECK(title.to_string() == expected_name);
        CHECK(desc.to_string() == expected_desc);
    };
    check_lang("US", "Edge Road US", "Default Desc");
    check_lang("GB", "Edge Road US", "Default Desc");
    check_lang("ES", "Borde del camino", "Descripci\xC3\xB3n ES");
    check_lang("FR", "Edge of the Road", "Default Desc");
    CHECK(m.f->clean());
}

namespace {
// An event file of mod "m" outside the flow's folder, for a flow's `extra` list (loaded before the flow's own file).
std::string extra_event(const std::string& name, const std::string& text) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r_test_mod_event_extra" / "m" / "events";
    std::filesystem::create_directories(dir);
    std::ofstream(dir / (name + ".ini")) << text;
    return "m\t" + (dir / (name + ".ini")).string() + "\n";
}
std::string rally_event(const std::string& title, const std::string& level) {
    return "[event]\ntitle = " + title + "\n" + (level.empty() ? std::string() : "level = " + level + "\n") +
           "league = rally\n[field]\nopponents = civic_sir2_92\n[race1]\ncourse = grandcanyon\nlaps = 1\n";
}
const db::ModEventStatus* status_of(const db::ModEvents& ev, const std::string& name) {
    for (const db::ModEventStatus& s : ev.statuses())
        if (s.file.find("/" + name + ".ini") != std::string::npos) return &s;
    return nullptr;
}
} // namespace

// A difficulty level outside Rally and an unknown language are left out with a warning; the event loads as without them.
TEST(mod_event_level_outside_rally) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    ModEventFlow m(*disc, "beg",
                   "[event]\ntitle = Beg\ntitle.en = English?\nlevel = hard\nleague = beginner\n"
                   "[field]\nopponents = civic_sir2_92\n[race1]\ncourse = grandcanyon\nlaps = 1\n");
    CHECK(m.f->gt_mode_with_a_car());
    const auto& ev = menu::natives_of(*m.f->rt)->db().db->mod_events();
    CHECK(ev.series().size() == 1 && ev.statuses().size() == 1);
    if (ev.series().size() != 1 || ev.statuses().size() != 1) return;
    CHECK(ev.series()[0].series == "am_x_m_beg" && ev.series()[0].level.empty() && ev.series()[0].titles.empty());
    const std::vector<std::string>& w = ev.statuses()[0].warnings;
    CHECK(std::any_of(w.begin(), w.end(), [](const std::string& s) { return s.find("only Rally events") != std::string::npos; }));
    CHECK(std::any_of(w.begin(), w.end(), [](const std::string& s) { return s.find("unknown language 'en'") != std::string::npos; }));
}

// Files whose codes or title names come out the same: the first loaded keeps them, a later one is refused. Levelled
// events of one base share its title name.
TEST(mod_event_series_collisions) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    std::filesystem::remove_all(std::filesystem::temp_directory_path() / "gt4r_test_mod_event_extra");
    const std::string extra = extra_event("edge_e", rally_event("Edge", "easy")) + extra_event("edge_n", rally_event("Edge", "normal")) +
                              extra_event("cup", rally_event("Cup", "")) + extra_event("cup_h", rally_event("Cup hard", "hard")) +
                              extra_event("edge", rally_event("Edge again", "easy")) + extra_event("ring", rally_event("Ring", "hard"));
    // The flow's own file: "ring_h" (hard) has the codes of "ring" (hard).
    ModEventFlow m(*disc, "ring_h", rally_event("Ring twice", "hard"), true, extra);
    CHECK(m.f->gt_mode_with_a_car());
    const auto& ev = menu::natives_of(*m.f->rt)->db().db->mod_events();
    std::set<std::string> series;
    for (const db::ModEventSeries& s : ev.series()) series.insert(s.series);
    CHECK(series == std::set<std::string>({"rh_x_m_edge_e", "rh_x_m_edge_n", "rh_x_m_cup", "rh_x_m_ring_h"}));
    for (const char* refused : {"cup_h", "edge", "ring_h"}) {
        const db::ModEventStatus* st = status_of(ev, refused);
        CHECK(st && st->error.find("rename one of the files") != std::string::npos);
    }
    for (const char* loaded : {"edge_e", "edge_n", "cup", "ring"}) {
        const db::ModEventStatus* st = status_of(ev, loaded);
        CHECK(st && st->error.empty());
    }
    // The plain event keeps its own title where the title name is looked up.
    script::Vm& vm = m.f->rt->vm();
    const Value args[3] = {m.f->rt->context(), vm.lookup("GTmodeProject::EventHallRoot"), Value::string("rh_x_m_cup_0001")};
    CHECK(vm.call(vm.lookup("GTmodeProject::getEventNameByRaceCodeForTitle"), args).to_string() == "Cup");
    const Value e_args[3] = {m.f->rt->context(), vm.lookup("GTmodeProject::EventHallRoot"), Value::string("rh_x_m_edge_n_0001")};
    CHECK(vm.call(vm.lookup("GTmodeProject::getEventNameByRaceCodeForTitle"), e_args).to_string() == "Edge");
    std::filesystem::remove_all(std::filesystem::temp_directory_path() / "gt4r_test_mod_event_extra");
}

// The Event creator opens a folder's events and writes them back: the level and the per-language texts stay.
TEST(mod_event_creator_keeps_level_and_languages) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r_test_mod_event_creator_keep";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "events");
    std::ofstream(dir / "events" / "edge_h.ini") << "[event]\ntitle = Edge\ntitle.ES = Borde\ndescription = Plain\n"
                                                     "description.gb = British\nlevel = hard\nleague = rally\n"
                                                     "[race1]\ncourse = grandcanyon\nlaps = 1\n";
    std::ofstream(dir / "events" / "plain.ini") << "[event]\ntitle = Plain\n[race1]\ncourse = grandcanyon\nlaps = 1\n";
    const std::vector<gt3r::data::ModEventDef> defs = db::read_mod_event_folder(dir.string());
    CHECK(defs.size() == 2);
    for (const gt3r::data::ModEventDef& d : defs) {
        const std::string text = gt3r::data::format_mod_event(d);
        std::string err;
        const auto back = gt3r::data::parse_mod_event(text, d.id, &err);
        CHECK(back && back->titles == d.titles && back->descriptions == d.descriptions && back->level == d.level);
        if (d.id == "edge_h") CHECK(d.level == "hard" && d.titles.at("ES") == "Borde" && d.descriptions.at("GB") == "British");
        if (d.id == "plain") CHECK(text.find("level") == std::string::npos && text.find("title.") == std::string::npos);
    }
    std::filesystem::remove_all(dir);
}

TEST(mod_event_opponent_room) {
    CHECK(db::mod_race_opponent_room(false) == 31);
    CHECK(db::mod_race_opponent_room(true) == 5);
    gt3r::data::ModEventRace r;
    CHECK(db::mod_race_opponent_count(r, false) == 5);
    CHECK(db::mod_race_opponent_count(r, true) == 5);
    r.cars = 0;
    CHECK(db::mod_race_opponent_count(r, false) == 0);
    r.cars = 31;
    CHECK(db::mod_race_opponent_count(r, false) == 31);
    CHECK(db::mod_race_opponent_count(r, true) == 5);
    r.cars = 32;
    CHECK(db::mod_race_opponent_count(r, false) == 31);
}

TEST(disc_mod_event_many_opponents) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    gt3r::data::ModEventDef d;
    d.id = "many", d.title = "Many", d.league = db::mod_event_league(db::ModEventHall::Beginner);
    d.field = {{"civic_sir2_92", 0xFFFFFFFFu}};
    gt3r::data::ModEventRace r;
    r.course = "tsukuba", r.laps = 1, r.cars = 31;
    d.races = {r};
    ModEventFlow m(*disc, "many", gt3r::data::format_mod_event(d));
    CHECK(m.f->gt_mode_with_a_car());
    const std::shared_ptr<menu::GameNatives> n = menu::natives_of(*m.f->rt);
    const db::ModEventStatus* st = nullptr;
    for (const db::ModEventStatus& s : n->db().db->mod_events().statuses()) st = &s;
    CHECK(st && st->loaded() && st->warnings.empty());
    const ByteSpan row = m.row("am_x_m_many_0001");
    CHECK(row.size() > 0x3E && row[0x3E] == 32);
    gt3r::Volume* v = &disc->volume();
    const db::RaceEvents events(*n->db().db, [v](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = v->find(path);
        return e ? std::optional<Bytes>(v->read(*e)) : std::nullopt;
    });
    const std::optional<db::RaceEvent> e = events.event("am_x_m_many_0001");
    CHECK(e && e->grid == 32);
    menu::RaceRequest q;
    q.sequence = "solo_event", q.race = "am_x_m_many_0001", q.car = "civic_sir2_92";
    if (e) {
        CHECK(sim::ai::grid_places(events, *e, q) == 32);
        CHECK(sim::ai::grid_for(events, q, 1u).size() == 32);
    }
    // A 32-car result finishing 7th: every row is kept, no prize, the save's top-six counter is untouched.
    menu::RaceResult res;
    res.kind = menu::RaceResult::Kind::Event, res.race = "am_x_m_many_0001", res.finished = true;
    res.place = 6, res.time_ms = 60000, res.distance_m = 2000;
    for (int i = 0; i < 32; ++i) {
        menu::RaceResult::Finisher f;
        f.entry = i == 6 ? 0 : (i < 6 ? i + 1 : i);
        f.car = "civic_sir2_92", f.finished = true, f.time_ms = 60000 + u32(i) * 100;
        res.order.push_back(f);
    }
    const u32 counted = m.f->rt->game().rank_counts[6];
    CHECK(m.f->rt->race_finished(res) == 0);
    CHECK(menu::quick_work(m.f->rt->game()).rows.size() == 32);
    CHECK(menu::quick_work(m.f->rt->game()).get("playerGridNumber") == 6);
    CHECK(m.f->rt->game().rank_counts[6] == counted);
    CHECK(m.f->clean());

    // A championship with six requested opponents warns and stays at six cars; omitted `cars` stays at five opponents.
    gt3r::data::ModEventDef c;
    c.id = "champmany", c.title = "ChampMany", c.league = db::mod_event_league(db::ModEventHall::Beginner);
    c.championship = true;
    c.field = {{"civic_sir2_92", 0xFFFFFFFFu}};
    gt3r::data::ModEventRace cr;
    cr.course = "tsukuba", cr.laps = 1, cr.cars = 6;
    c.races = {cr, cr};
    ModEventFlow cm(*disc, "champmany", gt3r::data::format_mod_event(c));
    CHECK(cm.f->gt_mode_with_a_car());
    const std::shared_ptr<menu::GameNatives> cn = menu::natives_of(*cm.f->rt);
    const db::ModEventStatus* cs = nullptr;
    for (const db::ModEventStatus& s : cn->db().db->mod_events().statuses()) cs = &s;
    bool warned = false;
    if (cs) for (const std::string& w : cs->warnings) warned = warned || w.find("at most 5 opponents") != std::string::npos;
    CHECK(cs && cs->loaded() && warned);
    const ByteSpan cr1 = cm.row("am_x_m_champmany_0201");
    CHECK(cr1.size() > 0x3E && cr1[0x3E] == 6);
    CHECK(cm.f->clean());
}
