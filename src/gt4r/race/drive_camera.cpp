#include "gt4r/race/drive_camera.h"

#include "race/camera_rig.h" // (roll_share_up)
#include "gt4r/sim/program.h"
#include "gt4r/sim/step_rate.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace gt4r::race {

namespace {

namespace render = gt3r::render;
using render::Mat4;
using RVec = render::Vec3;

constexpr float kPi = 3.14159265f;
// The on-board camera's lens for the in-car and chase views (docs/formats/camera.md "Field of view"): the
// program's 90 degrees as the original's picture shows it, 61.2 degrees across a 4:3 picture's width. Two
// measures agree: the view's size factor K (0x8465E4) is 721.2 in the original's chase view, and for a picture
// 448 lines high K = 224 / (0.75 tan(A / 2)) x 10 / 7 (0x456918), so tan(A / 2) = 0.5916; and the Ka and the
// R390 are as wide in its chase pictures (20-race-chase, 25-sound-cars) as this lens draws them.
constexpr float kOnBoardAngle = 2 * 0.53418f; // 2 atan(0.5916)

float wrap(float a) {
    while (a > kPi) a -= 2 * kPi;
    while (a < -kPi) a += 2 * kPi;
    return a;
}
RVec v3(const course::Vec3& v) { return {v.x, v.y, v.z}; }

// The view matrix of an eye with these axes (unit, at right angles): right, up and the way it looks.
Mat4 view_of(const RVec& eye, const RVec& right, const RVec& up, const RVec& ahead) {
    Mat4 m;
    m.m = {right.x, up.x, -ahead.x, 0, right.y, up.y, -ahead.y, 0, right.z, up.z, -ahead.z, 0,
           -render::dot(right, eye), -render::dot(up, eye), render::dot(ahead, eye), 1};
    return m;
}
RVec turn(const RVec& v, const RVec& k, float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    return v * c + render::cross(k, v) * s + k * (render::dot(k, v) * (1 - c));
}

} // namespace

MonitorLens MonitorLens::from_options(const sim::Program& program, ByteSpan params) {
    if (!program.spec_ii() || !program.known() || params.size() != 0x2C) return {};
    const float zoom = std::bit_cast<float>(rd32(params, 4)), distance = std::bit_cast<float>(rd32(params, 8));
    if (!(zoom >= 0 && zoom <= 5 && distance >= 200 && distance <= 1200)) return {};
    // The saved dimensions identify the preset even when the app draws at a different aspect ratio.
    u32 preset = 0x6A6188; // 4:3
    for (u32 at : {0x6A61B8u, 0x6A61E8u}) // wide, subaru
        if (rd32(params, 12) == program.w(at + 12) && rd32(params, 16) == program.w(at + 16)) preset = at;
    const auto normal = [&](u32 offset) { return std::bit_cast<float>(program.w(preset + offset)); };
    // Zero would flatten the projection. Stop at the slider's smallest positive step.
    const float d = distance * std::max(zoom, 0.01f), base = normal(4) * normal(8), half_height = normal(16) * 0.5f;
    if (d == base || !(base > 0 && half_height > 0)) return {};
    return {base / d, (base * std::atan2(half_height, base)) / (d * std::atan2(half_height, d))};
}

float MonitorLens::angle(float lens, bool use_scale) const {
    const float angle = use_scale ? shown_angle(lens) : lens;
    const float factor = use_scale ? scaled : driving;
    return factor == 1 ? angle : 2 * std::atan(std::tan(angle * 0.5f) * factor);
}

float car_heading(const CarState& car) { return std::atan2(car.forward.x, car.forward.z); }
float car_pitch(const CarState& car) { return std::asin(std::clamp(car.forward.y, -1.0f, 1.0f)); }

void DriveCamera::reset(const CarState& car) {
    heading_ = car_heading(car), pitch_ = car_pitch(car);
    heading_rate_ = heading_accel_ = pitch_rate_ = 0;
    nod_ = nod_rate_ = 0;
    road_pitch_ = pitch_;
    side_ = look_ = 0;
    shake_pitch_ = {}, shake_yaw_ = {};
    for (Spring& j : jolt_) j = {};
    wobble_pitch_ = {}, wobble_yaw_ = {}, shake_side_ = {}, shake_heave_ = {};
}

float DriveCamera::draw() {
    seed_ = seed_ * 1664525u + 1013904223u;
    return float(seed_ >> 8) / float(1u << 24);
}

void DriveCamera::Spring::step(float input) {
    const float hz = float(sim::StepRate::current().hz);
    v += ((input - x) * 750.0f + v * -17.0f) / hz;
    x += v / hz;
}

void DriveCamera::Shaker::step(float input) {
    const float hz = float(sim::StepRate::current().hz);
    v += ((input - u) - 12.0f * v) / hz;
    x += v / hz;
    u = input;
}

bool DriveCamera::aside() const { return std::fabs(side_) > 5.0f || std::fabs(look_) > 0.35f; }

void DriveCamera::step(const CarState& car, float h) {
    // The chase view's heading follows the car's through a spring of 120 / 15, its pitch through
    // one of 20 / 10. (Prologue's heading: 30 / 10, 0x47E478 and 0x47E480 in SCAJ-20066, stepped at 0x2DACE0.)
    const float e = wrap(car_heading(car) - heading_);
    const float a = prologue_ ? 30.0f * e - 10.0f * heading_rate_ : 120.0f * e - 15.0f * heading_rate_;
    heading_rate_ += (heading_accel_ + a) * 0.5f * h;
    heading_accel_ = a;
    heading_ = wrap(heading_ + heading_rate_ * h);
    const float ep = wrap(car_pitch(car) - pitch_);
    pitch_rate_ += (20.0f * ep - 10.0f * pitch_rate_) * h;
    pitch_ = wrap(pitch_ + pitch_rate_ * h);
    if (car.follow_given) { // (the simulation's own follower: the online public test's program, Spec II's)
        heading_ = wrap(car_heading(car) - car.follow_heading), pitch_ = wrap(car_pitch(car) - car.follow_pitch);
        heading_rate_ = heading_accel_ = pitch_rate_ = 0;
    }

    // The in-car view's nod: three times the body's pitch against the road under it (the line
    // from the rear wheels' contacts to the front ones'), at most 3.5 degrees of it, on a spring
    // of 100 / 20.
    const RVec front = (v3(car.wheels[0].center) + v3(car.wheels[1].center)) * 0.5f, rear = (v3(car.wheels[2].center) + v3(car.wheels[3].center)) * 0.5f;
    const RVec along = render::normalize(front - rear);
    if (render::length(along) > 0.5f) road_pitch_ = std::asin(std::clamp(along.y, -1.0f, 1.0f));
    const float limit = 3.5f * kPi / 180.0f;
    const float target = 3.0f * std::clamp(wrap(car_pitch(car) - road_pitch_), -limit, limit);
    nod_rate_ += (100.0f * (target - nod_) - 20.0f * nod_rate_) * h;
    nod_ += nod_rate_ * h;

    // The shake: A, 0.3 of each tire's slip ratio and its slip angle's share of a quarter turn; a draw under a half gives both
    // shakers an input of their own (the yaw's first).
    float slips = 0;
    for (const WheelState& w : car.wheels) slips += std::fabs(w.slip_ratio) * 0.3f + std::fabs(w.slip_angle) / (kPi / 2);
    const bool kick = draw() < 0.5f;
    const float yaw = kick ? (draw() - 0.5f) * slips * 250 : 0.0f;
    const float pitch = kick ? (draw() - 0.5f) * slips * 250 : 0.0f;
    shake_yaw_.step(yaw), shake_pitch_.step(pitch);

    // A hit's jolt (0x37A8E4 .. 0x37AAAC, the collision step's record of the step: CarState::jolt): with a the change along the
    // body and b across it, each signed and squared (a|a|, b|b|), and m the size sqrt(a^2 + b^2), the springs are kicked for
    // that step by: pitch, -(a's sign) x 10 (|a|a|| x (0.4 .. 0.8) + |b|b|| x (0.1 .. 0.5)); yaw, -10 b|b|; roll, 5 m x (0.1 ..
    // 0.8, either way); the shifts m x (0.4 .. 0.8), (0.05 .. 0.2), (0.03 .. 0.3), each either way (the program's random draws,
    // 0x578598, are a generator of ours). Each spring: v += (750 (input - x) - 17 v) / 60, x += v / 60.
    float input[6] = {};
    if (car.jolt) {
        const float a = car.jolt_forward, b = car.jolt_side;
        const float aa = a * std::fabs(a), bb = b * std::fabs(b), m = std::sqrt(std::fabs(aa) + std::fabs(bb));
        auto range = [](float r, float hi, float lo) { return (hi - lo) * r + lo; };                                 // 0x37A448
        auto either = [](float r, float hi, float lo) { r -= 0.5f; return (r < 0 ? -lo : lo) + 2 * r * (hi - lo); }; // 0x37A418
        const float k1 = range(draw(), 0.8f, 0.4f), k2 = range(draw(), 0.5f, 0.1f);
        const float tip = std::fabs(bb) * 10 * k2 + std::fabs(aa) * 10 * k1;
        input[0] = 0 < aa ? -tip : tip;
        input[1] = -bb * 10;
        input[2] = m * 5 * either(draw(), 0.8f, 0.1f);
        input[3] = m * either(draw(), 0.8f, 0.4f), input[4] = m * either(draw(), 0.2f, 0.05f), input[5] = m * either(draw(), 0.3f, 0.03f);
    }
    for (int k = 0; k < 6; ++k) jolt_[k].step(input[k]);

    // The places without bit 2: the wobbles' strength by the speed squared, (v^2 - 7.716) / 493.83 within 0 .. 1 (10 to 80 km/h
    // squared, 0x37A728); the shakers by the body's accelerations.
    const float strength = std::clamp((render::dot(v3(car.velocity), v3(car.velocity)) - 7.716f) / 493.83f, 0.0f, 1.0f);
    for (Wobble* w : {&wobble_pitch_, &wobble_yaw_}) {
        if (draw() < 0.3f) w->target = draw() * 2 - 1;
        w->x += (w->target - w->x) * strength * 0.4f;
    }
    shake_side_.step(car.accel_side * 0.5f), shake_heave_.step(car.accel_up * 2);
    const RVec vel = v3(car.velocity);
    shake_speed_ = std::clamp(render::length(vel), 2.7777778f, 33.333332f) / 33.333332f;
    // The sideways look eases by 0.2 of the rest a step; the stick's way round the car over about 0.2 s, the short way (the
    // stick straight down is half a turn either way, and the look stays within half a turn of the front).
    side_ += (side_held_ - side_) * 0.2f;
    const float reach = std::sqrt(stick_x_ * stick_x_ + stick_y_ * stick_y_);
    float want = 0;
    if (reach > 0.2f) want = std::atan2(stick_x_, stick_y_) * std::min(1.0f, (reach - 0.2f) / 0.3f);
    look_ = wrap(look_ + wrap(want - look_) * (1 - std::exp(-14.0f * h)));
}

std::vector<CameraMount> read_camera_mounts(ByteSpan file) {
    std::vector<CameraMount> out;
    if (file.size() < 0x40 || !gt3r::has_magic(file, "CAR4")) return out;
    const u32 info = rd32(file, 0x10);
    if (!info || info + 0x48 > file.size()) return out;
    // Info +0x40: count, offset from the file's start; 0x20 bytes each.
    const u32 n = rd32(file, info + 0x40), at = rd32(file, info + 0x44);
    auto f = [&](size_t o) {
        float v;
        std::memcpy(&v, file.data() + o, 4);
        return v;
    };
    for (u32 i = 0; i < n && i < 64 && at + 0x20 * size_t(i) + 0x20 <= file.size(); ++i) {
        const size_t o = at + 0x20 * size_t(i);
        CameraMount m;
        // Stored with x to the car's left, y down and z forward (0x37B580 puts the eye on the side opposite the one a positive
        // yaw turns to: the places beside the wheels, 14 .. 17, look in at the car): turned into the model's frame.
        m.pos = {-f(o), -f(o + 4), -f(o + 8)};
        m.pitch = f(o + 12), m.yaw = f(o + 16), m.roll = f(o + 20);
        m.zoom = f(o + 24), m.flags = rd32(file, o + 28);
        out.push_back(m);
    }
    return out;
}

ViewPose DriveCamera::pose(const CarState& car, const Mat4& body, std::span<const CameraMount> mounts, int mount, bool look_back) const {
    ViewPose p;
    p.on_board = true;
    const RVec origin{body.at(0, 3), body.at(1, 3), body.at(2, 3)};
    CameraMount m;
    const bool far_chase = mount == kFarChase, in_car_view = in_car(mount);
    if (far_chase) mount = kChase;
    if (in_car_view) mount = kInCar;
    p.heard_in_car = mount != kChase && mount != kHighChase;
    if (mount == kHighChase) {
        // The high chase view, at no place of the car's: behind the car and above it, level but for a look down, turning with
        // the car's own heading at once (its heading between the last two steps), half round when looking back. Gran Turismo
        // 4's (0x37B918, view 20): 6.5 m behind, 2.4 m up, 9 degrees down. Prologue's (0x2F9460 in SCAJ-20066): 7 m, 2.7 m, 15.
        const float back = prologue_ ? 7.0f : 6.5f, high = prologue_ ? 2.7f : 2.4f, down = prologue_ ? 15.0f : 9.0f;
        const float heading = car_heading(car) + (look_back ? kPi : -look_);
        const RVec level{std::sin(heading), 0, std::cos(heading)};
        const RVec right = render::cross(level, {0, 1, 0});
        const RVec ahead = turn(level, right, -down * kPi / 180.0f), up = render::cross(right, ahead);
        p.eye = origin + RVec{0, high, 0} - level * back;
        p.view = view_of(p.eye, right, up, ahead);
        p.fov = kOnBoardAngle;
        return p;
    }
    if (mount >= 0 && size_t(mount) < mounts.size() && mounts[size_t(mount)].flags != 0) m = mounts[size_t(mount)];
    else if (mount == kChase) m.pos = {0, 1.7f, 6.0f}, m.flags = 2; // (a car without the record: the place most cars have)
    else m.pos = {0, 1.0f, 0.2f}, m.zoom = 2.0503f, m.flags = 5;

    if (mount == kChase) {
        // A level frame at the car's origin with the lagged heading and pitch; the eye at the
        // place in it, looking straight along it. Looking back turns the frame half round.
        // (The stick's look goes round the car.)
        const float heading = look_back ? heading_ + kPi : heading_ - look_, pitch = look_back ? -pitch_ : pitch_ * std::cos(look_);
        if (far_chase) m.pos = m.pos * 1.45f;
        const RVec level{std::sin(heading), 0, std::cos(heading)};
        const RVec right = render::cross(level, {0, 1, 0});
        const RVec ahead = turn(level, right, pitch), up = render::cross(right, ahead);
        // (The place is in the model's frame: x right, y up, the front at -z.)
        p.eye = origin + right * m.pos.x + up * m.pos.y - ahead * m.pos.z;
        p.view = view_of(p.eye, right, up, ahead);
        p.fov = kOnBoardAngle;
        p.body_hidden = false;
        return p;
    }
    // The other views ride the body: its heading, pitch and roll.
    RVec right = v3(car.right), up = v3(car.up), ahead = v3(car.forward);
    if (mount != kInCar && (m.flags & 4) == 0) // (the side and heave shakers move a place without bit 2: 0x37B6BC)
        m.pos.x += 2 * std::clamp(shake_side_.x, -1.0f, 1.0f), m.pos.y -= 2 * std::clamp(shake_heave_.x, -1.0f, 1.0f);
    p.eye = origin + right * m.pos.x + up * m.pos.y - ahead * m.pos.z;
    if (mount == kInCar) {
        // (the simulation's sway, read at 0x34A760; Prologue's in-car view, 0x2F8FC0 in SCAJ-20066, has only the shake)
        const float nod = prologue_ ? 0.0f : car.nod_given ? car.nod : nod_;
        ahead = turn(ahead, right, nod), up = turn(up, right, nod);
        p.fov = kOnBoardAngle;
        if (look_back) ahead = ahead * -1.0f, right = right * -1.0f;
        // Looking aside, then a hit's jolt, then the shake nearest the eye: 2 and 8 degrees by the speed.
        const float aside = side_ * kPi / 180.0f + (look_back ? 0.0f : look_);
        ahead = turn(ahead, up, -aside), right = turn(right, up, -aside);
        // The jolt (0x37B13C ..): the shifts held within 0.6, 0.1 and 0.3 m, the turns within 90 degrees; turned as a camera
        // place is (its yaw, pitch, roll about the shifted eye).
        const float deg = prologue_ ? 0.0f : kPi / 180.0f, shift = prologue_ ? 0.0f : 1.0f;
        const float sx = std::clamp(jolt_[3].x, -0.6f, 0.6f), sy = std::clamp(jolt_[4].x, -0.1f, 0.1f), sz = std::clamp(jolt_[5].x, -0.3f, 0.3f);
        p.eye = p.eye + (right * sx - up * sy + ahead * sz) * shift;
        const float jyaw = std::clamp(jolt_[1].x, -90.0f, 90.0f) * deg, jpitch = std::clamp(jolt_[0].x, -90.0f, 90.0f) * deg, jroll = std::clamp(jolt_[2].x, -90.0f, 90.0f) * deg;
        ahead = turn(ahead, up, -jyaw), right = turn(right, up, -jyaw);
        ahead = turn(ahead, right, -jpitch), up = turn(up, right, -jpitch);
        right = turn(right, ahead, jroll), up = turn(up, ahead, jroll);
        if (shake_on_) {
            const float yaw = 2 * shake_speed_ * std::clamp(shake_yaw_.x, -1.0f, 1.0f) * kPi / 180.0f, tip = 8 * shake_speed_ * std::clamp(shake_pitch_.x, -1.0f, 1.0f) * kPi / 180.0f;
            ahead = turn(ahead, up, -yaw), right = turn(right, up, -yaw);
            ahead = turn(ahead, right, -tip), up = turn(up, right, -tip);
        }
    } else {
        // The place's own turn: yaw (to the right), then pitch (a positive one looks down: the
        // chase place's 8 degrees toward the car), then roll.
        const float yaw = (m.yaw + (look_back ? 180.0f : 0.0f)) * kPi / 180.0f, pitch = (look_back ? m.pitch : -m.pitch) * kPi / 180.0f;
        ahead = turn(ahead, up, -yaw), right = turn(right, up, -yaw);
        ahead = turn(ahead, right, pitch), up = turn(up, right, pitch);
        const float roll = (look_back ? -m.roll : m.roll) * kPi / 180.0f;
        right = turn(right, ahead, roll), up = turn(up, ahead, roll);
        if ((m.flags & 4) == 0) {
            // A place without bit 2 (0x37B690): nearest the eye the wobbles, 0.7 degrees each at their full -1 .. 1, in pitch
            // and yaw; the eye moved across and up by twice the side and heave shakers' outputs (each within -1 .. 1).
            const float wyaw = 0.7f * std::clamp(wobble_yaw_.x, -1.0f, 1.0f) * kPi / 180.0f, wpitch = 0.7f * std::clamp(wobble_pitch_.x, -1.0f, 1.0f) * kPi / 180.0f;
            ahead = turn(ahead, up, -wyaw), right = turn(right, up, -wyaw);
            ahead = turn(ahead, right, -wpitch), up = turn(up, right, -wpitch);
        }
        p.fov = m.zoom > 0.1f && std::isfinite(m.zoom) ? 2 * std::atan(1.0f / m.zoom) : kOnBoardAngle;
    }
    p.view = view_of(p.eye, right, up, ahead);
    p.body_hidden = (m.flags & 2) == 0 || (spec_ii_ && look_back && mount >= kSpecBonnet);
    return p;
}

RVec DriveCamera::driver_eye(std::span<const CameraMount> mounts) {
    if (size_t(kInCar) < mounts.size() && mounts[size_t(kInCar)].flags != 0) return mounts[size_t(kInCar)].pos;
    return {0, 1.0f, 0.2f}; // (pose's stand-in for a car without the record)
}

ViewPose DriveCamera::custom_pose(const CarState& car, const Mat4& body, std::span<const CameraMount> mounts, const gt3r::race::CustomCamera& c,
                                  const BodyShape& shape, bool look_back) const {
    using Mount = gt3r::race::CustomCamera::Mount;
    ViewPose p;
    p.on_board = true;
    p.heard_in_car = c.mount != Mount::Follow;
    const RVec origin{body.at(0, 3), body.at(1, 3), body.at(2, 3)};
    // The mount's frame: the body's attitude, or the chase view's lagged heading and pitch with no roll.
    RVec f = v3(car.forward), u = v3(car.up);
    if (c.mount == Mount::Follow) {
        const RVec level{std::sin(heading_), 0, std::cos(heading_)};
        const RVec right = render::cross(level, {0, 1, 0});
        f = turn(level, right, pitch_), u = render::cross(right, f);
    }
    const RVec r = render::normalize(render::cross(f, u));
    // Looking back and aside turn the camera round the car's up axis through the driver's eye: a chase-like camera goes round
    // the car, a bonnet camera looks behind.
    const float aside = look_back ? kPi : side_ * kPi / 180.0f + look_;
    const Mat4 spin = render::rotate_y(-aside);
    RVec d, du;
    c.axes(d, du);
    gt3r::sim::VehicleSetup dims; // (the bonnet's stand-in seat without a profile)
    dims.length = shape.hi.z - shape.lo.z, dims.height = shape.hi.y - shape.lo.y, dims.width = shape.hi.x - shape.lo.x, dims.wheelbase = shape.wheelbase;
    const gt3r::race::HoodCameraProfile none;
    const gt3r::race::HoodCameraProfile& hood = shape.hood ? *shape.hood : none;
    if (c.mount == Mount::Hood) { // the bonnet's tilt onto its edge
        const float tilt = gt3r::race::hood_camera_pitch(hood, c);
        if (tilt != 0) {
            const RVec rd = render::normalize(render::cross(d, du));
            d = d * std::cos(tilt) - du * std::sin(tilt);
            du = render::cross(rd, d);
        }
    }
    const RVec eye0 = driver_eye(mounts);
    const RVec e = eye0 + spin.transform_point(c.mount == Mount::Hood   ? gt3r::race::hood_camera_eye(hood, dims, c) - eye0
                                             : c.mount == Mount::Roof ? gt3r::race::roof_camera_eye(hood, dims, c) - eye0
                                                                      : c.offset);
    d = spin.transform_point(d), du = spin.transform_point(du);
    // Would the body block the view? The eye over the body's footprint and near it, the body behind it, looking back across
    // it (local z is back). (A roof camera's look back is over the roof, the way it was set up to see.)
    const RVec lo = hood.valid ? hood.bounds_min : shape.lo, hi = hood.valid ? hood.bounds_max : shape.hi;
    const bool over = e.x > lo.x - 0.1f && e.x < hi.x + 0.1f && e.z > lo.z - 0.1f && e.z < hi.z + 0.1f && e.y > lo.y - 0.5f && e.y < hi.y + 0.6f;
    const bool blocks = over && e.z < hi.z - 0.3f && d.z > 0.2f && c.mount != Mount::Roof;
    p.eye = origin + r * e.x + u * e.y - f * e.z;
    // Body roll (the car's mounts): the eye stays on the car while the view rolls with that share of the body's roll.
    if (c.mount != Mount::Follow) u = gt3r::race::roll_share_up(f, u, c.body_roll);
    const RVec r2 = render::normalize(render::cross(f, u));
    const auto world = [&](const RVec& v) { return r2 * v.x + u * v.y - f * v.z; };
    const RVec ahead = render::normalize(world(d)), up = render::normalize(world(du));
    p.view = view_of(p.eye, render::normalize(render::cross(ahead, up)), up, ahead);
    p.fov = 2 * std::atan(std::tan(c.fovy() * 0.5f) / 0.75f); // (the vertical angle on a 4:3 picture)
    p.body_hidden = c.car == gt3r::race::CustomCamera::OwnCar::Hidden || blocks;
    return p;
}

gt3r::race::CustomCamera DriveCamera::preset(int view, std::span<const CameraMount> mounts, bool prologue) {
    using gt3r::race::CustomCamera;
    constexpr float kDeg = 180.0f / kPi;
    const auto vertical = [](float across) { return 2 * std::atan(std::tan(across * 0.5f) * 0.75f) * kDeg; };
    CustomCamera c;
    const RVec eye0 = driver_eye(mounts);
    const auto place = [&](int i, CameraMount otherwise) { return size_t(i) < mounts.size() && mounts[size_t(i)].flags != 0 ? mounts[size_t(i)] : otherwise; };
    c.fov = vertical(kOnBoardAngle);
    if (in_car(view)) { // the driver's eye on the body, no car, the in-car display and its mirror
        c.mount = CustomCamera::Mount::Body;
        c.offset = {};
        c.car = CustomCamera::OwnCar::Hidden, c.incar_hud = true, c.mirror = view == kInCar;
    } else if (view == kHighChase) { // behind and above the car, level but for its look down (pose's view 20)
        c.mount = CustomCamera::Mount::Follow;
        c.offset = RVec{0, prologue ? 2.7f : 2.4f, prologue ? 7.0f : 6.5f} - eye0;
        c.pitch = -(prologue ? 15.0f : 9.0f);
    } else if (chase(view)) { // the chase place, level along the car's heading (the far one 1.45 times as far)
        CameraMount stand_in;
        stand_in.pos = {0, 1.7f, 6.0f};
        c.mount = CustomCamera::Mount::Follow;
        c.offset = place(kChase, stand_in).pos * (view == kFarChase ? 1.45f : 1.0f) - eye0;
    } else { // another of the car's places, fixed to the body with its own turn and lens
        CameraMount stand_in;
        stand_in.pos = {0, 1.0f, 0.2f}, stand_in.zoom = 2.0503f, stand_in.flags = 5;
        const CameraMount m = place(view, stand_in);
        c.mount = CustomCamera::Mount::Body;
        c.offset = m.pos - eye0;
        c.yaw = m.yaw, c.pitch = -m.pitch, c.roll = m.roll;
        const float across = m.zoom > 0.1f && std::isfinite(m.zoom) ? 2 * std::atan(1.0f / m.zoom) : kOnBoardAngle;
        c.fov = vertical(prologue ? across : shown_angle(across));
        c.car = (m.flags & 2) ? CustomCamera::OwnCar::Shown : CustomCamera::OwnCar::Hidden;
        c.incar_hud = true;
    }
    c.clamp();
    return c;
}

ViewPose blend_poses(const ViewPose& a, const ViewPose& b, float t, float cut) {
    if (!(t < 1) || a.body_hidden != b.body_hidden || a.cars_hidden != b.cars_hidden) return b;
    t = std::max(t, 0.0f);
    const float dx = b.eye.x - a.eye.x, dy = b.eye.y - a.eye.y, dz = b.eye.z - a.eye.z;
    if (dx * dx + dy * dy + dz * dz > cut * cut || std::fabs(a.fov - b.fov) > 0.2f) return b;
    ViewPose p = b;
    p.eye = {a.eye.x + dx * t, a.eye.y + dy * t, a.eye.z + dz * t};
    p.fov = a.fov + (b.fov - a.fov) * t;
    p.near = a.near + (b.near - a.near) * t;
    p.focus = a.focus + (b.focus - a.focus) * t;
    // The turn's rows (the view's axes in course space): blended, then made square: the backward
    // axis, the up axis square to it, the right axis from both.
    float row[3][3];
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) row[r][c] = a.view.at(r, c) + (b.view.at(r, c) - a.view.at(r, c)) * t;
    auto norm = [](float* v) {
        const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (n > 1e-9f) v[0] /= n, v[1] /= n, v[2] /= n;
    };
    norm(row[2]);
    const float k = row[1][0] * row[2][0] + row[1][1] * row[2][1] + row[1][2] * row[2][2];
    for (int c = 0; c < 3; ++c) row[1][c] -= row[2][c] * k;
    norm(row[1]);
    const float rx = row[1][1] * row[2][2] - row[1][2] * row[2][1], ry = row[1][2] * row[2][0] - row[1][0] * row[2][2], rz = row[1][0] * row[2][1] - row[1][1] * row[2][0];
    const float sign = rx * row[0][0] + ry * row[0][1] + rz * row[0][2] >= 0 ? 1.0f : -1.0f;
    row[0][0] = rx * sign, row[0][1] = ry * sign, row[0][2] = rz * sign;
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) p.view.at(r, c) = row[r][c];
        p.view.at(r, 3) = -(row[r][0] * p.eye.x + row[r][1] * p.eye.y + row[r][2] * p.eye.z);
    }
    return p;
}

} // namespace gt4r::race
