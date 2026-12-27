#pragma once

// Gran Turismo 4's suspend checkpoint chunks: the GT4SUSP1 container's format and the codecs of its small metadata
// chunks. The outer container (magic, directory, compression, CRCs) and the bounded Writer/Reader are the shared
// engine's (sim/exact/suspend_container.h, sim/exact/suspend_chunks.h); what is Gran Turismo 4's own here is the
// container's identity, the feature flags and the GLCH launch/career shell, whose schema is versioned as a whole.
//
// docs/formats/suspend.md is the format's specification.

#include "gt4r/base/types.h"
#include "gt4r/formats/replay/demonstration.h"
#include "gt4r/race/license_rules.h"
#include "gt4r/race/simulation.h"
#include "gt4r/race/spec_ii_switches.h"
#include "gt4r/sim/session.h"
#include "sim/exact/suspend_chunks.h"
#include "sim/exact/suspend_container.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace gt4r::sim::suspend {

namespace xs = gt3r::sim::exact::suspend;

// Gran Turismo 4's container: its own start and end marks, and the chunks that may be large (a long race's canonical
// log, the snapshot, a visit's best run and ghost), up to 1 GiB each decoded: a 24-hour race's log is about 70 MB with
// the player's car in B-spec or driven by the computer, about 330 MB driven with an analog stick or wheel. Compressed,
// the file stays within the container's 256 MiB.
inline constexpr std::array<xs::ChunkTag, 4> kGt4LargeChunks = {xs::tag("GRCP"), xs::tag("GSNP"), xs::tag("GBRN"), xs::tag("GGHO")};
inline constexpr u64 kGt4LargeChunkBytes = 1ull << 30;
inline constexpr xs::ContainerFormat kGt4Container{{'G', 'T', '4', 'S', 'U', 'S', 'P', '1'},
                                                   {'G', 'T', '4', 'S', 'E', 'N', 'D', '1'},
                                                   kGt4LargeChunks,
                                                   kGt4LargeChunkBytes};

// GCTX's feature flags: what the race uses, so a reader knows before decoding the snapshot.
constexpr u32 kFeatureFuel = 1u << 0;        // the race counts fuel (its tank filled at the start)
constexpr u32 kFeatureTireWear = 1u << 1;    // the race's wear rules on
constexpr u32 kFeaturePitStops = 1u << 2;    // the race has pit stops
constexpr u32 kFeatureBspec = 1u << 3;       // a B-spec driver drives or drove the player's car
constexpr u32 kFeatureRollingStart = 1u << 4;
constexpr u32 kFeatureLicense = 1u << 5;     // a license test's run (cones, the stop rules)
constexpr u32 kFeatureMission = 1u << 6;
constexpr u32 kFeatureMachineTest = 1u << 7;
constexpr u32 kFeatureQualify = 1u << 8;     // a championship's free qualify
constexpr u32 kFeatureModCourse = 1u << 9;   // a mod course (its weather's clock in the snapshot)
constexpr u32 kFeatureModEvent = 1u << 10;   // a mod event's race (its record in the career hash)
constexpr u32 kFeatureGhost = 1u << 11;      // a visit's best run or ghost rides along (GBRN / GGHO)
constexpr u32 kFeaturePhotoDrive = 1u << 12;
constexpr u32 kFeatureChampionship = 1u << 13;
constexpr u32 kFeatureTimeTrial = 1u << 14;
constexpr u32 kKnownFeatureFlags = 0x7fff;

// The screen reads distances and race position from the preceding step. The judge
// counts contacts one step after they occur, separately from its running total.
struct JudgeState {
    u8 wrong_way = 0;
    u32 wrong_prev = 0xBF800000, judge_v = 0xBF800000, goal_prev = 0xBF800000; // float bits, -1 for no reading
    u32 place = 0;
    u32 pending_cones = 0;
    race::LicenseProgress progress;

    bool operator==(const JudgeState&) const = default;
};

// GLCH version 3: how the race was asked for (the menus' RaceRequest and what a launch draws or chooses), what the
// race screen itself counts beyond the race's exact state, and the saved game the race belongs to. A resume starts the
// race through the same launch as the race it was and settles the launch's choices from this chunk, so the finish goes
// the way of any finish: result, prize, mileage, wear, records. Numeric fields use the request's signed shapes; float
// and double facts are their exact IEEE bit patterns. Text is valid UTF-8, never the disc's own encoding.
struct LaunchShell {
    // ---- the launch (menu::RaceRequest and what the screen's launch drew or chose) ----
    std::string sequence;   // "single_race", "time_trial", "license", "freerun", "practice", "championship", ...
    std::string course;     // course_code, as the request has it ("" when the event's row supplies it)
    std::string race;       // race_code ("" none)
    std::string game;       // game_code
    std::string car;        // the player car's label
    s32 paint = 0;
    s32 laps = 0;
    std::string difficulty = "NORMAL";
    s32 enemy_level = 0;
    s32 max_entry = 6;
    s32 overwrite_enemy_num = 0;
    s32 assist_type = 0, assist_asm = 0, assist_tcs = 0;
    s32 manual = 0;
    s32 vibration = 1;
    s32 tire = 0;
    std::string tire_type = "medium";
    std::vector<std::string> entries;       // the entry table, entry 0 the player's
    std::vector<s32> entry_paints;
    std::vector<std::string> entry_enemies; // an ENEMY_CARS row's label an entry was set to ("" none)
    std::string car_enemy;
    s32 garage_slot = -1; // the car one of the garage's (-1: picked by its label)
    // The player's and each opponent's equipment sheets (the 0x178 bytes of the active sheet; empty: as sold), a fitted
    // wing's and wheel's labels ("" none) and each entry's condition block (0x20 bytes; empty: the program's default).
    // In canonical entry order, so the resume builds exactly the cars that ran.
    std::vector<Bytes> entry_equipment;
    std::vector<std::string> entry_wings, entry_wheels;
    std::vector<Bytes> entry_conditions;
    // The launch's own choices, drawn or read when the race was set up: the grid places by entry (the drawn order or a
    // championship's computed one), the player's place on it, and whether the computer drives the player's car (B-spec
    // or a qualifying spectate).
    std::vector<s32> grid_slots;
    s32 player_slot = -1;
    u8 computer_player = 0;
    u8 is_quick_race = 0;  // a Quick race launch: nothing goes into the game's save
    u8 qualify = 0;        // a championship's free qualify run (the grid by its times)
    u8 spectator = 0;      // the player watches (B-spec): no record of his own driving
    // A license test's: the test's own start place on the course (a road section), the targets (ms) and the rules byte.
    s32 license_section = -1;
    std::array<s32, 3> license_targets{0, 0, 0};
    // A machine test's kind (0 none: 1 the 0-400 m, 2 the 0-1000 m, 3 the top speed) and a mission's own facts the
    // launch settles (the start delays per place, seconds x 60; empty: none).
    s32 machine_test = 0;
    std::vector<s32> start_delays;
    // The race's laps and time limit (minutes, 0 none) as the launch settled them.
    s32 limit_minutes = 0;
    // ---- the screen's shell: what it counted of the run so far, beside the exact race ----
    u32 shown_steps = 0;       // the steps of the run shown (the results' and the HUD's own clock)
    u32 ran_steps = 0;         // the steps since the start signal
    s32 hand_over_step = -1;   // a rolling start's hand-over step (-1 none yet)
    u8 player_was_held = 0;    // the player's car was held to the rolling start's pace
    u64 distance_bits = 0;     // the player's car's distance covered (m, double bits)
    u64 bspec_distance_bits = 0; // and how much of it the B-spec driver drove
    s32 bspec_pace = 3;        // the B-spec driver's pace level as commanded (1 .. 5)
    u32 overtake_steps = 0;    // steps the overtake button has been down
    u32 bspec_start_valid = 0; // bspec_start holds the driver's record at the run's start
    std::array<u8, 0x40> bspec_start{};
    u32 top_speed_bits = 0;    // the visit's top speed (float bits; a machine test's machine_speed)
    u64 license_line_bits = 0xBFF0000000000000ull; // a license test's: the clock at the line (ms, double bits; -1 none)
    u32 machine_speed_bits = 0;
    u8 machine_line = 0;       // the machine test's finish line taken
    JudgeState judge;
    // The laps the screen counted for the player (ms each), the step the current lap began on, the best lap's
    // steps (begin, end), and the first lap's start.
    std::vector<u32> laps_ms;
    u32 lap_begin_step = 0;
    u32 best_lap_begin = 0, best_lap_end = 0;
    u32 lap_first = 0;
    // A solo visit's best run and its ghost: their times (ms, -1 none). Their runs are GBRN and GGHO.
    s64 best_run_ms = -1, ghost_ms = -1;
    // The visit's fastest times over its runs (ms, -1 none): the player's best lap and any car's fastest lap.
    s64 session_best_lap_ms = -1, session_fastest_lap_ms = -1;
    // ---- the saved game the race belongs to (empty shell for a race without one) ----
    u8 career_linked = 0;   // a GT Mode sequence, or an arcade race in a garage car
    u8 base_save_existed = 0;
    u8 save_layout = 0;     // save::Layout: 0 US/Europe, 1 Japan, 2 OnlineTest (including Spec II)
    std::string save_card_id;  // the card/folder the game is saved in
    u32 garage_key = 0, garage_serial = 0;
    // The save on disk at the launch and the live game at the capture, each hashed over the canonical scoped
    // projection (race/suspend_career.cpp): arcade-only progress left out, so an arcade race in between neither
    // blocks the resume nor is undone by it.
    std::array<u8, 32> base_career_sha256{};
    std::array<u8, 32> capture_live_career_sha256{};
    // The scoped in-memory career delta at the capture: what the live game had changed since the save on disk (the
    // championship's series state, the race session, the riding car's condition). Canonical records, never a whole
    // GameState dump; empty when the live game matched the disk.
    Bytes career_delta;
    // A championship's series state (GameState::Series): the label, the rounds run and count, each entrant's car,
    // paint and points; and the between-race suspended block as the save keeps it.
    std::string series_label;
    s32 series_races_run = 0, series_race_count = 0;
    std::vector<std::string> series_entrants;
    std::vector<s32> series_entrant_paints, series_entrant_points;
    std::string suspended_racecode;
    s32 suspended = 0, suspended_session = 0;
    Bytes championship_rest;
    // GameState::RaceSession as the race was entered: the visit's best place, the sequence, the license state and the
    // course's visit kind.
    s32 session_best_place = -1;
    std::string session_sequence;
    u8 license_open = 0;
    u32 license_day_type = 0, license_day_word = 0;
    u64 license_day_code = 0;
    s32 license_best = -1;
    s32 session_course_kind = 0;
    u64 session_course_code = 0;
    // The B-spec book and the course's marks the run's driver started from (the result writes back over exactly these).
    std::array<u16, 3 * 64> bspec_book{};
    std::array<u8, 8> bspec_course_marks{};
    u8 bspec_course_known = 0;
    // The event page uses the original lap count to scale prizes. `laps` above is the count the race actually runs.
    s32 menu_laps = -1;
    std::optional<race::SpecIISwitches> spec_ii;
    // The route back to the event, including the copy the menus made for the next save.
    std::vector<std::string> menu_stack;
    std::string menu_project, menu_page, menu_widget, next_project, next_arg;
    s32 saved_menu_depth = -1;
    Bytes saved_menu_stack;
    // The list itself belongs to the player's options. Keep the progress of the race's current round.
    s32 playlist_position = 0;
    Bytes playlist_played;
};

Bytes encode_launch_shell(const LaunchShell& v);
LaunchShell parse_launch_shell(ByteSpan bytes);

// GBRN version 1: a solo visit's BestRunRecord (total time and sector times, -1 unset).
struct BestRunChunk {
    s64 total_ms = -1;
    std::vector<s64> sections;
    std::vector<s64> current_sections;
    bool operator==(const BestRunChunk&) const = default;
};

Bytes encode_best_run(const BestRunChunk& v);
BestRunChunk parse_best_run(ByteSpan bytes);

// GGHO version 2: a solo visit's best-lap ghost (exact solo Session snapshot in GSNP bytes plus the recorded frames,
// per-step driver/pit context, held start inputs, moment, car record, and split times).
struct GhostLapChunk {
    Bytes seed_snapshot; // GSNP payload of the 1-car solo Session captured at the lap crossing
    std::vector<race::PadRecord> frames;
    s64 ms = -1;
    std::vector<s64> sections;
    replay::RecorderState moment{};
    Bytes record;
    std::vector<Session::Given> given;
    u8 from_line = 0;
    s64 release_at = -1;
    std::vector<race::CarInput> held;
    Bytes license_run; // the whole best run for Online's license replay, including its countdown
};

// A visit can have both a saved opponent and a new lap being recorded. During playback a second
// solo snapshot holds the ghost's current position and driver so a resume need not replay the lap.
struct GhostChunk {
    std::optional<GhostLapChunk> best, current;
    Bytes playing;
    u32 at = 0;
    s32 counter = 0, counter_at_start = 0;
    float start_v = 0;
    u8 pit_flags = 0;
    bool enabled = true, shown = true, pads = true, held = false;
};

Bytes encode_ghost(const GhostChunk& v);
GhostChunk parse_ghost(ByteSpan bytes);

// The small chunks' codecs are the engine's (Identity, Context, ResumeMetadata, PaintMetadata: game-agnostic
// transport types). Gran Turismo 4's probe decodes GTID / GCTX / GRTX / GLCH (without inflating the large chunks).

} // namespace gt4r::sim::suspend
