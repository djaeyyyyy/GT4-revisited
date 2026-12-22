#include "gt4r/race/replay_start.h"

#include "gt4r/race/race_log.h"

namespace gt4r::race {

ReplayStart replay_start(ByteSpan log, Conductor conductor, float start_speed, int start_kind, int hz) {
    constexpr int kPitStart = 6, kFreeRun = 3; // (WorldEntry::start_kind: a free practice's, a free run's)
    ReplayStart s;
    const bool moving = start_speed > 0 && start_kind != kPitStart;
    LogReader r(log);
    ByteReader p;
    int steps = 0;
    while (!r.done()) {
        const LogOp op = r.next(p);
        if (op == LogOp::Step) {
            if (++steps > 1) continue;
            const LoggedStep& first = r.step(p);
            if (first.hold) {
                // (The step's count is the one after it: the whole hold less one.)
                const int hold = int(first.hold_left) + 1;
                s.type = hold == start_hold_steps(StartType::Ten, 0, hz)     ? StartType::Ten
                         : hold == start_hold_steps(StartType::Eight, 0, hz) ? StartType::Eight
                                                                         : StartType::Given;
                if (s.type == StartType::Given) s.seconds = hold / hz;
                return s;
            }
            if (!moving) return s;
            s.type = conductor == Conductor::Other ? StartType::Rolling : StartType::Moving;
        } else if (op == LogOp::ReleaseStart && steps > 0 && p.s32v() == 0) {
            s.release_step = steps;
            if (start_kind == kFreeRun) s.hand_over_step = steps;
            return s;
        }
    }
    return s;
}

} // namespace gt4r::race
