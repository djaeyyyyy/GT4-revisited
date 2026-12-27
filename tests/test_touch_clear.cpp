// On-screen controls and the race display. No game data.

#include "test_framework.h"

#include "gt4r/app/touch_clear.h"
#include "gt4r/app/touch_top.h"

#include "base/config.h"

using gt4r::clear_sideways;
using gt4r::TouchTop;

TEST(touch_course_logo_clears_pedal_labels) {
    const SDL_FRect logo{635, 300, 130, 31};
    const SDL_FRect gas{724, 214, 62, 132}, brake{650, 209, 62, 132};
    CHECK(gt4r::clear_pedal_labels(logo, {gas}) == 5);
    CHECK(gt4r::clear_pedal_labels(logo, {gas, brake}) == 10);
    // Pedals elsewhere on the screen and a round button under the logo leave it where it is.
    CHECK(gt4r::clear_pedal_labels(logo, {{22, 214, 62, 132}, {724, 168, 62, 132}, {667, 299, 36, 36}}) == 0);
}

// A box moved left to a control's edge can still touch it by a rounding hair (1744.00598 + 300 - 293.999878 + 4 comes to a hair
// past 1754.00598): the move is the same again, and the passes end there.
TEST(touch_clear_ends_at_a_rounding_hair) {
    const SDL_FRect box{1744.00598f, 900, 300, 120};
    const std::vector<SDL_FRect> controls{{1754.00598f, 880, 200, 200}};
    const float s = clear_sideways(box, controls, -1);
    CHECK(s > 293.99f && s < 294.01f);
}

// Two controls in a row: the box moves past both; one under the box's bottom does not move it.
TEST(touch_clear_moves_past_each_control) {
    const SDL_FRect box{1000, 900, 300, 120};
    const std::vector<SDL_FRect> row{{1200, 880, 200, 200}, {950, 880, 200, 200}};
    CHECK(clear_sideways(box, row, -1) == 1300 + 4 - 950);
    CHECK(clear_sideways(box, row, 1) == 1400 + 4 - 1000);
    const std::vector<SDL_FRect> under{{1100, 1000, 200, 200}};
    CHECK(clear_sideways(box, under, -1) == 0);
}

// The B-spec movie is centred on the picture. Its numbered buttons end at
// y=59 and the lap clock below spans at most 108 units in the layouts here.
TEST(touch_bspec_commands_and_clock) {
    using gt3r::PadButton;
    struct Button {
        const char* key;
        PadButton pad;
    };
    const Button buttons[] = {{"menu.l1", PadButton::L1}, {"menu.select", PadButton::Select},
                              {"menu.start", PadButton::Start}, {"menu.r1", PadButton::R1}};
    for (const float width : {360.f, 408.f, 480.f, 640.f, 780.f}) {
        for (const float size : {0.6f, 1.0f, 1.6f}) {
            for (bool left : {false, true}) {
                gt3r::TouchConfig cfg;
                cfg.size = size;
                cfg.left_handed = left;
                gt3r::TouchControls t;
                t.set_game_area(width, 360);
                t.set_screen(0, 0, width, 360);
                t.set_layout(gt3r::TouchLayout::Menu);
                t.note_touch();
                const auto top = TouchTop::pace(t.screen(), size);
                t.configure(gt4r::place_touch_top(cfg, top));
                t.update(1.0 / 60, 0);
                for (const auto& b : buttons) {
                    const auto r = t.group_bounds(b.key);
                    CHECK(r.w > 0 && r.h > 0 && r.x >= 0 && r.x + r.w <= width);
                    CHECK(r.y >= 59 && (r.y >= 85 || r.x + r.w <= width / 2 - 54 || r.x >= width / 2 + 54));
                    CHECK(t.finger_down(1, r.x + r.w / 2, r.y + r.h / 2, 1.0f));
                    t.update(1.0 / 60, 0);
                    CHECK(t.pad().down(b.pad));
                    t.finger_up(1);
                    t.update(1.0 / 60, 0);
                    CHECK(!t.pad().down(b.pad));
                }
                // On pause the shortcut can sit just above the menu, even
                // with the largest controls on a square display.
                t.configure(gt4r::place_touch_top(cfg, TouchTop::pace(t.screen(), size, true)));
                t.update(1.0 / 60, 0);
                for (const auto& b : buttons) {
                    const auto r = t.group_bounds(b.key);
                    CHECK(r.y >= 59 && (r.y + r.h <= 92 || r.x + r.w <= width / 2 - 42 || r.x >= width / 2 + 42));
                }
                // Switching to the monitor keeps its original size when there is
                // room in the margins, otherwise the top row clears the header.
                const float w = std::min(480.f, width), h = 0.75f * w;
                const SDL_FRect picture{(width - w) / 2, (360 - h) / 2, w, h};
                t.configure(gt4r::place_touch_top(cfg, TouchTop::monitor(width, size)));
                t.update(1.0 / 60, 0);
                std::vector<SDL_FRect> controls;
                for (auto r : t.control_bounds()) controls.push_back({r.x, r.y, r.w, r.h});
                CHECK(!controls.empty());
                const float k = gt4r::monitor_scale(picture, controls);
                CHECK(k >= 0.88f && k <= 1);
                if (width >= 640) CHECK(k == 1);
                for (const auto& b : buttons) {
                    const auto r = t.group_bounds(b.key);
                    CHECK(r.x + r.w <= picture.x || r.x >= picture.x + picture.w || r.y + r.h <= picture.y + h - h * k * (23.f / 24));
                }
            }
        }
    }
}

TEST(touch_top_keeps_player_settings) {
    auto ini = gt3r::IniDocument::parse("[touch]\nmenu.l1 = hidden\nmenu.start = right 32 top 90 size 1.5\n");
    auto player = gt3r::TouchConfig::load(ini);
    CHECK(player.hidden("menu.l1") && player.placement("menu.start").moved());
    for (const auto top : {TouchTop{}, TouchTop::race(), TouchTop::pace({0, 0, 640, 360}, 1)}) {
        auto display = gt4r::place_touch_top(player, top);
        CHECK(display.hidden("menu.l1"));
        CHECK(display.placement("menu.start") == player.placement("menu.start"));
        CHECK(display.placement("menu.select").moved());
        if (top == TouchTop::race()) CHECK(display.placement("menu.select").x == -22);
    }
    player.opacity = 0.3f;
    player.save(ini);
    CHECK(!ini.get("touch", "menu.select") && !ini.get("touch", "menu.r1"));
    CHECK(gt3r::TouchConfig::load(ini).placements == player.placements);
    CHECK(gt4r::monitor_scale({0, 0, 480, 360}, {}) == 1);

    // A resize alone leaves the button in the row. A letterbox moves the
    // screen's top above the game, while the panel stays on the picture.
    gt3r::TouchConfig resized;
    resized.set_placement("menu.start", gt3r::TouchPlacement::parse("size 1.5"));
    gt3r::TouchControls t;
    t.set_screen(0, -60, 640, 420);
    t.set_layout(gt3r::TouchLayout::Menu);
    t.configure(gt4r::place_touch_top(resized, TouchTop::pace(t.screen(), 1)));
    const auto start = t.group_bounds("menu.start"), r1 = t.group_bounds("menu.r1");
    CHECK(start.w == 60 && start.h == 30 && start.y >= 59 && start.x >= 320 + 54);
    CHECK(r1.x >= start.x + start.w + 4);
    CHECK(!resized.placement("menu.start").moved());
}
