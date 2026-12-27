#include "gt4r/base/program_random.h"

#include <bit>

namespace gt4r {

u32 ProgramRandom::float_bits(u32 x) {
    if (!x) return 0;
    const int z = std::countl_zero(x);
    return (u32(126 - z) << 23) | ((x << ((z + 2) & 31)) >> 9);
}

float ProgramRandom::next01() { return std::bit_cast<float>(next01_bits()); }

} // namespace gt4r
