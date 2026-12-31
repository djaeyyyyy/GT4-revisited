#pragma once

// The grid of a race's own pages (Arcade's single race, an event's and a championship's before and after the race, a mission's after
// it, a practice's) for more cars than the six rows of their layouts (ours). The pages' scripts fill, color, slide in and hide as many rows as MQuickWork has entries
// (Grid1, Grid2, ...): the rows past the sixth are added, and a page shows them six at a time in turn (places 1 to 6, 7 to 12, ...).

#include "gt4r/menu/race_natives.h"
#include "gt4r/menu/runtime.h"

namespace gt4r::menu {

constexpr double kGridTurn = 4, kGridTurnShort = 2.5; // seconds each six places are shown (with more than two turns)

// Before the project's script runs: the rows past the sixth, copies of it with their own numbers, on each page that has the six;
// QuickWork::page_rows tells the scripts how many there are. Nothing for a field of six or fewer.
void add_grid_rows(LiveWidget& project, QuickWork& work);

// After quick-arcade loads, direct the popup and its grid update to the player's starting place.
void set_quick_tune_row(script::Vm& vm, const QuickWork& work);

// Each picture: the six rows of the turn at `seconds` since the page opened where the layout has them, sliding in from the right
// as the page's own do; the others below the screen (the script shows and hides all of them by `visible`, under its windows).
void turn_grid_rows(Runtime& rt, double seconds);

} // namespace gt4r::menu
