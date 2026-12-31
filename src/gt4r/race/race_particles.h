#pragma once

// The race's sparks and fallen leaves (docs/specs/physics.md "The sparks and the leaves"): one pool of 128 particles. A car's
// spark points (its model's: CAR4 info +0x30, Prologue's GTCI +0x58) that dip below a paved road at 100 km/h or more throw
// sparks; a wheel that slides or spins on ground whose flags have bit 5 throws up a leaf. The particles' motion and their draw
// are the shared engine's (gt3r::sim::exact::Sparks, gt3r::race::SparkDraw and LeafDraw) with each game's own numbers. They
// follow the cars shown, so a replay throws them too; nothing of a car is changed by them.

#include "gt4r/formats/course/runway.h"
#include "gt4r/race/simulation.h"
#include "gt4r/sim/collide.h"
#include "overlay/overlay.h"

#include "base/game_random.h"
#include "race/leaves.h"
#include "race/sparks.h"
#include "race/sun_glare.h"
#include "render/view3d.h"
#include "sim/exact/sparks.h"

#include <optional>
#include <span>
#include <vector>

namespace gt4r::race {

// A car file's spark points in the model's frame (x right, y up, z to the back): most Gran Turismo 4 cars have one, five of
// Prologue's. `info`: a Gran Turismo 3 file's info block (GTCI).
std::vector<gt3r::render::Vec3> read_spark_points(ByteSpan car_file);
std::vector<gt3r::render::Vec3> read_spark_points_gt3(ByteSpan info);

// The road under a point: its plane (normal . p + d = 0), its height, the sun's light on it (0 .. 1), the material and the flags.
struct RoadPoint {
    gt3r::render::Vec3 normal{0, 1, 0};
    float d = 0, height = 0, light = 1;
    u8 material = 0, flags = 0;
};
std::optional<RoadPoint> road_point(const course::Runway& road, float x, float z, float y_max);

// The step's impacts and the points still sliding along another body or a wall.
void effect_contacts(std::span<const sim::collide::Body> bodies, std::span<const sim::collide::Hit> hits,
                     std::vector<gt3r::overlay::Contact>& out);

class RaceParticles {
public:
    explicit RaceParticles(bool prologue = false);
    // The pictures: one glow and eight leaves (Gran Turismo 4's course slot 39, Prologue's race/particle.img).
    void load(gt3r::render::GpuContext& ctx, const std::optional<Bytes>& pictures);

    void clear();
    // A step's new particles of a car shown: `body` its model's frame in course space, `ground` the plane under its wheels
    // (its y axis and origin; null: the road's own), then `update` once for all cars.
    void emit_sparks(const CarState& car, const gt3r::render::Mat4& body, std::span<const gt3r::render::Vec3> points,
                     const gt3r::render::Mat4* ground, const course::Runway& road);
    // A separate instance draws script effects with the same spark picture and its own pool and random sequence.
    void load_sparks(gt3r::render::GpuContext& ctx, const std::optional<Bytes>& pictures);
    void emit(const gt3r::overlay::Emission& burst, const course::Runway& road);
    void emit_leaves(const CarState& car, const course::Runway& road);
    void update();

    // The particles seen with `view` (course space to view space), `blend` of the way from the last step to this one. `still`:
    // a photo's picture (the streaks are the particles' own motion, whatever the camera did before). `scale`: the picture's
    // scale (Env0 +0x38) the light is divided by.
    void add_items(std::vector<gt3r::render::DrawItem>& items, const gt3r::render::Mat4& view, float blend, bool still,
                   const gt3r::race::SunParams& env, float scale);

    const gt3r::sim::exact::Sparks& particles() const { return particles_; }
    // The pool to put particles in (a developed film's, after clear()).
    gt3r::sim::exact::Sparks& particles() { return particles_; }

private:
    bool prologue_;
    gt3r::sim::exact::Sparks particles_;
    gt3r::Vu0Random random_; // its own: the race's register is not drawn from
    gt3r::race::SparkDraw spark_draw_;
    gt3r::race::LeafDraw leaf_draw_;
    std::optional<gt3r::render::Mat4> last_view_;
    u32 last_frames_ = 0;
    float last_blend_ = 0;
};

} // namespace gt4r::race
