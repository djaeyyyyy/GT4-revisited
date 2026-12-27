#pragma once

// Gran Turismo 4's exact-race snapshot (the GSNP chunk of a suspend checkpoint): the whole deterministic state of a
// race at a completed tick, as detached plain data — no host pointers, callbacks, course references, transient output
// buffers or presentation state outside the race interface. Encoding is logical, fixed-width, little-endian and sectioned
// (docs/formats/suspend.md); it is never a copy of object memory.
//
// The snapshot is an accelerator beside the canonical input prefix (GRCP): a race built again from the prefix's setup
// and stepped through the prefix is the same race bit for bit, and the restore checks the installed snapshot against
// the checkpoint's race hash. What the construction of a race derives from the course, the program and the entries
// (specs, tables, wheel layouts, driver lines) is not here: it is the same again on a rebuild. What a step or a logged
// call can change is here, all of it.

#include "gt4r/base/types.h"
#include "gt4r/race/gadget_bodies.h"
#include "gt4r/race/race_flow.h"
#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/ai/pit_stops.h"
#include "gt4r/sim/collide.h"
#include "gt4r/sim/convert.h"
#include "gt4r/sim/equipment.h"
#include "gt4r/sim/record.h"
#include "gt4r/sim/session.h"

#include <optional>
#include <vector>

namespace gt4r::sim::suspend {

// SGLB: the session's counters and switches, and what it keeps per car outside the records.
struct SessionGlobalState {
    u64 steps = 0, run_steps = 0;
    u32 countdown = 0;
    u8 holding = 0;
    u32 random_state = 0;   // the flaps' stream (0x874D50)
    u32 rng_r = 0;          // the VU0 random's r
    s16 pylons_hit = 0;
    u32 active_on = 0;      // the active steering's switch
    u8 crossings_set = 0;
    float pending = 0;      // step()'s fraction of a step not yet run
    u8 course_kind = 0, course_road = 0;
    u8 loose = 0;
    u8 gt4_rules = 0;          // validation echo: the session runs Gran Turismo 4's rules
    u8 japan = 0, simplified_chinese = 0; // validation echoes of the release's rules
    bool online_test = false;
    u8 rule_kind = 0;
    u8 step_rate_fifty = 0;               // validation echo: the race's StepRate (50 Hz vs 60 Hz)
    // The race's hit rules and the aid block's race constants (rules::HitRules, rules::AidRace: the start speed is
    // rewritten at every step of a rolling start's run-up, so the block is race state, not setup).
    u8 hit_pylons = 0, hit_car_limit = 0, hit_wall_limit = 0, hit_penalty = 0;
    u8 aid_course_kind = 0;
    std::array<u8, 2> aid_speed_cap{};
    u8 aid_start_cap = 0, aid_fuel_cap = 0, aid_start_speed = 0;
    u32 aid_lap_length_bits = 0;
};

// SCAR: one car's deterministic state: the engine's mirror of the record (encoded sparsely by its field schema), Gran
// Turismo 4's own part of the record, the session's per-car bookkeeping, what the race gives the car between steps,
// and the completed tick's published state as the drivers read it.
struct CarSnapshot {
    gt3r::sim::exact::Car car;
    sim::Extra x;
    sim::ParamBlock block; // SPRM: the parameter block as the tire changes since the start left it
    collide::Body body;    // SBOD
    // The session's per-car state outside the record (Session::Extra).
    s32 checkpoint = -1; // distance_along's hint
    float last_v = 0;
    u8 has_v = 0;
    std::array<u8, 4> kinds{}, materials{};
    u8 prev_buttons = 0;
    std::array<float, 4> spin{};
    std::array<float, 4> rest_drop{};
    std::array<u8, 4> rest_set{}, airborne{};
    float contact = 0;
    u8 contact_kind = 0;
    s32 contact_car = -1;
    float wall_hit = 0, car_hit = 0;
    // What the session keeps of the car beside the step (its caller's and the race's bytes).
    rules::PadMail mail;
    std::array<s16, 2> wheel_options{1, 1};
    u8 hold_heading_valid = 0;
    u32 hold_heading_bits = 0;
    u8 line_heading_valid = 0;
    u32 line_heading_bits = 0;
    u8 pit_by_caller = 0;
    u32 start_counter = 0;
    u8 pace_kmh = 0;
    u8 back_crossings = 0;
    sim::Equipment equipment; // the entry's equipment as the race has it now (set_equipment may change it)
    race::CarState published; // states_[i], whole: the drivers read it before the next step's publish
};

// SAID: the computer drivers, whole: the field's bookkeeping, the per-car proximity and filters, and every driver's
// plan, traffic and B-spec state. The checks' bookkeeping (Incidents) is not serialized: it never decides a step.
struct DriverSnapshot {
    s32 car = 0;
    s32 control = 2;
    s32 index = 0;
    s32 drive_class = 0;
    ai::Params p;
    s32 line = 6, prev_line = 6, next = 0, mode = 0, next_kind = 0;
    u32 v_cur_bits = 0, v_next_bits = 0, blend_bits = 0;
    u16 arc_ticks = 0;
    s32 state = 0, status = 0, state_hold = 0;
    s16 cooldown = 0;
    s32 start_flag = 0, stop_count = 0, pit = 0;
    u8 overtake = 1;
    s32 pace = 2;
    u8 shift = 128;
    u32 pace_brake_bits = 0, pace_corner_bits = 0;
    u32 offset_bits = 0;
    u16 rand = 0;
    u32 corner_mult_bits = 0, brake_mult_bits = 0, alongside_mult_bits = 0;
    std::array<u32, 5> pd_last_bits{};
    u32 pd_rate_bits = 0;
    u8 suggest_on = 0;
    u32 suggest_speed_bits = 0;
    u8 suggest_firm = 0;
    std::array<u8, 0x40> record{}; // the B-spec driver's record of the race (car +0x8C)
    s32 car_class = 0;
    u32 steer_bits = 0, throttle_bits = 0, brake_bits = 0;
    u8 reverse = 0;
    u16 shift_lock = 0;
    float applied_throttle = 0;
    s32 prev_state = 0;
    float s = 0;
    u8 hit_front = 0, hit_rear = 0;
    u8 blip = 0;
    float look = 0;
    u32 eps_bits = 0, aim_x_bits = 0, aim_y_bits = 0;
    float brake_dist = 0, brake_to = 0;
    s32 kind = 0;
    u8 event_done = 0;
    bool ended = false; // Online calls finish again for a car which finished on the pit lane.
    // `ai` (Prologue's driver record) is not here: a Gran Turismo 4 session's drivers never use it, and a checkpoint
    // refuses Prologue, so it is the initial record on both sides.
};

// The proximity pass's results for one car (Field::Near).
struct NearSnapshot {
    std::array<u8, 8> zone{};
    u32 gap_left_bits = 0, gap_right_bits = 0, contact_bits = 0;
    s32 follow = -1, chain = 0;
    s32 threat = -1;
    u32 threat_gap_bits = 0, threat_rate_bits = 0;
};

struct FieldSnapshot {
    u32 hold_count = 0;
    u8 spread_live = 1;
    u64 steps = 0;
    u8 first_step = 1;
    u8 step_rate_fifty = 0; // validation echo (the race's StepRate)
    u32 clock = 0;
    // The rubber band (conductor +0x7C .. +0x94).
    u32 band_slow_bits = 0, band_slow_start_bits = 0, band_slow_full_bits = 0;
    u32 band_fast_bits = 0, band_fast_start_bits = 0, band_fast_full_bits = 0, band_global_bits = 0;
    s32 band_mode = 0;
    u8 band_on = 0;
    u8 limit_player = 0, limit_computer = 0;
    // Per car, driven or not: the place as the drivers keep it, the proximity pass's results, the pit lane and tire
    // marks, the filters the field keeps where the cars do not give them, the time scale (F +0x444).
    std::vector<s32> ranks;
    std::vector<NearSnapshot> near;
    std::vector<std::array<u8, 2>> marks;
    std::vector<u32> lat_v_bits, lat_x_bits, rate_bits, last_s_bits, scale_bits;
    std::vector<DriverSnapshot> drivers; // the driven cars (car index in each)
};

// SPIT: the pit stops, whole. The flow's message times are the program's constant table and the stop line the
// course's, both rederived with the race; what a step can change is here.
struct PitCarSnapshot {
    ai::PitCar car;
    u32 last_d_bits = 0;
    s32 last_lap = 0, stops = 0, lap_state = 0;
    std::array<ai::PitStops::StopRecord, 4> records{};
    u8 default_choice = 0;
    u8 pending_valid = 0;
    std::array<u8, 4> pending{}; // command, front, rear, fuel
    u8 took_default = 0, recorded = 0;
};

struct PitSnapshot {
    u8 japan = 0;
    u8 step_rate_fifty = 0; // validation echo
    std::array<gt3r::s8, 4> axle{1, 1, -1, -1};
    std::vector<PitCarSnapshot> cars;
};

// SFLW: the race's flow (race/race_flow.h): the start's hold, the clock, every car's crossings and times, the order.
struct FlowSnapshot {
    u8 signal_start = 0;
    std::vector<s64> claims;
    std::vector<race::RaceFlow::CarRecord> cars;
    std::vector<u32> order;
    std::vector<u32> practice;
    s32 hold = 0, hold_total = 0;
    s64 clock = 0;
    u8 clock_running = 0;
    s32 finishers = 0;
    u8 step_rate_fifty = 0;
    s32 player_finish_steps = -1, started_steps = -1;
};

// SWLD: the race world's bookkeeping beside the simulation (app/race_world.h): what its methods change between steps.
struct WorldSnapshot {
    std::vector<std::pair<s32, u8>> commands; // each driven car's B-spec pace and overtake (car index, packed)
    u8 computer_player = 0;
    std::vector<u8> ended;
    std::vector<float> pace_kmh;
    std::vector<u8> left_pits, pit_asked;
    u8 bspec_driven = 0;
    float player_ps = 0;
    u8 oil_from_valid = 0;
    float oil_from = 0;
    u32 gadget_hits = 0;
    std::vector<race::GadgetBodies::Body> gadget_bodies;
    u32 weather_steps = 0; // a mod course's weather's clock in race steps
    // The inputs the cars took in the last step (taken): the log has them, but the first post-resume step's
    // delta encoding reads them as the last logged, so they are validated, not serialized (suspend.md "SWLD").
};

// The whole snapshot. `field` is absent for a race without the computer drivers (the stand-in simulation's, which a
// checkpoint refuses), `pits` for one without pit stops.
struct RaceSnapshot {
    SessionGlobalState global;
    std::vector<CarSnapshot> cars;
    std::optional<FieldSnapshot> field;
    std::optional<PitSnapshot> pits;
    FlowSnapshot flow;
    WorldSnapshot world;
};

struct SnapshotPackage {
    u64 checkpoint_tick = 0;
    u64 race_hash = 0;
    u32 car_count = 0;
    u32 feature_flags = 0;
    RaceSnapshot state;
};

Bytes encode_snapshot(const RaceSnapshot& state, u64 checkpoint_tick, u64 race_hash, u32 feature_flags);
SnapshotPackage parse_snapshot(ByteSpan bytes);

// The deterministic race hash: FNV-1a over the canonical section bytes (SGLB .. SWLD, before compression), so it
// catches drift in fuel, wear, the parameter blocks, pit timers, B-spec experience, the drivers' random draws and the
// flow's counters alike. Computed over the same encoding the checkpoint carries.
u64 snapshot_hash(const RaceSnapshot& state);

// Friends of the objects (sim/session.h, sim/ai/drivers.h, sim/ai/pit_stops.h, race/race_flow.h): capture the
// deterministic state after a completed tick, and install validated state into objects freshly constructed from the
// same canonical setup. Install is internal to checkpoint validation/instantiation.
RaceSnapshot capture_snapshot(const sim::Session& session, const sim::ai::Field* field, const sim::ai::PitStops* pits,
                              const race::RaceFlow& flow);
void install_snapshot(sim::Session& session, sim::ai::Field* field, sim::ai::PitStops* pits, race::RaceFlow& flow,
                      const RaceSnapshot& state);

// The capture/install access for one object at a time (the world fills SWLD itself, app/race_world.cpp).
void capture_session(const sim::Session& session, SessionGlobalState& global, std::vector<CarSnapshot>& cars);
SessionGlobalState capture_session_global(const sim::Session& session);
std::vector<CarSnapshot> capture_session_cars(const sim::Session& session);
FieldSnapshot capture_field(const sim::ai::Field& field);
PitSnapshot capture_pits(const sim::ai::PitStops& pits);
FlowSnapshot capture_flow(const race::RaceFlow& flow);

// The field's capture/install where its driver and proximity types are complete (sim/ai/drivers.cpp: the friend of
// the field, declared here so both translation units share it).
struct FieldAccess {
    static FieldSnapshot capture(const sim::ai::Field& field);
    static void install(sim::ai::Field& field, const FieldSnapshot& state);
};
void install_session(sim::Session& session, const SessionGlobalState& global, const std::vector<CarSnapshot>& cars);
void install_field(sim::ai::Field& field, const FieldSnapshot& state);
void install_pits(sim::ai::PitStops& pits, const PitSnapshot& state);
void install_flow(race::RaceFlow& flow, const FlowSnapshot& state);

} // namespace gt4r::sim::suspend
