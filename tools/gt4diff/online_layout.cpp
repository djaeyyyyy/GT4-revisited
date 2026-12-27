// The online public test's record and block in v1.01's layout (online_layout.h; the places: gt4r/sim/online_layout.h).

#include "online_layout.h"

#include <cstring>

namespace gt4r::diff {

std::vector<u8> online_test_params(gt3r::diff::Ee& ee, u32 at, u32 size, u32 to) {
    std::vector<u8> out(size, 0), b(kOnlineTestBlockSize);
    ee.read_bytes(at, b.data(), kOnlineTestBlockSize);
    for (u32 o = 0; o + 4 <= size; o += 4) {
        const u32 p = online_test_block_place(o);
        if (!p && o) continue;
        u32 v;
        std::memcpy(&v, &b[p], 4);
        if (v >= at && v < at + kOnlineTestBlockSize)
            if (const u32 k = sim::online_test_block_back(v - at); k != ~0u) v = to + k;
        std::memcpy(&out[o], &v, 4);
    }
    return out;
}

std::vector<u8> online_test_car(gt3r::diff::Ee& ee, u32 at, u32 to) {
    std::vector<u8> out(0x10A0, 0), b(kOnlineTestCarSize);
    ee.read_bytes(at, b.data(), kOnlineTestCarSize);
    for (u32 o = 0; o < 0x10A0; o += 4) {
        const u32 p = online_test_car_place(o);
        if (!p && o) continue;
        u32 v;
        std::memcpy(&v, &b[p], 4);
        // (the record's pointers into itself are all before its state block, F: past it two halfwords side by side, a ground
        // triangle's cluster and number or the turbos' speeds, may look like one)
        if (o < 0x104 && v >= at && v < at + kOnlineTestCarSize)
            if (const u32 k = sim::online_test_car_back(v - at); k != ~0u) v = to + k;
        std::memcpy(&out[o], &v, 4);
    }
    return out;
}

} // namespace gt4r::diff
