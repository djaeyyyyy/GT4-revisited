#pragma once

// The online public test's (SCUS-97436; Spec II's program is the same) car record and parameter block beside v1.01's
// (docs/specs/physics.md "The releases"): v1.01's places found in its record by the values of a race run in both programs
// alike, and in its block by its converter beside ours. Its record is 0x4540 bytes (v1.01's 0x10A0), its block 0x116C.

#include "gt4r/base/types.h"

#include <span>

namespace gt4r::sim {

constexpr u32 kOnlineTestCarSize = 0x4540, kOnlineTestBlockSize = 0x116C;

// v1.01's place in the car record -> its (0 when it has none; v1.01's 0 is its 0).
u32 online_test_car_place(u32 us);
// Its place in the car record -> v1.01's (~0u when v1.01 has none).
u32 online_test_car_back(u32 o);
// v1.01's place in the parameter block -> its (0 when it has none).
u32 online_test_block_place(u32 us);
// Its place in the parameter block -> v1.01's (~0u when v1.01 has none).
u32 online_test_block_back(u32 o);
// Its car record (0x4540 bytes) in v1.01's layout (0x10A0 bytes): each of v1.01's words that has a place taken from it, the
// others 0. Pointers are copied as they are.
Bytes online_test_car_as_ours(std::span<const u8> record);

} // namespace gt4r::sim
