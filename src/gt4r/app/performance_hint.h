#pragma once

// Android 13 and later: the frame's budget and the time its work took on the game's thread, told to the system each frame, so
// the CPU's clocks follow the frames (raised when the work runs late, lowered when it has time to spare) rather than the load
// the system sees. The time is the thread's CPU time: waiting for the display or the GPU is not work. Elsewhere, and on a
// system without it, nothing.

#include <cstdint>

namespace gt4r {

class PerformanceHint {
public:
    PerformanceHint() = default;
    PerformanceHint(const PerformanceHint&) = delete;
    PerformanceHint& operator=(const PerformanceHint&) = delete;
    ~PerformanceHint();

    // Once a frame, on the thread whose work it is: the frame's budget in nanoseconds (0: the frame is not reported). The work
    // reported is the thread's since the last call.
    void frame(int64_t target_ns);

private:
    void* session_ = nullptr;
    bool unavailable_ = false;
    int64_t target_ns_ = 0, last_cpu_ns_ = -1;
};

} // namespace gt4r
