// The race's random numbers (the generator at 0x621AE8) and the grid drawn from them: the opponents from an event's pool and
// the paints the race chooses, as the program draws them from its start.

#include "test_framework.h"

#include "gt4r/formats/db/race_events.h"
#include "gt4r/sim/ai/entrant.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/sim/ai/grid.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/program.h"

#include <algorithm>
#include <cstdio>

using namespace gt4r;

namespace {

Disc* gt4_disc() {
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) return d;
    return nullptr;
}

} // namespace

TEST(ai_race_random_steps) {
    // From its start word: 17 x + 0x11 each step, the value x ^ (x turned by 16 bits), as a number in [0, 1).
    sim::ai::RaceRandom r;
    CHECK(r.state() == 0x12345678u);
    const u32 v = r.bits();
    const u32 x = 0x12345678u * 17u + 0x11u;
    CHECK(r.state() == x);
    CHECK(v == (x ^ ((x << 16) | (x >> 16))));
    sim::ai::RaceRandom s;
    for (int i = 0; i < 10000; ++i) {
        const float f = s.next().host();
        CHECK(f >= 0.0f && f < 1.0f);
    }
}

// The online public test's generator mixes its word through a table of its program: the CRC-32's of each byte.
static void on_ai_disc_online_test_random_numbers(Disc* disc) {
    const sim::Program program = sim::Program::load(*disc);
    const ByteSpan image = program.image();
    const size_t table = 0x731DB0 - program.base();
    CHECK(image.size() >= table + 4 * 256);
    if (image.size() < table + 4 * 256) return;
    auto word = [&](u32 i) {
        const u8* p = image.data() + table + 4 * i;
        return u32(p[0]) | u32(p[1]) << 8 | u32(p[2]) << 16 | u32(p[3]) << 24;
    };
    sim::ai::RaceRandom race(sim::ai::RaceRandom::kStart, true);
    for (int i = 0; i < 1000; ++i) {
        const u32 got = race.bits();
        u32 want = 0;
        for (int k = 0; k < 4; ++k) want = (want >> 8) ^ word((want ^ (race.state() >> (8 * k))) & 0xFF);
        CHECK(got == want);
        if (got != want) return;
    }
}
TEST(ai_disc_online_test_random_numbers) { test::each_online_test_disc(on_ai_disc_online_test_random_numbers); }

TEST(ai_disc_grid_drawn_as_the_original) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const sim::Program program = sim::Program::load(*disc);
    const db::RaceEvents events(db, [disc](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = disc->volume().find(path);
        return e ? std::optional<Bytes>(disc->volume().read(*e)) : std::nullopt;
    });
    // The Sunday Cup's first race (am_sunday_0001, a pool of 25) as the first race after the program's start, the player's
    // Fiat Panda in its paint 2: the original's grid on its pre-race page (the reference's saved state): Punto HGT Abarth in
    // paint 3, 106 S16 in 4, xB in 2, Polo GTI in 0, 147 Twinspark in 5, the generator's word then 0x9FD59BA6 (30 draws on).
    menu::RaceRequest req;
    req.race = "am_sunday_0001", req.car = "panda_super_ie_90", req.paint = 2;
    sim::ai::RaceRandom r;
    const std::vector<sim::ai::GridEntry> grid = sim::ai::grid_for(events, req, r);
    const std::vector<sim::Equipment> eq = sim::ai::grid_equipment(db, program, events, grid, r);
    const char* cars[] = {"punto_hgt_abarth_00", "_106_s16_03", "xb_15z_x_2wd_03", "polo_gti_5d_01", "_147_20_twinspark_02", "panda_super_ie_90"};
    const int paints[] = {3, 4, 2, 0, 5, 2};
    CHECK(grid.size() == 6 && eq.size() == 6);
    std::printf("  ");
    for (size_t i = 0; i < grid.size() && i < eq.size() && i < 6; ++i) {
        std::printf(" %s %d", grid[i].car.c_str(), eq[i].b(0x18));
        CHECK(grid[i].car == cars[i]);
        CHECK(eq[i].b(0x18) == paints[i]);
    }
    std::printf("; word %08X\n", r.state());
    CHECK(r.state() == 0x9FD59BA6u);
}

// An event's Preview (race_view): every place of the event's grid drawn from its pool, none the player's, distinct while the pool
// lasts; the draw is the race's own, so its first places are those a race with the player's car draws (on the US disc, from the
// program's start, the original's Sunday Cup grid above, then one more car).
TEST(ai_disc_preview_grid) {
    bool any = false;
    for (const auto& d : test::discs()) {
        Disc* disc = d.get();
        if (disc->info().game != Game::GT4 || !sim::Program::load(*disc).known()) continue;
        any = true;
        db::SpecDb db = sim::ai::open_specdb(*disc);
        const db::RaceEvents events(db, [disc](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = disc->volume().find(path);
            return e ? std::optional<Bytes>(disc->volume().read(*e)) : std::nullopt;
        });
        for (const char* race : {"am_sunday_0001", "am_sunday_0002", "rh_yosemite_dirt_e_0001", "pr_tuning_0501", "en_nur24h_0001"}) {
            const std::optional<db::RaceEvent> e = events.event(race);
            if (!e) continue;
            const std::vector<db::Opponent> pool = events.pool(*e);
            sim::ai::RaceRandom r;
            const std::vector<sim::ai::GridEntry> grid = sim::ai::preview_grid(events, *e, r);
            std::printf("  %s %s on %s, grid %d, pool %zu:", disc->info().serial.c_str(), race, e->course.c_str(), e->grid, pool.size());
            for (const sim::ai::GridEntry& g : grid) std::printf(" %s", g.car.c_str());
            std::printf("\n");
            CHECK(!e->course.empty());
            CHECK(int(grid.size()) == e->grid);
            for (size_t i = 0; i < grid.size(); ++i) {
                CHECK(!grid[i].player);
                CHECK(std::any_of(pool.begin(), pool.end(), [&](const db::Opponent& o) { return o.car == grid[i].car && o.enemy == grid[i].enemy; }));
                for (size_t j = 0; j < i && grid.size() <= pool.size(); ++j) CHECK(grid[i].enemy != grid[j].enemy);
            }
            menu::RaceRequest req;
            req.race = race, req.car = "panda_super_ie_90";
            sim::ai::RaceRandom r2;
            const std::vector<sim::ai::GridEntry> raced = sim::ai::grid_for(events, req, r2);
            CHECK(raced.size() == grid.size());
            for (size_t i = 0; i + 1 < raced.size() && i < grid.size(); ++i) CHECK(raced[i].car == grid[i].car);
            if (disc->info().serial == "SCUS_973.28" && std::string(race) == "am_sunday_0001" && grid.size() == 6) {
                const char* cars[] = {"punto_hgt_abarth_00", "_106_s16_03", "xb_15z_x_2wd_03", "polo_gti_5d_01", "_147_20_twinspark_02"};
                for (size_t i = 0; i < 5; ++i) CHECK(grid[i].car == cars[i]);
            }
        }
    }
    if (!any) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}

// The opponents the scripts chose go over the first places of a grid the race drew from its pool for all of them, the places
// past them keeping the pool's cars: an Arcade race of six with two chosen runs four, then two of the Sunday Cup's pool; the
// draw spends a number a place whatever the scripts chose.
TEST(ai_disc_scripted_opponents_over_the_pool) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const db::RaceEvents events(db, [disc](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = disc->volume().find(path);
        return e ? std::optional<Bytes>(disc->volume().read(*e)) : std::nullopt;
    });
    menu::RaceRequest q;
    q.sequence = "single_race", q.race = "am_sunday_0001", q.car = "panda_super_ie_90", q.max_entry = 6;
    q.entries = {"panda_super_ie_90", "s2000_01", "rs200_84"};
    q.overwrite_enemy_num = 2;
    sim::ai::RaceRandom r;
    std::vector<sim::ai::GridEntry> drawn;
    const std::vector<sim::ai::GridEntry> grid = sim::ai::grid_for(events, q, r, false, &drawn);
    CHECK(grid.size() == 6 && drawn.size() == 6);
    if (grid.size() != 6 || drawn.size() != 6) return;
    CHECK(grid[0].car == "s2000_01" && grid[0].scripted && grid[1].car == "rs200_84" && grid[1].scripted);
    for (size_t i = 2; i < 5; ++i) CHECK(!grid[i].scripted && !grid[i].enemy.empty() && grid[i].enemy == drawn[i].enemy);
    CHECK(grid[5].player && drawn[5].player);
    sim::ai::RaceRandom five;
    for (int k = 0; k < 5; ++k) five.next();
    CHECK(r.state() == five.state());
    // Arcade's race of four takes the scripts' max_entry (0x10E100 in the online public test's program).
    q.max_entry = 4;
    CHECK(sim::ai::grid_for(events, q, 0).size() == 4);
}

// Spec II's grids as the original draws them (its program is the online public test's: the player's car is never drawn
// from the pool, and each drawn place gets a number from the generator after the paints), from generator words set on
// PCSX2 before the race's set-up, the word read after it.
TEST(ai_disc_spec_ii_grid_drawn_as_the_original) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const sim::Program program = sim::Program::load(*disc);
    const db::RaceEvents events(db, [disc](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = disc->volume().find(path);
        return e ? std::optional<Bytes>(disc->volume().read(*e)) : std::nullopt;
    });
    std::vector<sim::Equipment> built;
    const auto run = [&](const menu::RaceRequest& q, u32 word, std::vector<sim::ai::GridEntry>& grid) {
        sim::ai::RaceRandom r(word, true);
        std::vector<sim::ai::GridEntry> drawn;
        grid = sim::ai::grid_for(events, q, r, true, &drawn);
        size_t k = 0; // (the scripts' paints, as the race's set-up gives them: screen_race's draw_grid)
        for (sim::ai::GridEntry& g : grid)
            if (g.scripted && ++k < q.entry_paints.size()) g.paint = q.entry_paints[k];
        built = sim::ai::grid_equipment(db, program, events, grid, r, nullptr, &drawn);
        std::printf("  %s:", q.race.c_str());
        for (size_t i = 0; i < grid.size() && i < built.size(); ++i)
            std::printf(" %s (paint %d, number %d)", grid[i].car.c_str(), built[i].b(0x18), built[i].b(sim::Equipment::PlaceNumber));
        std::printf("; word %08X\n", r.state());
        return r.state();
    };
    std::vector<sim::ai::GridEntry> grid;
    // The MR Challenge's first race in the Honda NSX Type R '02, a car of its pool of ten, from 0x22222222: the pre-race page
    // lists the Opel Speedster, MR2 GT-S, Clio V6, VX220 and Esprit Turbo HC (no other NSX), the word then 0x29CF3742; their
    // records (read from the original's memory) have the paints 6, 3, 2, 3, 1 and the numbers 80, 10, 93, 43, 16.
    menu::RaceRequest q;
    q.sequence = "solo_event", q.race = "am_mr_0001", q.car = "nsx_r_02", q.paint = 0;
    CHECK(run(q, 0x22222222u, grid) == 0x29CF3742u);
    const char* mr[] = {"opel_speedster_00", "mr2_gts_97", "clio_sport_v6_00", "vauxhall_vx220_00", "esprit_turbo_hc_87", "nsx_r_02"};
    CHECK(grid.size() == 6);
    for (size_t i = 0; i < grid.size() && i < 6; ++i) CHECK(grid[i].car == mr[i]);
    const int paints[] = {6, 3, 2, 3, 1}, numbers[] = {80, 10, 93, 43, 16};
    for (size_t i = 0; i < 5 && i < built.size(); ++i) CHECK(built[i].b(0x18) == paints[i] && built[i].b(sim::Equipment::PlaceNumber) == numbers[i]);
    // The map's Event Synthesizer (eventgen_0000, no pool) at Circuit de la Sarthe with the Ford GT '05 from 0x12345678: the
    // scripts' five opponents, the word then 0x27D4C1F2 (five places drawn from nothing, five numbered).
    q.race = "eventgen_0000", q.course = "sarthe", q.car = "ford_gt_05";
    q.entries = {"ford_gt_05", "viper_gts_99", "zonda_c12_00", "ctr_87", "zonda_c12s_00", "slr_mclaren_03"};
    q.entry_paints = {0, 1, 0, 2, 0, 3};
    q.overwrite_enemy_num = 5;
    CHECK(run(q, 0x12345678u, grid) == 0x27D4C1F2u);
    CHECK(grid.size() == 6 && grid.front().car == "viper_gts_99" && grid.back().player);
    for (const sim::Equipment& e : built) CHECK(e.b(sim::Equipment::PlaceNumber) == 0xFF); // (the scripts' cars: no number)
    // At Las Vegas (two places, COURSE +0x11): one opponent, the word then 0x8D159EAA.
    q.course = "lasvegas", q.entries = {"ford_gt_05", "r390_road_98"}, q.entry_paints = {0, 0}, q.overwrite_enemy_num = 1;
    CHECK(run(q, 0x12345678u, grid) == 0x8D159EAAu);
    CHECK(grid.size() == 2 && grid.front().car == "r390_road_98");
    // Five chosen for Las Vegas' two places: the first only.
    q.entries = {"ford_gt_05", "r390_road_98", "viper_gts_99", "ctr_87", "zonda_c12_00", "slr_mclaren_03"}, q.overwrite_enemy_num = 5;
    CHECK(sim::ai::grid_for(events, q, 0).size() == 2);
}

// The opponents the scripts chose: entries 1 to overwrite_enemy_num with a car. None when an event page leaves
// overwrite_enemy_num 0, though the table still holds an earlier race's entries.
TEST(ai_scripted_entries) {
    menu::RaceRequest q;
    q.entries = {"ka_01", "s2000_01", "", "rs200_84", "nil", "m3_04"};
    q.overwrite_enemy_num = 0;
    CHECK(sim::ai::scripted_entries(q).empty());
    q.overwrite_enemy_num = 3;
    CHECK((sim::ai::scripted_entries(q) == std::vector<size_t>{1, 3}));
    q.overwrite_enemy_num = 9;
    CHECK((sim::ai::scripted_entries(q) == std::vector<size_t>{1, 3, 5}));
    q.overwrite_enemy_num = -1;
    CHECK(sim::ai::scripted_entries(q).empty());
    // A race of fewer places takes the first of them only (a grid of 2: entry 1; of 4: entries 1 and 3).
    q.overwrite_enemy_num = 5;
    CHECK((sim::ai::scripted_entries(q, 2) == std::vector<size_t>{1}));
    CHECK((sim::ai::scripted_entries(q, 4) == std::vector<size_t>{1, 3}));
    CHECK((sim::ai::scripted_entries(q, 0) == std::vector<size_t>{1, 3, 5}));
}

TEST(ai_disc_single_race_max_entry_over_six) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const db::RaceEvents events(db, [disc](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = disc->volume().find(path);
        return e ? std::optional<Bytes>(disc->volume().read(*e)) : std::nullopt;
    });
    const std::optional<db::RaceEvent> e = events.event("sample_entry_6");
    CHECK(e.has_value());
    if (!e) return;
    menu::RaceRequest q;
    q.sequence = "single_race", q.race = "sample_entry_6", q.car = "panda_super_ie_90", q.max_entry = 32;
    CHECK(sim::ai::grid_places(events, *e, q) == 32);
    CHECK(sim::ai::grid_for(events, q, 1u).size() == 32);
    q.max_entry = 6;
    CHECK(sim::ai::grid_places(events, *e, q) == 6);
    q.max_entry = 2;
    CHECK(sim::ai::grid_places(events, *e, q) == 2);
}
