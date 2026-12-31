#pragma once

// A car file's lamps (docs/formats/model.md "Car info": info +0x18, +0x20, +0x28), as the engine's
// lamp lists (race/car_lamp_list.h) hold them: what the race lights and a mod car's [lamps] section
// writes.

#include "base/bytes.h"
#include "race/car_lamp_list.h"

namespace gt4r::race {

// The head (lit with the lights), tail and brake lists, at most 32 each; a record's power (its
// exponent, at most 2^20), its flashing pattern and phase, and whether it is on the stock spoiler.
gt3r::race::LampDefs read_car_lamps(gt3r::ByteSpan file, size_t info);

} // namespace gt4r::race
