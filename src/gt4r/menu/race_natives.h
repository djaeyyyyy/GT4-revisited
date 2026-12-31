#pragma once

// What the race's menus (the quick-* projects) share with the race: the program's MQuickWork,
// one object the race sequence fills and the scripts read and write (the grid, the quick tune,
// the command chosen). docs/formats/race_flow.md "MQuickWork".

#include "gt4r/base/types.h"

#include <array>
#include <map>
#include <string>
#include <vector>

namespace gt4r::menu {

class Runtime;
struct GameState;
struct RaceResult;

// A row of the grid table: before a race by grid place, after one by finishing place.
struct QuickRow {
    std::string car; // the car's label
    int paint = 0;
    int power = -1;  // PS (0 is written "--"); -1: the car's stock showroom figure
    int weight = -1; // kg; -1: the car's stock showroom figure
    int tire = 0;   // the scripts' tire index: 0-2 normal, 3-5 sports, 6.. racing
    s64 time_ms = 0x157529FF; // the finish time (the program's "no time" value: none)
    bool unfinished = false;  // a race the player left: "-" in the car's place (0x110898)
};

// The rows of the game's own pages for a race's cars: the quick projects' grid, the results movie (Arcade's field).
constexpr s32 kGridRows = 6;

struct QuickWork {
    static constexpr s32 kNoTime = 0x157529FF;
    // The commands' names, by the number the program keeps (COMMAND_NOTHING is 0).
    static const std::vector<std::string>& command_names();

    std::string command = "COMMAND_NOTHING"; // selectedCommand: the last one the scripts chose
    std::vector<QuickRow> rows;
    s32 page_rows = kGridRows; // the running page's grid rows (ours: more than the layout's six for a bigger field, menu/grid_rows.h)
    std::string race_label, course_label;
    // The integer attributes by their names in the scripts (canReplay, cursorPosition, IsBSpec,
    // QuickTunePowerLevel, ...), with the program's defaults.
    std::map<std::string, s32> ints;
    // The player's car for its catalog line (getCatPs, getCatTq).
    std::string player_car;

    QuickWork();
    s32 get(const std::string& name) const;
    void set(const std::string& name, s32 v) { ints[name] = v; }
    // The command chosen, taken (cleared to COMMAND_NOTHING).
    std::string take_command();
};

// The player's car's line of the time trial's and free run's pages (0x112E78, 0x117718): its
// drivetrain (FR, FF, 4WD, MR, RR), category (GENERIC_CAR +0x11 % 100: normal, racing, tuning,
// concept) and model year (+0x0C); the catalog's power and torque through `player_car`.
void fill_player_car(Runtime& rt, QuickWork& work, const std::string& car_label);

// A license test's next (NEXT_RACE in the license sequence, 0x10FCD0), from its race code with or
// without the region's prefix ("l0b0001", "usl0b0001"; kept as given): tests 1 .. 15 go to the next
// number, test 8 to its license's coffee break test (B l0c0001, A 0002, IB 0003, IA 0004, S 0005), a
// coffee break test to its license's test 9; test 16 and other codes have none ("").
std::string next_license_test(const std::string& code);

// A race request completed as the menus complete the one they hand to a race (the event's course,
// a test's car and grid): menu::Runtime::race_request (runtime.h).
struct RaceRequest;
void complete_race_request(Runtime& rt, RaceRequest& request);
// The course of the race being set up, once the player has chosen it and before the menus ask for the race ("" until then): on
// Arcade's pages after the course's, on Gran Turismo mode's event and course pages. Reads only.
std::string chosen_course(Runtime& rt);
// The laps a race runs when its request carries none (the scripts set none outside the online project): Gran Turismo 4's
// Arcade single race the Options' Race laps (race_laps, a new game's 2) whatever its row's (sample_entry_6: 2); any other race
// its event's row's (`row_laps`, RACE +0x43), a license test or mission one run when that is 0. 0: no number of laps.
int laps_without_request(const GameState& g, const std::string& sequence, bool prologue, int row_laps);
// The license sequence's request for the test after `request`'s (NEXT_RACE, 0x10FCD0): its race, the sequence "license",
// completed with the test's own course and car whatever the game's driven car. False (the request as it was) when the test
// has no next.
bool next_license_request(Runtime& rt, RaceRequest& request);
// The game's kept request as the race of `sequence` takes it: the request itself names no sequence of its own (the scripts set
// next_sequence, not the request), so whatever an earlier race left there does not count.
RaceRequest kept_race_request(const GameState& g, const std::string& sequence);
// The championship under way is the one kept (left with Exit, 0x119BD8, and not closed since): its kept flag (game+0x38C20,
// read by the sequence's start 0x1197B8) and its label the kept one.
bool championship_kept(const GameState& game);
// A new championship's field as its sequence draws it at its start (0x3EF0E8 clears the series' six entrants, the race its
// code names enters them): each entrant's car and paint, 0 the player's, no points. Kept in the series from then on (every
// drawn entrant, up to 32), so a championship left before its first race is saved with the field it would have raced (the
// stock record keeps the first six; 0x119BD8 writes them whatever the races run). Nothing when the series already has its
// entrants (a kept one taken up again).
// (Each entrant as a series keeps it: an opponent drawn from the race's pool by its ENEMY_CARS row's code, as the program
// writes it, else by its car's.)
struct FieldEntry {
    std::string car;
    int paint = 0;
    std::string enemy; // its ENEMY_CARS row ("": the player's, or none)
};
// The series entry a race car is: `entrant_of_car[car]` after a standing grid trimmed a large field (the kept entries keep
// their numbers), else the car's own number.
int race_entry_number(const std::vector<int>& entrant_of_car, int car);
// A result's finishers as the series keeps them: each finisher's entry through race_entry_number.
void map_result_entries(RaceResult& result, const std::vector<int>& entrant_of_car);
void record_championship_field(Runtime& rt, const std::vector<FieldEntry>& cars);
// A championship entered again after it was left (its entrants kept in the save, GameState::Series; 0x119AE8, also when it was
// left before its first race): the field as it was, into the request's entry table (entries 1 .. its opponents: each entrant's
// car, paint, and the first entry of the race's pool with that car not taken yet, for its parts). False (the request as it was)
// for a championship not kept, one whose request already names its opponents, or one with no opponents kept.
// For the championship sequence alone (the caller's to know: the menus' own request, GameState::race, names no sequence).
bool resumed_championship_field(Runtime& rt, RaceRequest& request);
// The championship's race now: the series' label with the race's number (the races run + 1) for its last two digits, the
// session's code the sequence sets (0x3EF388, 0x3BB440); its RACE row's pool enters the field and its drivers race it. The
// series' label as given when the database has no such row.
std::string championship_session_race(Runtime& rt, const std::string& series);
// The race menus' work as a sequence makes it anew (0x127E60, then its own fill): what its pages show before a run.
enum class QuickStart { NewSequence, ResumeRun };
void start_quick_work(Runtime& rt, const RaceRequest& request, QuickStart start = QuickStart::NewSequence);
// The Quick Tune of Arcade's race and time trial before their first menus (0x111B50, 0x112FE8), for a course of the COURSE
// row's kind (+0x10): no change of power or weight, the request's tire kind (12 for kind 3) front and rear, its transmission
// and aids, IsDryCourse (0 for kinds 2 and 3; +0x48C, the page's tire lists), IsQuickTuned cleared.
void fill_arcade_quick_tune(QuickWork& work, const RaceRequest& request, int course_kind);

// Arcade's draw of the opponents on a course (ArcadeProject::GameRoot.set_enemy_cars, into the game's race request), "arcade"
// the project running. On a course with a rolling start the script asks its own list of the courses (CourseData.getCourseInfo)
// for the course's length: a mod's course, not in it, is given its entry first, its road's length. `large_field` lets the
// draw pick the course's full field (up to kMaxOpponents) rather than Arcade's five opponents. Throws ScriptError.
void draw_arcade_opponents(Runtime& rt, const std::string& course, bool large_field = false);

// Every license held (Quick race's game, which unlocks nothing: an event that asks for a license offers A-spec): each test of
// B, A, IB, IA and S passed with gold in the race units (no rankings written).
void hold_every_license(Runtime& rt);

// The quick work of the game's state (made on first use).
QuickWork& quick_work(GameState& game);

// The race's menus' project for a race sequence ("single_race" -> "quick-arcade"); empty for one
// without.
std::string quick_project(const std::string& sequence);

} // namespace gt4r::menu
