// Nitrous as the engine's extra control (input/player_controls.h kNitrousControl): held on a player's pads, it presses the game's
// own nitrous: directly on the modern layout, through the key the button configuration gives Special on the console's.

#include "test_framework.h"

#include "gt4r/input/player_controls.h"

#include "input/touch_controls.h"

#include <SDL3/SDL.h>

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
