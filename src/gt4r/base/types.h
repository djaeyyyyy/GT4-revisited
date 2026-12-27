#pragma once

// The shared engine's basic types under our namespace.

#include "base/bytes.h"

namespace gt4r {

using gt3r::Bytes;
using gt3r::ByteSpan;
using gt3r::FormatError;
using gt3r::rd16;
using gt3r::rd32;
using gt3r::s16;
using gt3r::s32;
using gt3r::s64;
using gt3r::u16;
using gt3r::u32;
using gt3r::u64;
using gt3r::u8;

// The most cars a race can hold (the shared engine's exact::kMaxCars) and the opponents beside the player.
constexpr int kMaxRaceCars = 32;
constexpr int kMaxOpponents = kMaxRaceCars - 1;

} // namespace gt4r
