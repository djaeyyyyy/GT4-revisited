// gt4r_diff <disc> race-dump <course> <car> <steps> <out dir>: the program's single race of one car driven by a pad at full
// throttle, its conductor written to <out dir>/<step>.bin after the set-up (step 0) and after each step, for comparing the
// layouts of two programs' conductors outside the repository (physics.md "The releases").

#include "orig.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace gt4r::diff {

int run_race_dump(Disc& disc, const std::string& course, const std::string& car, int steps, const std::string& out) {
    db::SpecDb sdb = open_db(disc);
    Ee ee;
    boot(ee, disc, sdb);
    OrigRace o;
    std::string err;
    // GT4R_PROBE=<address>,...: the running program's routines at those addresses (its own), their first arguments printed.
    auto probes = [&] {
        // GT4R_PLACE_LIFT=<m>: taken off each car's start height at its set-up (0x363B10's f14), to start two programs alike.
        if (const char* l = std::getenv("GT4R_PLACE_LIFT")) {
            const float lift = std::strtof(l, nullptr);
            ee.probe(pa(0x363B10), [lift](Ee& e) {
                float h;
                std::memcpy(&h, &e.fpr[14], 4);
                h -= lift;
                std::memcpy(&e.fpr[14], &h, 4);
            });
        }
        if (const char* p = std::getenv("GT4R_PROBE"))
            for (const char* q = p; *q;) {
                char* end = nullptr;
                const u32 a = u32(std::strtoul(q, &end, 16));
                ee.probe(a, [a](Ee& e) { std::printf("probe %06X: a0 %08X a1 %08X a2 %08X a3 %08X ra %08X\n", a, e.g32(4), e.g32(5), e.g32(6), e.g32(7), e.g32(31)); });
                q = *end ? end + 1 : end;
            }
    };
    if (!setup_race(ee, disc, sdb, course, {car}, 1, o, err, false, nullptr, probes)) return std::printf("race-dump: %s\n", err.c_str()), 1;
    o.pad[0].throttle = 1;
    const u32 size = cond_size();
    std::vector<u8> b(size);
    auto dump = [&](int k) {
        ee.read_bytes(o.cond, b.data(), size);
        const std::string path = out + "/" + std::to_string(k) + ".bin";
        FILE* f = std::fopen(path.c_str(), "wb");
        if (!f) return std::printf("race-dump: cannot write %s\n", path.c_str()), false;
        const bool whole = std::fwrite(b.data(), 1, b.size(), f) == b.size();
        return std::fclose(f) == 0 && whole;
    };
    if (!dump(0)) return 1;
    for (int k = 1; k <= steps; ++k) {
        try {
            orig_step(ee, o);
        } catch (const std::exception& e) {
            std::printf("race-dump: step %d stopped: %s (pc %08X, ra %08X)\n", k, e.what(), ee.cur_pc, ee.g32(31));
            return 1;
        }
        if (!dump(k)) return 1;
    }
    std::printf("race-dump: %d steps, conductor at %08X, %u bytes\n", steps, o.cond, size);
    return 0;
}

} // namespace gt4r::diff
