// Tests for C5a suspend UX policy helpers, GBRN/GGHO chunk codecs (including >1 MiB GGHO), and full-field GLCH
// round-trips.

#include "test_framework.h"

#include "gt4r/race/suspend_checkpoint.h"
#include "gt4r/race/suspend_ux.h"
#include "gt4r/sim/suspend_chunks.h"
#include "gt4r/sim/suspend_snapshot.h"

#include <cmath>
#include <cstring>
#include <stdexcept>

namespace {

template <class Fn> bool throws(Fn&& fn) {
    try {
        fn();
        return false;
    } catch (const std::exception&) {
        return true;
    }
}

using namespace gt4r;
namespace ss = gt4r::sim::suspend;
namespace rs = gt4r::race::suspend;
namespace xs = gt3r::sim::exact::suspend;

ss::RaceSnapshot minimal_snapshot() {
    ss::RaceSnapshot s;
    s.global.gt4_rules = 1;
    s.global.step_rate_fifty = 0;
    s.cars.resize(1);
    s.cars[0].equipment = sim::Equipment{};
    s.flow.cars.resize(1);
    s.flow.order = {0};
    return s;
}

rs::WriteMetadata minimal_meta(const std::string& run_id = "0123456789abcdef") {
    rs::WriteMetadata m;
    m.identity.app_version = "0.1.0";
    m.identity.tick_hz = 60;
    m.creation_reason = 1;
    m.step_count = 120;
    m.run_id = run_id;
    m.display = "Tsukuba - lap 2";
    m.launch.sequence = "time_trial";
    m.launch.course = "tsukuba";
    m.launch.car = "test_car";
    m.launch.entries = {"test_car"};
    return m;
}

} // namespace

TEST(suspend_ux_policy_and_episode) {
    CHECK(rs::manual_compression_codec() == xs::Compression::Zstd);
    CHECK(rs::manual_compression_level() == 3);
    CHECK(rs::background_compression_codec() == xs::Compression::Zlib);
    CHECK(rs::background_compression_level() == 1);
    CHECK(rs::manual_capture_result_action(true) == rs::ManualCaptureResultAction::ExitWithoutResult);
    CHECK(rs::manual_capture_result_action(false) == rs::ManualCaptureResultAction::StayPaused);

    rs::BackgroundSuspendEpisode ep;
    // Ineligible / exiting / writing checks do not consume the episode.
    CHECK(!ep.take_capture({false, false, false}));
    CHECK(!ep.take_capture({true, true, false}));
    CHECK(!ep.take_capture({true, false, true}));
    // First valid check consumes the episode until foreground().
    CHECK(ep.take_capture({true, false, false}));
    CHECK(!ep.take_capture({true, false, false}));
    ep.foreground();
    CHECK(ep.take_capture({true, false, false}));

    CHECK(rs::elapsed_text(0, 60) == "0:00");
    CHECK(rs::elapsed_text(60 * 75, 60) == "1:15");
    CHECK(rs::elapsed_text(50 * 3661, 50) == "1:01:01");
    CHECK(rs::clock_text_u64(0).empty());
    CHECK(rs::clock_text_u64(1700000000) == "2023-11-14 22:13 UTC");
    CHECK(rs::parse_run_id_hex("0123456789abcdef") == 0x0123456789abcdefull);
    CHECK(rs::parse_run_id_hex("0123456789ABCDEF") == 0x0123456789abcdefull);
    CHECK(rs::parse_run_id_hex("short") == 0);
    CHECK(rs::parse_run_id_hex("0123456789abcdeg") == 0);

    // Valid UTF-8 passes through without a JIS table; invalid bytes deterministically become U+FFFD.
    CHECK(rs::suspend_display_text("Tsukuba Circuit", nullptr) == "Tsukuba Circuit");
    CHECK(rs::suspend_display_text("Coup\xC3\xA9", nullptr) == "Coup\xC3\xA9");
    const std::string bad = rs::suspend_display_text(std::string_view("Car\xA1\xA1!", 6), nullptr);
    CHECK(bad.find("\xEF\xBF\xBD") != std::string::npos);
    // Truncated UTF-8 tail also maps deterministically to U+FFFD.
    const std::string trunc = rs::suspend_display_text(std::string_view("A\xC3", 2), nullptr);
    CHECK(trunc.find("\xEF\xBF\xBD") != std::string::npos);
    CHECK(!std::string(rs::failure_message(rs::FailureKind::CareerMovedOn)).empty());
    CHECK(!std::string(rs::failure_message(rs::FailureKind::SaveDiskFull)).empty());

    const std::array<u8, 32> sha = rs::sha256_array("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
    CHECK(sha[0] == 0x00 && sha[1] == 0x01 && sha[31] == 0x1f);
    const std::array<u8, 32> bad_sha = rs::sha256_array("zzzz");
    const std::array<u8, 32> zero_sha{};
    CHECK(bad_sha == zero_sha);

    rs::SuspendedRun run;
    run.kind = rs::SaveKind::Background;
    run.source = rs::SlotSource::Backup;
    run.probe.resume = xs::ResumeMetadata{};
    run.probe.resume->display_title = "Tsukuba - lap 3";
    run.probe.context = xs::Context{};
    run.probe.context->checkpoint_tick = 60 * 90;
    run.probe.context->steps_per_second = 60;
    run.probe.context->laps = 5;
    run.probe.identity = xs::Identity{};
    run.probe.identity->created_unix_seconds = 1700000000;
    CHECK(rs::run_title(run) == "Tsukuba - lap 3");
    const std::string detail = rs::run_detail(run);
    CHECK(detail.find("1:30") != std::string::npos && detail.find("5 laps") != std::string::npos &&
          detail.find("auto-saved") != std::string::npos && detail.find("backup") != std::string::npos);
}

TEST(suspend_gbrn_and_ggho_roundtrip_and_large_chunk) {
    ss::BestRunChunk br;
    br.total_ms = 61234;
    br.sections = {15000, -1, 45000};
    br.current_sections = {14900};
    const Bytes br_bytes = ss::encode_best_run(br);
    CHECK(ss::parse_best_run(br_bytes) == br);

    // Corruption rejections on GBRN.
    Bytes bad_br = br_bytes;
    bad_br[0] ^= 1;
    CHECK(throws([&] { (void)ss::parse_best_run(bad_br); }));
    bad_br = br_bytes;
    bad_br.push_back(0);
    CHECK(throws([&] { (void)ss::parse_best_run(bad_br); }));
    ss::BestRunChunk invalid_br;
    invalid_br.total_ms = 0;
    CHECK(throws([&] { (void)ss::encode_best_run(invalid_br); }));

    // GGHO round-trip including NaN steer_angle bits, Given optional heading, and >1 MiB frame payload.
    const ss::RaceSnapshot solo = minimal_snapshot();
    const Bytes solo_bytes = ss::encode_snapshot(solo, 0, ss::snapshot_hash(solo), 0);

    ss::GhostChunk visit;
    ss::GhostLapChunk& gh = visit.best.emplace();
    gh.seed_snapshot = solo_bytes;
    gh.ms = 61234;
    gh.sections = {15000, 30000};
    gh.moment.units = 2;
    gh.moment.remainder = 1;
    gh.moment.frame = 42;
    gh.moment.share = 0x3E800000u; // 0.25f bits
    gh.record = Bytes{1, 2, 3, 4};
    gh.license_run = Bytes{9, 8, 7};
    gh.from_line = 1;
    gh.release_at = 0;
    // 36000 frames * 32 bytes = 1.152 MiB raw (> 1 MiB cap if GGHO were not in kGt4LargeChunks).
    gh.frames.resize(36000);
    for (size_t i = 0; i < gh.frames.size(); ++i) {
        gh.frames[i].bytes[0] = u8(i & 0xFF);
        gh.frames[i].bytes[1] = u8((i >> 8) & 0xFF);
    }
    gh.given.resize(gh.frames.size());
    gh.given[0].line_heading = gt3r::ee::F::raw(0x3F800000u);
    gh.given[0].line_mode = 2;
    gh.given[0].pit_flags = 5;
    race::CarInput held_in;
    held_in.steer = -0.5f;
    held_in.throttle = 0.75f;
    held_in.brake = 0.25f;
    held_in.handbrake = true;
    held_in.reverse = true;
    held_in.shift_lock = 3;
    held_in.control = 1;
    CHECK(std::isnan(held_in.steer_angle));
    gh.held.push_back(held_in);

    visit.current.emplace().seed_snapshot = solo_bytes;
    visit.current->frames.resize(11);
    visit.at = 11, visit.playing = solo_bytes;
    visit.counter = 3, visit.counter_at_start = 2, visit.start_v = 0.25f;
    visit.shown = false, visit.pit_flags = 3;
    const Bytes gh_bytes = ss::encode_ghost(visit);
    CHECK(gh_bytes.size() > (1u << 20));
    const ss::GhostChunk back = ss::parse_ghost(gh_bytes);
    CHECK(back.best && back.current && back.current->ms == -1 && back.current->frames.size() == 11);
    CHECK(back.playing == solo_bytes && back.at == 11 && !back.shown && back.pit_flags == 3);
    CHECK(back.counter == 3 && back.counter_at_start == 2 && back.start_v == 0.25f);
    if (!back.best) return;
    const ss::GhostLapChunk& gh_back = *back.best;
    CHECK(gh_back.ms == gh.ms && gh_back.sections == gh.sections && gh_back.record == gh.record);
    CHECK(gh_back.license_run == gh.license_run);
    CHECK(gh_back.moment.units == 2 && gh_back.moment.remainder == 1 && gh_back.moment.frame == 42 &&
          gh_back.moment.share == 0x3E800000u);
    CHECK(gh_back.from_line == 1 && gh_back.release_at == 0);
    CHECK(gh_back.frames.size() == 36000 && gh_back.frames[1234].bytes[0] == u8(1234 & 0xFF));
    CHECK(gh_back.given.size() == 36000 && gh_back.given[0].line_heading &&
          gh_back.given[0].line_heading->bits == 0x3F800000u && gh_back.given[0].line_mode == 2 &&
          gh_back.given[0].pit_flags == 5);
    CHECK(gh_back.held.size() == 1 && gh_back.held[0].handbrake && gh_back.held[0].reverse &&
          !gh_back.held[0].computer && std::isnan(gh_back.held[0].steer_angle) &&
          gh_back.held[0].shift_lock == 3 && gh_back.held[0].control == 1);

    ss::GhostChunk current;
    current.current = visit.current;
    CHECK(ss::parse_ghost(ss::encode_ghost(current)).current.has_value());
    current.playing = solo_bytes;
    CHECK(throws([&] { (void)ss::encode_ghost(current); }));
    visit.at = 36001;
    CHECK(throws([&] { (void)ss::encode_ghost(visit); }));
    Bytes bad_ghost = gh_bytes;
    bad_ghost.at(bad_ghost.size() - 1) = 2; // Invalid held flag at the end of GGHO.
    CHECK(throws([&] { (void)ss::parse_ghost(bad_ghost); }));

    // Full GT4SUSP1 checkpoint carrying GBRN + >1 MiB GGHO + GSNP feature flags.
    rs::WriteMetadata meta = minimal_meta();
    meta.feature_flags = ss::kFeatureTimeTrial;
    meta.launch.best_run_ms = br.total_ms;
    meta.launch.ghost_ms = gh.ms;
    meta.best_run = br_bytes;
    meta.ghost = gh_bytes;
    const Bytes rec{0x47, 0x54, 0x34, 0x52};
    const Bytes file = rs::write_checkpoint(solo, 120, rec, meta, 3, xs::Compression::Zstd);
    const rs::Checkpoint cp = rs::parse_checkpoint(file);
    CHECK((cp.snapshot.feature_flags & ss::kFeatureTimeTrial) != 0);
    CHECK((cp.snapshot.feature_flags & ss::kFeatureGhost) != 0);
    CHECK(cp.best_run == br_bytes && cp.ghost == gh_bytes);
    CHECK(rs::valid_launch_context(cp.context, cp.launch));

    // Mismatch between GLCH.best_run_ms and GBRN.total_ms must fail write_checkpoint.
    rs::WriteMetadata bad_meta = meta;
    bad_meta.launch.best_run_ms = br.total_ms + 1;
    CHECK(throws([&] { (void)rs::write_checkpoint(solo, 120, rec, bad_meta, 3, xs::Compression::Zstd); }));

    // Unknown snapshot feature flag must fail write_checkpoint.
    rs::WriteMetadata bad_flag = meta;
    bad_flag.feature_flags = 1u << 30;
    CHECK(throws([&] { (void)rs::write_checkpoint(solo, 120, rec, bad_flag, 3, xs::Compression::Zstd); }));
}

TEST(suspend_valid_launch_context_rejects_bad_modes) {
    xs::Context ctx;
    ctx.car_count = 2;
    ctx.course_label = "tsukuba";
    ss::LaunchShell launch;
    launch.sequence = "solo_event";
    launch.course = "tsukuba";
    launch.car = "car_a";
    launch.entries = {"car_a", "car_b"};
    std::string err;
    CHECK(rs::valid_launch_context(ctx, launch, &err));

    launch.sequence = "split_battle";
    CHECK(!rs::valid_launch_context(ctx, launch, &err) && !err.empty());
    launch.sequence = "machinetest";
    launch.machine_test = 0;
    CHECK(!rs::valid_launch_context(ctx, launch, &err));
    launch.machine_test = 2;
    CHECK(rs::valid_launch_context(ctx, launch, &err));
    launch.course = "other_course";
    CHECK(!rs::valid_launch_context(ctx, launch, &err));
}

TEST(suspend_read_launch_shell_skips_large_chunks) {
    const ss::RaceSnapshot solo = minimal_snapshot();
    rs::WriteMetadata meta = minimal_meta("fedcba9876543210");
    meta.launch.sequence = "championship";
    meta.launch.career_linked = 1;
    meta.launch.save_card_id = "card_a";
    meta.launch.garage_slot = 7;
    const Bytes rec{0x47, 0x54, 0x34, 0x52};
    Bytes file = rs::write_checkpoint(solo, 120, rec, meta, 3, xs::Compression::Zstd);

    const std::optional<ss::LaunchShell> fast = rs::read_launch_shell(file);
    CHECK(fast && fast->sequence == "championship" && fast->career_linked == 1 &&
          fast->save_card_id == "card_a" && fast->garage_slot == 7);

    // Corrupting the GRCP compressed payload bytes leaves GLCH readable (proves read_launch_shell does not inflate GRCP).
    const std::vector<xs::DirectoryEntry> dir = xs::parse_container_directory(file, ss::kGt4Container);
    bool corrupted = false;
    for (const xs::DirectoryEntry& e : dir) {
        if (e.type == xs::tag("GRCP") && e.stored_bytes > 2) {
            file[size_t(e.payload_offset + e.stored_bytes / 2)] ^= 0xFF;
            corrupted = true;
            break;
        }
    }
    CHECK(corrupted);
    CHECK(throws([&] { (void)rs::parse_checkpoint(file); }));
    const std::optional<ss::LaunchShell> still_ok = rs::read_launch_shell(file);
    CHECK(still_ok && still_ok->sequence == "championship" && still_ok->garage_slot == 7);
}
