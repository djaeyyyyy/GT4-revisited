// Opt-in synthetic endurance benchmark for GT4SUSP1 (enabled with GT4R_SUSPEND_BENCH=full, skipped otherwise).
// Measures 6-car varied-input LogWriter prefixes at 10 min, 1 h, and 24 h (60 Hz): raw GRCP size, zstd-3 (manual)
// vs zlib-1 (background) checkpoint size, encode/decode/sweep/probe/GLCH timings.

#include "test_framework.h"

#include "gt4r/race/race_log.h"
#include "gt4r/race/suspend_checkpoint.h"
#include "gt4r/sim/suspend_chunks.h"
#include "gt4r/sim/suspend_snapshot.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

using namespace gt4r;
namespace ss = gt4r::sim::suspend;
namespace rs = gt4r::race::suspend;
namespace xs = gt3r::sim::exact::suspend;

using Clock = std::chrono::steady_clock;

double ms_since(Clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
}

ss::RaceSnapshot synthetic_snapshot(size_t cars) {
    ss::RaceSnapshot s;
    s.global.gt4_rules = 1;
    s.global.step_rate_fifty = 0;
    s.cars.resize(cars);
    for (auto& c : s.cars) c.equipment = sim::Equipment{};
    s.flow.cars.resize(cars);
    s.flow.order.resize(cars);
    for (size_t i = 0; i < cars; ++i) s.flow.order[i] = i;
    return s;
}

race::LogWriter build_synthetic_log(u32 ticks, size_t cars) {
    race::LogWriter writer;
    std::vector<race::CarInput> inputs(cars);
    std::vector<race::PadRecord> pads(cars);
    for (size_t i = 0; i < cars; ++i) inputs[i].pad = &pads[i];
    u32 rng = 0x12345678u;
    auto next_u32 = [&] {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return rng;
    };
    for (u32 t = 0; t < ticks; ++t) {
        // Player drives with continuous varied inputs; 5 AI cars change steering/throttle realistically every few ticks.
        const float phase = float(t) * 0.01f;
        inputs[0].steer = std::sin(phase);
        inputs[0].throttle = (t % 300) < 240 ? 1.0f : 0.0f;
        inputs[0].brake = (t % 300) >= 240 && (t % 300) < 275 ? 0.8f : 0.0f;
        pads[0].bytes[0] = 0x07;
        pads[0].bytes[1] = 0x03;
        const s16 steer_i = s16(inputs[0].steer * 4096.0f);
        std::memcpy(&pads[0].bytes[4], &steer_i, 2);
        pads[0].bytes[8] = u8(inputs[0].throttle * 255.0f);
        pads[0].bytes[10] = u8(inputs[0].brake * 255.0f);
        for (size_t i = 1; i < cars; ++i) {
            if (((t + i) % 6) == 0) {
                inputs[i].computer = true;
                inputs[i].steer_angle = float(int(next_u32() % 2001) - 1000) * 0.0005f;
                inputs[i].throttle = ((t + i * 37) % 240) < 200 ? 1.0f : 0.2f;
                inputs[i].brake = ((t + i * 37) % 240) >= 200 ? 0.6f : 0.0f;
                pads[i].bytes[0] = 0x01;
                pads[i].bytes[8] = u8(inputs[i].throttle * 255.0f);
            }
        }
        writer.step(inputs, false, false, 0);
    }
    return writer;
}

void bench_tier(const char* name, u32 ticks) {
    constexpr size_t kCars = 6;
    const auto writer = build_synthetic_log(ticks, kCars);
    const Bytes& log = writer.bytes();
    const ss::RaceSnapshot snap = synthetic_snapshot(kCars);
    rs::WriteMetadata meta;
    meta.identity.app_version = "bench";
    meta.identity.tick_hz = 60;
    meta.step_count = ticks;
    meta.run_id = "0123456789abcdef";
    meta.display = std::string("Bench ") + name;
    meta.launch.sequence = "solo_event";
    meta.launch.course = "tsukuba";
    meta.launch.car = "car0";
    for (size_t i = 0; i < kCars; ++i) meta.launch.entries.push_back("car" + std::to_string(i));

    const Clock::time_point ts = Clock::now();
    const race::LogSweep sweep = race::sweep_log(log);
    const double sweep_ms = ms_since(ts);
    CHECK(sweep.steps == ticks);

    struct Codec {
        const char* label;
        u32 reason;
        xs::Compression comp;
        int level;
    };
    const Codec codecs[2] = {
        {"zstd-3", 1, xs::Compression::Zstd, 3},
        {"zlib-1", 2, xs::Compression::Zlib, 1},
    };
    for (const Codec& c : codecs) {
        meta.creation_reason = c.reason;
        const Clock::time_point tw = Clock::now();
        Bytes file;
        bool wrote = false;
        std::string err;
        try {
            file = rs::write_checkpoint(snap, ticks, log, meta, c.level, c.comp);
            wrote = true;
        } catch (const std::exception& e) {
            err = e.what();
        }
        const double write_ms = ms_since(tw);
        CHECK(wrote);
        if (!wrote) {
            std::printf("  BENCH %-6s %-6s raw=%.2f MiB sweep=%.1f ms WRITE FAILED: %s\n", name, c.label,
                        double(log.size()) / (1024.0 * 1024.0), sweep_ms, err.c_str());
            continue;
        }
        const Clock::time_point tp = Clock::now();
        const auto probe = rs::probe_checkpoint(file);
        const double probe_ms = ms_since(tp);
        CHECK(probe.state == gt3r::race::suspend::CheckpointFileState::StructurallyValid);

        const Clock::time_point tl = Clock::now();
        const auto launch = rs::read_launch_shell(file);
        const double glch_ms = ms_since(tl);
        CHECK(launch.has_value());

        const Clock::time_point tr = Clock::now();
        const rs::Checkpoint parsed = rs::parse_checkpoint(file);
        const double read_ms = ms_since(tr);
        CHECK(parsed.record == log);

        std::printf("  BENCH %-6s %-6s raw=%6.2f MiB file=%5.2f MiB write=%7.1f ms read=%7.1f ms sweep=%6.1f ms probe=%5.2f ms glch=%5.2f ms\n",
                    name, c.label, double(log.size()) / (1024.0 * 1024.0), double(file.size()) / (1024.0 * 1024.0),
                    write_ms, read_ms, sweep_ms, probe_ms, glch_ms);
    }
}

} // namespace

TEST(suspend_endurance_benchmark) {
    const char* env = std::getenv("GT4R_SUSPEND_BENCH");
    if (!env || std::strcmp(env, "full") != 0) SKIP("opt-in endurance benchmark (set GT4R_SUSPEND_BENCH=full)");
    std::printf("\n");
    bench_tier("10min", 60u * 60u * 10u);
    bench_tier("1h", 60u * 60u * 60u);
    bench_tier("24h", 60u * 60u * 60u * 24u);
}
