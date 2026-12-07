#pragma once
// A race as the race world keeps it to run it again (docs/formats/race_flow.md "Saved replays"): what the race was built from
// (the set-up, the entries' overrides, the players' choices, B-spec's commands, whether the computer drove the player's car)
// and its log (race/race_log.h: every step's inputs and every change made between steps), with each car's place at the log's
// end to check a run of it against. A replay restarts the race from it and steps it by the log.

#include "gt4r/app/race_world.h"
#include "gt4r/race/race_log.h"

#include <optional>
#include <utility>
#include <vector>

namespace gt4r {

struct WorldRecord {
    WorldSetup setup; // its play list not kept: the music is the replay's own
    std::vector<std::optional<WorldEntry>> overrides;
    std::vector<RaceWorld::PlayerChoice> choices;
    std::vector<std::pair<int, bool>> commands; // B-spec's pace and overtake for each car, kept for a restart
    bool computer_player = false;
    Bytes log;
    u32 steps = 0;
    std::vector<race::Vec3> end; // each car's place after the log's last step

    // The layout's version: a record of another is refused (its race would not run the same).
    static constexpr u32 kVersion = 1;
    Bytes encode() const;
    // Throws FormatError.
    static WorldRecord decode(ByteSpan b);
};

} // namespace gt4r
