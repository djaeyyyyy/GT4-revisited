#include "gt4r/net/cpu_skill.h"

#include <algorithm>
#include <map>
#include <string_view>
#include <vector>

namespace gt4r::net {

namespace {
constexpr std::string_view kLevels[kCpuSkills] = {"am_", "pr_", "ex_"}; // the events' labels by level
}

const char* cpu_skill_name(int skill) {
    static const char* const n[kCpuSkills] = {"Beginner", "Professional", "Extreme"};
    return n[std::clamp(skill, 0, kCpuSkills - 1)];
}

std::array<u8, 16> pack_cpu_driver(const CpuDriver& d) {
    std::array<u8, 16> b{};
    std::copy(d.throttle.begin(), d.throttle.end(), b.begin());
    std::copy(d.brake.begin(), d.brake.end(), b.begin() + 4);
    std::copy(d.corner.begin(), d.corner.end(), b.begin() + 8);
    return b;
}

CpuDriver unpack_cpu_driver(const std::array<u8, 16>& b) {
    CpuDriver d;
    for (size_t k = 0; k < 4; ++k) d.throttle[k] = std::min<u8>(b[k], 100), d.brake[k] = std::min<u8>(b[4 + k], 100), d.corner[k] = std::min<u8>(b[8 + k], 100);
    return d;
}

CpuDriver common_cpu_driver(std::span<const db::RaceEvent> events, int skill) {
    const std::string_view level = kLevels[std::clamp(skill, 0, kCpuSkills - 1)];
    std::map<std::array<u8, 16>, int> seen;
    for (const db::RaceEvent& e : events)
        if (e.label.rfind(level, 0) == 0) ++seen[pack_cpu_driver({e.ai_throttle, e.ai_brake, e.ai_corner})];
    const auto most = std::max_element(seen.begin(), seen.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    return most == seen.end() ? CpuDriver{} : unpack_cpu_driver(most->first);
}

std::array<CpuDriver, kCpuSkills> cpu_drivers(std::span<const db::RaceEvent> events) {
    std::array<CpuDriver, kCpuSkills> out;
    for (int k = 0; k < kCpuSkills; ++k) out[size_t(k)] = common_cpu_driver(events, k);

    // Spec II has more full-pace Professional races than intermediate ones. For the lobby, choose the most
    // common Professional setting strictly between the other two, if the disc supplies one. A zero means 100%.
    const auto pace = [](const CpuDriver& driver) {
        auto bytes = pack_cpu_driver(driver);
        for (u8& p : bytes) if (p == 0 || p > 100) p = 100;
        return bytes;
    };
    const auto beginner = pace(out[0]), normal = pace(out[1]), extreme = pace(out[2]);
    if (normal != beginner && normal != extreme) return out;
    std::vector<db::RaceEvent> intermediate;
    for (const db::RaceEvent& event : events) {
        if (!event.label.starts_with(kLevels[1])) continue;
        const auto candidate = pace({event.ai_throttle, event.ai_brake, event.ai_corner});
        if (candidate == beginner || candidate == extreme) continue;
        bool between = true;
        for (size_t i = 0; i < candidate.size(); ++i)
            if (candidate[i] < beginner[i] || candidate[i] > extreme[i]) between = false;
        if (between) intermediate.push_back(event);
    }
    if (!intermediate.empty()) out[1] = common_cpu_driver(intermediate, 1);
    return out;
}

std::array<CpuDriver, kCpuSkills> cpu_drivers(const db::RaceEvents& events) {
    std::vector<db::RaceEvent> all;
    for (const std::string& label : events.labels())
        if (std::any_of(std::begin(kLevels), std::end(kLevels), [&](std::string_view l) { return label.rfind(l, 0) == 0; }))
            if (std::optional<db::RaceEvent> e = events.event(label)) all.push_back(std::move(*e));
    return cpu_drivers(all);
}

} // namespace gt4r::net
