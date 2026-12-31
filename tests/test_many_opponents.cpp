// The Arcade opponent picker's count cap: five by default (the original's limit), wider only for the port's Quick Race fill.
#include "test_framework.h"

#include "gt4r/menu/game_opponents.h"
#include "gt4r/base/program_random.h"

using namespace gt4r;

TEST(arcade_pick_count_cap) {
    std::vector<std::string> cars;
    for (int i = 0; i < 40; ++i) cars.push_back("car_" + std::to_string(i));
    using F = menu::opponents::F;
    auto input = [&] {
        menu::opponents::PickInput in;
        in.player_label = "player";
        in.player_score = F(0.5f);
        in.list = cars;
        in.offset = F(0.0f);
        in.range = F(1.0f);
        in.count = 31;
        in.category = [](const std::string&, int& c) { c = 0; return true; };
        in.score = [](const std::string&) { return F(0.5f); };
        in.paints = [](const std::string&) { return 1; };
        return in;
    };
    ProgramRandom r1{0x12345678u};
    const std::vector<menu::opponents::Pick> five = menu::opponents::pick(input(), r1);
    CHECK(five.size() == 5);
    menu::opponents::PickInput wide = input();
    wide.count_cap = 31;
    ProgramRandom r2{0x12345678u};
    const std::vector<menu::opponents::Pick> many = menu::opponents::pick(wide, r2);
    CHECK(many.size() == 31);
    for (size_t i = 0; i < many.size(); ++i) CHECK(many[i].car != "player");
    if (!many.empty()) { // (a car the draw takes, made the player's: drawn no more)
        wide.player_label = many.front().car;
        ProgramRandom r5{0x12345678u};
        const std::vector<menu::opponents::Pick> without = menu::opponents::pick(wide, r5);
        CHECK(without.size() == 31);
        for (const menu::opponents::Pick& p : without) CHECK(p.car != wide.player_label);
    }
    // A count between the original's five and a wider cap draws that many, not the cap; above the cap, the cap.
    menu::opponents::PickInput six = input();
    six.count = 6, six.count_cap = 31;
    ProgramRandom r3{0x12345678u};
    CHECK(menu::opponents::pick(six, r3).size() == 6);
    six.count = 40;
    ProgramRandom r4{0x12345678u};
    CHECK(menu::opponents::pick(six, r4).size() == 31);
}
