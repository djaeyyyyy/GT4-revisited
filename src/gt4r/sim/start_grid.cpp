#include "gt4r/sim/start_grid.h"

#include "gt4r/sim/car_spec.h"
#include "gt4r/sim/ground.h"

#include <algorithm>
#include <cmath>

namespace gt4r::sim {

namespace {

using course::Vec3;

constexpr float kGridEpsilon = 1e-3f;
constexpr float kGridLevelTolerance = 3.0f;
constexpr float kGridHeadingStep = 2.0f;
constexpr int kGridWallShiftRetries = 4;
constexpr int kGridRowRetries = 8;

bool paved_surface(int m) { return m == 0 || m == 1 || (m >= 7 && m <= 12); }

bool same_surface(int m, int start) { return paved_surface(start) ? paved_surface(m) : m == start; }

Vec3 midpoint(const Vec3& a, const Vec3& b) {
    return {(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f};
}

// A course reference point resolved on its paved/course run.
struct Reference {
    Vec3 pos;
    float v = 0;
    float lat = 0;
    float width = 0; // the gate run's width there
    Vec3 side;       // unit gate vector from the checkpoint's left to right
};

struct Gate {
    Vec3 middle;
    Vec3 side;
    Vec3 direction;
    float width = 0;
    float lo = 0;
    float hi = 0;
    int stable = 0; // -1: the gate-left edge keeps the track; +1: the gate-right edge; 0: neither
};

constexpr float kGridEdgeSlack = 0.10f; // sideways edge motion this much smaller is the road's own edge

enum class PlaceStatus { Ok, Empty, Failed };

enum class PairStatus { Ok, Empty, Failed, SwitchSingle, Stop };

// Course distance wrapped into [0, length) on a lap; unchanged on a no-lap course.
float wrap_distance(float v, float length, int way) {
    if (way != 0 || !(length > 0)) return v;
    v = std::fmod(v, length);
    if (v < 0) v += length;
    return v;
}

// Course offset wrapped into (-length/2, length/2] on a lap.
float wrap_offset(float d, float length, int way) {
    if (way != 0 || !(length > 0)) return d;
    d = std::fmod(d, length);
    if (d > length * 0.5f) d -= length;
    if (d < -length * 0.5f) d += length;
    return d;
}

// The gate at distance v, the track run nearest to `anchor`, and the run's direction there.
bool gate_at_distance(const RoadGround& ground, float v, int material, const Vec3& anchor, Gate& gate) {
    if (!ground.track_middle(v, material, anchor, gate.middle, &gate.width)) return false;
    Vec3 left, right;
    ground.gate_at(v, left, right);
    const float dx = right.x - left.x, dz = right.z - left.z;
    const float len = std::hypot(dx, dz);
    if (len < 1e-4f) return false;
    gate.side = {dx / len, 0.0f, dz / len};
    gate.stable = 0;
    Vec3 before, ahead, before_left, before_right, ahead_left, ahead_right;
    float before_width = 0.0f, ahead_width = 0.0f;
    if (ground.track_middle(v - kGridHeadingStep, material, gate.middle, before, &before_width, &before_left, &before_right) &&
        ground.track_middle(v + kGridHeadingStep, material, gate.middle, ahead, &ahead_width, &ahead_left, &ahead_right)) {
        // A width step on either side (another run, a wall or a surface gap) makes the chord cross runs; the gate's own
        // direction is safer there.
        const float width_slack = std::max(1.0f, 0.15f * gate.width);
        if (std::fabs(before_width - gate.width) <= width_slack && std::fabs(ahead_width - gate.width) <= width_slack) {
            const Vec3 left_step = {ahead_left.x - before_left.x, 0.0f, ahead_left.z - before_left.z};
            const Vec3 right_step = {ahead_right.x - before_right.x, 0.0f, ahead_right.z - before_right.z};
            const float left_side = left_step.x * gate.side.x + left_step.z * gate.side.z;
            const float right_side = right_step.x * gate.side.x + right_step.z * gate.side.z;
            // A widening or narrowing on one side (a pit-entry apron, a runoff) turns the run's centre towards the side
            // that moves; the edge that stays on its side follows the road's direction. Both edges moving alike is a curve.
            Vec3 dir = {ahead.x - before.x, 0.0f, ahead.z - before.z};
            if (std::fabs(left_side) + kGridEdgeSlack < std::fabs(right_side)) gate.stable = -1, dir = left_step;
            else if (std::fabs(right_side) + kGridEdgeSlack < std::fabs(left_side)) gate.stable = 1, dir = right_step;
            const float dlen = std::hypot(dir.x, dir.z);
            if (dlen > 1e-4f) {
                gate.direction = {dir.x / dlen, 0.0f, dir.z / dlen};
                return true;
            }
        }
    }
    Vec3 point;
    ground.middle_at(v, point, gate.direction);
    return true;
}

// A lane's lateral offset at a gate: `base_lat` from the reference row's gate centre. When the run widened on one side
// past the start grid (a pit-entry apron), the run's centre moved; the edge on the track's side keeps the lane's offset.
float lane_lat_at(const Gate& gate, float base_lat, float ref_width) {
    if (!(gate.width > ref_width + kGridEdgeSlack)) return base_lat;
    if (gate.stable > 0) return gate.width * 0.5f - (ref_width * 0.5f - base_lat);
    if (gate.stable < 0) return -gate.width * 0.5f + (ref_width * 0.5f + base_lat);
    return base_lat;
}

bool resolve_reference(const RoadGround& ground, const course::Runway::Place& place, int material, Reference& ref) {
    GroundHit hit;
    if (!ground.at_place(place.pos, hit) || !same_surface(hit.material, material)) return false;
    float v = 0;
    if (!ground.distance_along(place.pos, v)) return false;
    Gate gate;
    if (!gate_at_distance(ground, v, material, place.pos, gate)) return false;
    ref.pos = place.pos;
    ref.v = v;
    ref.side = gate.side;
    ref.width = gate.width;
    ref.lat = (place.pos.x - gate.middle.x) * gate.side.x + (place.pos.z - gate.middle.z) * gate.side.z;
    return true;
}

PlaceStatus place_from_gate(const RoadGround& ground, float v, int material, const Gate& gate, float lat, float half_width,
                            course::Runway::Place& place, Reference& ref) {
    if (gate.lo > gate.hi) return PlaceStatus::Empty;
    lat = std::clamp(lat, gate.lo, gate.hi);
    const float sx = gate.side.x, sz = gate.side.z;
    GroundHit hit;
    Vec3 pos;
    for (int retry = 0; retry <= kGridWallShiftRetries; ++retry) {
        pos = {gate.middle.x + sx * lat, gate.middle.y, gate.middle.z + sz * lat};
        if (!ground.at_place(pos, hit) || !same_surface(hit.material, material) || (hit.flags & 1) != 0) return PlaceStatus::Failed;
        if (std::fabs(hit.point.y - gate.middle.y) > kGridLevelTolerance) return PlaceStatus::Failed;
        pos.y = hit.point.y;
        RoadGround::WallHit wall;
        if (!ground.nearest_wall(pos, half_width + kGridWallMargin, wall)) break;
        if (retry == kGridWallShiftRetries) return PlaceStatus::Failed;
        const float shift = half_width + kGridWallMargin - wall.distance + 0.05f;
        lat += (wall.normal.x * sx + wall.normal.z * sz) * shift;
        lat = std::clamp(lat, gate.lo, gate.hi);
    }
    place.pos = pos;
    place.heading = std::atan2(gate.direction.x, gate.direction.z);
    ref.pos = pos;
    ref.v = v;
    ref.lat = lat;
    ref.side = gate.side;
    return PlaceStatus::Ok;
}

PlaceStatus place_at(const RoadGround& ground, float v, int material, const Vec3& anchor, float base_lat, float ref_width,
                     float half_width, course::Runway::Place& place, Reference& ref) {
    Gate gate;
    if (!gate_at_distance(ground, v, material, anchor, gate)) return PlaceStatus::Failed;
    gate.lo = -gate.width * 0.5f + half_width + kGridWallMargin;
    gate.hi = gate.width * 0.5f - half_width - kGridWallMargin;
    return place_from_gate(ground, v, material, gate, lane_lat_at(gate, base_lat, ref_width), half_width, place, ref);
}

PairStatus make_two_lane(const RoadGround& ground, float length, int way, int material, float half_width, float v_center,
                         const float along[2], const float base_lat[2], const float ref_width[2], const Vec3 anchor[2],
                         course::Runway::Place out_place[2], Reference out_ref[2]) {
    float col_v[2];
    for (int c = 0; c < 2; ++c) {
        const float raw = v_center + along[c];
        if (way == 1 && raw < 0.0f) return PairStatus::Stop;
        col_v[c] = wrap_distance(raw, length, way);
    }
    Gate gate[2];
    for (int c = 0; c < 2; ++c) {
        if (!gate_at_distance(ground, col_v[c], material, anchor[c], gate[c])) return PairStatus::Failed;
        gate[c].lo = -gate[c].width * 0.5f + half_width + kGridWallMargin;
        gate[c].hi = gate[c].width * 0.5f - half_width - kGridWallMargin;
        if (gate[c].lo > gate[c].hi) return PairStatus::Empty;
    }
    const float min_sep = 2.0f * half_width + kGridLaneMargin;
    const float lo[2] = {gate[0].lo, gate[1].lo}, hi[2] = {gate[0].hi, gate[1].hi};
    const float want[2] = {lane_lat_at(gate[0], base_lat[0], ref_width[0]), lane_lat_at(gate[1], base_lat[1], ref_width[1])};
    float lat[2] = {};
    if (!fit_grid_lanes(lo, hi, want, min_sep, lat)) return PairStatus::SwitchSingle;
    const int low = want[1] < want[0] ? 1 : 0;
    const int high = 1 - low;
    for (int c = 0; c < 2; ++c) {
        const PlaceStatus st = place_from_gate(ground, col_v[c], material, gate[c], lat[c], half_width, out_place[c], out_ref[c]);
        if (st == PlaceStatus::Empty) return PairStatus::Empty;
        if (st != PlaceStatus::Ok) return PairStatus::Failed;
    }
    if (out_ref[high].lat - out_ref[low].lat < min_sep - kGridEpsilon) return PairStatus::SwitchSingle;
    return PairStatus::Ok;
}

} // namespace

StartGridResult build_start_grid(const StartGridRequest& request) {
    StartGridResult result;
    const course::Runway* road = request.road;
    const RoadGround* ground = request.ground;
    if (!road || !ground) return result;
    result.places = road->grid;
    const size_t n = road->grid.size();
    if (n == 0 || request.needed <= int(n) || request.way == 2) return result;

    const int way = request.way;
    const int material = request.material;
    const float length = road->length;
    const float half_width = request.car_half_width;
    const float min_long = request.car_length + kGridRowGap;
    const float min_lateral = 2.0f * half_width + kGridLaneMargin;

    // The last row and the previous row are the extension's reference; unusable references stop the extension.
    Reference last_row[2], prev_row[2];
    int columns = 1;
    bool have_prev = false;
    if (n % 2 == 0) {
        if (!resolve_reference(*ground, road->grid[n - 2], material, last_row[0]) ||
            !resolve_reference(*ground, road->grid[n - 1], material, last_row[1]))
            return result;
        if (std::fabs(last_row[1].lat - last_row[0].lat) >= min_lateral) {
            columns = 2;
            if (n >= 4) {
                if (!resolve_reference(*ground, road->grid[n - 4], material, prev_row[0]) ||
                    !resolve_reference(*ground, road->grid[n - 3], material, prev_row[1]))
                    return result;
                have_prev = true;
            }
        } else {
            prev_row[0] = last_row[0];
            last_row[0] = last_row[1];
            have_prev = true;
        }
    } else {
        if (!resolve_reference(*ground, road->grid[n - 1], material, last_row[0])) return result;
        if (n >= 2) {
            if (!resolve_reference(*ground, road->grid[n - 2], material, prev_row[0])) return result;
            have_prev = true;
        }
    }

    auto center_of = [&](const Reference* row, int count, Vec3& center_pos) -> float {
        if (count == 1) {
            center_pos = row[0].pos;
            return wrap_distance(row[0].v, length, way);
        }
        center_pos = midpoint(row[0].pos, row[1].pos);
        const float v0 = wrap_distance(row[0].v, length, way);
        const float v1 = wrap_distance(row[1].v, length, way);
        return wrap_distance(v0 + wrap_offset(v1 - v0, length, way) * 0.5f, length, way);
    };
    Vec3 row_anchor, prev_center_pos;
    float prev_center_v = center_of(last_row, columns, row_anchor);
    float row_step = min_long;
    if (have_prev) {
        const float prev_v = center_of(prev_row, columns, prev_center_pos);
        const float measured = wrap_distance(prev_v - prev_center_v, length, way);
        if (measured >= min_long) row_step = measured;
    }

    float lane_lat[2] = {last_row[0].lat, columns == 2 ? last_row[1].lat : 0.0f};
    float lane_ref_width[2] = {last_row[0].width, columns == 2 ? last_row[1].width : last_row[0].width};
    float lane_along[2] = {0.0f, 0.0f};
    for (int c = 0; c < columns; ++c)
        lane_along[c] = wrap_offset(wrap_distance(last_row[c].v, length, way) - prev_center_v, length, way);
    Vec3 col_anchor[2] = {last_row[0].pos, columns == 2 ? last_row[1].pos : last_row[0].pos};
    bool single_file = columns == 1;

    auto clear_of = [&](const course::Runway::Place& candidate, const Reference& ref, const course::Runway::Place* extra) -> bool {
        const float sx = ref.side.x, sz = ref.side.z;
        const float fx = sz, fz = -sx;
        auto clear = [&](const course::Runway::Place& other) {
            const float dx = other.pos.x - candidate.pos.x, dz = other.pos.z - candidate.pos.z;
            if (std::hypot(dx, dz) < min_lateral - kGridEpsilon) return false;
            const float along = dx * fx + dz * fz;
            const float lat = dx * sx + dz * sz;
            if (std::fabs(along) < min_long - kGridEpsilon && std::fabs(lat) < min_lateral - kGridEpsilon) return false;
            return true;
        };
        for (const course::Runway::Place& other : result.places)
            if (!clear(other)) return false;
        if (extra && !clear(*extra)) return false;
        return true;
    };

    while (result.places.size() < size_t(request.needed)) {
        bool placed = false;
        for (int attempt = 0; attempt <= kGridRowRetries && !placed; ++attempt) {
            const float raw_center = prev_center_v - row_step - 0.5f * float(attempt);
            if (way == 1 && raw_center < 0.0f) break;
            const float v_center = wrap_distance(raw_center, length, way);
            if (!single_file) {
                course::Runway::Place pair_place[2];
                Reference pair_ref[2];
                const PairStatus ps = make_two_lane(*ground, length, way, material, half_width, v_center, lane_along, lane_lat,
                                                    lane_ref_width, col_anchor, pair_place, pair_ref);
                if (ps == PairStatus::Empty) return result;
                if (ps == PairStatus::Stop) break;
                if (ps == PairStatus::SwitchSingle) {
                    single_file = true;
                    lane_lat[0] = 0.0f;
                } else if (ps == PairStatus::Ok) {
                    if (!clear_of(pair_place[0], pair_ref[0], nullptr) || !clear_of(pair_place[1], pair_ref[1], &pair_place[0])) continue;
                    result.places.push_back(pair_place[0]);
                    if (result.places.size() < size_t(request.needed)) result.places.push_back(pair_place[1]);
                    prev_center_v = v_center;
                    row_anchor = midpoint(pair_place[0].pos, pair_place[1].pos);
                    col_anchor[0] = pair_place[0].pos;
                    col_anchor[1] = pair_place[1].pos;
                    placed = true;
                    continue;
                } else {
                    continue;
                }
            }
            course::Runway::Place place;
            Reference ref;
            const PlaceStatus st = place_at(*ground, v_center, material, row_anchor, lane_lat[0], lane_ref_width[0], half_width, place, ref);
            if (st == PlaceStatus::Empty) return result;
            if (st != PlaceStatus::Ok) continue;
            if (!clear_of(place, ref, nullptr)) continue;
            result.places.push_back(place);
            row_anchor = place.pos;
            col_anchor[0] = place.pos;
            prev_center_v = v_center;
            placed = true;
        }
        if (!placed) break;
    }
    return result;
}

const std::vector<course::Runway::Place>& KeptStartGrid::places(const std::shared_ptr<const course::Runway>& road, const StartGridRequest& request) {
    const StartGridRequest& k = request_;
    if (builds_ && road_ == road && k.material == request.material && k.way == request.way && k.needed == request.needed &&
        k.car_half_width == request.car_half_width && k.car_length == request.car_length)
        return places_;
    places_ = build_start_grid(request).places;
    road_ = road, request_ = request;
    request_.ground = nullptr, request_.road = nullptr; // (the session's own)
    ++builds_;
    return places_;
}

StartGridFit fit_start_grid(std::span<const int> grid_places, int capacity) {
    StartGridFit fit;
    if (capacity <= 0 || grid_places.empty()) return fit;
    const size_t n = grid_places.size();
    if (capacity >= int(n)) {
        fit.entries.resize(n);
        for (size_t i = 0; i < n; ++i) fit.entries[i] = i;
        fit.places.assign(grid_places.begin(), grid_places.end());
        return fit;
    }
    const int target = grid_places[0] >= 0 && grid_places[0] < capacity ? grid_places[0] : capacity - 1;
    struct Keep {
        int place;
        size_t index;
    };
    std::vector<Keep> candidates;
    for (size_t i = 1; i < n; ++i) {
        const int place = grid_places[i];
        if (place < 0 || place >= capacity || place == target) continue;
        candidates.push_back({place, i});
    }
    std::sort(candidates.begin(), candidates.end(), [](const Keep& a, const Keep& b) {
        return a.place != b.place ? a.place < b.place : a.index < b.index;
    });
    std::vector<Keep> kept;
    for (const Keep& k : candidates) {
        if (kept.size() >= size_t(capacity - 1)) break;
        if (!kept.empty() && kept.back().place == k.place) continue; // duplicate places keep one
        kept.push_back(k);
    }
    std::sort(kept.begin(), kept.end(), [](const Keep& a, const Keep& b) { return a.index < b.index; });
    fit.entries.reserve(kept.size() + 1);
    fit.places.reserve(kept.size() + 1);
    fit.entries.push_back(0);
    fit.places.push_back(target);
    for (const Keep& k : kept) {
        fit.entries.push_back(k.index);
        fit.places.push_back(k.place);
    }
    return fit;
}

GridCarSize grid_car_size(db::SpecDb& db, const Program& program, std::span<const Equipment> equipment) {
    GridCarSize size;
    constexpr float kMilli = 0.001f;
    constexpr float kSlack = 1e-4f;
    for (const Equipment& eq : equipment) {
        Spec spec;
        build_spec(db, program, eq, 0, spec);
        const float half_width = float(spec.sh(0x16)) * kMilli * 0.5f + kSlack;
        const float length = float(int(spec.sh(0x12)) + int(spec.sh(0x14))) * kMilli + kSlack;
        size.half_width = std::max(size.half_width, half_width);
        size.length = std::max(size.length, length);
    }
    return size;
}

bool fit_grid_lanes(const float lo[2], const float hi[2], const float base_lat[2], float min_sep, float lat[2]) {
    if (lo[0] > hi[0] || lo[1] > hi[1]) return false;
    lat[0] = std::clamp(base_lat[0], lo[0], hi[0]);
    lat[1] = std::clamp(base_lat[1], lo[1], hi[1]);
    const int low = base_lat[1] < base_lat[0] ? 1 : 0;
    const int high = 1 - low;
    if (lat[high] - lat[low] >= min_sep - kGridEpsilon) return true;
    const float feasible_lo = lo[low];
    const float feasible_hi = std::min(hi[low], hi[high] - min_sep);
    if (feasible_lo > feasible_hi) return false;
    const float middle = 0.5f * (lat[0] + lat[1]);
    const float low_lat = std::clamp(middle - min_sep * 0.5f, feasible_lo, feasible_hi);
    const float high_lat = std::clamp(low_lat + min_sep, lo[high], hi[high]);
    lat[low] = low_lat;
    lat[high] = high_lat;
    return high_lat - low_lat >= min_sep - kGridEpsilon;
}

} // namespace gt4r::sim
