// Fuel usage choices for Quick Race and mod events (fuel_usage.h).

#include "gt4r/race/fuel_usage.h"

#include <cctype>
#include <iterator>

namespace gt4r {

namespace {
constexpr const char* kLabels[4] = {"Default", "1x", "2x", "4x"};
constexpr const char* kKeys[4] = {"default", "1x", "2x", "4x"};
constexpr float kMultipliers[4] = {1.0f, 1.0f, 2.0f, 4.0f};
} // namespace

const char* fuel_usage_label(FuelUsageSetting s) { return kLabels[size_t(s)]; }

const char* fuel_usage_key(FuelUsageSetting s) { return kKeys[size_t(s)]; }

std::optional<FuelUsageSetting> fuel_usage_setting_from_key(std::string_view text) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
    if (text.empty()) return std::nullopt;
    for (size_t i = 0; i < std::size(kKeys); ++i) {
        const std::string_view key = kKeys[i];
        if (key.size() != text.size()) continue;
        bool equal = true;
        for (size_t j = 0; j < key.size(); ++j)
            if (std::tolower(static_cast<unsigned char>(text[j])) != key[j]) equal = false;
        if (equal) return kFuelUsageChoices[i];
    }
    return std::nullopt;
}

bool fuel_usage_forced(FuelUsageSetting s) { return s != FuelUsageSetting::Default; }

float fuel_usage_multiplier(FuelUsageSetting s) { return kMultipliers[size_t(s)]; }

FuelUsageSetting resolve_fuel_usage(FuelUsageSetting requested, FuelUsageSetting mod_scale) {
    if (fuel_usage_forced(requested)) return requested;
    return fuel_usage_forced(mod_scale) ? mod_scale : FuelUsageSetting::Default;
}

FuelUsageSetting fuel_usage_from_scale(int scale) {
    return scale == 1 ? FuelUsageSetting::One : scale == 2 ? FuelUsageSetting::Two : scale == 4 ? FuelUsageSetting::Four : FuelUsageSetting::Default;
}

int fuel_usage_scale_of(FuelUsageSetting s) { return s == FuelUsageSetting::One ? 1 : s == FuelUsageSetting::Two ? 2 : s == FuelUsageSetting::Four ? 4 : 0; }

} // namespace gt4r
