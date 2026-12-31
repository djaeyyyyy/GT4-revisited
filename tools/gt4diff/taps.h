#pragma once

// gt4r_diff's comparison of the race step (step.cpp): the car record of the user's own program read
// into ours (sim::Record: the engine's mirror through sim::layout, and the extra part each area of
// sim::rules keeps), and "taps": routines of the program compared with ours in place, at every call the
// running step makes of them.

#include "orig.h"

#include "gt4r/sim/car_layout.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/record.h"
#include "sim/exact/car_record.h"
#include "sim/exact/race_inputs.h"

#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace gt4r::sim::rules {
struct SteerTables;
}

namespace gt4r::diff {

namespace ex = gt3r::sim::exact;

// The record's bytes as the program has them.
struct Image {
    std::vector<u8> car, params;
};
Image read_image(Ee& ee, u32 car);
// The members of ours that have a place (sim::layout, sim::extra_fields), from an image; the others stay
// as they are.
void load(sim::Record& r, const Image& image);
// Ours as a tap's call starts from an image of the program's record: the race's behavior, every placed member, the
// wheel layout its parameter block names.
void seed_record(Ee& ee, const Image& image, sim::Record& r);

// A member of ours that has a place in Gran Turismo 4's record.
struct Slot {
    std::string name; // "w[2].susp"
    u32 size = 0;
    sim::layout::Place place;
    size_t member = 0; // its offset in sim::Record
    bool real = false; // a float
};
const std::vector<Slot>& slots();

// What a routine returns or leaves behind a pointer, which our routine gives at the call's entry and the
// program's is compared with at its exit.
struct Out {
    enum Where : u8 { F0, V0, Mem } where = F0;
    std::string name;
    u32 address = 0; // Mem
    u32 bits = 0;
    u32 size = 4;
    bool real = true;
};

// What a tap's routine is given: the interpreter at the routine's entry (its argument registers), the
// car's record there, and the race's tables as our session builds them.
struct TapCall {
    Ee& ee;
    const OrigRace& race;
    int car_index;
    sim::Record& rec;
    ex::Car& car;
    const ex::RaceInputs& inputs;
    std::vector<Out> outs;
    // The results ours expects the program's call to give.
    void ret_f(const char* name, gt3r::ee::F v) { outs.push_back({Out::F0, name, 0, v.bits, 4, true}); }
    void ret_i(const char* name, u32 v) { outs.push_back({Out::V0, name, 0, v, 4, false}); }
    void mem_f(const char* name, u32 address, gt3r::ee::F v) { outs.push_back({Out::Mem, name, address, v.bits, 4, true}); }
    void mem_i(const char* name, u32 address, u32 v, u32 size = 4) { outs.push_back({Out::Mem, name, address, v, size, false}); }
};
struct Tap {
    u32 address;
    const char* name;
    // Which car the call is for, from the registers at entry (the car's address; 0: not a car's call).
    std::function<u32(Ee&)> car_of;
    // Ours, on our record.
    std::function<void(TapCall&)> ours;
    // Fields not compared (their names' prefixes), for what the routine writes and ours does elsewhere.
    std::vector<std::string> skip = {};
    // A tap entered inside a routine: where the comparison is made instead of the return to $ra (a v1.01 address), and how
    // far the stack pointer then is above the one at the tap's place (the routine's frame).
    u32 leave_at = 0, leave_sp = 0;
};

// The race's tables read at their v1.01 addresses on the running program (da): a word read that is an address of the running
// program (a table's pointer into itself or another) is its own already, and what is read through it is not looked up again.
struct TableReader {
    Ee& ee;
    std::vector<u32> ptrs;
    u32 at(u32 a);
    u32 word(u32 a);
    u8 byte(u32 a) { return da_absent(a) ? u8(0) : ee.r8(at(a)); }
};

// `read(word, byte)` given one TableReader's word and byte readers (rules' table readers take them).
template <class F> auto with_tables(Ee& ee, F&& read) {
    auto rd = std::make_shared<TableReader>(TableReader{ee, {}});
    return read([rd](u32 a) { return rd->word(a); }, [rd](u32 a) { return rd->byte(a); });
}

struct FieldStat {
    u64 calls = 0, off = 0;
    double worst = 0; // the largest difference (relative for floats)
    std::string example;
};
struct TapStat {
    std::string name;
    u64 calls = 0, clean = 0;         // calls, and those with every compared field equal
    u64 unread = 0;                   // calls ours could not read its inputs for (left out), and the first one's error
    std::string unread_why;
    std::map<std::string, FieldStat> fields; // the fields that differed at least once
    std::map<u32, u64> unplaced_car, unplaced_params; // record offsets the program wrote that no field of ours has a place for
    std::map<std::string, u64> written;               // the fields the program changed
};

class Taps {
public:
    Taps(Ee& ee, const OrigRace& race, const ex::RaceInputs& inputs) : ee_(ee), race_(race), inputs_(inputs) {}
    void add(Tap tap);
    // `fn` at a place (a v1.01 address), after the comparisons made there: a tap that puts back what was made up before a
    // call it compares where that call is left.
    void after(u32 address, std::function<void(Ee&)> fn);
    const std::vector<TapStat>& stats() const { return stats_; }
    void print() const;

private:
    struct Pending {
        size_t tap;
        u32 sp, car;
        int index;
        Image before;
        sim::Record mine;
        std::vector<Out> outs;
    };
    void enter(size_t tap);
    void leave(u32 ra);
    Ee& ee_;
    const OrigRace& race_;
    const ex::RaceInputs& inputs_;
    std::vector<Tap> taps_;
    std::vector<TapStat> stats_;
    std::map<u32, std::vector<Pending>> pending_; // by return address
    std::map<u32, std::vector<std::function<void(Ee&)>>> after_; // by the running program's address
    std::map<u32, bool> after_due_;                               // to run once the comparison there is made
};

// The car a routine is called for in its first argument.
inline u32 car_a0(Ee& e) { return u32(e.a(0)); }
// An aid block in the interpreter's memory (the engine's ex::Aids layout).
inline ex::Aids read_aids(Ee& ee, u32 at) {
    ex::Aids a;
    auto f = [&](u32 o) { return gt3r::ee::F::raw(ee.r32(at + o)); };
    a.a_gain = f(0x00), a.a_thr = f(0x04), a.d_gain = f(0x08), a.c_gain = f(0x10), a.c_thr = f(0x14), a.e_gain = f(0x18);
    a.tcs_gain = f(0x20), a.tcs_lat_a = f(0x24), a.tcs_lat_b = f(0x28), a.tcs_scale = f(0x2C);
    for (u32 k = 0; k < 2; ++k) {
        a.a_wheels[k] = ee.r8(at + 0x0C + k), a.d_wheels[k] = ee.r8(at + 0x0E + k);
        a.c_wheels[k] = ee.r8(at + 0x1C + k), a.e_wheels[k] = ee.r8(at + 0x1E + k);
    }
    for (u32 k = 0; k < 4; ++k) a.on[k] = ee.r8(at + 0x30 + k);
    return a;
}

// A computer driver's throttle `thr` slewed from the car's pedal by at most the step's time, as the step does in the
// driver's modes 1 and 2.
inline void slew_pedal(const ex::Car& car, gt3r::ee::F& thr) {
    const gt3r::ee::F cur = car.throttle_pedal;
    if (cur < thr) {
        const gt3r::ee::F n = cur + car.dt;
        thr = thr < n ? thr : n;
    } else {
        const gt3r::ee::F n = cur - car.dt;
        thr = n < thr ? thr : n;
    }
}

// A comparison's reporter, (name, the program's, ours): `clean` turned off and the field counted in `fields`, its first
// difference kept as the example (car `car`, call `calls`).
inline auto first_differences(std::map<std::string, std::pair<u64, std::string>>& fields, bool& clean, int car, u64 calls) {
    return [&fields, &clean, car, calls](const std::string& name, double theirs, double ours) {
        clean = false;
        auto& [n, example] = fields[name];
        if (n++ == 0) {
            char text[160];
            std::snprintf(text, sizeof text, "the program's %.9g, ours %.9g (car %d, call %llu)", theirs, ours, car, static_cast<unsigned long long>(calls));
            example = text;
        }
    };
}

// The steering tables the race's start left in memory, read through a TableReader.
sim::rules::SteerTables steer_tables(Ee& ee);

// The course's lap length (0x34C230: the conductor's course object's road (+0x04, then +0xDC), its +0x14).
gt3r::ee::F lap_length(Ee& ee, u32 cond);

void add_taps_aids(Taps& taps); // the driving aids' phase and routines (taps_aids.cpp)
void add_taps_steer(Taps& taps); // the steering phase and its routines (taps_steer.cpp)
void add_step_taps(Taps& taps);  // the step's other ported routines (step.cpp)
void add_taps_near(Taps& taps);   // proximity, slipstream, the speed-switched part (taps_near.cpp)
void add_taps_phases(Taps& taps); // phases 1, 2, 3, 6, the preparation, the hit records (taps_phases.cpp)
void add_taps_input(Taps& taps);  // the driver's input (taps_input.cpp)
void add_taps_start(Taps& taps);  // the start's hold, the attitude's start hold, the rolling hold and its release (taps_start.cpp)
void add_taps_force(Taps& taps);  // the steering wheel's force (taps_force.cpp)
void add_taps_parts(Taps& taps);  // the spring rate 0x35D248, the wheels' emits 0x3668F0 (taps_parts.cpp)
// GT4R_STEP_CATEGORY / GT4R_STEP_SIT (taps_parts.cpp): the first car's category forced before the run, its handbrake pulled.
void parts_before_run(Ee& ee, const OrigRace& o);
void parts_before_step(int step, Pad& pad);
// The car's set-up as the conductor's initialisation runs it and the race step's start hold per car (taps_start.cpp: before
// the initialisation), and what GT4R_START_* asks of the race before each step.
void install_setup_taps(Ee& ee, const OrigRace& race, const ex::RaceInputs& inputs);
void start_before_step(Ee& ee, OrigRace& o, int step);
void print_start_spans();
void start_spans(const std::function<void(const std::string& name, u64 calls, u64 clean)>& each);
void set_step_program(const sim::Program* program); // the program whose tables those taps read (run_step sets its own)

} // namespace gt4r::diff
