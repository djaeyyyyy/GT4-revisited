#pragma once

// Gran Turismo 4's own routines of the race step (rules.h): the hybrid one-speed box (gearbox kind 3: the Toyota Prius G
// and G Touring), 0x368628, which the axle step (0x36D818) runs in place of the engine and clutch: an engine whose speed
// follows a target of its own, a motor on the driveline, and a store between them.

#include "gt4r/sim/car_layout.h"
#include "gt4r/sim/rules.h"

#include <functional>

namespace gt4r::sim::rules {

// The car's hybrid state (car + 0x788; the set-up 0x3683C8 starts it: the store full, the rest 0).
struct HybridState {
    F engine_target;  // +0x00 the speed the engine's speed follows (rad/s)
    F store;          // +0x04 the store's charge, 0 .. 1
    u8 flags = 0;     // +0x08 the display's flags: 1 braking or the engine driving, 2 regenerating (neither, a demand below
                      // 0), 4 braking or driving, 8 the engine running or the store not full, 0x10 charging, 0x20 drawing
    u8 mode = 0;      // +0x09 0 a full store, 1 between, 2 low (by the store's eighths: below 6.2 / 1.5, from 6.8 / 2.5)
};
template <class X, class V> void hybrid_fields(X& x, V&& v) {
    using layout::Block;
    v("hybrid.engine_target", -1, Block::Car, 0x788, x.engine_target), v("hybrid.store", -1, Block::Car, 0x78C, x.store);
    v("hybrid.flags", -1, Block::Car, 0x790, x.flags), v("hybrid.mode", -1, Block::Car, 0x791, x.mode);
}

// What 0x368628 reads of the program: its fuel rate by engine speed (0x620BA8 for an up-shift class of 1, 0x620BF8 otherwise),
// the power it asks for by speed (0x620C80 at a throttle of 0.1 and above, 0x620C90 below), and the engine speed that gives a
// power (0x620CA0: made at the car's set-up by 0x368260 from the engine's curve: power in kW against its speed).
struct HybridTables {
    ex::Table<12> fuel_class1, fuel_other, power_up, power_low;
};
HybridTables hybrid_tables(const Program& program);
// ... at another program's places of the four tables (Prologue's).
HybridTables hybrid_tables(const Program& program, u32 fuel_class1, u32 fuel_other, u32 power_up, u32 power_low);
// 0x368260: the engine's power (kW) against its speed, from 0, of an engine curve (the program makes it once, for the race's
// first hybrid car; ours for each).
ex::Table<12> hybrid_engine_speeds(const ex::Table<24>& torque);

// 0x348368 (the input phase, a pad's 0x349418 and a computer's 0x3F3400, for gearbox kind 3): the clutch's request: none while
// the start or the hold counter holds the car or for a stopped driver (kind 8); with the clutch open, requested while the
// brake is below 0.1; with it closed, kept unless braking above 0.1 within 1 km/h of standstill.
void hybrid_clutch_request(ex::Car& c);

// 0x3683C8: the state at the car's set-up.
void hybrid_start(HybridState& h);

// 0x368628: the box's torque to the driveline for this step (the engine's share plus the motor's), the engine's speed set,
// the fuel counted, the store charged or drawn. `engine_torque` is 0x3554A0 at a throttle.
struct DriveExtra;
F hybrid_box(ex::Car& c, DriveExtra& x, HybridState& h, const HybridTables& t, u16 idle_rpm);
// The same of what it reads of its car (Prologue's 0x3CC448, the same routine).
struct HybridCar {
    u8 shift_class = 0, driven_axle = 0; // the driveline's +0x13 and driven axle
    F ratio;                             // its ratio of the car's gear
    std::function<F(F)> torque;          // the engine's torque at a throttle
    std::function<F(F)> speed;           // the engine's speed that gives a power (hybrid_engine_speeds)
    F* fuel = nullptr;                   // the fuel used
    bool fuel_hourly = false;            // the fuel tables are an hour's (Prologue's: over 3,600)
    std::function<void()> burnt;         // (after the fuel is counted)
};
F hybrid_box(ex::Car& c, const HybridCar& k, HybridState& h, const HybridTables& t, u16 idle_rpm);

} // namespace gt4r::sim::rules
