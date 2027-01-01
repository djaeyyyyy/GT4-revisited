// The course for Lua HUD mods (race/course_sheet.h) on every course of a disc: its distances are the simulation's own, and
// a player's car in the pit lane is taken over and given back where it says.

#include "test_framework.h"

#include "gt4r/disc/disc.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/race/course_sheet.h"
#include "gt4r/race/sections.h"
#include "gt4r/race/start_rule.h"
#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/ai/pit_flow.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/program.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

using namespace gt4r;

namespace {

float apart(float a, float b, float length) {
    const float d = std::fabs(a - b);
    return std::min(d, length - d);
}

// A pad's car through the pit lane at 30 m/s, half a metre a step: where the program's pit pass takes it over and lets it go.
void drive_pits(const sim::ai::PitFlow& flow, const sim::ai::CourseLines& lines, float length, float& entry, float& exit) {
    sim::ai::PitLine line;
    for (const auto& p : lines.line(sim::ai::CourseLines::kPitStop)) line.dist.push_back(gt3r::ee::F(p.dist)), line.heading.push_back(gt3r::ee::F(p.heading));
    sim::ai::PitCar car;
    car.box = 5;
    sim::ai::PitInputs in;
    in.lap = gt3r::ee::F(length), in.speed = gt3r::ee::F(30.f), in.lines = true;
    entry = exit = -1;
    float before = line.dist[1].host() - 20;
    for (float s = before; s < line.dist[1].host() + length * .9f && exit < 0; s += .5f) {
        car.flags |= 0x10; // (on the pit lane's road)
        in.d_prev = gt3r::ee::F(std::fmod(before, length)), in.d = gt3r::ee::F(std::fmod(s, length));
        before = s;
        std::vector<sim::ai::PitAction> acts;
        flow.pass(car, in, line, acts, [] { return u16(4); });
        for (const auto& a : acts) {
            if (a.kind == sim::ai::PitAction::Enter && entry < 0) entry = in.d.host(), in.kind = 2;
            if (a.kind == sim::ai::PitAction::Leave) in.kind = 4;
            if (a.kind == sim::ai::PitAction::Return) exit = in.d.host(), in.kind = 0;
        }
    }
}

} // namespace

TEST(course_sheets_of_the_disc) {
    Disc* disc = test::gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const sim::Program program = sim::Program::load(*disc);
    const sim::ai::Tables tables = sim::ai::Tables::load(program);
    const sim::ai::PitFlow flow(program);
    db::SpecDb sdb = sim::ai::open_specdb(*disc);
    int courses = 0, pits = 0, open = 0;
    for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
        if (e.path.compare(0, 4, "crs/") != 0) continue;
        const Bytes data = disc->volume().read(e);
        if (!course::CourseFile::looks_like_course(data)) continue;
        const course::CourseFile file = course::CourseFile::parse(data);
        const ByteSpan section = file.section(data, course::kSlotRunway);
        if (!course::Runway::is_runway(section)) continue;
        const course::Runway road = course::Runway::parse(section);
        const std::string name = e.path.substr(4);
        const race::CourseStart start = race::course_start(sdb, name);
        const sim::RoadGround ground(road);
        const auto ad = sim::ai::Field::read(*disc, name);
        const sim::ai::CourseLines lines = ad ? sim::ai::CourseLines(*ad, ground, tables) : sim::ai::CourseLines();
        race::CourseSheetRace race;
        race.way = start.way;
        race.sectors = race::road_list(section, 0);
        race.lines = &lines, race.pits = start.pits;
        const auto t0 = std::chrono::steady_clock::now();
        const auto s = race::course_sheet(ground, race);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (start.way == 2) {
            CHECK(!s);
            continue;
        }
        CHECK(s != nullptr);
        if (!s) continue;
        ++courses, open += !s->loop;
        // Each point of the line is where the simulation says a car there is.
        int off = 0;
        float worst = 0;
        for (size_t i = 0; i < s->line.size(); ++i) {
            const auto& p = s->line[i];
            const gt3r::ee::F at[3] = {gt3r::ee::F(p.x), gt3r::ee::F(p.y), gt3r::ee::F(p.z)};
            off += apart(ground.course_distance(at, -1).host(), s->line_start + float(i) * s->line_step, road.length) > 5;
            if (i) worst = std::max(worst, std::hypot(p.x - s->line[i - 1].x, p.z - s->line[i - 1].z) / s->line_step);
            CHECK(p.width > 0);
        }
        float entry = -1, exit = -1;
        if (s->pit_entry >= 0) {
            ++pits;
            drive_pits(flow, lines, road.length, entry, exit);
            CHECK(entry >= 0 && exit >= 0);
            CHECK(apart(entry, s->pit_entry, road.length) <= .6f && apart(exit, s->pit_exit, road.length) <= .6f);
        }
        CHECK((s->pit_entry >= 0) == (start.pits && lines.has(sim::ai::CourseLines::kPitStop)));
        std::printf("  %-22s loop %d %.0f m, %zu sectors, pit %.0f to %.0f (driven %.0f to %.0f), %zu points %.1f ms, %d at another distance, widest gap %.2f\n",
                    name.c_str(), s->loop, double(road.length), s->sectors.size() + 1, double(s->pit_entry), double(s->pit_exit), double(entry), double(exit),
                    s->line.size(), ms, off, double(worst));
        CHECK(!s->line.empty() && size_t(off) * 50 <= s->line.size());
    }
    std::printf("  %d courses, %d with a pit lane, %d open\n", courses, pits, open);
    CHECK(courses > 60 && pits > 40 && open > 0);
}
