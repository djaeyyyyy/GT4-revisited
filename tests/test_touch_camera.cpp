// The on-screen driving controls' CAM, REAR and look around as a phone gives them: fingers put down and lifted between the app's frames, on the
// touch pad (input/touch_controls.h), through input::take_touch_camera and the player's pad to the race's Change view.
// Each frame here is the app's: the touch controls' update, CAM taken off their pad, player 1's overlay, the race's read;
// the race changes the view on Change view put down since its last read (screen_race.cpp read_controls).

#include "test_framework.h"

#include "gt4r/input/player_controls.h"

#include "input/touch_controls.h"

#include <array>
#include <cmath>
#include <optional>
#include <string_view>

using namespace gt4r;
using namespace gt4r::input;
using gt3r::PadButton;
using gt3r::TouchControls;

namespace {

struct Phone {
    TouchControls touch;
    gt3r::InputManager in;
    bool camera = false, look_back = false;
    std::optional<std::array<float, 2>> look;
    u32 last_views = 0;
    int view_changes = 0;
    RaceInput race;

    explicit Phone(const gt3r::TouchConfig& cfg = {}, std::string_view race_layout = "modern") {
        register_extra_controls();
        in.set_race_layout(0, race_layout);
        touch.configure(cfg);
        touch.set_layout(gt3r::TouchLayout::Driving);
        touch.note_touch();
        in.set_device_filter(0, gt3r::InputManager::kKeyboardOnly);
    }
    const TouchControls::Widget* widget(std::string_view key) const {
        for (const auto& w : touch.widgets())
            if (std::string_view(w.key) == key) return &w;
        return nullptr;
    }
    void frame(double dt = 1.0 / 60) {
        touch.update(dt, 0);
        gt3r::PadState pad = touch.pad();
        camera = take_touch_camera(touch, pad);
        look_back = take_touch_look_back(touch, pad);
        look = take_touch_look(touch, pad);
        in.set_overlay(0, pad);
        in.update(dt);
        race = read_player(in, 0, WheelSettings{});
        if (camera) race.views |= RaceInput::kPlayView;
        if (look_back) race.views |= RaceInput::kBackView;
        if (race.views & ~last_views & RaceInput::kPlayView) ++view_changes;
        last_views = race.views;
    }
};

} // namespace

// A tap shorter than a frame (down and up before the frame reads them) is one frame of CAM: one change of view.
TEST(touch_camera_tap_within_a_frame) {
    Phone p;
    const TouchControls::Widget* cam = p.widget("drive.camera");
    CHECK(cam != nullptr);
    if (!cam) return;
    p.frame();
    CHECK(p.touch.finger_down(7, cam->x, cam->y, 1.0f));
    p.touch.finger_up(7);
    p.frame();
    CHECK(p.camera && p.view_changes == 1);
    p.frame(), p.frame();
    CHECK(!p.camera && p.view_changes == 1);
}

// A finger held on GAS and one steering while another taps CAM: the view changes once and the pedal and the steering stay
// down throughout.
TEST(touch_camera_with_fingers_held) {
    gt3r::TouchConfig cfg;
    cfg.steering = gt3r::TouchConfig::Steering::Buttons;
    Phone p(cfg);
    const TouchControls::Widget *cam = p.widget("drive.camera"), *gas = p.widget("drive.gas");
    const TouchControls::Widget* left = nullptr;
    for (const auto& w : p.touch.widgets())
        if (std::string_view(w.key) == "drive.steer" && w.button == PadButton::Left) left = &w;
    CHECK(cam && gas && left);
    if (!cam || !gas || !left) return;
    CHECK(p.touch.finger_down(1, gas->x + gas->w / 2, gas->y + 4, 1.0f));
    CHECK(p.touch.finger_down(2, left->x + left->w / 2, left->y + left->h / 2, 1.0f));
    p.frame();
    CHECK((p.race.frame.flags & 2) && p.race.frame.throttle > 0 && p.race.frame.steer > 0 && p.view_changes == 0);
    CHECK(p.touch.finger_down(3, cam->x, cam->y, 1.0f));
    for (int i = 0; i < 5; ++i) p.frame(); // (held five frames: one change)
    CHECK(p.camera && p.view_changes == 1 && p.race.frame.throttle > 0 && p.race.frame.steer > 0);
    p.touch.finger_up(3);
    p.frame();
    CHECK(!p.camera && p.view_changes == 1 && p.race.frame.throttle > 0 && p.race.frame.steer > 0);
    // Again: a second change.
    CHECK(p.touch.finger_down(4, cam->x, cam->y, 1.0f));
    p.touch.finger_up(4);
    p.frame();
    CHECK(p.view_changes == 2 && p.race.frame.throttle > 0);
}

// At a low frame rate (4 frames a second) a tap is still one frame of CAM, a hold still one change.
TEST(touch_camera_low_frame_rate) {
    Phone p;
    const TouchControls::Widget* cam = p.widget("drive.camera");
    CHECK(cam != nullptr);
    if (!cam) return;
    p.frame(0.25);
    CHECK(p.touch.finger_down(1, cam->x, cam->y, 1.0f));
    p.touch.finger_up(1);
    p.frame(0.25);
    CHECK(p.view_changes == 1);
    p.frame(0.25); // (a tap in the very next frame would read as the same press: the pad has no count of presses)
    CHECK(p.touch.finger_down(2, cam->x, cam->y, 1.0f));
    p.frame(0.25), p.frame(0.25), p.frame(0.25);
    p.touch.finger_up(2);
    p.frame(0.25);
    CHECK(p.view_changes == 2 && !p.camera);
}

// A 20:9 phone with a cutout at the left edge (the controls in the bars beside the game area, clear of the cutout): CAM is
// where it is drawn, its whole touch area takes the tap, and nothing else lies over it.
TEST(touch_camera_wide_phone_with_cutout) {
    Phone p;
    p.touch.set_game_area(640, 360);
    p.touch.set_screen(-80, 0, 720, 360);
    p.touch.set_insets(13, 0, 0, 0); // (39 px of cutout on a 1080-line screen)
    const TouchControls::Widget *cam = p.widget("drive.camera"), *pause = p.widget("drive.pause");
    CHECK(cam && pause);
    if (!cam || !pause) return;
    CHECK(std::abs(cam->x - pause->x) > 2 * cam->w * 1.2f - 1 && cam->y - cam->w >= 14);
    for (const float dx : {0.0f, 1.15f, -1.15f})
        for (const float dy : {0.0f, 1.15f, -1.15f}) {
            const float r = std::hypot(dx, dy) > 1.2f ? 0.7f : 1.0f; // (the corners: on the diagonal, inside the touch area)
            const float x = cam->x + dx * r * cam->w, y = cam->y + dy * r * cam->w;
            CHECK(p.touch.key_at(x, y) == "drive.camera");
            const int before = p.view_changes;
            CHECK(p.touch.finger_down(9, x, y, 1.0f));
            p.touch.finger_up(9);
            p.frame();
            CHECK(p.view_changes == before + 1 && p.race.menu == 0);
            p.frame();
        }
    // Outside the touch area: not CAM.
    CHECK(p.touch.key_at(cam->x, cam->y + 1.3f * cam->w) != "drive.camera");
}

// A steering wheel's race (the console's Driving Force Pro): the race pad's R1 is the wheel's R button, which a new game's
// configuration makes shift up, not Change view. CAM, taken off the touch pad, is Change view and never shifts.
TEST(touch_camera_wheel_layout) {
    gt3r::PadState race;
    race.connected = true;
    race.buttons = u16(1u << unsigned(PadButton::R1)), race.pressure[size_t(PadButton::R1)] = 255;
    const WheelSettings wheel;
    const RaceInput r1 = read_port(wheel_port({}, race, wheel), PortConfig());
    CHECK(r1.frame.shift == 1 && (r1.views & RaceInput::kPlayView) == 0);
    // The touch pad with CAM held, as the app takes it.
    Phone p;
    const TouchControls::Widget* cam = p.widget("drive.camera");
    CHECK(cam != nullptr);
    if (!cam) return;
    CHECK(p.touch.finger_down(1, cam->x, cam->y, 1.0f));
    p.touch.update(1.0 / 60, 0);
    gt3r::PadState pad = p.touch.pad();
    CHECK(take_touch_camera(p.touch, pad));
    const RaceInput w = read_port(wheel_port(pad, pad, wheel), PortConfig());
    CHECK(w.frame.shift == 0 && w.views == 0);
}

// REAR held looks back (Look back, held) on both layouts, and lifted looks ahead again; with a finger on GAS the car keeps
// accelerating.
TEST(touch_look_back_both_layouts) {
    for (const char* layout : {"modern", "gt3"}) {
        Phone p({}, layout);
        CHECK(console_layout(p.in, 0) == (std::string_view(layout) == "gt3"));
        const TouchControls::Widget *rear = p.widget("drive.look"), *gas = p.widget("drive.gas");
        CHECK(rear && gas);
        if (!rear || !gas) return;
        CHECK(p.touch.finger_down(1, gas->x + gas->w / 2, gas->y + 4, 1.0f));
        CHECK(p.touch.finger_down(2, rear->x, rear->y, 1.0f));
        for (int i = 0; i < 3; ++i) {
            p.frame();
            CHECK(p.look_back && (p.race.views & RaceInput::kBackView) && (p.race.views & RaceInput::kPlayView) == 0);
            CHECK(p.race.frame.throttle > 0);
        }
        p.touch.finger_up(2);
        p.frame();
        CHECK(!p.look_back && (p.race.views & (RaceInput::kBackView | RaceInput::kRearView)) == 0 && p.race.frame.throttle > 0);
    }
}

// A finger on the open screen looks around on both layouts and never presses a pedal: the original layout's right stick
// accelerates and brakes, and the look is taken off the touch pad before the player's pad reads it. GAS throttles with the
// look around on or off.
TEST(touch_look_around_never_drives) {
    for (const char* layout : {"modern", "gt3"})
        for (const bool look_on : {true, false}) {
            gt3r::TouchConfig cfg;
            cfg.look = look_on;
            cfg.pedals = gt3r::TouchConfig::Pedals::Full;
            cfg.steering = gt3r::TouchConfig::Steering::Tilt;
            Phone p(cfg, layout);
            CHECK(p.touch.opens_look(400, 200) == look_on);
            p.touch.finger_down(1, 400, 200, 1.0f); // (down: the view ahead)
            p.frame();
            CHECK(p.look.has_value() == look_on && p.race.frame.throttle == 0 && p.race.frame.brake == 0);
            if (look_on) CHECK(std::abs((*p.look)[0]) < 1e-3f && (*p.look)[1] > 0.99f);
            for (const float dx : {60.0f, -60.0f, 150.0f, -150.0f}) { // (sideways both ways, then back over each shoulder)
                p.touch.finger_move(1, 400 + dx, 200, 1.0f);
                p.frame();
                CHECK(p.race.frame.throttle == 0 && p.race.frame.brake == 0 && p.race.stick[2] == 0 && p.race.stick[3] == 0);
                if (look_on) CHECK(p.look && ((*p.look)[0] > 0) == (dx > 0) && ((*p.look)[1] < 0) == (std::abs(dx) > 96));
            }
            const TouchControls::Widget* gas = p.widget("drive.gas");
            CHECK(gas != nullptr);
            if (!gas) return;
            CHECK(p.touch.finger_down(2, gas->x + gas->w / 2, gas->y + gas->h / 2, 1.0f));
            p.frame();
            CHECK(p.race.frame.throttle > 0 && p.race.frame.brake == 0);
            p.touch.finger_up(1);
            p.frame();
            CHECK(!p.look && p.race.frame.throttle > 0);
        }
}
