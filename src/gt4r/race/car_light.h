#pragma once

// The light a car stands in (docs/formats/course.md "The light on a car"): the course's car lights
// by the road's two light values under it, or, on the courses whose road names lamps, the
// strongest four of the lamps near it.

#include "gt4r/formats/course/runway.h"
#include "race/sun_glare.h"
#include "render/view3d.h"

#include <vector>

namespace gt4r::race {

// Ours (the soft shadows of a video export and of our photo mode): the sun's half-width seen from the ground (radians; 2 degrees
// across, about four times the real sun's, a hazy sky's softness) and a road lamp's head (metres across) whose half-width a
// lamp's distance gives.
constexpr float kSunRadius = 0.0175f, kRoadLampSize = 1.0f;

struct CarLight {
    struct Cast { // a shadow a lamp throws
        gt3r::render::Vec3 shear;
        float alpha = 1;
        int type = 0; // the lamp's car-light record (its shadow's color: Env0 +0xD0 + 0x80 x type, +0x60)
        float radius = kSunRadius; // ours: the lamp's half-width seen from the car (radians)
    };
    struct Highlight { // a lamp's highlight in the cars' reflection picture (0x38F5D0, 0x38E7F8 +0x140)
        gt3r::render::Vec3 pos;
        float alpha = 0; // sqrt(strength), scaled into the highlight disc's center alpha
        float size = 0;  // Env0 +0xD0 + 0x80 x type, +0x40
        int type = 0;    // the lamp's car-light record (color at +0x70)
    };
    bool own = false;                // `lights`, not the course's scaled
    bool lamps = false;              // the lamps': `casts` in place of the course's shadow (two or more lamps on the car)
    float scale[3] = {1, 1, 1};      // of the course's lights: ambient, diffuse, specular
    float shadow = 1;                // on the cast shadow's alpha (1: in the open)
    gt3r::render::ItemLights lights; // `own`
    std::vector<Cast> casts;         // `lamps`
    std::array<Highlight, 6> highlights{};
    int highlight_count = 0;
};
// At `at` (a car's place), the road taken from `y_max` down.
CarLight car_light(const course::Runway& road, const gt3r::race::SunParams& env, const gt3r::render::Vec3& at, float y_max);
// The lamps' shadows of a car other than the one the view is about: the two strongest (RacePS2Base::vf112 0x340DD0).
inline void keep_two_casts(CarLight& l) {
    if (l.casts.size() > 2) l.casts.resize(2);
}

} // namespace gt4r::race
