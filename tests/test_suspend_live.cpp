// The suspend checkpoint's live-log continuation tests (docs/formats/suspend.md): a writer resumed from a record's
// prefix (or a pre-validated LogSweep) encodes the steps that follow bit for bit as the writer that never stopped, and
// malformed prefixes or sweeps are rejected.

#include "net_machines.h"

#include "gt4r/race/race_log.h"

#include <cstring>

using namespace gt4r;
using namespace gt4r::test::net;

namespace {

race::CarInput drive_input(float steer, float throttle, bool pad = false, int step = 0) {
    race::CarInput in;
    in.steer = steer, in.throttle = throttle, in.brake = 0.0f, in.steer_angle = NAN;
    in.control = 2;
    if (pad) {
        static race::PadRecord frame;
        for (size_t i = 0; i < frame.bytes.size(); ++i) frame.bytes[i] = u8(i * 7 + step * 3);
        in.pad = &frame;
    }
    return in;
}

// A log of `steps` steps over `cars` cars whose inputs keep changing, with the operations a race makes between
// its steps interleaved. `mutations`: the setup operations included (what sweep_log collects).
race::LogWriter write_race_log(size_t cars, int steps, bool mutations) {
    race::LogWriter w;
    for (int s = 0; s < steps; ++s) {
        std::vector<race::CarInput> inputs(cars);
        for (size_t i = 0; i < cars; ++i) {
            inputs[i] = drive_input(float((s + i) % 7) * 0.1f - 0.3f, float((s * 3 + i) % 5) * 0.2f, i == 0, s);
            inputs[i].shift_up = (s + i) % 11 == 0, inputs[i].handbrake = s % 13 == 0;
        }
        w.step(inputs, s == 2, s % 3 == 0, s == 2 ? 90 : 0);
        if (s == 3) {
            race::ByteWriter b;
            b.s32v(0), b.s32v(3), b.s32v(1);
            w.op(race::LogOp::Command, b); // (B-spec pace and overtake)
        }
        if (mutations && s == 4) {
            race::ByteWriter b;
            b.s32v(0), b.u8v(1), b.u8v(0), b.u8v(1), b.u8v(0), b.u8v(0), b.u16v(4), b.u16v(7);
            w.op(race::LogOp::SetPlayer, b);
        }
        if (mutations && s == 5) {
            race::ByteWriter b;
            b.s32v(1), b.u8v(1);
            std::array<u8, 0x20> condition{};
            for (size_t k = 0; k < condition.size(); ++k) condition[k] = u8(k);
            b.bytes(condition);
            w.op(race::LogOp::SetCondition, b);
        }
        if (s == 6) {
            race::ByteWriter b;
            b.s32v(1);
            w.op(race::LogOp::Pit, b);
        }
    }
    return w;
}

} // namespace

TEST(suspend_log_sweep_reconstruction) {
    // A swept log lands on the writer's own continuation state.
    race::LogWriter w = write_race_log(4, 40, true);
    CHECK(w.matches_sweep(w.bytes()));
    const race::LogSweep sweep = race::sweep_log(w.bytes());
    CHECK(sweep.steps == 40);
    CHECK(sweep.cars == 4);
    CHECK(sweep.setup_mutations.size() == 2);
    CHECK(sweep.setup_mutations[0].first == race::LogOp::SetPlayer);
    CHECK(sweep.setup_mutations[1].first == race::LogOp::SetCondition);

    // A trailing operation keeps the last step, including an unchanged pad. The sweep owns its copy.
    const race::ByteWriter mutation{sweep.setup_mutations[1].second};
    w.clear();
    w.op(race::LogOp::SetCondition, mutation);
    const race::LogSweep empty = race::sweep_log(w.bytes());
    CHECK(empty.steps == 0 && empty.last.empty() && empty.setup_mutations.size() == 1);
    const race::CarInput input = drive_input(0.5f, 1.0f, true, 7);
    w.step({&input, 1}, false, false, 0);
    w.step({&input, 1}, true, true, 12);
    w.op(race::LogOp::SetCondition, mutation);
    const race::LogSweep last = race::sweep_log(w.bytes());
    CHECK(last.steps == 2 && last.hold && last.player_by_computer && last.hold_left == 12);
    CHECK(last.last.size() == 1 && last.last[0].first.pad == &last.last[0].second);
    CHECK(last.last.size() == 1 && last.last[0].second.bytes == input.pad->bytes);
    CHECK(last.setup_mutations.size() == 2 && w.matches_sweep(w.bytes()));
}

TEST(suspend_log_resume_byte_identical) {
    // A race of 80 steps written through by one writer; another resumed from the first 40 steps' prefix
    // writes the rest from the same inputs — the two streams one stream, bit for bit.
    race::LogWriter through;
    race::LogWriter resumed;
    bool split = false;
    for (int s = 0; s < 80; ++s) {
        std::vector<race::CarInput> inputs(4);
        for (size_t i = 0; i < 4; ++i) {
            inputs[i] = drive_input(float((s + i) % 7) * 0.1f - 0.3f, float((s * 3 + i) % 5) * 0.2f, i == 0, s);
            inputs[i].shift_up = (s + i) % 11 == 0, inputs[i].handbrake = s % 13 == 0;
        }
        through.step(inputs, s == 2, s % 3 == 0, s == 2 ? 90 : 0);
        if (!split) {
            if (s == 39) {
                resumed.resume_from(through.bytes(), through.steps());
                split = true;
            }
        } else resumed.step(inputs, s == 2, s % 3 == 0, s == 2 ? 90 : 0);
        // (the race's operations between steps interleave in both alike)
        if (s == 3 || s == 50) {
            race::ByteWriter b;
            b.s32v(0), b.s32v(3), b.s32v(1);
            through.op(race::LogOp::Command, b);
            if (split) resumed.op(race::LogOp::Command, b);
        }
    }
    CHECK(split);
    CHECK(resumed.steps() == through.steps());
    CHECK(resumed.bytes() == through.bytes());
}

TEST(suspend_log_resume_rejections) {
    race::LogWriter w = write_race_log(2, 10, false);
    race::LogWriter r;
    // A step count that is not the log's.
    bool threw = false;
    try {
        r.resume_from(w.bytes(), w.steps() + 1);
    } catch (const std::exception&) { threw = true; }
    CHECK(threw);
    // A truncated log.
    threw = false;
    try {
        r.resume_from(ByteSpan(w.bytes().data(), w.bytes().size() - 2), 10);
    } catch (const std::exception&) { threw = true; }
    CHECK(threw);
    // Bytes that are no log.
    threw = false;
    try {
        const std::array<u8, 4> junk{0xFF, 0xFF, 0xFF, 0xFF};
        r.resume_from(ByteSpan(junk.data(), junk.size()), 0);
    } catch (const std::exception&) { threw = true; }
    CHECK(threw);
    // Pre-validated sweep reuse matches, and an inconsistent sweep car count is rejected.
    const race::LogSweep sweep = race::sweep_log(w.bytes());
    r.resume_from(w.bytes(), sweep);
    CHECK(r.steps() == w.steps());
    CHECK(r.bytes() == w.bytes());
    race::LogSweep bad = sweep;
    bad.cars = u8(bad.cars + 1);
    threw = false;
    try {
        r.resume_from(w.bytes(), bad);
    } catch (const std::exception&) { threw = true; }
    CHECK(threw);
}
