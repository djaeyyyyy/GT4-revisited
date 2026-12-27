#pragma once

#include "input/touch_controls.h"

#include <algorithm>

namespace gt4r {

// L1, Select, Start and R1. Menus have a pair at each side. Races have one
// row at the top, between the position and the lap times.
struct TouchTop {
    bool sides = true;
    float gap = 0;  // space on each side of the centre
    float drop = 0; // below the normal top margin
    bool operator==(const TouchTop&) const = default;

    static TouchTop race() { return {false}; }

    // The monitor is 480 units wide. Use the side margins if the buttons
    // fit. Otherwise one row leaves more room for the table.
    static TouchTop monitor(float width, float size) {
        return width >= 480 + 2 * (14 + 40 * size) ? TouchTop{} : race();
    }

    static TouchTop pace(gt3r::TouchRect screen, float size, bool paused = false) {
        // The pace panel ends at y=59, the clock below it at y=85. The top
        // margin is at least 14 from the screen edge, including any bars.
        // Split the row around the clock if there is room beside the map.
        // During a pause, keep the middle free for the Photo mode shortcut.
        const float room = screen.w / 2 - 86 * size;
        if (!paused && room < 90 + 54) return {false, 0, 76 - screen.y};
        return {false, std::clamp(room, 0.f, 54.f), 50 - screen.y};
    }
};

// Apply GT4's defaults to a display copy. Adjusting the opacity or resizing a
// button in the editor leaves its position free to follow the current screen.
inline gt3r::TouchConfig place_touch_top(gt3r::TouchConfig cfg, TouchTop top) {
    using Placement = gt3r::TouchPlacement;
    using X = Placement::AnchorX;
    const float s = cfg.size;
    auto pair = [&](const char* inner, const char* shoulder, int side) {
        Placement a = cfg.placement(inner), b = cfg.placement(shoulder);
        // Each button is 40 by 20 before the player's size adjustments.
        if (!a.moved()) {
            a.ay = Placement::AnchorY::Top;
            a.ax = top.sides ? (side < 0 ? X::Left : X::Right) : X::Centre;
            a.x = top.sides ? 20 * a.scale * s : side * (top.gap + (2 + 20 * a.scale) * s);
            a.y = top.sides ? (20 * b.scale + 6 + 10 * a.scale) * s : top.drop + 10 * a.scale * s;
            cfg.set_placement(inner, a);
        }
        if (!top.sides && !b.moved()) {
            b.ax = X::Centre;
            b.ay = Placement::AnchorY::Top;
            b.x = side * (top.gap + (6 + 40 * a.scale + 20 * b.scale) * s);
            b.y = top.drop + 10 * b.scale * s;
            cfg.set_placement(shoulder, b);
        }
    };
    pair("menu.select", "menu.l1", -1);
    pair("menu.start", "menu.r1", 1);
    return cfg;
}

} // namespace gt4r
