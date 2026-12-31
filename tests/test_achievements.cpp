#include "test_framework.h"
#include "race_field.h"

#include "achievements/disc_hash.h"
#include "gt4r/campaign/campaign.h"
#include "gt4r/menu/game.h"
#include "gt4r/menu/race_natives.h"
#include "gt4r/race/gt4_achievements.h"
#include "gt4r/race/race_flow.h"
#include "gt4r/sim/ai/run.h"

using namespace gt4r;

TEST(achievements_gt4_live_results) {
    DiscInfo d;
    d.serial = "SCUS_974.36";
    CHECK(!race::gt4_achievements(d));
    d.serial = "SCUS_973.28";
    d.game = Game::Prologue;
    CHECK(!race::gt4_achievements(d));
    d.game = Game::GT4;
    d.mod = DiscMod::SpecII;
    CHECK(!race::gt4_achievements(d));
    d.mod = DiscMod::None;
    for (bool pal : {false, true}) {
        d.serial = pal ? "SCES_517.19" : "SCUS_973.28";
        gt3r::ra::Memory m;
        race::gt4_achievements(d)(m);
        const auto read = [&](u32 address, u32 size = 4) {
            u8 b[4]{};
            CHECK(m.read(address, b, size) == size);
            return rd32(b, 0);
        };
        const u32 profile = read(0x622f4c), race = read(0x621cb4), quick = read(0x6187a8);
        CHECK(profile == (pal ? 0xa1db10u : 0xa0be90u));
        CHECK(read(0x68bb00) == (pal ? 0x53454353u : 0x53554353u));
        menu::GameState game;
        game.garage.resize(1);
        game.riding_car = 0;
        auto& record = game.garage.front().record.emplace();
        record.set_active_sheet(2);
        record.put32(0x178 * 2 + 0xf8, 42);
        game.garage.front().paint = 3;
        game.rank_counts = {10, 12, 23};
        race::gt4_menu(m, game, "home", "top");
        CHECK(read(profile + 0x3a0) == 12);
        CHECK(read(profile + 0x13dc8) == 2);
        CHECK(read(profile + 0x13a38 + 0x178 * 2) == 42);
        CHECK(read(profile + 0x13958, 1) == 3);
        CHECK(read(race + 0x84) == 0);
        CHECK(read(race + 0x88) == u32(-2));
        race::AchievementRun r;
        r.mode = race::gt4_sequence("championship");
        r.event = "round3";
        r.event_id = 234;
        r.course_id = 456;
        r.laps = 4;
        r.count = 2;
        r.cars[0].id = 88;
        r.cars[1].id = 100;
        race::gt4_race(m, game, r);
        CHECK(read(profile + 0x3a370) == 3);
        CHECK(read(race + 0xdc) == 1);
        CHECK(read(race + 0x68) == 234);
        CHECK(read(race + 0x78) == 456);
        CHECK(read(quick + 0x3c8) == 0x6e756f72);
        const u32 cars = read(read(race + 0x60) + 8);
        CHECK(read(read(cars + 4) + 0x20) == 100);
        CHECK(read(cars + 8) == 0);
        r.grid = false;
        r.position = 1;
        r.bspec = true;
        r.penalty = 128;
        r.road[2] = 4;
        r.cars[0].last_lap = 91234;
        race::gt4_race(m, game, r);
        const u32 display = read(race + 0x84), physics = read(display + 0x70);
        CHECK(read(race + 0xdc) == 0);
        CHECK(read(read(read(display + 0x58) + 0x30) + 0x1bc) == 1);
        CHECK(read(read(cars) + 0x11dc) == 91234);
        CHECK(read(physics + 0x6daa, 2) == 128);
        CHECK(read(physics + 0x6ee9, 1) == 4);
        CHECK(read(read(display + 0xe41c)) == 0);
        r.finished = true;
        r.bspec = false;
        r.score = 195;
        race::gt4_race(m, game, r);
        CHECK(read(read(display + 0xe41c)) == 1);
        CHECK(read(race + 0x96c, 1) == 195);
        CHECK(read(quick + 0x4a8) == 0);
        game.series.label = "series";
        game.series.races_run = 2;
        game.series.entrants.resize(2);
        game.series.entrants[0].points = 16;
        game.series.entrants[1].points = 12;
        game.suspend_series(true);
        race::gt4_payout(m, game, 5500, 18000);
        CHECK(read(profile + 0x38c20, 1) == 1);
        CHECK(read(profile + 0x38c21, 1) == 2);
        CHECK(read(profile + 0x38c34) == 16 && read(profile + 0x38c44) == 12);
        CHECK(read(quick + 0x4a4) == 5500);
        CHECK(read(quick + 0x4a8) == 18000);
        race::gt4_menu(m, game, "home", "top");
        CHECK(read(quick + 0x4a8) == 0);
        CHECK(read(race + 0x60) == 0);
        CHECK(read(race + 0x84) == 0);
    }
}

TEST(achievements_gt4_machine_test_time) {
    DiscInfo d;
    d.serial = "SCUS_973.28";
    d.game = Game::GT4;
    gt3r::ra::Memory m;
    race::gt4_achievements(d)(m);
    const auto word = [&](u32 address) {
        u8 b[4]{};
        CHECK(m.read(address, b, 4) == 4);
        return rd32(b, 0);
    };
    menu::GameState game;
    for (int kind : {1, 2, 3}) {
        // A short goal for each Power & Speed mode. None crosses a lap line.
        Field field({2.f}, 10);
        race::FlowSetup setup;
        setup.start = race::StartType::None;
        setup.laps = 0;
        setup.lap_length = kLap;
        setup.machine_test = kind;
        setup.goal = 400;
        race::RaceFlow flow(setup, field.cars);
        race::AchievementRun run;
        run.mode = race::gt4_sequence("machinetest");
        run.count = 1;
        auto sample = [&] {
            run.cars[0].set_timing(flow, 0);
            run.finished = flow.player_finished();
            race::gt4_race(m, game, run);
            run.grid = false;
            const u32 info = word(0x621cb4);
            const u32 entry = word(word(word(info + 0x60) + 8));
            CHECK(word(entry + 0x1ac) == 0);
            return word(entry + 0x11dc);
        };
        CHECK(sample() == menu::kNoTime);
        for (int step = 0; step < 205; ++step) {
            field.step();
            flow.step(field.cars);
            if (step == 203) CHECK(sample() == menu::kNoTime);
        }
        CHECK(flow.player_finished() && flow.car(0).last_lap_ms < 0);
        CHECK(sample() == (kind == 3 ? menu::kNoTime : u32(flow.run_ms(0))));
    }
}

TEST(achievements_gt4_spec_ii) {
    DiscInfo d;
    d.serial = "SCUS_974.36";
    d.mod = DiscMod::SpecII;
    d.description = "Gran Turismo 4 Spec II 1.10";
    CHECK(!race::gt4_achievements(d));
    d.verified = true;
    d.modified = true;
    CHECK(!race::gt4_achievements(d));
    d.modified = false;
    gt3r::ra::Memory m;
    race::gt4_achievements(d)(m);
    const auto read = [&](u32 address, u32 size = 4) {
        u8 b[4]{};
        CHECK(m.read(address, b, size) == size);
        return rd32(b, 0);
    };
    CHECK(read(0x9151e4) == 0x30312e31);
    const u32 profile = read(0x664edc), race = read(0x66335c), quick = read(0x660624);
    menu::GameState game;
    game.options["LAN_auto_machine_num"] = s32(3);
    game.options["entrance_addr"] = std::string("vm=1;c=0;g=1;tm=1");
    game.garage.resize(1);
    game.riding_car = 0;
    auto& record = game.garage.front().record.emplace();
    record.set_active_sheet(2);
    record.put32(0x178 * 2 + 0xf8, 42);
    race::AchievementMenuFiles files;
    files.read("textdata/raw/CustomRegulations/am_sunday");
    const auto menu = [&](const char* page, bool r1) {
        race::gt4_menu(m, game, "gtmode", page, r1, files.update(page, "EventHallRoot"));
    };
    menu("EventInfoDialog", false);
    CHECK(read(0x670bf8 + 0x17) == 0x6e657645);
    CHECK(read(profile + 0x1ad4) == 3);
    CHECK(read(profile + 0x182c) == 0x313d6d76);
    CHECK(read(profile + 0xafc8) == 2);
    CHECK(read(profile + 0xaf10) == 42);
    menu("EventInfoDialog", false);
    CHECK(read(0x670bf8 + 0x11) == 0x74737543);
    // The renderer can load the page after the VM has read the regulations.
    files.read("projects/gtmode/US/EventInfoDialog.gpb");
    menu("EventInfoDialog", false);
    CHECK(read(0x670bf8 + 0x11) == 0x74737543);
    // A rejected entry covers the dialog. The same regulations still apply
    // after closing the error message and trying again with R1.
    files.read("projects/cursor/US/ConfirmDialog.gpb");
    CHECK(files.update("ConfirmDialog", "EventInfoDialog").empty());
    menu("EventInfoDialog", true);
    CHECK(read(0x670bf8 + 0x11) == 0x74737543);
    CHECK(read(0x681353, 1) == 1);
    menu("EventInfoDialog", false);
    CHECK(read(0x681353, 1) == 0);
    // For one tick the dialog is gone and its parent is still visible.
    // No page file was read during the pop, so the prior path must survive.
    menu("EventHallRoot", false);
    CHECK(read(0x670bf8 + 0x11) == 0x74737543);
    files.read("projects/gtmode/US/EventCourseRoot.gpb");
    menu("EventCourseRoot", false);
    CHECK(read(0x670bf8 + 0x17 + 4) == 0x756f4374);
    CHECK(read(0x681353, 1) == 0);
    // A cancelled entry must not leave a stale restriction for another event.
    files.read("textdata/raw/CustomRegulations/am_sunday");
    menu("EventInfoDialog", false);
    menu("EventHallRoot", false);
    CHECK(files.update("EventHallRoot").empty());
    menu("EventInfoDialog", false);
    menu("EventInfoDialog", false);
    CHECK(read(0x670bf8 + 0x17) == 0x6e657645);
    race::AchievementRun r;
    r.mode = race::gt4_sequence("time_trial");
    r.count = 1;
    r.cars[0].id = 86;
    r.cars[0].front = 4;
    r.cars[0].driver = 2;
    r.cars[0].last_lap = 60275;
    r.event = "test";
    race::gt4_race(m, game, r);
    CHECK(read(profile + 0x1da8) == 12);
    CHECK(read(quick + 0x3cc) == 0x74736574);
    const u32 car = read(read(read(race + 0x60) + 8));
    CHECK(read(car + 0xfd8) == 86);
    CHECK(read(car + 0x1138, 1) == 4);
    CHECK(read(car + 0x12a4) == 60275);
    CHECK(read(read(car + 0x18) + 0x58b, 1) == 2);
    r.grid = false;
    r.finished = true;
    r.finish_ms = 74663;
    r.penalty = 140;
    r.road[3] = 2;
    r.gear = 5;
    r.aids = true;
    r.camera = 7;
    race::gt4_race(m, game, r);
    const u32 display = read(race + 0x84), physics = read(display + 0x70);
    CHECK(read(physics + 0x6de9, 1) == 2);
    CHECK(read(physics + 0x704e, 2) == 140);
    CHECK(read(physics + 0x7054) == 74663);
    CHECK(read(physics + 0x6f64, 1) == 5);
    CHECK(read(read(display + 0x1d4) + 0x184) == 7);
    CHECK(read(read(display + 0xe4dc)) == 1);
    CHECK(read(read(read(display + 0xe4e0) + 0x14) + 0x1f, 1) == 1);
    race::gt4_payout(m, game, 3100, 6800);
    CHECK(read(quick + 0x4a8) == 3100);
    CHECK(read(quick + 0x4ac) == 6800);
    race::gt4_menu(m, game, "gtmode", "TopRoot");
    CHECK(read(quick + 0x4ac) == 0);
}

TEST(disc_achievements_gt4_identification) {
    if (test::discs().empty()) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    for (const auto& disc : test::discs()) {
        const auto& d = disc->info();
        const bool us = d.serial == "SCUS_973.28", eu = d.serial == "SCES_517.19";
        const bool spec = d.verified && d.mod == DiscMod::SpecII && d.description == "Gran Turismo 4 Spec II 1.10";
        CHECK(bool(race::gt4_achievements(d)) == (us || eu || spec));
        if (!us && !eu && !spec) continue;
        const auto hash = gt3r::ra::disc_hash(disc->file_systems().front()->sectors());
        if (d.verified && !d.modified)
            CHECK(hash == (spec ? "002e76def753299344c808f10a3a2bd0" : us ? "b7e2e47572f4163a216ea85eed3c6c63" : "211e0fb211bd6caeeb99065c62eca521"));
        db::SpecDb db = sim::ai::open_specdb(*disc);
        race::AchievementRun r;
        r.event = "l0b0001";
        CHECK(race::gt4_identify(r, db, d.region));
        CHECK(r.event_id != 0xffffffff);
        CHECK(db.labels("RACE")->id(d.region + r.event) == r.event_id);
        // A campaign built from the disc can retain the exact original
        // license and Sunday Cup rows, even when it changes the rules.
        auto custom = std::make_shared<campaign::Resolved>();
        custom->manifest.id = "test.disc";
        for (const char* event : {"l0b0001", "am_sunday_0001"}) {
            race::AchievementRun run;
            run.event = event;
            db.set_campaign(custom);
            CHECK(!race::gt4_identify(run, db, d.region));
            db.set_campaign({});
            CHECK(race::gt4_identify(run, db, d.region));
            CHECK(run.event_id != 0xffffffff);
        }
        if (!d.verified || d.modified) continue;
        gt3r::ra::Memory m;
        race::gt4_achievements(d)(m);
        menu::GameState game;
        const auto& ids = db.table("RACE")->ids();
        const auto unit = [&](u32 id) { return size_t(std::lower_bound(ids.begin(), ids.end(), id) - ids.begin()); };
        game.race_units.at(unit(r.event_id)) = 0xff91;
        game.race_units.at(unit(db.labels("RACE")->id("am_sunday_0001").value())) = 0xa5ff02;
        race::gt4_menu(m, game, "gtmode", "TopRoot");
        u8 b[4]{};
        CHECK(m.read(spec ? 0x9c8ff4 : us ? 0xa205f4 : 0xa32268, b, 4) == 4 && rd32(b, 0) == 0xff91);
        CHECK(m.read(spec ? 0x9c86fc : us ? 0xa1fcfc : 0xa3197c, b, 4) == 4 && rd32(b, 0) == 0xa5ff02);
    }
}
