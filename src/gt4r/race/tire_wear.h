#pragma once

// Tire wear choices for Quick Race and mod events (docs/PLAYING.md): Default keeps the race's own rule; a numeric
// choice forces wear on for eligible races and scales its rate. The keys are what config.ini and mod files store.

#include "gt4r/base/types.h"

#include <optional>
#include <string_view>

namespace gt4r {

enum class TireWearSetting : u8 { Default, One, Two, Four };

// The choices in display and key order.
constexpr TireWearSetting kTireWearChoices[4] = {TireWearSetting::Default, TireWearSetting::One, TireWearSetting::Two,
                                                 TireWearSetting::Four};

// The player-facing label ("Default", "1x", "2x", "4x").
const char* tire_wear_label(TireWearSetting s);
// The stored key ("default", "1x", "2x", "4x").
const char* tire_wear_key(TireWearSetting s);
// By a stored key, trimmed and case-insensitive; none for anything else.
std::optional<TireWearSetting> tire_wear_setting_from_key(std::string_view text);
// Whether the choice forces wear on (true except Default).
bool tire_wear_forced(TireWearSetting s);
// The wear-rate factor: 1 for Default and One, 2, 4 for the others.
float tire_wear_multiplier(TireWearSetting s);
// Resolves a race's setting: an explicit Quick Race choice other than Default wins; otherwise the mod event race's own
// scale applies; otherwise Default.
TireWearSetting resolve_tire_wear(TireWearSetting requested, TireWearSetting mod_scale);

// To and from the event files' scale (gt3r::data::ModEventRace::tire_wear_scale: 0 the race's own, 1, 2 or 4).
TireWearSetting tire_wear_from_scale(int scale);
int tire_wear_scale_of(TireWearSetting s);

} // namespace gt4r
