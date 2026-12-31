// Adaptive standing start grid layout on the real courses: geometry, surfaces, walls and original places. Disc data needed.
#include "test_framework.h"
#include "gt4r/disc/disc.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway_gtrw.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/race/start_rule.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/ground.h"
#include "gt4r/sim/session.h"
#include "gt4r/sim/start_grid.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
using namespace gt4r;

namespace {
bool paved(float m) { return m == 0 || m == 1 || (m >= 7 && m <= 12); }
bool same_surface(int m, int start) { return paved(float(start)) ? paved(float(m)) : m == start; }
// The material under the first of the road's start places that has ground beneath it (none: no place has).
std::optional<int> start_surface(const sim::RoadGround& ground, const course::Runway& road) {
    sim::GroundHit hit;
    for (const auto& p : road.grid)
        if (ground.at_place(p.pos, hit)) return hit.material;
    return std::nullopt;
}
}

TEST(start_grid_layout_all_courses_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs()) if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    db::SpecDb db = sim::ai::open_specdb(*disc);
    gt3r::Volume* vol = &disc->volume();
    const db::Labels* labels = db.labels("COURSE");
    CHECK(labels != nullptr);
    if (!labels) return;
    for (const auto& [label, id] : labels->entries) {
        if (!vol->find("crs/" + label) || !vol->find("crs/" + label + ".ad")) continue;
        const race::CourseStart cs = race::course_start(db, label);
        if (cs.rolling) continue;
        const Bytes data = vol->read(*vol->find("crs/" + label));
        const course::CourseFile file = course::CourseFile::parse(data);
        const std::optional<course::Runway> road = course::course_road(file, data);
        if (!road || road->grid.empty()) continue;
        sim::RoadGround ground(*road);
        const std::optional<int> start = start_surface(ground, *road);
        if (!start) continue;
        const int start_material = *start;
        const sim::StartGridResult grid = sim::build_start_grid(
            {&ground, &*road, start_material, cs.way, 32, 1.05f, 4.80f});
        CHECK(grid.places.size() >= road->grid.size() && grid.places.size() <= 32);
        for (size_t i = 0; i < road->grid.size() && i < grid.places.size(); ++i) {
            CHECK(grid.places[i].pos.x == road->grid[i].pos.x && grid.places[i].pos.y == road->grid[i].pos.y &&
                  grid.places[i].pos.z == road->grid[i].pos.z && grid.places[i].heading == road->grid[i].heading);
        }
        if (cs.way == 2) CHECK(grid.places.size() == road->grid.size());
        for (size_t i = road->grid.size(); i < grid.places.size(); ++i) {
            const course::Runway::Place& p = grid.places[i];
            sim::GroundHit h;
            CHECK(ground.at_place(p.pos, h));
            CHECK(same_surface(h.material, start_material));
            CHECK((h.flags & 1) == 0);
            CHECK(std::fabs(h.point.y - p.pos.y) < 0.25f);
            sim::RoadGround::WallHit wall;
            CHECK(!ground.nearest_wall(p.pos, 1.05f + sim::kGridWallMargin, wall));
            float v = 0;
            CHECK(ground.distance_along(p.pos, v));
            course::Vec3 mid;
            float width = 0;
            CHECK(ground.road_middle(v, start_material, p.pos, mid, &width));
            CHECK(width >= 2.0f * (1.05f + sim::kGridWallMargin));
            float prev_v = 0;
            if (ground.distance_along(grid.places[i - 1].pos, prev_v) && cs.way == 1) CHECK(v <= prev_v + 1e-3f); // no wrap on a no-lap course
            for (size_t j = 0; j < i; ++j) {
                const course::Vec3 q = grid.places[j].pos;
                CHECK(std::hypot(p.pos.x - q.x, p.pos.z - q.z) >= 2.1f + sim::kGridLaneMargin - 0.05f);
            }
        }
    }
}

// A course whose road behind the start cannot hold 32 cars safely: the safe places stop short of the request.
TEST(start_grid_capacity_limited_course_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs()) if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const gt3r::Volume::Entry* file = disc->volume().find("crs/trialmt");
    if (!file) SKIP("no trialmt");
    const Bytes data = disc->volume().read(*file);
    const course::CourseFile parsed = course::CourseFile::parse(data);
    const auto road = course::course_road(parsed, data);
    CHECK(road.has_value());
    if (!road) return;
    sim::RoadGround ground(*road);
    const std::optional<int> start = start_surface(ground, *road);
    CHECK(start);
    if (!start) return;
    const int material = *start;
    const sim::StartGridResult grid = sim::build_start_grid(
        {&ground, &*road, material, 0, 32, sim::kGridCapacityCarHalfWidth, sim::kGridCapacityCarLength});
    CHECK(grid.places.size() >= road->grid.size());
    CHECK(grid.places.size() < 32); // the road behind the start narrows before 32 places fit
}

// Extension headings follow the road's actual centre line, not the checkpoint gates' midpoints (Mid-Field's kink),
// and a width step beside the start straight does not tilt them (Suzuka, Fisco Slalom).
TEST(start_grid_extension_heading_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs()) if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    for (const char* name : {"midfield", "r_midfield", "suzuka", "fisco_slalom"}) {
        const gt3r::Volume::Entry* file = disc->volume().find(std::string("crs/") + name);
        CHECK(file != nullptr);
        if (!file) continue;
        const Bytes data = disc->volume().read(*file);
        const course::CourseFile parsed = course::CourseFile::parse(data);
        const auto road = course::course_road(parsed, data);
        CHECK(road.has_value());
        if (!road) continue;
        sim::RoadGround ground(*road);
        const std::optional<int> start = start_surface(ground, *road);
        CHECK(start);
        if (!start) continue;
        const int material = *start;
        const sim::StartGridResult grid = sim::build_start_grid({&ground, &*road, material, 0, 32, 1.05f, 4.80f});
        CHECK(grid.places.size() == 32);
        const bool straight = std::string(name) == "suzuka" || std::string(name) == "fisco_slalom";
        for (size_t i = road->grid.size(); i < grid.places.size(); ++i) {
            const course::Runway::Place& p = grid.places[i];
            float tangent = road->grid[0].heading;
            if (!straight) {
                float v = 0;
                CHECK(ground.distance_along(p.pos, v));
                sim::Vec3 m0, m1;
                float w0 = 0, w1 = 0;
                if (!ground.road_middle(v - 3.0f, material, p.pos, m0, &w0) || !ground.road_middle(v + 3.0f, material, p.pos, m1, &w1)) {
                    CHECK(false);
                    continue;
                }
                tangent = std::atan2(m1.x - m0.x, m1.z - m0.z);
            }
            float diff = p.heading - tangent;
            while (diff > 3.14159265f) diff -= 6.2831853f;
            while (diff < -3.14159265f) diff += 6.2831853f;
            CHECK(std::fabs(diff) < (straight ? 5.0f : 10.0f) * 3.14159265f / 180.0f);
        }
    }
}

// Apricot Hill's pit-entry apron widens the road's run on the pit side beside the straight behind the grid. A wide
// field's rows alongside the apron must keep the straight's direction (the run's centre tilts into the apron).
TEST(start_grid_extension_heading_pit_entry_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs()) if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    for (const char* name : {"apricot", "r_apricot"}) {
        const gt3r::Volume::Entry* file = disc->volume().find(std::string("crs/") + name);
        CHECK(file != nullptr);
        if (!file) continue;
        const Bytes data = disc->volume().read(*file);
        const course::CourseFile parsed = course::CourseFile::parse(data);
        const auto road = course::course_road(parsed, data);
        CHECK(road.has_value());
        if (!road) continue;
        sim::RoadGround ground(*road);
        const std::optional<int> start = start_surface(ground, *road);
        CHECK(start);
        if (!start) continue;
        const int material = *start;
        const sim::StartGridResult grid = sim::build_start_grid({&ground, &*road, material, 0, 32, 1.05f, 4.80f});
        CHECK(grid.places.size() == 32);
        if (grid.places.size() != 32) continue;
        int checked = 0;
        for (size_t i = road->grid.size(); i < grid.places.size(); ++i) {
            float v = 0;
            CHECK(ground.distance_along(grid.places[i].pos, v));
            if (v < 3470.0f || v > 3580.0f) continue; // the rows alongside the pit entry
            float diff = grid.places[i].heading - road->grid[0].heading;
            while (diff > 3.14159265f) diff -= 6.2831853f;
            while (diff < -3.14159265f) diff += 6.2831853f;
            CHECK(std::fabs(diff) < 1.2f * 3.14159265f / 180.0f);
            ++checked;
        }
        CHECK(checked >= 6);
    }
}

TEST(start_grid_fit_keeps_player_and_drops_rear) {
    const int places[] = {3, 5, 0, 1, 4, 2};
    const sim::StartGridFit fit = sim::fit_start_grid(places, 4);
    CHECK((fit.entries == std::vector<size_t>{0, 2, 3, 5}));
    CHECK((fit.places == std::vector<int>{3, 0, 1, 2}));
    const int pole[] = {5, 0, 1, 2, 3, 4};
    const sim::StartGridFit far = sim::fit_start_grid(pole, 3);
    CHECK((far.entries == std::vector<size_t>{0, 1, 2}));
    CHECK((far.places == std::vector<int>{2, 0, 1}));
    CHECK(sim::fit_start_grid(pole, 6).entries.size() == 6);
    CHECK(sim::fit_start_grid(pole, 6).places == std::vector<int>({5, 0, 1, 2, 3, 4}));
    CHECK(sim::fit_start_grid(pole, 0).entries.empty());
    const int simple[] = {2, 0, 1};
    const sim::StartGridFit same = sim::fit_start_grid(simple, 3);
    CHECK((same.entries == std::vector<size_t>{0, 1, 2}));
    CHECK((same.places == std::vector<int>{2, 0, 1}));
}

TEST(start_grid_lanes_do_not_clamp_inverted_interval) {
    // The runs are shifted apart enough that the pair misses fitting by 0.5 mm: the lanes cannot be placed side by side.
    const float lo[] = {0.0f, -10.0f}, hi[] = {10.0f, 2.4495f}, base[] = {-1.23f, 1.23f};
    float lat[] = {0.0f, 0.0f};
    CHECK(!sim::fit_grid_lanes(lo, hi, base, 2.45f, lat));
    // A pair that fits inside symmetric runs is shifted apart to the minimum separation.
    const float lo2[] = {-2.0f, -2.0f}, hi2[] = {2.0f, 2.0f}, base2[] = {0.0f, 0.0f};
    float lat2[] = {0.0f, 0.0f};
    CHECK(sim::fit_grid_lanes(lo2, hi2, base2, 2.45f, lat2));
    CHECK(std::fabs(lat2[1] - lat2[0]) >= 2.45f - 1e-4f);
}

TEST(start_grid_capacity_uses_car_size_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs()) if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const gt3r::Volume::Entry* file = disc->volume().find("crs/paris_tarmac");
    CHECK(file != nullptr);
    if (!file) return;
    const Bytes data = disc->volume().read(*file);
    const course::CourseFile parsed = course::CourseFile::parse(data);
    const auto road = course::course_road(parsed, data);
    CHECK(road.has_value());
    if (!road) return;
    sim::RoadGround ground(*road);
    const std::optional<int> start = start_surface(ground, *road);
    CHECK(start);
    if (!start) return;
    const int material = *start;
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const sim::Program program = sim::Program::load(*disc);
    sim::Equipment tank;
    CHECK(sim::stock_car(db, program, "tank_car_03", tank));
    const sim::Equipment eqs[] = {tank};
    const sim::GridCarSize size = sim::grid_car_size(db, program, eqs);
    CHECK(size.half_width > sim::kGridCapacityCarHalfWidth);
    CHECK(size.length > sim::kGridCapacityCarLength);
    const sim::CourseRow row = sim::course_row(db, "paris_tarmac").value_or(sim::CourseRow{});
    const sim::StartGridResult actual =
        sim::build_start_grid({&ground, &*road, material, row.way, 32, size.half_width, size.length});
    const sim::StartGridResult conservative =
        sim::build_start_grid({&ground, &*road, material, row.way, 32, sim::kGridCapacityCarHalfWidth, sim::kGridCapacityCarLength});
    const int capacity = int(actual.places.size());
    CHECK(capacity > int(road->grid.size()));
    CHECK(capacity < int(conservative.places.size()));
    const std::shared_ptr<const course::Runway> shared = std::make_shared<const course::Runway>(*road);
    sim::Session::Options no_hold;
    no_hold.hold_steps = 0;
    std::vector<sim::Entry> entries(static_cast<size_t>(capacity));
    for (size_t i = 0; i < entries.size(); ++i) {
        CHECK(sim::stock_car(db, program, "tank_car_03", entries[i].equipment));
        entries[i].grid_place = int(i);
    }
    const std::unique_ptr<sim::Session> session =
        std::make_unique<sim::Session>(db, program, shared, entries, std::optional<sim::CourseRow>(row), &no_hold);
    CHECK(session && session->cars().size() == size_t(capacity));
    std::vector<sim::Entry> too_many(static_cast<size_t>(conservative.places.size()));
    for (size_t i = 0; i < too_many.size(); ++i) {
        CHECK(sim::stock_car(db, program, "tank_car_03", too_many[i].equipment));
        too_many[i].grid_place = int(i);
    }
    bool threw = false;
    try {
        sim::Session over(db, program, shared, too_many, std::optional<sim::CourseRow>(row), &no_hold);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

namespace {

struct KeptRoad {
    std::shared_ptr<const course::Runway> road;
    std::unique_ptr<sim::RoadGround> ground; // a session's own: made anew each time
    int material = 0;
};

KeptRoad kept_road(Disc& disc, const std::string& name) {
    KeptRoad r;
    const gt3r::Volume::Entry* file = disc.volume().find("crs/" + name);
    if (!file) return r;
    const Bytes data = disc.volume().read(*file);
    std::optional<course::Runway> road = course::course_road(course::CourseFile::parse(data), data);
    if (!road) return r;
    r.road = std::make_shared<const course::Runway>(std::move(*road));
    r.ground = std::make_unique<sim::RoadGround>(*r.road);
    sim::GroundHit hit;
    for (const auto& p : r.road->grid)
        if (r.ground->at_place(p.pos, hit)) {
            r.material = hit.material;
            break;
        }
    return r;
}

bool same_places(const std::vector<course::Runway::Place>& a, const std::vector<course::Runway::Place>& b) {
    static_assert(sizeof(course::Runway::Place) == 4 * sizeof(float));
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof a[0]) == 0;
}

} // namespace

// A grid kept between a race's restarts is the one worked out afresh, bit for bit, whatever changes between two of them, and
// the same race's grid is worked out once. (Paris is tight: there every one of these changes moves places.)
TEST(start_grid_kept_matches_fresh_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs()) if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const KeptRoad forward = kept_road(*disc, "r_paris_tarmac"), reverse = kept_road(*disc, "paris_tarmac"), again = kept_road(*disc, "r_paris_tarmac");
    CHECK(forward.road && reverse.road && again.road);
    if (!forward.road || !reverse.road || !again.road) return;
    const auto fresh = [](const KeptRoad& on, sim::StartGridRequest q) {
        q.road = on.road.get(), q.ground = on.ground.get();
        return sim::build_start_grid(q).places;
    };
    sim::KeptStartGrid kept;
    int builds = 0;
    const auto check = [&](const KeptRoad& on, sim::StartGridRequest q) {
        const std::vector<course::Runway::Place> want = fresh(on, q);
        for (int restart = 0; restart < 3; ++restart) {
            const sim::RoadGround ground(*on.road);
            q.road = on.road.get(), q.ground = &ground;
            CHECK(same_places(kept.places(on.road, q), want));
        }
        CHECK(kept.builds() == ++builds);
    };
    sim::StartGridRequest first;
    first.material = forward.material, first.needed = 12, first.car_half_width = 0.85f, first.car_length = 4.2f;
    // A change and the first field again; the change moves places or changes their number, so the grid kept before it is wrong.
    const auto change = [&](const char* what, const KeptRoad& on, const sim::StartGridRequest& q) {
        const bool moved = !same_places(fresh(on, q), fresh(forward, first));
        if (!moved) std::printf("  %s: the same places\n", what);
        CHECK(moved);
        check(on, q), check(forward, first);
    };
    const auto with = [&](auto&& set) {
        sim::StartGridRequest q = first;
        set(q);
        return q;
    };
    check(forward, first);
    change("more cars", forward, with([](auto& q) { q.needed = 32; }));
    change("fewer cars", forward, with([](auto& q) { q.needed = 8; }));
    change("a wider car", forward, with([](auto& q) { q.car_half_width = 1.6f; }));
    change("a longer car", forward, with([](auto& q) { q.car_length = 12.0f; }));
    change("a course without a distance", forward, with([](auto& q) { q.way = 2; }));
    change("another start surface", forward, with([](auto& q) { q.material = 4; }));
    change("the course the other way round", reverse, with([&](auto& q) { q.material = reverse.material; }));
    check(again, first); // (the same course loaded again: its road is another)
}

// Races built one after another with one kept grid begin and run as races that each work their own out: the same race again,
// then with a car changed for a larger one, with fewer cars, with places exchanged and with the first field again.
TEST(session_kept_start_grid_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs()) if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const KeptRoad on = kept_road(*disc, "r_hongkong");
    CHECK(on.road != nullptr);
    if (!on.road) return;
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const sim::Program program = sim::Program::load(*disc);
    const std::optional<sim::CourseRow> row = sim::course_row(db, "r_hongkong");
    sim::KeptStartGrid kept;
    const auto check = [&](const std::vector<sim::Entry>& entries, int builds) { // (gives the last car's start)
        sim::Session::Options options;
        options.hold_steps = 30;
        sim::Session fresh(db, program, std::make_shared<const course::Runway>(*on.road), entries, row, &options);
        options.start_grid = &kept;
        sim::Session s(db, program, on.road, entries, row, &options);
        CHECK(kept.builds() == builds);
        const std::array<u32, 2> start{fresh.record(entries.size() - 1).pos.x.bits, fresh.record(entries.size() - 1).pos.y.bits};
        std::vector<race::CarInput> inputs(entries.size());
        for (size_t i = 0; i < inputs.size(); ++i) inputs[i].throttle = 1.0f;
        for (int step = 0; step <= 60; ++step) {
            for (size_t i = 0; i < entries.size(); ++i) {
                const auto &a = fresh.record(i), &b = s.record(i);
                CHECK(a.pos.x.bits == b.pos.x.bits && a.pos.y.bits == b.pos.y.bits && a.pos.z.bits == b.pos.z.bits);
                CHECK(a.vel.x.bits == b.vel.x.bits && a.vel.y.bits == b.vel.y.bits && a.vel.z.bits == b.vel.z.bits);
            }
            fresh.step_once(inputs), s.step_once(inputs);
        }
        return start;
    };
    std::vector<sim::Entry> entries(10);
    for (size_t i = 0; i < entries.size(); ++i) {
        CHECK(sim::stock_car(db, program, "ka_01", entries[i].equipment));
        entries[i].grid_place = int(i);
    }
    const std::vector<sim::Entry> first = entries;
    const std::array<u32, 2> start = check(first, 1);
    check(first, 1);
    CHECK(sim::stock_car(db, program, "tank_car_03", entries[3].equipment));
    CHECK(check(entries, 2) != start); // (the larger car moves the last place, another car's)
    entries.pop_back(), check(entries, 3);
    std::swap(entries[0].grid_place, entries[8].grid_place), check(entries, 3); // (the same places, other cars on them)
    check(first, 4);
    entries.assign(first.begin(), first.begin() + 6), check(entries, 4); // (the road's own grid holds them)
}
