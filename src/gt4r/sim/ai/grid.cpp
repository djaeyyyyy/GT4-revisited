#include "gt4r/sim/ai/grid.h"

#include "sim/exact/car_record.h"

#include <algorithm>

namespace gt4r::sim::ai {

static_assert(size_t(kMaxRaceCars) == gt3r::sim::exact::kMaxCars);

RaceRandom& race_random() {
    static RaceRandom r;
    return r;
}

Pace pace_for(const db::RaceEvent& e) {
    Pace p;
    p.throttle = e.ai_throttle, p.brake = e.ai_brake, p.corner = e.ai_corner;
    // The rubber band (0x365480): percents, metres, tens of metres; the overall share 0 reads as 100.
    p.global = float(e.band_global ? e.band_global : 100) * 0.01f;
    p.slow = float(e.slow_pct) * 0.01f, p.slow_start = float(e.slow_start), p.slow_full = float(e.slow_full) * 10.0f;
    p.fast = float(e.fast_pct) * 0.01f, p.fast_start = float(e.fast_start), p.fast_full = float(e.fast_full) * 10.0f;
    p.band_global = e.band_global, p.band_mode = e.band_mode, p.slow_pct = e.slow_pct, p.slow_start_m = e.slow_start, p.slow_full_10m = e.slow_full;
    p.fast_pct = e.fast_pct, p.fast_start_m = e.fast_start, p.fast_full_10m = e.fast_full;
    // The places' held starts (0x447828: place 0 the row's +0x91, places 1 .. 5 its +0x8C .. +0x90), in seconds.
    if (e.bytes.size() > 0x91) {
        p.start_delay[0] = s16(e.bytes[0x91]);
        for (size_t i = 1; i < 6; ++i) p.start_delay[i] = s16(e.bytes[0x8B + i]);
    }
    return p;
}

std::vector<GridEntry> grid_for(const db::RaceEvents& events, const menu::RaceRequest& request, u32 seed) {
    RaceRandom r(seed ? seed : RaceRandom::kStart);
    return grid_for(events, request, r, false);
}

int grid_places(const db::RaceEvents& events, const db::RaceEvent& e, const menu::RaceRequest& request) {
    if (e.grid <= 0) return request.max_entry;
    if (request.sequence == "solo_event") {
        if ((e.id & 0x40000000u) != 0) return std::min(e.grid, kMaxRaceCars); // (a mod event's own grid)
        const int most = events.course_cars(request.course.empty() ? e.course : request.course);
        return most > 0 ? std::min(e.grid, most) : e.grid;
    }
    if (request.sequence == "single_race" || request.sequence == "practice") {
        if (request.max_entry <= 0) return e.grid;
        if (request.max_entry > 6) return std::min(request.max_entry, kMaxRaceCars); // (port: Quick Race custom's request)
        return std::min(e.grid, request.max_entry);
    }
    return e.grid;
}

std::vector<size_t> scripted_entries(const menu::RaceRequest& request, int places) {
    std::vector<size_t> out;
    size_t last = std::min(request.entries.size(), size_t(std::max(request.overwrite_enemy_num, 0)) + 1);
    if (places > 0) last = std::min(last, size_t(places));
    for (size_t i = 1; i < last; ++i)
        if (!request.entries[i].empty() && request.entries[i] != "nil") out.push_back(i);
    return out;
}

std::vector<GridEntry> draw_pool(const std::vector<db::Opponent>& pool, int places, RaceRandom& random, const std::string& skip_car) {
    std::vector<GridEntry> out;
    const size_t n = pool.size();
    std::vector<bool> used(n, false);
    size_t free = n;
    if (!skip_car.empty())
        for (size_t i = 0; i < n; ++i)
            if (pool[i].car == skip_car) used[i] = true, --free;
    for (int k = 0; k < places; ++k) {
        const gt3r::ee::F value = random.next();
        if (n == 0) { // (an empty pool: the number spent, the place left without a car, 0x306DD8 answering -1)
            out.emplace_back();
            continue;
        }
        size_t i = size_t(gt3r::ee::to_int(value * gt3r::ee::int_to_f(s32(n)))) % n;
        if (free > 0) {
            while (used[i]) i = (i + 1) % n;
            used[i] = true, --free;
        }
        const db::Opponent& o = pool[i];
        GridEntry g;
        g.car = o.car, g.paint = o.paint, g.parts = o.parts, g.param = o.param, g.enemy = o.enemy;
        out.push_back(g);
    }
    return out;
}

// In a listed lineup, choose the entries themselves in order. Sorting a random
// draw by model loses both the selected variants and repeated models' liveries.
static std::vector<GridEntry> event_grid(const db::RaceEvents& events, const db::RaceEvent& event, int count,
                                         RaceRandom& random, const std::string& skip = {}) {
    const auto pool = events.pool(event);
    if (pool.empty() || !events.listed_grid(event)) return draw_pool(pool, count, random, skip);
    std::vector<GridEntry> out;
    for (int i = 0; i < count; ++i) {
        const auto& o = pool[size_t(i) % pool.size()];
        out.push_back({o.car, o.paint, o.parts, o.param, o.enemy});
    }
    return out;
}

std::vector<GridEntry> preview_grid(const db::RaceEvents& events, const db::RaceEvent& event, RaceRandom& random) {
    std::vector<GridEntry> out = event_grid(events, event, event.grid, random);
    out.erase(std::remove_if(out.begin(), out.end(), [](const GridEntry& g) { return g.car.empty(); }), out.end());
    return out;
}

std::vector<GridEntry> grid_for(const db::RaceEvents& events, const menu::RaceRequest& request, RaceRandom& random, bool skip_player_car,
                                std::vector<GridEntry>* drawn) {
    std::vector<GridEntry> out;
    const std::optional<db::RaceEvent> event = request.race.empty() ? std::nullopt : events.event(request.race);
    const int places = event ? grid_places(events, *event, request) : 0;
    // The event's pool, drawn for every opponent place.
    if (event) out = event_grid(events, *event, places - 1, random, skip_player_car ? request.car : std::string());
    GridEntry me;
    me.car = request.car, me.paint = request.paint, me.player = true;
    if (drawn) {
        *drawn = out;
        if (!request.car.empty()) drawn->push_back(me);
    }
    // The scripts' entry table over the first places: entry 0 is the player's car (arcade's doGame shifts it for the
    // course like the others), entries 1 to overwrite_enemy_num the opponents they chose.
    size_t at = 0;
    for (const size_t i : scripted_entries(request, places)) {
        GridEntry g;
        g.car = request.entries[i], g.scripted = true;
        if (at < out.size()) out[at] = g;
        else out.push_back(g);
        ++at;
    }
    // (the places an empty pool left without a car and the scripts did not take run no car)
    out.erase(std::remove_if(out.begin(), out.end(), [](const GridEntry& g) { return g.car.empty(); }), out.end());
    if (!request.car.empty()) out.push_back(me);
    return out;
}

} // namespace gt4r::sim::ai
