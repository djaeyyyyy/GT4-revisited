#pragma once

// A recorded race played without a picture (docs/formats/replay.md "Playing one"): an arcade single race's or a free run's
// recording (Serialize::ReplayData: the Replay Theater's demo replays, a saved replay), the race set up as the race screen
// sets it up (the start, the session, the drivers, the pit stops, the flow), the player's car by its records (or, a B-spec
// run's, by its driver and the recorded commands). For `gt4tool race replays`, gt4r_diff and the tests; the race screen plays
// the same pieces.

#include "gt4r/race/race_flow.h"
#include "gt4r/sim/ai/demo_driver.h"
#include "gt4r/sim/session.h"

#include <memory>
#include <string>
#include <vector>

namespace gt4r {
class Disc;
namespace db {
class SpecDb;
}
namespace sim::ai {
class Field;
}
} // namespace gt4r

namespace gt4r::race {

// Where a free run's times count from as its recording is taken up, two steps into the race (0x359D40; Europe's 0x359EB0 takes no
// unit off), ms.
s64 resumed_base_ms(const replay::RecorderState& st, sim::StepRate rate);

class RecordedRace {
public:
    // Throws std::runtime_error for a recording that cannot be set up (its course or a car not on the disc).
    RecordedRace(Disc& disc, db::SpecDb& db, sim::ai::DemoRun run);
    ~RecordedRace();

    void step(); // the next record's step
    bool over() const { return run_.over(at_); }
    size_t steps() const { return at_; } // the steps run
    const sim::ai::DemoRun& run() const { return run_; }
    const std::string& course() const { return course_; }
    sim::Session& session();
    sim::ai::Field* field();
    const RaceFlow& flow() const { return flow_; }
    const std::vector<s64>& laps() const { return laps_; } // the player's lap times, ms
    s64 total_ms() const; // the player's race time, -1 before his finish
    // The run came out as recorded: the file's time is the race's when it was run to its end, else the last lap's (or the sum
    // of the laps crossed while the recording's records last: Japan's demo races, whose laps word is 0 or more than they run);
    // and (+0xC4) the best lap's.
    bool exact() const;

private:
    struct Parts;
    sim::ai::DemoRun run_;
    std::string course_;
    std::unique_ptr<Parts> p_;
    RaceFlow flow_;
    size_t at_ = 0;
    std::vector<s64> laps_;
    size_t laps_in_run_ = 0; // of laps_, those crossed within the recording's records
};

struct GhostLap {
    std::shared_ptr<const sim::Session> seed; // the car at the lap's crossing, alone (the recorder's moment)
    std::vector<PadRecord> frames;             // the controller's record each step after it
    s64 ms = -1;                              // the lap's time
    std::vector<s64> sections;                // its time at each split point (-1 not passed): the recorder's +0x928 ..
    replay::RecorderState moment{};           // the recorder header's clock fields (units, remainder, share)
    Bytes record;                             // the car's record then as the program lays it out, its driver's plan in it
    // What the race gave the car each step besides its frame (its driver's line, the pit flow's flags): the ghost's car,
    // alone, is given the same (the original's ghost entry has a driver of its own). Empty for a lap with a recorder header.
    std::vector<sim::Session::Given> given;
    bool from_line = false; // a file's lap from the line (a free run's): the pit flow's flags by race::recorded_lap_flags
    // The record after which the race let the car go from its start's pace (-1: never held in the lap). A license test's
    // lap begins as its hold ends, with the car still held on its moving start until it takes the line (RaceFlow::start_car,
    // RaceWorld::release_start); its copy is let go after the same record.
    s64 release_at = -1;
    // The input the car took at each record while it was held (its driver's, not its controller's): its copy takes the same.
    std::vector<CarInput> held;
    Bytes license_run; // Online's complete version-5 license replay, including the countdown, for Save Best Run

    // Apply the controller and driver inputs from a single step to the solo car.
    void step(sim::Session& car, sim::ai::Field* planner, size_t k) const;
};

// A saved license run with controls from the countdown, including the approach to a moving start. Rebuild its
// own car at the first controllable step, then keep only the timed part. Reject unrelated or incomplete runs.
std::shared_ptr<GhostLap> recorded_license_lap(Disc& disc, db::SpecDb& db, const std::string& event, const std::string& course,
                                               const sim::Equipment& car, const replay::Demonstration& file);

// A free run's recorded lap (a best lap replay's) for a copy of its car run beside another race: the file's own car, alone, at the
// lap's moment. Throws as RecordedRace does.
std::unique_ptr<sim::Session> recorded_lap_car(Disc& disc, db::SpecDb& db, const replay::Demonstration& lap);
// The pit flow's flags (Session::set_pit_flags) that such a lap's step `k` reads: the pass after the first step finds the line
// crossed (bit 0), and the next step's active steering rests for it.
constexpr u8 recorded_lap_flags(size_t k) { return k == 1 ? 1 : 0; }

} // namespace gt4r::race
