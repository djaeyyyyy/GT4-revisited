#pragma once

// gt4r_diff's check of the showroom car (sim/showroom.h): the program's own ShowRoomCar built on every car
// as sold against ours.

#include "gt4r/disc/disc.h"

#include <string>
#include <utility>

namespace gt3r::diff { class Ee; }
namespace gt4r::sim { struct Charts; }

namespace gt4r::diff {

// A ShowRoomCar in the running program. Stock and tuned checks use the same allocation
// and read each release's fields from the object the program returns.
struct ShowroomCar {
    explicit ShowroomCar(gt3r::diff::Ee& ee);
    struct Figures {
        u32 power, torque, evaluation;
        u16 weight;
    };
    Figures build(u32 equipment, u32 condition);

private:
    gt3r::diff::Ee& ee_;
    bool online_;
    u32 object_, car_;
};

struct ShowroomResult {
    bool ran = false;
    size_t cars = 0, built = 0;                     // cars, and those both sides built
    size_t evaluation_equal = 0, power_equal = 0, torque_equal = 0; // bit for bit
    double worst_evaluation = 0, worst_power = 0;   // the largest relative differences
    std::string first_evaluation, first_power;      // the first car that differs
    size_t conditions = 0, conditions_equal = 0;    // the engine condition's factor (0x350868) on made-up blocks
    size_t worn = 0, worn_equal = 0;                // worn cars' power, evaluation and weight
    bool equal() const {
        return ran && cars && built == cars && evaluation_equal == cars && power_equal == cars && torque_equal == cars &&
               conditions && conditions_equal == conditions && worn && worn_equal == worn;
    }
};
// The program's set-car (0x444480) and its showroom car build (0x364868 on a ShowRoomCar's 0x1800 bytes),
// read: the evaluation (+0x15E0, 0x364F00) and the power and torque (+0x1700 / +0x1704); ours by
// sim::Showroom on our equipment as sold. `limit`: at most that many cars (0: all).
ShowroomResult run_showroom(Disc& disc, bool print, size_t limit = 0);

// The opponent picker's steps (menu/game_opponents.h) against the program's, each on made-up lists:
// the sort (the C library's qsort 0x5A4BF8 with the order 0x130660), the search (0x130618), the draw
// (0x130690 on the generator at 0x874D50) and the dirt step (0x1307E8 on the disc's cars).
struct PickerResult {
    bool ran = false;
    size_t sorts = 0, sorts_equal = 0, searches = 0, searches_equal = 0, draws = 0, draws_equal = 0, dirt = 0, dirt_equal = 0;
    bool equal() const {
        return ran && sorts && sorts_equal == sorts && searches && searches_equal == searches &&
               draws && draws_equal == draws && dirt && dirt_equal == dirt;
    }
};
PickerResult run_picker(Disc& disc, bool print);

// The settings pages' charts (sim::Showroom::charts): the program's 0x34B960 (the engine's figures with a
// condition) and 0x34B8E8 (the gear chart) on every car's spec (0x4413C8) against ours, every field.
struct ChartsResult {
    bool ran = false;
    size_t cars = 0, engine_equal = 0, gears_equal = 0;
    bool equal() const { return ran && cars && engine_equal == cars && gears_equal == cars; }
};
ChartsResult run_charts(Disc& disc, bool print);
// The program's engine chart at `engine` and gear chart at `gears` against ours, every field: whether each is equal.
std::pair<bool, bool> same_charts(gt3r::diff::Ee& ee, u32 engine, u32 gears, const sim::Charts& ours);
// The B-spec driver's book (menu/game_bspec.h) on made-up books against the program's: the four figures
// (0x468B58 on [0x622F4C] + 0x3E4), the race's record (0x468710) and the record written back (0x468860,
// both ways of `doubled`, with and without the course's marks), for a car of each class.
struct BookResult {
    bool ran = false;
    size_t figures = 0, figures_equal = 0, records = 0, records_equal = 0, backs = 0, backs_equal = 0;
    bool equal() const { return ran && figures && figures_equal == figures && records && records_equal == records && backs && backs_equal == backs; }
};
BookResult run_bspec_book(Disc& disc, bool print, int books = 40);

} // namespace gt4r::diff
