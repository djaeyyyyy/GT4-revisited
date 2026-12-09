// The player's own race cameras on Gran Turismo 4's cars (engine race/custom_cameras.h, race::DriveCamera::custom_pose): the
// camera editor's starting points land on the built-in views they copy, looking back goes round the car, and the bonnet
// camera's seats come from a Gran Turismo 4 body (race::hood_camera_profile).

#include "test_framework.h"

#include "gt4r/race/car_visual.h"
#include "gt4r/race/drive_camera.h"

#include <cmath>
#include <vector>

using namespace gt4r;
using gt3r::race::CustomCamera;
namespace render = gt3r::render;

namespace {

// A level car at the origin, its nose along +z (its right along -x).
race::CarState level_car() {
    race::CarState s;
    s.position = {0, 0, 0};
    s.forward = {0, 0, 1}, s.up = {0, 1, 0}, s.right = {-1, 0, 0};
    return s;
}

// A car's places as a car file has them: the driver's eye (0), the chase place (1), the roof place (6), turned and with a lens.
std::vector<race::CameraMount> places() {
    std::vector<race::CameraMount> m(7);
    m[0].pos = {-0.35f, 1.05f, 0.25f}, m[0].zoom = 1.69f, m[0].flags = 5;
    m[1].pos = {0, 1.7f, 6.0f}, m[1].flags = 2;
    m[6].pos = {0.1f, 1.45f, -0.2f}, m[6].yaw = 12, m[6].pitch = 6, m[6].roll = 3, m[6].zoom = 1.9f, m[6].flags = 5;
    return m;
}

bool near(const render::Vec3& a, const render::Vec3& b, float tol = 1e-4f) {
    return std::fabs(a.x - b.x) < tol && std::fabs(a.y - b.y) < tol && std::fabs(a.z - b.z) < tol;
}

// The view's axes in course space (its rows): right, up, and the way it looks.
void axes(const race::ViewPose& p, render::Vec3& right, render::Vec3& up, render::Vec3& ahead) {
    right = {p.view.at(0, 0), p.view.at(0, 1), p.view.at(0, 2)};
    up = {p.view.at(1, 0), p.view.at(1, 1), p.view.at(1, 2)};
    ahead = {-p.view.at(2, 0), -p.view.at(2, 1), -p.view.at(2, 2)};
}

bool same_view(const race::ViewPose& a, const race::ViewPose& b) {
    render::Vec3 ra, ua, fa, rb, ub, fb;
    axes(a, ra, ua, fa), axes(b, rb, ub, fb);
    return near(a.eye, b.eye) && near(ra, rb) && near(ua, ub) && near(fa, fb);
}

} // namespace

TEST(custom_camera_presets_match_views) {
    const std::vector<race::CameraMount> mounts = places();
    const race::CarState car = level_car();
    race::DriveCamera cam;
    cam.set_shake(false);
    cam.reset(car);
    const render::Mat4 body = render::translate({3, 0.2f, -5}); // (the model's frame: the car's place, its turn none)
    race::CarState placed = car;
    placed.position = {3, 0.2f, -5};
    race::DriveCamera::BodyShape shape;
    for (int view : {race::DriveCamera::kInCar, race::DriveCamera::kChase, race::DriveCamera::kRoof}) {
        const CustomCamera c = race::DriveCamera::preset(view, mounts);
        const race::ViewPose built_in = cam.pose(placed, body, mounts, view, false);
        const race::ViewPose own = cam.custom_pose(placed, body, mounts, c, shape, false);
        CHECK(same_view(built_in, own));
    }
    // The in-car view's: fixed to the body, no car drawn, the in-car display and its mirror, the on-board lens (47.9 degrees up
    // and down).
    const CustomCamera in = race::DriveCamera::preset(race::DriveCamera::kInCar, mounts);
    CHECK(in.mount == CustomCamera::Mount::Body && in.car == CustomCamera::OwnCar::Hidden && in.incar_hud && in.mirror);
    CHECK(std::fabs(in.fov - 47.9f) < 0.1f);
    CHECK(!race::DriveCamera::preset(race::DriveCamera::kInCarNoMirror, mounts).mirror);
    // The chase view's: following the car, its car shown, heard from behind it.
    const CustomCamera chase = race::DriveCamera::preset(race::DriveCamera::kChase, mounts);
    CHECK(chase.mount == CustomCamera::Mount::Follow && chase.car == CustomCamera::OwnCar::Shown && !chase.incar_hud);
    CHECK(!cam.custom_pose(placed, body, mounts, chase, shape, false).heard_in_car);
    CHECK(cam.custom_pose(placed, body, mounts, in, shape, false).heard_in_car);
}

TEST(custom_camera_look_back) {
    const std::vector<race::CameraMount> mounts = places();
    const race::CarState car = level_car();
    race::DriveCamera cam;
    cam.reset(car);
    const render::Mat4 body = render::translate({0, 0, 0});
    race::DriveCamera::BodyShape shape;
    // A chase camera behind the car: looking back it is ahead of the car, looking at it.
    const CustomCamera chase = race::DriveCamera::preset(race::DriveCamera::kChase, mounts);
    const race::ViewPose ahead = cam.custom_pose(car, body, mounts, chase, shape, false), back = cam.custom_pose(car, body, mounts, chase, shape, true);
    CHECK(ahead.eye.z < -4 && back.eye.z > 4);
    render::Vec3 r, u, f;
    axes(back, r, u, f);
    CHECK(f.z < -0.9f);
    // A camera on the body looking ahead, its car shown: looking back across the body leaves the car out.
    CustomCamera bonnet = race::DriveCamera::preset(race::DriveCamera::kRoof, mounts);
    bonnet.car = CustomCamera::OwnCar::Shown;
    CHECK(!cam.custom_pose(car, body, mounts, bonnet, shape, false).body_hidden);
    CHECK(cam.custom_pose(car, body, mounts, bonnet, shape, true).body_hidden);
    // A camera whose car is hidden never draws it.
    bonnet.car = CustomCamera::OwnCar::Hidden;
    CHECK(cam.custom_pose(car, body, mounts, bonnet, shape, false).body_hidden);
}

TEST(custom_camera_body_roll) {
    // A car rolled 10 degrees: a camera fixed to it rolls with it at 100, stays level at 0.
    const std::vector<race::CameraMount> mounts = places();
    race::CarState car = level_car();
    const float a = 10 * 3.14159265f / 180;
    car.up = {std::sin(a), std::cos(a), 0}, car.right = {-std::cos(a), std::sin(a), 0};
    race::DriveCamera cam;
    cam.reset(car);
    const render::Mat4 body = render::translate({0, 0, 0});
    race::DriveCamera::BodyShape shape;
    CustomCamera c = race::DriveCamera::preset(race::DriveCamera::kInCar, mounts);
    render::Vec3 r, u, f;
    c.body_roll = 1;
    axes(cam.custom_pose(car, body, mounts, c, shape, false), r, u, f);
    CHECK(std::fabs(u.x - std::sin(a)) < 1e-3f);
    c.body_roll = 0;
    axes(cam.custom_pose(car, body, mounts, c, shape, false), r, u, f);
    CHECK(std::fabs(u.x) < 1e-3f && u.y > 0.999f);
}

TEST(custom_camera_hood_profile_gt4_body) {
    // A body as a Gran Turismo 4 car file's nearest level is named ("node0"): a box 4.4 m long, 1.8 m wide, its bonnet 0.9 m
    // high ahead of a cabin 1.4 m high from 0.3 m ahead of its middle. Its seats sit 0.4 m over the bonnet (0.38 .. 1.18 m ahead
    // of the middle for a wheelbase of 2.6 m); a farther level is left out.
    gt3r::scene::Model body;
    const auto box = [](float x0, float x1, float y0, float y1, float z0, float z1, int lod) {
        gt3r::scene::Mesh m;
        m.name = "node0", m.lod = lod;
        for (int i = 0; i < 8; ++i) {
            gt3r::scene::Vertex v{};
            v.pos[0] = (i & 1) ? x1 : x0, v.pos[1] = (i & 2) ? y1 : y0, v.pos[2] = (i & 4) ? z1 : z0;
            m.vertices.push_back(v);
        }
        m.indices = {0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3};
        gt3r::scene::Primitive p;
        p.first_index = 0, p.index_count = u32(m.indices.size());
        m.primitives.push_back(p);
        return m;
    };
    body.meshes.push_back(box(-0.9f, 0.9f, 0.2f, 0.9f, -2.2f, 2.2f, 0));  // the body to the bonnet's height
    body.meshes.push_back(box(-0.8f, 0.8f, 0.9f, 1.4f, -0.3f, 1.6f, 0));  // the cabin
    body.meshes.push_back(box(-0.9f, 0.9f, 0.2f, 3.0f, -2.2f, 2.2f, 1));  // a farther level (left out)
    const gt3r::race::HoodCameraProfile p = race::hood_camera_profile(body, 2.6f);
    CHECK(p.valid);
    for (const render::Vec3& eye : p.eyes) CHECK(std::fabs(eye.y - 1.3f) < 0.01f && eye.z < -0.3f && eye.z > -1.2f);
    CHECK(p.bounds_max.y < 1.5f);
}
