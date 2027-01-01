#pragma once

// The course for Lua HUD mods (gt3r::overlay::CourseSheet), from the road, its drivers' lines and the race on it.

#include "gt4r/sim/ai/course_lines.h"
#include "gt4r/sim/ground.h"
#include "overlay/overlay.h"

#include <memory>
#include <vector>

namespace gt4r::race {

struct CourseSheetRace {
    int way = 0;                               // COURSE +0x12: 1 a course without a lap, 2 no distance along it
    std::vector<float> sectors;                // the split points
    float start = -1, goal = -1;               // of a race over a part of the road (-1 none)
    const sim::ai::CourseLines* lines = nullptr; // the drivers' (null: none)
    bool pits = false;                         // the race has pit stops
};

// Null where the course has no distances.
std::shared_ptr<const gt3r::overlay::CourseSheet> course_sheet(const sim::RoadGround& ground, const CourseSheetRace& race);

} // namespace gt4r::race
