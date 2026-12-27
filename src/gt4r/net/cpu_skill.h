#pragma once

// How well the host's CPU cars drive (docs/specs/net.md "CPU cars"): the game's three event levels, Beginner, Professional and
// Extreme. A level's numbers are those most of the disc's own events of that level give their computer drivers (RACE: the
// throttle, braking and arcs' speed percents of each driveline class).

#include "gt4r/formats/db/race_events.h"

#include <array>
#include <span>

namespace gt4r::net {

constexpr int kCpuSkills = 3, kDefaultCpuSkill = 1;
const char* cpu_skill_name(int skill); // "Beginner", "Professional", "Extreme"

// The driver as it travels (gt3r::net::Settings::CpuCar::driver): throttle, braking and arcs of the four driveline classes, the rest 0.
struct CpuDriver {
    std::array<u8, 4> throttle{}, brake{}, corner{};
    bool operator==(const CpuDriver&) const = default;
};
std::array<u8, 16> pack_cpu_driver(const CpuDriver& d);
CpuDriver unpack_cpu_driver(const std::array<u8, 16>& bytes); // (a percent over 100 is taken as 100)

// The most common driver among events of a level ("am_", "pr_", "ex_"); all 0 (the program's full pace) when there is none.
CpuDriver common_cpu_driver(std::span<const db::RaceEvent> events, int skill);
// The levels of the disc's events, easiest first. Prefer a distinct Professional pace when its most common
// setting duplicates a neighboring level.
std::array<CpuDriver, kCpuSkills> cpu_drivers(std::span<const db::RaceEvent> events);
std::array<CpuDriver, kCpuSkills> cpu_drivers(const db::RaceEvents& events);

} // namespace gt4r::net
