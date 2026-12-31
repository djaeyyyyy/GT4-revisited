#include "gt4r/race/car_pose.h"

#include "race/wheel_fx.h"

#include <algorithm>
#include <array>

#include <cmath>

namespace gt4r::race {

namespace {

namespace render = gt3r::render;
using render::Mat4;

constexpr float kPi = 3.14159265f;

render::Vec3 v3(const course::Vec3& v) { return {v.x, v.y, v.z}; }

} // namespace

Mat4 basis(const render::Vec3& right, const render::Vec3& up, const render::Vec3& back, const render::Vec3& origin) {
    Mat4 m;
    m.m = {right.x, right.y, right.z, 0, up.x, up.y, up.z, 0, back.x, back.y, back.z, 0, origin.x, origin.y, origin.z, 1};
    return m;
}

Mat4 body_matrix(const CarState& s, const CarSpec& spec) {
    const render::Vec3 right = v3(s.right), up = v3(s.up), forward = v3(s.forward), pos = v3(s.position);
    float lift = 0;
    for (int w = 0; w < 4 && !s.body_placed; ++w) {
        const int axle = w / 2;
        lift += render::dot(v3(s.wheels[w].center) - pos, up) - (spec.tire_radius[axle] - spec.ride_height[axle] + s.wheels[w].travel);
    }
    return basis(right, up, forward * -1.0f, pos + up * (lift * 0.25f));
}

render::Vec3 drawn_hub(const CarState& s, const CarSpec& spec, int w) {
    const render::Vec3 c = v3(s.wheels[w].center);
    const int axle = w / 2;
    if (!(spec.tire_top[axle] > 0)) return c;
    const Mat4 body = body_matrix(s, spec);
    const render::Vec3 origin{body.m[12], body.m[13], body.m[14]}, up = v3(s.up);
    const float over = render::dot(c - origin, up) - (spec.tire_top[axle] - spec.tire_radius[axle]);
    return over > 0 ? c - up * over : c;
}

Mat4 wheel_frame(const CarState& s, const CarSpec& spec, int w) {
    const bool right_side = (w & 1) != 0;
    const WheelState& ws = s.wheels[w];
    // (A positive steering angle turns the wheel's front to the right: about +y that is a negative turn.)
    return basis(v3(s.right), v3(s.up), v3(s.forward) * -1.0f, drawn_hub(s, spec, w)) * render::rotate_y(-ws.steer) *
           render::translate({(right_side ? 0.5f : -0.5f) * spec.tire_width[w / 2], 0, 0});
}

Mat4 tire_middle(const CarState& s, const CarSpec& spec, int w) {
    return wheel_frame(s, spec, w) * render::translate({((w & 1) ? -0.5f : 0.5f) * spec.tire_width[w / 2], 0, 0});
}

Mat4 wheel_matrix(const CarState& s, const CarSpec& spec, int w) {
    const float r = spec.rim_radius[w / 2];
    // (Rolling forward takes the top of the wheel toward the front, -z: a negative turn about +x.)
    Mat4 m = wheel_frame(s, spec, w) * render::rotate_x(-s.wheels[w].spin) * render::scale({r, r, r});
    if (w & 1) m = m * render::rotate_y(kPi);
    return m;
}

void scale_wheel_normals(gt3r::scene::Model& m, float rim_radius) {
    for (gt3r::scene::Mesh& mesh : m.meshes)
        for (gt3r::scene::Vertex& v : mesh.vertices)
            for (float& c : v.normal) c *= rim_radius;
}

std::vector<Mat4> link_frames(const CarState& s, const CarSpec& spec, const std::vector<car::SuspensionLink>& links) {
    std::vector<Mat4> out;
    if (links.empty()) return out;
    // The wheels' frames in the model's frame: the hub's place on the body's axes, steered, moved to the outer face.
    const Mat4 body = body_matrix(s, spec);
    const render::Vec3 origin{body.m[12], body.m[13], body.m[14]};
    const render::Vec3 axes[3] = {{body.m[0], body.m[1], body.m[2]}, {body.m[4], body.m[5], body.m[6]}, {body.m[8], body.m[9], body.m[10]}};
    std::array<Mat4, 4> wheel;
    for (int w = 0; w < 4; ++w) {
        const render::Vec3 c = drawn_hub(s, spec, w) - origin;
        wheel[size_t(w)] = render::translate({render::dot(c, axes[0]), render::dot(c, axes[1]), render::dot(c, axes[2])}) *
                           render::rotate_y(-s.wheels[w].steer) * render::translate({((w & 1) ? 0.5f : -0.5f) * spec.tire_width[w / 2], 0, 0});
    }
    for (const car::SuspensionLink& l : links) {
        render::Vec3 p[3];
        for (size_t i = 0; i < 3; ++i) {
            const car::SuspensionLink::Point& q = l.points[i];
            const render::Vec3 v{q.pos[0], q.pos[1], q.pos[2]};
            if (q.kind == 1 && q.index >= 0 && q.index < 4) p[i] = wheel[size_t(q.index)].transform_point(v);
            else if (q.kind == 2 && q.index >= 0 && size_t(q.index) < out.size()) p[i] = out[size_t(q.index)].transform_point(v);
            else p[i] = v;
        }
        const render::Vec3 x = render::normalize(p[1] - p[0]);
        const render::Vec3 z = render::normalize(render::cross(x, p[2] - p[0]));
        out.push_back(basis(x, render::cross(z, x), z, p[0]));
    }
    return out;
}

float hub_moved(HubTrack& track, int w, int frame, const Mat4& view_proj, const render::Vec3& centre) {
    std::array<float, 2>& last = track.ndc[size_t(w)];
    const bool seen = track.frame[size_t(w)] == frame - 1;
    const float moved = gt3r::race::hub_moved_on_screen(last, view_proj, centre);
    track.frame[size_t(w)] = frame;
    return seen ? moved : 0.0f;
}

namespace {
Vec3 mix(const Vec3& a, const Vec3& b, float t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}; }
float dot3(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 unit(const Vec3& v) {
    const float n = std::sqrt(dot3(v, v));
    return n > 1e-9f ? Vec3{v.x / n, v.y / n, v.z / n} : v;
}
Vec3 cross3(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
} // namespace

CarState blend_states(const CarState& a, const CarState& b, float t, float step) {
    CarState s = b;
    if (!(t < 1)) return s;
    t = std::max(t, 0.0f);
    s.position = mix(a.position, b.position, t);
    // The axes: forward, then up square to it, then right square to both on the side it was.
    s.forward = unit(mix(a.forward, b.forward, t));
    Vec3 u = mix(a.up, b.up, t);
    const float k = dot3(u, s.forward);
    s.up = unit({u.x - s.forward.x * k, u.y - s.forward.y * k, u.z - s.forward.z * k});
    const Vec3 r = cross3(s.up, s.forward), r_was = mix(a.right, b.right, t);
    s.right = dot3(r, r_was) >= 0 ? r : Vec3{-r.x, -r.y, -r.z};
    for (int w = 0; w < 4; ++w) {
        WheelState& o = s.wheels[w];
        const WheelState &p = a.wheels[w], &q = b.wheels[w];
        o.center = mix(p.center, q.center, t);
        o.steer = p.steer + (q.steer - p.steer) * t;
        // The turn between the steps: the drawn angles are kept within a turn either way (sim::Session's fmod of the angle
        // plus the rate's turn over a step; the rail simulation's past 1e4), so the step's difference by whole turns
        // nearest the spin rate's over one step.
        float d = q.spin - p.spin;
        const float turn = 2 * kPi, expected = q.spin_rate * step;
        d += turn * std::round((expected - d) / turn);
        o.spin = p.spin + d * t;
        o.travel = p.travel + (q.travel - p.travel) * t;
        if (p.ground_given && q.ground_given) o.ground = p.ground + (q.ground - p.ground) * t;
    }
    s.course_v = a.lap == b.lap ? a.course_v + (b.course_v - a.course_v) * t : b.course_v;
    return s;
}

} // namespace gt4r::race
