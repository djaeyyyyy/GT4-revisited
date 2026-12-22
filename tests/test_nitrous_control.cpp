// Nitrous as the engine's extra control (input/player_controls.h kNitrousControl): held on a player's pads, it presses the game's
// own nitrous: directly on the modern layout, through the key the button configuration gives Special on the console's.

#include "test_framework.h"

#include "gt4r/input/player_controls.h"

#include "base/config.h"
#include "input/touch_controls.h"

#include <SDL3/SDL.h>

#include <string>
#include <string_view>

using namespace gt4r;
using namespace gt4r::input;

TEST(input_nitrous_control) {
    register_extra_controls();
    CHECK(gt3r::extra_control_name(kNitrousControl) == "Nitrous");
    gt3r::add_extra_control_default(kNitrousControl, "keyboard", true, "key.B"); // (a key to press here)
    gt3r::add_extra_control_default(kNitrousControl, "keyboard", false, "key.B"); // (and in the menu bindings, the original layout's)
    gt3r::InputManager in;
    in.set_device_filter(0, gt3r::InputManager::kKeyboardOnly);
    const auto press_b = [&in] {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.scancode = SDL_SCANCODE_B;
        in.handle_event(e);
        in.update(1.0 / 60);
    };
    in.update(1.0 / 60);
    CHECK(!nitrous_held(in, 0) && read_player(in, 0, WheelSettings{}).frame.nitrous == 0);
    press_b();
    CHECK(nitrous_held(in, 0) && read_player(in, 0, WheelSettings{}).frame.nitrous == 1);
    // The console's layout (the original race layout): the key the game's own assignment gives Special, R1.
    in.set_race_layout(0, engine_word("original"));
    CHECK(console_layout(in, 0));
    press_b();
    CHECK(read_player(in, 0, WheelSettings{}).frame.nitrous == 1);
    gt3r::clear_extra_controls();
    register_extra_controls();
}

// Its defaults, and that binding it somewhere else leaves the old input alone.
TEST(input_nitrous_rebound) {
    register_extra_controls();
    const gt3r::PadTarget nitrous = gt3r::extra_control(kNitrousControl);
    const auto inputs = [&nitrous](const gt3r::PlayerBindings& b, gt3r::BindingSet s) {
        std::string out;
        for (const gt3r::Binding& x : b.set(gt3r::DeviceKind::Pad, true, s).bindings)
            if (x.target == nitrous) out += x.source_with_options() + ";";
        return out;
    };
    gt3r::PlayerBindings b;
    CHECK(inputs(b, gt3r::BindingSet::Controller) == "pad.rightshoulder;");
    CHECK(inputs(b, gt3r::BindingSet::Keyboard) == "key.F;");
    gt3r::InputSource north;
    CHECK(gt3r::InputSource::parse("pad.north", north));
    CHECK(b.bind(gt3r::DeviceKind::Pad, true, nitrous, north, true));
    CHECK(inputs(b, gt3r::BindingSet::Controller) == "pad.north;");
}

// Custom sets kept from before Nitrous was a control of its own.
TEST(input_nitrous_old_sets) {
    const std::string key = gt3r::extra_control(kNitrousControl).to_string();
    const auto moved = [](const char* text) {
        gt3r::IniDocument ini = gt3r::IniDocument::parse(text);
        translate_config(ini);
        return ini;
    };
    // Never changed: R1 and F, which fired it all along; Down keeps the driving line.
    gt3r::IniDocument ini = moved("[player1.race]\nCross = pad.righttrigger\nDown = pad.dpdown\n[player1.keyboard.race]\nCross = key.W ramp=0.12\n");
    CHECK(ini.get("player1.race", key) == "pad.rightshoulder" && ini.get("player1.race", "Down") == "pad.dpdown");
    CHECK(ini.get("player1.keyboard.race", key) == "key.F" && !ini.get("player1.keyboard.race", "Down"));
    // Bound to a button of the player's: that button alone, the driving line back on the direction buttons.
    ini = moved("[player1.race]\nCross = pad.righttrigger\nDown = pad.leftstick\n");
    CHECK(ini.get("player1.race", key) == "pad.leftstick" && ini.get("player1.race", "Down") == "pad.dpdown");
    // R1 does something else in the set: the direction buttons' Down, as the page showed.
    ini = moved("[player1.race]\nR2 = pad.rightshoulder | pad.south\nDown = pad.dpdown\n");
    CHECK(ini.get("player1.race", key) == "pad.dpdown");
    // Sets already brought up to date, and players without one, stay as they are.
    ini = moved("[input]\nnitrous_control = on\n[player1.race]\nDown = pad.dpdown\n");
    CHECK(!ini.get("player1.race", key));
    ini = moved("[player1]\nrace = modern\n");
    CHECK(!ini.find("player1.race") && !ini.find("player1.keyboard.race"));
}

// The on-screen controls' NOS (the driving layout's extra button set to kNitrousControl): held, it fires the nitrous through
// player 1's overlay, on the modern layout and the console's.
TEST(input_nitrous_touch_button) {
    register_extra_controls();
    gt3r::TouchControls t;
    t.configure({});
    t.set_extra_button(int(kNitrousControl), "NOS");
    t.set_layout(gt3r::TouchLayout::Driving);
    t.note_touch();
    const gt3r::TouchControls::Widget* nos = nullptr;
    for (const auto& w : t.widgets())
        if (std::string_view(w.key) == "drive.extra") nos = &w;
    CHECK(nos && nos->label == "NOS");
    if (!nos) return;
    gt3r::InputManager in;
    in.set_device_filter(0, gt3r::InputManager::kKeyboardOnly);
    t.update(1.0 / 60, 0);
    in.set_overlay(0, t.pad());
    in.update(1.0 / 60);
    CHECK(!nitrous_held(in, 0) && read_player(in, 0, WheelSettings{}).frame.nitrous == 0);
    CHECK(t.finger_down(1, nos->x, nos->y, 1.0f));
    t.update(1.0 / 60, 0);
    in.set_overlay(0, t.pad());
    in.update(1.0 / 60);
    CHECK(nitrous_held(in, 0) && read_player(in, 0, WheelSettings{}).frame.nitrous == 1);
    in.set_race_layout(0, engine_word("original"));
    in.update(1.0 / 60);
    CHECK(read_player(in, 0, WheelSettings{}).frame.nitrous == 1);
    t.finger_up(1);
    t.update(1.0 / 60, 0);
    in.set_overlay(0, t.pad());
    in.update(1.0 / 60);
    CHECK(!nitrous_held(in, 0));
}

// The on-screen controls' CAM (drive.camera, R1 on their pad): the race's Change view on the modern layout and the original's,
// where R1 itself is Nitrous; never the nitrous.
TEST(input_touch_camera_button) {
    register_extra_controls();
    gt3r::TouchControls t;
    t.configure({});
    t.set_layout(gt3r::TouchLayout::Driving);
    t.note_touch();
    const gt3r::TouchControls::Widget* cam = nullptr;
    for (const auto& w : t.widgets())
        if (std::string_view(w.key) == "drive.camera") cam = &w;
    CHECK(cam && cam->button == gt3r::PadButton::R1);
    if (!cam) return;
    gt3r::InputManager in;
    in.set_device_filter(0, gt3r::InputManager::kKeyboardOnly);
    // A frame of the app's: the controls' pad, CAM taken off it, player 1's overlay; the race adds Change view for CAM.
    bool camera = true;
    const auto frame = [&] {
        t.update(1.0 / 60, 0);
        gt3r::PadState pad = t.pad();
        camera = take_touch_camera(t, pad);
        in.set_overlay(0, pad);
        in.update(1.0 / 60);
        RaceInput r = read_player(in, 0, WheelSettings{});
        if (camera) r.views |= RaceInput::kPlayView;
        return r;
    };
    RaceInput r = frame();
    CHECK(!camera && r.views == 0);
    CHECK(t.finger_down(1, cam->x, cam->y, 1.0f));
    for (const char* layout : {"modern", "original"}) {
        in.set_race_layout(0, engine_word(layout));
        r = frame();
        CHECK(camera && r.views == RaceInput::kPlayView && r.frame.nitrous == 0);
        CHECK(!in.pad(0).down(gt3r::PadButton::R1));
    }
    t.finger_up(1);
    r = frame();
    CHECK(!camera && r.views == 0);
    // Over the menus the pad's R1 stays R1.
    t.set_layout(gt3r::TouchLayout::Menu);
    t.update(1.0 / 60, 0);
    bool held = false;
    for (const auto& w : t.widgets())
        if (std::string_view(w.key) == "menu.r1") held = t.finger_down(2, w.x + w.w / 2, w.y + w.h / 2, 1.0f);
    t.update(1.0 / 60, 0);
    gt3r::PadState pad = t.pad();
    CHECK(held && !take_touch_camera(t, pad) && pad.down(gt3r::PadButton::R1));
}
