#pragma once

// The mouse and fingers on the running menus' shown page (menu/pointer.h): what App::pointer() did this frame, from the
// UI's units to the page's 640 x 480 (drawn at `x`, `scale` UI units a page unit, from the top), each to the page.

#include "gt4r/app/app.h"
#include "gt4r/app/photo_touch.h"
#include "gt4r/menu/pointer.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace gt4r {

// Spec II's car pages read the right stick every picture. Hold its vertical axis for the wheel or a pinch,
// letting the page's own script set the field of view and ease it into place.
struct MenuCarZoom {
    static std::unique_ptr<MenuCarZoom> for_disc(const Disc* disc) {
        if (!disc || disc->info().mod != DiscMod::SpecII) return nullptr;
        return std::make_unique<MenuCarZoom>();
    }

    void event(const SDL_Event& e, menu::Runtime& rt, const std::vector<menu::DrawnBox>& boxes, float x, float scale) {
        if (e.type == SDL_EVENT_WILL_ENTER_BACKGROUND || e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            *this = {};
            return;
        }
        const bool down = e.type == SDL_EVENT_FINGER_DOWN, up = e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED;
        if ((!down && !up && e.type != SDL_EVENT_FINGER_MOTION) || e.tfinger.touchID == SDL_MOUSE_TOUCHID) return;
        const auto& f = e.tfinger;
        const bool over = down && scale > 0 && menu::pointer_car_view(rt, boxes, (f.x - x) / scale, f.y / scale);
        if (over) begin(rt);
        if (!pinch_.n && !over) return;
        // Doubling the spread moves from center to full up, halving it to full down.
        const auto g = pinch_.event(f.fingerID, f.x, f.y, down, up, over, std::exp2(axis_));
        if (g.length && e.type != SDL_EVENT_FINGER_CANCELED) axis_ = std::clamp(std::log2(*g.length), -1.0f, 1.0f);
        if (g.ours) claimed_ = true;
    }

    void wheel(menu::Runtime& rt, float turns) {
        begin(rt);
        axis_ = std::clamp(axis_ - turns * 0.25f, -1.0f, 1.0f);
    }

    // A pinch can start and end between pictures. Its first finger must not also tap the page.
    bool take_pinch() { return std::exchange(claimed_, false) || pinch_.on; }

    menu::Runtime::Pad pad(menu::Runtime& rt, menu::Runtime::Pad p) {
        if (!pinch_.n && !axis_) return p;
        if (p.sticks[1] != 0 || !rt.current_page() || page_.lock().get() != rt.current_page()) *this = {};
        else p.sticks[1] = axis_;
        return p;
    }

private:
    void begin(menu::Runtime& rt) {
        if (page_.lock().get() == rt.current_page()) return;
        *this = {};
        page_ = rt.current_page()->self();
    }
    std::weak_ptr<menu::LiveWidget> page_;
    MapPinch pinch_;
    bool claimed_ = false;
    float axis_ = 0;
};

inline void menu_pointer_actions(const std::vector<gt3r::PointerInput::Action>& actions, menu::Runtime& rt, const std::vector<menu::DrawnBox>& boxes,
                                 menu::PointerDrag& drag, float x, float scale, MenuCarZoom* zoom = nullptr) {
    using Kind = gt3r::PointerInput::Action::Kind;
    if (scale <= 0) return;
    const auto px = [x, scale](float ux) { return (ux - x) / scale; };
    const auto py = [scale](float uy) { return uy / scale; };
    const bool pinch = zoom && zoom->take_pinch();
    for (const gt3r::PointerInput::Action& a : actions) {
        if (pinch && a.finger) {
            if (a.kind == Kind::DragEnd) drag = {};
            continue;
        }
        switch (a.kind) {
        case Kind::Press: break;
        case Kind::Hover: menu::pointer_hover(rt, boxes, px(a.x), py(a.y)); break;
        case Kind::Click: menu::pointer_tap(rt, boxes, px(a.x), py(a.y)); break;
        case Kind::Wheel:
            if (zoom && menu::pointer_car_view(rt, boxes, px(a.x), py(a.y))) zoom->wheel(rt, a.wheel);
            else menu::pointer_wheel(rt, boxes, px(a.x), py(a.y), a.wheel);
            break;
        case Kind::Drag:
        case Kind::DragEnd: menu::pointer_drag(rt, boxes, drag, px(a.sx), py(a.sy), px(a.x), py(a.y), a.kind == Kind::DragEnd); break;
        case Kind::Back: menu::pointer_back(rt); break;
        }
    }
}
inline void menu_pointer_frame(App& app, menu::Runtime& rt, const std::vector<menu::DrawnBox>& boxes, menu::PointerDrag& drag, float x, float scale) {
    menu_pointer_actions(app.pointer(), rt, boxes, drag, x, scale);
}

} // namespace gt4r
