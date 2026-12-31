// A championship's grid from its second race on (menu/game.h championship_grid_places, 0x3EE9F8): the opponents by
// weight over power, ties in entry order to the next free place, the player last.

#include "menu_run_flow.h"

#include "gt4r/formats/db/race_events.h"
#include "gt4r/menu/game.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/sim/ai/entrant.h"
#include "gt4r/sim/ai/grid.h"
#include "gt4r/sim/showroom.h"

#include <cstdio>
#include <set>

TEST(menu_championship_grid_by_weight_over_power) {
    // kg / PS: the player's 10 (not ranked), then the opponents' 3, 2, 5, 2, 2: the three 2s tie at the front in
    // entry order, the 3 next, the 5 last of them, the player behind.
    const std::vector<s32> kg = {1000, 1200, 1000, 1500, 1100, 900};
    const std::vector<s32> ps = {100, 400, 500, 300, 550, 450};
    CHECK((menu::championship_grid_places(kg, ps) == std::vector<int>{5, 3, 0, 4, 1, 2}));
    // The quotient is an integer's: 1,099 kg over 550 PS is 1, ahead of the 2s.
    const std::vector<s32> kg2 = {1000, 1200, 1000, 1500, 1099, 900};
    CHECK((menu::championship_grid_places(kg2, ps) == std::vector<int>{5, 3, 1, 4, 0, 2}));
}

// The reference's Tuning Car Grand Prix (21-gtmode-deep): race 1's grid RUF RGT, HPA R32, RUF BTR, RUF CTR, the FALKEN RX-7,
// the player's R34 last; race 2's HPA R32, BTR, CTR, RGT, RX-7, the R34. The opponents with the event's parts (its pool's
// DEFAULT_PARTS) as showroom cars: 1,485 kg / 529 PS (2), 1,180 / 401 (2), 1,150 / 469 (2), 1,330 / 399 (3), 1,230 / 409 (3).
TEST(disc_menu_championship_grid_race_two) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Flow f(*disc, "US");
    f.rt->boot();
    const std::shared_ptr<menu::GameNatives> n = menu::natives_of(*f.rt);
    menu::Database& d = n->db();
    db::SpecDb* sdb = d.db.get();
    CHECK(sdb && d.showroom());
    if (!sdb || !d.showroom()) return;
    const db::RaceEvents events(*sdb, test::reader(*disc));
    const sim::Program program = sim::Program::load(*disc);
    const std::optional<db::RaceEvent> e = events.event("pr_tuning_0501");
    CHECK(e.has_value());
    if (!e) return;
    // Race 1's grid as the entrants (entry 0 the player's).
    const char* const race1[] = {"r34_gtr_v2_nur_02", "r_gt_00", "hpa_golf_r32_04", "btr_86", "ctr_87", "murao_rx7_03"};
    std::vector<sim::ai::GridEntry> grid;
    for (const char* car : race1) {
        sim::ai::GridEntry g;
        g.car = car;
        for (const db::Opponent& o : events.pool(*e))
            if (o.car == car) g.parts = o.parts, g.param = o.param, g.enemy = o.enemy;
        grid.push_back(g);
    }
    const std::vector<sim::Equipment> eq = sim::ai::grid_equipment(*sdb, program, events, grid, 1);
    std::vector<s32> kg, ps;
    for (size_t i = 0; i < grid.size(); ++i) {
        const std::optional<sim::ShowroomFigures> fig = i < eq.size() ? d.showroom()->figures(eq[i]) : std::nullopt;
        kg.push_back(fig ? s32(fig->weight) : 0), ps.push_back(fig ? gt3r::ee::to_int(fig->power) : 0);
        std::printf("  %-20s %d kg %d PS\n", race1[i], kg.back(), ps.back());
    }
    // (Spec II's own parts: the BTR of 375 PS is in the second class, the RGT's and the RX-7's)
    const std::vector<int> places = test::spec_ii(*disc) ? std::vector<int>{5, 2, 0, 3, 1, 4} : std::vector<int>{5, 3, 0, 1, 2, 4};
    CHECK(menu::championship_grid_places(kg, ps) == places);
    // The race side's call: each entry's car and equipment (the player's as sold).
    std::vector<std::pair<std::string, std::optional<sim::Equipment>>> entries;
    for (size_t i = 0; i < grid.size(); ++i) entries.emplace_back(race1[i], i == 0 ? std::nullopt : std::optional<sim::Equipment>(eq[i]));
    CHECK(menu::championship_grid_places(*f.rt, entries) == places);
}

// A Tuning Car Grand Prix left with Exit before its first race and taken up again (the original on the US disc, PCSX2): drawn,
// race 1's grid was the NISMO R34 R-tune, RUF BTR, Opera S2000, Mine's Evo VI, Spoon S2000, the player's R34 last; taken up
// again (0x119AE8, then 0x3EE9F8 for the kept flag, 0x119008) the RUF BTR, Opera S2000, Spoon S2000, NISMO R34, Mine's Evo VI,
// the player last; after race 1 taken up again on race 2, the same order (by the cars, not the points).
TEST(disc_menu_championship_grid_taken_up_again) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Flow f(*disc, "US");
    f.rt->boot();
    const std::shared_ptr<menu::GameNatives> n = menu::natives_of(*f.rt);
    menu::Database& d = n->db();
    db::SpecDb* sdb = d.db.get();
    CHECK(sdb && d.showroom());
    if (!sdb || !d.showroom()) return;
    const db::RaceEvents events(*sdb, test::reader(*disc));
    const sim::Program program = sim::Program::load(*disc);
    for (const char* race : {"pr_tuning_0501", "pr_tuning_0502"}) {
        const std::optional<db::RaceEvent> e = events.event(race);
        CHECK(e.has_value());
        if (!e) return;
        // The drawn order (the series' entrants as kept), entry 0 the player's.
        const char* const drawn[] = {"r34_gtr_v2_nur_02", "r34_gtr_rtune_99", "btr_86", "opera_s2000_04", "mines_evo6_00", "spoon_s2000_00"};
        std::vector<sim::ai::GridEntry> grid;
        for (const char* car : drawn) {
            sim::ai::GridEntry g;
            g.car = car;
            for (const db::Opponent& o : events.pool(*e))
                if (o.car == car) g.parts = o.parts, g.param = o.param, g.enemy = o.enemy;
            grid.push_back(g);
        }
        const std::vector<sim::Equipment> eq = sim::ai::grid_equipment(*sdb, program, events, grid, 1);
        std::vector<std::pair<std::string, std::optional<sim::Equipment>>> entries;
        for (size_t i = 0; i < grid.size(); ++i) {
            entries.emplace_back(drawn[i], i == 0 ? std::nullopt : std::optional<sim::Equipment>(eq[i]));
            const std::optional<sim::ShowroomFigures> fig = i < eq.size() ? d.showroom()->figures(eq[i]) : std::nullopt;
            std::printf("  %s %-18s %d kg %d PS\n", race, drawn[i], fig ? int(fig->weight) : 0, fig ? gt3r::ee::to_int(fig->power) : 0);
        }
        const std::vector<int> places = menu::championship_grid_places(*f.rt, entries);
        for (int p : places) std::printf(" %d", p);
        std::printf("\n");
        // RUF 1st, Opera 2nd, Spoon 3rd, NISMO 4th, Mine's 5th, the player 6th.
        // (Spec II's weights and powers: quotients 3 3 2 3 2, so Opera, Spoon, NISMO, RUF, Mine's, the player)
        CHECK(places == (test::spec_ii(*disc) ? std::vector<int>{5, 2, 3, 0, 4, 1} : std::vector<int>{5, 3, 0, 1, 4, 2}));
    }
}

// A championship's field comes from its session's race (the series' label with the race's number, 0x3EF388 / 0x3BB440), not
// from the series' own row: Spec II's GT300, GT500, Clubman League and Eight+ Cylinder Shootout series rows have no pool of
// their own (one car in the last), their races' rows have the event's opponents. On the other discs every series row's pool
// is its first race's, so the field is the same either way.
TEST(disc_menu_championship_field_from_its_race) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Flow f(*disc, "US");
    f.rt->boot();
    const std::shared_ptr<menu::GameNatives> n = menu::natives_of(*f.rt);
    db::SpecDb* sdb = n ? n->db().db.get() : nullptr;
    CHECK(sdb != nullptr);
    if (!sdb) return;
    const db::RaceEvents events(*sdb, [disc](const std::string& p) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = disc->volume().find(p);
        if (!e) return std::nullopt;
        return disc->volume().read(*e);
    });
    menu::GameState& g = f.rt->game();
    // The session's race by the races run; the series' label where no such row is.
    g.series = {}, g.series.label = "jp_mazda_roadster_0500";
    CHECK(menu::championship_session_race(*f.rt, "jp_mazda_roadster_0500") == "jp_mazda_roadster_0501");
    g.series.races_run = 2;
    CHECK(menu::championship_session_race(*f.rt, "jp_mazda_roadster_0500") == "jp_mazda_roadster_0503");
    g.series.races_run = 5;
    CHECK(menu::championship_session_race(*f.rt, "jp_mazda_roadster_0500") == "jp_mazda_roadster_0500");
    g.series = {};
    const std::vector<const char*> series = test::spec_ii(*disc) ? std::vector<const char*>{"jp_jgtc300_0500", "jp_jgtc500_0800", "pr_clubman_race_0400", "ex_eightcyl_0500"}
                                                                  : std::vector<const char*>{"jp_mazda_roadster_0500", "pr_compact_0500"};
    for (const char* label : series) {
        const std::string race = menu::championship_session_race(*f.rt, label);
        const std::optional<db::RaceEvent> e = events.event(race);
        CHECK(race != label && e.has_value());
        if (!e) continue;
        std::set<std::string> pool;
        for (const db::Opponent& o : events.pool(*e)) pool.insert(o.enemy);
        menu::RaceRequest q;
        q.sequence = "championship", q.race = race, q.car = "integra_r_99";
        sim::ai::RaceRandom random;
        const std::vector<sim::ai::GridEntry> grid = sim::ai::grid_for(events, q, random, false);
        int opponents = 0;
        for (const sim::ai::GridEntry& o : grid) {
            if (o.player) continue;
            ++opponents;
            if (!pool.count(o.enemy)) std::printf("  %s: %s (%s) is not in %s's pool\n", label, o.car.c_str(), o.enemy.c_str(), race.c_str());
            CHECK(pool.count(o.enemy) == 1);
        }
        std::printf("  %s: %d opponents from %s's pool of %zu\n", label, opponents, race.c_str(), pool.size());
        CHECK(opponents == e->grid - 1);
    }
}
