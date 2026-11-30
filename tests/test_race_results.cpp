// The license test's trophy motion (race/license_trophy.h), the tire diagram's colors (race_display.h tire_color) and
// the road sections' own start places, with the movie's external pictures.
#include "test_framework.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway_gtrw.h"
#include "gt4r/race/license_rules.h"
#include "gt4r/race/license_trophy.h"
#include "gt4r/race/race_display.h"
#include "gt4r/race/sections.h"
#include "gt4r/race/strobe.h"

#include <cmath>

using namespace gt4r;

TEST(license_trophy_motion) {
    race::LicenseTrophy t;
    t.start(race::LicenseTrophy::kind_for(0)); // gold
    CHECK(t.place[2].value == -0.5f && t.turn[1].value == -22.5f && t.place[2].gain == 0.35f);
    for (int i = 0; i < 60 * 30; ++i) t.step(1.0f / 60);
    CHECK(std::fabs(t.place[2].value + 2.5f) < 0.02f); // come away from the camera to -2.5
    CHECK(std::fabs(t.spin[1].value - 60) < 0.5f && std::fabs(t.fade.value - 1) < 0.01f);
    t.start(race::LicenseTrophy::kind_for(1)); // silver: spun fast, turned half round
    CHECK(t.turn[1].value == 180 && t.spin[1].value == 1000);
    t.start(race::LicenseTrophy::kind_for(2)); // bronze
    CHECK(t.turn[1].value == 270 && t.turn[0].value == -180);
    CHECK(race::LicenseTrophy::kind_for(3) == 0); // a failed test: none
    CHECK(race::LicenseTrophy::material_for(1, 3) == 0 && race::LicenseTrophy::material_for(3, 3) == 1 && race::LicenseTrophy::material_for(4, 3) == 2);
    CHECK(race::LicenseTrophy::material_for(4, 1) == 0); // (a model with one material set)
}

TEST(tire_diagram_colors) {
    CHECK(race::tire_color(-0x80) == 0);                // no wear counted: black
    CHECK(race::tire_color(-0x3F) == (0xFCu << 16));    // blue
    CHECK(race::tire_color(0) == (0xFCu << 8));         // green
    CHECK(race::tire_color(0x10) == ((0x80u) | (0xFCu << 8))); // green turning yellow
    CHECK(race::tire_color(0x40) == (0xFCu | (0x7Eu << 8)));   // red side (g = 2 x 63)
    CHECK((race::tire_color(0x7F) & 0xFFFF) == 0xFC);          // red
}

TEST(license_section_places_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        const gt3r::Volume::Entry* e = disc->volume().find("crs/deepforest");
        CHECK(e != nullptr);
        if (!e) continue;
        const Bytes data = disc->volume().read(*e);
        const course::CourseFile f = course::CourseFile::parse(data);
        const ByteSpan road = f.section(data, course::kSlotRunway);
        const std::vector<race::RoadSection> sections = race::road_sections(road);
        CHECK(sections.size() >= 3);
        if (sections.size() < 3) continue;
        // B-3's section: its start 3522.7 m, its goal 659.3 m, its own grid place.
        const race::RoadSection& s = sections[2];
        CHECK(std::fabs(s.start - 3522.72f) < 0.1f && std::fabs(s.goal - 659.31f) < 0.1f && s.grid.size() == 1);
        if (s.grid.empty()) continue;
        CHECK(std::fabs(s.grid[0].pos.x + 8.891f) < 0.01f && std::fabs(s.grid[0].pos.y - 7.280f) < 0.01f && std::fabs(s.grid[0].pos.z + 256.900f) < 0.01f);
        CHECK(std::fabs(s.grid[0].heading + 1.5626f) < 0.001f);
    }
}

TEST(strobe_external_pictures_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        const gt3r::Volume::Entry* e = disc->volume().find("menu/US/result_license.strb");
        CHECK(e != nullptr);
        if (!e) continue;
        const Bytes file = disc->volume().read(*e);
        const race::StrobeMovie m = race::StrobeMovie::parse(file);
        CHECK(m.externals.size() == 2);
        if (m.externals.size() < 2) continue;
        // The live picture (300 x 225 about its origin) and the trophy's panel.
        CHECK(m.externals[0].name == "screen" && std::fabs(m.externals[0].x1 - 150) < 0.1f && std::fabs(m.externals[0].y1 - 112.5f) < 0.1f);
        CHECK(m.externals[1].name == "TropyPanel");
    }
}

// The license results page's places: the menus' language, the disc's, the US one, each once; Prologue's own last, on its disc only.
TEST(license_results_paths) {
    using Paths = std::vector<std::string>;
    CHECK((race::license_results_paths("", "JP", false) == Paths{"menu/JP/result_license.strb", "menu/US/result_license.strb"}));
    CHECK((race::license_results_paths("FR", "GB", false) ==
           Paths{"menu/FR/result_license.strb", "menu/GB/result_license.strb", "menu/US/result_license.strb"}));
    CHECK((race::license_results_paths("US", "US", false) == Paths{"menu/US/result_license.strb"}));
    CHECK(race::license_results_paths("", "JP", true).back() == "menu/result_license.strb");
}

// Every Gran Turismo 4 disc finds its own language's page (the Japanese disc's in menu/JP/, which has no menu/US/), the page
// with the live picture and the trophy's panel, never Prologue's menu/result_license.strb that every disc also carries.
TEST(license_results_page_per_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        if (disc->info().game == Game::Prologue) continue;
        std::string found;
        for (const std::string& p : race::license_results_paths("", disc->info().language, false))
            if (disc->volume().find(p)) {
                found = p;
                break;
            }
        std::printf("  %s: %s\n", disc->info().serial.c_str(), found.c_str());
        CHECK(found == "menu/" + disc->info().language + "/result_license.strb");
        if (found.empty()) continue;
        const race::StrobeMovie m = race::StrobeMovie::parse(disc->volume().read(*disc->volume().find(found)));
        CHECK(m.externals.size() == 2 && m.externals[0].name == "screen" && m.externals[1].name == "TropyPanel");
    }
}

// A shape group's paths filled together, a path inside another a hole: the license page's FAIL, whose A is an outline
// and its counter (the triangle). Its filled area is the outline's less the counter's; every group's triangles cover
// its paths' area by the even-odd rule.
TEST(strobe_shape_holes_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        const gt3r::Volume::Entry* e = disc->volume().find("menu/US/result_license.strb");
        if (!e) continue;
        const race::StrobeMovie m = race::StrobeMovie::parse(disc->volume().read(*e));
        CHECK(!m.shapes.empty() && m.shapes[0].groups.size() == 4);
        if (m.shapes.empty() || m.shapes[0].groups.size() < 4) continue;
        auto area = [](const std::vector<race::StrobeMovie::Point>& t) {
            float a = 0;
            for (size_t i = 0; i + 2 < t.size(); i += 3)
                a += std::fabs((t[i + 1].x - t[i].x) * (t[i + 2].y - t[i].y) - (t[i + 2].x - t[i].x) * (t[i + 1].y - t[i].y)) / 2;
            return a;
        };
        const race::StrobeMovie::Shape::Group& a_letter = m.shapes[0].groups[3];
        std::printf("  FAIL's A: %.1f of %.1f\n", area(a_letter.triangles), 1213.0f - 122.7f);
        CHECK(std::fabs(area(a_letter.triangles) - (1213.0f - 122.7f)) < 2.0f);
        // Its counter's middle is not filled.
        bool counter_filled = false;
        const race::StrobeMovie::Point mid{-13.0f, 0.0f};
        for (size_t i = 0; i + 2 < a_letter.triangles.size(); i += 3) {
            const auto& t = a_letter.triangles;
            const auto side = [&](const race::StrobeMovie::Point& p, const race::StrobeMovie::Point& q) { return (q.x - p.x) * (mid.y - p.y) - (q.y - p.y) * (mid.x - p.x); };
            const float d1 = side(t[i], t[i + 1]), d2 = side(t[i + 1], t[i + 2]), d3 = side(t[i + 2], t[i]);
            if ((d1 > 0 && d2 > 0 && d3 > 0) || (d1 < 0 && d2 < 0 && d3 < 0)) counter_filled = true;
        }
        CHECK(!counter_filled);
    }
}

// Every course's sections: the count at +0x0A is the number of 16-byte places between the pointers +0x18 and +0x1C, and
// a section's first place lies along the course where the section starts (a car's length or so either way of it).
TEST(road_section_places_every_course_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        size_t courses = 0, sections = 0, with_place = 0, count_agrees = 0, near_start = 0;
        for (const std::string& name : disc->volume().list_dir("crs")) {
            const gt3r::Volume::Entry* e = disc->volume().find("crs/" + name);
            if (!e) continue;
            const Bytes data = disc->volume().read(*e);
            if (!course::CourseFile::looks_like_course(data)) continue;
            const course::CourseFile f = course::CourseFile::parse(data);
            const ByteSpan road = f.section(data, course::kSlotRunway);
            if (road.size() < 0xA0 || !gt3r::has_magic(road, "RNW4")) continue;
            ++courses;
            const std::optional<course::Runway> parsed = course::course_road(f, data);
            const std::vector<race::RoadSection> list = race::road_sections(road);
            const u32 at = rd32(road, 0x9C);
            for (size_t i = 0; i < list.size(); ++i) {
                ++sections;
                const size_t rec = at + 0x20 * i;
                if (list[i].grid.empty()) continue;
                ++with_place;
                const u32 gap = rd32(road, rec + 0x1C) - rd32(road, rec + 0x18);
                if (gap == 16 * list[i].grid.size()) ++count_agrees;
                else std::printf("  %s section %zu: %zu places, %u bytes\n", name.c_str(), i, list[i].grid.size(), gap);
                if (!parsed) continue;
                // The nearest checkpoint to the place, against the section's start.
                float best = 1e9f, v = 0;
                for (const course::Runway::Checkpoint& c : parsed->checkpoints) {
                    const float d = std::hypot(c.middle.x - list[i].grid[0].pos.x, c.middle.z - list[i].grid[0].pos.z);
                    if (d < best) best = d, v = c.v;
                }
                float off = std::fabs(v - list[i].start);
                if (parsed->length > 0) off = std::min(off, std::fabs(parsed->length - off));
                if (off < 60) ++near_start;
                else std::printf("  %s section %zu: start %.1f, its place by %.1f\n", name.c_str(), i, double(list[i].start), double(v));
            }
        }
        std::printf("  %zu courses, %zu sections, %zu with places: the count agrees on %zu, near the start on %zu\n", courses, sections, with_place, count_agrees, near_start);
        CHECK(with_place > 0 && count_agrees == with_place);
    }
}
