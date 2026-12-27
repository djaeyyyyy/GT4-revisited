#pragma once

// Who races: a race request's grid (the player's car and the opponents) and the computer drivers' pace
// for its event (docs/specs/ai.md "Who races").

#include "gt4r/base/program_random.h"
#include "gt4r/formats/db/race_events.h"
#include "gt4r/menu/game.h"
#include "gt4r/sim/ai/drivers.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace gt4r::sim::ai {

struct GridEntry {
    std::string car;     // GENERIC_CAR label
    int paint = -1;      // -1: the race chooses
    std::string parts;   // DEFAULT_PARTS label of its parts ("": as sold)
    std::string param;   // DEFAULT_PARAM label of its settings ("": as sold)
    std::string enemy;   // the ENEMY_CARS label it was drawn as ("": the player's or a script's)
    bool player = false;
    bool scripted = false; // one of the opponents the scripts chose, over the place's pool car
};

// The race's random numbers (the generator word at 0x621AE8): 0x12345678 from the program's start (its static set-up
// 0x3BB7E8 with 0x5792D8), each step x' = 17 x + 0x11 (0x579330) giving x' ^ (x' turned by 16 bits), as a number in
// [0, 1) by 0x578598 (its leading one's exponent, the value's bits after the next one as the fraction). Only the race's
// set-up draws from it: the opponents from an event's pool (RaceInformation::vf15, one a place) and the paints the race
// chooses (0x40AA48, one a candidate tried), so its word is 0x12345678 advanced by every such draw since the start.
// The online public test's gives another number of the same word (ProgramRandom::crc).
class RaceRandom {
public:
    static constexpr u32 kStart = 0x12345678;
    explicit RaceRandom(u32 state = kStart, bool online_test = false) : random_{state, online_test} {}
    u32 state() const { return random_.s; }
    void set_online_test(bool on) { random_.crc = on; }
    bool online_test() const { return random_.crc; }
    u32 bits() { return random_.step(); }
    gt3r::ee::F next() { return gt3r::ee::F::raw(random_.next01_bits()); }

private:
    ProgramRandom random_;
};

// The program's one generator, kept for the whole run (from RaceRandom::kStart).
RaceRandom& race_random();

// The pace settings of an event's row.
Pace pace_for(const db::RaceEvent& e);

// The opponents the scripts chose: the entry table's places 1 to overwrite_enemy_num (entry 0 is the player's), those with a
// car ("" and "nil" none). None when overwrite_enemy_num is 0, as an event page sets it: the table may still hold an earlier
// race's entries. With `places` (the race's grid, the player's car included) only the places before it: the race takes
// entries 1 to min(overwrite_enemy_num + 1, its cars) - 1 (0x110938; 0x10D448 in the online public test's program), so Spec II's
// two-car Event Synthesizer race (eventgen_2car_0000, a grid of 2) runs one opponent of the five its scripts chose.
std::vector<size_t> scripted_entries(const menu::RaceRequest& request, int places = 0);
// The cars a race takes, the player's included: a Gran Turismo mode event (solo_event) its row's grid (+0x3E) and at most
// the course's most cars (COURSE +0x11, of the course the race runs on); Arcade's race and practice the row's grid and at
// most the scripts' max_entry; any other race its row's grid (the request's max_entry when the row has none). (The online
// public test's program: 0x10FD40, 0x10E100, 0x1129A0.) No event row's grid passes its own course's most cars on the US
// disc, the online public test's or Spec II's: the bound counts when the scripts choose the course (the Event Synthesizer).
// Port extension: a mod event's own grid and a Quick Race custom request (max_entry above six) may hold up to kMaxRaceCars.
int grid_places(const db::RaceEvents& events, const db::RaceEvent& e, const menu::RaceRequest& request);

// The grid of a race request, in grid order, the player's car last. The race draws every opponent place from the event's
// pool (request.race; grid_places less one), RaceInformation::vf15's draw: per place, the generator's number x the pool's
// size (truncated) and on to the next entry not drawn yet (every entry: none left out, 0x448C10 answering 0 in this
// program); once all are drawn, the entry the number falls on. The online public test's program (and so Spec II's,
// `skip_player_car`) first counts every pool entry of the player's car as drawn (0x282E90, the car of the race's slot 0:
// ✔ Spec II's MR Challenge from the generator word 0x22222222 with the NSX Type R '02 on PCSX2). Then the opponents the
// scripts chose (scripted_entries) take the first places in their order (0x110938, 0x10D448): the places past them keep
// the pool's cars, as when the Event Synthesizer finds fewer opponents than the course takes. Without a pool, only those.
// `drawn`, when given, gets the grid as drawn from the pool before the scripts' opponents took their places (the player
// last): the race's paint choice runs on that grid (grid_equipment).
std::vector<GridEntry> grid_for(const db::RaceEvents& events, const menu::RaceRequest& request, RaceRandom& random,
                                bool skip_player_car = false, std::vector<GridEntry>* drawn = nullptr);
// The same from a generator word of `seed` (0: the program's start).
std::vector<GridEntry> grid_for(const db::RaceEvents& events, const menu::RaceRequest& request, u32 seed);

// `places` entries drawn from a pool as RaceInformation::vf15 draws a race's places (grid_for), in the order drawn; the
// pool's entries of `skip_car` counted as drawn first. An empty pool spends a number per place and leaves it without a car.
std::vector<GridEntry> draw_pool(const std::vector<db::Opponent>& pool, int places, RaceRandom& random, const std::string& skip_car = {});
// An event's Preview (the sequence race_view: a RaceArcadeDemo, whose information has no player's car): every place of the
// event's grid (its row's +0x3E) drawn from its pool, the place a player's car would take (place 0) drawn first (vf16 from
// place 0, where a race with the player's car draws from place 1). The race then puts place 0 last on the grid (0x2869B0),
// as it puts the player's car: places 1 .. last are the grid from the front.
std::vector<GridEntry> preview_grid(const db::RaceEvents& events, const db::RaceEvent& event, RaceRandom& random);

} // namespace gt4r::sim::ai
