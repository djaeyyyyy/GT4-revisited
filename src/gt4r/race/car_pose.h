#pragma once

// Where a car's parts are for a state of the simulation: the body's frame and each wheel's.
// Plain arithmetic, apart from the drawing (car_visual.h). docs/formats/model.md "Wheels as the
// game places them".

#include "gt4r/formats/model/car_model.h"
#include "gt4r/race/car_spec.h"
#include "gt4r/race/simulation.h"
#include "render/math3d.h"
#include "scene/model.h"

#include <array>
#include <vector>

namespace gt4r::race {

// The model's frame in course space: x to the car's right, y up, the front at -z, the origin at
// the middle of the wheelbase on the body's underside (the ride height above the road).
// Whichever point of the car the state's position is (that origin, or the road under it), the
// wheels say how far along the body's up axis the origin lies from it: a hub is at
// y = R - q + its travel in the model's frame.
gt3r::render::Mat4 body_matrix(const CarState& s, const CarSpec& spec);

// The frame whose x, y and z axes are `right`, `up` and `back`, at `origin`.
gt3r::render::Mat4 basis(const gt3r::render::Vec3& right, const gt3r::render::Vec3& up, const gt3r::render::Vec3& back,
                         const gt3r::render::Vec3& origin);

// Where wheel `w`'s hub is drawn: its center, lowered along the body's up axis where it would put
// the top of its tire above the axle's tire top (CarSpec::tire_top, in that frame); the game's
// model caps each hub it is given so (docs/formats/model.md "Wheels as the game places them").
gt3r::render::Vec3 drawn_hub(const CarState& s, const CarSpec& spec, int w);

// Wheel `w`'s frame (0 front left, 1 front right, 2 rear left, 3 rear right) at the outer face
// of its tire: the drawn hub's place, the body's axes steered about its up axis, moved out by half the
// tire's width. The brake parts are drawn in it as they are.
gt3r::render::Mat4 wheel_frame(const CarState& s, const CarSpec& spec, int w);
// That frame at the middle of the tire's width.
gt3r::render::Mat4 tire_middle(const CarState& s, const CarSpec& spec, int w);
// The tire's and wheel's matrix: that frame turned about the axle by the wheel's spin, scaled by
// the rim's radius (the models' unit), the right side's turned half round (the models are a left
// wheel's).
gt3r::render::Mat4 wheel_matrix(const CarState& s, const CarSpec& spec, int w);
// Readies a tire and wheel model for that matrix: its normals times the rim's radius, which the
// draw's normal matrix (the inverse transpose, 1 / radius) brings back to their stored length.
// The reflection passes use the normals as stored, not normalized: without this a wheel's came
// out five times too long and its reflection flashed white on the spokes.
void scale_wheel_normals(gt3r::scene::Model& m, float rim_radius);

// The suspension links' frames in the model's frame (the body draws link k's part under
// body_matrix x frame k): origin at the first point, x towards the second, z square to x and
// to the way to the third, y = z x x. A point of a wheel is in that wheel's frame (wheel_frame,
// with no camber), one of a link in that earlier link's frame.
std::vector<gt3r::render::Mat4> link_frames(const CarState& s, const CarSpec& spec, const std::vector<car::SuspensionLink>& links);

// A state between two steps' for a frame shown between them (`t` 0 at `a`, 1 at `b`): the body's
// place and axes, the wheels' places, steering, roll and travel blended (the spin through the turn its rate makes over a
// step, not back across a whole turn where the angle was taken back within one), the wheels' ground heights where both give
// them and the course distance on the same lap too; the rest is `b`'s.
CarState blend_states(const CarState& a, const CarState& b, float t, float step = 1.0f / 60);

// Where one car's wheel centres were on the race's main view's screen (normalised device coordinates), and the frame
// of that view each was taken in, for the wheel blur's camera term. One per car: cars of one model, paint and wheels
// share a CarVisual, and the twins' wheels would read each other's places.
struct HubTrack {
    std::array<std::array<float, 2>, 4> ndc{};
    std::array<int, 4> frame{-2, -2, -2, -2};
};
// How far wheel `w`'s centre (world space) moved on screen since the main view's frame before `frame`, and its place kept
// for the next. 0 when it was not seen in that frame: the first frame it is seen, after the car was hidden (an on-board
// camera), out of the view or drawn without its wheels, or after frames of another kind (a split screen, a headset).
float hub_moved(HubTrack& track, int w, int frame, const gt3r::render::Mat4& view_proj, const gt3r::render::Vec3& centre);

} // namespace gt4r::race
