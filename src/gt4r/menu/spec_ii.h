#pragma once

// Gran Turismo 4 Spec II's own program module (docs/formats/spec_ii.md): the calls it adds to the game object and the switches they
// set, which the program keeps until it ends. The scripts keep the player's choices in the save's options (`entrance_addr`,
// "vm=..;c=..;g=..;tm=..") and make the calls again at every start.

#include "gt4r/base/types.h"
#include "gt4r/race/spec_ii_switches.h"

namespace gt4r::menu {

class Runtime;
struct Object;

using SpecIISwitches = race::SpecIISwitches;

// Whether the menus are Spec II's (its data scripts are on the disc).
bool is_spec_ii(Runtime& rt);

// Adds the calls to the game object; nothing on another disc.
void install_spec_ii(Runtime& rt, Object& game);

} // namespace gt4r::menu
