#include "menu_run_flow.h"
#include "event_paint_fixture.h"
#include "gt4r/race/car_liveries.h"
#include "gt4r/race/car_spec.h"
#include "gt4r/sim/ai/grid.h"

#include "gt4r/campaign/authoring.h"
#include "gt4r/campaign/edit_event.h"
#include "gt4r/campaign/library.h"
#include "gt4r/campaign/progress.h"
#include "gt4r/menu/campaign_menus.h"
#include "gt4r/menu/game_progress.h"
#include "gt4r/menu/no_card.h"
#include "gt4r/menu/save_editor.h"
#include "gt4r/formats/db/mod_events.h"
#include "gt4r/formats/db/race_events.h"
#include "gt4r/save/host_files.h"
#include "gt4r/save/save_edit.h"
#include "base/config.h"
#include "formats/png_writer.h"
#include "vfs/mod_archive.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <fstream>

namespace {
using namespace campaign;

struct CampaignFolder {
    std::string dir;
    explicit CampaignFolder(const std::string& id) : dir((std::filesystem::temp_directory_path() / ("gt4r_test_campaign_" + id)).string()) {
        host::remove_all(dir);
        host::make_dirs(dir + "/mods");
    }
    ~CampaignFolder() { host::remove_all(dir); }
    void put(const std::string& file, const std::string& text) {
        CHECK(host::make_dirs(file.substr(0, file.rfind('/'))));
        CHECK(put_text(file, text));
    }
};

struct CampaignDisc : CampaignFolder {
    gt3r::Vfs vfs;
    std::shared_ptr<const Catalog> catalog;
    std::string why;
    db::SpecDb database(std::shared_ptr<const Resolved> c = {}) {
        db::SpecDb db([this](const auto& path) { return vfs.read(path); }, [this](const auto& dir) { return vfs.list_dir(dir); });
        db.set_campaign(std::move(c));
        return db;
    }
    CampaignDisc(Disc& disc, const std::string& name) : CampaignFolder(name), vfs(&disc.volume()), catalog(Catalog::read(disc)) {}
    Manifest make(const std::string& name, Template kind, const Resolved* parent = nullptr) {
        auto m = create(dir + "/mods", name, name, *catalog, kind, parent, why);
        if (!m) std::printf("  create %s: %s\n", name.c_str(), why.c_str());
        CHECK(m);
        return m.value_or(Manifest{});
    }
    // Exercise the public ZIP installer in a fresh mods directory.
    std::shared_ptr<const Resolved> install(const Resolved& draft) {
        const auto path = dir + "/career.zip";
        const auto zip = export_zip(draft, why);
        if (zip.empty() || !host::write(path, zip)) return {};
        const auto archive = gt3r::ZipArchive::open(path, &why);
        if (!archive || !host::remove_all(dir + "/mods") || !host::make_dirs(dir + "/mods")) return {};
        const auto plan = gt3r::plan_mod_install(*archive, "career.zip", dir + "/mods", &why);
        if (!plan || !gt3r::install_mod_archive(*archive, *plan, dir + "/mods", dir + "/stage", nullptr, &why)) return {};
        vfs.scan_mods(dir + "/mods", nullptr);
        const auto installed = discover(vfs.mods(), catalog->disc);
        if (installed.size() != 1) return {};
        return read(installed.front());
    }
    std::shared_ptr<const Resolved> read(const Manifest& m, bool good = true) {
        vfs.scan_mods(dir + "/mods", nullptr);
        auto db = database();
        auto out = resolve(m, catalog, vfs.mods(), db);
        if (good && !out->playable())
            for (const auto& problem : out->notices) std::printf("  %s\n", problem.text().c_str());
        CHECK(out->playable() == good);
        return out;
    }
};

} // namespace

TEST(campaign_manifest_disc_keys_and_paths) {
    CampaignFolder f("manifest");
    gt3r::ModInfo mod;
    mod.id = "team", mod.root = f.dir + "/mods/team";
    DiscInfo d;
    d.serial = "SCUS_974.36", d.key = "SCUS-97436", d.version = "1.00";
    const auto root = mod.root + "/campaigns/cup";
    f.put(root + "/campaign.ini", "[campaign]\nformat = 1\nid = team.cup\nname = Test\ndiscs = scus-97436, SCUS-97328@1.01\n");
    auto m = read_manifest(root, mod, d);
    CHECK(m.problem.empty() && m.matches(d));
    d.mod = DiscMod::SpecII, d.key += "-SPEC-II";
    CHECK(!m.matches(d));
    auto list = discover({mod}, d);
    CHECK(list.size() == 1 && !list[0].problem.empty());
    Manifest spec = m;
    spec.discs = {d.key};
    CHECK(spec.matches(d));
    d.key = "SCUS-97436", d.mod = DiscMod::None;
    CHECK(!spec.matches(d));
    d.key = "SCUS-97328";
    CHECK(!m.matches(d));
    d.version = "1.01";
    CHECK(m.matches(d));
    d.game = Game::Prologue;
    CHECK(!m.matches(d));
    d.game = Game::GT4;
    CHECK(!valid_id("../bad") && !valid_id("bad/name") && !valid_id("Name") && valid_id("a.test-1"));
    CHECK(!relative_asset("pictures/../../my.ini") && !relative_asset("/tmp/a.png") && !relative_asset("C:\\test"));
    CHECK(relative_asset("pictures/grey car.png"));
    const std::string header = "[campaign]\nformat = 1\nid = team.cup\ndiscs = SCUS-97328";
    f.put(mod.root + "/campaigns/clone/campaign.ini", header);
    list = discover({mod}, d);
    CHECK(list.size() == 2 && list[0].problem.starts_with("Duplicate") && list[1].problem.starts_with("Duplicate"));
    f.put(root + "/campaign.ini", header + ", *");
    CHECK(!read_manifest(root, mod, d).problem.empty());
    f.put(root + "/campaign.ini", header + ", SCUS-97328@");
    CHECK(!read_manifest(root, mod, d).problem.empty());
    f.put(root + "/campaign.ini", "[campaign]\nformat = 2\nid = team.cup\ndiscs = SCUS-97328\n");
    CHECK(!read_manifest(root, mod, d).problem.empty());
    f.put(root + "/campaign.ini", "[campaign]\nformat = 1\nid = ../club\ndiscs = SCUS-97328\n");
    CHECK(!read_manifest(root, mod, d).problem.empty());
    f.put(root + "/campaign.ini", "[campaign]\nformat = 1\nid = club\n");
    CHECK(!read_manifest(root, mod, d).problem.empty());
}

TEST(campaign_event_prizes_are_separate_from_milestones) {
    auto catalog = std::make_shared<Catalog>();
    catalog->awards = {
        {"win.cup_0000.car", "win", "cup_0000", "car", "first", "3"},
        {"license.l0b.car", "license", "l0b", "car", "second", "-"},
        {"license.l0b.paper", "license", "l0b", "paper", "certificate", "-"},
        {"mission_1st.1-2.car", "mission_1st", "1,2", "car", "third", "-"},
        {"achievement.50.car", "achievement", "50", "car", "fourth", "-"},
    };
    Resolved c;
    c.catalog = catalog;
    auto& rules = c.rules;
    const auto& rows = catalog->awards;
    CHECK(!rows[0].milestone() && rows[1].milestone() && !rows[2].milestone() && rows[3].milestone() && rows[4].milestone());
    CHECK(!rules.includes(rows[1]) && !rules.includes(rows[3]) && !rules.includes(rows[4]));
    rules.licenses["b"] = {};
    rules.missions[mission_label(1)] = {};
    CHECK(rules.includes(rows[1]) && !rules.includes(rows[3]));
    rules.missions[mission_label(2)] = {};
    rules.disc = true;
    CHECK(rules.includes(rows[3]) && rules.includes(rows[4]));

    Event e;
    e.original = "cup_0001"; // the ticket names race 01, the win prize names group 00
    const auto original = c.prize_cars(e);
    CHECK(original.size() == 1 && original[0].car == "first" && original[0].paint == 2);
    rules.award_changes[rows[0].id] = "substitute";
    const auto changed = c.prize_cars(e);
    CHECK(changed.size() == 1 && changed[0].car == "substitute" && changed[0].paint == -1);
    CHECK(c.milestone_counts().changed == 0 && c.milestone_counts().active == 3);
    rules.award_changes[rows[1].id] = "none";
    rules.award_changes[rows[2].id] = "none";
    CHECK(c.milestone_counts().changed == 1 && c.milestone_counts().active == 2);
    rules.award_changes[rows[0].id] = "none";
    CHECK(c.prize_cars(e).empty());
    e.changes.set("event", "prize_car", "local");
    e.def.prize_cars = {{"local", 4}};
    CHECK(!e.inherits_prize(rows[0]));
    CHECK(c.prize_cars(e).front().car == "local");
    CHECK(rows[0].content == "first" && rows[0].paint() == 2);

    e.id = "cup";
    c.events.push_back(e);
    auto& bonus = rules.rewards.emplace_back();
    bonus.gate.conditions.push_back({Goal::Win, e.id});
    CHECK(c.bonus_event(bonus) == &c.events.front());
    CHECK(c.milestone_counts().custom == 0 && c.milestone_counts().active == 2);
    bonus.gate.conditions.push_back({Goal::License, "b"});
    CHECK(!c.bonus_event(bonus));
    CHECK(c.milestone_counts().custom == 1 && c.milestone_counts().active == 3);
    bonus.gate.conditions = {{Goal::Win, "missing"}};
    CHECK(!c.bonus_event(bonus) && c.milestone_counts().custom == 1);
}

TEST(campaign_progress_counts_and_reachability) {
    Resolved c;
    c.catalog = std::make_shared<Catalog>();
    c.rules.ending = true;
    for (std::string id : {"a", "b", "show"}) {
        Event e;
        e.id = id, e.file = id + ".ini", e.hall = "beginner";
        e.optional = id == "show";
        e.rounds.push_back({"r", {}, id + ".race"});
        c.events.push_back(e);
    }
    c.events[1].gate.conditions = {{Goal::Win, "a"}};
    std::map<std::string, u32> results;
    auto now = [&]() { return progress(c, [&](const auto& label) { return results[label]; }); };
    CHECK(now().permille() == 0 && !now().allows(c.events[1].gate));
    results["a.race"] = 0x0014FF02;
    CHECK(now().permille() == 500 && now().allows(c.events[1].gate));
    results["show.race"] = 0x000AFF02;
    CHECK(now().permille() == 500 && now().points == 30);
    results["b.race"] = 0xFF02;
    CHECK(now().permille() == 1000 && now().finished(c.rules));
    c.events[0].gate.conditions = {{Goal::Win, "b"}};
    check_progression(c);
    CHECK(!c.playable() && c.error().find("Unreachable") != std::string::npos);
    c.notices.clear();
    c.events[0].gate.any = true;
    c.events[0].gate.conditions.push_back({Goal::Win, "show"});
    check_progression(c);
    CHECK(c.playable());
    c.events[0].gate.conditions.push_back({Goal::Win, "removed"});
    check_progression(c);
    CHECK(!c.playable() && c.error().find("removed") != std::string::npos);
    c.events.clear();
    CHECK(now().permille() == 0 && !now().finished(c.rules));
}

TEST(campaign_disc_reference_templates) {
    if (!gt4_disc()) SKIP("set GT4R_DISC");
    for (const auto& d : test::discs()) {
        if (d->info().game != Game::GT4) continue;
        CampaignDisc f(*d, "template");
        f.put(f.dir + "/mods/other/events/unrelated.ini", "[event]\ntitle = Unrelated\n[race1]\ncourse = tsukuba\n");
        const auto m = f.make("copy", Template::Disc);
        if (m.root.empty()) return;
        const auto c = f.read(m);
        std::printf("  %s v%s: %zu entries, %zu stock lists\n", d->info().key.c_str(), d->info().version.c_str(), c->events.size(), c->dealers.size());
        CHECK(c->events.size() == f.catalog->events.size());
        CHECK(c->dealers.size() == f.catalog->stock.size());
        CHECK(c->rules.missions.size() == f.catalog->missions.size());
        CHECK(c->rules.licenses.size() == f.catalog->licenses.size());
        CHECK(c->rules.transfer);
        for (size_t i = 0; i < c->events.size() && i < f.catalog->events.size(); ++i) {
            const auto& e = c->events[i];
            const auto& original = f.catalog->events[i];
            CHECK(e.uses_original_codes() && e.item == original.code && e.hall == original.hall);
            CHECK(e.rounds.size() == original.rounds.size() && e.def.championship == original.championship);
            CHECK(host::size(m.root + "/" + e.file).value_or(10000) < 220);
        }
        for (const auto& stock : f.catalog->stock) {
            const auto* page = c->dealer(stock.maker + "_" + stock.page);
            CHECK(page && page->cars.size() == stock.cars.size());
            if (page && page->cars.size() == stock.cars.size())
                for (size_t i = 0; i < stock.cars.size(); ++i) CHECK(page->cars[i].car == stock.cars[i]);
        }
        auto db = f.database(c);
        CHECK(db.mod_events().empty());
        auto normal = f.database();
        CHECK(normal.mod_events().series().size() == 1);
        if (!c->playable()) continue;
        // A campaign copied from the disc still stores its event results by
        // stable ID. Exercise regional race aliases and shared dealer tickets.
        auto config = editor_config(*d);
        config.campaign = c;
        menu::SaveEditor editor([&](const auto& path) { return f.vfs.read(path); }, config);
        menu::GameState fresh;
        fresh.option_defaults(config.region);
        editor.start(fresh);
        size_t count = 0;
        for (const auto& list : editor.events()) count += list.events.size();
        CHECK(count == c->events.size());
        editor.win_all(true);
        CHECK(editor.state().race_units == fresh.race_units);
        for (const auto& [code, key] : c->records) CHECK(editor.state().mod_race_units.count(key));
        const auto zip = export_zip(*c, f.why);
        CHECK(!zip.empty() && host::write(f.dir + "/template.zip", zip));
        const auto archive = gt3r::ZipArchive::open(f.dir + "/template.zip", &f.why);
        CHECK(archive);
        if (archive) {
            CHECK(archive->entries().size() == c->events.size() + c->dealers.size() + 3);
            for (const auto& entry : archive->entries()) CHECK(entry.name.ends_with(".ini") && entry.size < 256);
            const auto plan = gt3r::plan_mod_install(*archive, "template.zip", f.dir + "/clean", &f.why);
            CHECK(plan && gt3r::install_mod_archive(*archive, *plan, f.dir + "/clean", f.dir + "/staging", nullptr, &f.why));
            gt3r::Vfs clean(&d->volume());
            clean.scan_mods(f.dir + "/clean", nullptr);
            const auto installed = discover(clean.mods(), d->info());
            CHECK(installed.size() == 1);
            if (installed.size() == 1) {
                auto copy = resolve(installed[0], f.catalog, clean.mods(), normal);
                CHECK(copy->playable() && copy->fingerprint == c->fingerprint);
            }
        }
        // A second dealer may share one event on the original disc.
        // Editing the primary entry must now separate their wins.
        for (const auto& alias : c->events) {
            if (alias.id == alias.original) continue;
            const auto* main = c->event(alias.original);
            CHECK(main && c->record_owner(alias) == main->id);
            if (!main) continue;
            const auto source = host::read_text(m.root + "/" + main->file).value_or("");
            f.put(m.root + "/" + main->file, source + "title = Separate cup\n");
            const auto edited = f.read(m);
            const auto* a = edited->event(alias.id);
            const auto* b = edited->event(main->id);
            CHECK(a && b && a->uses_original_codes() && !b->uses_original_codes());
            if (a && b) {
                CHECK(edited->record_owner(*a) != edited->record_owner(*b));
                CHECK(edited->record(a->rounds.front().code) != edited->record(b->rounds.front().code));
            }
            f.put(m.root + "/" + main->file, source);
        }
        auto child = f.make("child", Template::Campaign, c.get());
        auto inherited = f.read(child);
        CHECK(inherited->events.size() == c->events.size() && inherited->dealers.size() == c->dealers.size());
        CHECK(host::remove_all(m.root));
        auto missing = f.read(child, false);
        CHECK(missing->error().find("copy") != std::string::npos);
    }
}

namespace {

using script::Value;

menu::RaceResult campaign_win(const std::string& code, const std::string& series = {}) {
    menu::RaceResult r;
    r.race = code, r.score = 20, r.series = series, r.time_ms = 40000, r.distance_m = 1000;
    r.kind = series.empty() ? menu::RaceResult::Kind::Event : menu::RaceResult::Kind::Championship;
    for (int i = 0; i < 6; ++i) {
        menu::RaceResult::Finisher entry;
        entry.entry = i, entry.car = "civic_sir2_92", entry.finished = true, entry.time_ms = r.time_ms + i * 1000;
        r.order.push_back(entry);
    }
    return r;
}

s64 finish(menu::Runtime& rt, const std::string& race, const std::string& series = {}) {
    rt.game().race_session = {};
    rt.game().race_session.sequence = series.empty() ? "solo_event" : "championship";
    rt.game().race_session.best_place = 99;
    return rt.race_finished(campaign_win(race, series));
}

bool campaign_game(Flow& f) {
    if (!f.boot_to_title(true) || f.new_game().empty()) return false;
    auto& vm = f.rt->vm();
    const auto garage = vm.attribute(vm.lookup("main::game"), "garage");
    const Value add[] = {Value::string("civic_sir2_92"), Value::integer(0)};
    const Value ride[] = {vm.call(vm.attribute(garage, "addNewCar"), add)};
    vm.call(vm.attribute(garage, "changeRidingCar"), ride);
    return f.clean();
}

int entitled(menu::Runtime& rt) {
    auto& vm = rt.vm();
    vm.instructions = 0;
    auto list = vm.call(vm.lookup("GTmodeProject::PresentRoot::makeEntitledPresentListByProject"), {});
    return list.items() ? int(list.items()->size()) : -1;
}

} // namespace

TEST(campaign_save_editor_events_and_rewards) {
    Disc* disc = gt4_disc();
    if (!disc || test::online_test(*disc)) SKIP("set GT4R_DISC to a retail disc");
    CampaignDisc f(*disc, "editor");
    const auto m = f.make("club", Template::Empty);
    f.put(m.root + "/progression.ini", "[progression]\npreset = open\nmissions = 2\nrequired_missions = none\nlicenses = b\n"
                                      "[reward:extra]\ncar = civic_sir2_92\nrequires_win = tour\n");
    f.put(m.root + "/definitions/tour.ini", "[event]\ntitle = Track Tour\nchampionship = yes\nprize_cars = a112_abarth_79:0\n"
          "[field]\nopponents = civic_sir2_92\n[race1]\nid = east\ncourse = tsukuba\nlaps = 1\n[race2]\nid = west\ncourse = mini\nlaps = 2\n");
    f.put(m.root + "/events/tour.ini", event_reference("tour", "local:tour", "beginner", 1) + "[prize]\nrequires_win = again\n");
    f.put(m.root + "/events/first.ini", event_reference("am_sunday_0000", "disc:am_sunday_0000", "beginner", 2) + "prize_cars = none\n");
    f.put(m.root + "/events/copy.ini", event_reference("again", "disc:am_sunday_0000", "beginner", 3) + "title = Return Visit\nprize_cars = none\n");
    const auto c = f.read(m);
    if (!c->playable()) return;
    auto config = editor_config(*disc);
    config.campaign = c;
    menu::SaveEditor editor([&](const auto& path) { return f.vfs.read(path); }, config);
    menu::GameState fresh;
    fresh.option_defaults(config.region);
    fresh.username = "Driver", fresh.money = 5200;
    auto db = f.database(c);
    auto codes = save::database_codes(db);
    auto slots = Libraries(f.dir, disc->info()).library(m.id);
    const auto card = slots.new_card();
    CHECK(slots.open(card, codes).save_new(fresh, "Game Data") == save::Result::Ok);
    const auto place = save::edit_place(card, slots.product());
    CHECK(place);
    if (!place) return;
    auto doc = save::SaveDocument::open(*place, codes, slots.product());
    CHECK(doc);
    if (!doc) return;
    editor.start(doc->state);
    CHECK(editor.licenses().size() == 1 && editor.licenses()[0].category == "l0b");
    CHECK(editor.missions().size() == 1 && editor.missions()[0].label == "l0m0002");
    CHECK(editor.events().size() == 1 && editor.events()[0].events.size() == 3);
    if (editor.events().size() != 1 || editor.events()[0].events.size() != 3) return;
    const auto& events = editor.events()[0].events;
    const auto& tour = events[0];
    CHECK(tour.championship && tour.name == "Track Tour" && tour.races.size() == 2 && events[2].name == "Return Visit");
    if (tour.races.empty()) return;
    CHECK(editor.completion() == 0 && editor.presents_waiting() == 0 && editor.state().mod_race_units.empty());
    doc->state = editor.state();
    CHECK(!doc->changed());
    editor.set_won(tour, true);
    editor.set_score(tour.unit, 30);
    editor.set_score(tour.races[0].unit, 70);
    CHECK(editor.won(tour) && editor.aspec_points() == 100 && editor.completion() > 0);
    CHECK(editor.state().mod_race_units.count("title:tour") && editor.state().mod_race_units.count("round:tour/east"));
    CHECK(!editor.prize_eligible(tour) && !editor.prize_waiting(tour) && editor.presents_waiting() == 1);
    editor.all_prizes_waiting();
    CHECK(!editor.state().mod_race_units.count("reward:extra"));
    editor.set_won(events[2], true);
    CHECK(!editor.won(events[1]) && editor.won(events[2]) && editor.prize_waiting(tour));
    editor.win_all(true);
    CHECK(editor.completion() == 1000 && editor.state().race_units == fresh.race_units);
    CHECK(editor.presents_waiting() == 2 && editor.receive_presents() == 2 && editor.presents_waiting() == 0);
    CHECK(editor.state().mod_race_units.count("prize:tour") && editor.state().mod_race_units.count("reward:extra"));
    CHECK(editor.state().presents == fresh.presents);
    doc->state = editor.state();
    const auto written = doc->write("");
    CHECK(written.ok);
    if (!written.ok) std::printf("%s\n", written.message.c_str());
    menu::GameState loaded;
    CHECK(slots.open(card, codes).load(loaded) == save::Result::Ok);
    CHECK(loaded.garage_count() == 2 && loaded.mod_race_units == editor.state().mod_race_units);
    editor.start(loaded);
    CHECK(editor.won(tour) && editor.score(tour.unit) == 30 && editor.presents_waiting() == 0);
    editor.set_prize_waiting(tour, true);
    CHECK(editor.prize_waiting(tour) && entitled(editor.runtime()) == 1 && entitled(editor.runtime()) == 0);
    editor.win_all(false);
    CHECK(!editor.entered(tour) && editor.completion() == 0 && editor.aspec_points() == 0);
    editor.set_ending_seen(true);
    CHECK(editor.ending_seen() && editor.state().mod_race_units.count("ending"));
    editor.set_ending_seen(false);
    CHECK(!editor.ending_seen() && !editor.state().mod_race_units.count("ending"));
    for (const auto& p : editor.presents()) {
        editor.set_present_given(p, true);
        CHECK(editor.present_given(p) && editor.state().mod_race_units.count(p.claim));
        editor.set_present_given(p, false);
        CHECK(!editor.present_given(p) && !editor.state().mod_race_units.count(p.claim));
    }
    CHECK(editor.state().presents == fresh.presents);
    doc->state = editor.state();
    // Clearing results leaves the event car claimed by PresentRoot above.
    CHECK(doc->write("").ok);
    CHECK(doc->state.mod_race_units.size() == 1 && doc->state.mod_race_units.count("prize:tour"));
}

TEST(campaign_duplicate_cups_independent_rows_and_results) {
    Disc* disc = gt4_disc();
    if (!disc || test::online_test(*disc)) SKIP("set GT4R_DISC to a retail disc");
    CampaignDisc f(*disc, "duplicates");
    auto m = f.make("cup", Template::Empty);
    f.put(m.root + "/progression.ini", "[progression]\npreset = open\nmissions = none\nlicenses = none\n");
    f.put(m.root + "/events/first.ini", event_reference("am_sunday_0000", "disc:am_sunday_0000", "beginner", 1));
    f.put(m.root + "/events/copy.ini", event_reference("again", "disc:am_sunday_0000", "beginner", 2) +
          "title = Return Visit\nprize_cars = none\nrequires_win = am_sunday_0000\n[race:am_sunday_0001]\nlaps = 7\nprizes = 7400, 200\n");
    auto c = f.read(m);
    if (!c->playable()) return;
    CHECK(c->events.size() == 2);
    const auto& one = c->events.front();
    const auto& two = c->events.back();
    CHECK(one.uses_original_codes() && !two.uses_original_codes() && two.def.title == "Return Visit");
    auto database = f.database(c);
    db::RaceEvents events(database, [&](const auto& path) { return f.vfs.read(path); });
    for (size_t i = 0; i < one.rounds.size(); ++i) {
        auto source = events.event(one.rounds[i].code), copy = events.event(two.rounds[i].code);
        CHECK(source && copy);
        if (!source || !copy) return;
        if (i == 0) {
            CHECK(copy->laps == 7 && copy->prize[0] == 74 && copy->prize[1] == 2 && source->laps != copy->laps);
        } else CHECK(source->bytes == copy->bytes);
        CHECK(source->course == copy->course);
        CHECK(events.pool(*source).size() == events.pool(*copy).size());
    }
    Flow flow(*disc, "US", "", true, "", "", [&](const auto& path) -> std::optional<Bytes> {
        if (path == "textdata/raw/CustomRegulations/am_sunday") return Bytes{12, 34};
        if (path == "textdata/raw/TypicalOpponents/am_sunday") return Bytes{56, 78};
        return f.vfs.read(path);
    }, c);
    CHECK(campaign_game(flow));
    auto& rt = *flow.rt;
    CHECK(rt.reader()("textdata/raw/CustomRegulations/" + two.series) == Bytes({12, 34}));
    CHECK(rt.reader()("textdata/raw/TypicalOpponents/" + two.series) == Bytes({56, 78}));
    auto& vm = rt.vm();
    const auto n = menu::natives_of(rt);
    const auto all = vm.lookup("GTmodeProject::EventData::AllEvents");
    const auto hall = vm.lookup("GTmodeProject::EventData::BeginnerHallEvents");
    CHECK(all.items() && all.items()->size() == 1 && hall.items() && hall.items()->size() == 3);
    CHECK(vm.lookup("GTmodeProject::EventData::hondaEvents").is_nil());
    CHECK(n->mod_presents.size() == 1 && n->mod_presents[0] == "prize:am_sunday_0000");
    CHECK(menu::completion_permille(rt) == 0 && !menu::campaign_lock(*n, two).empty());
    flow.map_focus("BeginnerHall");
    flow.press({menu::Key::Accept});
    CHECK(flow.page() == "EventHallRoot");
    // The generated label must pass the same artwork check as the disc
    // ticket. Otherwise the menu falls back to the plain text layout.
    const auto ticket = [&](const std::string& series) {
        const Value path[] = {Value::string("image/gtmode/event/ticket/" + series + ".png")};
        return vm.call(vm.attribute(rt.update_context(), "existGpbBinary"), path).truthy();
    };
    CHECK(ticket(one.series) && ticket(two.series));
    CHECK(!c->automatic_picture("image/gtmode/event/ticket/" + two.series + ".png"));
    CHECK(!ticket("missing_campaign_ticket"));
    flow.press({menu::Key::Down, menu::Key::Accept});
    CHECK(flow.page() == "ConfirmDialog");
    flow.press({menu::Key::Accept});
    const auto before = menu::game_print(*n);
    for (const auto& r : one.rounds) finish(rt, r.code);
    CHECK(menu::game_print(*n) != before);
    const auto p = menu::campaign_progress(*n);
    CHECK(p.permille() == 500 && p.wins.count(one.id) && !p.wins.count(two.id) && p.points == 100);
    CHECK(menu::completion_permille(rt) == 500 && menu::campaign_lock(*n, two).empty());
    CHECK(entitled(rt) == 1 && entitled(rt) == 0);
    CHECK(finish(rt, two.rounds.front().code) == 7400);
    CHECK(menu::completion_permille(rt) == 600);
    for (const auto& r : two.rounds) finish(rt, r.code);
    CHECK(menu::completion_permille(rt) == 1000 && entitled(rt) == 0);
    CHECK(rt.game().mod_race_units.count("ending") && rt.game().option_int("can_watch_ending"));
    // An older campaign save can have pending places even after the prize was claimed.
    // The copy has no prize. Its cleared result and its better place must both survive.
    auto& units = rt.game().mod_race_units;
    auto& cleared = units.at(c->record(two.rounds.front().code));
    auto& better = units.at(c->record(two.rounds.back().code));
    cleared = 0xFF02; // best first, no pending place after Clear Results
    better = 0x0202;  // first on the ticket, third pending
    rt.start_project("gtmode");
    rt.settle();
    CHECK(cleared == 0xFF02 && better == 0x0F02);
    for (const auto& r : one.rounds) CHECK((units.at(c->record(r.code)) & 0xFFFF) == 0x0F02);
    CHECK(entitled(rt) == 0);
    CHECK(flow.clean());
}

// American-style Events normally uses compact tickets. Mix in the full-height generated
// artwork both between disc events and at the end, where the list clips to its window.
TEST(campaign_last_custom_ticket) {
    Disc* disc = gt4_disc();
    if (!disc || test::online_test(*disc)) SKIP("set GT4R_DISC to a retail disc");
    CampaignDisc f(*disc, "tickets");
    auto m = f.make("tickets", Template::Empty);
    f.put(m.root + "/progression.ini", "[progression]\npreset = open\nmissions = none\nlicenses = none\n");
    f.put(m.root + "/definitions/race.ini", "[event]\ntitle = Finale\n[field]\nopponents = civic_sir2_92\n[race1]\ncourse = tsukuba\nlaps = 1\n");
    int order = 0;
    for (const auto& e : f.catalog->events) {
        if (e.hall != "american") continue;
        f.put(m.root + "/events/" + e.placement + ".ini", event_reference(e.placement, "disc:" + e.code, e.hall, ++order));
        if (order == 1) f.put(m.root + "/events/middle.ini", event_reference("middle", "local:race", e.hall, ++order));
    }
    f.put(m.root + "/events/last.ini", event_reference("last", "local:race", "american", order + 1));
    const auto c = f.read(m);
    if (!c->playable()) return;
    Flow flow(*disc, "US", "", true, "", "", [&](const auto& path) { return f.vfs.read(path); }, c);
    CHECK(campaign_game(flow));
    const auto* hall = f.catalog->hall("american");
    CHECK(hall);
    if (!hall) return;
    flow.map_focus(hall->header);
    flow.press({menu::Key::Accept});
    CHECK(flow.page() == "EventHallRoot");
    for (int i = 0; i < order; ++i) flow.press({menu::Key::Down});
    flow.frames(60);
    const auto* last = flow.rt->focused();
    const auto* box = last ? last->parent_widget() : nullptr;
    CHECK(box && box->children.size() == size_t(order + 1));
    if (!box || box->children.empty()) return;
    CHECK(box->index() == order && box->children.back().get() == last);
    const auto view = box->screen_rect();
    float bottom = 0;
    for (const auto& row : box->children) {
        const auto ticket = row->child("Ticket");
        CHECK(ticket);
        if (!ticket) return;
        const auto rect = ticket->screen_rect();
        CHECK(row->screen_rect().h == rect.h);
        if (row != box->children.front()) CHECK(rect.y == bottom + box->data.number("spacing"));
        bottom = rect.y + rect.h;
    }
    CHECK(bottom == view.y + view.h);
    CHECK(flow.clean());
}

// Spec II 1.10 lets a licensed driver start the series with zero event wins.
TEST(campaign_spec_ii_world_championship) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs GT4 Spec II");
    CampaignDisc f(*disc, "spec_world");
    const auto m = f.make("world", Template::Disc);
    const auto c = f.read(m);
    if (!c->playable()) return;
    const auto* world = c->event(c->rules.world);
    CHECK(world && world->hall == "extreme" && world->gate.empty());
    if (!world) return;
    CHECK(!Progress{}.allows(*world, c->rules));
    Flow flow(*disc, "US", f.dir + "/game", true, "", "", [&](const auto& path) { return f.vfs.read(path); }, c);
    menu::ProgressPlan plan;
    plan.event_lists.clear();
    plan.cars = {{"r390_race_98", 0}};
    auto& rt = *flow.rt;
    const auto report = menu::play_progress(rt, plan);
    CHECK(report.ok);
    if (!report.ok) return;
    const auto p = menu::campaign_progress(*menu::natives_of(rt));
    CHECK(p.wins.empty() && p.permille() == 0 && p.allows(*world, c->rules) && !p.finished(c->rules));
    flow.map_focus("ExtremeHall");
    flow.press({menu::Key::Accept, menu::Key::Accept});
    CHECK(flow.page() == "EventInfoDialog");
    for (int i = 0; i < 6 && !rt.race_request(); ++i) flow.press({menu::Key::Accept});
    const auto request = rt.race_request();
    CHECK(request && request->race == world->item && request->sequence == "championship");
    CHECK(flow.clean());

    // An author can still require an event win on the championship ticket.
    Draft draft(m);
    auto doc = draft.open(world->file);
    doc.set("event", "requires_win", "am_sunday_0000");
    CHECK(draft.put(world->file, doc, f.why));
    const auto edited = f.read(m);
    const auto* locked = edited->event(world->id);
    CHECK(locked && !p.allows(*locked, edited->rules));
}

// The World Championship starts Extreme in Spec II and ends Professional on retail.
TEST(campaign_hall_lock_text) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC");
    CampaignDisc f(*disc, "hall_text");
    const auto m = f.make("world", Template::Disc);
    if (test::spec_ii(*disc)) {
        // Recreate the long list explicitly on a disc that doesn't require it.
        std::vector<std::string> wins;
        for (const auto& e : f.catalog->events)
            if (e.hall == "beginner" || e.hall == "professional") wins.push_back(e.placement);
        f.put(m.root + "/progression.ini", "[progression]\npreset = disc\n[hall:extreme]\nrequire = none\n[world]\nrequires_win = " + join(wins) + "\n");
    }
    const auto c = f.read(m);
    if (!c->playable()) return;
    const auto* world = c->event(c->rules.world);
    CHECK(world && world->gate.conditions.size() > 2);
    if (!world || world->gate.conditions.size() <= 2) return;
    Flow flow(*disc, "US", "", true, "", "", [&](const auto& path) { return f.vfs.read(path); }, c);
    CHECK(campaign_game(flow));
    auto& rt = *flow.rt;
    flow.map_focus(f.catalog->hall(world->hall)->header);
    flow.press({menu::Key::Accept});
    CHECK(flow.page() == "EventHallRoot");
    if (flow.page() != "EventHallRoot") return;
    const auto info = rt.current_page()->child("info");
    const auto tip = flow.widget("tip");
    CHECK(info && tip);
    if (!info || !tip) return;
    for (const auto& e : c->events) {
        if (e.hall != world->hall) continue;
        if (e.id == world->id) break;
        flow.press({menu::Key::Down});
    }
    flow.frames(60);
    auto& natives = *menu::natives_of(rt);
    const auto why = menu::campaign_lock(natives, *world);
    int beginner = 0, professional = 0;
    for (const auto& e : c->events) {
        if (e.optional || e.id == world->id) continue;
        if (e.hall == "beginner") ++beginner;
        if (e.hall == "professional") ++professional;
    }
    CHECK(why == "Required wins remaining\nBeginner  " + std::to_string(beginner) + "     Professional  " + std::to_string(professional));
    const auto description = tip->data.text("value");
    const auto event_info = rt.translate(rt.vm().lookup("GTmodeProject::EventHallRoot"), "EventInfo", world->series);
    CHECK(!event_info.empty() && event_info != world->series && description.find(event_info) != std::string::npos);
    const auto header = info->data.text("text");
    CHECK(!header.empty() && header != why);
    flow.press({menu::Key::Accept});
    CHECK(flow.page() == "ConfirmDialog" && flow.text_of("message") == why);
    const auto message = flow.widget("message");
    CHECK(message && message->data.number("multiline") != 0);
    CHECK(info->data.text("text") == header && tip->data.text("value") == description);
    flow.press({menu::Key::Accept});
    flow.frames(60);
    CHECK(flow.page() == "EventHallRoot" && info->data.text("text") == header && tip->data.text("value") == description);
    flow.press({test::spec_ii(*disc) ? menu::Key::Down : menu::Key::Up});
    flow.frames(60);
    CHECK(flow.page() == "EventHallRoot" && info->data.text("text") == header && tip->data.text("value") != description);
    // Saving the requirements explicitly must keep the summary. An "any"
    // rule, on the other hand, must not imply that both wins are needed.
    auto edited = *world;
    edited.gate_set = true;
    CHECK(menu::campaign_lock(natives, edited) == why);
    edited.gate.conditions.resize(2);
    edited.gate.any = true;
    CHECK(menu::campaign_lock(natives, edited).find(" or ") != std::string::npos);
    const auto* first = c->event(edited.gate.conditions.front().id);
    const auto* second = c->event(edited.gate.conditions.back().id);
    CHECK(first && second);
    if (!first || !second) return;
    for (const auto& r : first->rounds) finish(rt, r.code);
    CHECK(menu::campaign_lock(natives, edited).empty());
    edited.gate.any = false;
    CHECK(menu::campaign_lock(natives, edited) == "Win " + second->title(*c->catalog));
    CHECK(flow.clean());
}

TEST(campaign_spec_ii_home_from_extreme) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs GT4 Spec II");
    using menu::Key;
    CampaignDisc f(*disc, "extreme_home");
    const auto m = f.make("home", Template::Disc);
    f.put(m.root + "/progression.ini", "[progression]\npreset = disc\n[hall:extreme]\nrequire = none\n[world]\nrequire = none\n");
    const auto c = f.read(m);
    if (!c->playable()) return;
    Flow flow(*disc, "US", "", true, "", "", [&](const auto& path) { return f.vfs.read(path); }, c);
    CHECK(campaign_game(flow));
    flow.map_focus("ExtremeHall");
    flow.press({Key::Accept});
    CHECK(flow.page() == "EventHallRoot" && flow.rt->focused());
    if (!flow.rt->focused()) return;
    // Keep the hovered ticket alive even after the hall removes its children.
    const auto ticket = flow.rt->focused()->self();
    CHECK(ticket->name == "EventItem");
    flow.press({Key::Select});
    CHECK(flow.page() == "QuickMenuPopup" && flow.focus_on("Home"));
    flow.press({Key::Accept});
    flow.frames(60);
    flow.rt->settle();
    CHECK(flow.page() == "HomeRoot");
    CHECK(flow.clean());
}

TEST(campaign_spec_ii_hall_jumps) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs GT4 Spec II");
    using menu::Key;
    CampaignDisc f(*disc, "hall_jumps");
    const auto m = f.make("switch", Template::Disc);
    for (const auto& e : f.catalog->events)
        if (e.hall == "endurance") CHECK(host::remove(m.root + "/events/" + e.placement + ".ini"));
    f.put(m.root + "/progression.ini", "[progression]\npreset = open\n[hall:professional]\nrequires_completion = 50\n");
    const auto c = f.read(m);
    if (!c->playable()) return;
    Flow flow(*disc, "US", "", true, "", "", [&](const auto& path) { return f.vfs.read(path); }, c);
    CHECK(campaign_game(flow));
    flow.map_focus("BeginnerHall");
    flow.press({Key::Accept});
    auto& rt = *flow.rt;
    const auto jump = [&](const char* hall) {
        flow.press({Key::Select});
        CHECK(flow.page() == "QuickMenuPopup" && flow.focus_on("EventHall"));
        flow.press({Key::Accept});
        CHECK(flow.page() == "EventHallPopup" && flow.focus_on(hall));
        flow.press({Key::Accept});
        flow.frames(60);
        rt.settle();
    };
    // These jumps used to fill the menu stack partway through the fifth destination.
    for (const char* hall : {"American", "Japanese", "Rally", "European", "Extreme", "Beginner", "American", "Rally"}) {
        jump(hall);
        const auto* focus = rt.focused();
        const auto info = focus ? focus->find("event_info") : nullptr;
        const auto* event = info ? c->by_code(rt.vm().attribute(info->value, "race_code").to_string()) : nullptr;
        CHECK(flow.page() == "EventHallRoot" && event && event->hall == gt3r::to_lower(hall));
        CHECK(rt.game().menu_stack.size() == 4);
    }
    const auto stack = rt.game().menu_stack;
    // A locked hall, an empty hall and omitted missions all leave the return route intact.
    for (const char* unavailable : {"Professional", "Endurance", "Mission"}) {
        jump(unavailable);
        CHECK(flow.page() == "ConfirmDialog" && rt.game().menu_stack == stack);
        flow.press({Key::Accept, Key::Cancel, Key::Cancel});
        CHECK(flow.page() == "EventHallRoot" && rt.game().menu_stack == stack);
    }
    flow.press({Key::Cancel});
    CHECK(flow.page() == "TopRoot" && rt.game().menu_stack.empty());
    CHECK(flow.clean());
}

TEST(campaign_private_events_rules_and_dependent_rewards) {
    Disc* disc = gt4_disc();
    if (!disc || test::online_test(*disc)) SKIP("set GT4R_DISC to a retail disc");
    CampaignDisc f(*disc, "private");
    auto m = f.make("short", Template::Empty);
    f.put(m.root + "/progression.ini", "[progression]\npreset = open\nmissions = 2\nrequired_missions = none\nlicenses = b\nstarting_credits = 3000\n"
                                     "[ending]\nrequires_win = first\n[reward:extra]\ncar = civic_sir2_92\nrequires_win = last\nrepeat = yes\n");
    f.put(m.root + "/definitions/race.ini", "[event]\ntitle = Test Cup\nprizes = 2500\nprize_cars = a112_abarth_79:0\n"
                                           "[field]\nopponents = civic_sir2_92\n[race1]\nid = race_day\ncourse = tsukuba\nlaps = 1\n");
    f.put(m.root + "/events/first.ini", event_reference("first", "local:race", "beginner", 1) + "[prize]\nrequires_win = last\n");
    f.put(m.root + "/events/last.ini", event_reference("last", "local:race", "beginner", 2) + "title = Finale\nrequires_completion = 50\nprize_cars = none\n");
    f.put(m.root + "/events/show.ini", event_reference("show", "local:race", "professional", 3) + "optional = yes\nprize_cars = none\n");
    auto c = f.read(m);
    if (!c->playable()) return;
    Flow flow(*disc, "US", "", true, "", "", [&](const auto& path) { return f.vfs.read(path); }, c);
    CHECK(campaign_game(flow));
    auto& rt = *flow.rt;
    auto n = menu::natives_of(rt);
    const auto& first = *c->event("first");
    const auto& last = *c->event("last");
    CHECK(menu::campaign_progress(*n).goals == 2);
    CHECK(menu::campaign_lock(*n, last) == "Reach 50%");
    CHECK(finish(rt, first.item) == 2500);
    CHECK(rt.game().mod_race_units.count("round:first/race_day") && rt.game().option_int("can_watch_ending"));
    finish(rt, first.item);
    finish(rt, c->event("show")->item);
    CHECK(menu::completion_permille(rt) == 500 && entitled(rt) == 0);
    CHECK(menu::campaign_lock(*n, last).empty());
    finish(rt, last.item);
    CHECK(menu::completion_permille(rt) == 1000);
    CHECK(entitled(rt) == 2 && entitled(rt) == 0);
    CHECK(rt.game().mod_race_units.count("reward:extra") && rt.game().mod_race_units.count("prize:first"));
    finish(rt, c->event("show")->item);
    finish(rt, first.item);
    CHECK(entitled(rt) == 0);
    finish(rt, last.item);
    CHECK(entitled(rt) == 1 && entitled(rt) == 0);
    flow.map_focus("BeginnerHall");
    flow.press({menu::Key::Accept, menu::Key::Down, menu::Key::Accept});
    CHECK(flow.page() == "EventInfoDialog" && flow.text_of("label") == "Finale");
    for (int i = 0; i < 6 && !rt.race_request(); ++i) flow.press({menu::Key::Accept});
    const auto request = rt.race_request();
    CHECK(request && request->race == last.item && request->course == "tsukuba");
    if (request) {
        auto app_db = f.database(c);
        const db::RaceEvents rows(app_db, [&](const auto& path) { return f.vfs.read(path); });
        const auto actual = rows.event(request->race);
        CHECK(actual && (request->laps > 0 ? request->laps : menu::laps_without_request(rt.game(), request->sequence, false, actual->laps)) == 1);
    }
    CHECK(flow.clean());
}

TEST(campaign_disc_opening_matches_original) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC");
    CampaignDisc f(*disc, "parity");
    auto c = f.read(f.make("base", Template::Disc));
    if (!c->playable()) return;
    menu::ProgressPlan plan;
    plan.cars = {{"civic_sir2_92", 0}};
    plan.event_lists = {"BeginnerHallEvents"};
    plan.licenses = {"l0b"};
    plan.license_result = "bronze";
    plan.events_not_won.clear();
    std::vector<std::string> records;
    for (bool copy : {false, true}) {
        const auto root = f.dir + (copy ? "/base" : "/original");
        Flow flow(*disc, "US", root, true, "", "", [&](const auto& path) { return f.vfs.read(path); }, copy ? c : nullptr);
        auto& rt = *flow.rt;
        const auto report = menu::play_progress(rt, plan);
        if (!report.ok) std::printf("  career error: %s\n", report.error.c_str());
        CHECK(report.ok && flow.clean());
        if (!report.ok) continue;
        auto& vm = rt.vm();
        auto n = menu::natives_of(rt);
        const auto& g = rt.game();
        std::string record = std::to_string(menu::completion_permille(rt)) + "/" + std::to_string(g.today);
        for (auto name : {"canEntryGTWorldChamp", "canEntryEndurance", "canEntryExtreme"})
            record += vm.call(vm.lookup(std::string("GTmodeProject::") + name), {}).truthy() ? "/Y" : "/N";
        for (const auto& car : g.garage)
            if (car.used) record += "/" + car.car;
        std::printf("  %s opening %s\n", copy ? "copy" : "disc", record.c_str());
        records.push_back(record);
        auto card = n->library().open(n->card().card(), n->codes());
        menu::GameState loaded;
        CHECK(card.load(loaded) == save::Result::Ok);
        CHECK(loaded.garage_count() == g.garage_count() && loaded.money == g.money);
        if (copy) {
            CHECK(loaded.mod_race_units.count("round:am_sunday_0000/am_sunday_0001"));
            CHECK(menu::campaign_progress(*n).licenses.count("b"));
        }
    }
    CHECK(records.size() == 2 && records.front() == records.back());
}

namespace {

using Key = menu::Key;

std::string used_text(Flow& f, const std::string& name) {
    auto* focus = f.rt->focused();
    const auto w = focus ? focus->child(name) : nullptr;
    return w ? w->data.text("text") : "";
}

int mileage_of(Flow& f) {
    if (!f.rt->focused()) return -1;
    auto& vm = f.rt->vm();
    auto car = vm.attribute(Value::of(script::Kind::Object, f.rt->focused()->self()), "gcar");
    return car.is_nil() ? -1 : vm.integer(vm.attribute(car, "odometer"));
}

bool used_cars(Flow& f) {
    if (f.page() != "TopRoot") return false;
    f.map_focus("UsedCarAsia");
    f.press({Key::Accept});
    if (f.page() == "ConfirmDialog") f.press({Key::Accept});
    return f.page() == "UsedCarRoot" && f.focus() == "Item";
}

} // namespace

TEST(campaign_dealer_price_purchase_and_unlock) {
    Disc* disc = gt4_disc();
    if (!disc || test::spec_ii(*disc)) SKIP("set GT4R_DISC to a disc with undiscounted prices");
    CampaignDisc f(*disc, "sales");
    auto m = f.make("sales", Template::Empty);
    f.put(m.root + "/progression.ini", "[progression]\npreset = open\nused = none\nstarting_credits = 5200\n");
    f.put(m.root + "/events/opener.ini", event_reference("opener", "disc:am_sunday_0000", "beginner", 1));
    f.put(m.root + "/dealers/start.ini", dealer_reference("start", "none", "alfaromeo", "new") +
          "cars = civic_sir2_92, a112_abarth_79\n[offer:civic_sir2_92]\nprice = 1600\n[offer:a112_abarth_79]\nprice = 2500\nrequires_win = opener\n");
    f.put(m.root + "/dealers/later.ini", dealer_reference("later", "disc:alfaromeo.legendary", "alfaromeo", "legendary") +
          "requires_win = opener\n");
    auto c = f.read(m);
    if (!c->playable()) return;
    Flow flow(*disc, "US", f.dir + "/game", true, "", "", [&](const auto& path) { return f.vfs.read(path); }, c);
    CHECK(flow.boot_to_title(true) && !flow.new_game().empty());
    auto& rt = *flow.rt;
    auto& game = rt.game();
    std::printf("  start %s %lld\n", flow.page().c_str(), (long long)game.money);
    CHECK(game.money == 5200);
    if (flow.page() != "TopRoot") return;
    const auto names = rt.vm().lookup("GTmodeProject::NewCarData::alfaromeo_carlist");
    CHECK(names.items() && names.items()->size() == 2 && names.items()->front().to_string() == "civic_sir2_92");
    CHECK(rt.vm().lookup("GTmodeProject::NewCarData::honda_carnum").i == 0);
    flow.map_focus("DealerItaly");
    flow.press({Key::Accept});
    CHECK(flow.focus_on("alfaromeo"));
    flow.press({Key::Accept});
    CHECK(flow.page() == "DealerRoot" && flow.focus_on("Legend"));
    flow.press({Key::Accept});
    CHECK(flow.page() == "ConfirmDialog");
    flow.press({Key::Accept});
    CHECK(flow.page() == "DealerRoot" && flow.focus_on("New"));
    flow.press({Key::Accept});
    CHECK(flow.page() == "BuyCarRoot" && rt.vm().lookup("GTmodeProject::BuyCarRoot::current_car").to_string() == "civic_sir2_92");
    if (flow.page() != "BuyCarRoot") return;
    flow.press({Key::Right, Key::Accept});
    CHECK(flow.page() == "ConfirmDialog");
    flow.press({Key::Accept, Key::Left});
    CHECK(flow.page() == "BuyCarRoot");
    flow.press({Key::Accept, Key::Accept, Key::Accept});
    CHECK(flow.page() == "BuyCarDialog");
    flow.press({Key::Right, Key::Accept, Key::Accept, Key::Accept});
    std::printf("  bought %s %s %lld\n", flow.page().c_str(), game.garage[0].car.c_str(), (long long)game.money);
    CHECK(game.garage_count() == 1 && game.garage[0].car == "civic_sir2_92" && game.money == 3600);
    for (int i = 0; i < 5 && flow.page() != "DealerRoot" && flow.page() != "TopRoot"; ++i) flow.press({Key::Cancel});
    for (const auto& race : c->event("opener")->rounds) finish(rt, race.code);
    if (flow.page() == "TopRoot") {
        flow.map_focus("DealerItaly");
        flow.press({Key::Accept});
        CHECK(flow.focus_on("alfaromeo"));
        flow.press({Key::Accept});
    }
    CHECK(flow.page() == "DealerRoot" && flow.focus_on("Legend"));
    flow.press({Key::Accept});
    CHECK(flow.page() == "BuyCarRoot" && rt.vm().lookup("GTmodeProject::BuyCarRoot::current_type").to_string() == "legend");
    CHECK(flow.clean());
}

TEST(campaign_used_car_weeks_and_sold_slots) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC");
    CampaignDisc f(*disc, "used");
    auto m = f.make("used", Template::Empty);
    f.put(m.root + "/events/opener.ini", event_reference("opener", "disc:am_sunday_0000", "beginner", 1));
    f.put(m.root + "/progression.ini", "[progression]\npreset = open\nused = none\nstarting_credits = 20000\n");
    f.put(m.root + "/used/0.ini", "[week]\nsource = none\n[offer:67]\nlot = 0\ncar = civic_sir2_92\npaint = 0\nmileage = 765\nprice = 3456\n"
                                "[offer:243]\nlot = 0\ncar = civic_sir2_92\npaint = 1\nmileage = 12345\nprice = 2100\n");
    f.put(m.root + "/used/1.ini", "[week]\nsource = none\n[offer:243]\nlot = 0\ncar = a112_abarth_79\nmileage = 15000\nprice = 3450\n");
    auto c = f.read(m);
    if (!c->playable()) return;
    Flow flow(*disc, "US", f.dir + "/career", true, "", "", [&](const auto& path) { return f.vfs.read(path); }, c);
    CHECK(flow.boot_to_title(true) && !flow.new_game().empty());
    auto& rt = *flow.rt;
    auto& g = rt.game();
    CHECK(g.money == 20000);
    CHECK(used_cars(flow));
    if (flow.page() != "UsedCarRoot") return;
    std::printf("  sale %s %s %d\n", used_text(flow, "Name").c_str(), used_text(flow, "Price").c_str(), mileage_of(flow));
    CHECK(mileage_of(flow) == 765000);
    if (disc->info().region == "us") CHECK(used_text(flow, "Price").find("3,456") != std::string::npos);
    flow.press({Key::Down});
    CHECK(mileage_of(flow) == 12345000);
    flow.press({Key::Accept, Key::Accept, Key::Right, Key::Accept, Key::Accept, Key::Accept});
    std::printf("  sale result %s %s %lld sold %08x/%08x\n", flow.page().c_str(), g.garage[0].car.c_str(), (long long)g.money, g.used_sold[0], g.used_sold[7]);
    CHECK(flow.page() == "UsedCarRoot" && g.garage_count() == 1 && g.money == 17900);
    CHECK(g.garage[0].record && g.garage[0].record->odometer() == 12345000);
    CHECK(g.used_sold[0] == 0 && g.used_sold[7] == (1u << 19));
    flow.press({Key::Cancel});
    const auto n = menu::natives_of(rt);
    CHECK(n->write_game("Used cars") == save::Result::Ok);
    const auto old = g.used_sold;
    g.used_sold = {}, g.money = 0;
    CHECK(n->load_game() == save::Result::Ok && old == g.used_sold && g.money == 17900);
    CHECK(used_cars(flow));
    if (flow.page() != "UsedCarRoot") return;
    flow.press({Key::Up});
    CHECK(rt.focused() && rt.focused()->find("soldout") && !rt.focused()->find("soldout")->value.truthy());
    flow.press({Key::Down});
    CHECK(rt.focused() && rt.focused()->find("soldout") && rt.focused()->find("soldout")->value.truthy());
    flow.press({Key::Cancel});
    g.today = menu::GameState::kFirstDay + 7;
    CHECK(used_cars(flow));
    CHECK(mileage_of(flow) == 15000000 && !g.used_sold[7] && g.used_week == 1);
    CHECK(flow.clean());
}

TEST(campaign_filtered_stock_preserves_mileage) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC");
    CampaignDisc f(*disc, "week");
    auto m = f.make("week", Template::Empty);
    f.put(m.root + "/events/opener.ini", event_reference("opener", "disc:am_sunday_0000", "beginner", 1));
    f.put(m.root + "/used/0.ini", "[week]\nsource = disc\n[offer:0]\nremove = yes\n");
    auto c = f.read(m);
    if (!c->playable()) return;
    int stock = 0;
    for (bool custom : {false, true}) {
        Flow flow(*disc, "US", "", true, "", "", [&](const auto& path) { return f.vfs.read(path); }, custom ? c : nullptr);
        CHECK(flow.boot_to_title(true) && !flow.new_game().empty() && used_cars(flow));
        if (flow.page() != "UsedCarRoot") return;
        if (!custom) flow.press({Key::Down});
        std::printf("  row %s %s %d\n", custom ? "filtered" : "original", used_text(flow, "Name").c_str(), mileage_of(flow));
        if (!custom) stock = mileage_of(flow);
        else CHECK(stock > 0 && stock == mileage_of(flow));
        CHECK(flow.clean());
    }
}

TEST(campaign_missions_and_license_selection) {
    Disc* disc = gt4_disc();
    if (!disc || test::online_test(*disc)) SKIP("set GT4R_DISC to a retail disc");
    CampaignDisc f(*disc, "school");
    auto m = f.make("school", Template::Empty);
    f.put(m.root + "/progression.ini", "[progression]\npreset = open\nmissions = 2, 4\nlicenses = a\nrequired_licenses = all\n"
                                     "[mission:4]\nrequires_mission = 2\n[license:a]\nrequires_mission = 2\n");
    auto c = f.read(m);
    if (!c->playable()) return;
    for (bool license : {false, true}) {
        Flow flow(*disc, "US", "", true, "", "", [&](const auto& path) { return f.vfs.read(path); }, c);
        CHECK(campaign_game(flow));
        if (flow.page() != "TopRoot") return;
        auto& rt = *flow.rt;
        auto n = menu::natives_of(rt);
        CHECK(menu::campaign_progress(*n).goals == 3);
        flow.map_focus(license ? "License" : "Mission");
        flow.press({Key::Accept});
        auto idx = [&] {
            const auto attr = rt.focused() ? rt.focused()->find("idx") : nullptr;
            return attr ? rt.vm().integer(attr->value) : -1;
        };
        std::printf("  school %s [%s] idx %d\n", flow.page().c_str(), flow.focus().c_str(), idx());
        if (license) {
            CHECK(flow.page() == "LicenseRoot" && flow.focus() == "l0a");
            CHECK(rt.current_page()->child("l0b") && !rt.current_page()->child("l0b")->shown());
            flow.press({Key::Accept});
            CHECK(flow.page() == "ConfirmDialog");
            const int unit = n->db().race_unit("l0m0002");
            CHECK(unit >= 0);
            if (unit < 0) return;
            rt.game().race_units[size_t(unit)] = 0x0001FF02;
            CHECK(menu::completion_permille(rt) == 333);
            flow.press({Key::Accept, Key::Accept, Key::Accept});
            const auto request = rt.race_request();
            CHECK(request && request->race == "l0a0001");
        } else {
            CHECK(flow.page() == "MissionRoot" && idx() == 2);
            flow.press({Key::Down});
            CHECK(idx() == 4);
            flow.press({Key::Accept});
            CHECK(flow.page() == "ConfirmDialog" && !rt.race_request());
            flow.press({Key::Accept, Key::Up, Key::Accept});
            const auto request = rt.race_request();
            CHECK(request && request->race == "l0m0002");
        }
        std::printf("  school entered %s %s [%s] %s\n", rt.race_request() ? rt.race_request()->race.c_str() : "-", flow.page().c_str(), flow.focus().c_str(), flow.text_of("message").c_str());
        CHECK(flow.clean());
    }
}

namespace {

bool collect_prizes(Flow& flow, Sequence& q, bool next) {
    auto& rt = *flow.rt;
    rt.start_project(q.project);
    rt.settle();
    for (int j = 0; j < 2 && flow.page() == "PrizeRoot"; ++j) {
        for (int k = 0; k < 12000 && flow.page() == "PrizeRoot"; ++k) {
            const auto ok = rt.current_page()->child("OK");
            if (ok && ok->visible() && flow.focus() == "OK") break;
            rt.update();
        }
        rt.settle();
        flow.press({Key::Accept});
    }
    if (flow.page() != "AfterRoot" || !flow.focus_on(next ? "Next" : "Exit")) return false;
    flow.press({Key::Accept});
    return rt.finished() && q.work().take_command() == (next ? "COMMAND_NEXT_RACE" : "COMMAND_EXIT");
}

// Play the opener in an installed copy and close the game before a
// compatible update. The championship lives in the Beginner Hall.
bool play_opener(Disc& disc, CampaignDisc& f, const std::shared_ptr<const Resolved>& c, const std::string& root) {
    Flow flow(disc, "US", root, true, "", "", [&](const auto& path) { return f.vfs.read(path); }, c);
    if (!flow.boot_to_title(true) || flow.new_game().empty() || flow.page() != "TopRoot") return false;
    auto& rt = *flow.rt;
    const auto n = menu::natives_of(rt);
    CHECK(rt.game().money == 5200 && rt.game().garage_count() == 0 && !menu::campaign_lock(*n, *c->event("tour")).empty());
    flow.map_focus("DealerItaly");
    flow.press({Key::Accept});
    if (!flow.focus_on("alfaromeo")) return false;
    flow.press({Key::Accept});
    if (!flow.focus_on("New")) return false;
    flow.press({Key::Accept, Key::Accept, Key::Accept, Key::Accept, Key::Right, Key::Accept, Key::Accept, Key::Accept});
    for (int i = 0; i < 6 && flow.page() != "TopRoot"; ++i) flow.press({Key::Cancel});
    CHECK(rt.game().money == 3600 && rt.game().garage_count() == 1 && rt.game().riding_car == 0);
    flow.map_focus("ProfessionalHall");
    for (int i = 0; i < 7 && !rt.race_request(); ++i) flow.press({Key::Accept});
    const auto request = rt.race_request();
    if (!request || request->race != c->event("opening")->rounds.front().code) return false;
    Sequence q(flow, *request);
    q.fill();
    if (q.menus({Key::Accept}) != "COMMAND_START") return false;
    CHECK(q.ran(q.result(0)) == 1000);
    if (!collect_prizes(flow, q, false) || !q.leave()) return false;
    for (int i = 0; i < 6 && flow.page() != "TopRoot"; ++i) flow.press({Key::Cancel});
    CHECK(rt.game().money == 4600 && menu::campaign_lock(*n, *c->event("tour")).empty());
    flow.map_focus("DealerItaly");
    flow.press({Key::Accept});
    if (!flow.focus_on("alfaromeo")) return false;
    flow.press({Key::Accept});
    if (!flow.focus_on("Legend")) return false;
    flow.press({Key::Accept});
    CHECK(flow.page() == "BuyCarRoot");
    for (int i = 0; i < 6 && flow.page() != "TopRoot"; ++i) flow.press({Key::Cancel});
    return n->write_game("First win") == save::Result::Ok && flow.clean();
}

} // namespace

TEST(campaign_two_round_championship_resume_and_finish) {
    Disc* disc = gt4_disc();
    if (!disc || test::spec_ii(*disc)) SKIP("set GT4R_DISC to an original disc");
    CampaignDisc f(*disc, "cup_resume");
    auto m = f.make("final", Template::Empty);
    auto database = f.database();
    const int colors = int(race::car_paints(database, "civic_sir2_92").size());
    EventPaintFixture paints;
    paints.install(colors, {"blue", "red"});
    f.put(m.root + "/definitions/tour.ini", "[event]\ntitle = Track Tour\nchampionship = yes\nprizes = 2000, 1000\nbonus = 5000\n"
          "prize_cars = a112_abarth_79:0\n[field]\nopponents = civic_sir2_92:1, civic_sir2_92:0, civic_sir2_92:2\n"
          "[liveries]\nfield.1 = civic_sir2_92, team/red\nfield.2 = civic_sir2_92, team/blue\n"
          "[race1]\nid = east\ncourse = tsukuba\nlaps = 1\ncars = 3\ngrid = listed\nplace = 2\n"
          "tire_wear_scale = 2x\n[race1.car2]\nballast_kg = 15\n"
          "[race2]\nid = west\ncourse = mini\nlaps = 2\ncars = 3\nfuel_usage_scale = 4x\n"
          "[race2.car2]\nballast_kg = 30\n");
    const std::string root = f.dir + "/game";
    const bool retail = !test::online_test(*disc);
    f.put(m.root + "/events/tour.ini", event_reference("tour", "local:tour", "beginner", 1) + (retail ? "requires_win = opening\n" : ""));
    if (retail) {
        f.put(m.root + "/definitions/opening.ini", "[event]\ntitle = Opener\nprizes = 1000\n[race1]\nid = sprint\ncourse = tsukuba\nlaps = 1\n");
        f.put(m.root + "/events/opening.ini", event_reference("opening", "local:opening", "professional", 1) + "optional = yes\n");
        f.put(m.root + "/progression.ini", "[progression]\npreset = open\nused = none\nstarting_credits = 5200\n");
        f.put(m.root + "/dealers/start.ini", dealer_reference("start", "none", "alfaromeo", "new") +
              "cars = civic_sir2_92\n[offer:civic_sir2_92]\nprice = 1600\n");
        f.put(m.root + "/dealers/late.ini", dealer_reference("late", "disc:alfaromeo.legendary", "alfaromeo", "legendary") +
              "requires_win = opening\n");
    }
    const auto draft = f.read(m);
    if (!draft->playable()) return;
    auto c = f.install(*draft);
    CHECK(c && c->playable() && c->fingerprint == draft->fingerprint);
    if (!c || !c->playable()) return;
    if (retail) {
        const bool opened = play_opener(*disc, f, c, root);
        CHECK(opened);
        if (!opened) return;
        // Change file, title, ordering, hall and race code. Keep stable IDs.
        const auto& pack = c->manifest;
        CHECK(host::remove(pack.root + "/events/opening.ini"));
        f.put(pack.root + "/events/new_name.ini", event_reference("opening", "local:opening", "extreme", 3) +
              "optional = yes\ntitle = Warm up\n[race:sprint]\nlaps = 2\n");
        c = f.read(pack);
        CHECK(c->fingerprint != draft->fingerprint && c->event("opening")->rounds[0].code != draft->event("opening")->rounds[0].code);
    }
    const auto& cup = *c->event("tour");
    const auto ticket = "image/gtmode/event/ticket/" + cup.series + ".png";
    CHECK(c->automatic_picture(ticket) == &cup);
    CHECK(c->automatic_picture("/piece/event_flyer/ts_" + cup.series + ".img") == &cup);
    Flow flow(*disc, "US", root, true, "", "", [&](const auto& path) { return f.vfs.read(path); }, c);
    if (retail) {
        auto& rt = *flow.rt;
        rt.boot();
        const auto n = menu::natives_of(rt);
        rt.start_project(rt.first_project());
        rt.settle();
        for (int i = 0; i < 6 && !rt.finished(); ++i) flow.press({flow.page() == "MovieRoot" ? Key::Start : Key::Accept});
        CHECK(rt.finished() && rt.advance());
        rt.settle();
        CHECK(rt.game().money == 4600 && rt.game().garage_count() == 1 && rt.game().riding_car == 0);
        CHECK(menu::campaign_progress(*n).wins.count("opening") && menu::campaign_lock(*n, cup).empty());
        CHECK(flow.page() == "TopRoot");
    } else CHECK(campaign_game(flow));
    if (flow.page() != "TopRoot") return;
    auto& rt = *flow.rt;
    auto& g = rt.game();
    const auto n = menu::natives_of(rt);
    const auto before = g.money;
    flow.map_focus("BeginnerHall");
    for (int i = 0; i < 7 && !rt.race_request(); ++i) flow.press({Key::Accept});
    const auto request = rt.race_request();
    std::printf("  tour %s [%s] %s %s\n", flow.page().c_str(), flow.focus().c_str(), request ? request->race.c_str() : "-", flow.text_of("message").c_str());
    CHECK(request && request->race == cup.item && request->sequence == "championship");
    if (!request || request->sequence != "championship") return;
    CHECK(g.series.label == cup.item && g.series.race_count == 2);
    const db::RaceEvents races(*n->db().db, [&](const auto& path) { return f.vfs.read(path); });
    auto first = *request;
    first.race = menu::championship_session_race(rt, request->race);
    CHECK(first.race == cup.rounds[0].code);
    const auto* east = n->db().db->mod_events().rules(first.race);
    CHECK(east && east->place == 2 && east->behavior && east->behavior->cars[1].ballast_kg == 15);
    CHECK(east && east->tire_wear == TireWearSetting::Two && east->fuel_usage == FuelUsageSetting::Default);
    const auto grid = sim::ai::grid_for(races, first, 1u);
    CHECK(grid.size() == 4);
    if (grid.size() != 4) return;
    CHECK(grid[0].paint == colors + 1 && grid[1].paint == colors && grid[2].paint == 2);
    std::vector<menu::FieldEntry> field{{request->car, request->paint, {}}};
    for (const auto& car : grid)
        if (!car.player) field.push_back({car.car, car.paint, car.enemy});
    menu::record_championship_field(rt, field);
    CHECK(g.series.entrants.size() == 4 && g.series.entrants[1].livery == "team/red" && g.series.entrants[1].paint == 1);
    Sequence q(flow, *request);
    for (int i = 0; i < 2; ++i) {
        q.request.race = cup.rounds[size_t(i)].code;
        q.request.course = cup.def.races[size_t(i)].course;
        q.fill(4);
        q.work().set("SessionNumber", i);
        q.work().set("IsFinalSession", i == 1);
        CHECK(q.menus({Key::Accept}) == "COMMAND_START");
        auto result = q.result(0);
        result.order.resize(4);
        std::swap(result.order[1].entry, result.order[2].entry);
        result.kind = menu::RaceResult::Kind::Championship, result.series = cup.item;
        CHECK(q.ran(result) == 2000);
        CHECK(q.work().get("GrandPrize") == (i == 1 ? 5000 : 0));
        CHECK(menu::campaign_progress(*n).permille() == (i == 0 ? 333 : 1000));
        CHECK(collect_prizes(flow, q, i == 0));
        if (i == 0) {
            g.suspend_series(true);
            CHECK(n->write_game("Series") == save::Result::Ok);
            menu::GameState loaded;
            auto card = n->library().open(n->card().card(), n->codes());
            CHECK(card.load(loaded) == save::Result::Ok);
            CHECK(loaded.suspended && loaded.series.label == cup.item && loaded.series.races_run == 1);
            CHECK(loaded.mod_race_units.count("round:tour/east"));
            g.series = loaded.series;
            CHECK(g.series.entrants.size() == 6 && g.series.entrants[4].code == ~u64(0) &&
                  g.series.entrants[2].points > g.series.entrants[1].points);
            auto verify = [&](const std::vector<int>& expected) {
                auto restored = *request;
                restored.race = menu::championship_session_race(rt, request->race);
                CHECK(restored.race == cup.rounds[1].code);
                const auto* west = n->db().db->mod_events().rules(restored.race);
                CHECK(west && west->behavior && west->behavior->cars[1].ballast_kg == 30);
                CHECK(west && west->tire_wear == TireWearSetting::Default && west->fuel_usage == FuelUsageSetting::Four);
                CHECK(menu::resumed_championship_field(rt, restored));
                CHECK(restored.entry_paints == expected);
                CHECK(restored.entries.size() == 4 && restored.entries[1] == restored.entries[2] && restored.entries[2] == restored.entries[3]);
            };
            paints.install(colors, {"red", "green", "blue"});
            verify({-1, colors, colors + 2, 2});
            paints.install(colors, {"green", "blue"});
            verify({-1, 1, colors + 1, 2});
            paints.install(colors, {"blue", "red"});
            verify({-1, colors + 1, colors, 2});
            g.suspend_series(false);
            g.series = loaded.series;
            q.work().set("IsSessionFinished", 0), q.work().set("canReplay", 0);
        }
    }
    g.suspend_series(false);
    CHECK(g.money == before + 9000 && g.mod_race_units.count("ending") && g.mod_race_units.count("title:tour"));
    CHECK(q.leave());
    std::printf("  tour finished %s [%s] %lld cars %d\n", flow.page().c_str(), flow.focus().c_str(), (long long)g.money, g.garage_count());
    CHECK(g.garage_count() == 2 && g.garage[1].car == "a112_abarth_79" && g.mod_race_units.count("prize:tour"));
    for (int i = 0; i < 8 && flow.page() != "ConfirmDialog"; ++i) {
        if (flow.page() == "TopRoot") rt.settle();
        else flow.press({flow.page() == "PresentRoot" ? Key::Accept : Key::Cancel});
    }
    std::printf("  ending %s %s\n", flow.page().c_str(), flow.text_of("message").c_str());
    CHECK(flow.page() == "ConfirmDialog" && flow.text_of("message").find("Campaign complete") != std::string::npos);
    if (flow.page() == "ConfirmDialog") flow.press({Key::Accept});
    CHECK(menu::completion_permille(rt) == 1000 && flow.clean());
    flow.map_focus("BeginnerHall");
    flow.press({Key::Accept});
    CHECK(flow.page() == "EventHallRoot");
    const auto part = [&](std::initializer_list<std::string> names) {
        auto widget = rt.focused() ? rt.focused()->self() : nullptr;
        for (const auto& name : names) widget = widget ? widget->child(name) : nullptr;
        return widget;
    };
    const auto art = part({"Ticket", "image"});
    CHECK(art && art->data.text("image_path") == ticket);
    // A two-round championship has no preset medal strip on the disc.
    for (int i : {1, 2}) {
        const auto medal = part({"TicketStubShort", "records", "RecordUnit_2", "Stage_" + std::to_string(i), "image"});
        CHECK(medal && medal->shown() && medal->data.text("image_path").ends_with("/gold.png"));
    }
    CHECK(flow.clean());
}

TEST(campaign_long_championship_ticket) {
    auto* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC");
    CampaignDisc f(*disc, "long_championship");
    const auto m = f.make("marathon", Template::Empty);
    std::string def = "[event]\ngame = gt4\ntitle = Marathon\nchampionship = yes\n";
    for (int i = 1; i <= 99; ++i)
        def += "[race" + std::to_string(i) + "]\ncourse = mini\nlaps = 1\n";
    def += "[race99.rules]\nspeed_pct = 96\n[race99.corner1]\nfrom_m = 40\nto_m = 150\nspeed_pct = 90\n";
    f.put(m.root + "/definitions/tour.ini", def);
    f.put(m.root + "/events/tour.ini", event_reference("tour", "local:tour", "beginner", 1));
    auto c = f.read(m);
    if (!c->playable()) return;
    const auto* e = c->event("tour");
    CHECK(e && e->rounds.size() == 99);
    if (!e || e->rounds.size() != 99) return;
    CHECK(e->def.races.size() == 99);
    if (e->def.races.size() != 99) return;
    const auto& last = e->def.races.back().rules;
    CHECK(!e->def.races[97].rules && last && last->profile(1, 20, 0).speed == 96 && last->profile(1, 70, 0).speed == 90);
    Flow flow(*disc, "US", "", true, "", "", [&](const auto& path) { return f.vfs.read(path); }, c);
    CHECK(campaign_game(flow));
    auto& rt = *flow.rt;
    auto& records = rt.game().mod_race_units;
    records[c->record(e->item)] = 2;
    records[c->record(e->rounds.front().code)] = 0x112;
    records[c->record(e->rounds.back().code)] = 2;
    flow.map_focus("BeginnerHall");
    flow.press({menu::Key::Accept});
    CHECK(flow.page() == "EventHallRoot");
    auto row = rt.focused() ? rt.focused()->self() : nullptr;
    for (const char* name : {"TicketStubShort", "records", "RecordUnit_99"})
        row = row ? row->child(name) : nullptr;
    CHECK(row && row->children.size() == 99);
    if (!row) return;
    const auto medal = [&](int round) {
        const auto cell = row->child("Stage_" + std::to_string(round));
        const auto image = cell ? cell->child("image") : nullptr;
        return image && image->shown() ? image->data.text("image_path") : std::string();
    };
    CHECK(medal(1).ends_with("/silver.png"));
    CHECK(medal(99).ends_with("/gold.png"));
    for (int i = 0; i < 6 && !rt.race_request(); ++i) flow.press({menu::Key::Accept});
    const auto request = rt.race_request();
    CHECK(request && request->race == e->item && rt.game().series.race_count == 99 && flow.clean());
}

TEST(campaign_editor_respects_existing_win_awards) {
    Disc* disc = gt4_disc();
    if (!disc || test::online_test(*disc)) SKIP("set GT4R_DISC to a retail disc");
    CampaignDisc f(*disc, "editor_prizes");
    const auto m = f.make("prizes", Template::Empty);
    const auto draft = std::make_shared<Draft>(m);
    const auto file = std::string("events/opener.ini");
    f.put(m.root + "/" + file, event_reference("opener", "disc:am_sunday_0000", "beginner", 1));
    f.put(m.root + "/events/copy.ini", event_reference("copy", "disc:am_sunday_0000", "beginner", 2));
    const std::string settings = "[progression]\npreset = open\nlicenses = none\nmissions = none\n[awards]\nwin.am_sunday_0000.car = ";
    f.put(m.root + "/progression.ini", settings + "none\n");
    auto c = f.read(m);
    if (!c->playable()) return;
    auto db = f.database();
    const auto open = [&] { return EventEdit::existing(draft, *c->event("opener"), *c, db, false); };
    auto edit = open();
    CHECK(edit.opened.prize_cars.empty());
    auto view = edit.opened;
    view.races.front().laps = 8;
    CHECK(edit.save(view, {}, {}, f.why));
    CHECK(!draft->open(file).get("event", "prize_cars"));
    CHECK(draft->undo(f.why));

    f.put(m.root + "/progression.ini", settings + "civic_sir2_92\n");
    c = f.read(m);
    edit = open();
    view = edit.opened;
    CHECK(view.prize_cars.size() == 1 && view.prize_cars[0].car == "civic_sir2_92" && view.prize_cars[0].paint == -1);
    view.prize_cars.clear();
    CHECK(edit.save(view, {}, {}, f.why));
    c = f.read(m);
    CHECK(draft->open(file).get("event", "prize_cars") == "none");
    CHECK(open().opened.prize_cars.empty());
    const auto copy = c->prize_cars(*c->event("copy"));
    CHECK(copy.size() == 1 && copy.front().car == "civic_sir2_92");
    CHECK(host::read_text(m.root + "/progression.ini") == settings + "civic_sir2_92\n");
    CHECK(c->milestone_counts().changed == 0);

    const auto child = f.make("inherited", Template::Campaign, c.get());
    const auto inherited = f.read(child);
    CHECK(inherited->prize_cars(*inherited->event("opener")).empty());
    const auto inherited_copy = inherited->prize_cars(*inherited->event("copy"));
    CHECK(inherited_copy.size() == 1 && inherited_copy.front().car == "civic_sir2_92");
    Flow flow(*disc, "US", "", true, "", "", [&](const auto& path) { return f.vfs.read(path); }, inherited);
    CHECK(campaign_game(flow));
    const auto n = menu::natives_of(*flow.rt);
    CHECK(n->mod_presents.size() == 1 && n->mod_presents[0] == "prize:copy");
    const auto contents = flow.rt->vm().lookup("GTmodeProject::PresentData::content_carlist");
    CHECK(contents.items() && contents.items()->size() == 1 && contents.items()->front().to_string() == "civic_sir2_92");
}

TEST(campaign_editor_keeps_references_and_private_round_ids) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC");
    CampaignDisc f(*disc, "edit");
    auto m = f.make("career", Template::Empty);
    const auto draft = std::make_shared<Draft>(m);
    const auto file = std::string("events/opener.ini");
    const auto original = event_reference("opener", "disc:am_sunday_0000", "beginner", 10);
    f.put(m.root + "/" + file, original);
    auto c = f.read(m);
    if (!c->playable()) return;
    auto db = f.database();
    auto edit = EventEdit::existing(draft, *c->event("opener"), *c, db, false);
    CHECK(edit.reference() && edit.original == "am_sunday_0000");
    auto view = edit.opened;
    CHECK(!view.races.front().opponents.empty() && view.races.front().laps == f.catalog->event("am_sunday_0000")->rounds.front().laps);
    CHECK(!view.title.empty() && view.prizes[0] > 0);
    view.races.front().laps = 8;
    CHECK(edit.save(view, {}, {}, f.why));
    const auto saved = host::read_text(m.root + "/" + file).value_or("");
    CHECK(saved.find("laps = 8") != saved.npos && saved.find("race:am_sunday_0001") != saved.npos);
    CHECK(saved.find("opponents") == saved.npos && saved.find("course") == saved.npos && saved.find("title") == saved.npos && saved.find("prize") == saved.npos);
    CHECK(f.read(m)->events.front().def.races.front().laps == 8);
    CHECK(draft->undo(f.why) && host::read_text(m.root + "/" + file) == original);
    auto make = EventEdit::fresh(draft, "professional", 10);
    const auto event = db::parse_event("[event]\ntitle = Circuit\n[field]\nopponents = civic_sir2_92\n"
                                       "[race1]\ncourse = tsukuba\nlaps = 1\n[race2]\ncourse = mini\nlaps = 4\n", "circuit");
    CHECK(event);
    if (!event) return;
    CHECK(make.save(*event, {}, {}, f.why));
    auto definition = draft->open(make.definition);
    definition.set("race1", "prizes", "2200, 1000");
    definition.set("race2", "prizes", "5500, 2000");
    f.put(m.root + "/" + make.definition, definition.serialize());
    c = f.read(m);
    const auto* made = c->event(make.id);
    CHECK(made && made->rounds.size() == 2 && made->hall == "professional");
    if (!made) return;
    auto again = EventEdit::existing(draft, *made, *c, db, true);
    CHECK(!again.reference() && again.original.empty());
    auto edited = again.opened;
    edited.races.erase(edited.races.begin());
    again.rounds.erase(again.rounds.begin());
    CHECK(again.save(edited, {}, {}, f.why));
    const auto after = f.read(m);
    const auto* changed = after->event(make.id);
    CHECK(changed && changed->rounds.size() == 1 && changed->rounds.front().id == "round2" && changed->def.races.front().course == "mini");
    CHECK(changed && changed->changes.get("race1", "prizes") == "5500, 2000");
    CHECK(draft->undo(f.why) && f.read(m)->event(make.id)->rounds.size() == 2);
    CHECK(draft->undo(f.why) && !host::exists(m.root + "/" + make.definition) && !host::exists(m.root + "/" + make.placement));
}

TEST(campaign_disc_template_tracks_and_format) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC");
    CampaignDisc f(*disc, "pack_rounds");
    const auto m = f.make("tour", Template::Disc);
    const auto draft = std::make_shared<Draft>(m);
    f.put(f.dir + "/mods/east/courses/east_ring.ini", "[course]\nname = East Ring\nbase = tsukuba\n");
    f.put(f.dir + "/mods/west/courses/west_ring.ini", "[course]\nname = West Ring\nbase = mini\n");
    const auto c = f.read(m);
    const auto* cup = c->event("am_sunday_0000");
    CHECK(cup);
    if (!cup) return;
    auto db = f.database();
    auto edit = EventEdit::existing(draft, *cup, *c, db, false);
    auto view = edit.opened;
    for (const auto* name : {"east_ring", "west_ring"}) {
        gt3r::data::ModEventRace race;
        race.course = name;
        edit.add_round(view, race);
    }
    CHECK(edit.save(view, {}, {}, f.why));
    const auto preview = f.read(m, false);
    const std::set<std::string> packs{"east", "west"};
    CHECK(preview->undeclared == packs && draft->link_mods(*preview, f.why));
    const auto installed = discover(f.vfs.mods(), disc->info());
    CHECK(installed.size() == 1);
    if (installed.empty()) return;
    const auto linked = f.read(installed.front());
    const auto* extended = linked->event(cup->id);
    CHECK(extended && extended->rounds.size() == cup->rounds.size() + 2);
    if (!extended || !linked->playable()) return;
    auto game = f.database(linked);
    db::RaceEvents rows(game, [&](const auto& path) { return f.vfs.read(path); });
    for (size_t i = cup->rounds.size(); i < extended->rounds.size(); ++i) {
        const auto race = rows.event(extended->rounds[i].code);
        CHECK(race && race->course == (i == cup->rounds.size() ? "east_ring" : "west_ring"));
    }
    CHECK(draft->undo(f.why) && f.read(m)->event(cup->id)->uses_original_codes());

    const auto series = std::find_if(c->events.begin(), c->events.end(), [](const auto& e) { return e.def.championship; });
    CHECK(series != c->events.end());
    if (series == c->events.end()) return;
    auto singles = EventEdit::existing(draft, *series, *c, db, false);
    view = singles.opened;
    singles.set_championship(view, false);
    CHECK(singles.save(view, {}, {}, f.why));
    const auto converted = f.read(m);
    const auto* ticket = converted->event(series->id);
    CHECK(ticket && !ticket->def.championship && ticket->item.ends_with("_0000"));
    if (!ticket || !converted->playable()) return;
    auto single_db = f.database(converted);
    db::RaceEvents single_rows(single_db, [&](const auto& path) { return f.vfs.read(path); });
    CHECK(single_rows.event(ticket->rounds.front().code));
}

TEST(campaign_edit_disc_rounds) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC");
    CampaignDisc f(*disc, "rounds");
    auto m = f.make("expanded", Template::Empty);
    const auto draft = std::make_shared<Draft>(m);
    const std::string file = "events/cup.ini";
    f.put(m.root + "/progression.ini", "[progression]\npreset = open\nmissions = none\nlicenses = none\n");
    f.put(m.root + "/" + file, event_reference("am_sunday_0000", "disc:am_sunday_0000", "beginner", 1) +
          "[race:am_sunday_0002]\nprizes = 4300, 500\ntime_limit = 7\n");
    const auto c = f.read(m);
    if (!c->playable()) return;
    const auto& cup = c->events.front();
    auto db = f.database();
    auto edit = EventEdit::existing(draft, cup, *c, db, false);
    auto view = edit.opened;
    CHECK(edit.can_restructure() && view.races.size() >= 2);
    if (view.races.size() < 2) return;
    edit.set_championship(view, true);
    CHECK(!view.field.empty());
    edit.set_championship(view, false);
    CHECK(view.field.empty());
    auto excess = view;
    excess.prize_cars = {{"civic_sir2_92", 0}, {"a112_abarth_79", 0}};
    CHECK(!edit.save(excess, {}, {}, f.why) && f.why.find("one prize car") != std::string::npos);
    auto extra = view.races.front();
    extra.course = "tsukuba", extra.laps = 3;
    edit.add_round(view, extra);
    const auto added = edit.rounds.back();
    edit.move_round(view, 1, 0);
    CHECK(view.limits.time_limit(0) == 7 && !view.limits.time_limit(1));
    CHECK(edit.save(view, {}, {}, f.why));
    const auto saved = draft->open(file).serialize();
    CHECK(saved.find("opponents") == saved.npos && saved.find("title") == saved.npos);
    const auto updated = f.read(m);
    if (!updated->playable()) return;
    const auto& e = updated->events.front();
    CHECK(e.rounds.size() == cup.rounds.size() + 1 && !e.uses_original_codes());
    CHECK(e.rounds.front().id == cup.rounds[1].id && e.rounds.back().id == added);
    CHECK(updated->record(e.rounds.front().code) == c->record(cup.rounds[1].code));
    CHECK(updated->record(e.rounds.back().code) != c->record(cup.rounds.front().code));
    auto changed = f.database(updated);
    db::RaceEvents rows(changed, [&](const auto& path) { return f.vfs.read(path); });
    const auto timed = rows.event(e.rounds.front().code), last = rows.event(e.rounds.back().code);
    CHECK(timed && timed->time_limit == 7 && timed->prize[0] == 43);
    CHECK(last && last->course == "tsukuba" && last->laps == 3 && !rows.pool(*last).empty());
    const auto original = rows.event(cup.rounds[0].original), moved = rows.event(e.rounds[1].code);
    CHECK(original && moved && original->bytes == moved->bytes);
    CHECK(!rows.event("am_sunday_0006"));
    if (!test::online_test(*disc)) {
        Flow flow(*disc, "US", "", true, "", "", [&](const auto& path) { return f.vfs.read(path); }, updated);
        CHECK(campaign_game(flow));
        for (size_t i = 0; i + 1 < e.rounds.size(); ++i) finish(*flow.rt, e.rounds[i].code);
        CHECK(menu::completion_permille(*flow.rt) < 1000);
        finish(*flow.rt, e.rounds.back().code);
        CHECK(menu::completion_permille(*flow.rt) == 1000);
    }
    auto next = EventEdit::existing(draft, e, *updated, db, false);
    view = next.opened;
    next.remove_round(view, 0);
    next.remove_round(view, view.races.size() - 1);
    next.add_round(view, extra);
    CHECK(next.rounds.back() != added);
    next.set_championship(view, true);
    CHECK(next.save(view, {}, {}, f.why));
    CHECK(!draft->open(file).find("race:" + added) && !draft->open(file).find("race:am_sunday_0002"));
    const auto series = f.read(m);
    if (!series->playable()) return;
    const auto& champ = series->events.front();
    CHECK(champ.def.championship && champ.rounds.size() == cup.rounds.size());
    auto series_db = f.database(series);
    db::RaceEvents races(series_db, [&](const auto& path) { return f.vfs.read(path); });
    CHECK(races.event(champ.item) && races.event(champ.rounds.back().code));
    CHECK(draft->undo(f.why) && draft->open(file).serialize() == saved);
    const auto installed = f.install(*updated);
    CHECK(installed && installed->playable() && installed->events.front().rounds.back().id == added);
}

TEST(campaign_editor_gates_and_stock_inheritance) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC");
    CampaignDisc f(*disc, "inheritance");
    const auto m = f.make("base", Template::Empty);
    f.put(m.root + "/events/open.ini", event_reference("open", "disc:am_sunday_0000", "beginner", 10));
    f.put(m.root + "/progression.ini", "[progression]\npreset = open\nused = none\nmissions = 1\nlicenses = b\n"
                                      "[ending]\nrequires_win = open\nrequires_license = b\n"
                                      "[reward:first]\ncar = civic_sir2_92\nrequires_win = open\n");
    f.put(m.root + "/dealers/shop.ini", dealer_reference("shop", "none", "honda", "new") +
          "cars = civic_sir2_92, a112_abarth_79\n[offer:civic_sir2_92]\nprice = 0\nrequires_win = open\n");
    f.put(m.root + "/used/0.ini", "[week]\nsource = none\n[offer:98]\nlot = 1\ncar = civic_sir2_92\nprice = 5500\nmileage = 345\nrequires_win = open\n");
    const auto c = f.read(m);
    if (!c->playable()) return;
    const auto derived = f.make("derived", Template::Campaign, c.get());
    Draft draft(derived);
    auto doc = draft.open("progression.ini");
    Gate any{true, {{Goal::Mission, mission_label(1)}, {Goal::Completion, {}, 625}, {Goal::Hall, "beginner", 1}}};
    set_gate(doc, "ending", &any);
    doc.set("reward:first", "remove", "yes");
    CHECK(draft.put("progression.ini", doc, f.why));
    auto dealer = draft.open("dealers/shop.ini");
    const auto first = f.read(derived);
    const auto* original = first->dealer("shop");
    CHECK(original);
    if (!original) return;
    set_stock(dealer, *original, {"a112_abarth_79", "ka_01"});
    CHECK(!dealer.get("dealer", "cars") && dealer.get("dealer", "remove") == "civic_sir2_92" && dealer.get("dealer", "add") == "ka_01");
    CHECK(draft.put("dealers/shop.ini", dealer, f.why));
    const auto selection = f.read(derived);
    const auto* selected = selection->dealer("shop");
    CHECK(selected && selected->cars.size() == 2 && selected->cars[1].car == "ka_01");
    if (!selected) return;
    set_stock(dealer, *selected, {"a112_abarth_79", "civic_sir2_92"});
    CHECK(!dealer.get("dealer", "cars") && !dealer.get("dealer", "remove") && !dealer.get("dealer", "add"));
    CHECK(draft.put("dealers/shop.ini", dealer, f.why));
    const auto restored = f.read(derived);
    CHECK(restored->dealer("shop")->cars.front().price == 0);
    set_stock(dealer, *original, {"a112_abarth_79", "civic_sir2_92"});
    CHECK(dealer.get("dealer", "cars") == "a112_abarth_79, civic_sir2_92");
    CHECK(draft.put("dealers/shop.ini", dealer, f.why));
    f.put(derived.root + "/used/0.ini", "[week]\nsource = parent\n[offer:98]\nprice = 200\n");
    auto child = f.read(derived);
    if (!child->playable()) return;
    const auto& finish = child->rules.finish;
    CHECK(finish.any && finish.conditions.size() == 3);
    Progress p;
    p.goals = 8, p.achieved = 4;
    CHECK(!p.allows(finish));
    p.achieved = 5;
    CHECK(p.allows(finish));
    CHECK(child->rules.rewards.empty());
    const auto* page = child->dealer("shop");
    CHECK(page && page->cars.size() == 2);
    if (page && page->cars.size() == 2) {
        CHECK(page->cars[0].car == "a112_abarth_79" && !page->cars[0].price);
        CHECK(page->cars[1].car == "civic_sir2_92" && page->cars[1].price == 0 && !page->cars[1].gate.empty());
    }
    const auto& rows = child->rules.weeks.at(0).offers;
    CHECK(rows.size() == 1);
    if (!rows.empty()) {
        const auto& o = rows.front();
        CHECK(o.slot == 98 && o.lot == 1 && o.price == 200 && o.km == 345 && !o.gate.empty());
    }
    Gate none;
    set_gate(doc, "ending", &none);
    CHECK(draft.put("progression.ini", doc, f.why));
    CHECK(f.read(derived)->rules.finish.empty());
    set_gate(doc, "ending", nullptr);
    CHECK(draft.put("progression.ini", doc, f.why));
    CHECK(f.read(derived)->rules.finish.conditions.size() == 2);
    CHECK(draft.undo(f.why));
    CHECK(f.read(derived)->rules.finish.empty());
    CHECK(c->rules.weeks.at(0).offers.front().price == 5500 && !c->rules.rewards.empty());
    CHECK(host::remove_all(derived.root));
    CHECK(!draft.put("progression.ini", doc, f.why) && !host::exists(derived.root));
}

TEST(campaign_editor_keeps_paints_with_each_lineup) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC");
    CampaignDisc f(*disc, "paints");
    auto m = f.make("drivers", Template::Empty);
    f.put(m.root + "/definitions/race.ini",
          "[event]\ntitle = Teams\n[field]\nopponents = civic_sir2_92:0, civic_sir2_92:1\n"
          "[race1]\nid = opening\ncourse = tsukuba\nlaps = 2\n"
          "[race2]\nid = final.heat\ncourse = tsukuba\nlaps = 1\ntime_limit = 7\nopponents = civic_sir2_92:1\n"
          "[liveries]\nfield.1 = civic_sir2_92, club/red\nfield.2 = civic_sir2_92, club/blue\nrace2.1 = civic_sir2_92, club/red\n");
    f.put(m.root + "/events/ticket.ini", event_reference("ticket", "local:race", "beginner", 10));
    auto c = f.read(m);
    if (!c->playable()) return;
    auto draft = std::make_shared<Draft>(m);
    auto db = f.database();
    auto edit = EventEdit::existing(draft, c->events.front(), *c, db, false);
    auto view = edit.opened;
    CHECK(view.field.size() == 2 && view.races.size() == 2 && view.limits.time_limit(1) == 7);
    CHECK(view.liveries.size() == 3 && !c->notices.empty());
    // Switch to the very same numeric paint as the old fallback.
    view.field[0].color = 0;
    view.races[1].opponents[0].color = view.remember({"civic_sir2_92", "club/yellow", 1});
    view.limits.time_limits[1] = 0;
    CHECK(edit.save(view, {}, {}, f.why));
    auto doc = draft->open(edit.placement);
    CHECK(!doc.get("liveries", "field.1"));
    CHECK(doc.get("liveries", "field.2") == "civic_sir2_92, club/blue");
    CHECK(doc.get("liveries", "race:final.heat.1") == "civic_sir2_92, club/yellow");
    CHECK(doc.get("race:final.heat", "laps") == "1");
    auto changed = f.read(m);
    if (!changed->playable()) return;
    const auto& d = changed->events.front().def;
    CHECK(!d.paint(d.field[0].color) && d.field[0].color == 0);
    const auto* blue = d.paint(d.field[1].color);
    const auto* yellow = d.paint(d.races[1].opponents[0].color);
    CHECK(blue && blue->id == "club/blue" && yellow && yellow->id == "club/yellow");
    CHECK(d.limits.time_limit(1) == 0);
    auto child = f.make("new_drivers", Template::Campaign, changed.get());
    f.put(child.root + "/events/ticket.ini", event_reference("ticket", "campaign:drivers/ticket", "beginner", 10) +
          "[field]\nopponents = a112_abarth_79:0\n[race:final.heat]\nopponents = civic_sir2_92:0\n");
    const auto copy = f.read(child);
    if (copy->playable()) CHECK(copy->events.front().def.liveries.empty());
    m.liveries = {"club/yellow"};
    auto required = f.read(m, false);
    CHECK(required->error().find("club/yellow") != std::string::npos);
}

TEST(campaign_export_preserves_own_opponent_liveries) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC");
    CampaignDisc f(*disc, "zip_liveries");
    EventPaintFixture paints;
    auto m = f.make("team", Template::Empty);
    const auto local = m.mod_root + "/liveries/";
    const std::string ini = "[livery]\nmodel = civic_sir2_92\nfinish = 1\n";
    f.put(local + "red/livery.ini", ini + "name = Stripe\n");
    f.put(local + "red/preview.png", "unrelated");
    f.put(local + "red/readme.txt", "notes");
    f.put(local + "plain.ini", ini + "color = #ff5037\n");
    f.put(local + "mandatory/livery.ini", ini + "color = #234589\n");
    f.put(local + "unused/livery.ini", ini + "color = #ff8844\n");
    f.put(f.dir + "/mods/guest/liveries/blue/livery.ini", ini + "color = #3366aa\n");
    const auto image = gt3r::encode_png(2, 2, std::vector<u32>(4, 0xff0000ffu));
    const auto texture = local + "red/body/side-0123456789abcdef.png";
    CHECK(host::make_dirs(local + "red/body") && host::write(texture, image));
    Draft draft(m);
    auto meta = draft.open("campaign.ini");
    meta.set("campaign", "requires_liveries", "team/mandatory");
    CHECK(draft.put("campaign.ini", meta, f.why));
    f.put(m.root + "/events/cup.ini", event_reference("cup", "local:cup", "beginner", 10));
    f.put(m.root + "/definitions/cup.ini", "[event]\ntitle = Team Race\n"
          "[field]\nopponents = civic_sir2_92:1, civic_sir2_92:1, civic_sir2_92:1\n"
          "[liveries]\nfield.1 = civic_sir2_92, team/red\nfield.2 = civic_sir2_92, team/plain.ini\nfield.3 = civic_sir2_92, guest/blue\n"
          "[race1]\ncourse = tsukuba\nlaps = 1\n");
    auto load = [&] {
        f.vfs.scan_mods(f.dir + "/mods", nullptr);
        auto db = f.database();
        gt3r::race::set_custom_paints(race::load_car_liveries(db, f.vfs));
        const auto campaigns = discover(f.vfs.mods(), disc->info());
        CHECK(campaigns.size() == 1);
        return campaigns.empty() ? std::shared_ptr<const Resolved>{} : f.read(campaigns.front());
    };
    const auto c = load();
    if (!c || !c->playable()) return;
    CHECK(c->manifest.liveries.size() == 1);
    CHECK(c->events.size() == 1 && c->events.front().def.liveries.size() == 3);
    CHECK(f.install(*c));
    const auto installed = load();
    if (!installed || !installed->playable() || installed->events.empty()) return;
    const auto& refs = installed->events.front().def.liveries;
    CHECK(refs.size() == 3);
    if (refs.size() == 3) {
        CHECK(refs[0].pick() >= 0 && refs[1].pick() >= 0 && refs[0].pick() != refs[1].pick());
        CHECK(refs[2].id == "guest/blue" && refs[2].pick() == -1 && refs[2].finish == 1);
    }
    CHECK(host::read(texture) == image && host::is_file(local + "mandatory/livery.ini"));
    CHECK(!host::exists(local + "unused") && !host::exists(local + "red/readme.txt") && !host::exists(local + "red/preview.png"));
    CHECK(!host::exists(f.dir + "/mods/guest"));
    CHECK(host::remove(local + "mandatory/livery.ini"));
    CHECK(export_zip(*installed, f.why).empty() && f.why.find("mandatory") != std::string::npos);
}

TEST(campaign_dependencies_and_private_export) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC");
    CampaignDisc f(*disc, "assets");
    const auto m = f.make("club", Template::Empty);
    f.put(f.dir + "/mods/cars/cars/club_car.ini", "[car]\nlabel = club_car\nname = Club Car\ndonor = civic_sir2_92\n");
    f.put(f.dir + "/mods/tracks/courses/club_track.ini", "[course]\nname = Club Track\nbase = tsukuba\n");
    f.put(f.dir + "/mods/events/events/club_cup.ini", "[event]\ntitle = Club Cup\n[field]\nopponents = club_car:0\n"
          "[race1]\ncourse = club_track\nlaps = 2\n");
    f.put(f.dir + "/mods/events/events/extra.ini", "[event]\ntitle = Bonus\n[race1]\ncourse = tsukuba\nlaps = 2\n");
    f.put(m.root + "/definitions/unused.ini", "[event]\ntitle = Unpublished\n");
    f.put(m.root + "/pictures/test.png", "Do not export unused pictures");
    Draft draft(m);
    CHECK(draft.apply({{"events/club.ini", event_reference("cup", "mod:events/club_cup", "beginner", 10)}}, f.why));
    const auto preview = f.read(m, false);
    const std::set<std::string> required{"cars", "tracks", "events"};
    if (preview->undeclared != required)
        for (const auto& n : preview->notices) std::printf("  %s\n", n.text().c_str());
    CHECK(preview->undeclared == required);
    CHECK(draft.link_mods(*preview, f.why));
    const auto installed = discover(f.vfs.mods(), disc->info());
    CHECK(installed.size() == 1);
    if (installed.empty()) return;
    const auto c = f.read(installed.front());
    if (!c->playable()) return;
    CHECK(c->providers == required && c->events.size() == 1);
    auto db = f.database(c);
    CHECK(db.mod_events().series().size() == 1);
    CHECK(c->events.front().def.races.front().course == "club_track" && c->events.front().def.field.front().label == "club_car");
    const auto bytes = export_zip(*c, f.why);
    CHECK(!bytes.empty() && host::write(f.dir + "/share.zip", bytes));
    const auto zip = gt3r::ZipArchive::open(f.dir + "/share.zip", &f.why);
    CHECK(zip && zip->entries().size() == 4);
    if (zip) {
        for (const auto& file : zip->entries())
            CHECK(file.name.ends_with(".ini") && file.name.find("/definitions/") == file.name.npos && file.name.find("club_cup") == file.name.npos);
    }
    const auto child = f.make("child", Template::Campaign, c.get());
    CHECK(f.read(child)->undeclared.empty());
    CHECK(host::remove_all(f.dir + "/mods/tracks"));
    CHECK(f.read(installed.front(), false)->error().find("tracks") != std::string::npos);
    CHECK(draft.undo(f.why));
    CHECK(!host::exists(m.root + "/events/club.ini") && !draft.open("campaign.ini").get("campaign", "requires_mods"));
}

TEST(campaign_rejects_bad_edits_with_actionable_fields) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC");
    CampaignDisc f(*disc, "broken");
    const auto m = f.make("broken", Template::Empty);
    CHECK(!f.read(m, false)->rules.transfer);
    const auto settings = m.root + "/progression.ini";
    const auto defaults = host::read_text(settings).value_or("");
    f.put(settings, defaults + "transfer = always\n");
    CHECK(f.read(m, false)->error().find("transfer") != std::string::npos);
    f.put(settings, defaults);
    const auto local = m.root + "/definitions/foreign.ini";
    f.put(m.root + "/events/start.ini", event_reference("start", "local:foreign", "beginner", 1));
    f.put(local, "[event]\ngame=tt\ntitle=Sprint\n[race1]\ncourse=tsukuba\nlaps=2\n");
    CHECK(f.read(m, false)->error().find("for tt") != std::string::npos);
    f.put(local, "[event]\ntitle=Tour\n[race1]\ncourse=tsukuba\nlaps=2\n[race1.car2]\nballast_kg=500\n");
    CHECK(f.read(m, false)->error().find("ballast_kg") != std::string::npos);
    const auto good = event_reference("start", "disc:am_sunday_0000", "beginner", 1);
    const auto path = m.root + "/events/start.ini";
    const auto reject = [&](const std::string& text, const std::string& field) {
        f.put(path, good + text);
        auto c = f.read(m, false);
        const bool diagnosed = std::any_of(c->notices.begin(), c->notices.end(), [&](const auto& n) {
            return !n.warning && n.file == "events/start.ini" && n.text().find(field) != std::string::npos;
        });
        if (!diagnosed) std::printf("  Expected diagnostic for %s, got %s\n", field.c_str(), c->error().c_str());
        CHECK(diagnosed);
        CHECK(export_zip(*c, f.why).empty() && !f.why.empty());
    };
    reject("requires_wn = start\n", "requires_wn");
    reject("requires_win start\n", "line ");
    reject("[prize\n", "line ");
    f.put(m.root + "/pictures/bad.png", "\x89PNG\r\n\x1a\n");
    reject("picture = pictures/bad.png\n", "Invalid PNG");
    reject("requires_win = missing\n", "missing");
    reject("requires_win = start\n", "Unreachable");
    reject("optional = never\n", "optional");
    reject("rounds = am_sunday_0001, am_sunday_0001\n", "duplicate round");
    reject("rounds = new_track\n", "Missing course");
    reject("rounds = \n", "1 to 99");
    reject("championship = maybe\n", "championship");
    reject("order = 2\n", "order");
    reject("prizes = 101\n", "prizes");
    reject("prize_cars = civic_sir2_92:230\n", "prize_cars");
    reject("prize_cars = civic_sir2_92\nprize_car = focus_rs_02\n", "prize_cars");
    reject("[race:no_such_round]\nlaps = 2\n", "no_such_round");
    reject("[race:am_sunday_0001]\nlaps = 100\n", "laps");
    reject("[race:am_sunday_0001]\ncourse = nowhere\n", "nowhere");
    reject("[field]\nopponents = civic_sir2_92:abc\n", "opponents");
    reject("[liveries]\nfield.1 = civic_sir2_92, team/unknown\n", "field.1");
    reject("icon = ../../outside.png\n", "icon");
    f.put(path, good);
    f.put(m.root + "/events/copy.ini", good);
    CHECK(f.read(m, false)->error().find("duplicate") != std::string::npos);
    CHECK(host::remove(m.root + "/events/copy.ini"));
    const auto parent = f.read(m);
    if (!parent->playable()) return;
    const auto child = f.make("child", Template::Campaign, parent.get());
    auto recursive = m;
    recursive.parents = {child.id};
    const auto loop = f.read(recursive, false);
    CHECK(loop->error().find("cycle") != std::string::npos);
}

TEST(campaign_disc_world_gate_can_be_replaced_or_cleared) {
    Disc* disc = gt4_disc();
    if (!disc || test::online_test(*disc)) SKIP("set GT4R_DISC to a retail disc");
    CampaignDisc f(*disc, "gate");
    const auto m = f.make("world", Template::Disc);
    const auto c = f.read(m);
    const auto* world = c->event(c->rules.world);
    CHECK(world && !world->gate.empty());
    if (!world) return;
    Draft draft(m);
    auto doc = draft.open(world->file);
    Gate none;
    set_gate(doc, "event", &none);
    CHECK(draft.put(world->file, doc, f.why));
    auto cleared = f.read(m);
    CHECK(cleared->event(world->id) && cleared->event(world->id)->gate.empty());
    CHECK(draft.remove(world->file, f.why));
    const auto removed = f.read(m, false);
    CHECK(removed->error().find(world->id) != std::string::npos);
    auto rules = draft.open("progression.ini");
    rules.set("progression", "world", "am_sunday_0000");
    CHECK(draft.put("progression.ini", rules, f.why));
    auto moved = f.read(m);
    CHECK(moved->rules.world == "am_sunday_0000");
}

TEST(campaign_disc_presets_choose_separate_rules) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC");
    CampaignDisc f(*disc, "presets");
    // Reuse the disc's lists, placing the championship in each release's
    // own hall. On the beta, winning it is what opens Extreme.
    auto online = std::make_shared<Catalog>(*f.catalog);
    online->disc.serial = "SCUS_974.36";
    online->disc.mod = DiscMod::None;
    online->disc.key = "SCUS-97436";
    auto spec = std::make_shared<Catalog>(*online);
    spec->disc.mod = DiscMod::SpecII;
    spec->disc.key = "SCUS-97436-SPEC-II";
    for (auto& e : online->events)
        if (e.code == online->world) e.hall = "professional";
    for (auto& e : spec->events)
        if (e.code == spec->world) e.hall = "extreme";
    f.catalog = online;
    auto beta = f.make("beta", Template::Disc);
    const auto opt = f.read(beta);
    f.catalog = spec;
    CHECK(!f.read(beta, false)->playable());
    auto patched = f.make("spec", Template::Disc);
    const auto ii = f.read(patched);
    CHECK(!patched.matches(online->disc) && !beta.matches(spec->disc));
    if (!opt->playable() || !ii->playable()) return;
    const auto* beta_world = opt->event(opt->rules.world);
    const auto* spec_world = ii->event(ii->rules.world);
    CHECK(beta_world && !beta_world->gate.empty());
    CHECK(spec_world && spec_world->gate.empty());
    const auto open = [](const Resolved& c, const std::string& hall, const Progress& p) {
        const auto found = c.rules.halls.find(hall);
        return found != c.rules.halls.end() && p.allows(found->second);
    };
    Progress p;
    p.achieved = 20, p.goals = 100;
    CHECK(open(*ii, "endurance", p) && !open(*opt, "endurance", p));
    p.achieved = 25;
    CHECK(open(*opt, "endurance", p));
    CHECK(!open(*ii, "extreme", p) && !open(*opt, "extreme", p));
    p.licenses.insert("ib");
    CHECK(open(*ii, "extreme", p) && !open(*opt, "extreme", p));
    p.licenses.clear();
    p.wins.insert(opt->rules.world);
    CHECK(!open(*ii, "extreme", p) && open(*opt, "extreme", p));
}

// [races] in progression.ini: every round takes the campaign's opponents, starting place, laps multiplier and tire wear and fuel
// usage scales, below a placement's own change. Without them the disc events keep the disc's own rows and codes. A child campaign
// starts from the source's values again (its laps are never multiplied twice), and a round raced alone keeps no opponents.
TEST(campaign_race_settings_for_every_event) {
    Disc* disc = gt4_disc();
    if (!disc || test::online_test(*disc)) SKIP("set GT4R_DISC to a retail disc");
    CampaignDisc f(*disc, "race_settings");
    const DiscEvent *cup = f.catalog->event("am_sunday_0000"), *series = nullptr, *endurance = nullptr;
    for (const auto& e : f.catalog->events) {
        const bool laps = std::all_of(e.rounds.begin(), e.rounds.end(), [](const auto& r) { return r.laps > 0 && !r.minutes; });
        if (!series && e.championship && e.hall != "endurance" && laps) series = &e;
        if (!endurance && e.hall == "endurance") endurance = &e;
    }
    CHECK(cup && series && endurance);
    if (!cup || !series || !endurance) return;
    auto m = f.make("settings", Template::Empty);
    const std::string open = "[progression]\npreset = open\nmissions = none\nlicenses = disc\n";
    f.put(m.root + "/events/cup.ini", event_reference(cup->placement, "disc:" + cup->code, cup->hall, 10));
    f.put(m.root + "/events/again.ini", event_reference("again", "disc:" + cup->code, "beginner", 20) +
          "[race:" + cup->rounds.front().code + "]\ncars = 3\nlaps = 4\n");
    f.put(m.root + "/events/series.ini", event_reference(series->placement, "disc:" + series->code, series->hall, 30));
    f.put(m.root + "/events/endurance.ini", event_reference(endurance->placement, "disc:" + endurance->code, endurance->hall, 40));
    f.put(m.root + "/events/solo.ini", event_reference("solo", "local:solo", "beginner", 50));
    f.put(m.root + "/definitions/solo.ini", "[event]\ntitle = Alone\n[field]\nopponents = civic_sir2_92\n"
                                            "[race1]\ncourse = tsukuba\nlaps = 2\ncars = 0\n"
                                            "[race2]\ncourse = tsukuba\nlaps = 3\ncars = 2\nplace = last\ntire_wear = off\n");
    struct Round {
        int grid = 0, laps = 0, minutes = 0, place = 0;
        TireWearSetting wear = TireWearSetting::Default;
        FuelUsageSetting fuel = FuelUsageSetting::Default;
        Bytes bytes;
    };
    const auto rounds = [&](const std::shared_ptr<const Resolved>& c, const std::string& id) {
        std::vector<Round> out;
        const auto* e = c->event(id);
        CHECK(e != nullptr);
        if (!e) return out;
        auto database = f.database(c);
        db::RaceEvents events(database, [&](const auto& path) { return f.vfs.read(path); });
        for (const auto& r : e->rounds) {
            const auto row = events.event(r.code);
            CHECK(row.has_value());
            if (!row) continue;
            Round x{row->grid, row->laps, row->time_limit};
            x.bytes = row->bytes;
            if (const auto* rules = database.mod_events().rules(r.code)) x.place = rules->place, x.wear = rules->tire_wear, x.fuel = rules->fuel_usage;
            out.push_back(std::move(x));
        }
        return out;
    };

    // Every setting on the event's own: the disc events run on the disc's own rows, under the disc's codes.
    f.put(m.root + "/progression.ini", open + "[races]\ncars = default\nlaps_scale = default\n");
    const auto plain = f.read(m);
    if (!plain->playable()) return;
    for (const auto* id : {&cup->placement, &series->placement, &endurance->placement})
        CHECK(plain->event(*id) && plain->event(*id)->uses_original_codes() && plain->event(*id)->defaults.sections().empty());
    const auto own = rounds(plain, cup->placement), own_series = rounds(plain, series->placement), own_endurance = rounds(plain, endurance->placement);
    CHECK(own.size() == cup->rounds.size() && own_series.size() == series->rounds.size());

    f.put(m.root + "/progression.ini", open + "[races]\ncars = 15\nplace = 1\nlaps_scale = 2x\ntire_wear_scale = 2x\nfuel_usage_scale = 2x\n");
    const auto c = f.read(m);
    if (!c->playable()) return;
    CHECK(!c->event(cup->placement)->uses_original_codes());
    const auto scaled = rounds(c, cup->placement);
    CHECK(scaled.size() == own.size());
    for (size_t i = 0; i < scaled.size() && i < own.size(); ++i) {
        CHECK(scaled[i].grid == 16 && scaled[i].laps == std::min(99, own[i].laps * 2) && scaled[i].place == 1);
        CHECK(scaled[i].wear == TireWearSetting::Two && scaled[i].fuel == FuelUsageSetting::Two);
        // (the rest of the disc's row is kept)
        Bytes a = scaled[i].bytes, b = own[i].bytes;
        CHECK(a.size() == b.size() && a.size() > 0x43);
        if (a.size() != b.size() || a.size() <= 0x43) continue;
        a[0x3E] = b[0x3E], a[0x43] = b[0x43];
        CHECK(a == b);
    }
    // A placement's own change comes first, for that round only.
    const auto again = rounds(c, "again");
    CHECK(again.size() == own.size() && again[0].grid == 4 && again[0].laps == 4 && again[0].place == 1);
    if (again.size() > 1) CHECK(again[1].grid == 16 && again[1].laps == std::min(99, own[1].laps * 2));
    // A championship takes the campaign's opponents, up to 31; the Endurance hall keeps its length.
    for (const auto& r : rounds(c, series->placement)) CHECK(r.grid == 16 && r.place == 1 && r.wear == TireWearSetting::Two);
    const auto long_races = rounds(c, endurance->placement);
    for (size_t i = 0; i < long_races.size() && i < own_endurance.size(); ++i)
        CHECK(long_races[i].laps == own_endurance[i].laps && long_races[i].minutes == own_endurance[i].minutes &&
              long_races[i].fuel == FuelUsageSetting::Two);
    for (size_t i = 0; i < own_series.size(); ++i) CHECK(rounds(c, series->placement)[i].laps == std::min(99, own_series[i].laps * 2));
    // A round raced alone keeps no opponents; the next takes the campaign's, its tire wear on.
    const auto solo = rounds(c, "solo");
    CHECK(solo.size() == 2);
    if (solo.size() == 2) {
        CHECK(solo[0].grid == 1 && solo[0].laps == 4 && solo[0].place == 0 && solo[0].wear == TireWearSetting::Two);
        CHECK(solo[1].grid == 16 && solo[1].laps == 6 && solo[1].place == 1 && solo[1].wear == TireWearSetting::Two);
    }

    // A campaign built on this one takes its settings once; dropping one gives the source's value back.
    auto child = f.make("child", Template::Campaign, c.get());
    const auto inherited = f.read(child);
    if (!inherited->playable()) return;
    const auto twice = rounds(inherited, cup->placement);
    for (size_t i = 0; i < twice.size() && i < own.size(); ++i)
        CHECK(twice[i].laps == std::min(99, own[i].laps * 2) && twice[i].grid == 16);
    const auto solo_twice = rounds(inherited, "solo");
    CHECK(solo_twice.size() == 2 && solo_twice[1].laps == 6);
    const auto progression = host::read_text(child.root + "/progression.ini").value_or("");
    CHECK(progression.find("source") != std::string::npos);
    f.put(child.root + "/progression.ini", progression + "\n[races]\nlaps_scale = default\n");
    const auto shorter = f.read(child);
    if (!shorter->playable()) return;
    const auto back = rounds(shorter, cup->placement);
    for (size_t i = 0; i < back.size() && i < own.size(); ++i) CHECK(back[i].laps == own[i].laps && back[i].grid == 16);
    const auto solo_back = rounds(shorter, "solo");
    CHECK(solo_back.size() == 2 && solo_back[0].laps == 2 && solo_back[1].laps == 3);

    // Values out of range are reported against the field.
    f.put(m.root + "/progression.ini", open + "[races]\ncars = 40\nlaps_scale = 9x\ntire_wear_scale = 3x\n");
    const auto bad = f.read(m, false);
    const auto text = bad->error();
    CHECK(text.find("races cars") != std::string::npos);
}

// The MR Challenge with Spec II's track randomizer and 31 opponents. Both the disc's prize
// rules and the campaign's own must leave the event's trophies on the original ticket.
TEST(campaign_randomized_event_trophies) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    CampaignDisc f(*disc, "trophies");
    const auto m = f.make("standard", Template::Disc);
    for (const std::string preset : {"disc", "open"}) {
        f.put(m.root + "/progression.ini", "[progression]\npreset = " + preset + "\n[races]\ncars = 31\n");
        const auto c = f.read(m);
        const auto* e = c->event("am_mr_0000");
        CHECK(e && e->rounds.size() == 3);
        if (!e || !c->playable()) return;
        Flow flow(*disc, "US", "", true, "", "", [&](const auto& path) { return f.vfs.read(path); }, c);
        CHECK(campaign_game(flow));
        auto& rt = *flow.rt;
        auto& vm = rt.vm();
        auto& g = rt.game();
        g.options["entrance_addr"] = std::string("r=2");
        const int cars = g.garage_count();
        for (const auto& round : e->rounds) {
            const Value args[] = {rt.context(), Value::string(round.code), Value::integer(1)};
            auto r = campaign_win(round.code);
            r.course = vm.call(vm.lookup("GTmodeProject::getRandomCourse"), args).to_string();
            CHECK(!r.course.empty());
            while (r.order.size() < 32) {
                auto car = r.order.back();
                car.entry = int(r.order.size());
                r.order.push_back(car);
            }
            g.race_session = {};
            CHECK(rt.race_finished(r) > 0);
            rt.start_project("gtmode");
            rt.settle();
            CHECK(vm.lookup("GTmodeProject::randomizer_flag").i == 2);
            CHECK((g.mod_race_units.at(c->record(round.code)) & 0xFFFF) == 0x0F02);
        }
        CHECK(g.garage_count() == cars + 1 && entitled(rt) == 0);
        for (int i = 0; i < 6 && flow.page() != "TopRoot"; ++i) flow.press({Key::Accept});
        CHECK(flow.page() == "TopRoot");
        if (flow.page() != "TopRoot") return;
        flow.map_focus("BeginnerHall");
        flow.press({Key::Accept});
        for (int i = 0; i < 16 && rt.focused(); ++i) {
            const auto info = rt.focused()->find("event_info");
            if (info && vm.attribute(info->value, "race_code").to_string() == e->item) break;
            flow.press({Key::Down});
        }
        auto records = rt.focused() ? rt.focused()->self() : nullptr;
        for (const char* name : {"TicketStubShort", "records"}) records = records ? records->child(name) : nullptr;
        CHECK(records && records->children.size() == 3);
        if (!records) return;
        for (const auto& row : records->children) {
            const auto medal = row->child("image");
            CHECK(medal && medal->shown() && medal->data.text("image_path").ends_with("/gold.png"));
        }
        CHECK(flow.clean());
    }
}
