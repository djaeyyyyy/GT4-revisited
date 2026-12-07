// Prologue's opening shots (start_camera_prologue.h).

#include "gt4r/race/start_camera_prologue.h"

#include <algorithm>
#include <cmath>

namespace gt4r::race {

void PrologueStartCamera::begin(const ReplayScript* script, bool replay, int hold_steps) {
    on_ = script && !script->records.empty();
    if (on_) {
        record_ = script->records.back();
        record_.kind = (record_.kind & ~0xFu) | 1; // (the car's frame and the record's own point whatever its kind)
    }
    replay_ = replay, count_ = hold_steps;
    stands_.reset();
    set();
}

void PrologueStartCamera::set() {
    n_ = replay_ ? count_ + 60 : count_ - 60;
    dissolve_ = !replay_ && (n_ == 0 || n_ == 60 || n_ == 120) ? 0.5f : 0.0f;
}

bool PrologueStartCamera::step() {
    if (!active()) {
        dissolve_ = 0;
        return false;
    }
    --count_;
    set();
    return active();
}

bool PrologueStartCamera::pose(const gt3r::render::Mat4& car_body, ViewPose& out, int grid_place) const {
    if (!active()) return false;
    // A replay's: below a count of 59 the program leaves the view as it was (0x2FA688 in SCAJ-20066), and the car drives out of
    // it. A race's runs to its end.
    const bool stands = replay_ && n_ < 59;
    if (!stands || !stands_) stands_ = car_body;
    const gt3r::render::Mat4& body = *stands_;
    const float t = std::clamp(1.0f - float(stands ? 59 : n_) / 1200.0f, 0.0f, 1.0f);
    // The path's frame: x to the car's left, z ahead (the body frame's turned half round; ✔ the original's grid page at
    // Tsukuba: nose, back, side, front).
    gt3r::render::Mat4 frame = body;
    // (a car on an odd place: the eye's and the point's x negated, 0x2FA6A0 .. 0x2FA740 in SCAJ-20066)
    const float side = grid_place & 1 ? 1.0f : -1.0f;
    for (size_t k = 0; k < 3; ++k) frame.m[k] *= side, frame.m[8 + k] = -frame.m[8 + k];
    if (!shot_pose(record_, t, &frame, out, false)) return false;
    // The picture is upright in the car's frame, not the course's.
    namespace render = gt3r::render;
    const render::Vec3 ahead{-out.view.at(2, 0), -out.view.at(2, 1), -out.view.at(2, 2)};
    const render::Vec3 across = render::cross(ahead, {body.at(0, 1), body.at(1, 1), body.at(2, 1)});
    if (render::length(across) < 1e-4f) return true;
    const render::Vec3 right = render::normalize(across), up = render::cross(right, ahead);
    out.view.m = {right.x, up.x, -ahead.x, 0, right.y, up.y, -ahead.y, 0, right.z, up.z, -ahead.z, 0,
                  -render::dot(right, out.eye), -render::dot(up, out.eye), render::dot(ahead, out.eye), 1};
    return true;
}

bool PrologueFinishCamera::pose(const gt3r::render::Vec3& car, ViewPose& out) const {
    if (!(distance > 0)) return false;
    namespace render = gt3r::render;
    const float rad = 3.14159265f / 180, p = pitch * rad, a = angle * rad;
    const render::Vec3 eye = car + render::Vec3{-std::sin(a) * std::cos(p), std::sin(p), std::cos(a) * std::cos(p)} * distance;
    const render::Vec3 ahead = render::normalize(car - eye), right = render::normalize(render::cross(ahead, {0, 1, 0})), up = render::cross(right, ahead);
    out.eye = eye;
    out.view.m = {right.x, up.x, -ahead.x, 0, right.y, up.y, -ahead.y, 0, right.z, up.z, -ahead.z, 0,
                  -render::dot(right, eye), -render::dot(up, eye), render::dot(ahead, eye), 1};
    out.fov = fov * rad;
    out.body_hidden = false;
    return true;
}

} // namespace gt4r::race
