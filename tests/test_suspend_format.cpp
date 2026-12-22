// The suspend checkpoint's format core (docs/formats/suspend.md): the GT4ESNAP codec's round-trips and rejections,
// the GT4SUSP1 container's assembly and strict parse, and — with the disc — a live race's capture encoded, parsed and
// installed into a copy, going on bit for bit as the race it left (the same equality test_replay_keyframes proves for
// the value copy).

#include "net_machines.h"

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
    changed.cars[0].published.course_v += 1.0f;
    CHECK(sim::suspend::snapshot_hash(changed) != sim::suspend::snapshot_hash(s));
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
    shell.laps = 5;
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
    CHECK(parsed.laps == shell.laps);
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
        bad.wrong_way = 2;
        expect_encode_throws(bad);
    }
    {
        sim::suspend::LaunchShell bad = edge;
        bad.hand_over_step = -2;
        expect_encode_throws(bad);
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
        chunks.push_back({xs::tag("GLCH"), 1, true, true, sim::suspend::encode_launch_shell(launch)});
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
TEST(suspend_live_capture_install) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    World w(*disc, "tsukuba");
    if (!w.road) SKIP("no Tsukuba road on this disc");
    const std::vector<std::string> labels(6, "rx7_r_br_01");
    const std::vector<sim::Entry> e = w.entries(labels);
    const std::vector<size_t> computer{0, 1, 2, 3, 4, 5};
    std::unique_ptr<sim::Session> s = w.session(e);
    std::unique_ptr<sim::ai::Field> field = sim::ai::Field::open(*disc, "tsukuba", *s, computer);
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

    install_snapshot(*s, field.get(), nullptr, flow, parsed.state);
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
}
