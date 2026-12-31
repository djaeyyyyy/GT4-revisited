#pragma once
// A run kept for showing again (Save Replay): the course, the cars, and the race's record (the race world's log: its set-up
// and every step's inputs and changes), from which the race is built again and run to the same states. "GT4RRPL2", then a
// deflated body (docs/formats/race_flow.md "Saved replays"). Files that kept the cars' states instead ("GT4RRPL1") are
// refused (ReplayTooOld).

#include "gt4r/base/types.h"
#include "gt4r/race/simulation.h"
#include <optional>
#include <string>
#include <vector>

namespace gt4r::race {

// A replay file of the states' layout, which this version does not play.
struct ReplayTooOld : FormatError {
    using FormatError::FormatError;
};
inline constexpr const char* kReplayTooOld = "This replay was saved by an older version and cannot be played.";

struct ReplayFile {
    struct Car {
        std::string label; // the car database's label
        u32 paint = 0;
    };
    std::string course;  // the course file's name
    std::string sequence, race; // what was run ("single_race", the event's label)
    int laps = 0;
    std::vector<Car> cars;
    // The game it was run in (a tagged section "GAME"; empty in a file that does not say).
    static constexpr const char *kGt4 = "gt4", *kPrologue = "prologue";
    std::string game;
    // The Replay Theater's row (a tagged section "INFO" after "GAME", "PICT" the picture; the steps are in the record's
    // section): the title the player gave, the run's time (0: none), whether the B-spec driver drove it, the race's mode
    // by the program's name (0x6A0020: "GTMODE_EVENT_RACE") and its number within it (-1 none), and a 64 x 64 picture
    // (RGBA8; empty: none).
    std::string title, mode;
    int submode = -1;
    u32 time_ms = 0;
    bool bspec = false;
    std::vector<u32> picture;
    std::vector<std::pair<u32, Bytes>> other; // the sections this reader does not know, kept

    // The program's own recording of the run (race/race_recording.h: a card's replay file), in a section "RPLD".
    static constexpr u32 kRecording = 0x444C5052;
    const Bytes* recording() const { return section(kRecording); }
    // The race's record (app/world_record.h), in a section "WREC": what the replay plays.
    static constexpr u32 kWorldRecord = 0x43455257;
    const Bytes* world_record() const { return section(kWorldRecord); }
    const Bytes* section(u32 tag) const {
        for (const auto& [t, b] : other)
            if (t == tag) return &b;
        return nullptr;
    }

    // Whether it is Prologue's run. A file that does not say: Prologue's have no title (its menus save them without the page that
    // gives one) nor the program's own recording.
    bool of_prologue() const { return game.empty() ? title.empty() && !mode.empty() && !recording() : game == kPrologue; }

    Bytes encode() const;
    // Throws FormatError (ReplayTooOld: a file of the states' layout).
    static ReplayFile decode(ByteSpan file);
    // What a file says before its picture and its recordings (course, race, cars, game, title, mode, time), from its first
    // kStartBytes alone (all of a shorter file); `file_size` the whole file's. Throws where the file's first 16 bytes make
    // decode throw. nullopt: those bytes do not say, only the whole file does (a file without its game that may hold a
    // recording, longer texts, a section not known, bytes that do not inflate). Damage further on is not found: decode does that.
    static constexpr size_t kStartBytes = 4096;
    static std::optional<ReplayFile> decode_start(ByteSpan first, u64 file_size);
    // A file of this layout or of the states' (which decode refuses).
    static bool is_replay(ByteSpan d);
};

} // namespace gt4r::race
