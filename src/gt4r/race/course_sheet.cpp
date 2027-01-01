#include "gt4r/race/course_sheet.h"

#include "overlay/course_sheet.h"

#include <algorithm>
#include <cmath>

namespace gt4r::race {

std::shared_ptr<const gt3r::overlay::CourseSheet> course_sheet(const sim::RoadGround& ground, const CourseSheetRace& race) {
    namespace overlay = gt3r::overlay;
    using Lines = sim::ai::CourseLines;
    const course::Runway& road = ground.road();
    const float length = road.length;
    if (race.way == 2 || !(length > 1) || road.checkpoints.size() < 2) return nullptr;
    auto s = std::make_shared<overlay::CourseSheet>();
    s->start = race.start, s->finish = race.goal;
    for (const float v : race.sectors)
        if (v > 0 && v < length) s->sectors.push_back(v); // (some straights have a list of zeros)
    if (race.pits && race.lines) {
        // The stop line's points (PitFlow::pass): 1 where a pad's car on the pit lane's road is taken over, the last but one where it
        // is let go.
        const auto& stop = race.lines->line(Lines::kPitStop);
        if (stop.size() >= 4) {
            s->pit_entry = overlay::on_lap(stop[1].dist, length);
            s->pit_exit = overlay::on_lap(stop[stop.size() - 2].dist, length);
        }
    }
    // A slalom on a straight has no lap either, though its row does not say so: its last gate is nowhere near its first.
    const auto [first, last] = std::minmax_element(road.checkpoints.begin(), road.checkpoints.end(), [](const auto& a, const auto& b) { return a.v < b.v; });
    const float closing = std::hypot(first->middle.x - last->middle.x, first->middle.z - last->middle.z);
    s->loop = race.way != 1 && closing < 2 * (length - (last->v - first->v)) + 100;
    const float from = s->loop ? 0 : std::max(first->v, 0.f), to = s->loop ? length : std::min(last->v, length) - 1;

    // Each gate's road is the stretch nearest the one before it. The gates' own heights are not the road's: the first is told
    // by the start grid, just behind the line. What the road is made of is told by the drivers' line, else by the grid.
    course::Vec3 near, direction;
    ground.middle_at(from, near, direction);
    int grid = 0;
    if (sim::GroundHit hit; !road.grid.empty()) {
        near.y = road.grid[0].pos.y;
        if (ground.at_place(road.grid[0].pos, hit)) grid = hit.material;
    }
    const int main = race.lines ? race.lines->resolve(Lines::kMain) : -1;
    overlay::course_line(*s, from, to, [&](float d, overlay::CourseSheet::Point& p) {
        course::Vec3 middle;
        float width = 0, x, y, h;
        const auto find = [&](int material) { return ground.track_middle(d, material, near, middle, &width, nullptr, nullptr, 1); };
        sim::GroundHit hit;
        const bool driven = main >= 0 && race.lines->evaluate(main, 0, d, x, y, h) && ground.under({x, h, -y}, hit);
        if (!(driven && find(hit.material)) && !find(grid) && !find(0)) return false;
        near = middle;
        p = {middle.x, middle.y, middle.z, width};
        return true;
    });
    return s;
}

} // namespace gt4r::race
