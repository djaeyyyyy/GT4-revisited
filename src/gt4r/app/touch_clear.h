#pragma once

// Touch screens: how far a part of the race display moves sideways to keep clear of the on-screen controls.

#include <SDL3/SDL_rect.h>

#include <vector>

namespace gt4r {

// How far (UI units) the box `m` moves sideways (`dir` -1 left, 1 right) to keep 4 units from every control that covers it, as
// the shared engine's race display moves its blocks; a control that only comes up under the box's bottom (its top within 24
// units of it) may overlap it. 0 when none covers it. A move counts only when it takes the box further than before: a box moved
// to a control's edge can still touch it by a rounding hair, and moving it there again changes nothing, so the passes end.
inline float clear_sideways(const SDL_FRect& m, const std::vector<SDL_FRect>& controls, float dir) {
    constexpr float kGap = 4, kUnderlap = 24;
    float s = 0;
    for (bool moved = true; moved;) {
        moved = false;
        for (const SDL_FRect& c : controls) {
            if (c.y >= m.y + m.h - kUnderlap) continue;
            const float x0 = m.x + dir * s - kGap, x1 = m.x + m.w + dir * s + kGap;
            if (!(x0 < c.x + c.w && c.x < x1 && m.y - kGap < c.y + c.h && c.y < m.y + m.h + kGap)) continue;
            const float past = dir < 0 ? m.x + m.w + kGap - c.x : c.x + c.w + kGap - m.x;
            if (past > s) s = past, moved = true;
        }
    }
    return s;
}

} // namespace gt4r
