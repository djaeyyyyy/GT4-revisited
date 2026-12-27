#pragma once

// The program's random numbers (MRandom; 0x579330, 0x578598): a state stepped as s = 17 s + 17, each step giving the state
// xor the state with its halves swapped. The online public test's step (its 0x609190) gives instead the state's four
// bytes, lowest first, through a CRC-32 started at 0 and not inverted at its end (its table at 0x731DB0). The
// race's generator is sim::ai::RaceRandom.

#include "gt4r/base/types.h"

namespace gt4r {

struct ProgramRandom {
    u32 s;
    bool crc = false; // the online public test's
    u32 step() {
        s = s * 17 + 17;
        if (!crc) return s ^ ((s << 16) | (s >> 16));
        u32 m = s;
        for (int bit = 0; bit < 32; ++bit) m = (m >> 1) ^ (m & 1 ? 0xEDB88320u : 0);
        return m;
    }
    // A draw made into a float in [0, 1) by hand (0x578598), as its bits: exponent 126 - z and the bits below the leading
    // one shifted by z + 2 (z: the leading zeros): one more than a plain conversion (the bit under the leading one is
    // dropped). Equal to the program's (gt4r_diff picker).
    static u32 float_bits(u32 draw);
    u32 next01_bits() { return float_bits(step()); }
    float next01();
};

} // namespace gt4r
