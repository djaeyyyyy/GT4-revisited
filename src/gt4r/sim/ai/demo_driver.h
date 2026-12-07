#pragma once

// A demonstration run (a license test's or a mission's "View a demo run") played as the program plays it: not driven,
// replayed. The disc keeps the run as the drivers' recorded pad records (replay/license/<event label>,
// formats/replay/demonstration.h); the race is set up with the file's entries (each car's equipment, its place, its
// gearbox and aids) and car 0 is given the recorded record at every race step, from the first step of the race (the
// start's hold and count included), until the recording runs out; then the empty record (no throttle, no steering).
// docs/specs/ai.md "The demonstration runs".
//
// For the race screen:
//   auto demo = sim::ai::DemoRun::load(disc, program, "usl0b0001");
//   Session session(db, program, road, demo->entries());        // the file's cars, not the event's
//   for (size_t step = 0;; ++step) {
//       inputs[0] = demo->input(step);                          // car 0: the recording
//       (other cars: the computer drivers as in any race: the pace car of a "training" test)
//       session.step_once(inputs);
//       if (demo->over(step)) break;                            // the recording ran out: the demonstration ends
//   }

#include "gt4r/formats/replay/demonstration.h"
#include "gt4r/race/simulation.h"
#include "gt4r/sim/session.h"

#include <optional>
#include <string>
#include <vector>

namespace gt4r {
class Disc;
}

namespace gt4r::sim::ai {

// A recorded pad record as the seam's input: the steering (the record's + left, the seam's + right), throttle and
// brake over 4096, the shift's request held for the step it is in the record. `raw` (the record) rides along for an
// input phase that reads the record itself.
race::CarInput pad_input(const replay::PadRecord& r);

struct DemoRun {
    std::string label;          // the event: a license test's label ("usl0b0001")
    replay::Demonstration demo; // the file
    std::vector<race::PadRecord> pads; // car 0's records as the session's input phase reads them (race::CarInput::pad)
    // The recording's records a second: 60, or 50 for Europe's own (its program steps 50 times a second: the license tests'
    // "uk" files and the Replay Theater's "p" races). Played at our 60 steps a second, each of those records covers 1.2
    // steps (step k takes record k x 50 / 60), its shift and its mail on the first; such a run is a look at the recording,
    // never on its recorded time (physics.md "The releases").
    int rate = 60;
    size_t index(size_t step) const { return rate == 60 ? step : step * size_t(rate) / 60; }
    bool first_of(size_t step) const { return rate == 60 || step == 0 || index(step) != index(step - 1); }

    // The race's entries as the file has them: each car's equipment, its grid place, its gearbox (pedal style 0: AT)
    // and its aids (+0x3450 ASM, +0x3454 TCS).
    std::vector<Entry> entries() const;
    // Car 0's input at race step `step` (0: the race's first step): the recorded record, then the empty one.
    race::CarInput input(size_t step) const;
    const replay::PadRecord& record(size_t step) const;
    // The recording's steps (its stream's T - 1 frames).
    size_t steps() const { return demo.streams.empty() ? 0 : (demo.streams[0].frames.size() * 60 + size_t(rate) - 1) / size_t(rate); }
    // The recording has run out at this step: the program's playback is done (0x345D70 sets its flag) and the
    // demonstration's race ends.
    bool over(size_t step) const { return step >= steps(); }
    // The time the recorded run took (ms; -1 for a run the file gives none).
    int recorded_ms() const { return demo.time_ms; }

    // nullopt (with *error) without the file, or when it does not read (a program whose cipher tables are not mapped).
    static std::optional<DemoRun> load(Disc& disc, const Program& program, const std::string& label, std::string* error = nullptr);
    // A recorded race of the disc's (replay/<name>/<name>: the Replay Theater's Demo tab), scrambled as a card's replay.
    static std::optional<DemoRun> load_replay(ByteSpan file, const Program& program, const std::string& name, std::string* error = nullptr);
    // B-spec's command in the record of a step (+0x14 the command, 4 the pace, 5 the overtake, 6 the pit, 10 the mode; +0x15 its
    // argument) and the pit menu's choice (+0x10 1 the choice, 2 the refuelling stopped; +0x11 front, +0x12 rear, +0x13 fuel).
    std::array<u8, 6> mail(size_t step) const;
};

// Whether a recorded entry's car is built from this disc's database: its parts' rows give the car a weight and an engine (the
// session's test). A recording names its car by the database's row numbers, and a release's database may file the same car
// under other numbers: the US disc's B-8 (usl0b0008) names the Japanese database's rows of its Roadster (car 498, chassis
// 1858, engine 1828), which the US database keeps as miata_j_lim_91 (car 631, chassis 1991, engine 1961). A car not built
// this way runs as the test's own car (the event's), the recording's place, gearbox and aids kept.
bool builds_on(db::SpecDb& db, const Program& program, const Equipment& eq);

} // namespace gt4r::sim::ai
