// The suspend checkpoint's format core (docs/formats/suspend.md): the GT4ESNAP codec's round-trips and rejections,
// the GT4SUSP1 container's assembly and strict parse, and — with the disc — a live race's capture encoded, parsed and
// installed into a copy, going on bit for bit as the race it left (the same equality test_replay_keyframes proves for
// the value copy).

#include "net_machines.h"

#include "gt4r/app/world_record.h"
#include "gt4r/race/suspend_checkpoint.h"
#include "gt4r/race/gadget_bodies.h"
#include "gt4r/sim/suspend_snapshot.h"

#include <cstring>
#include <type_traits>

using namespace gt4r;
using namespace gt4r::test::net;

namespace {

race::CarState synthetic_published_state(size_t car) {
    race::CarState v;
    const float at = float(car) * 0.25f;
    v.position = {1.25f + at, -2.5f - at, 3.75f + at};
    v.right = {0.5f + at, 0.25f, -0.75f};
    v.up = {0.125f, 0.875f + at, 0.375f};
    v.forward = {-0.5f, 0.25f + at, 0.625f};
    v.velocity = {4.5f + at, -1.5f, 22.5f + at};
    v.speed = 31.5f + at, v.engine_rpm = 6123.0f + at;
    v.gear = 4;
    v.clutch_closed = true;
    v.throttle = 0.75f, v.brake = 0.25f, v.steer = -0.5f;
    v.brake_lamps = true, v.reverse_lamps = true;
    for (size_t k = 0; k < 4; ++k) {
        race::WheelState& w = v.wheels[k];
        const float q = float(k) * 0.5f + at;
        w.center = {2.0f + q, 0.4f + q, -3.0f - q};
        w.steer = 0.1f + q, w.spin = 1.1f + q, w.spin_rate = 20.0f + q, w.travel = 0.03f + q;
        w.slip = 0.2f + q * 0.01f, w.slip_angle = 0.02f + q, w.slip_ratio = 0.03f + q;
        w.slip_speed = 0.7f + q, w.brake_heat = 100.0f + q;
        w.on_ground = true;
        w.ground = -0.4f + q;
        w.ground_given = true;
        w.surface = u8(3 + k), w.material = u8(5 + k);
        w.smoke = 0.4f + q * 0.01f;
    }
    for (size_t k = 0; k < 4; ++k) v.flaps[k] = 0.2f + float(k) + at, v.speed_parts[k] = 0.6f + float(k) + at;
    v.course_v = 123.5f + at;
    v.lap = 2 + int(car);
    v.contact = 0.5f;
    v.contact_kind = 2;
    v.contact_car = 1;
    v.wall_hit = 0.6f, v.car_hit = 0.7f;
    v.landed = true;
    v.body_placed = true;
    v.ground_drop = 0.108f;
    v.jolt = true;
    v.jolt_forward = -0.2f, v.jolt_side = 0.3f;
    v.nod_given = true;
    v.nod = 0.04f;
    v.accel_side = 2.5f, v.accel_up = -3.5f;
    v.rolling = true;
    return v;
}

sim::suspend::RaceSnapshot synthetic_snapshot() {
    sim::suspend::RaceSnapshot s;
    s.global.steps = 1234, s.global.run_steps = 1300;
    s.global.countdown = 0, s.global.holding = 0;
    s.global.random_state = 0x874D50, s.global.rng_r = 42;
    s.global.gt4_rules = 1, s.global.crossings_set = 1;
    s.global.aid_lap_length_bits = 0x44998877;
    s.cars.resize(2);
    for (size_t i = 0; i < 2; ++i) {
        sim::suspend::CarSnapshot& c = s.cars[i];
        c.car.heading = gt3r::ee::F(1.5f);
        c.car.pedal = {};
        c.x.feel.view.jolt = 7;
        c.x.feel.pad = {3, 4};
        c.x.force.out = 0x80;
        c.checkpoint = 100 + int(i);
        c.has_v = 1, c.last_v = 22.5f;
        c.wheel_options = {1, 1};
        c.block.base = 0x01000000;
        c.block.bytes[0x10] = u8(0x40 + i);
        c.body.car = int(i);
        c.body.cx = gt3r::ee::F(10.0f);
        c.mail.pit = {1, 0, 0, 0};
        c.start_counter = u32(i);
        c.equipment.bytes[0] = 9;
        c.published = synthetic_published_state(i);
    }
    s.flow.cars.resize(2);
    s.flow.cars[0].counter = 1, s.flow.cars[1].counter = 1;
    s.flow.cars[0].best_lap_ms = 61234;
    s.flow.order = {0, 1};
    s.flow.clock_running = 1;
    s.world.pace_kmh = {80.0f, 80.0f};
    return s;
}

// Every byte the codec wrote, compared whole: the round-trip is the exact inverse.
void check_roundtrip(const sim::suspend::RaceSnapshot& s) {
    const u64 tick = 1234;
    const u64 hash = sim::suspend::snapshot_hash(s);
    const Bytes encoded = sim::suspend::encode_snapshot(s, tick, hash, 0);
    sim::suspend::SnapshotPackage parsed = sim::suspend::parse_snapshot(ByteSpan(encoded.data(), encoded.size()));
    CHECK(parsed.checkpoint_tick == tick);
    CHECK(parsed.race_hash == hash);
    CHECK(parsed.car_count == s.cars.size());
    // The hash is over the canonical sections: a parsed snapshot hashes the same only if every byte survived.
    CHECK(sim::suspend::snapshot_hash(parsed.state) == hash);
    const Bytes again = sim::suspend::encode_snapshot(parsed.state, tick, hash, 0);
    CHECK(again == encoded);
}

// Visits every field of sim::Extra in serialization order (name, index, block, offset, member width).
struct ExtraSchemaHashVisitor {
    u64 h = 0xcbf29ce484222325ull;
    u32 count = 0;
    void mix_byte(u8 b) {
        h ^= b;
        h *= 0x100000001b3ull;
    }
    void mix_u64(u64 v) {
        for (int k = 0; k < 8; ++k) mix_byte(u8(v >> (8 * k)));
    }
    template <class T> void operator()(const char* name, int index, sim::layout::Block block, u32 offset, const T&) {
        for (const char* p = name; p && *p; ++p) mix_byte(u8(*p));
        mix_byte(0);
        mix_u64(u64(s64(index)));
        mix_u64(u64(block));
        mix_u64(u64(offset));
        mix_u64(sizeof(std::decay_t<T>));
        ++count;
    }
};

} // namespace

TEST(suspend_snapshot_roundtrip) {
    const sim::suspend::RaceSnapshot s = synthetic_snapshot();
    check_roundtrip(s);
    sim::suspend::RaceSnapshot changed = s;
    changed.cars[0].body.pit_ghost = true;
    check_roundtrip(changed);
    CHECK(sim::suspend::snapshot_hash(changed) != sim::suspend::snapshot_hash(s));
    changed = s;
    changed.cars[0].published.course_v += 1.0f;
    CHECK(sim::suspend::snapshot_hash(changed) != sim::suspend::snapshot_hash(s));

    // Offline event state survives once per entry, including a contact in
    // progress. A missing first entry must not drop the rest of the field.
    changed = s;
    auto& second = changed.flow.cars[1].steward.emplace();
    second.stops = 1, second.penalties = 12, second.contact_until_ms = 12500;
    second.touching = true, second.off = true;
    bool rejected = false;
    try {
        sim::suspend::encode_snapshot(changed, 1234, 0, 0);
    } catch (const gt3r::FormatError&) {
        rejected = true;
    }
    CHECK(rejected);
    changed.flow.cars[0].steward.emplace();
    check_roundtrip(changed);
    CHECK(sim::suspend::snapshot_hash(changed) != sim::suspend::snapshot_hash(s));
}

TEST(suspend_online_driver_state) {
    using namespace sim::suspend;
    using gt3r::ee::F;
    RaceSnapshot s = synthetic_snapshot();
    s.global.online_test = true;
    s.global.rule_kind = 6;
    FieldSnapshot& f = s.field.emplace();
    f.ranks = {1, 0};
    f.near.resize(2), f.marks.resize(2);
    f.lat_v_bits.resize(2), f.lat_x_bits.resize(2), f.rate_bits.resize(2), f.last_s_bits.resize(2), f.scale_bits.resize(2);
    DriverSnapshot& d = f.drivers.emplace_back();
    d.car = 1;
    d.p.along_line = true;
    d.p.look_by_speed = 3;
    d.p.look_curve = {F(4.25f), F(10.0f), F(19.5f)};
    d.ended = true;
    check_roundtrip(s);
    const u64 hash = snapshot_hash(s);
    Bytes encoded = encode_snapshot(s, 1234, hash, 0);
    const SnapshotPackage parsed = parse_snapshot(encoded);
    CHECK(parsed.state.global.online_test);
    CHECK(parsed.state.global.rule_kind == 6);
    CHECK(parsed.state.field && parsed.state.field->drivers.size() == 1);
    const DriverSnapshot& driver = parsed.state.field.value().drivers.at(0);
    CHECK(driver.ended && driver.p.along_line && driver.p.look_by_speed == 3);
    for (size_t i = 0; i < 3; ++i) CHECK(driver.p.look_curve[i].bits == d.p.look_curve[i].bits);
    d.ended = false;
    CHECK(snapshot_hash(s) != hash);
    encoded[44] = 1; // A v1 SGLB never identified Online.
    bool refused = false;
    try {
        parse_snapshot(encoded);
    } catch (const gt3r::FormatError&) {
        refused = true;
    }
    CHECK(refused);
}

TEST(suspend_snapshot_rejects_corruption) {
    const sim::suspend::RaceSnapshot s = synthetic_snapshot();
    const u64 hash = sim::suspend::snapshot_hash(s);
    Bytes encoded = sim::suspend::encode_snapshot(s, 1234, hash, 0);
    // A flipped bit in the framing (schema, counts, a section's tag/schema/reserved/length) never parses. The tick
    // and hash fields of the header are data — the container's cross-checks (GCTX against GSNP) and the restore's
    // reconstruction hash catch their corruption; corruption
    // inside the opaque payload is the container CRC's, and the race hash's at restore — the codec's strictness is
    // structural.
    for (size_t at : {size_t(8), size_t(12), size_t(32), size_t(40), size_t(44), size_t(48), size_t(52)}) {
        bool threw = false;
        Bytes copy = encoded;
        copy[at] ^= 0xFF;
        try {
            sim::suspend::parse_snapshot(ByteSpan(copy.data(), copy.size()));
        } catch (const gt3r::FormatError&) {
            threw = true;
        }
        CHECK(threw);
    }
    // Truncation is never a valid snapshot.
    for (size_t n : {size_t(0), size_t(8), size_t(20), encoded.size() / 2, encoded.size() - 1}) {
        bool cut = false;
        try {
            sim::suspend::parse_snapshot(ByteSpan(encoded.data(), n));
        } catch (const gt3r::FormatError&) {
            cut = true;
        }
        CHECK(cut);
    }
    // A foreign magic is not a snapshot.
    Bytes alien = encoded;
    alien[0] = 'X';
    bool magic = false;
    try {
        sim::suspend::parse_snapshot(ByteSpan(alien.data(), alien.size()));
    } catch (const gt3r::FormatError&) {
        magic = true;
    }
    CHECK(magic);
}

TEST(suspend_launch_shell_roundtrip) {
    sim::suspend::LaunchShell shell;
    shell.sequence = "championship";
    shell.course = "tsukuba";
    shell.car = "rx7_r_br_01";
    shell.entries = {"rx7_r_br_01", "skyline_cp_02"};
    shell.entry_paints = {3, -1};
    shell.grid_slots = {1, 0};
    shell.player_slot = 1;
    shell.laps = 4, shell.menu_laps = 2;
    auto& settings = shell.spec_ii.emplace();
    settings.laps = 4;
    settings.gauges = race::SpecIISwitches::Gauges::Digital;
    settings.raised_view = settings.loose_chase = settings.trigger_pressure = settings.any_category = true;
    settings.roof_view = settings.interior_view = settings.bonnet_view = false;
    settings.transmission_volume = 3;
    shell.menu_project = "gtmode", shell.menu_page = "TopRoot";
    shell.menu_stack = {"TopRoot", "BeginnerHall", "hall.swf", "BeginnerHallEvents", "0"};
    shell.saved_menu_depth = 8;
    shell.saved_menu_stack.assign(0x100, 0);
    std::copy(shell.menu_page.begin(), shell.menu_page.end(), shell.saved_menu_stack.begin());
    shell.playlist_position = 1;
    shell.playlist_played = {0, 1, 0};
    shell.bspec_book[7] = 42;
    shell.career_linked = 1;
    shell.base_career_sha256[0] = 0xAB;
    const Bytes encoded = sim::suspend::encode_launch_shell(shell);
    const sim::suspend::LaunchShell parsed = sim::suspend::parse_launch_shell(ByteSpan(encoded.data(), encoded.size()));
    CHECK(parsed.sequence == shell.sequence);
    CHECK(parsed.course == shell.course);
    CHECK(parsed.entries == shell.entries);
    CHECK(parsed.entry_paints == shell.entry_paints);
    CHECK(parsed.grid_slots == shell.grid_slots);
    CHECK(parsed.player_slot == shell.player_slot);
    CHECK(parsed.laps == 4 && parsed.menu_laps == 2);
    CHECK(parsed.spec_ii.has_value());
    const auto& switches = parsed.spec_ii.value();
    CHECK(switches.race_laps(parsed.menu_laps) == parsed.laps);
    CHECK(switches.gauges == race::SpecIISwitches::Gauges::Digital && switches.transmission_volume == 3);
    CHECK(switches.raised_view && switches.loose_chase && switches.trigger_pressure && switches.any_category);
    CHECK(!switches.bonnet_view && !switches.roof_view && !switches.interior_view);
    CHECK(parsed.menu_stack == shell.menu_stack && parsed.saved_menu_stack == shell.saved_menu_stack);
    CHECK(parsed.menu_project == "gtmode" && parsed.menu_page == "TopRoot" && parsed.saved_menu_depth == 8);
    CHECK(parsed.playlist_position == 1 && parsed.playlist_played == shell.playlist_played);
    CHECK(parsed.bspec_book[7] == 42);
    CHECK(parsed.career_linked == 1);
    CHECK(parsed.base_career_sha256[0] == 0xAB);
    CHECK(sim::suspend::encode_launch_shell(parsed) == encoded);

    // Sentinel preservation: hand_over_step -1 vs 0, license_line_bits -1.0 vs 0.0.
    sim::suspend::LaunchShell edge = shell;
    edge.hand_over_step = -1;
    edge.license_line_bits = 0xBFF0000000000000ull; // -1.0
    edge.entry_wings = {"w0", ""};
    edge.entry_wheels = {"", "wh1"};
    edge.series_entrants = {"a", "b"};
    edge.series_entrant_paints = {0, 1};
    edge.series_entrant_points = {10, 6};
    const Bytes edge_bytes = sim::suspend::encode_launch_shell(edge);
    const sim::suspend::LaunchShell edge_out = sim::suspend::parse_launch_shell(edge_bytes);
    CHECK(edge_out.hand_over_step == -1);
    CHECK(edge_out.license_line_bits == 0xBFF0000000000000ull);
    CHECK(edge_out.entry_wings == edge.entry_wings && edge_out.entry_wheels == edge.entry_wheels);
    CHECK(edge_out.series_entrant_points == edge.series_entrant_points);

    edge.hand_over_step = 0;
    edge.license_line_bits = 0; // 0.0 ms
    const sim::suspend::LaunchShell zero_out = sim::suspend::parse_launch_shell(sim::suspend::encode_launch_shell(edge));
    CHECK(zero_out.hand_over_step == 0);
    CHECK(zero_out.license_line_bits == 0);

    auto expect_encode_throws = [](const sim::suspend::LaunchShell& bad) {
        bool threw = false;
        try {
            (void)sim::suspend::encode_launch_shell(bad);
        } catch (const gt3r::FormatError&) { threw = true; }
        CHECK(threw);
    };
    {
        sim::suspend::LaunchShell bad = edge;
        bad.judge.goal_prev = 0x7FC00000;
        expect_encode_throws(bad);
        bad = edge;
        bad.judge.pending_cones = 4097;
        expect_encode_throws(bad);
        bad = edge;
        bad.judge.progress.contact_timer = 13;
        expect_encode_throws(bad);
        bad = edge;
        bad.judge.progress.wrong_steps = -1;
        expect_encode_throws(bad);
        bad = edge;
        bad.menu_stack = {std::string(255, 'x')};
        expect_encode_throws(bad);
        bad = edge;
        bad.playlist_played[0] = 2;
        expect_encode_throws(bad);
        bad = edge;
        bad.saved_menu_depth = 257;
        expect_encode_throws(bad);
        bad = edge;
        bad.spec_ii->transmission_volume = 4;
        expect_encode_throws(bad);
    }
    {
        sim::suspend::LaunchShell bad = edge;
        bad.save_layout = 3;
        expect_encode_throws(bad);
    }
    {
        sim::suspend::LaunchShell bad = edge;
        bad.entry_wings = {"only_one"};
        expect_encode_throws(bad);
    }
    {
        sim::suspend::LaunchShell bad = edge;
        bad.series_entrant_points = {10};
        expect_encode_throws(bad);
    }
    {
        sim::suspend::LaunchShell bad = edge;
        bad.machine_line = 2;
        expect_encode_throws(bad);
    }
    {
        sim::suspend::LaunchShell bad = edge;
        bad.judge.wrong_way = 2;
        expect_encode_throws(bad);
    }
    {
        sim::suspend::LaunchShell bad = edge;
        bad.hand_over_step = -2;
        expect_encode_throws(bad);
    }
}

// The collision bodies and stored car poses can agree while the race has forgotten what the player did.
TEST(suspend_license_judging) {
    race::LicenseRules rules;
    rules.pylons = 6, rules.time_limit = 10;
    rules.wrong_way_steps = 300, rules.lasting_contact = true, rules.wall_limit = 255;
    race::LicenseJudge live(rules);
    race::LicenseStep contact;
    contact.backward = true;
    for (int i = 0; i < 280; ++i) CHECK(live.step(contact) == race::LicenseFail::None);
    contact.wall_hit = 0.5f;
    for (int i = 0; i < 19; ++i) {
        live.count_time(true);
        CHECK(live.step(contact) == race::LicenseFail::None);
    }
    race::LicenseStep cones;
    cones.cones = 5;
    CHECK(live.step(cones) == race::LicenseFail::None);
    sim::suspend::LaunchShell shell;
    shell.sequence = "license";
    shell.entries = {"griffith_500_94"};
    shell.judge = {1, 0x42A00000, 0x42A00001, 0x42A00002, 1, 1, live.progress()};
    const auto saved = sim::suspend::parse_launch_shell(sim::suspend::encode_launch_shell(shell));
    CHECK(saved.judge == shell.judge);
    CHECK(saved.judge.progress.cones == 5 && saved.judge.progress.wrong_steps == 299);
    CHECK(saved.judge.progress.contact_steps == 19 && saved.judge.progress.contact_timer == 11);
    CHECK(saved.judge.progress.frames == 19);

    // Fresh judge, then the pending cone from the previous step. Restoring again
    // on the same judge must replace a completed count or failure as well.
    race::LicenseJudge resumed(rules);
    CHECK(resumed.resume(saved.judge.progress));
    cones.cones = int(saved.judge.pending_cones);
    CHECK(resumed.step(cones) == race::LicenseFail::None && resumed.cones_done());
    CHECK(resumed.resume(saved.judge.progress) && !resumed.cones_done());
    CHECK(resumed.step(contact) == race::LicenseFail::WrongWay);
    CHECK(resumed.resume(saved.judge.progress) && !resumed.failed());
    contact.backward = false;
    CHECK(resumed.step(contact) == race::LicenseFail::Hit);
    CHECK(live.step(contact) == race::LicenseFail::Hit);

    race::LicenseProgress invalid = saved.judge.progress;
    invalid.cones = rules.pylons;
    CHECK(!resumed.resume(invalid));
    invalid = saved.judge.progress;
    invalid.wrong_steps = rules.wrong_way_steps;
    CHECK(!resumed.resume(invalid));
    invalid = saved.judge.progress;
    ++invalid.contact_steps;
    CHECK(!resumed.resume(invalid));
    CHECK(!race::LicenseJudge().resume(saved.judge.progress));
}

TEST(suspend_world_record) {
    race::LogWriter writer;
    race::CarInput input;
    for (int i = 0; i < 200; ++i) {
        input.steer = float(i % 11) / 10.0f;
        writer.step({&input, 1}, false, false, 0);
    }
    WorldRecord header;
    header.setup.course = "test";
    header.steps = writer.steps();
    for (int hz : {50, 60}) {
        header.setup.rate.hz = hz;
        WorldRecord retained = header;
        retained.log = writer.bytes();
        const Bytes encoded = header.encode_with_log(writer.bytes());
        CHECK(encoded == retained.encode());
        const WorldRecord back = WorldRecord::decode(encoded);
        CHECK(back.steps == writer.steps() && back.log == writer.bytes() && back.setup.rate.hz == hz);
        CHECK(back.setup.course == header.setup.course && header.log.empty());
    }
}

TEST(suspend_checkpoint_container) {
    const sim::suspend::RaceSnapshot s = synthetic_snapshot();
    race::suspend::WriteMetadata meta;
    meta.step_count = 1234;
    meta.run_id = "0123456789abcdef";
    meta.display = "Tsukuba - lap 2";
    meta.launch.sequence = "single_race";
    meta.launch.course = "tsukuba";
    meta.launch.car = "rx7_r_br_01";
    meta.launch.entries = {"a", "b"};
    meta.paint = gt3r::sim::exact::suspend::PaintMetadata{{{3u, 11u}, {gt3r::sim::exact::suspend::kPaintUnset, 7u}}};
    const Bytes record(200, 0x5A);
    const Bytes file = race::suspend::write_checkpoint(s, 1234, ByteSpan(record.data(), record.size()), meta, 3,
                                                       gt3r::sim::exact::suspend::Compression::Zstd);
    CHECK(file == race::suspend::write_checkpoint(s, 1234, Bytes(record), meta, 3, gt3r::sim::exact::suspend::Compression::Zstd));
    race::suspend::Checkpoint parsed = race::suspend::parse_checkpoint(ByteSpan(file.data(), file.size()));
    CHECK(parsed.run_id == "0123456789abcdef");
    CHECK(parsed.display == "Tsukuba - lap 2");
    CHECK(parsed.record == record);
    CHECK(parsed.context.checkpoint_hash == sim::suspend::snapshot_hash(s));
    CHECK(parsed.context.steps_per_second == 60);
    CHECK(parsed.snapshot.car_count == 2);
    CHECK(parsed.launch.course == "tsukuba");
    CHECK(parsed.paint.has_value() && *parsed.paint == *meta.paint);
    CHECK(parsed.resume.run_id == 0x0123456789abcdefull);
    CHECK(parsed.resume.course_display_label == "tsukuba");
    CHECK(parsed.resume.player_car_display_label == "rx7_r_br_01");

    // Background zlib-1 + 50 Hz step rate round-trip.
    sim::suspend::RaceSnapshot s50 = s;
    s50.global.step_rate_fifty = 1;
    race::suspend::WriteMetadata meta50 = meta;
    meta50.creation_reason = 2;
    meta50.identity.tick_hz = 50;
    const Bytes file50 = race::suspend::write_checkpoint(s50, 1234, record, meta50, 1, gt3r::sim::exact::suspend::Compression::Zlib);
    const race::suspend::Checkpoint parsed50 = race::suspend::parse_checkpoint(file50);
    CHECK(parsed50.context.steps_per_second == 50);
    CHECK(parsed50.context.creation_reason == 2);
    CHECK(parsed50.snapshot.state.global.step_rate_fifty == 1);

    // A log past the engine's default 64 MiB (a race of many hours): GT4's container takes it (kGt4LargeChunkBytes).
    {
        const Bytes long_log(gt3r::sim::exact::suspend::kMaxLargeChunkBytes + 1, 0x5A);
        const Bytes big = race::suspend::write_checkpoint(s, 1234, long_log, meta, 3, gt3r::sim::exact::suspend::Compression::Zstd);
        CHECK(race::suspend::parse_checkpoint(big).record == long_log);
    }

    // Mismatched identity tick rate is rejected at write time.
    {
        race::suspend::WriteMetadata bad_hz = meta50;
        bad_hz.identity.tick_hz = 60;
        bool threw = false;
        try {
            (void)race::suspend::write_checkpoint(s50, 1234, record, bad_hz, 1, gt3r::sim::exact::suspend::Compression::Zlib);
        } catch (const gt3r::FormatError&) { threw = true; }
        CHECK(threw);
    }
    // Invalid SGLB step_rate_fifty is rejected on parse.
    {
        sim::suspend::RaceSnapshot bad = s;
        bad.global.step_rate_fifty = 2;
        const u64 h = sim::suspend::snapshot_hash(bad);
        const Bytes enc = sim::suspend::encode_snapshot(bad, 1234, h, 0);
        bool threw = false;
        try {
            (void)sim::suspend::parse_snapshot(enc);
        } catch (const gt3r::FormatError&) { threw = true; }
        CHECK(threw);
    }

    // Corruption anywhere in the compressed payload is caught by the container's integrity checks.
    bool threw = false;
    Bytes bad = file;
    bad[bad.size() / 2] ^= 0x40;
    try {
        race::suspend::parse_checkpoint(ByteSpan(bad.data(), bad.size()));
    } catch (const gt3r::FormatError&) {
        threw = true;
    }
    CHECK(threw);
    // The probe reads the small chunks of a sound file.
    const gt3r::race::suspend::CheckpointProbe probe = race::suspend::probe_checkpoint(ByteSpan(file.data(), file.size()));
    CHECK(probe.state == gt3r::race::suspend::CheckpointFileState::StructurallyValid);
    CHECK(probe.context.has_value());
    CHECK(probe.context->checkpoint_hash == sim::suspend::snapshot_hash(s));
    CHECK(probe.resume.has_value());
    CHECK(probe.resume->run_id == 0x0123456789abcdefull);
    CHECK(probe.resume->course_display_label == "tsukuba");
    CHECK(probe.resume->player_car_display_label == "rx7_r_br_01");
}

TEST(suspend_envelope_and_probe_validation) {
    namespace xs = gt3r::sim::exact::suspend;
    const sim::suspend::RaceSnapshot s = synthetic_snapshot();
    const u64 hash = sim::suspend::snapshot_hash(s);
    const Bytes gsnp = sim::suspend::encode_snapshot(s, 1234, hash, 0);
    const Bytes record(64, 0x33);

    xs::Identity id;
    id.app_version = "0.2.2";
    id.tick_hz = 60;
    xs::Context ctx;
    ctx.checkpoint_tick = ctx.input_prefix_frame_count = ctx.snapshot_tick = 1234;
    ctx.steps_per_second = 60;
    ctx.car_count = 2;
    ctx.checkpoint_hash = hash;
    ctx.creation_reason = 1;
    xs::Writer grtx;
    grtx.str32("Tsukuba - lap 1");
    grtx.str32("fedcba9876543210");
    sim::suspend::LaunchShell launch;
    launch.sequence = "solo_event";
    launch.course = "tsukuba";
    launch.car = "rx7_r_br_01";
    launch.entries = {"a", "b"};

    auto make_base = [&]() {
        std::vector<xs::WriteChunk> chunks;
        chunks.push_back({xs::tag("GTID"), 1, true, false, xs::encode_identity(id)});
        chunks.push_back({xs::tag("GCTX"), 1, true, false, xs::encode_context(ctx)});
        chunks.push_back({xs::tag("GRCP"), 1, true, true, record});
        chunks.push_back({xs::tag("GSNP"), 1, true, true, gsnp});
        chunks.push_back({xs::tag("GRTX"), 1, true, false, grtx.finish()});
        chunks.push_back({xs::tag("GLCH"), 3, true, true, sim::suspend::encode_launch_shell(launch)});
        return chunks;
    };
    auto reject_both = [](const Bytes& bytes) {
        bool threw = false;
        try {
            (void)race::suspend::parse_checkpoint(bytes);
        } catch (const gt3r::FormatError&) { threw = true; }
        CHECK(threw);
        const auto probe = race::suspend::probe_checkpoint(bytes);
        CHECK(probe.state == gt3r::race::suspend::CheckpointFileState::Invalid);
    };

    // Reordered directory (GRTX before GCTX/GLCH) still populates probe.resume accurately.
    {
        std::vector<xs::WriteChunk> chunks = make_base();
        std::swap(chunks[1], chunks[4]);
        const Bytes bytes = xs::write_container(chunks, 3, xs::Compression::Zstd, sim::suspend::kGt4Container);
        const auto probe = race::suspend::probe_checkpoint(bytes);
        CHECK(probe.state == gt3r::race::suspend::CheckpointFileState::StructurallyValid);
        CHECK(probe.resume.has_value());
        CHECK(probe.resume->origin == 1);
        CHECK(probe.resume->run_id == 0xfedcba9876543210ull);
        CHECK(probe.resume->course_display_label == "tsukuba");
        CHECK(probe.resume->player_car_display_label == "rx7_r_br_01");
    }
    // Version 1 omitted event settings. Version 2 omitted the judge's running counts.
    for (u16 version : {1, 2}) {
        auto chunks = make_base();
        chunks.back().version = version;
        reject_both(xs::write_container(chunks, 3, xs::Compression::Zstd, sim::suspend::kGt4Container));
    }
    // Missing GLCH.
    {
        std::vector<xs::WriteChunk> chunks = make_base();
        chunks.pop_back();
        reject_both(xs::write_container(chunks, 3, xs::Compression::Zstd, sim::suspend::kGt4Container));
    }
    // Unknown mandatory chunk.
    {
        std::vector<xs::WriteChunk> chunks = make_base();
        chunks.push_back({xs::tag("XXXX"), 1, true, false, {1, 2, 3}});
        reject_both(xs::write_container(chunks, 3, xs::Compression::Zstd, sim::suspend::kGt4Container));
    }
    // Unsupported chunk version on known chunk.
    {
        std::vector<xs::WriteChunk> chunks = make_base();
        chunks[0].version = 2;
        reject_both(xs::write_container(chunks, 3, xs::Compression::Zstd, sim::suspend::kGt4Container));
    }
    // Duplicate optional chunk.
    {
        std::vector<xs::WriteChunk> chunks = make_base();
        chunks.push_back({xs::tag("GBRN"), 1, false, true, {1, 2}});
        chunks.push_back({xs::tag("GBRN"), 1, false, true, {3, 4}});
        reject_both(xs::write_container(chunks, 3, xs::Compression::Zstd, sim::suspend::kGt4Container));
    }
    // Corrupt GLCH after valid GCTX: Invalid, while GCTX context is retained for generation flooring.
    {
        std::vector<xs::WriteChunk> chunks = make_base();
        chunks[5].decoded = {0xFF, 0xFF};
        const Bytes bytes = xs::write_container(chunks, 3, xs::Compression::Zstd, sim::suspend::kGt4Container);
        reject_both(bytes);
        const auto probe = race::suspend::probe_checkpoint(bytes);
        CHECK(probe.context.has_value());
        CHECK(probe.context->checkpoint_tick == 1234);
    }
    // Corrupt GCTX tick invariants.
    {
        std::vector<xs::WriteChunk> chunks = make_base();
        xs::Context bad_ctx = ctx;
        bad_ctx.input_prefix_frame_count = 1233;
        chunks[1].decoded = xs::encode_context(bad_ctx);
        reject_both(xs::write_container(chunks, 3, xs::Compression::Zstd, sim::suspend::kGt4Container));
    }
    // Invalid GPNT rejected on parse.
    {
        std::vector<xs::WriteChunk> chunks = make_base();
        chunks.push_back({xs::tag("GPNT"), 1, false, false, {0xDE, 0xAD}});
        bool threw = false;
        try {
            (void)race::suspend::parse_checkpoint(xs::write_container(chunks, 3, xs::Compression::Zstd, sim::suspend::kGt4Container));
        } catch (const gt3r::FormatError&) { threw = true; }
        CHECK(threw);
    }
}

TEST(suspend_gadget_bodies_moved_flag) {
    race::GadgetBodies bodies;
    race::GadgetBodies::Body home;
    home.home = {1.0f, 0.0f, 2.0f};
    home.pos = home.home;
    home.contact[0] = home.contact[1] = home.contact[2] = 2;
    bodies.set_bodies({home});
    CHECK(!bodies.moved());

    race::GadgetBodies::Body displaced = home;
    displaced.pos.x += 0.5f;
    bodies.set_bodies({displaced});
    CHECK(bodies.moved());

    bodies.set_bodies({home});
    CHECK(!bodies.moved());

    race::GadgetBodies::Body knocked = home;
    knocked.contact[0] = 0;
    bodies.set_bodies({knocked});
    CHECK(bodies.moved());
}

TEST(suspend_extra_fields_schema_hash) {
    // Pins sim::Extra's positional visitation order, indices, blocks, offsets and member widths.
    // A change here breaks existing GT4ESNAP SCAR layouts; bump snapshot schema version before updating.
    sim::Extra x;
    ExtraSchemaHashVisitor v;
    sim::extra_fields(x, v);
    CHECK(v.count == 1159u);
    CHECK(v.h == 0xa9b1a80e63839e9aull);
}

// The live equality: a race captured, encoded, parsed and installed into its own copy goes on exactly as the race did.
static void check_live_capture(Disc& disc) {
    World w(disc, "tsukuba");
    CHECK(w.road != nullptr);
    if (!w.road) return;
    const std::vector<std::string> labels(6, "rx7_r_br_01");
    const std::vector<sim::Entry> e = w.entries(labels);
    const std::vector<size_t> computer{0, 1, 2, 3, 4, 5};
    std::unique_ptr<sim::Session> s = w.session(e);
    std::unique_ptr<sim::ai::Field> field = sim::ai::Field::open(disc, "tsukuba", *s, computer);
    CHECK(field != nullptr);
    if (!field) return;
    race::FlowSetup setup;
    setup.start = race::StartType::None, setup.laps = 2, setup.lap_length = w.road->length;
    race::RaceFlow flow(setup, s->cars());
    std::vector<race::CarInput> none(6);
    auto step = [&]() {
        field->step(*s, none);
        flow.step(s->cars());
    };
    for (u32 k = 0; k < 30; ++k) {
        field->step(*s, none, -1, 30 - k);
        flow.step(s->cars());
    }
    for (int k = 0; k < 300; ++k) step();

    // Capture, encode, parse: the snapshot's hash survives the codec exactly.
    const sim::suspend::RaceSnapshot snap = sim::suspend::capture_snapshot(*s, field.get(), nullptr, flow);
    const u64 hash = sim::suspend::snapshot_hash(snap);
    const Bytes encoded = sim::suspend::encode_snapshot(snap, 330, hash, 0);
    sim::suspend::SnapshotPackage parsed = sim::suspend::parse_snapshot(ByteSpan(encoded.data(), encoded.size()));
    CHECK(sim::suspend::snapshot_hash(parsed.state) == hash);

    // The replay keyframe's own proof shape: run on from here and remember where the race went, put the snapshot
    // back into the race's own objects, run again — the same road bit for bit.
    for (int k = 0; k < 900; ++k) step();
    std::vector<race::CarState> went(s->cars().begin(), s->cars().end());
    const sim::suspend::RaceSnapshot reference = sim::suspend::capture_snapshot(*s, field.get(), nullptr, flow);

    field->finish(0, 0);
    CHECK(field->probe_get(0).ended);
    install_snapshot(*s, field.get(), nullptr, flow, parsed.state);
    CHECK(!field->probe_get(0).ended);
    // The whole deterministic state is back: a capture now hashes as the checkpoint's snapshot did.
    CHECK(sim::suspend::snapshot_hash(sim::suspend::capture_snapshot(*s, field.get(), nullptr, flow)) == hash);
    for (int k = 0; k < 900; ++k) step();
    for (size_t i = 0; i < 6; ++i) {
        const race::CarState& x = went[i];
        const race::CarState& y = s->cars()[i];
        CHECK(std::memcmp(&x.position, &y.position, sizeof x.position) == 0);
        CHECK(std::memcmp(&x.right, &y.right, sizeof x.right) == 0);
        CHECK(std::memcmp(&x.up, &y.up, sizeof x.up) == 0);
    }
    // The re-captured hash after the run is the uninterrupted race's: every deterministic byte installed.
    const sim::suspend::RaceSnapshot again = sim::suspend::capture_snapshot(*s, field.get(), nullptr, flow);
    CHECK(sim::suspend::snapshot_hash(again) == sim::suspend::snapshot_hash(reference));

    field->finish(0, 0);
    const auto ended = sim::suspend::capture_snapshot(*s, field.get(), nullptr, flow);
    install_snapshot(*s, field.get(), nullptr, flow, reference);
    CHECK(!field->probe_get(0).ended);
    install_snapshot(*s, field.get(), nullptr, flow, ended);
    CHECK(field->probe_get(0).ended);
}

TEST(suspend_live_capture_install) {
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().game != Game::GT4 || !sim::Program::load(*disc).known()) continue;
        check_live_capture(*disc);
        ran = true;
    }
    if (!ran) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
}

TEST(suspend_launch_shell_32_entries) {
    sim::suspend::LaunchShell shell;
    shell.sequence = "single_race";
    shell.course = "tsukuba", shell.car = "ka_01";
    for (int i = 0; i < 32; ++i) {
        shell.entries.push_back("ka_01");
        shell.entry_paints.push_back(i % 4);
        shell.grid_slots.push_back(i);
    }
    shell.player_slot = 31;
    const Bytes encoded = sim::suspend::encode_launch_shell(shell);
    const sim::suspend::LaunchShell parsed = sim::suspend::parse_launch_shell(ByteSpan(encoded.data(), encoded.size()));
    CHECK(parsed.entries.size() == 32 && parsed.grid_slots.size() == 32);
    CHECK(parsed.entries == shell.entries && parsed.grid_slots == shell.grid_slots && parsed.player_slot == 31);
}
