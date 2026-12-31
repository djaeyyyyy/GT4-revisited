#pragma once

// Made-up cars for the race's flow and finish tests: cars moving along a lap of their own.

#include "gt4r/race/simulation.h"

#include <cmath>
#include <utility>
#include <vector>

namespace {

constexpr float kLap = 1000;

// Cars moving along a lap at fixed speeds (meters a step), starting `behind` meters before the line.
struct Field {
    std::vector<gt4r::race::CarState> cars;
    std::vector<float> speed, at;
    Field(std::vector<float> speeds, float behind) : speed(std::move(speeds)) {
        cars.resize(speed.size());
        at.assign(speed.size(), -behind);
        for (size_t i = 0; i < cars.size(); ++i) publish(i);
    }
    void publish(size_t i) {
        const float d = at[i];
        cars[i].course_v = std::fmod(std::fmod(d, kLap) + kLap, kLap);
        cars[i].lap = int(std::floor(d / kLap));
    }
    void step() {
        for (size_t i = 0; i < cars.size(); ++i) at[i] += speed[i], publish(i);
    }
};

} // namespace
