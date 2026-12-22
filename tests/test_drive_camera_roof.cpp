// Regression test for CustomCamera::Mount::Roof in DriveCamera::custom_pose.

#include "test_framework.h"

#include "gt4r/race/drive_camera.h"

#include <cmath>

TEST(drive_camera_roof_mount) {
    gt4r::race::DriveCamera cam;
    gt4r::race::CarState car;
    car.forward = {0, 0, -1};
    car.up = {0, 1, 0};

    gt3r::race::HoodCameraProfile profile;
    profile.valid = true;
    profile.roof_valid = true;
    profile.roof_eye = {0.0f, 1.48f, -0.12f};
    profile.bounds_min = {-0.9f, 0.0f, -2.2f};
    profile.bounds_max = {0.9f, 1.38f, 2.2f};

    gt4r::race::DriveCamera::BodyShape shape;
    shape.hood = &profile;
    shape.lo = profile.bounds_min;
    shape.hi = profile.bounds_max;
    shape.wheelbase = 2.65f;

    gt3r::race::CustomCamera c;
    c.id = 1;
    c.name = "Roof";
    c.mount = gt3r::race::CustomCamera::Mount::Roof;
    c.offset = {0.05f, 0.10f, 0.20f};
    c.car = gt3r::race::CustomCamera::OwnCar::Shown;

    const gt3r::render::Mat4 body = gt3r::render::Mat4::identity();
    const auto fwd = cam.custom_pose(car, body, {}, c, shape, false);
    CHECK(std::fabs(fwd.eye.x - 0.05f) < 1e-4f);
    CHECK(std::fabs(fwd.eye.y - 1.58f) < 1e-4f);
    CHECK(std::fabs(fwd.eye.z - 0.08f) < 1e-4f);
    CHECK(!fwd.body_hidden);

    // Looking back over the roof must keep the car visible.
    const auto back = cam.custom_pose(car, body, {}, c, shape, true);
    CHECK(!back.body_hidden);

    // Contrast: a hood camera looking back across the body hides it.
    c.mount = gt3r::race::CustomCamera::Mount::Hood;
    c.offset = {};
    const auto hood_back = cam.custom_pose(car, body, {}, c, shape, true);
    CHECK(hood_back.body_hidden);
}
