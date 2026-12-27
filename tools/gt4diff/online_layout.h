#pragma once

// The online public test's (SCUS-97436) car record and parameter block read in v1.01's layout, so that the checks made
// for v1.01's records run on its program (docs/specs/physics.md "The releases"): v1.01's places found in its record by
// the values of a race run in both programs alike, and in its block by its converter beside ours. Pointers into the
// record or the block are made pointers to v1.01's places in the copy; what v1.01's record has no place for in its
// record stays 0.

#include "ee.h"
#include "gt4r/base/types.h"
#include "gt4r/sim/online_layout.h"

#include <vector>

namespace gt4r::diff {

using sim::kOnlineTestBlockSize;
using sim::kOnlineTestCarSize;
using sim::online_test_block_place;
using sim::online_test_car_place;

// Its parameter block at `at` (0x116C bytes) as v1.01's (`size` bytes), its pointers made `to` + v1.01's place.
std::vector<u8> online_test_params(gt3r::diff::Ee& ee, u32 at, u32 size, u32 to);
// Its car record at `at` as v1.01's (0x10A0 bytes); pointers into the record made `to` + v1.01's place.
std::vector<u8> online_test_car(gt3r::diff::Ee& ee, u32 at, u32 to);

} // namespace gt4r::diff
