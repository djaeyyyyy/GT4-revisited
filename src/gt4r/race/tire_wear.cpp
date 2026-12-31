// Tire wear choices for Quick Race and mod events (tire_wear.h).

#include "gt4r/race/tire_wear.h"

#include <cctype>
#include <iterator>

namespace gt4r {

namespace {
constexpr const char* kLabels[4] = {"Default", "1x", "2x", "4x"};
constexpr const char* kKeys[4] = {"default", "1x", "2x", "4x"};
constexpr float kMultipliers[4] = {1.0f, 1.0f, 2.0f, 4.0f};
} // namespace

const char* tire_wear_label(TireWearSetting s) { return kLabels[size_t(s)]; }

const char* tire_wear_key(TireWearSetting s) { return kKeys[size_t(s)]; }

std::optional<TireWearSetting> tire_wear_setting_from_key(std::string_view text) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
    if (text.empty()) return std::nullopt;
    for (size_t i = 0; i < std::size(kKeys); ++i) {
        const std::string_view key = kKeys[i];
        if (key.size() != text.size()) continue;
        bool equal = true;
        for (size_t j = 0; j < key.size(); ++j)
            if (std::tolower(static_cast<unsigned char>(text[j])) != key[j]) equal = false;
        if (equal) return kTireWearChoices[i];
    }
    return std::nullopt;
}

bool tire_wear_forced(TireWearSetting s) { return s != TireWearSetting::Default; }

float tire_wear_multiplier(TireWearSetting s) { return kMultipliers[size_t(s)]; }

TireWearSetting resolve_tire_wear(TireWearSetting requested, TireWearSetting mod_scale) {
    if (tire_wear_forced(requested)) return requested;
    return tire_wear_forced(mod_scale) ? mod_scale : TireWearSetting::Default;
}

TireWearSetting tire_wear_from_scale(int scale) {
    return scale == 1 ? TireWearSetting::One : scale == 2 ? TireWearSetting::Two : scale == 4 ? TireWearSetting::Four : TireWearSetting::Default;
}

int tire_wear_scale_of(TireWearSetting s) { return s == TireWearSetting::One ? 1 : s == TireWearSetting::Two ? 2 : s == TireWearSetting::Four ? 4 : 0; }

} // namespace gt4r
