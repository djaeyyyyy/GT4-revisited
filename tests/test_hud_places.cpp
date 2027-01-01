// GT4's race display: where its texts land on the frame (race::frame_place / text_start; docs/formats/race_display.md "Where a
// text lands").
#include "test_framework.h"

#include "base/ee_float.h"
#include "gt4r/race/race_display.h"

#include <cmath>

using namespace gt4r;

// The projection as the original's race holds it: VU0's vf24 .. vf27 read from a saved state of a Tsukuba race (03-race, the
// first corner) are 1/320 (0x3B4CCCCD) across, -1/240 (0xBB888889) down, translation (-1, 1): the one-view display's own
// matrix, nothing moved by an element. 1/320 a hair over, so a whole place often lands a hair under its pixel.
TEST(gt4_display_places_through_the_projection) {
    const race::DisplayFrame f = race::single_frame(0);
    // (the left edges of the original's texts in a GS dump of that race: the lap time "0'16.450" centered on 335, 87 wide: its
    // left 291.5 -> 291; the best lap's "-'--.---" on 550, 86 wide: 507 -> 506; the lap count "1/2" (80 %) on 135: 109.8 -> 109)
    CHECK(int(race::frame_place(f, 291.5f, 107).x) == 291);
    CHECK(int(race::frame_place(f, 507, 58).x) == 506);
    CHECK(int(race::frame_place(f, 109.8f, 74).x) == 109);
    CHECK(race::frame_place(f, 550, 58).x == 550.0f && race::frame_place(f, 335, 107).x == 335.0f && race::frame_place(f, 0, 0).x == 0.0f);
    // Lines: y x 448 / 480, whole lines down (the time's baseline 107 -> 99, the best's 58 -> 54, the place digit's middle 67 -> 62).
    CHECK(int(race::frame_place(f, 335, 107).y) == 99 && int(race::frame_place(f, 550, 58).y) == 54 && int(race::frame_place(f, 55, 67).y) == 62);
    int under = 0;
    for (int x = 0; x <= 640; ++x) {
        const float got = race::frame_place(f, float(x), 0).x;
        CHECK(got == float(x) || (got < float(x) && got > float(x) - 0.001f));
        under += got != float(x);
    }
    CHECK(under > 300 && under < 500); // (473 of the 641 with the EE's multiplier on the FPU steps)
}

// A line's start (0x44E1E0, 0x491220): centered (pen flags 15) the place's pixel less half the width, its line's top the
// place's line less half the line height; on the baseline (0) less the ascent. The original's place digit "6" (FC_26, 23
// wide) at (55, 67): its glyph at x 43.5, its line's top 45 (its glyph's top 46, as the GS dump has it); the lap time on its
// baseline 107 (hn_20R, ascent 15): top 84.
TEST(gt4_display_text_starts) {
    const race::DisplayFrame f = race::single_frame(0);
    const race::TextStart digit = race::text_start(f, 55, 67, 15, 23, 27, 35, 1);
    CHECK(digit.x == 43.5f && digit.top == 45);
    const race::TextStart time = race::text_start(f, 291.5f, 107, 0, 87, 15, 22, 1);
    CHECK(time.x == 291.0f && time.top == 84);
    const race::TextStart right = race::text_start(f, 507, 58, 2, 36, 15, 22, 1);
    CHECK(right.x == 470.0f && right.top == 39); // (the box 0 .. 506, the line at its right)
    // Wide: the canvas -106.667 .. 746.667 on the same 640 pixels; the frame back to the canvas.
    const race::DisplayFrame w = race::single_frame(320.0f / 3);
    CHECK(std::fabs(race::frame_to_canvas_x(w, race::frame_place(w, 320, 0).x) - 320) < 0.01f);
    CHECK(std::fabs(race::frame_to_canvas_x(w, 0) + 106.667f) < 0.01f && std::fabs(race::frame_to_canvas_x(w, 640) - 746.667f) < 0.01f);
    // A stacked half's: 640 x 224 for 240 of the canvas, the upper half's from -10.
    const race::DisplayFrame up = race::stacked_frame(0, 0);
    CHECK(std::fabs(race::frame_place(up, 0, -10).y) < 0.01f && std::fabs(race::frame_place(up, 0, 230).y - 224) < 0.01f);
    const race::DisplayFrame side = race::side_by_side_frame(320.0f / 3);
    CHECK(std::fabs(race::frame_place(side, 320, 0).x - 320) < 0.01f && std::fabs(race::frame_place(side, -320.0f / 3, 0).x) < 0.01f);
}

// The panel's lift (the display + 0x6C): in display mode 1 (B-spec) the panel, the steering picture and the status line are
// drawn 30 higher, the help strip's 42 less min(0.3 x 42, 12). ✔ The original's B-spec race at Autumn Ring Mini Reverse: the
// status line's baseline at about 372 of the canvas (400 less 30), the speed's plate above the strip.
TEST(gt4_display_panel_lift_in_bspec) {
    CHECK(race::panel_lift(true) == 30.0f);
    CHECK(race::panel_lift(false) == 0.0f);
}

TEST(bspec_monitor_follows_the_car_in_race_order) {
    CHECK(race::monitor_rows({}, 0).cars.empty());
    std::vector<size_t> order;
    for (size_t n = 1; n <= kMaxRaceCars; ++n) {
        order.insert(order.begin(), n - 1); // car zero starts last
        for (size_t at = 0; at < n; ++at) {
            const auto rows = race::monitor_rows(order, order[at]);
            CHECK(rows.total == n && rows.large() == (n > 6));
            CHECK(rows.cars.size() == std::min<size_t>(n, 6));
            CHECK(rows.first <= at && at < rows.first + rows.cars.size());
            CHECK(rows.cars.data() == order.data() + rows.first);
            if (at == 0) CHECK(rows.first == 0);
            if (at == n - 1) CHECK(rows.first + rows.cars.size() == n);
        }
    }
    // The player in 32nd, then up to seventh. Its neighbors move into the same rows on a pass.
    CHECK(race::monitor_rows(order, 0).first == 26);
    std::swap(order[6], order.back());
    const auto seventh = race::monitor_rows(order, 0);
    CHECK(seventh.first == 4 && seventh.cars[2] == 0);
    CHECK(seventh.cars.front() == 27 && seventh.cars.back() == 22);
    std::swap(order[5], order[6]);
    const auto sixth = race::monitor_rows(order, 0);
    CHECK(sixth.first == 3 && sixth.cars[2] == 0 && sixth.cars[3] == 26);
}

TEST(bspec_monitor_grid_letters) {
    CHECK(race::monitor_letter(0) == "A" && race::monitor_letter(5) == "F");
    CHECK(race::monitor_letter(6) == "G" && race::monitor_letter(25) == "Z");
    CHECK(race::monitor_letter(26) == "AA" && race::monitor_letter(31) == "AF");
    CHECK(race::monitor_letter(-1).empty() && race::monitor_letter(kMaxRaceCars).empty());
}

// The whole line as the race display draws it: GT4's own text layout (menu::layout_menu_text, one line, the pen's whole as the
// width) placed by race::text_start, as race_hud's draw_text does. ✔ Every glyph of the original's race display in a GS dump of
// the Tsukuba race (03-race, the first corner; frame pixels, lines of 448): the lap time "0'30.900" (RaceTimeDisplay: the element
// centers it on 335 by its width, then draws it from there), the best lap's dashes on 550, the lap count "1/2" (80 %) from 135
// less half its width, the place digit "6" (flags 15 on 55), the speed "  3" (GT4meter, flags 2 on 581).
#include "gt4r/menu/font.h"
#include "gt4r/menu/text_layout.h"
#include "vfs/vfs.h"

TEST(disc_gt4_display_texts_land_as_the_original) {
    Disc* gt4 = nullptr;
    for (const auto& disc : test::discs())
        if (disc->info().game == Game::GT4 && disc->info().region == "us" && !test::online_test(*disc)) gt4 = disc.get();
    if (!gt4) SKIP("set GT4R_DISC to the US Gran Turismo 4 disc (the dump's; Japan's fonts have other steps)");
    gt3r::Vfs vfs(&gt4->volume());
    const std::optional<Bytes> file = vfs.read("font/system.fnt");
    CHECK(file.has_value());
    if (!file) return;
    const gt3r::text::FontFile fonts = menu::read_fonts(*file);
    const std::map<std::string, menu::FontSpacing> spacing = menu::read_font_spacing(*file);
    const race::DisplayFrame frame = race::single_frame(0);
    struct Line {
        const char* font;
        float scale, x, y;
        int flags; // (pen flags; 0x100: the element aligns it by its width, then draws from its left)
        std::string text;
        std::vector<float> xs; // the glyphs' left edges
        int top;               // the first glyph's top line
    };
    const std::vector<Line> lines = {
        {"hn_20R", 1, 335, 107, 0x103, "0'30.900", {291, 305, 308, 321, 335, 340, 353, 366}, 88},
        {"hn_20R", 1, 550, 58, 0x103, "\x7F'\x7F\x7F.\x7F\x7F\x7F", {506, 519, 523, 536, 549, 555, 568, 581}, 49},
        {"hn_20R", 1, 550, 110, 0x103, "\x7F'\x7F\x7F.\x7F\x7F\x7F", {506, 519, 523, 536, 549, 555, 568, 581}, 97},
        {"FC_26", 0.8f, 135, 74, 0x103, "1/2", {109, 125.8125f, 141}, 48},
        {"FC_26", 1, 55, 67, 15, "6", {43.5f}, 46},
        {"GT4meter", 1, 581, 438, 2, "  3", {568}, 395},
    };
    for (const Line& l : lines) {
        const gt3r::text::LatinFont* f = nullptr;
        for (const auto& ff : fonts.fonts)
            if (ff.name == l.font) f = &ff;
        CHECK(f != nullptr);
        if (!f) continue;
        menu::TextStyle st;
        st.font = f, st.spacing = spacing.count(l.font) ? spacing.at(l.font) : menu::FontSpacing{};
        st.scale_x = st.scale_y = l.scale, st.one_line = true, st.valign = gt3r::text::VAlign::Top;
        const menu::TextLayout lay = menu::layout_menu_text(l.text, st, 0, 0);
        float x = l.x;
        int pen = l.flags & 15;
        if (l.flags & 0x100) x -= (l.flags & 3) == 3 ? lay.width * 0.5f : (l.flags & 3) == 2 ? lay.width : 0, pen &= 12;
        const race::TextStart at = race::text_start(frame, x, l.y, pen, lay.width, f->ascent, f->line_height, l.scale);
        CHECK(lay.glyphs.size() == l.xs.size());
        for (size_t k = 0; k < lay.glyphs.size() && k < l.xs.size(); ++k) CHECK(std::fabs(at.x + lay.glyphs[k].x - l.xs[k]) < 0.07f); // (the GS's 16ths)
        if (!lay.glyphs.empty()) CHECK(std::fabs(float(at.top) + lay.glyphs[0].y - float(l.top)) < 0.9f);
    }
}

// The odometer in the driver's views shows the car's odometer, not the race's distance (RaceDisplay::vf2 0x39E234): tenths of a
// mile of 160 m or of a kilometer of 100 m, whole ones shown, at most 999,999.
TEST(gt4_display_odometer_figure) {
    CHECK(race::odometer_figure(0, false) == 0 && race::odometer_figure(999, false) == 0 && race::odometer_figure(1'000, false) == 1);
    CHECK(race::odometer_figure(52'345'678, false) == 52'345 && race::odometer_figure(52'345'678, true) == 32'716);
    CHECK(race::odometer_figure(1'599, true) == 0 && race::odometer_figure(1'600, true) == 1);
    CHECK(race::odometer_figure(100'000'000, false) == 100'000 && race::odometer_figure(0xFFFFFFFFu, false) == 999'999);
}

TEST(gt4_display_wrong_way_detection_and_blinker) {
    // Wrong-way detection (0x3C0878, 0x3C0038): triggers over 5 km/h backwards with no contact; clears going forward or under 3 km/h.
    bool active = false;
    float prev = -1;
    const float lap = 1000.0f;
    // Initial sample primes prev without triggering.
    race::step_wrong_way(active, prev, 100.0f, lap, 10.0f, 0, false, false);
    CHECK(!active);
    // Moving forward keeps it off.
    race::step_wrong_way(active, prev, 105.0f, lap, 10.0f, 0, false, false);
    CHECK(!active);
    // Moving backwards under 5 km/h does not trigger.
    race::step_wrong_way(active, prev, 104.5f, lap, 1.0f, 0, false, false);
    CHECK(!active);
    // Moving backwards over 5 km/h during wall contact does not trigger.
    race::step_wrong_way(active, prev, 103.5f, lap, 2.0f, 1, false, false);
    CHECK(!active);
    // Moving backwards over 5 km/h cleanly triggers.
    race::step_wrong_way(active, prev, 102.0f, lap, 2.0f, 0, false, false);
    CHECK(active);
    // Hysteresis: stays on between 3 km/h and 5 km/h while still going backwards.
    race::step_wrong_way(active, prev, 101.5f, lap, 1.0f, 0, false, false);
    CHECK(active);
    // Wraps backwards across the start/finish line (1 -> 999 m) and stays on.
    prev = 1.0f;
    race::step_wrong_way(active, prev, 999.0f, lap, 2.0f, 0, false, false);
    CHECK(active);
    // Slowing below 3 km/h clears it.
    race::step_wrong_way(active, prev, 998.9f, lap, 0.5f, 0, false, false);
    CHECK(!active);
    // Trigger again, then moving forward clears it immediately.
    race::step_wrong_way(active, prev, 997.0f, lap, 3.0f, 0, false, false);
    CHECK(active);
    race::step_wrong_way(active, prev, 999.0f, lap, 3.0f, 0, false, false);
    CHECK(!active);

    // Blinker timing (RaceDisplay::vf28 0x39D81C): 0.2 s period, 0.3 duty (0.06 s lit), 0.05 s rise, 0.1 s fall.
    race::Blinker b = race::wrong_way_blinker();
    b.set(-1, false);
    b.step(0.05f); // lit for the full rise time -> reaches 1.0
    CHECK(b.level > 0.99f);
    b.step(0.05f); // now past 0.06 s duty -> falls toward 0
    CHECK(b.level < 0.7f);
    b.set(0, false); // stopped -> fades out cleanly
    b.step(0.1f);
    CHECK(b.level == 0.0f);
}
