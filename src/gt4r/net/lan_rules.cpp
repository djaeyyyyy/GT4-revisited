#include "gt4r/net/lan_rules.h"

namespace gt4r::net {

namespace {

// Gran Turismo 4's constants as its routines load them (SCUS-97328 v1.01; the disc test lan_rules_equal_the_program
// reads them from the program's code).
// The tire wear (0x354F30): setting 1's constants 0x354F58 .. 0x354F68, setting 2's 0x354F34, 0x354F4C, 0x354F98 .. 0x354FA8.
constexpr std::array<u8, 9> kWear1 = {8, 40, 12, 1, 5, 4, 0, 5, 5};
constexpr std::array<u8, 9> kWear2 = {6, 40, 12, 1, 5, 3, 0, 4, 5};
// The boost (0x354EB8): a percent, the gap it starts past (m), the gap it is full at (in 10 m). Setting 1's percent 0x354EDC, both
// gaps 0x354ED8; setting 2's percent and full gap 0x354ECC, the first gap 0x354EF8. The online public test's own (0x217A38):
// 0x217A58 .. 0x217A64, and 0x217A48, 0x217A68, 0x217A6C.
struct Boost {
    u8 pct, start_m, full_10m;
};
constexpr Boost kBoost[2] = {{7, 20, 20}, {20, 10, 20}};
constexpr Boost kTestBoost[2] = {{5, 100, 30}, {10, 30, 20}};

} // namespace

std::array<u8, 9> lan_wear(const sim::Program& program, int tire_damage) {
    if (!program.known() || tire_damage < 1 || tire_damage > 2) return {};
    std::array<u8, 9> wear = tire_damage == 1 ? kWear1 : kWear2;
    if (program.release() == sim::Release::OnlineTest) wear[3] = wear[4] = 0; // (its online battle's, 0x208420: no cold tires)
    return wear;
}

void lan_boost(const sim::Program& program, int boost, sim::ai::Pace& pace) {
    if (!program.known() || boost < 1 || boost > 2) return;
    pace.band_mode = 0;
    pace.slow_pct = pace.slow_start_m = pace.slow_full_10m = 0;
    const Boost& b = (program.release() == sim::Release::OnlineTest ? kTestBoost : kBoost)[boost - 1];
    pace.fast_pct = b.pct, pace.fast_start_m = b.start_m, pace.fast_full_10m = b.full_10m;
    pace.fast = float(pace.fast_pct) * 0.01f, pace.fast_start = float(pace.fast_start_m), pace.fast_full = float(pace.fast_full_10m) * 10.0f;
}

} // namespace gt4r::net
