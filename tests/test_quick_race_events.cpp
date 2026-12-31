// Quick race's game unlocks nothing: every race of Gran Turismo mode's event lists starts with A-spec offered (the race menus'
// IsASpec, which asks for the event's license), every license test and mission makes its race.

#include "menu_run_flow.h"

#include "gt4r/formats/db/specdb.h"
#include "gt4r/menu/game.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/grid_rows.h"
#include "gt4r/menu/race_natives.h"
#include "gt4r/menu/save_editor.h"
#include "gt4r/script/vm.h"

#include <cmath>
#include <cstdio>
#include <tuple>

TEST(disc_quick_race_every_event_offers_aspec) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const menu::FileReader read = test::reader(*disc);
    menu::SaveEditor editor(read, editor_config(*disc));
    editor.start(menu::GameState{});
    // Quick race's own menus (a new game's).
    menu::Runtime rt(read, editor_config(*disc));
    rt.boot();
    menu::GameState& g = rt.game();
    const auto run = [&](const char* sequence, const std::string& race) {
        menu::RaceRequest q;
        q.sequence = sequence, q.race = race;
        menu::start_quick_work(rt, q);
        return menu::quick_work(g).get("IsASpec");
    };
    // A new game: the events that ask for a license refuse A-spec.
    int asking = 0, races = 0;
    for (const menu::SaveEditor::EventList& l : editor.events())
        for (const menu::SaveEditor::Event& e : l.events)
            for (const menu::SaveEditor::EventRace& r : e.races) ++races, asking += run("solo_event", r.label) == 0;
    menu::hold_every_license(rt);
    int refused = 0;
    std::string first;
    for (const menu::SaveEditor::EventList& l : editor.events())
        for (const menu::SaveEditor::Event& e : l.events)
            for (const menu::SaveEditor::EventRace& r : e.races)
                if (run("solo_event", r.label) != 1 && ++refused == 1) first = r.label;
    // Every license test and mission: its request completed as the menus complete it (the test's car, course and grid).
    int tests = 0, missions = 0, incomplete = 0;
    for (const menu::SaveEditor::License& l : editor.licenses())
        for (const menu::SaveEditor::LicenseTest& t : l.tests) {
            menu::RaceRequest q;
            q.sequence = "license", q.race = t.label;
            menu::complete_race_request(rt, q);
            ++tests, incomplete += q.course.empty();
        }
    for (const menu::SaveEditor::Mission& m : editor.missions()) {
        menu::RaceRequest q;
        q.sequence = "mission", q.race = m.label;
        menu::complete_race_request(rt, q);
        ++missions, incomplete += q.course.empty();
    }
    std::printf("  %d event races (%d ask for a license on a new game), %d refused with every license held (%s); %d license tests, %d missions, %d without a course\n",
                races, asking, refused, first.c_str(), tests, missions, incomplete);
    CHECK(races > (test::spec_ii(*disc) ? 450 : 500) && asking > 50);
    CHECK(refused == 0);
    CHECK(tests >= 80 && missions > 30 && incomplete == 0);
}

// The free run's and the time trial's pages write the car's drivetrain on their top bar before they give an icon the focus: every
// car, those the car pages show "--" for too (DRIVETRAIN +0x0F not 1: the Mazda MX-Crossport), has one the script can read.
TEST(disc_free_run_page_of_a_car_without_catalog_drivetrain) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    gt3r::Volume* vol = &disc->volume();
    db::SpecDb sdb(
        test::reader(*disc),
        [vol](const std::string& dir) { return vol->list_dir(dir); });
    const db::Table* trains = sdb.table("DRIVETRAIN");
    const db::Labels* cars = sdb.labels("GENERIC_CAR");
    CHECK(trains && cars);
    if (!trains || !cars) return;
    Flow f(*disc);
    f.rt->boot();
    int count = 0, wrong = 0;
    std::vector<std::string> unlisted;
    for (const auto& [label, id] : cars->entries) {
        const std::optional<u32> part = sdb.default_part(label, 10);
        const ByteSpan train = part ? trains->row(*part) : ByteSpan();
        if (train.size() <= 0x10) continue;
        menu::QuickWork w;
        menu::fill_player_car(*f.rt, w, label);
        ++count, wrong += w.get("driveTrainType") != s32(train[0x10]);
        if (train[0x0F] != 1) unlisted.push_back(label);
    }
    std::printf("  %d cars, %d with another drivetrain than their row's, %zu without one in the catalog:", count, wrong, unlisted.size());
    for (const std::string& l : unlisted) std::printf(" %s", l.c_str());
    std::printf("\n");
    CHECK(count > 600 && wrong == 0);
    CHECK(unlisted.empty() == test::spec_ii(*disc)); // (Spec II's catalog lists every car's)
    if (unlisted.empty()) return;
    for (const char* sequence : {"freerun", "time_trial"}) {
        Flow page(*disc);
        page.rt->boot();
        menu::RaceRequest q;
        q.sequence = sequence, q.race = sequence, q.course = "tsukuba", q.car = unlisted.front();
        menu::start_quick_work(*page.rt, q);
        Sequence s(page, q);
        s.fill(1);
        menu::fill_player_car(*page.rt, s.work(), q.car);
        s.menus();
        std::printf("  %s: %s, focus %s\n", sequence, page.page().c_str(), page.focus().c_str());
        CHECK(page.focus() == "Start");
        CHECK(page.clean());
    }
}

TEST(disc_arcade_set_enemy_cars_large_field) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const menu::FileReader read = test::reader(*disc);
    menu::Runtime rt(read, editor_config(*disc));
    rt.boot();
    rt.start_project("arcade");
    script::Vm& vm = rt.vm();
    const auto set = [&](const char* module, const char* name, const script::Value& v) {
        if (std::shared_ptr<script::Reference> m = vm.member(vm.lookup(module), name)) m->set(vm, v);
    };
    set("ArcadeProject::CourseRoot", "current_crs", script::Value::string("tsukuba"));
    set("ArcadeProject::CarRoot", "current_car", script::Value::string("ka_01"));
    // (the paint member is "current_col", or "last_color_index" on the online public test's program: see arcade_paint_name)
    set("ArcadeProject::CarRoot", vm.member(vm.lookup("ArcadeProject::CarRoot"), "current_col") ? "current_col" : "last_color_index", script::Value::integer(0));
    set("ArcadeProject::GameRoot", "current_game", script::Value::string("SingleRace"));
    menu::RaceRequest& q = rt.game().race;
    q.course = "tsukuba", q.car = "ka_01", q.enemy_level = 0, q.difficulty = "NORMAL", q.overwrite_enemy_num = 0, q.max_entry = 32;
    q.entries.clear(), q.entry_paints.clear();
    const auto set_enemy_cars = [&] {
        const script::Value args[1] = {script::Value::string("tsukuba")};
        vm.call(vm.lookup("ArcadeProject::GameRoot::set_enemy_cars"), args);
    };
    std::shared_ptr<menu::GameNatives> n = menu::natives_of(rt);
    n->arcade_large_field = true;
    set_enemy_cars();
    n->arcade_large_field = false;
    CHECK(q.overwrite_enemy_num == 31);
    CHECK(q.entries.size() >= 32);
    int nonempty = 0;
    for (int i = 1; i <= q.overwrite_enemy_num && i < int(q.entries.size()); ++i) nonempty += !q.entries[size_t(i)].empty();
    CHECK(nonempty == 31);
    // With the flag off the original five-car cap is back.
    q.overwrite_enemy_num = 0, q.max_entry = 32, q.entries.clear(), q.entry_paints.clear();
    set_enemy_cars();
    CHECK(q.overwrite_enemy_num == 5);
}

TEST(disc_quick_menu_large_field_shows_six_rows) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const menu::FileReader read = test::reader(*disc);
    menu::Runtime rt(read, editor_config(*disc));
    rt.boot();
    menu::QuickWork& w = menu::quick_work(rt.game());
    w.rows.assign(32, menu::QuickRow{});
    w.set("numberOfEntries", 32);
    w.set("playerGridNumber", 31);
    script::Vm& vm = rt.vm();
    const script::Value work = vm.call(vm.lookup("menu::MQuickWork"), {});
    CHECK(vm.attribute(work, "numberOfEntries").i == 6);
    CHECK(vm.attribute(work, "playerGridNumber").i == -1);
    w.set("playerGridNumber", 6);
    CHECK(vm.attribute(work, "playerGridNumber").i == -1);
    w.set("playerGridNumber", 5);
    CHECK(vm.attribute(work, "playerGridNumber").i == 5);
    w.set("numberOfEntries", 6);
    CHECK(vm.attribute(work, "numberOfEntries").i == 6);
}

// Quick Tune reads the player's stock figures in the popup and writes the adjusted figures on the same grid row.
TEST(disc_arcade_quick_tune_player_grid_row) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Flow f(*disc);
    f.rt->boot();
    menu::RaceRequest q;
    q.sequence = "single_race", q.race = "sample_entry_6", q.course = "akasaka", q.car = "supra_rz_97", q.tire = 4;
    for (const auto& [cars, place] : {std::pair{32, 16}, {6, 3}, {6, 1}, {6, 6}}) {
        menu::start_quick_work(*f.rt, q);
        Sequence s(f, q);
        s.fill(cars);
        auto& w = s.work();
        w.set("playerGridNumber", place - 1);
        for (auto& row : w.rows) row.car = "ka_01", row.power = 60, row.weight = 965, row.tire = 4;
        auto& player = w.rows[size_t(place - 1)];
        player.car = q.car, player.power = 330, player.weight = 1510;
        w.set("QuickTunePowerLevel", 20), w.set("QuickTuneWeightLevel", -10), w.set("QuickTuneFrontTireType", 5);
        s.menus();
        const auto field = [&](int pos, const char* name) {
            const auto row = f.widget("Grid" + std::to_string(pos));
            const auto cell = row ? row->child(name) : nullptr;
            return cell ? cell->data.text("text") : std::string();
        };
        CHECK(field(place, "PS") == std::to_string(std::lround(396 * f.rt->game().power_unit().factor)));
        CHECK(field(place, "KG") == "1359");
        if (place != cars) {
            CHECK(field(cars, "PS") == field(2, "PS"));
            CHECK(field(cars, "KG") == "965");
            CHECK(field(cars, "Tire") == field(2, "Tire"));
            CHECK(field(place, "Tire") != field(2, "Tire"));
        }
        CHECK(f.focus_on("QuickTune"));
        f.press({menu::Key::Accept});
        CHECK(f.page() == "QuickTunePopup");
        CHECK(f.rt->vm().lookup("QuickArcadeProject::QuickTunePopup::originalPower").i == 330);
        CHECK(f.rt->vm().lookup("QuickArcadeProject::QuickTunePopup::originalWeight").i == 1510);
        CHECK(f.clean());
    }
}

// The race's own pages with 32 cars: a row for each, the scripts told of all of them, six on the screen at a time in turn. With
// six cars the pages stay as the game has them.
TEST(disc_quick_pages_large_field_in_turn) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const menu::FileReader read = [disc](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = disc->volume().find(path);
        return e ? std::optional<Bytes>(disc->volume().read(*e)) : std::nullopt;
    };
    menu::Runtime rt(read, editor_config(*disc));
    rt.boot();
    const auto open = [&](const char* project, int cars, bool after) {
        menu::QuickWork& w = menu::quick_work(rt.game());
        w.rows.assign(size_t(cars), menu::QuickRow{});
        for (menu::QuickRow& row : w.rows) row.car = "ka_01";
        w.set("numberOfEntries", cars), w.set("playerGridNumber", cars - 1);
        w.player_car = "ka_01", w.course_label = "tsukuba";
        w.set("IsSessionFinished", after), w.set("canReplay", after);
        rt.game().during_quick_menu = true;
        rt.start_project(project);
        rt.settle();
    };
    script::Vm& vm = rt.vm();
    // (an event and a championship have a page before the race and one after it, a mission one after it)
    for (const auto& [project, name, after] : {std::tuple{"quick-arcade", "ArcadeRoot", false}, {"quick-event", "RaceEventRoot", false}, {"quick-event", "AfterRoot", true},
                                               {"quick-championship", "ChampionshipRoot", false}, {"quick-championship", "AfterRoot", true}, {"quick-mission", "AfterRoot", true},
                                               {"quick-practice", "PracticeRoot", false}}) {
        open(project, 32, after);
        CHECK(rt.current_page() && rt.current_page()->name == name);
        const script::Value work = vm.call(vm.lookup("menu::MQuickWork"), {});
        CHECK(vm.attribute(work, "numberOfEntries").i == 32 && vm.attribute(work, "playerGridNumber").i == 31);
        const menu::LiveWidget* const page = rt.current_page();
        const auto y = [&](int k) {
            const std::shared_ptr<menu::LiveWidget> row = page ? page->child("Grid" + std::to_string(k)) : nullptr;
            const std::optional<menu::Rect> r = row ? row->data.rect("geometry") : std::nullopt;
            return r ? r->y : -1.0f;
        };
        CHECK(y(32) >= 480 && y(33) == -1);
        const float first = y(1), step = y(2) - y(1);
        for (int turn = 0; turn < 7; ++turn) { // (1 to 6, 7 to 12, ... 31 and 32, and 1 to 6 again)
            menu::turn_grid_rows(rt, menu::kGridTurnShort * turn + 1);
            int shown = 0, right = 0;
            for (int k = 1; k <= 32; ++k) shown += y(k) < 480, right += (k - 1) / 6 == turn % 6 && y(k) == first + step * float((k - 1) % 6);
            CHECK(shown == (turn == 5 ? 2 : 6) && right == shown);
        }
        open(project, 6, after);
        CHECK(rt.current_page() && rt.current_page()->child("Grid6") && !rt.current_page()->child("Grid7"));
        CHECK(menu::quick_work(rt.game()).page_rows == menu::kGridRows);
    }
}
