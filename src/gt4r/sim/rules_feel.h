#pragma once

// Gran Turismo 4's own routines of the race step (rules.h): what phase 19 makes for the player and the views: the pad's
// vibration (0x36CEE8), the view's follower of the heading and pitch (0x345658) and the body's sway against the ground
// (0x34A668, 0x34A788). Their state lives in the conductor, per car (its index, F + 0x440): cond + 0xCA58 + 0x10 k (the
// pad) and cond + 0xCAB8 + 0x30 k (the views).

#include "gt4r/sim/car_layout.h"
#include "gt4r/sim/rules.h"

namespace gt4r::sim::rules {

// A car's block at cond + 0xCAB8 + 0x30 k (0x3455F0 sets it at the car's set-up: the lags at the heading and pitch, the
// rest 0). +0x1C .. +0x24 are the collision step's results (§7).
struct ViewState {
    F heading, heading_rate, heading_acc; // +0x00 / +0x04 / +0x08 a follower of the heading (its acceleration kept)
    F pitch, pitch_rate;                  // +0x0C / +0x10 a follower of the pitch
    F sway_pitch_rate, sway_pitch;        // +0x14 / +0x18 the body's pitch against the ground's, followed (0x34A668)
    F jolt_forward, jolt_side;            // +0x1C / +0x20 a hit's change of velocity along the body and across it, scaled (view_jolt)
    u32 jolt = 0;                         // +0x24 1 for the step that made them
    F sway_roll_rate, sway_roll;          // +0x28 / +0x2C the same for the roll (0x34A788)
};
constexpr u32 kViewBlock = 0xCAB8, kViewSize = 0x30, kPadBlock = 0xCA58, kPadSize = 0x10;

// What these routines read of the record that the engine's mirror has no member for.
struct FeelExtra {
    F blend; // car + 0x554: the step's blend between the last step's attitude and this one's (0x344858 ..; 0 in the races seen)
    ViewState view;          // (the conductor's, cond + 0xCAB8 + 0x30 k)
    std::array<u8, 2> pad{}; // (the conductor's, cond + 0xCA58 + 0x10 k)
    std::array<F, 4> anim;   // car + 0x778: the driver's animation's slots (2 the throttle, 3 the brake followed: 0x344040)
};
template <class X, class V> void feel_fields(X& x, V&& v) {
    v("feel.blend", -1, layout::Block::Car, 0x554, x.blend);
    for (int k = 0; k < 4; ++k) v("feel.anim", k, layout::Block::Car, 0x778 + 4 * u32(k), x.anim[size_t(k)]);
}

// What the routines read of the program, as the race's start leaves it.
struct FeelTables {
    F view_heading_gain, view_heading_damp; // 0x69F4C8 / 0x69F4D0 (120, 15)
    u8 sway_pitch_on = 0, sway_roll_on = 0; // 0x6202B0 / 0x6202B5
    // 0x6202C8 .. (0x34A4B8 from the bytes 0x6202B1 .. 0x6202B9): per sway its limit (x 0.1 degree), gain (x 0.1), spring and
    // damping.
    std::array<F, 4> sway_pitch{}, sway_roll{};
    std::array<F, 32> cue{}; // 0x843630 ..
    // 0x6202BA .. 0x6202C0: the hits' record for the in-car view (view_jolt): on, the speeds' bytes (km/h).
    std::array<u8, 7> jolt_bytes{};
    // The online public test's view follower (0x2063D8): per pad (the race's pad is 0, 0x21CFC0) its view setting (the
    // controller settings' +0x00 + pad: 1 follows the velocity's heading, 2 holds the heading), and its gain and damping
    // toward the target and away from it (index 2 pad + 1 away; +0x02 / +0x04 / +0x06 / +0x08 + pad, as 0x2062D0 makes them
    // at the race's start).
    bool online_test = false;
    std::array<u8, 2> view_mode{};
    std::array<F, 4> view_gain{}, view_damp{};
    // Spec II's module (docs/formats/spec_ii.md "The program's module: races"): no pitch sway (0x20B590 returns), no hit's
    // jolt (0x20B718 answers 0), the engine sound's levels as engine_sound says.
    bool spec_ii = false;
};
// The gain and damping the module writes over the view follower's at every start (0x6635DA ..): the loose chase view's or not.
void set_loose_chase(FeelTables& t, bool loose);
// 0x34A4B8's last part (0x6202E8 .. 0x6202F8, at the race's start): a hit's change of velocity counts past `floor` (byte
// 0x6202BB km/h; 2.78 m/s), is held to `cap` (0x6202BC, 55.6; one more than the floor where they are equal), both raised by
// 0x6202C0 on a course of kind 2 and 0x6202BF on kind 3 (K + 0xCBDD); it is kept as `base` (0x6202BD, 0.278 m/s) at the
// floor rising by `gain` per m/s (to 0x6202BE, 13.9, at the cap: 0.258).
struct JoltLimits {
    bool on = false; // 0x6202BA
    F floor, cap, base, gain;
};
JoltLimits jolt_limits(const FeelTables& t, u8 course_kind);
// 0x3F4C18's part (the collision step's results back to a car): with `on`, the change of velocity the step made (`after`,
// the body's, less the record's F + 0x544) along the body's axes F + 0x0C and across them F + 0x18, when its size is past the
// floor, scaled to the kept size into +0x1C / +0x20 with +0x24 set; a step after one with +0x24 set only clears it. The
// in-car view's jolt (race/drive_camera.h) reads them.
void view_jolt(const ex::Car& c, const ex::Vec3& after, ViewState& v, const JoltLimits& l);
// 0x843630 .. (32 words) as 0x34F6A0 makes them at the race's start from the cue bytes 0x622690 .. (after 0x3FAA10's fix-ups):
// the engine sound's level scales at +0x64 .. +0x70, the others the steering force's and the cues' ❓.
constexpr u32 kCueTable = 0x843630, kCueBytes = 0x622690;
std::array<F, 32> cue_table(const u8* bytes);  // from the 0x30 fixed bytes at kCueBytes
FeelTables feel_tables(const Program& program);
constexpr u32 kSwayBytes = 0x6202B0;
// From the bytes 0x6202B0 .. 0x6202B9.
std::array<F, 8> sway_constants(const u8* bytes);

// 0x3455F0: the view block at a car's set-up.
void view_start(const ex::Car& c, ViewState& v);
// 0x345658: the heading's follower (a = gain x (heading - lag) - damping x rate, its rate moved by the mean of this and
// the last acceleration) and the pitch's (20, 10); F + 0x5FC / + 0x600 the angles less their lags. The online public test's
// (0x2063D8): the gains by the pad and by whether the view moves away from its target, the rate moved by this step's
// acceleration alone, the pitch's target eased: x 6 / pi, at most 1, over 0.8 to 0.96 - (1 - it)^2, x pi / 6 (its sign
// kept); with view setting 1 a car over 5 km/h is followed along its velocity, with 2 the heading is not followed.
void view_follow(ex::Car& c, ViewState& v, const FeelTables& t);
// 0x34A668 / 0x34A788: the body's pitch (roll) against the ground's at the step's blend (`blend`, car + 0x554), held within
// the limit, followed by a spring.
void sway(const ex::Car& c, ViewState& v, const FeelTables& t, F blend);

// 0x350080 (phase 19): the engine sound's levels (F + 0x604 the engine's: the load's distance from the friction's share plus
// that share, half with the clutch not locked; + 0x605 the intake's: 1 - (1 - the load over the friction's rest)^16 x 0.6 +
// 0.4; each x 127 x its scale, averaged with the last step's; a hybrid's halved and both 0 while its engine is below idle;
// + 0x606 the turbo's spool and F + 0x504 the blow-off each times its scale; all 0 for a car not drawn as one in the race
// (draw mode 3; the online public test's 0x212CD8: 3 or more). Spec II's (its module's 0x212D68 .. 0x212DC0): a hybrid's engine
// is not silenced under its idle, and a load under 0.105 counts as the car's roll for a car a computer drives (control 1 or 2,
// or a driver kind not 0), else 0.5, with the intake's last level forgotten, so an engine off the throttle stays heard.
void engine_sound(ex::Car& c, const FeelTables& t, u8 gearbox_kind, int draw_mode);

// 0x36CEE8: the pad's vibration into `pad` (cond + 0xCA58 + 0x10 k: +0x01 the level 0 .. 127; a car a computer drives both
// bytes 0): the strongest of the driving and braking forces at the wheels ahead of the center of gravity (the driving x
// their mean squared slip ratio + 0.1), a wall's hit (F + 0x610), and the bumps (the dampers' forces, every wheel) and kerb
// strips under the wheels ahead (surfaces 1, 10, 11, 21: the load times the speed) while the start does not hold the car. The online
// public test's (0x2311A8, `online_test`) leaves a wheel ahead without load out of the forces, the slip and their count.
void pad_rumble(const ex::Car& c, const WheelLayout& l, std::array<u8, 2>& pad, bool online_test = false);

} // namespace gt4r::sim::rules
