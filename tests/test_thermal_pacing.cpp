// Android's display preferences and SDL's frame limit, including runs that open a window just to measure the device.

#include "test_framework.h"

#include "gt4r/app/thermal_pacing.h"
#include "gt4r/app/unseen_window.h"
#include "app/frame_rate_choices.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string_view>

using gt3r::render::FrameRateTarget;
using gt3r::render::frame_rates;
using gt3r::render::ThermalGovernor;
using gt4r::settings::RunMode;
using gt4r::thermal_pacing;
using gt4r::thermal_control_allowed;
using gt4r::thermal_steps;

TEST(thermal_control_skips_both_benchmarks) {
    const auto env = [](const char*) -> const char* { return nullptr; };
    const RunMode device = RunMode::of({"--visible", "--pace", "off", "--device-test", "result.ini"}, env);
    const RunMode benchmark = RunMode::of({"--visible", "--benchmark", "race"}, env);
    CHECK(!device.scripted && !benchmark.scripted);
    CHECK(!thermal_control_allowed(device, false, true));
    CHECK(!thermal_control_allowed(benchmark, true, false));
    CHECK(!thermal_control_allowed(RunMode::of({"--visible", "--shot", "picture.png"}, env), false, false));
    CHECK(!thermal_control_allowed(RunMode::of({"--headless"}, env), false, false));
    CHECK(thermal_control_allowed(RunMode::of({}, env), false, false));
}

TEST(thermal_control_requests_the_players_mode_even_when_android_starts_at_60) {
    ThermalGovernor g;
    g.reset(thermal_steps({120, 90, 60}, 120, FrameRateTarget::Unlimited));
    const auto match = thermal_pacing(g, 120, 120, true);
    CHECK(match.preferred_hz == 120 && match.limit == 0);
    using gt3r::render::preferred_refresh_hz;
    using enum FrameRateTarget;
    CHECK(preferred_refresh_hz({60, 120, 90}, Unlimited) == 120);
    CHECK(preferred_refresh_hz({60, 120, 90}, Fps90) == 90);
    CHECK(preferred_refresh_hz({60, 119.88f}, Fps120) == 119.88f);
    CHECK(preferred_refresh_hz({60, 120}, Fps90) == 0);
    CHECK(preferred_refresh_hz({}, Unlimited) == 0);
    // Keep the request while waiting for Android to leave 60 Hz.
    const auto stock = thermal_pacing(g, 120, 60, false);
    CHECK(stock.preferred_hz == 120 && stock.limit == 120);
    CHECK(frame_rates(FrameRateTarget::Unlimited, 60, 0, false, stock.limit).draw == 120);
    g.thermal(0, 0.82f, 2);
    CHECK(thermal_pacing(g, 120, 60, true).preferred_hz == 0);
}

TEST(thermal_control_follows_the_actual_mode_and_vsync) {
    ThermalGovernor g;
    g.reset(thermal_steps({120, 90, 60}, 120, FrameRateTarget::Unlimited));
    g.thermal(0, 0.82f, 2);
    // The 90 Hz mode is pending or refused. Draw on every other refresh until Android changes it.
    const auto pending = thermal_pacing(g, 120, 120, true);
    CHECK(pending.preferred_hz == 90 && pending.limit == 60);
    const auto switched = thermal_pacing(g, 120, 90, true);
    CHECK(switched.preferred_hz == 90 && switched.limit == 0);
    const auto immediate = thermal_pacing(g, 120, 90, false);
    CHECK(immediate.preferred_hz == 90 && immediate.limit == 90);
    g.thermal(2, 0.4f, 0);
    g.thermal(22, 0.4f, 0);
    CHECK(g.step() == 0 && thermal_pacing(g, 120, 90, true).preferred_hz == 120);
    CHECK(thermal_pacing(g, 120, 90, false).limit == 120);

    g.thermal(24, 0.98f, 3);
    CHECK(thermal_pacing(g, 120, 120, true).limit == 60);
    g.thermal(28, 0.98f, 3);
    CHECK(thermal_pacing(g, 120, 120, true).limit == 60);
    CHECK(thermal_pacing(g, 120, 90, true).limit == 60);
    CHECK(thermal_pacing(g, 120, 0, true).limit == 60);
}

TEST(automatic_unlimited_follows_panel_maximum_and_off_removes_the_cap) {
    using enum FrameRateTarget;
    for (float max_hz : {60.f, 90.f, 119.88f, 120.f, 144.f, 165.f}) {
        const std::vector<float> modes{60, max_hz};
        const float top = gt3r::render::preferred_refresh_hz(modes, Unlimited);
        ThermalGovernor g;
        g.reset(thermal_steps(modes, top, Unlimited));
        g.thermal(0, 0.60f, 0);
        CHECK(thermal_pacing(g, top, 60, false).limit == max_hz);
        CHECK(thermal_pacing(g, top, max_hz, true).limit == 0);
        CHECK(frame_rates(Unlimited, max_hz, 0, false).draw == 0);
        g.thermal(2, 0.98f, 3);
        CHECK(thermal_pacing(g, top, max_hz, false).limit >= 59.9f);
        for (int i = 1; i < 10; ++i) g.thermal(2 + 20 * i, 0.4f, 0);
        CHECK(thermal_pacing(g, top, max_hz, false).limit == max_hz);
    }
}

TEST(thermal_control_respects_target_changes_on_a_hot_phone) {
    using enum FrameRateTarget;
    ThermalGovernor g;
    // The display started at 90 Hz and is now at 60. A hot reading can immediately
    // step down again when changing the setting restarts the governor.
    for (const auto target : {Unlimited, Fps60, Fps30, Unlimited}) {
        g.reset(thermal_steps({90, 60}, 90, target));
        g.thermal(0, 0.98f, 3);
        for (bool vsync : {false, true}) {
            const auto pace = thermal_pacing(g, 90, 60, vsync);
            const auto rates = frame_rates(target, 60, 0, false, pace.limit);
            gt3r::render::DrawClock clock;
            int draws = 0;
            for (int i = 0; i < 60; ++i)
                if (clock.advance(i * 1000000000ULL / 60, 1.0 / 60, rates)) ++draws;
            CHECK(draws == (target == Fps30 ? 30 : 60));
            CHECK(rates.update == 60 || (vsync && rates.update == 0));
        }
    }
}

TEST(thermal_control_keeps_a_60_fps_floor_after_slow_race_frames) {
    ThermalGovernor g;
    g.reset(thermal_steps({90}, 90, FrameRateTarget::Unlimited));
    g.thermal(0, 0.4f, 0);
    for (int i = 0; i < 400; ++i) g.frame(i * 0.025, 25, judge_thermal_frames(g), 90);
    CHECK(g.step() == 0 && thermal_pacing(g, 90, 90, false).limit == 90);
    g.thermal(10, 0.82f, 2);
    CHECK(judge_thermal_frames(g));
    CHECK(g.step() > 0 && g.current().fps == 60);
    // The display may stay at 90 or change to a mode that wasn't advertised.
    CHECK(thermal_pacing(g, 90, 90, false).limit == 60);
    CHECK(thermal_pacing(g, 90, 60, false).limit == 60);
    CHECK(thermal_pacing(g, 90, 59.94f, false).limit == 59.94f);
    CHECK(thermal_pacing(g, 90, 30, false).limit == 60);
}

TEST(frame_rate_choices_match_modes_instead_of_row_numbers) {
    using enum FrameRateTarget;
    const gt3r::FrameRateChoices pixel({60, 119.88f, 120}, Fps120);
    CHECK(pixel.targets == std::vector<FrameRateTarget>({Fps30, Fps60, Fps120, Unlimited}));
    CHECK(pixel.selected == 2 && pixel.labels[pixel.selected] == "120 fps");
    const gt3r::FrameRateChoices ninety({89.91f, 60}, Unlimited);
    CHECK(ninety.targets == std::vector<FrameRateTarget>({Fps30, Fps60, Fps90, Unlimited}));
    CHECK(ninety.selected == 3);
    const gt3r::FrameRateChoices both({60, 90, 120}, Fps90);
    CHECK(both.targets == std::vector<FrameRateTarget>({Fps30, Fps60, Fps90, Fps120, Unlimited}));
    const gt3r::FrameRateChoices unknown({}, Unlimited);
    CHECK(unknown.targets == std::vector<FrameRateTarget>({Fps30, Fps60, Unlimited}));
    const gt3r::FrameRateChoices saved({60}, Fps120);
    CHECK(saved.targets[saved.selected] == Fps120 && saved.labels[saved.selected] == "120 fps (saved)");
}

TEST(high_frame_rate_targets_handle_delayed_refresh_and_heat) {
    using enum FrameRateTarget;
    for (const auto target : {Fps90, Fps120}) {
        const double fps = target == Fps90 ? 90 : 120;
        ThermalGovernor g;
        g.reset(thermal_steps({120, 90, 60}, 60, target));
        CHECK(g.current().fps == fps);
        const auto start = frame_rates(target, 60, 0, false, thermal_pacing(g, fps, 60, false).limit);
        CHECK(start.draw == fps && start.update == fps);
        CHECK(frame_rates(target, fps * 0.999, 0, false).draw == fps * 0.999);
        g.thermal(0, 0.98f, 3);
        CHECK(frame_rates(target, 90, 0, false, thermal_pacing(g, fps, 90, false).limit).draw == 60);
        g.thermal(2, 0.4f, 0);
        g.thermal(22, 0.4f, 0);
        g.thermal(42, 0.4f, 0);
        CHECK(g.step() == 0 && thermal_pacing(g, fps, fps, false).limit == fps);
    }
}

// A minimized or hidden window's race is left out of its picture, but never in a run whose pictures count.
TEST(unseen_window_runs) {
    using gt4r::UnseenRun;
    const auto with = [](bool UnseenRun::*field, bool value = true) {
        UnseenRun r;
        r.minimized = true, r.shown_again = false;
        r.*field = value;
        return gt4r::unseen(r);
    };
    CHECK(with(&UnseenRun::minimized));
    CHECK(!with(&UnseenRun::minimized, false)); // on the screen, or only covered
    UnseenRun hidden;
    hidden.hidden = true, hidden.shown_again = false;
    CHECK(gt4r::unseen(hidden));
    CHECK(!gt4r::unseen({}));
    for (bool UnseenRun::*field : {&UnseenRun::shown_again, &UnseenRun::focused, &UnseenRun::mobile, &UnseenRun::windowless, &UnseenRun::driven,
                                   &UnseenRun::recording, &UnseenRun::unpaced, &UnseenRun::device_test, &UnseenRun::headset, &UnseenRun::loading})
        CHECK(!with(field));
    // Scripts and measurements, with a window too.
    const auto none = [](const char*) -> const char* { return nullptr; };
    for (const char* arg : {"--shot", "--sweep", "--record", "--keys", "--stats", "--benchmark", "--browse"})
        CHECK(RunMode::of({"--visible", arg, "x"}, none).driven);
    CHECK(RunMode::of({}, [](const char* n) -> const char* { return std::string_view(n) == "GT4R_RACE" ? "cars=6" : nullptr; }).driven);
    CHECK(!RunMode::of({}, none).driven);
    CHECK(!RunMode::of({"disc", "--screen", "race"}, none).driven);
}

// Ten pictures a second keep the race, evenly, whatever the rate; every one does from the first the window is back.
TEST(unseen_window_pictures) {
    for (const int hz : {8, 30, 60, 120, 144}) {
        gt4r::UnseenPictures p;
        int drawn = 0, run = 0, longest = 0;
        std::uint64_t now = 5'000'000'000;
        const auto step = [&] { return now += std::uint64_t(1'000'000'000 / hz); };
        for (int i = 0; i < 5; ++i) CHECK(!p.left_out(false, step()));
        for (int i = 0; i < 20 * hz; ++i) {
            const bool out = p.left_out(true, step());
            drawn += !out, run = out ? run + 1 : 0, longest = std::max(longest, run);
        }
        const int want = 20 * std::min(hz, 10);
        CHECK(std::abs(drawn - want) <= 2 && longest <= hz / 10 + 1);
        for (int i = 0; i < 3; ++i) CHECK(!p.left_out(false, step()));
        CHECK(!p.left_out(true, step())); // (put away again: whole once more first)
    }
}

TEST(unseen_window_rates) {
    for (const double hz : {0., 59.94, 60., 120., 144.}) {
        const auto free = gt4r::unseen_rates(frame_rates(FrameRateTarget::Unlimited, hz, 0, false), hz);
        CHECK(free.update == (hz > 0 ? hz : 60) && free.draw == free.update); // as the display held them
        for (const FrameRateTarget t : {FrameRateTarget::Fps30, FrameRateTarget::Fps60, FrameRateTarget::Fps90, FrameRateTarget::Fps120}) {
            const auto seen = frame_rates(t, hz, 0, false);
            CHECK(gt4r::unseen_rates(seen, hz) == seen);
        }
    }
}
