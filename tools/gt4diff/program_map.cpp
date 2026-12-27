// The running program's addresses (program_map.h).

#include "program_map.h"

#include "online_layout.h"

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <stdexcept>

namespace gt4r::diff {

namespace {

sim::Release g_release = sim::Release::Us;

struct Pair {
    u32 us, jp;
};
// v1.01 -> SCPS-17001 v1.05, sorted by the v1.01 address. Rows marked `check` were placed positionally inside a routine
// whose instructions differ there, or from the nearest data pair.
constexpr Pair kJapan[] = {
#include "program_map_jp.inc"
};
// v1.01 -> SCUS-97436 (the online public test), made the same way, its routines found also through the calls, virtual tables
// and call order of the ones found.
constexpr Pair kOnlineTest[] = {
#include "program_map_beta.inc"
};

// v1.01 data addresses the online public test's aligned instructions reference, sorted (da: between two with the same shift,
// that shift).
constexpr Pair kOnlineTestData[] = {
#include "data_map_beta.inc"
};

template <size_t N> u32 find(const Pair (&t)[N], u32 us) {
    const auto it = std::lower_bound(std::begin(t), std::end(t), us, [](const Pair& p, u32 a) { return p.us < a; });
    return it != std::end(t) && it->us == us ? it->jp : 0;
}

} // namespace

void set_release(sim::Release r) { g_release = r; }
sim::Release running_release() { return g_release; }

u32 pa_or_0(u32 us) {
    if (g_release != sim::Release::Japan && g_release != sim::Release::OnlineTest) return us;
    // The harness's stand-ins' entry points (two places of the program's first routine nothing of a race runs) are the same.
    if (us == 0x100000 || us == 0x100004) return us;
    if (g_release == sim::Release::Japan) return find(kJapan, us);
    const u32 a = find(kOnlineTest, us);
    return a ? a : find(kOnlineTestData, us);
}

u32 pa(u32 us) {
    const u32 a = pa_or_0(us);
    if (!a) {
        char b[96];
        std::snprintf(b, sizeof b, "v1.01 address 0x%06X has no counterpart in %s's program", us, sim::release_name(g_release));
        throw std::runtime_error(b);
    }
    return a;
}

namespace {
u32 da_find(u32 us);
}
// GT4R_DA_TRACE: each lookup printed (to find a table's place).
u32 da(u32 us) {
    // GT4R_DA_MISSES: an address with no place is printed and read at v1.01's (to list them all in one run)
    if (std::getenv("GT4R_DA_MISSES")) {
        try {
            return da_find(us);
        } catch (const std::exception&) {
            std::printf("  da miss %06X\n", us);
            return us;
        }
    }
    const u32 a = da_find(us);
    if (std::getenv("GT4R_DA_TRACE")) std::printf("  da %06X -> %06X\n", us, a);
    return a;
}
namespace {
u32 da_find(u32 us) {
    // (the online public test's: a reference its aligned instructions make, then its tables' stretches, then between two
    // references of the same shift, then the
    // routine map's data rows)
    if (g_release != sim::Release::OnlineTest) {
        if (const u32 a = pa_or_0(us)) return a;
        if (g_release == sim::Release::Japan) return us;
    }
    const auto it = std::lower_bound(std::begin(kOnlineTestData), std::end(kOnlineTestData), us, [](const Pair& p, u32 a) { return p.us < a; });
    if (g_release == sim::Release::OnlineTest && it != std::end(kOnlineTestData) && it->us == us) return it->jp;
    if (const u32 a = sim::release_place(g_release, us)) return a;
    if (g_release == sim::Release::OnlineTest) {
        if (it != std::begin(kOnlineTestData) && it != std::end(kOnlineTestData)) {
            const Pair& lo = *(it - 1);
            if (lo.jp - lo.us == it->jp - it->us) return us + (lo.jp - lo.us);
        }
        if (const u32 a = pa_or_0(us)) return a;
    }
    return pa(us);
}
} // namespace

bool da_absent(u32 us) { return g_release == sim::Release::OnlineTest && us >= 0x6205C8 && us < 0x620860; }

u32 cond_off(u32 us) {
    // SCPS-17001 v1.05's conductor is 0x18 bytes shorter from +0x10024 on (its table at +0x10128: every virtual call of
    // its routines reads it there).
    if (g_release == sim::Release::Japan && us >= 0x10024) return us - 0x18;
    // The online public test's cars are 0x4540 bytes (v1.01 0x10A0) from +0x6920 (v1.01 +0x6698): what follows them is
    // 0x13E48 bytes later, the rule block (v1.01 +0xF818) and on 0x140C8 later, its virtual table at +0x24204 (the
    // places its routines read them at; physics.md "The releases").
    if (g_release == sim::Release::OnlineTest) {
        if (us == 0x10140) return 0x24204;
        if (us >= 0x10024 && us < 0x1003C) return us + 0x14110; // (the drivers' parameter blocks, a pointer a car: 0x2D68B0)
        if (us == 0x1003C) return 0x2414C;                     // (the cones counted)
        if (us >= 0xF818) return us + 0x140C8;
        // (between the cars and the rule block its members are rearranged: the places its routines read beside v1.01's)
        if (us >= 0xCBE6 && us < 0xCBEE) return us + 0x13E52;  // (the course's marks, the start code's digits)
        if (us >= 0xCBF0 && us < 0xCC00) return us + 0x13E50;  // (the start delays, +0xCBFC)
        if (us >= 0xCC14 && us < 0xCD00) return us + 0x13E5C;  // (the pairs' slipstream and position tables, 0x2B34C8 / 0x2B3120)
        if (us >= 0xD9E4 && us < 0xDA50) return us + 0x13E5C;  // (the stops' counts and records, 0x21DBA0)
        if (us == 0xDA5C) return us + 0x13E5C;                 // (the driver lines' count, 0x20F188)
        if (us == 0xDA6C) return us + 0x13E64;                 // (the collision manager)
        if (us >= 0xCA58) return us + 0x13E48;
    }
    return us;
}

u32 cond_size() { return g_release == sim::Release::OnlineTest ? 0x24400 : 0x10400; }
u32 cond_init() { return 0xE0; } // (the online public test's too: its three more virtuals come after)

u32 cond_car(u32 cond, int i) {
    return g_release == sim::Release::OnlineTest ? cond + 0x6920 + kOnlineTestCarSize * u32(i) : cond + 0x6698 + 0x10A0 * u32(i);
}
u32 cond_params(u32 cond, int i) {
    return g_release == sim::Release::OnlineTest ? cond + 0xA8 + kOnlineTestBlockSize * u32(i) : cond + 0x98 + 0x1100 * u32(i);
}

u32 cond_body(u32 cond, int i) {
    return g_release == sim::Release::OnlineTest ? cond + 0x218D0 + 0xC + 0x4F4 * u32(i) : cond + 0xDA6C + 0xC + 0x4F0 * u32(i);
}
u32 body_off(u32 us) {
    if (g_release != sim::Release::OnlineTest) return us;
    // (one word more at its start: every member 4 bytes later, the record 0x4F4 long; its records' words beside v1.01's, its
    // readers of the hits and contacts, 0x2E63B0 .. 0x2E63F8)
    return us + 4;
}
u32 body_size() { return g_release == sim::Release::OnlineTest ? 0x4F4 : 0x4F0; }
u32 hit_off(u32 us) { return g_release == sim::Release::OnlineTest && us >= 0x2C ? us + 4 : us; }

u32 car_off(u32 us) {
    if (g_release != sim::Release::OnlineTest) return us;
    const u32 at = online_test_car_place(us);
    if (!at && us) {
        char b[96];
        std::snprintf(b, sizeof b, "v1.01 car record +0x%X has no place in SCUS-97436 v1.00's record", us);
        throw std::runtime_error(b);
    }
    return at;
}

u32 block_off(u32 us) {
    if (g_release != sim::Release::OnlineTest) return us;
    const u32 at = online_test_block_place(us);
    if (!at && us) {
        char b[96];
        std::snprintf(b, sizeof b, "v1.01 parameter block +0x%X has no place in SCUS-97436 v1.00's block", us);
        throw std::runtime_error(b);
    }
    return at;
}

u32 course_off(u32 us) { return g_release == sim::Release::OnlineTest && us >= 0x9C ? us + 8 : us; }

EntryLayout entry_layout() {
    if (g_release == sim::Release::OnlineTest) return {0x6000, 0xFD8, 0x5450, 0x117C, 0x1171, true, 0x1168, 0x1170, 0x1172, 1, 0x1200};
    return {0x4000, 0x20, 0x343C, 0x3444, 0x344C, false, 0x198, 0x3448, 0x3450, 4, 0x3468};
}

Segments segments() {
    if (g_release == sim::Release::Japan) return {0x60EFD4, 0x6CC100, 0x89991C, 0x6D40F0};
    if (g_release == sim::Release::OnlineTest) return {0x65FBBC, 0x734200, 0x8D0FAC, 0x73C1F0};
    return {0x617A14, 0x6D5E00, 0x8A215C, 0x6DDDF0};
}

} // namespace gt4r::diff
