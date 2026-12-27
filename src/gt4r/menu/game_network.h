#pragma once

// main::network (the program's MNetwork, 0x1E9A40) as a console whose session library is not started: the game's LAN
// Battle pages are not run; Arcade's Multi-LAN Race asks for the `network` project, which the app's online lobby
// (app/online.h) answers (Runtime::network_adaptor: the adaptor there). docs/specs/net.md "The app's lobby".
// And what that lobby reads of the menus' game: the race's rules from the game's options, the saved game's garage cars
// and the player's steering aids.

#include "gt4r/menu/game.h"
#include "gt4r/net/car_choice.h"
#include "gt4r/net/online_race.h"

#include "gt4r/script/vm.h"

#include <string>
#include <vector>

namespace gt4r::menu {

class Runtime;

// The MNetwork object.
script::Value make_network(Runtime& rt);

// The race's settings as the 2-Player Battle's options give them (getBattleSettingRace, 0x161F28).
net::RaceRules rules_from_options(const GameState& g);

// A garage car of the game as an online race takes it: with its parts, settings and condition, in its paint.
struct GarageChoice {
    int slot = -1;
    net::CarChoice choice;
    std::string wheel; // the fitted rim for local previews, resolved from the active sheet already in choice
};
std::vector<GarageChoice> garage_choices(Runtime& rt);
// The player's steering aids from the game's options (the aid's kind, active steering) on `c`.
void driving_aids(const GameState& g, net::CarChoice& c);
// GT Mode normally reads these when its project opens. Online can start without ever visiting it.
net::SpecIIAssists spec_ii_assists(const GameState& g);

// Arcade's Multi-LAN Race asked for without Arcade's pages (the home screen's Online battle): the boot project started for
// its onLoad (a new game's open cars, courses and favorites), the saved game loaded (saves of the app's own), then the
// project `network` with the argument "LAN" asked for, as the arcade's GameRoot asks for it when the icon is chosen, and the
// menus ended. The app's online lobby then answers it.
void ask_for_lan_battle(Runtime& rt);

} // namespace gt4r::menu
