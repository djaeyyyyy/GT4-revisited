#pragma once
// A race's log (docs/formats/race_flow.md "Saved replays"): every step's inputs and every change made to the race between
// steps, in the order they were made, so the race can be built again from its start and run to the same states, bit for bit.
// The race world (app/race_world.h) writes it as the race runs and reads it back for a replay.
//
// The log is a run of operations: u8 the operation, u16 its bytes' size, the bytes. A step's bytes are u8 flags (1 the
// start's hold, 2 the computer drives the player's car), u32 the hold's steps left, u8 the cars, u32 a bit for each car whose
// input differs from its last logged one, then each such car's input (LogWriter::step); the others keep their last.

#include "gt4r/base/types.h"
#include "gt4r/race/simulation.h"

#include <string>
#include <vector>

namespace gt4r::race {

// What a race's log holds, in the order the race world's methods named here were called.
enum class LogOp : u8 {
    Step = 1,          // RaceWorld::step
    SetBackCrossings,  // car, s32 n
    SetCrossings,      // car, s32 n
    SetRank,           // car, s32 place
    CountRolling,      // car
    FinishCar,         // car, s32 mode, s32 player
    ReleaseStart,      // car
    Command,           // car, s32 pace, s32 overtake
    Pit,               // car
    PitOffer,          // car
    PitWait,           // car
    PitChoose,         // car, s32 front, s32 rear, s32 fuel
    SetDrivingMode,    // s32 bspec
    FinishRun,         // car, s32 test, s32 mode
    PitCommand,        // car, s32 on
    Resume,            // the car's record bytes
    PitsByRecord,      //
    RefuelBegun,       // car
    StopRefuel,        // car
    LicenseResult,     // s32 passed
    StandCar,          // car, f32 x, z, heading
    SetPlayer,         // player, the choice (RaceWorld::PlayerChoice)
    SetEquipment,      // car, the equipment's bytes, u64 grip front, rear (each two u32)
    SetCondition,      // entry, u8 given, 0x20 bytes when given
    SetComputerPlayer, // s32 on
    SetBspecBook,      // 3 x 64 u16, 8 bytes of marks
    SetGearbox,        // player, u8 automatic: while the race runs
};

// Little-endian bytes, as the logs and the replay files keep them.
struct ByteWriter {
    Bytes b;
    void u8v(u8 v) { b.push_back(v); }
    void u16v(u16 v) { u8v(u8(v)), u8v(u8(v >> 8)); }
    void u32v(u32 v) {
        for (int i = 0; i < 4; ++i) b.push_back(u8(v >> (8 * i)));
    }
    void s32v(s32 v) { u32v(u32(v)); }
    void f(float v); // its bits as they are
    void bytes(ByteSpan s) { b.insert(b.end(), s.begin(), s.end()); }
    void str(const std::string& s) {
        u32v(u32(s.size()));
        b.insert(b.end(), s.begin(), s.end());
    }
};

// Throws FormatError where the bytes end early.
struct ByteReader {
    ByteSpan d;
    size_t at = 0;
    void need(size_t n) const;
    bool done() const { return at >= d.size(); }
    u8 u8v();
    u16 u16v();
    u32 u32v();
    s32 s32v() { return s32(u32v()); }
    float f();
    ByteSpan bytes(size_t n);
    std::string str(size_t limit = 1 << 20);
};

// A log walked whole (a suspend checkpoint's resume, race/suspend_checkpoint.h): the steps it holds, the inputs its
// last step left each car with — as the writer delta-encodes the next step against them — the last step's flags, and
// the operations that change the race's setup rather than its live state (SetPlayer, SetEquipment, SetCondition,
// SetBspecBook: their live effects the snapshot restores, but the next restart seeds from what they wrote), in the
// order they were made.
struct LogSweep {
    std::vector<std::pair<CarInput, PadRecord>> last; // each car's final logged input, its pad frame beside it
    u32 steps = 0;
    u8 cars = 0;
    bool hold = false, player_by_computer = false;
    u32 hold_left = 0;
    std::vector<std::pair<LogOp, Bytes>> setup_mutations; // the operation and its bytes as logged
};

// Walks a whole log, validating it. Throws FormatError on a log that is not one.
LogSweep sweep_log(ByteSpan log);

// Writes a log. Each car's last logged input is kept, so a step logs only the inputs that changed.
class LogWriter {
public:
    // An operation and its bytes (`payload`'s, written by the caller).
    void op(LogOp kind, const ByteWriter& payload);
    void step(std::span<const CarInput> inputs, bool hold, bool player_by_computer, u32 hold_left);
    const Bytes& bytes() const { return log_.b; }
    u32 steps() const { return steps_; }
    void clear() { log_.b.clear(), last_.clear(), steps_ = 0; }
    // Takes a log's bytes and its steps over (a resumed race's record prefix), so the next step delta-encodes exactly
    // as the writer that wrote them would have — the continued stream is the uninterrupted one bit for bit.
    // Throws FormatError where the log is malformed or holds another count of steps.
    void resume_from(ByteSpan log, u32 steps);
    // Same as resume_from(log, steps), reusing an already-validated sweep of `log` (avoids re-scanning long logs).
    void resume_from(ByteSpan log, const LogSweep& sweep);
    // True where a sweep of `log` lands on exactly this writer's continuation state: a capture pins a log into a
    // checkpoint only when its own stream sweeps back to the state its writer is in (the sweep proven on the very log).
    bool matches_sweep(ByteSpan log) const;

private:
    ByteWriter log_;
    ByteWriter step_payload_; // reused between steps, bounded by the inputs of at most 32 cars
    std::vector<std::pair<CarInput, PadRecord>> last_; // each car's last logged input, its pad frame beside it
    u32 steps_ = 0;
};

// One step as the log holds it.
struct LoggedStep {
    std::vector<CarInput> inputs; // each `pad` pointing into `pads`
    std::vector<PadRecord> pads;
    bool hold = false, player_by_computer = true;
    u32 hold_left = 0;
};

// Reads a log back, an operation at a time. Throws FormatError on a log that is not one.
class LogReader {
public:
    explicit LogReader(ByteSpan log) : r_{log} {}
    bool done() const { return r_.done(); }
    // The next operation, and a reader of its bytes.
    LogOp next(ByteReader& payload);
    // A step's bytes (`payload` of a LogOp::Step) as the step's inputs: the cars not in it keep their last.
    // The reader owns the result, updated in place on each step.
    const LoggedStep& step(ByteReader& payload);

private:
    ByteReader r_;
    LoggedStep step_;
    std::vector<bool> has_pad_;
};

} // namespace gt4r::race
