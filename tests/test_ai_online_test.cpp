// The online public test's computer, B-spec and pad-car drivers against its own program (docs/specs/ai.md 9.1): every decision of its
// race run in the interpreter compared with ours, in the situations a plain race does not reach.

#include "test_framework.h"

#include "diff.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

using namespace gt4r;

namespace {

using Cars = std::vector<std::string>;
using Switches = std::vector<std::pair<const char*, const char*>>;

// A race of the program's with these switches of gt4r_diff's set: every check it made equal, the decisions among them, and
// each of the situations `met` reached.
diff::AiRunResult all_equal(Disc& disc, const char* what, const std::string& course, const Cars& cars, int seconds, const Switches& switches,
                            const std::vector<std::string>& met = {}, int laps = 1) {
    for (const auto& [name, value] : switches) setenv(name, value, 1);
    diff::AiRunOptions opt;
    opt.checks = true;
    opt.seconds = seconds;
    const diff::AiRunResult r = diff::run_ai(disc, false, course, cars, laps, opt);
    for (const auto& [name, value] : switches) unsetenv(name);
    CHECK(r.ran);
    for (const auto& [name, c] : r.checks) {
        if (c.differ) std::printf("  %s: %s: %llu of %llu differ\n", what, name.c_str(), (unsigned long long)c.differ, (unsigned long long)c.compared);
        CHECK(c.differ == 0);
    }
    for (const char* n : {"decision steer", "decision throttle", "decision brake", "decision state"}) {
        const auto it = r.checks.find(n);
        CHECK(it != r.checks.end() && it->second.compared > 1000);
    }
    for (const std::string& m : met) {
        const auto it = r.checks.find("met: " + m);
        const bool reached = it != r.checks.end() && it->second.compared > 0;
        if (!reached) std::printf("  %s: never met: %s\n", what, m.c_str());
        CHECK(reached);
    }
    return r;
}

u64 compared(const diff::AiRunResult& r, const char* check) {
    const auto it = r.checks.find(check);
    return it == r.checks.end() ? 0 : it->second.compared;
}

} // namespace

static void on_ai_online_test_ends_of_a_run_equal_to_the_program(Disc* disc) {
    // Seattle's hills, a B-spec car, a pad's and two of the computer's: the runs ended each way, one after the other: driving on at
    // a held speed (kind 5), by the computer (1), stopping by the decision (6), braking at once (7), standing (8).
    const diff::AiRunResult r =
        all_equal(*disc, "ends", "seattle", {"s500_63", "ka_01", "escudo_pikespeak_98", "prius_g_touring_03"}, 45,
                  {{"GT4R_AI_BSPEC", "0,4,5"}, {"GT4R_AI_PAD", "1"}, {"GT4R_AI_ACTIVE", "1"}, {"GT4R_AI_FINISH", "3,15;0,20,0;1,23,1;2,26,2;1,28,0;1,30,3;0,36,3;2,30,0"}},
                  {"computer car, kind 1", "computer car, kind 5", "computer car, kind 6", "computer car, kind 7", "computer car, kind 8", "B-spec car, kind 1",
                   "B-spec car, kind 5", "B-spec car, kind 6", "B-spec car, kind 7", "pad car, kind 5", "pad car, kind 6"});
    CHECK(compared(r, "end of a run") > 0);
    // A course without a lap: both ways of driving on stop the car.
    all_equal(*disc, "no lap", "lasvegas", {"s500_63", "ka_01"}, 20, {{"GT4R_AI_FINISH", "3,10,0;0,10,1"}}, {"computer car, kind 6"});
}
TEST(ai_online_test_ends_of_a_run_equal_to_the_program) { test::each_online_test_disc(on_ai_online_test_ends_of_a_run_equal_to_the_program); }

static void on_ai_online_test_race_situations_equal_to_the_program(Disc* disc) {
    const Cars cars = {"s500_63", "ka_01", "midget2_d_type_98"};
    // The rubber band; the event's percents, the grid's spread off.
    all_equal(*disc, "rubber band", "tsukuba", cars, 25, {{"GT4R_AI_BAND", "1"}, {"GT4R_AI_EVENT", "90,110,105"}, {"GT4R_AI_NOSPREAD", "1"}});
    // The event's percents with a pad's car, whose run ends.
    const diff::AiRunResult pad = all_equal(*disc, "percents, a pad's car", "tsukuba", cars, 20,
                                            {{"GT4R_AI_EVENT", "80,85,90"}, {"GT4R_AI_PAD", "0"}, {"GT4R_AI_FINISH", "0,10"}}, {"pad car, kind 1"});
    CHECK(compared(pad, "end of a run's throttle share") > 0);
    // B-spec with and without rivals, told to pass and to change its pace.
    const diff::AiRunResult bspec = all_equal(*disc, "B-spec", "tsukuba", cars, 35,
                                              {{"GT4R_AI_BSPEC", "0,4,5"}, {"GT4R_AI_COMMAND", "5,1,6;4,0,12;5,0,20;5,1,21;4,3,22"}, {"GT4R_STEP_FUEL", "1"}});
    CHECK(compared(bspec, "B-spec command's levels") == 5);
    all_equal(*disc, "B-spec alone", "tsukuba", cars, 30, {{"GT4R_AI_BSPEC", "0,4,5"}, {"GT4R_AI_PASS", "1"}, {"GT4R_AI_SOLO", "1"}});
    // Worn tires, a dry tank.
    const diff::AiRunResult worn = all_equal(*disc, "tire wear, no fuel", "tsukuba", cars, 25,
                                             {{"GT4R_STEP_TREAD", "1"}, {"GT4R_STEP_FUEL", "1"}, {"GT4R_AI_WEAR", "1.5"}, {"GT4R_AI_PITCHECK", "1"}, {"GT4R_AI_FUEL", "0,10,0.0002;1,12,0.0001"}},
                                             {"out of fuel"});
    CHECK(worn.request_calls > 1000 && worn.request_equal == worn.request_calls);
    // The pad car's suggested gear; the steering mode the program leaves unused.
    const diff::AiRunResult gear = all_equal(*disc, "suggested gear", "tsukuba", cars, 20, {{"GT4R_AI_PAD", "0"}, {"GT4R_AI_SUGFORCE", "1"}});
    CHECK(compared(gear, "suggested gear set") > 1000);
    all_equal(*disc, "steering mode 2", "tsukuba", cars, 20, {{"GT4R_AI_STEERMODE", "2"}});
    // Cars turned around, rolling back and pushed into each other.
    all_equal(*disc, "turned", "tsukuba", cars, 35,
              {{"GT4R_AI_TURN", "0,10,180,1;1,10,120,-0.5;2,11,90,0.5"}, {"GT4R_AI_COLLIDE", "2"}, {"GT4R_AI_COLLIDE_SHOVE", "60,6"}, {"GT4R_AI_FINISH", "2,28,0;1,28,1"}},
              {"recovery state 2", "reverse", "rolling backwards", "hit front or rear", "near contact"});
}
TEST(ai_online_test_race_situations_equal_to_the_program) { test::each_online_test_disc(on_ai_online_test_race_situations_equal_to_the_program); }

static void on_ai_online_test_bspec_skill_equal_to_the_program(Disc* disc) {
    const diff::BSpecSkillResult r = diff::run_bspec_skill(*disc, false, {"s500_63", "nsx_r_02", "_787b_91"}, 48);
    CHECK(r.ran);
    CHECK(r.calls == 144 && r.equal == r.calls);
}
TEST(ai_online_test_bspec_skill_equal_to_the_program) { test::each_online_test_disc(on_ai_online_test_bspec_skill_equal_to_the_program); }

static void on_ai_online_test_pits_equal_to_the_program(Disc* disc) {
    // Suzuka East: a car sent in at 20 s is given other tires and fuel; the runs end while it is in the lane, where it keeps its way out
    // and is ended again after it.
    const diff::AiRunResult r = all_equal(*disc, "pits", "suzuka_east", {"r8_race_01", "ctr2_96"}, 92,
                                          {{"GT4R_AI_PITCHECK", "1"}, {"GT4R_AI_PIT", "0,20"}, {"GT4R_AI_PITTIRES", "3,5"}, {"GT4R_STEP_TREAD", "1"}, {"GT4R_STEP_FUEL", "1"}, {"GT4R_AI_FINISH", "3,43"}},
                                          {"on the pit lane", "computer car, kind 2, pit lines", "computer car, kind 5"}, 2);
    CHECK(r.pit_calls > 5000 && r.pit_equal == r.pit_calls && r.pit_stops == 1);
    CHECK(r.hold_calls >= 721 && r.hold_equal == r.hold_calls);
    CHECK(r.tire_change_calls == 2 && r.tire_change_equal == 2);
    CHECK(r.pit_tire_cars == 1 && r.pit_tire_equal == 1);
    CHECK(compared(r, "end of a run (the race's)") > 0);
}
TEST(ai_online_test_pits_equal_to_the_program) { test::each_online_test_disc(on_ai_online_test_pits_equal_to_the_program); }
