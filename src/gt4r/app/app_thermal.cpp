// Thermal control on Android phones and tablets ([video] thermal = auto | off).

#include "gt4r/app/app.h"
#include "gt4r/app/thermal_pacing.h"

#include "base/log.h"
#include "platform/display_rate.h"

#include <cstdio>
#include <string>
#include <utility>

namespace gt4r {

namespace {

constexpr double kPollS = 2;   // the thermal reading's period (Android gives no new headroom within a second)
constexpr int kForecastS = 10; // the headroom forecast this far ahead
constexpr double kTraceS = 30; // a line of the state in the log, during a race

double now_s() { return double(SDL_GetTicksNS()) / 1e9; }

void* android_window(SDL_Window* w) { return w ? SDL_GetPointerProperty(SDL_GetWindowProperties(w), SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, nullptr) : nullptr; }

std::string step_name(const gt3r::render::ThermalGovernor& governor, size_t i, gt3r::render::FrameRateTarget target) {
    if (i == 0 && target == gt3r::render::FrameRateTarget::Unlimited) return "unlimited (panel maximum " + gt3r::render::describe(governor.ladder()[i]) + ")";
    return gt3r::render::describe(governor.ladder()[i]);
}

} // namespace

void App::thermal_start() {
#if defined(SDL_PLATFORM_ANDROID) && !GT3R_XR
    race_logging_ = thermal_control_allowed(run_, bool(benchmark_), device_testing());
    if (race_logging_) thermal_monitor_.open(); // report the system status even without pacing
    const bool on = video_.thermal && race_logging_;
#else
    constexpr bool on = false;
#endif
    thermal_on_ = on;
    auto modes = race_logging_ ? gt3r::platform::display_refresh_rates() : std::vector<float>{};
    thermal_top_hz_ = gt3r::render::preferred_refresh_hz(modes, video_.frame_rate_target);
    thermal_hz_asked_ = -1;
    thermal_surface_ = nullptr;
    if (!on) {
        if (!race_logging_) thermal_monitor_.close();
        LOG_INFO("Thermal governor: off");
        return;
    }
    const float top = thermal_top_hz_ > 0 ? thermal_top_hz_ : float(refresh_rate());
    thermal_.reset(thermal_steps(std::move(modes), top, video_.frame_rate_target));
    std::string steps;
    for (size_t i = 0; i < thermal_.ladder().size(); ++i) steps += (i ? " | " : "") + step_name(thermal_, i, video_.frame_rate_target);
    const gt3r::render::ThermalTuning& t = thermal_.tuning();
    LOG_INFO("Thermal governor: on; warm at %.2f, hot at %.2f, cool under %.2f (headroom %d s ahead); steps: %s", double(t.warm), double(t.hot),
             double(t.cool), kForecastS, steps.c_str());
    const double now = now_s();
    thermal_.thermal(now, thermal_monitor_.headroom(kForecastS), thermal_monitor_.status());
    thermal_poll_s_ = now + kPollS, thermal_trace_s_ = now + kTraceS;
}

double App::thermal_apply(float hz) {
    const auto pace = thermal_on_ ? thermal_pacing(thermal_, thermal_top_hz_, hz, video_.vsync) : ThermalPacing{thermal_top_hz_, 0};
    if (void* surface = android_window(window_); thermal_resumed_.exchange(false) || pace.preferred_hz != thermal_hz_asked_ || surface != thermal_surface_) {
        thermal_hz_asked_ = pace.preferred_hz;
        thermal_surface_ = surface;
        gt3r::platform::prefer_refresh_hz(pace.preferred_hz, surface);
    }
    return pace.limit;
}

void App::thermal_frame(double wall_ms, bool judged) {
    if (!thermal_on_ || unpaced_) return;
    const double now = now_s();
    const float hz = float(refresh_rate());
    // Keep judging races and replays even when Android delays or declines a mode change.
    const bool race = judged && !screens_.empty() && screens_.back()->view_fills_narrow();
    thermal_.frame(now, wall_ms, race && judge_thermal_frames(thermal_), hz);
    const bool poll = now >= thermal_poll_s_;
    if (poll) {
        thermal_poll_s_ = now + kPollS;
        thermal_.thermal(now, thermal_monitor_.headroom(kForecastS), thermal_monitor_.status());
    }
    gt3r::render::ThermalGovernor::Change c;
    const bool changed = thermal_.take_change(c);
    if (changed) {
        char fps[48] = "";
        if (c.fps > 0) std::snprintf(fps, sizeof fps, ", %.1f fps over the last seconds", c.fps);
        LOG_INFO("Thermal: %s -> %s (%s%s; headroom %.2f, status %d %s, %.1f fps shown)", step_name(thermal_, c.from, video_.frame_rate_target).c_str(),
                 step_name(thermal_, c.to, video_.frame_rate_target).c_str(), c.why.c_str(), fps, double(thermal_.headroom()), thermal_.status(),
                 gt3r::platform::thermal_status_word(thermal_.status()), fps_shown_);
    }
    if (poll || changed || thermal_resumed_.load()) apply_frame_limit();
    if (race && now >= thermal_trace_s_) {
        thermal_trace_s_ = now + kTraceS;
        char target[48] = "unlimited";
        if (rates_.draw > 0) std::snprintf(target, sizeof target, "%.1f fps", rates_.draw);
        else if (video_.vsync) std::snprintf(target, sizeof target, "vsync");
        LOG_INFO("Thermal: headroom %.2f, status %d (%s), %s; %s target, %.1f fps shown, display at %.1f Hz", double(thermal_.headroom()), thermal_.status(),
                 gt3r::platform::thermal_status_word(thermal_.status()), gt3r::render::heat_word(thermal_.heat()),
                 target, fps_shown_, double(hz));
    }
}

} // namespace gt4r
