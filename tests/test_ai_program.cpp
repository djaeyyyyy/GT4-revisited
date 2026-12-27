// The computer drivers against the user's own program (gt4r_diff ai): the program's race run in the interpreter with
// its own drivers and with ours, and the drivers' routines compared at every call.

#include "test_framework.h"

#include "diff.h"
#include "gt4r/sim/program.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace gt4r;

namespace {

Disc* gt4_disc() {
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) return d;
    return nullptr;
}

bool mapped_race_program(Disc& disc) {
    const auto& info = disc.info();
    return info.game == Game::GT4 && (info.serial == "SCUS_973.28" || info.serial == "SCPS_170.01" || test::online_test(disc))
           && sim::Program::load(disc).release_known();
}

} // namespace

TEST(ai_program_routines_equal) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    diff::AiRunOptions opt;
    opt.checks = true;
    const diff::AiRunResult r = diff::run_ai(*disc, false, "tsukuba", {"s500_63", "_1100_standard_type11_49"}, 1, opt);
    CHECK(r.ran);
    for (const auto& [name, c] : r.checks) std::printf("  %-28s %6llu compared, %4llu differ\n", name.c_str(), (unsigned long long)c.compared, (unsigned long long)c.differ);
    auto equal = [&](const char* name) {
        const auto it = r.checks.find(name);
        return it != r.checks.end() && it->second.compared > 0 && it->second.differ == 0;
    };
    // Bit for bit: every parameter, the braking routine's multiplier, status, mode and point; the lines' distances and kinds.
    for (const char* n : {"params brake", "params corner scale", "params corner offset", "params yaw gain", "params look speed", "params steer rate",
                          "params front weight", "params pit speed", "braking multiplier", "braking status", "braking mode", "braking next",
                          "line kind", "line surface", "line crest", "line points"})
        CHECK(equal(n));
    // The arcs' speeds (and the braking's next speed from them): equal but where a line point's road height differs in its last bits (the host-float road query).
    const auto cs = r.checks.find("corner speed");
    CHECK(cs != r.checks.end() && cs->second.differ * 3 < cs->second.compared);
}

// The interpreter's unmodified Tsukuba starting places include cars outside all checkpoint
// pairs. Reusing a grid distance changed a driver's place and then its line at step 308.
// Keep both the program's cars and ours running independently through that decision.
TEST(ai_program_whole_race_grid_and_places) {
    bool ran = false;
    for (const auto& disc : test::discs()) {
        const auto& info = disc->info();
        if (!mapped_race_program(*disc)) continue;
        ran = true;
        diff::AiRunOptions opt;
        opt.checks = opt.whole_race = true;
        opt.seconds = 7;
        const auto r = diff::run_ai(*disc, false, "tsukuba", std::vector<std::string>(6, "rx7_r_br_01"), 2, opt);
        if (!r.ran) std::printf("  %s: %s\n", info.serial.c_str(), r.error.c_str());
        CHECK(r.ran);
        CHECK(r.whole_steps == 420);
        for (const char* name : {"decision steer", "decision brake", "decision throttle"}) {
            const auto it = r.checks.find(name);
            CHECK(it != r.checks.end() && it->second.compared == 6 * 420 && it->second.differ == 0);
        }
    }
    if (!ran) SKIP("needs a US, Japanese or Online Test GT4 program (GT4R_DISC)");
}

// The player's first plan, skill, B-spec commands and time scales must work in an independent
// race. A check of individual decisions from the program's own state can miss all four.
TEST(ai_program_whole_race_bspec_event) {
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (!mapped_race_program(*disc)) continue;
        ran = true;
        setenv("GT4R_RACE_GRID", "1", 1);
        setenv("GT4R_AI_EVENT", "100,85,85", 1);
        setenv("GT4R_AI_BSPEC", "0", 1);
        setenv("GT4R_AI_COMMAND", "4,4,2;5,1,3;4,0,5;5,0,7;4,2,9", 1);
        setenv("GT4R_STEP_FUEL", "1", 1);
        diff::AiRunOptions opt;
        opt.checks = opt.whole_race = opt.band = true;
        opt.seconds = 12;
        const auto r = diff::run_ai(*disc, false, "r_mini", {"ford_gt_05", "ka_01", "s500_63", "rx7_r_br_01", "n360_67", "nsx_r_02"}, 2, opt);
        unsetenv("GT4R_RACE_GRID"), unsetenv("GT4R_AI_EVENT"), unsetenv("GT4R_AI_BSPEC"), unsetenv("GT4R_AI_COMMAND"), unsetenv("GT4R_STEP_FUEL");
        if (!r.ran) std::printf("  %s: %s\n", disc->info().serial.c_str(), r.error.c_str());
        CHECK(r.ran);
        CHECK(r.whole_steps == 720);
        auto check = [&](const char* name, u64 count) {
            const auto it = r.checks.find(name);
            CHECK(it != r.checks.end() && it->second.compared == count && it->second.differ == 0);
        };
        check("set-up who drives", 6);
        check("set-up B-spec skill", 3);
        check("B-spec command's levels", 5);
        check("band time scale", 6 * 719);
        for (const char* name : {"decision bspec record", "decision steer", "decision brake", "decision throttle"}) check(name, 6 * 720);
    }
    if (!ran) SKIP("needs a US, Japanese or Online Test GT4 program (GT4R_DISC)");
}

TEST(ai_program_laps_ours_and_theirs) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    // The S500 alone at Tsukuba: the program's drivers and ours, both in the program's race, lap within 1.5 %.
    const diff::AiRunResult theirs = diff::run_ai(*disc, false, "tsukuba", {"s500_63"}, 2);
    diff::AiRunOptions opt;
    opt.ours = true;
    const diff::AiRunResult ours = diff::run_ai(*disc, false, "tsukuba", {"s500_63"}, 2, opt);
    CHECK(theirs.ran && ours.ran && theirs.cars.size() == 1 && ours.cars.size() == 1);
    if (theirs.cars.empty() || ours.cars.empty() || theirs.cars[0].laps.size() < 2 || ours.cars[0].laps.size() < 2) {
        CHECK(false);
        return;
    }
    const double t = theirs.cars[0].laps[1], o = ours.cars[0].laps[1];
    std::printf("  S500 second lap: the program's drivers %.3f s, ours %.3f s\n", t, o);
    CHECK(std::fabs(o - t) < t * 0.015);
}
