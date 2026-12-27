// Every event of the disc's car database can be raced as it stands (docs/formats/database.md "Events: RACE and ENEMY_CARS"): its
// course, its grid, its opponents with their parts, its entry list.

#include "test_framework.h"

#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/formats/db/race_events.h"
#include "gt4r/sim/ai/entrant.h"
#include "gt4r/sim/ai/grid.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/car_spec.h"

#include <map>

using namespace gt4r;

namespace {

db::SpecDb::Reader reader(Disc& disc) {
    gt3r::Volume* vol = &disc.volume();
    return [vol](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = vol->find(path);
        return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
    };
}

size_t grid_places(const db::SpecDb::Reader& read, const std::string& course) {
    const std::optional<Bytes> file = read("crs/" + course);
    if (!file) return 0;
    const course::CourseFile c = course::CourseFile::parse(*file);
    return c.find(course::kSlotRunway) ? course::Runway::parse(c.section(*file, course::kSlotRunway)).grid.size() : 0;
}

} // namespace

TEST(disc_every_event_can_be_raced) {
    bool any = false;
    for (const auto& d : test::discs()) {
        if (d->info().game != Game::GT4) continue;
        const sim::Program program = sim::Program::load(*d);
        if (!program.known()) continue;
        any = true;
        const db::SpecDb::Reader read = reader(*d);
        db::SpecDb sdb = sim::ai::open_specdb(*d);
        const db::RaceEvents events(sdb, read);
        const db::Table* allow = sdb.table("ALLOW_ENTRY");
        const db::Labels* names = sdb.labels("GENERIC_CAR");
        std::map<std::string, size_t> places;
        size_t races = 0, pools = 0, cars = 0, lists = 0, unknown = 0, timed = 0, bad = 0;
        auto problem = [&](const std::string& event, const std::string& what) {
            if (++bad <= 12) std::printf("  %s: %s\n", event.c_str(), what.c_str());
        };
        for (const std::string& label : events.labels()) {
            const std::optional<db::RaceEvent> e = events.event(label);
            if (!e) {
                problem(label, "no row");
                continue;
            }
            // (a championship's own row, "..00", stands for its races)
            const bool championship = label.size() > 2 && label.compare(label.size() - 2, 2, "00") == 0 && events.event(label.substr(0, label.size() - 2) + "01");
            ++races;
            auto [at, fresh] = places.try_emplace(e->course, 0);
            if (fresh) at->second = grid_places(read, e->course);
            const std::vector<db::Opponent> pool = events.pool(*e);
            // (the free run's and the photo drive's rows have neither a course nor opponents: the player's choice)
            if (!championship && at->second == 0 && !(e->course.empty() && pool.empty())) problem(label, "no course " + e->course);
            if (!championship && at->second && size_t(e->grid) > at->second) problem(label, std::to_string(e->grid) + " cars for " + std::to_string(at->second) + " places at " + e->course);
            pools += !pool.empty();
            for (const db::Opponent& o : pool) {
                sim::Equipment eq;
                ++cars;
                if (!sim::ai::opponent_equipment(sdb, program, o, eq)) problem(label, "opponent " + o.enemy + " (" + o.car + ") cannot be built");
            }
            menu::RaceRequest q;
            q.race = label, q.car = "ka_01";
            if (!pool.empty() && sim::ai::grid_for(events, q, 7).size() != size_t(std::max(1, e->grid))) problem(label, "a grid of " + std::to_string(sim::ai::grid_for(events, q, 7).size()) + " cars, not " + std::to_string(e->grid));
            // Its gold, silver and bronze times (the licenses', missions'): each more than the one before.
            if (const auto& t = e->target_ms; t[0] && t[1] && t[2]) {
                ++timed;
                if (t[0] > t[1] || t[1] > t[2]) problem(label, "times " + std::to_string(t[0]) + " / " + std::to_string(t[1]) + " / " + std::to_string(t[2]));
            }
            // Its entry list: cars the disc has.
            if (e->bytes.size() < 0x10) continue;
            const auto word = [](ByteSpan b, size_t o) { return u32(b[o]) | u32(b[o + 1]) << 8 | u32(b[o + 2]) << 16 | u32(b[o + 3]) << 24; };
            const u32 list = word(e->bytes, 8);
            if (list == 0xFFFFFFFFu) continue;
            ++lists;
            const ByteSpan row = allow ? allow->row(list) : ByteSpan{};
            size_t allowed = 0;
            for (size_t o = 0; o + 8 <= row.size() && o < 60 * 8; o += 8) {
                if (word(row, o) == 0xFFFFFFFFu) continue;
                (names && names->label(word(row, o)) ? allowed : unknown) += 1; // (a car the disc no longer has lets nobody in)
            }
            if (!allowed) problem(label, "no car in its entry list");
        }
        std::printf("  %s: %zu events, %zu with opponents (%zu cars), %zu entry lists (%zu places for cars not on the disc), %zu with gold, silver and bronze times, %zu problems\n", d->info().serial.c_str(), races, pools, cars, lists, unknown, timed, bad);
        CHECK(races > 600 && pools > 500 && bad == 0);
    }
    if (!any) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}
