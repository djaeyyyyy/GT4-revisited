#pragma once

// What to ask of Android and SDL for the governor's step, apart from the window so we can test delayed mode changes.

#include "gt4r/settings/run_mode.h"
#include "render/thermal_targets.h"

namespace gt4r {

// Both benchmarks can run in a visible window, including the separate process started by Settings.
inline bool thermal_control_allowed(const settings::RunMode& run, bool benchmark, bool device_test) {
    return !run.windowless && !run.scripted && !benchmark && !device_test;
}

using gt3r::render::thermal_steps;
using gt3r::render::thermal_pacing;
using gt3r::render::ThermalPacing;

} // namespace gt4r
