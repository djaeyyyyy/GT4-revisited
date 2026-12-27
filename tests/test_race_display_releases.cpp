// The race display's tables in each release's program (race/race_display.h): Japan's single race has rows for the A-spec
// points' two lines, at the places the other releases' program puts them.

#include "test_framework.h"

#include "disc/core_image.h"
#include "gt4r/race/race_display.h"

using namespace gt4r;

TEST(disc_race_display_points_rows) {
    int checked = 0;
    for (const std::unique_ptr<Disc>& d : test::discs()) {
        if (d->info().game != Game::GT4 || test::online_test(*d)) continue;
        const gt3r::CoreImage core = gt3r::CoreImage::decode(d->read_program());
        const race::DisplayLayout l = race::read_single_race_layout(core.program, core.load_address);
        CHECK(l.valid());
        const race::DisplayPlace* title = l.find(race::element::kPointsTitle);
        const race::DisplayPlace* line = l.find(race::element::kPointsLine);
        std::printf("  %s: %zu rows, the points' rows %s\n", d->info().product.c_str(), l.places.size(), title && line ? "there" : "none");
        if (d->info().region == "jp" || d->info().region == "tw") CHECK(title && line && title->x == 320 && title->y == 264 && line->x == 320 && line->y == 304);
        else CHECK(!title && !line);
        ++checked;
    }
    if (!checked) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
}

// The online public test's display (SCUS-97436): its tables where its routines load them, its members named as v1.01's.
TEST(disc_race_display_online_test) {
    int checked = 0;
    for (const std::unique_ptr<Disc>& d : test::discs()) {
        if (!test::online_test(*d)) continue;
        ++checked;
        const gt3r::CoreImage core = gt3r::CoreImage::decode(d->read_program());
        const race::DisplayLayout single = race::read_single_race_layout(core.program, core.load_address);
        CHECK(single.valid());
        const race::DisplayPlace* position = single.find(race::element::kPosition);
        CHECK(position && position->x == 56 && position->y == 86);
        const race::DisplayPlace* best = single.find(race::element::kBestTime);
        CHECK(best && best->x == 550 && best->y == 58);
        CHECK(single.find(race::element::kReplaySign) && single.find(race::element::kMessage));
        CHECK(race::read_total_race_layout(core.program, core.load_address).valid());
        CHECK(race::read_mode1_layout(core.program, core.load_address).valid());
        CHECK(race::read_split_layout(core.program, core.load_address, false).valid() && race::read_split_layout(core.program, core.load_address, true).valid());
        const std::vector<race::DialFace> rev = race::read_rev_faces(core.program, core.load_address);
        const std::vector<race::DialFace> kmh = race::read_speed_faces(core.program, core.load_address, false);
        const std::vector<race::DialFace> mph = race::read_speed_faces(core.program, core.load_address, true);
        CHECK(!rev.empty() && !kmh.empty() && !mph.empty());
        std::printf("  %zu places; faces: %zu rev, %zu km/h, %zu mph\n", single.places.size(), rev.size(), kmh.size(), mph.size());
    }
    if (!checked) SKIP("needs the online public test's disc (GT4R_DISC)");
}
