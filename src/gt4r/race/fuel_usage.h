#pragma once

// Fuel usage choices for Quick Race and mod events (docs/PLAYING.md): Default keeps the race's own rule; a numeric
// choice forces fuel use on for eligible races and scales its rate. The keys are what config.ini and mod files store.

#include "gt4r/base/types.h"

#include <optional>
#include <string_view>

namespace gt4r {

enum class FuelUsageSetting : u8 { Default, One, Two, Four };

// The choices in display and key order.
constexpr FuelUsageSetting kFuelUsageChoices[4] = {FuelUsageSetting::Default, FuelUsageSetting::One, FuelUsageSetting::Two,
                                                   FuelUsageSetting::Four};

// The player-facing label ("Default", "1x", "2x", "4x").
const char* fuel_usage_label(FuelUsageSetting s);
// The stored key ("default", "1x", "2x", "4x").
const char* fuel_usage_key(FuelUsageSetting s);
// By a stored key, trimmed and case-insensitive; none for anything else.
std::optional<FuelUsageSetting> fuel_usage_setting_from_key(std::string_view text);
// Whether the choice forces fuel use on (true except Default).
bool fuel_usage_forced(FuelUsageSetting s);
// The fuel-rate factor: 1 for Default and One, 2, 4 for the others.
float fuel_usage_multiplier(FuelUsageSetting s);
// Resolves a race's setting: an explicit Quick Race choice other than Default wins; otherwise the mod event race's own
// scale applies; otherwise Default.
FuelUsageSetting resolve_fuel_usage(FuelUsageSetting requested, FuelUsageSetting mod_scale);

// To and from the event files' scale (gt3r::data::ModEventRace::fuel_usage_scale: 0 the race's own, 1, 2 or 4).
FuelUsageSetting fuel_usage_from_scale(int scale);
int fuel_usage_scale_of(FuelUsageSetting s);

} // namespace gt4r
