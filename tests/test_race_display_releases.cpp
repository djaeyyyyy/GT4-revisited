// The race display's tables in each release's program (race/race_display.h): Japan's single race has rows for the A-spec
// points' two lines, at the places the other releases' program puts them. And the names the display looks for in it.

#include "test_framework.h"

#include "disc/core_image.h"
#include "gt4r/menu/text_layout.h"
#include "gt4r/race/race_display.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

using namespace gt4r;

namespace {

// `text` with its ending zero laid into `program` at `at`.
void lay(Bytes& program, size_t at, std::string_view text) {
    std::copy(text.begin(), text.end(), program.begin() + std::ptrdiff_t(at));
    program[at + text.size()] = 0;
}

// The offset of the first `name` in the program, every offset tried in turn; the program's size when it has none.
size_t plain_find(ByteSpan program, std::string_view name) {
    return size_t(std::search(program.begin(), program.end(), name.begin(), name.end(), [](u8 a, char b) { return a == u8(b); }) - program.begin());
}

} // namespace

// A license test's best time's word: "JP/best" only where the program has that very name, zeros on both its sides.
TEST(race_display_license_best_word) {
    CHECK(race::license_best_word({}) == "JP/best_time");
    Bytes p(256, 0);
    CHECK(race::license_best_word(p) == "JP/best_time");
    lay(p, 16, "JP/best_time");
    lay(p, 40, "image/JP/best"); // (another name's end)
    CHECK(race::license_best_word(p) == "JP/best_time");
    lay(p, 96, "JP/best");
    CHECK(race::license_best_word(p) == "JP/best");
    // The program's last bytes, and its first (no zero before it).
    Bytes end(64, 0xFF);
    end[55] = 0;
    lay(end, 56, "JP/best");
    CHECK(race::license_best_word(end) == "JP/best");
    CHECK(race::license_best_word(ByteSpan(end).first(63)) == "JP/best_time");
    CHECK(race::license_best_word(ByteSpan(end).subspan(56)) == "JP/best_time");
}

// The shape buttons' colors: the four words before the first "Gaiji" on a multiple of 8 whose words are colors.
TEST(race_display_button_colors) {
    Bytes p(256, 0);
    CHECK(!menu::find_button_colors(p));
    CHECK(!menu::find_button_colors(ByteSpan(p).first(8)));
    const auto colors = [&](size_t at, u8 first) {
        for (size_t k = 0; k < 4; ++k)
            for (size_t c = 0; c < 3; ++c) p[at + k * 4 + c] = u8(first + k * 3 + c);
    };
    colors(4, 50), lay(p, 20, "Gaiji");  // (not on a multiple of 8)
    lay(p, 64, "Gaiji");                 // (no colors before it)
    colors(80, 90), lay(p, 96, "Gaijin"); // (a longer name)
    CHECK(!menu::find_button_colors(p));
    colors(232, 1), lay(p, 248, "Gaiji");
    const auto last = menu::find_button_colors(p);
    CHECK(last && (*last)[0].r == 1 && (*last)[1].g == 5 && (*last)[3].b == 12);
    colors(120, 20), lay(p, 136, "Gaiji");
    const auto first = menu::find_button_colors(p);
    CHECK(first && (*first)[0].r == 20 && (*first)[3].b == 31);
}

// Both in every release's program: what trying each offset in turn finds.
TEST(disc_race_display_program_names) {
    if (test::discs().empty()) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    for (const std::unique_ptr<Disc>& d : test::discs()) {
        const gt3r::CoreImage core = gt3r::CoreImage::decode(d->read_program());
        const ByteSpan p = core.program;
        const bool named = plain_find(p, std::string_view("\0JP/best", 9)) < p.size();
        CHECK(race::license_best_word(p) == (named ? "JP/best" : "JP/best_time"));
        std::optional<size_t> table;
        for (size_t from = 0; from < p.size() && !table;) {
            const size_t at = from + plain_find(p.subspan(from), std::string_view("Gaiji", 6));
            if (at < p.size() && at >= 16 && at % 8 == 0) {
                bool ok = true;
                for (size_t w = at - 16; w < at; w += 4) ok = ok && p[w + 3] == 0 && (p[w] | p[w + 1] | p[w + 2]) != 0;
                if (ok) table = at - 16;
            }
            from = at + 1;
        }
        const auto colors = menu::find_button_colors(p);
        CHECK(colors.has_value() == table.has_value());
        if (colors && table)
            for (size_t k = 0; k < 4; ++k) CHECK((*colors)[k].r == p[*table + k * 4] && (*colors)[k].g == p[*table + k * 4 + 1] && (*colors)[k].b == p[*table + k * 4 + 2]);
        std::printf("  %s: %s, button colors %s\n", d->info().product.c_str(), named ? "JP/best" : "JP/best_time", table ? "there" : "none");
    }
}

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
