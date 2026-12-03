#include "gt4r/app/performance_hint.h"

#include "base/log.h"

#if defined(__ANDROID__)
#include <dlfcn.h>
#include <time.h>
#include <unistd.h>
#endif

namespace gt4r {

#if defined(__ANDROID__)
namespace {

// libandroid's hint calls (Android 13, API 33), looked up when the game runs: the app also runs on older systems.
struct HintCalls {
    void* (*manager)() = nullptr;
    void* (*create)(void* manager, const int32_t* threads, size_t count, int64_t target_ns) = nullptr;
    int (*set_target)(void* session, int64_t target_ns) = nullptr;
    int (*report)(void* session, int64_t actual_ns) = nullptr;
    void (*close)(void* session) = nullptr;
};

const HintCalls* hint_calls() {
    static const HintCalls calls = [] {
        HintCalls c;
        void* lib = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
        if (!lib) return c;
        c.manager = reinterpret_cast<decltype(c.manager)>(dlsym(lib, "APerformanceHint_getManager"));
        c.create = reinterpret_cast<decltype(c.create)>(dlsym(lib, "APerformanceHint_createSession"));
        c.set_target = reinterpret_cast<decltype(c.set_target)>(dlsym(lib, "APerformanceHint_updateTargetWorkDuration"));
        c.report = reinterpret_cast<decltype(c.report)>(dlsym(lib, "APerformanceHint_reportActualWorkDuration"));
        c.close = reinterpret_cast<decltype(c.close)>(dlsym(lib, "APerformanceHint_closeSession"));
        return c;
    }();
    return calls.manager && calls.create && calls.set_target && calls.report && calls.close ? &calls : nullptr;
}

int64_t thread_cpu_ns() {
    timespec t{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) != 0) return -1;
    return int64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
}

} // namespace

PerformanceHint::~PerformanceHint() {
    if (session_) hint_calls()->close(session_);
}

void PerformanceHint::frame(int64_t target_ns) {
    if (unavailable_) return;
    const int64_t cpu = thread_cpu_ns();
    const int64_t work = last_cpu_ns_ >= 0 && cpu >= 0 ? cpu - last_cpu_ns_ : 0;
    last_cpu_ns_ = cpu;
    if (target_ns <= 0) return;
    const HintCalls* calls = hint_calls();
    if (!session_) {
        void* manager = calls ? calls->manager() : nullptr;
        const int32_t thread = int32_t(gettid());
        session_ = manager ? calls->create(manager, &thread, 1, target_ns) : nullptr;
        if (!session_) {
            unavailable_ = true;
            LOG_INFO("Performance hint: not offered by this system");
            return;
        }
        target_ns_ = target_ns;
        LOG_INFO("Performance hint: %.2f ms of the game thread's work a frame", double(target_ns) / 1e6);
    } else if (target_ns != target_ns_) {
        calls->set_target(session_, target_ns);
        target_ns_ = target_ns;
        LOG_INFO("Performance hint: %.2f ms of the game thread's work a frame", double(target_ns) / 1e6);
    }
    // (Over a second: not one frame's work; nothing is said of it.)
    if (work > 0 && work < 1000000000) calls->report(session_, work);
}

#else

PerformanceHint::~PerformanceHint() = default;

void PerformanceHint::frame(int64_t) {}

#endif

} // namespace gt4r
