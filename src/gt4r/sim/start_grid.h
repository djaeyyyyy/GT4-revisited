#pragma once

// Adaptive standing start grid: continues a course's original grid behind its last row on the drivable
// surface, clear of walls and other cars (docs/superpowers/specs/2026-12-25-adaptive-start-grid-design.md).

#include "gt4r/formats/course/runway.h"
#include "gt4r/sim/equipment.h"

#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace gt4r::db {
class SpecDb;
}

namespace gt4r::sim {

class Program;
class RoadGround;

inline constexpr float kGridWallMargin = 0.35f;
inline constexpr float kGridLaneMargin = 0.35f;
inline constexpr float kGridRowGap = 0.50f;
inline constexpr float kGridCapacityCarHalfWidth = 1.10f;
inline constexpr float kGridCapacityCarLength = 5.50f;

struct StartGridRequest {
    const RoadGround* ground = nullptr;
    const course::Runway* road = nullptr;
    int material = 0;       // start surface material
    int way = 0;            // COURSE +0x12: 0 lap, 1 no lap, 2 no distance
    int needed = 0;         // total places wanted (original + extension)
    float car_half_width = 1.0f;
    float car_length = 4.5f;
};

struct StartGridResult {
    std::vector<course::Runway::Place> places; // original grid followed by validated extension
};

StartGridResult build_start_grid(const StartGridRequest& request);

// A race's grid, kept from one session on its road to the next (a restart): worked out again when any of what it is made
// from differs. The ground is not compared: it is made from the road alone, and the road kept here cannot change.
class KeptStartGrid {
public:
    // build_start_grid(request).places; `road` is the request's road.
    const std::vector<course::Runway::Place>& places(const std::shared_ptr<const course::Runway>& road, const StartGridRequest& request);
    int builds() const { return builds_; } // how often the grid was worked out

private:
    std::shared_ptr<const course::Runway> road_;
    StartGridRequest request_;
    std::vector<course::Runway::Place> places_;
    int builds_ = 0;
};

// Which entries of a standing field fit in `capacity` safe grid places, and their new places.
struct StartGridFit {
    std::vector<size_t> entries; // kept original entry indices, ascending; entry 0 (player) first
    std::vector<int> places;     // new grid place per kept entry in the same order, distinct in 0 .. entries.size()-1
};
StartGridFit fit_start_grid(std::span<const int> grid_places, int capacity);

// The largest body's half-width and length among these equipment records (from their specs, as Session builds them).
struct GridCarSize {
    float half_width = 0.0f;
    float length = 0.0f;
};
GridCarSize grid_car_size(db::SpecDb& db, const Program& program, std::span<const Equipment> equipment);

// Two side-by-side lanes' lateral offsets inside their runs' intervals, at least min_sep apart; false when the
// intervals cannot hold the pair (the offsets left unchanged).
bool fit_grid_lanes(const float lo[2], const float hi[2], const float base_lat[2], float min_sep, float lat[2]);

} // namespace gt4r::sim
