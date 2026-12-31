#include "gt4r/sim/ai/entrant.h"
#include "gt4r/formats/db/event_paints.h"

#include "base/ee_float.h"
#include "gt4r/race/car_liveries.h"

#include <algorithm>

namespace gt4r::sim::ai {

namespace {

constexpr u32 kEnemyTable = 38; // ENEMY_CARS

std::optional<u32> label_id(db::SpecDb& db, const char* table, const std::string& label) {
    const db::Labels* l = db.labels(table);
    return l ? l->id(label) : std::nullopt;
}

} // namespace

std::optional<EntrySettings> EntrySettings::read(ByteSpan r) {
    if (r.size() < 0x25) return std::nullopt;
    EntrySettings s;
    s.output = rd16(r, 0x00), s.final_drive = rd16(r, 0x02);
    s.ride[0] = rd16(r, 0x04), s.ride[1] = rd16(r, 0x06);
    s.spring[0] = r[0x08], s.spring[1] = r[0x0A];
    s.downforce[0] = r[0x0C], s.downforce[1] = r[0x0D];
    for (u32 i = 0; i < 6; ++i) s.lsd[i] = r[0x0E + i];
    s.gear_slider = r[0x14];
    s.camber[0] = r[0x15], s.camber[1] = r[0x16];
    s.toe[0] = r[0x17], s.toe[1] = r[0x18];
    for (u32 i = 0; i < 8; ++i) s.dampers[i] = r[0x19 + i];
    s.anti_roll[0] = r[0x21], s.anti_roll[1] = r[0x22];
    s.ascc = r[0x23], s.tcs = r[0x24];
    return s;
}

void EntrySettings::apply(Equipment& eq, bool entered) const {
    eq.set_h(Equipment::FinalDrive, final_drive);
    eq.set_b(Equipment::GearSlider, gear_slider);
    // The differentials: the row's front three, then the rear three, into the record's front / rear pairs.
    static constexpr u32 kLsd[6] = {0, 2, 4, 1, 3, 5};
    for (u32 i = 0; i < 6; ++i) eq.set_b(Equipment::LsdSettings + kLsd[i], lsd[i]);
    eq.set_b(Equipment::DownforceFront, downforce[0]), eq.set_b(Equipment::DownforceRear, downforce[1]);
    for (u32 i = 0; i < 8; ++i) eq.set_b(Equipment::Dampers + i, dampers[i]);
    eq.set_b(Equipment::CamberFront, camber[0]), eq.set_b(Equipment::CamberRear, camber[1]);
    eq.set_b(Equipment::ToeFront, toe[0]), eq.set_b(Equipment::ToeRear, toe[1]);
    eq.set_b(Equipment::AntiRollFront, anti_roll[0]), eq.set_b(Equipment::AntiRollRear, anti_roll[1]);
    eq.set_h(Equipment::RideFront, ride[0]), eq.set_h(Equipment::RideRear, ride[1]);
    eq.set_b(Equipment::SpringFront, spring[0]), eq.set_b(Equipment::SpringRear, spring[1]);
    eq.set_b(Equipment::TcscIndex, tcs);
    eq.set_b(Equipment::AsccIndices, ascc);
    // 0x445B78: the record names an entered car (its +0x08 is not none).
    if (entered) eq.set_h(Equipment::OutputFactor, output);
}

int paint_count(db::SpecDb& db, const Equipment& eq) {
    const db::PartId v = eq.part(Equipment::Variation);
    if (v == db::kNoPart) return 0;
    const db::Table* rows = db.table("VARIATIONamerican");
    if (!rows) return 0;
    size_t first = 0;
    return int(rows->rows(db::part_row_id(v), first));
}

int choice_count(db::SpecDb& db, const Equipment& eq) {
    int n = paint_count(db, eq);
    const db::PartId car = eq.part(Equipment::Car);
    if (const db::Table* cars = car == db::kNoPart ? nullptr : db.table("GENERIC_CAR")) {
        const ByteSpan row = cars->row(db::part_row_id(car));
        if (n > 0 && row.size() > 0x12 && (row[0x12] & 2)) --n;
    }
    return n;
}

// Equipment has only one byte for a factory finish. The full appearance
// travels with the grid entry into preview, race, replay and series setup.
static int factory_finish(const std::string& car, int paint, int count) {
    if (paint >= count)
        if (const auto p = db::installed_event_paint(car, paint)) return p->finish;
    return paint;
}

bool opponent_equipment(db::SpecDb& db, const Program& program, const db::Opponent& o, Equipment& out) {
    const db::Table* cars = db.table("GENERIC_CAR");
    const db::Table* sets = db.table("DEFAULT_PARTS");
    if (!cars || !sets) return false;
    db::CarParts car;
    car.car_id = o.car_id;
    const ByteSpan car_row = cars->row(o.car_id);
    if (car_row.size() < 0x18) return false;
    car.car_row.assign(car_row.begin(), car_row.end());
    car.parts.fill(db::kNoPart);
    const ByteSpan parts = sets->row(o.parts_id);
    if (parts.size() < 26 * 8) return false;
    for (size_t k = 0; k < 26; ++k) {
        const u32 r = rd32(parts, 8 * k), t = rd32(parts, 8 * k + 4);
        if (t >= 1 && t <= 26 && r != 0xFFFFFFFFu) car.parts[t - 1] = db::part_id(t, r);
    }
    if (!parts_equipment(db, car, out)) return false;
    out.set_part(0x08, db::part_id(kEnemyTable, o.enemy_id));
    if (out.part(Equipment::Variation) == db::kNoPart) return false;
    // The row's settings (DEFAULT_PARAM, none: the parts' defaults), then a computed gearbox's ratios from them.
    if (const db::Table* params = db.table("DEFAULT_PARAM"))
        if (const std::optional<EntrySettings> s = EntrySettings::read(params->row(o.param_id))) s->apply(out, true);
    computed_gears(db, program, out);
    // 0x445880: a paint the car has (-1 as well: 0xFF, the race's choice).
    const int n = paint_count(db, out), finish = factory_finish(o.car, o.paint, n);
    if (finish < n) out.set_b(0x18, u8(finish));
    return true;
}

bool entry_equipment(db::SpecDb& db, const Program& program, const db::RaceEvents& events, const GridEntry& g, Equipment& out) {
    if (!g.enemy.empty())
        if (const std::optional<u32> id = label_id(db, "ENEMY_CARS", g.enemy))
            if (std::optional<db::Opponent> o = events.opponent(*id)) {
                o->paint = g.paint;
                return opponent_equipment(db, program, *o, out);
            }
    if (!stock_car(db, program, g.car, out)) return false;
    const int n = paint_count(db, out), finish = factory_finish(g.car, g.paint, n);
    if (finish >= 0 && finish < n) out.set_b(0x18, u8(finish));
    return true;
}

using gt3r::ee::F;

PaintColour paint_colour(db::SpecDb& db, const Equipment& eq, int paint) {
    PaintColour c;
    const db::PartId v = eq.part(Equipment::Variation);
    const db::Table* rows = v == db::kNoPart ? nullptr : db.table("VARIATIONamerican");
    size_t first = 0;
    if (!rows || paint < 0) return c;
    const size_t n = rows->rows(db::part_row_id(v), first);
    if (size_t(paint) >= n) return c;
    // 0x4458D0: the car's paint row whose number (+0x04) is the paint + 1.
    ByteSpan row;
    for (size_t i = 0; i < n && row.empty(); ++i) {
        const ByteSpan r = rows->row_at(first + i);
        if (r.size() >= 0x28 && rd32(r, 0x04) == u32(paint + 1)) row = r;
    }
    if (row.size() < 0x28) return c;
    const u32 word = rd32(row, 0x24);
    const F k255 = F::raw(0x437F0000);
    const F r = gt3r::ee::int_to_f(s32(word & 0xFF)) / k255, g = gt3r::ee::int_to_f(s32((word >> 8) & 0xFF)) / k255,
            b = gt3r::ee::int_to_f(s32((word >> 16) & 0xFF)) / k255;
    F len = gt3r::ee::sqrt((r * r + g * g) + b * b);
    if (len == F()) len = F::raw(0x3F800000);
    c.length = len, c.x = r / len, c.y = g / len, c.z = b / len;
    return c;
}

namespace {

// 0x40A338: how alike two paints are, 0 .. 1: their directions' agreement less their colours' distance over the
// largest (the root of 3); 1 for the same colour.
F likeness(const PaintColour& a, const PaintColour& b) {
    const F one = F::raw(0x3F800000), zero;
    if (a.x == b.x && a.y == b.y && a.z == b.z && a.length == b.length) return one;
    const F root3 = F::raw(0x3FDDB3D7);
    const F dx = a.x * a.length - b.x * b.length, dy = a.y * a.length - b.y * b.length, dz = a.z * a.length - b.z * b.length;
    const F dist = gt3r::ee::sqrt((dx * dx + dy * dy) + dz * dz);
    const F dot = (a.x * b.x + a.y * b.y) + a.z * b.z;
    const F l = ((root3 - dist) / root3) * dot;
    if (l < zero) return zero;
    return one < l ? one : l;
}

// Ours: a car with installed liveries (race/car_liveries.h) draws evenly among the paints it shows and them, those its
// likes already wear in the grid left out while there are others; -1 for a car without any, whose paint the game's own way
// chooses.
int livery_draw(db::SpecDb& db, const std::vector<Equipment>& grid, size_t e, const std::function<float()>& random) {
    const db::Labels* labels = db.labels("GENERIC_CAR");
    const db::PartId car = grid[e].part(Equipment::Car);
    const std::string* label = labels && car != db::kNoPart ? labels->label(db::part_row_id(car)) : nullptr;
    const int liveries = label ? int(race::listed_liveries(db, *label).size()) : 0;
    if (liveries <= 0) return -1;
    std::vector<int> all, unworn;
    for (int i = 0; i < choice_count(db, grid[e]); ++i) all.push_back(i);
    const int own = paint_count(db, grid[e]);
    for (int i = own; i < own + liveries && i <= 0x7F; ++i) all.push_back(i); // (the byte is read signed)
    for (int i : all)
        if (std::none_of(grid.begin(), grid.end(), [&](const Equipment& g) { return g.part(Equipment::Car) == car && g.b(0x18) == i; })) unworn.push_back(i);
    const std::vector<int>& from = unworn.empty() ? all : unworn;
    return from.empty() ? -1 : from[std::min(size_t(random() * float(from.size())), from.size() - 1)];
}

struct Candidate {
    int paint = 0;
    PaintColour colour;
    F weight;
};

} // namespace

void choose_paints(db::SpecDb& db, std::vector<Equipment>& grid, const std::function<float()>& random) {
    const F one = F::raw(0x3F800000);
    for (size_t e = 0; e < grid.size(); ++e) {
        if (grid[e].b(0x18) != 0xFF) continue;
        if (const int pick = livery_draw(db, grid, e, random); pick >= 0) {
            grid[e].set_b(0x18, u8(pick));
            continue;
        }
        // 0x40A6F0: every car's candidates: its paint when fixed, else each of its paints weighed down by 0.984375 a step.
        std::vector<std::vector<Candidate>> cands(grid.size());
        for (size_t j = 0; j < grid.size(); ++j) {
            const u8 fixed = grid[j].b(0x18);
            if (fixed != 0xFF) {
                cands[j].push_back({int(fixed), paint_colour(db, grid[j], fixed), one});
                continue;
            }
            const int n = choice_count(db, grid[j]);
            F w = one, sum;
            for (int i = 0; i < n; ++i) {
                cands[j].push_back({i, paint_colour(db, grid[j], i), w});
                sum = sum + w;
                w = w * F::raw(0x3F7C0000);
            }
            for (Candidate& c : cands[j]) c.weight = c.weight / sum;
        }
        std::vector<Candidate>& mine = cands[e];
        if (mine.empty()) continue;
        F total;
        for (size_t k = 0; k < mine.size(); ++k) {
            F against = one;
            for (size_t j = 0; j < grid.size(); ++j)
                for (size_t c = 0; c < cands[j].size(); ++c) {
                    if (j == e && c == k) continue;
                    F l = likeness(mine[k].colour, cands[j][c].colour);
                    if (cands[j].size() == 1) {
                        for (int p = 0; p < 6; ++p) l = l * l;
                        l = l * F::raw(0x461C4000);
                    }
                    against = against + l;
                }
            mine[k].weight = mine[k].weight * (one / against);
            total = total + mine[k].weight;
        }
        // 0x40A5A0: in rising weight (by swaps, which do not always keep equal weights in order), then each its share.
        for (size_t i = 1; i < mine.size(); ++i) {
            Candidate x = mine[i];
            for (size_t j = 0; j < i; ++j)
                if (x.weight < mine[j].weight) std::swap(x, mine[j]);
            mine[i] = x;
        }
        for (Candidate& c : mine) c.weight = c.weight / total;
        // A fresh draw against each candidate's share in turn, the last taken when none is.
        size_t pick = mine.size() - 1;
        for (size_t i = 0; i + 1 < mine.size(); ++i)
            if (F(random()) < mine[i].weight) {
                pick = i;
                break;
            }
        grid[e].set_b(0x18, u8(mine[pick].paint));
    }
}

std::vector<Equipment> grid_equipment(db::SpecDb& db, const Program& program, const db::RaceEvents& events, const std::vector<GridEntry>& grid,
                                      u32 seed, const Equipment* player) {
    RaceRandom r(seed ? seed : RaceRandom::kStart);
    return grid_equipment(db, program, events, grid, r, player);
}

// The online public test's program, after the paint choice (0x2C8A58 from RaceInformation::vf15): each drawn place whose
// number is unset gets one, trunc(5 + (100 - 5) x the generator's) (5: the program's word 0x6F28BC), drawn again while
// another place has it. The number is the place's record byte +0x169 (the race's slot +0x1141), which that program's cleared
// record (0x303BF8) sets to 0xFF; a place the scripts' car replaces is cleared again. The race shows it with "%c%d"
// (0x26B3C0; 101 .. 104 as 1 .. 4 in another style). Answers the numbers in the places' order (none for another program).
static std::vector<u8> number_places(RaceRandom& random, size_t places) {
    std::vector<u8> taken;
    if (!random.online_test()) return taken;
    const gt3r::ee::F low = gt3r::ee::int_to_f(5), high = gt3r::ee::int_to_f(100);
    for (size_t k = 0; k < places; ++k) {
        s32 v = 0;
        do v = gt3r::ee::to_int((high - low) * random.next() + low);
        while (std::find(taken.begin(), taken.end(), u8(v)) != taken.end());
        taken.push_back(u8(v));
    }
    return taken;
}

// (the online public test's cleared record: no number)
static void clear_numbers(const RaceRandom& random, std::vector<Equipment>& cars) {
    if (random.online_test())
        for (Equipment& e : cars) e.set_b(Equipment::PlaceNumber, 0xFF);
}

std::vector<Equipment> grid_equipment(db::SpecDb& db, const Program& program, const db::RaceEvents& events, const std::vector<GridEntry>& grid,
                                      RaceRandom& random, const Equipment* player, const std::vector<GridEntry>* drawn) {
    // The pool's grid first, its paints chosen and its places numbered; then the scripts' cars over the first places, the
    // others kept. (A place an empty pool left without a car has nothing to choose a paint for.)
    const bool scripted = std::any_of(grid.begin(), grid.end(), [](const GridEntry& g) { return g.scripted; });
    const bool empty_places = drawn && std::any_of(drawn->begin(), drawn->end(), [](const GridEntry& g) { return g.car.empty(); });
    if (drawn && (scripted || empty_places)) {
        std::vector<GridEntry> cars;
        size_t places = 0;
        for (const GridEntry& g : *drawn) {
            if (!g.car.empty()) cars.push_back(g);
            places += !g.player;
        }
        std::vector<Equipment> pool(cars.size());
        for (size_t i = 0; i < cars.size(); ++i) {
            if (cars[i].player && player) pool[i] = *player;
            else entry_equipment(db, program, events, cars[i], pool[i]);
        }
        choose_paints(db, pool, [&random]() { return random.next().host(); });
        const std::vector<u8> numbers = number_places(random, places);
        std::vector<Equipment> out(grid.size());
        clear_numbers(random, pool);
        size_t opponents = 0;
        for (size_t i = 0; i < grid.size(); ++i) {
            if (grid[i].player) {
                if (!cars.empty() && cars.back().player) out[i] = pool.back();
                else if (player) out[i] = *player;
                else entry_equipment(db, program, events, grid[i], out[i]);
                if (random.online_test()) out[i].set_b(Equipment::PlaceNumber, 0xFF);
                continue;
            }
            const size_t at = opponents++;
            if (!grid[i].scripted && at < drawn->size() && !(*drawn)[at].player && !(*drawn)[at].car.empty()) {
                out[i] = pool[at];
                if (at < numbers.size()) out[i].set_b(Equipment::PlaceNumber, numbers[at]);
                continue;
            }
            entry_equipment(db, program, events, grid[i], out[i]);
            if (random.online_test()) out[i].set_b(Equipment::PlaceNumber, 0xFF);
            if (grid[i].enemy.empty() && grid[i].paint < 0 && paint_count(db, out[i]) > 0) out[i].set_b(0x18, 0xFF);
        }
        choose_paints(db, out, [&random]() { return random.next().host(); });
        return out;
    }
    std::vector<Equipment> out(grid.size());
    for (size_t i = 0; i < grid.size(); ++i) {
        if (grid[i].player && player) out[i] = *player;
        else entry_equipment(db, program, events, grid[i], out[i]);
        // A car a script entered without a paint: the race's to choose (0x445880 with a paint word of 0), as a pool's.
        if (!grid[i].player && grid[i].enemy.empty() && grid[i].paint < 0 && paint_count(db, out[i]) > 0) out[i].set_b(0x18, 0xFF);
    }
    choose_paints(db, out, [&random]() { return random.next().host(); });
    // (the drawn places: every opponent when the scripts chose none)
    clear_numbers(random, out);
    if (drawn) {
        const std::vector<u8> numbers = number_places(random, size_t(std::count_if(drawn->begin(), drawn->end(), [](const GridEntry& g) { return !g.player; })));
        for (size_t i = 0, at = 0; i < out.size() && at < numbers.size(); ++i)
            if (!grid[i].player) out[i].set_b(Equipment::PlaceNumber, numbers[at++]);
    }
    return out;
}

} // namespace gt4r::sim::ai
