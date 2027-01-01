#pragma once

// How a course's race starts when the event does not say: the course's row in the car database
// (docs/formats/race_flow.md "The start"). The program reads the COURSE row's start code (a short
// text of hex digits, the string its +0x08 names in UnistrDB) into the conductor (K +0xCBE6..,
// 0x34C7E0); a first digit other than 0 gives a rolling start, the cars running up to the line from
// the course's distance at its speed (DynamicsConductor::vf28 0x34D490: an event's own values, else
// the program's defaults 400 m and 80 km/h).

#include "gt4r/base/types.h"

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gt4r::db {
class SpecDb;
}

namespace gt4r::race {

enum class StartType : int;

enum class StartChoice { Default, Standing, Rolling };
StartChoice start_choice(std::string_view key);
const char* start_key(StartChoice choice);

struct CourseStart {
    bool known = false;     // the course has a row
    std::string code;       // the start code ("1ff0")
    bool rolling = false;   // its first digit is not 0
    float distance_m = 400; // behind the line (the program's default, -400 in K +0xF884)
    float speed_kmh = 80;   // the program's default (K +0xF886)
    float spacing_m = 20;   // between places (K +0xF887)
    float free_distance_m = 0; // a free run's (the free run's and the time trial's conductor: 0x34D288) run-up behind the line,
    float free_speed_kmh = 0;  // and its speed; 0: it starts from the grid
    int kind = 0;           // the row's +0x10 (K +0xCBDD, 0x34C968; 255 reads 0): 2 and 3 the loose courses, where a
                            // license test does not count the wheels off the course (0x34C998)
    int way = 0;            // the row's +0x12 (K +0xCBDE): 1 a course without a lap, 2 no distance along it
    bool strip = false;     // COURSE +0x13 of 2 and more (K +0xCBE1; the drag strip): its drivers keep their lanes
    bool pits = true;       // the row's +0x14 is not 0 (K +0xCBE0)
    float practice_distance_m = 0; // the drivers' file's +0x1F x 10 m: the online public test's free practice's run-up, 0 the free run's
    bool fuel = false;      // the course's races count fuel (the row's +0x14, K +0xCBE0, on a paved course: 0x34CA20)
    // Rolling needs a run-up behind the line, which one-way layouts lack.
    bool can_choose_start() const { return way == 0 && !strip; }
    float speed() const { return speed_kmh / 3.6f; } // metres per second
};

// The course's start by its label ("tsukuba", "r_grandcanyon").
CourseStart course_start(db::SpecDb& db, const std::string& course);

// The rolling start's distance, speed and spacing from the course's drivers' file (crs/<course>.ad):
// its first driver set (the file's slot 2; the course object's +0xA0, 0x466B90) bytes +0x23 (x 10 m
// behind the line), +0x24 (km/h), +0x25 (m); without that set the program's table at 0x623DC0 (a row for
// the tarmac courses, one for the loose: zeros); a zero takes the default (400 m, 80 km/h, 20 m: vf28
// 0x34D490). A free run's: its bytes +0x19 (x 10 m) and +0x1A (x 5 km/h), no defaults.
void apply_drivers_file(CourseStart& s, ByteSpan ad);

// A free practice's starts on a course without pits, as the online public test makes them (0x2B3FF8): the player (kind 3) where the
// course's free run-up starts, the others (kind 5) 100 m apart ahead of it at its speed, the last of three or more behind it; without
// a run-up everybody at 120 km/h, the player behind the others, 100 m apart from 200 m before the line on.
struct PracticeStart {
    int kind = 5;
    float distance_m = 0, speed_kmh = 0; // from the line, below 0 before it
};
std::vector<PracticeStart> practice_starts(const CourseStart& s, size_t cars);

// ---- an event's own start places (the race information's row in the conductor's configuration CFG, 0x35E108) ----------

// Which conductor runs a race, as far as its start goes: a license test's (and a coffee break's), a license's pace car test's
// (tests 5, 10 and 15: RaceTraining), a mission's, any other.
enum class Conductor : u8 { Other, License, Training, Mission };
// A sequence's conductor ("license" or "license_race" with the test's label, "mission", any other).
Conductor conductor_for(const std::string& sequence, const std::string& event);

// The row's start places: place 0 the player's (CFG +0x54 s16 from the row's +0x14, CFG +0x4E from +0x42), places 1 .. 5
// (CFG +0x56 + 2 k from +0x2E + 2 k, CFG +0x4F + k from +0x80 + k).
struct RowStart {
    std::array<s16, 6> distance{}; // metres: from the section's start on a road section, else from the line; 0: the grid
    std::array<u8, 6> speed{};     // km/h
    // From a RACE row (151 bytes); a short row gives none.
    static RowStart from_row(std::span<const u8> row);
    // The distance (virtual 35) and speed (virtual 36) a conductor reads for the car of index `car`: the license's always
    // place 0's (0x3F6070 / 0x3F6080), the others' the car's own, a speed of 0 the player's (0x34D030 / 0x34D048).
    int distance_of(Conductor c, size_t car) const;
    int speed_of(Conductor c, size_t car) const;
    // The race has no start's hold: the car of index 0 has a speed (virtual 10, 0x3F6090).
    bool moving(Conductor c) const { return c != Conductor::Other && speed_of(c, 0) != 0; }
};

// How a car starts (virtual 30, 0x3F6278: the license's, the training's and the mission's): the start kind (0 on the grid;
// 1 on the driving line at its distance, the player driving; 2 the same with its computer driver driving it at the start's
// pace until it takes the line, or on a road section its start), the distance along the course (metres; negative: before the
// line) and the speed (km/h; 0 standing). `section_start`: the section's start (0x34C3E0: truncated metres), 0 without one.
struct CarStart {
    int kind = 0;
    int distance = 0;
    int speed = 0;
    // F + 0x65B (0x363B10): 1 the car starts before the section's start (or is of kind 2), where its clock starts; 2 past it.
    u8 mark = 0;
    // (0x363B10, 0x3640E0: kinds 1 .. 5 are put on the course's driving line; 0, 6 (a pit start: the free practice's player,
    // DynamicsConductorFreePractice::vf30 0x3F4F10), 7 and 8 stand on their grid place)
    bool on_line() const { return kind >= 1 && kind <= 5; }
};
CarStart car_start(const RowStart& row, Conductor c, size_t car, int section_start);

// A section's start as the starts count it (0x34C338, 0x34C3E0): truncated metres when it lies 1 m .. the lap less 1 m
// along; else 0.
int section_start_metres(float start, float lap);

// The race's rule block as the event's row makes it (0x35E108 into the conductor's configuration CFG, K +0xF818; 0x80 bytes):
// among others +0x01 the laps, +0x02 the test's kind, +0x04 .. +0x0B the computer cars' axle grips and +0x18 .. +0x1B their
// class grips by drive class, +0x2C .. +0x34 the tread wear's curve, +0x48 / +0x49 the hit limits, +0x4C the fuel (80 here:
// virtual 26 clears it). A short row: all 0.
std::array<u8, 0x80> event_rule_block(std::span<const u8> row);

// A start code's digit (0-15; -1: not a hex digit).
int start_code_digit(const std::string& code, size_t i);
// An arcade single race's rules (the conductor's virtuals 26 and 11, 0x34CA20 / 0x354F30: the options penalty_type 0 none, 1 the
// speed limit, 2 the pit lane, and tire_damage 0 .. 2, the race information's +4 and +8) over its RACE row's columns.
void arcade_rules(std::vector<u8>& row, int penalty, int tire_damage);
// The tread wear's curve by a tire damage option (virtual 11, 0x354F30: none but 1 and 2; rule block +0x2C .. +0x34, here the
// row's +0x6B .. +0x73 they come from).
void put_tire_damage(std::vector<u8>& row, int level);
// Whether a RACE row carries a curve wear_rules_block accepts after event_wear_bytes maps it (the row's +0x6B .. +0x73,
// with the 4 fallback for +0x72 when +0x6B is not 0).
bool has_wear_curve(ByteSpan row);
// Installs the standard Arcade curve (put_tire_damage(row, 1)) when the row has no valid curve.
void force_wear_curve(std::vector<u8>& row);

// ---- a championship's races ----------------------------------------------------------------------------------------------

// A championship's race `number` (1 .. 99): the series' code ("<series>_0200", or any of its races' codes) with the number in
// its last two digits ("<series>_0202").
std::string championship_race_code(const std::string& series, int number);
// Quick race overrides the mod event's rule. Without either, keep the course start.
std::optional<StartType> race_start_override(db::SpecDb& db, const std::string& race, StartChoice choice = StartChoice::Default);

} // namespace gt4r::race
