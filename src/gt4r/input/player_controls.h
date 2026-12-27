#pragma once

// A player's devices as the race reads them: the shared engine's input layer (SDL's gamepads, wheels and the keyboard on a
// virtual DualShock 2) turned into what Gran Turismo 4's controller makes of a game port (race_input.h).
//
// Two layouts, presets the player chooses ([player1] race in config.ini), and Custom once a race control is bound otherwise:
// - "modern" (the default): triggers accelerate and brake, the buttons as the engine's modern race layout has them, or as
//   the player binds them in Controls.
// - "original": the pad as the console's DualShock 2, its buttons doing what a new game's Key Configuration has them do.
// A steering wheel is the console's Driving Force Pro (or a GT FORCE), its buttons as a new game has them, either way.
// The Key Configuration a saved game keeps is never read: the buttons are Controls' to set.
// What differs from the console, here: the sticks' fineness and dead zone, the triggers' travel, a wheel's rotation.

#include "gt4r/input/race_input.h"
#include "input/input_manager.h"

// The engine's extra controls (binding targets beyond the virtual pad's 16 buttons): Nitrous is one.
#include "input/extra_controls.h"

#include <array>
#include <optional>

namespace gt3r {
class IniDocument;
class TouchControls;
} // namespace gt3r

namespace gt4r::input {

// [wheel] in config.ini: which of the console's wheels a steering wheel is (3 the Driving Force Pro, whose 900 degrees turn
// the road wheels directly; 2 the Driving Force, whose 200 degrees ask for a lock that depends on the speed), and how far it
// turns lock to lock, in degrees, as set in its own driver.
struct WheelSettings {
    u8 wheel = 3;
    float rotation = 900;
    static WheelSettings load(const gt3r::IniDocument& ini);
    void save(gt3r::IniDocument& ini) const;
};

// Nitrous (the game's Special: the nitrous of a car that has it) as an extra control of the engine's: bound on any device, and by
// default on a pad's R1, a keyboard's F and a wheel's R2 button (joy.button6 on the usual USB wheels), where the Driving Force Pro's own layout has it. Pressed,
// it presses the key the player's button configuration gives Special (the Driving Force Pro's R2, the Driving Force's R1, the
// DualShock 2's R1), so the game reads it as its own.
constexpr size_t kNitrousControl = 0;
// Named and given its default; before the bindings are loaded.
void register_extra_controls();
// The control held on the player's pads.
bool nitrous_held(const gt3r::InputManager& input, int player);

// The original layout's buttons as Custom race controls: an edit of a race control under "original" makes the custom race
// sets from the menu bindings, each going to the race control that does what its pad button or stick does in the original
// layout (a new game's DualShock 2 configuration, read through modern_input's meanings): R1's inputs to Nitrous, the right
// stick's up and down halves to the pedals, Select's to Change view; an input whose button does nothing there is dropped.
// Start pauses either way. Before the bindings are loaded.
void register_original_race_copy();
std::vector<gt3r::Binding> original_race_copy(const gt3r::Binding& menu);

// The on-screen driving controls' CAM (drive.camera), which presses R1 on their pad: held, R1 is taken off `pad` (their pad,
// before it goes to player 1's) and the answer is true, for the race to read as Change view (RaceInput::kPlayView) on every
// layout. R1 is Change view on the modern layout only: Nitrous on the original's, and with a steering wheel the wheel's R
// button, which a new game's configuration makes shift up.
bool take_touch_camera(const gt3r::TouchControls& controls, gt3r::PadState& pad);
// Their REAR (drive.look), which presses L1, the same way: the race's Look back (RaceInput::kBackView) on every layout, held.
bool take_touch_look_back(const gt3r::TouchControls& controls, gt3r::PadState& pad);
// Their look around (a finger on the open screen), which points their pad's right stick: taken off `pad` and returned (x right,
// y ahead, as RaceInput::stick's right stick), for the race to turn the view by on every layout. The original layout's right
// stick accelerates and brakes, so it never reaches the player's pad. nullopt: no finger looks around.
std::optional<std::array<float, 2>> take_touch_look(const gt3r::TouchControls& controls, gt3r::PadState& pad);

// Whether the player's pad is read as the console's (above).
bool console_layout(const gt3r::InputManager& input, int player);

// The controller's answer for a player this frame.
RaceInput read_player(const gt3r::InputManager& input, int player, const WheelSettings& wheel, Mode mode = Mode::Drive);

// Its parts, on the engine's pads: `menu` the console's buttons, `race` the race layout's (gt3r::race_action_name).
GamePort pad_port(const gt3r::PadState& menu, const gt3r::PadState& race);
GamePort wheel_port(const gt3r::PadState& menu, const gt3r::PadState& race, const WheelSettings& wheel);
RaceInput modern_input(const gt3r::PadState& menu, const gt3r::PadState& race);
// Mouse steering's pedals on the console's layout (pad_port's buttons are the menu pad's; the engine merges the mouse into the
// race pad alone): the race pad's Cross presses the keys `config` gives Accel and its Square those of Brake, as far as it is
// pressed (a button the port already has fully pressed stays so).
void press_mouse_pedals(GamePort& port, const gt3r::PadState& race, const PortConfig& config);

// The config's own words: [player1] race = original / modern, rumble = auto / modern / original, [ffb] wheel_mode =
// auto / modern / original. The engine's "gt3" in each is its word for the original's.
std::string engine_word(std::string_view word);
std::string our_word(std::string_view engine);
// Those words of a config as the engine reads them, and binding sets from before Nitrous was a control of its own brought up to
// date; call before InputManager::load.
void translate_config(gt3r::IniDocument& ini);
// The input layer's settings into a config, in those words.
void save_config(const gt3r::InputManager& input, gt3r::IniDocument& ini);

} // namespace gt4r::input
