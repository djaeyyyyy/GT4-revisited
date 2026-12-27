// The online public test's record and block beside v1.01's (online_layout.h).

#include "gt4r/sim/online_layout.h"

#include <cstring>

namespace gt4r::sim {

namespace {

struct Stretch {
    u32 from, to, at; // v1.01's [from, to) at its `at`
};
// The parameter block (its converter on all 723 cars beside ours): each axle's damper fits 4 words apart, the linear mode's
// second force in each set's fourth.
constexpr Stretch kBlock[] = {
    {0x000, 0x054, 0x000}, {0x054, 0x118, 0x058}, {0x118, 0x32C, 0x124}, {0x32C, 0x338, 0x33C}, {0x338, 0x350, 0x34C},
    {0x350, 0x354, 0x338}, {0x354, 0x358, 0x348}, {0x360, 0x384, 0x388}, {0x384, 0x390, 0x3B0}, {0x390, 0x3A8, 0x3C0},
    {0x3A8, 0x3AC, 0x3AC}, {0x3AC, 0x3B0, 0x3BC}, {0x3B8, 0x1004, 0x3FC}, {0x1004, 0x1100, 0x1050},
};
// The car record (a race of one car on Tsukuba in both programs, from the same start): its wheels 0xF4 bytes apart
// (v1.01 0xEC from +0x164), each with 8 bytes of its own after +0xD8; what follows the wheels in stretches (the last
// values kept: its own last steering follower at +0xA00, v1.01's last view lags and distance from +0xA04).
constexpr u32 kWheel0 = 0x164, kWheelUs = 0xEC, kWheel = 0xF4, kWheelOwn = 0xD8;
constexpr Stretch kCar[] = {
    {0x000, 0x164, 0x000}, {0x514, 0x6BC, 0x534}, {0x6C0, 0x774, 0x6DC}, {0x774, 0x7B0, 0x7D0}, {0x7B0, 0x7B4, 0x790}, {0x7B4, 0x7B8, 0x810},
    {0x7B8, 0x994, 0x824}, {0x994, 0xD0C, 0xA04}, {0xD0C, 0x1070, 0xD78}, {0x1090, 0x10A0, 0x10DC},
};

template <size_t N> u32 place_in(const Stretch (&t)[N], u32 us) {
    for (const Stretch& r : t)
        if (us >= r.from && us < r.to) return r.at + (us - r.from);
    return ~0u;
}
template <size_t N> u32 back_in(const Stretch (&t)[N], u32 o) {
    for (const Stretch& r : t)
        if (o >= r.at && o < r.at + (r.to - r.from)) return r.from + (o - r.at);
    return ~0u;
}

} // namespace

u32 online_test_car_place(u32 us) {
    if (us >= kWheel0 && us < kWheel0 + 4 * kWheelUs) {
        const u32 w = (us - kWheel0) / kWheelUs, o = (us - kWheel0) % kWheelUs;
        return kWheel0 + kWheel * w + o + (o >= kWheelOwn ? 8 : 0);
    }
    const u32 a = place_in(kCar, us);
    return a == ~0u ? 0 : a;
}

u32 online_test_car_back(u32 o) {
    if (o >= kWheel0 && o < kWheel0 + 4 * kWheel) {
        const u32 w = (o - kWheel0) / kWheel, k = (o - kWheel0) % kWheel;
        if (k >= kWheelOwn && k < kWheelOwn + 8) return ~0u;
        return kWheel0 + kWheelUs * w + (k >= kWheelOwn ? k - 8 : k);
    }
    return back_in(kCar, o);
}

u32 online_test_block_place(u32 us) {
    const u32 a = place_in(kBlock, us);
    return a == ~0u ? 0 : a;
}

u32 online_test_block_back(u32 o) { return back_in(kBlock, o); }

Bytes online_test_car_as_ours(std::span<const u8> record) {
    Bytes out(0x10A0, 0);
    for (u32 o = 0; o < 0x10A0; o += 4) {
        const u32 p = online_test_car_place(o);
        if ((!p && o) || p + 4 > record.size()) continue;
        std::memcpy(&out[o], &record[p], 4);
    }
    return out;
}

} // namespace gt4r::sim
