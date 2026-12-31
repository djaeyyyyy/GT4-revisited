#pragma once
// How a saved replay's race started, read back from its record (docs/formats/race_flow.md "Saved replays"): the file does not
// name the start, but the log's first step holds the hold's length, and the steps at which the player's car was let go.

#include "gt4r/base/types.h"
#include "gt4r/race/race_flow.h"
#include "gt4r/race/start_rule.h"

namespace gt4r::race {

struct ReplayStart {
    StartType type = StartType::None;
    int seconds = 0;        // for StartType::Given
    int hand_over_step = -1; // a free run's hand-over: the step (from 1) its player's car was let go in (-1: none)
    int release_step = -1;  // the first step (from 1) after which the player's car is let go by the log (-1: never)
};

// From the race's log, its conductor and the player's entry (the start's speed, m/s, and its kind: WorldEntry), at the race's
// steps a second. It reads the log only as far as the start; throws FormatError where that part is malformed.
ReplayStart replay_start(ByteSpan log, Conductor conductor, float start_speed, int start_kind, int steps_a_second = 60);

} // namespace gt4r::race
