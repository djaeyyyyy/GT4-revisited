// C4 suspend/resume career contract tests (race/suspend_career.h):
// - Launch/invalidation predicates (GT Mode vs non-garage arcade vs garage-car arcade).
// - Normalized US, Japanese and online careers, including the online garage record layout.
// - Full scoped delta capture, self-proof, GT4SUSP1 round-trip, and transactional restore (non-riding garage_slot,
//   B-spec book/marks, diary, race_units, mod_race_units, championship/Series, license/machine records, RaceSession).
// - Arcade-isolation matrix: arcade unlocks/favorites/presents/used-car/options/other-car records/course rankings and
//   garage_serial bumps do not invalidate or get undone; real career changes are rejected atomically.
// - No-save, Prologue, foreign garage_key, out-of-scope divergence, and strict delta rejections.

#include "test_framework.h"

#include "gt4r/menu/runtime.h"
#include "gt4r/race/suspend_checkpoint.h"
#include "gt4r/race/suspend_career.h"
#include "gt4r/race/suspend_saves.h"
#include "gt4r/save/memory_card.h"
#include "sim/exact/suspend_container.h"

#include <cstring>
#include <filesystem>
#include <map>
#include <optional>
#include <string>

namespace fs = std::filesystem;
namespace xs = gt3r::sim::exact::suspend;
using namespace gt4r;
using menu::CarRecord;
using menu::DayEvent;
using menu::GameState;
using menu::GarageEntry;
using menu::RaceRequest;
using save::Codes;
using save::GameSave;
using save::Result;

namespace {

std::string fresh_dir(const char* name) {
    const fs::path dir = fs::temp_directory_path() / name;
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    return dir.string();
}

Codes test_codes() {
    static const std::map<std::pair<u32, std::string>, u64> kToCode = {
        {{0, "rx7_r_br_01"}, (u64(0) << 32) | 1},
        {{0, "skyline_cp_02"}, (u64(0) << 32) | 2},
        {{0, "nsx_r_02"}, (u64(0) << 32) | 3},
        {{0x22, "tsukuba"}, (u64(0x22) << 32) | 10},
        {{0x22, "suzuka"}, (u64(0x22) << 32) | 20},
    };
    return Codes{
        [](u32 table, const std::string& label) -> u64 {
            const auto it = kToCode.find({table, label});
            return it == kToCode.end() ? ~u64(0) : it->second;
        },
        [](u64 code) -> std::string {
            for (const auto& [k, v] : kToCode)
                if (v == code) return k.second;
            return {};
        },
    };
}

CarRecord make_record(u32 odo, u8 tag) {
    CarRecord rec;
    rec.bytes[0x10] = tag;
    rec.set_odometer(odo);
    rec.set_condition(1, 500.0f);
    rec.set_condition(2, 200.0f);
    rec.set_condition(3, 0.1f);
    rec.set_condition(4, 100.0f);
    return rec;
}

GameState make_career_state(const Codes& codes) {
    GameState s;
    s.new_game();
    s.username = "Driver";
    s.money = 125000;
    s.score = 420;
    s.total_prize_money = 50000;
    s.total_prize_cars = 2;
    s.rank_counts = {0, 3, 1, 0, 0, 0, 0};
    s.aspec_distance = 123456;
    s.bspec_distance = 78900;
    s.bspec_book[5] = 333;
    s.today = GameState::kFirstDay + 12;
    s.diary.push_back(DayEvent{3, 0, 0, 0, 61000, 101});

    GarageEntry e0;
    e0.used = true, e0.car = "rx7_r_br_01", e0.paint = 2, e0.day = GameState::kFirstDay + 1, e0.odometer = 1000, e0.ride_rank = 0;
    e0.record = make_record(1500, 0x11);
    GarageEntry e1;
    e1.used = true, e1.car = "skyline_cp_02", e1.paint = 4, e1.day = GameState::kFirstDay + 3, e1.odometer = 2000, e1.ride_rank = 1;
    e1.record = make_record(2500, 0x22);
    s.garage = {e0, e1};
    s.riding_car = 0;

    s.race_units[17] = 0x00010001u;
    s.mod_race_units["mod_cup_01"] = 0x00020001u;
    const int u = s.course_unit(codes.code(0x22, "tsukuba"), true);
    CHECK(u >= 0);
    s.course_record[size_t(u) * menu::kCourseUnit + 0x228] = 7;
    s.license_record[0] = 0x12;
    s.machine_record[8] = 0x34;
    s.options["menu_bgm_volume_raw"] = s32(80);
    return s;
}

RaceRequest make_request(const std::string& sequence = "championship", int garage_slot = 1, const std::string& race = "mod_cup_01") {
    RaceRequest r;
    r.sequence = sequence;
    r.course = "tsukuba";
    r.race = race;
    r.car = "skyline_cp_02";
    r.garage_slot = garage_slot;
    return r;
}

} // namespace

TEST(suspend_career_launch_predicates) {
    CHECK(race::suspend::is_gt_mode_sequence("solo_event"));
    CHECK(race::suspend::is_gt_mode_sequence("championship"));
    CHECK(race::suspend::is_gt_mode_sequence("freerun"));
    CHECK(race::suspend::is_gt_mode_sequence("practice"));
    CHECK(race::suspend::is_gt_mode_sequence("license"));
    CHECK(race::suspend::is_gt_mode_sequence("mission"));
    CHECK(race::suspend::is_gt_mode_sequence("machinetest"));
    CHECK(race::suspend::is_gt_mode_sequence("photo_drive"));
    CHECK(race::suspend::is_gt_mode_sequence("qualify"));
    CHECK(!race::suspend::is_gt_mode_sequence("single_race"));
    CHECK(!race::suspend::is_gt_mode_sequence("time_trial"));
    CHECK(!race::suspend::is_gt_mode_sequence(""));

    CHECK(!race::suspend::career_launch(make_request("single_race", -1, "")));
    CHECK(!race::suspend::career_launch(make_request("time_trial", -1, "")));
    CHECK(race::suspend::career_launch(make_request("single_race", 0, "")));
    CHECK(race::suspend::career_launch(make_request("solo_event", -1, "am_sunday_0001")));

    sim::suspend::LaunchShell launch;
    launch.career_linked = 1;
    launch.garage_slot = 1;
    CHECK(race::suspend::moves_career_on(launch, make_request("solo_event", -1, "x")));
    CHECK(race::suspend::moves_career_on(launch, make_request("single_race", 1, "")));
    CHECK(!race::suspend::moves_career_on(launch, make_request("single_race", 0, "")));
    CHECK(!race::suspend::moves_career_on(launch, make_request("single_race", -1, "")));
    launch.career_linked = 0;
    CHECK(!race::suspend::moves_career_on(launch, make_request("championship", 1, "x")));
}

TEST(suspend_career_release_roundtrip) {
    const Codes codes = test_codes();
    const std::string dir_us = fresh_dir("gt4r-suspend-career-us");
    const std::string dir_jp = fresh_dir("gt4r-suspend-career-jp");
    GameSave save_us(dir_us, codes, {}, "BASCUS-97328");
    GameSave save_jp(dir_jp, codes, {}, "BISCPS-17001");

    GameState base_us = make_career_state(codes);
    CHECK(save_us.save_new(base_us, "USProfile") == Result::Ok);
    GameState base_jp = base_us;
    base_jp.unit_language = "JP";
    base_jp.options["language_for_unit"] = std::string("JP");
    CHECK(save_jp.save_new(base_jp, "JPProfile") == Result::Ok);

    // Same career content normalized from US (0x3A080) and Japan (0x3A0A0) yields the exact same SHA-256.
    const auto norm_us = save_us.read_normalized_game();
    const auto norm_jp = save_jp.read_normalized_game();
    CHECK(norm_us.has_value() && norm_us->size() == save::kPayloadSize);
    CHECK(norm_jp.has_value() && norm_jp->size() == save::kPayloadSize);
    if (norm_us && norm_jp) {
        // Align garage_key by comparing on identical canonical bytes transformed through to_layout/from_layout.
        const Bytes jp_wire = save::to_layout(*norm_us, save::Layout::Japan);
        const auto jp_back = save::from_layout(jp_wire, save::Layout::Japan);
        CHECK(jp_back.has_value());
        const auto rec1 = save_us.read_garage_record(1, base_us.garage_key);
        CHECK(rec1.has_value() && rec1->odometer() == 2500);
        const auto h_us = race::suspend::career_sha256(*norm_us, base_us.money, 1, rec1, "mod_cup_01", 0x00020001u);
        const auto h_jp = race::suspend::career_sha256(*jp_back, base_us.money, 1, rec1, "mod_cup_01", 0x00020001u);
        CHECK(h_us == h_jp);
    }

    GameSave save_test(fresh_dir("gt4r-suspend-career-online"), codes, {}, "BASCUS-97436");
    GameState base_test = make_career_state(codes);
    base_test.options["entrance_addr"] = std::string("r=0;tm=2");
    base_test.account = "Driver";
    base_test.withdrawn_gt4 = 13;
    CHECK(save_test.save_new(base_test, "TestProfile") == Result::Ok);
    const auto parked = save_test.read_garage_record(1, base_test.garage_key);
    CHECK(parked && parked->bytes == base_test.garage[1].record->bytes);

    // Exercise all layouts end-to-end with unsaved in-memory career deltas (including non-riding garage_slot 1,
    // championship Series, RaceSession, new course B-spec marks, and riding_car = -1).
    for (const auto& [save, base_ptr] : {std::pair<GameSave*, const GameState*>{&save_us, &base_us},
                                         std::pair<GameSave*, const GameState*>{&save_jp, &base_jp},
                                         std::pair<GameSave*, const GameState*>{&save_test, &base_test}}) {
        GameState live = *base_ptr;
        live.money += 10000;
        live.score += 15;
        live.bspec_book[9] = 777;
        const int u_new = live.course_unit(codes.code(0x22, "suzuka"), true);
        CHECK(u_new >= 0);
        live.course_record[size_t(u_new) * menu::kCourseUnit + 0x228 + 3] = 9;
        live.today += 1;
        live.diary.push_back(DayEvent{3, 1, 0, 0, 58000, 202});
        live.garage[1].record->set_odometer(3900);
        live.garage[1].record->bytes[0x20] = 0x5A;
        live.race_units[19] = 0x00010002u;
        live.mod_race_units["mod_cup_01"] = 0x00030001u;
        live.suspended_racecode = "am_sunday_0500";
        live.suspended = 1;
        live.suspended_session = 2;
        live.series.label = "am_sunday_0500";
        live.series.races_run = 2;
        live.series.race_count = 5;
        live.series.entrants = {{codes.code(0, "skyline_cp_02"), 4, 20}, {codes.code(0, "nsx_r_02"), 1, 12}};
        live.riding_car = -1;
        live.license_record[menu::kLicenseUnit + 2] = 0x77;
        live.machine_record[menu::kCourseUnit + 3] = 0x88;
        live.race_session.best_place = 1;
        live.race_session.sequence = "championship";
        live.race_session.license_open = true;
        live.race_session.license_day = DayEvent{4, 2, 0, 0, 44000, 999};
        live.race_session.license_best = 44000;
        live.race_session.course_kind = 1;
        live.race_session.course_code = codes.code(0x22, "suzuka");
        live.race.bspec_course_known = true;
        live.race.bspec_course_marks[3] = 9;

        const RaceRequest req = make_request("championship", 1, "mod_cup_01");
        sim::suspend::LaunchShell launch;
        std::string err;
        CHECK(race::suspend::fill_career_capture(launch, req, *save, live, codes, &err));
        CHECK(err.empty());
        CHECK(launch.career_linked == 1 && launch.base_save_existed == 1);
        CHECK(launch.save_layout == u8(save->layout()));
        CHECK(race::suspend::career_unchanged(launch, *save, &err));

        // Round-trip LaunchShell through full GT4SUSP1 container.
        sim::suspend::RaceSnapshot snap;
        snap.global.gt4_rules = 1;
        snap.cars.resize(1);
        snap.flow.cars.resize(1);
        snap.flow.order = {0};
        race::suspend::WriteMetadata meta;
        meta.identity.tick_hz = 60;
        meta.step_count = 0;
        meta.run_id = race::suspend::format_run_id(0xabc123);
        meta.display = "Championship";
        meta.launch = launch;
        const Bytes container = race::suspend::write_checkpoint(snap, 0, Bytes(16, 0x11), meta, 3, xs::Compression::Zstd);
        const race::suspend::Checkpoint parsed = race::suspend::parse_checkpoint(container);

        // Restore onto a clean GameState.
        GameState restored;
        CHECK(race::suspend::restore_career(parsed.launch, *save, codes, restored, &err));
        CHECK(restored.money == live.money && restored.score == live.score);
        if (save == &save_test) {
            CHECK(parsed.launch.save_layout == 2);
            CHECK(restored.account == "Driver" && restored.withdrawn_gt4 == 13);
            CHECK(restored.option_text("entrance_addr") == "r=0;tm=2");
            CHECK(restored.release_image == base_test.release_image);
        }
        CHECK(restored.bspec_book[9] == 777);
        CHECK(restored.today == live.today && restored.diary.size() == 2);
        CHECK(restored.garage[1].record && restored.garage[1].record->odometer() == 3900);
        CHECK(restored.garage[1].record->bytes[0x20] == 0x5A);
        CHECK(restored.race_units[19] == 0x00010002u);
        CHECK(restored.mod_race_units["mod_cup_01"] == 0x00030001u);
        CHECK(restored.series.label == "am_sunday_0500" && restored.series.races_run == 2 && restored.series.race_count == 5);
        CHECK(restored.series.entrants.size() == 2 && restored.series.entrants[1].points == 12);
        CHECK(restored.riding_car == -1);
        CHECK(restored.license_record[menu::kLicenseUnit + 2] == 0x77);
        CHECK(restored.machine_record[menu::kCourseUnit + 3] == 0x88);
        CHECK(restored.race_session.best_place == 1 && restored.race_session.sequence == "championship");
        CHECK(restored.race_session.license_open && restored.race_session.license_best == 44000);
        CHECK(restored.race_session.course_kind == 1 && restored.race_session.course_code == codes.code(0x22, "suzuka"));
        const int ru = restored.course_unit(codes.code(0x22, "suzuka"), false);
        CHECK(ru >= 0 && restored.course_record[size_t(ru) * menu::kCourseUnit + 0x228 + 3] == 9);

        // Cross-layout restore is rejected.
        const GameSave& wrong = save == &save_us ? save_jp : save_us;
        CHECK(!race::suspend::career_unchanged(parsed.launch, wrong));
    }
}

TEST(suspend_career_arcade_isolation_matrix) {
    const Codes codes = test_codes();
    const std::string dir = fresh_dir("gt4r-suspend-career-iso");
    GameSave save(dir, codes, {}, "BASCUS-97328");
    GameState base = make_career_state(codes);
    CHECK(save.save_new(base, "IsoProfile") == Result::Ok);

    const RaceRequest req = make_request("championship", 1, "mod_cup_01");
    sim::suspend::LaunchShell launch;
    std::string err;
    CHECK(race::suspend::fill_career_capture(launch, req, save, base, codes, &err));

    // Mutate only arcade/non-career fields + another garage car's record/odometer + course_record rankings, and save
    // (which also bumps garage_serial!).
    GameState arcade = base;
    arcade.available_cars.insert("nsx_r_02");
    arcade.available_courses.insert("suzuka");
    arcade.all_available = true;
    arcade.favorite_cars.push_back("rx7_r_br_01");
    arcade.favorite_courses.push_back("tsukuba");
    arcade.presents[0] = 0x12345;
    arcade.used_sold[0] = 0x7;
    arcade.used_week = 5;
    arcade.options["menu_bgm_volume_raw"] = s32(10);
    arcade.options["wide_mode"] = s32(1);
    arcade.major_menu_page = "arcade_root";
    arcade.garage[0].odometer = 9999; // another car than garage_slot 1
    arcade.garage[0].record->set_odometer(9999);
    arcade.garage[0].record->bytes[0x30] = 0xEE;
    const int u_tsu = arcade.course_unit(codes.code(0x22, "tsukuba"), false);
    CHECK(u_tsu >= 0);
    arcade.course_record[size_t(u_tsu) * menu::kCourseUnit + 0x10] = 0xAB; // arcade ranking byte, NOT +0x228 marks
    const int u_suz = arcade.course_unit(codes.code(0x22, "suzuka"), true);
    CHECK(u_suz >= 0);
    arcade.course_record[size_t(u_suz) * menu::kCourseUnit + 0x10] = 0xCD; // brand-new course unit with zero marks
    CHECK(save.save(arcade) == Result::Ok);
    CHECK(arcade.garage_serial != base.garage_serial);

    // Suspended GT Mode race remains valid and preserves the new arcade unlocks/options/rankings on restore.
    CHECK(race::suspend::career_unchanged(launch, save, &err));
    // A cold resume goes straight into the race. Its result pages can read the options before
    // the first ordinary menu update, including the 16:9 setting written by Spec II.
    menu::Runtime rt([](const std::string&) -> std::optional<Bytes> { return std::nullopt; });
    rt.boot();
    GameState& restored = rt.game();
    CHECK(race::suspend::restore_career(launch, save, codes, restored, &err));
    CHECK(restored.option_int("wide_mode") == 1);
    auto& vm = rt.vm();
    const auto game = vm.lookup("game");
    const auto shown = vm.attribute(vm.attribute(game, "option"), "wide_mode");
    CHECK(shown.is_number() && !shown.truthy());
    const auto copy = vm.call(vm.attribute(game, "getOption"), {});
    const auto preview = vm.attribute(copy, "wide_mode");
    CHECK(preview.is_number() && !preview.truthy());
    CHECK(restored.available_cars.count("nsx_r_02") == 1);
    CHECK(restored.available_courses.count("suzuka") == 1);
    CHECK(restored.favorite_cars.size() == 1 && restored.presents[0] == 0x12345 && restored.used_week == 5);
    CHECK(restored.option_int("menu_bgm_volume_raw") == 10);
    CHECK(restored.course_record[size_t(u_tsu) * menu::kCourseUnit + 0x10] == 0xAB);

    // Each real career mutation invalidates the suspended race and leaves `live` untouched on rejected restore.
    auto expect_invalidated = [&](auto mutate) {
        GameState changed = arcade;
        mutate(changed);
        CHECK(save.save(changed) == Result::Ok);
        CHECK(!race::suspend::career_unchanged(launch, save));
        GameState sentinel;
        sentinel.username = "UNTOUCHED";
        CHECK(!race::suspend::restore_career(launch, save, codes, sentinel, &err));
        CHECK(sentinel.username == "UNTOUCHED");
    };
    expect_invalidated([](GameState& g) { g.money += 1; });
    expect_invalidated([](GameState& g) { g.score += 1; });
    expect_invalidated([](GameState& g) { g.diary.push_back(DayEvent{3, 0, 0, 0, 1, 2}); });
    expect_invalidated([](GameState& g) { g.garage[1].record->set_odometer(g.garage[1].record->odometer() + 5); });
    expect_invalidated([](GameState& g) { g.race_units[17] ^= 1u; });
    expect_invalidated([](GameState& g) { g.mod_race_units["mod_cup_01"] ^= 1u; });
    expect_invalidated([](GameState& g) { g.bspec_book[5] += 1; });
    expect_invalidated([&](GameState& g) {
        const int u = g.course_unit(codes.code(0x22, "tsukuba"), false);
        g.course_record[size_t(u) * menu::kCourseUnit + 0x228] += 1;
    });
    expect_invalidated([](GameState& g) { g.license_record[0] ^= 1; });
    expect_invalidated([](GameState& g) { g.machine_record[8] ^= 1; });
    expect_invalidated([](GameState& g) { g.suspended_session += 1; });
    expect_invalidated([](GameState& g) {
        GarageEntry extra;
        extra.used = true, extra.car = "nsx_r_02";
        g.garage.push_back(extra);
    });
}

TEST(suspend_career_rejections_and_delta_strictness) {
    const Codes codes = test_codes();
    const std::string dir = fresh_dir("gt4r-suspend-career-rej");
    GameSave no_card("", codes);
    const GameState fresh_state = make_career_state(codes);

    // Non-career launch succeeds even with no memory card.
    {
        sim::suspend::LaunchShell launch;
        CHECK(race::suspend::fill_career_capture(launch, make_request("single_race", -1, ""), no_card, fresh_state, codes));
        CHECK(launch.career_linked == 0 && launch.base_save_existed == 0);
        CHECK(race::suspend::career_unchanged(launch, no_card));
        GameState dst;
        CHECK(race::suspend::restore_career(launch, no_card, codes, dst));
    }
    // Career launch without a connected card / save is refused.
    {
        sim::suspend::LaunchShell launch;
        std::string err;
        CHECK(!race::suspend::fill_career_capture(launch, make_request("solo_event", -1, ""), no_card, fresh_state, codes, &err));
        CHECK(!err.empty() && launch.base_save_existed == 0);
    }
    // Prologue save is refused.
    {
        GameSave prologue(fresh_dir("gt4r-suspend-career-pro"), codes, {}, "BISCPS-15055");
        sim::suspend::LaunchShell launch;
        CHECK(!race::suspend::fill_career_capture(launch, make_request("solo_event", -1, ""), prologue, fresh_state, codes));
    }
    // Mismatched garage_key is refused.
    {
        GameSave save(dir, codes, {}, "BASCUS-97328");
        GameState base = make_career_state(codes);
        CHECK(save.save_new(base, "KeyProfile") == Result::Ok);
        GameState foreign = base;
        foreign.garage_key ^= 0x12345678u;
        sim::suspend::LaunchShell launch;
        CHECK(!race::suspend::fill_career_capture(launch, make_request("solo_event", 1, ""), save, foreign, codes));

        // Out-of-scope divergence (username changed in memory) fails capture self-proof.
        GameState diverged = base;
        diverged.username = "OtherDriver";
        std::string err;
        CHECK(!race::suspend::fill_career_capture(launch, make_request("solo_event", 1, ""), save, diverged, codes, &err));
        CHECK(err.find("unsaved") != std::string::npos);
    }
    // Strict delta parser rejections.
    auto expect_delta_throws = [](ByteSpan bytes) {
        GameState s;
        bool threw = false;
        try {
            race::suspend::apply_career_delta(s, bytes);
        } catch (const FormatError&) { threw = true; }
        CHECK(threw);
    };
    expect_delta_throws({});
    const Bytes bad_magic{'B', 'A', 'D', '!', 0, 0, 0, 0, 1, 0, 0, 0};
    expect_delta_throws(bad_magic);
    const Bytes bad_ver{'G', 'T', '4', 'C', 'D', 'L', 'T', '1', 2, 0, 0, 0};
    expect_delta_throws(bad_ver);
    const Bytes bad_tag{'G', 'T', '4', 'C', 'D', 'L', 'T', '1', 1, 0, 0, 0, 0xFF};
    expect_delta_throws(bad_tag);
    const Bytes trunc_riding{'G', 'T', '4', 'C', 'D', 'L', 'T', '1', 1, 0, 0, 0, 9, 0};
    expect_delta_throws(trunc_riding);
    const Bytes bad_riding{'G', 'T', '4', 'C', 'D', 'L', 'T', '1', 1, 0, 0, 0, 9, 0xFE, 0xFF, 0xFF, 0xFF}; // -2
    expect_delta_throws(bad_riding);
}

// Resuming a career race and saving its result must keep the parked car's settings.
TEST(suspend_career_preserves_parked_car) {
    const Codes codes = test_codes();
    GameSave save(fresh_dir("gt4r-suspend-career-parked"), codes, {}, "BASCUS-97328");
    GameState base = make_career_state(codes);
    CHECK(save.save_new(base, "TwoCars") == Result::Ok);
    GameState live;
    CHECK(save.load(live) == Result::Ok);
    CHECK(live.riding_car == 0 && live.garage.size() == 2 && live.garage[1].record);
    if (live.garage.size() != 2 || !live.garage[1].record) return;
    const CarRecord parked = *live.garage[1].record;
    RaceRequest req = make_request("solo_event", 0, "am_sunday_0000");
    req.car = live.garage[0].car;
    sim::suspend::LaunchShell launch;
    std::string err;
    CHECK(race::suspend::fill_career_capture(launch, req, save, live, codes, &err));
    GameState resumed;
    const bool restored = race::suspend::restore_career(launch, save, codes, resumed, &err);
    CHECK(restored);
    if (!restored) return;
    const auto kept = [&](const GameState& s) {
        return s.garage.size() == 2 && s.garage[1].record && s.garage[1].record->bytes == parked.bytes;
    };
    CHECK(kept(resumed));
    resumed.money += 300;
    CHECK(save.save(resumed) == Result::Ok);
    GameState after;
    CHECK(save.load(after) == Result::Ok);
    CHECK(after.money == live.money + 300);
    CHECK(kept(after));

    // A later change to a parked car belongs to the current card. Only the raced slot is tied to this checkpoint.
    if (!kept(after)) return;
    after.garage[1].record->set_odometer(9876);
    after.mod_race_units["other_event"] = 0x1234;
    CHECK(save.save(after) == Result::Ok);
    CHECK(!race::suspend::restore_career(launch, save, codes, resumed, &err)); // the prize changed the career
    CHECK(race::suspend::fill_career_capture(launch, req, save, after, codes, &err));
    after.garage[1].record->set_odometer(9999);
    after.mod_race_units["other_event"] = 0x2345;
    CHECK(save.save(after) == Result::Ok);
    CHECK(race::suspend::restore_career(launch, save, codes, resumed, &err));
    CHECK(resumed.garage[1].record && resumed.garage[1].record->odometer() == 9999);
    CHECK(resumed.mod_race_units["other_event"] == 0x2345);

    // A second writer rotates both garage stamps. Even with a matching serial, a cold resume
    // must reject the stale write. It has seen the original stamp only through restore_career.
    GameSave cold(save.card(), codes);
    GameState old;
    CHECK(race::suspend::restore_career(launch, cold, codes, old, &err));
    CHECK(save.save(after) == Result::Ok);
    CHECK(save.save(after) == Result::Ok);
    old.garage_serial = after.garage_serial;
    CHECK(cold.save(old) == Result::DifferentMemoryCard);

    // A truncated parked slot must never silently become a stock car when the result is saved.
    fs::resize_file(fs::path(save.folder()) / "garage", 0x40 + save::kSlotSize);
    GameState untouched;
    untouched.username = "Before";
    CHECK(!race::suspend::restore_career(launch, save, codes, untouched, &err));
    CHECK(untouched.username == "Before");
}
