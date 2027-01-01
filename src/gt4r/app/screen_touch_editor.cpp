// Settings > Controls > Touch screen > Layout: the on-screen controls on the whole screen as in a race (or over the game's
// menus), to drag where the thumbs want them, resize (pinch, the mouse wheel or - / +) and hide. Each finished change is
// applied and kept in config.ini at once ([touch] drive.* / menu.* keys, TouchPlacement in input/touch_controls.h). The
// shared engine's editor of the same controls, on this app's screens.

#include "gt4r/app/app.h"
#include "gt4r/input/player_controls.h"

#include "app/screen_touch_overlay.h"
#include "app/ui.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace gt4r {

using gt3r::PointerEvent;
using gt3r::TouchConfig;
using gt3r::TouchControls;
using gt3r::TouchLayout;
using gt3r::TouchPlacement;
using gt3r::TouchRect;
using gt3r::UiRect;
using gt3r::pointer_event;
using gt3r::draw_touch_controls;

namespace {

struct ControlName {
    const char* key;
    const char* name;
};
constexpr ControlName kNames[] = {
    {"drive.gas", "Gas pedal"},       {"drive.brake", "Brake pedal"},   {"drive.up", "Shift up"},
    {"drive.down", "Shift down"},     {"drive.handbrake", "Handbrake"}, {"drive.reverse", "Reverse"},
    {"drive.pause", "Pause"},         {"drive.camera", "Camera"},       {"drive.steer", "Steering"},
    {"menu.dpad", "D-pad"},           {"menu.buttons", "Face buttons"}, {"menu.l1", "L1"},
    {"menu.r1", "R1"},                {"menu.select", "Select"},        {"menu.start", "Start"},
    {"drive.music", "Song buttons"},  {"drive.extra", "Nitrous"},
    {"drive.ghost", "Ghost"},         {"drive.line", "Racing line"},    {"drive.look", "Look back"},
};
constexpr const char* kRearZoneKey = "drive.look"; // single unified rear-view control: Button -> Zone -> Hide
constexpr float kRzDefX = 0.50f, kRzDefY = 0.10f, kRzDefW = 0.36f, kRzDefH = 0.18f;
constexpr float kRzMinW = 0.10f, kRzMaxW = 1.00f, kRzMinH = 0.06f, kRzMaxH = 0.60f;
constexpr float kHandleHit = 14.0f;

std::string_view control_name(std::string_view key) {
    for (const ControlName& n : kNames)
        if (key == n.key) return n.name;
    return key;
}

constexpr float kScaleStep = 0.1f;      // - / +
constexpr float kDragStart = 6;         // units a press moves before it drags (a tap selects)
constexpr float kSnap = 5;              // a control's centre this close to the centre line snaps onto it
constexpr float kNudgeStep = 2.0f;      // fine directional move step (UI units per tap/repeat)
constexpr double kRepeatDelay = 0.32;   // hold delay before continuous nudge starts (seconds)
constexpr double kRepeatRate = 0.055;   // interval between repeated nudges while held (seconds)

float snap_scale(float s) {
    return std::clamp(std::round(s * 20) / 20, TouchPlacement::kMinScale, TouchPlacement::kMaxScale);
}

Color alpha(Color c, float a) { return {c.r, c.g, c.b, u8(std::lround(std::clamp(a, 0.0f, 1.0f) * 255))}; }

class TouchEditorScreen : public Screen {
public:

    void update(App& app, double dt) override {
        init(app);
        if (mode_ == Mode::Tool && is_nudge(tool_) && ptrs_.size() == 1 && !sel_.empty()) {
            const ToolButton* b = tool_at(ptrs_[0].x, ptrs_[0].y);
            if (b && b->id == tool_) {
                const double step_dt = std::clamp(dt, 0.0, 0.1);
                if (repeat_delay_ > 0.0) {
                    repeat_delay_ -= step_dt;
                } else {
                    repeat_acc_ += step_dt;
                    while (repeat_acc_ >= kRepeatRate) {
                        repeat_acc_ -= kRepeatRate;
                        nudge_selected(tool_);
                    }
                }
            } else {
                repeat_delay_ = kRepeatDelay;
                repeat_acc_ = 0.0;
            }
        }
        const MenuInput& m = app.menu();
        if (m.pressed(PadButton::Triangle)) return leave(app); // Esc, Android back
        if (m.pressed(PadButton::L1) || m.pressed(PadButton::R1))
            switch_layout(layout_ == TouchLayout::Driving ? TouchLayout::Menu : TouchLayout::Driving);
    }

    void on_event(App& app, const SDL_Event& e) override {
        init(app);
        // Fingers lifted while the app is in the background never report "up".
        if (e.type == SDL_EVENT_WILL_ENTER_BACKGROUND || e.type == SDL_EVENT_DID_ENTER_BACKGROUND ||
            e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            ptrs_.clear();
            mode_ = Mode::None;
            repeat_delay_ = 0.0;
            repeat_acc_ = 0.0;
            snapped_ = false;
            commit(app);
            return;
        }
        if (e.type == SDL_EVENT_MOUSE_WHEEL) {
            const float steps = e.wheel.y * (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f);
            std::string_view key = ctl_.key_at(e.wheel.mouse_x, e.wheel.mouse_y);
            if (!key.empty()) sel_ = key;
            if (!sel_.empty() && steps != 0) {
                if (sel_ == kRearZoneKey && rz_on_) {
                    scale_rear_zone_by(steps > 0 ? 1.06f : (1.0f / 1.06f));
                } else {
                    TouchPlacement p = cfg_.placement(sel_);
                    p.scale = snap_scale(p.scale + (steps > 0 ? 0.05f : -0.05f));
                    edit(p);
                }
                commit(app);
            }
            return;
        }
        const PointerEvent pe = pointer_event(e);
        switch (pe.kind) {
        case PointerEvent::Kind::Down: down(pe); break;
        case PointerEvent::Kind::Move: move(pe); break;
        case PointerEvent::Kind::Up: up(app, pe); break;
        case PointerEvent::Kind::None: break;
        }
    }

    void render(App& app, Ui& ui) override {
        init(app);
        app.touch_overlay().draw_whole_window(ui, ctl_, [&](float dx, float dy) { draw(ui, dx, dy); });
    }

    gt3r::TouchLayout touch_layout() const override { return gt3r::TouchLayout::None; } // the controls here are the ones edited

private:
    enum Button { kDriving, kMenus, kResetLayout, kDone, kSmaller, kBigger, kHide, kResetOne, kMore, kLeft, kRight, kUp, kDown };
    static bool is_nudge(Button id) { return id == kLeft || id == kRight || id == kUp || id == kDown; }
    struct ToolButton {
        UiRect r;
        Button id;
        std::string label;
        bool primary = false;
    };
    struct Pointer {
        u64 id = 0;
        float x = 0, y = 0;
    };
    enum class Mode : u8 { None, Press, Move, Pinch, ResizeRear, Tool, Panel, Ignore };

    void init(App& app) {
        if (ready_) return;
        ready_ = true;
        cfg_ = app.touch_config();
        load_rear_zone(app);
        rebuild();
    }

    // The controls as edited, always shown and solid enough to see.
    void rebuild() {
        TouchConfig shown = cfg_;
        shown.mode = TouchConfig::Mode::On;
        shown.opacity = std::max(shown.opacity, 0.6f);
        ctl_.configure(shown);
        ctl_.set_extra_button(int(input::kNitrousControl), "NOS"); // (shown here whatever the car: races show it for a car with nitrous)
        ctl_.set_switches({.ghost = true, .line = true}); // (shown here whatever the run has)
        ctl_.set_layout(layout_);
    }

    void edit(const TouchPlacement& p) {
        cfg_.set_placement(sel_, p);
        rebuild();
        dirty_ = true;
    }

    // Applies the edited layout and saves config.ini.
    void commit(App& app) {
        if (!dirty_ && !rz_dirty_) return;
        if (rz_dirty_) {
            save_rear_zone(app);
            rz_dirty_ = false;
        }
        if (dirty_) {
            dirty_ = false;
            app.set_touch_config(cfg_); // (and config.ini)
        } else {
            app.save_config();
        }
    }

    void leave(App& app) {
        if (left_) return;
        left_ = true;
        commit(app);
        app.pop();
    }

    void switch_layout(TouchLayout l) {
        if (l == layout_) return;
        layout_ = l;
        sel_.clear();
        rebuild();
    }

    void clamp_rear_zone() {
        rz_w_ = std::clamp(rz_w_, kRzMinW, kRzMaxW);
        rz_h_ = std::clamp(rz_h_, kRzMinH, kRzMaxH);
        rz_x_ = std::clamp(rz_x_, rz_w_ * 0.5f, 1.0f - rz_w_ * 0.5f);
        rz_y_ = std::clamp(rz_y_, rz_h_ * 0.5f, 1.0f - rz_h_ * 0.5f);
    }

    void reset_rear_zone() {
        rz_x_ = kRzDefX, rz_y_ = kRzDefY, rz_w_ = kRzDefW, rz_h_ = kRzDefH;
        rz_on_ = false;
        rz_dirty_ = true;
    }

    void load_rear_zone(App& app) {
        const auto on = app.config().get("touch", "rear_zone_on");
        rz_on_ = on && (*on == "1" || *on == "on" || *on == "true");
        rz_x_ = std::strtof(app.config().get("touch", "rear_zone_x").value_or("0.50").c_str(), nullptr);
        rz_y_ = std::strtof(app.config().get("touch", "rear_zone_y").value_or("0.10").c_str(), nullptr);
        rz_w_ = std::strtof(app.config().get("touch", "rear_zone_w").value_or("0.36").c_str(), nullptr);
        rz_h_ = std::strtof(app.config().get("touch", "rear_zone_h").value_or("0.18").c_str(), nullptr);
        if (!std::isfinite(rz_x_)) rz_x_ = kRzDefX;
        if (!std::isfinite(rz_y_)) rz_y_ = kRzDefY;
        if (!std::isfinite(rz_w_)) rz_w_ = kRzDefW;
        if (!std::isfinite(rz_h_)) rz_h_ = kRzDefH;
        clamp_rear_zone();
    }

    void save_rear_zone(App& app) {
        clamp_rear_zone();
        auto fmt = [](float v) {
            char b[24];
            std::snprintf(b, sizeof b, "%.4f", v);
            return std::string(b);
        };
        app.config().set("touch", "rear_zone_on", rz_on_ ? "1" : "0");
        app.config().set("touch", "rear_zone_x", fmt(rz_x_));
        app.config().set("touch", "rear_zone_y", fmt(rz_y_));
        app.config().set("touch", "rear_zone_w", fmt(rz_w_));
        app.config().set("touch", "rear_zone_h", fmt(rz_h_));
    }

    // Unified Look back mode: 0 = Button, 1 = Zone, 2 = Hide
    int rear_mode() const {
        if (rz_on_) return 1;
        return cfg_.hidden(kRearZoneKey) ? 2 : 0;
    }

    const char* rear_mode_label() const {
        const int m = rear_mode();
        return m == 0 ? "Btn" : m == 1 ? "Zone" : "Hide";
    }

    void set_rear_mode(int mode) {
        TouchPlacement lp = cfg_.placement(kRearZoneKey);
        if (mode == 0) { // Button visible, zone off
            rz_on_ = false;
            lp.hidden = false;
            lp.shown = cfg_.default_hidden(kRearZoneKey);
        } else if (mode == 1) { // Zone active, button hidden
            rz_on_ = true;
            lp.hidden = !cfg_.default_hidden(kRearZoneKey);
            lp.shown = false;
        } else { // Hide both
            rz_on_ = false;
            lp.hidden = !cfg_.default_hidden(kRearZoneKey);
            lp.shown = false;
        }
        cfg_.set_placement(kRearZoneKey, lp);
        rz_dirty_ = true;
        dirty_ = true;
        rebuild();
    }

    TouchRect rear_zone_rect() const {
        const TouchRect sc = ctl_.screen();
        return {sc.x + (rz_x_ - rz_w_ * 0.5f) * sc.w, sc.y + (rz_y_ - rz_h_ * 0.5f) * sc.h, rz_w_ * sc.w, rz_h_ * sc.h};
    }

    bool rear_zone_contains(float x, float y) const {
        if (layout_ != TouchLayout::Driving || !rz_on_) return false;
        const TouchRect r = rear_zone_rect();
        return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
    }

    // Returns corner index: 0=TL, 1=TR, 2=BL, 3=BR, or -1 if none.
    int rear_zone_corner_at(float x, float y) const {
        if (layout_ != TouchLayout::Driving || !rz_on_ || sel_ != kRearZoneKey) return -1;
        const TouchRect r = rear_zone_rect();
        const float xs[4] = {r.x - 4, r.x + r.w + 4, r.x - 4, r.x + r.w + 4};
        const float ys[4] = {r.y - 4, r.y - 4, r.y + r.h + 4, r.y + r.h + 4};
        int best = -1;
        float best_d = kHandleHit;
        for (int i = 0; i < 4; ++i) {
            const float d = std::hypot(x - xs[i], y - ys[i]);
            if (d <= best_d) best_d = d, best = i;
        }
        return best;
    }

    std::string rear_zone_size_label() const {
        char b[32];
        std::snprintf(b, sizeof b, "%dx%d%%", int(std::lround(rz_w_ * 100)), int(std::lround(rz_h_ * 100)));
        return b;
    }

    void scale_rear_zone_by(float factor) {
        rz_w_ *= factor;
        rz_h_ *= factor;
        clamp_rear_zone();
        rz_dirty_ = true;
    }

    const ToolButton* tool_at(float x, float y) const {
        if (!panel_shown_) return nullptr;
        for (const ToolButton& b : tools_)
            if (b.r.contains(x, y)) return &b;
        return nullptr;
    }

    Pointer* find(u64 id) {
        for (Pointer& p : ptrs_)
            if (p.id == id) return &p;
        return nullptr;
    }

    float spread() const { return std::hypot(ptrs_[1].x - ptrs_[0].x, ptrs_[1].y - ptrs_[0].y); }

    void down(const PointerEvent& pe) {
        std::erase_if(ptrs_, [&](const Pointer& p) { return p.id == pe.id; });
        ptrs_.push_back({pe.id, pe.x, pe.y});
        if (ptrs_.size() == 2) {
            // A second finger: pinch the selected control (also when the first finger was
            // dragging it), nothing over the toolbar.
            if (!sel_.empty() && (mode_ == Mode::Press || mode_ == Mode::Move || mode_ == Mode::ResizeRear || mode_ == Mode::None)) {
                mode_ = Mode::Pinch;
                pinch_d0_ = std::max(spread(), 8.0f);
                if (sel_ == kRearZoneKey && rz_on_) {
                    pinch_rz_w0_ = rz_w_;
                    pinch_rz_h0_ = rz_h_;
                } else {
                    pinch_s0_ = cfg_.placement(sel_).scale;
                }
            } else {
                mode_ = Mode::Ignore;
            }
            return;
        }
        if (ptrs_.size() > 2) {
            if (mode_ != Mode::Pinch) mode_ = Mode::Ignore;
            return;
        }
        start_x_ = pe.x, start_y_ = pe.y;
        if (const ToolButton* b = tool_at(pe.x, pe.y)) {
            mode_ = Mode::Tool;
            tool_ = b->id;
            if (is_nudge(tool_) && !sel_.empty()) {
                nudge_selected(tool_);
                repeat_delay_ = kRepeatDelay;
                repeat_acc_ = 0.0;
            }
            return;
        }
        if (panel_shown_ && panel_.contains(pe.x, pe.y)) { // the toolbar's background moves it (never the control under it)
            mode_ = Mode::Panel;
            grab_dx_ = panel_.x - pe.x, grab_dy_ = panel_.y - pe.y;
            return;
        }
        if (const int c = rear_zone_corner_at(pe.x, pe.y); c >= 0) {
            mode_ = Mode::ResizeRear;
            rz_corner_ = c;
            rz_anchor_ = rear_zone_rect();
            return;
        }
        std::string_view key = ctl_.key_at(pe.x, pe.y);
        if (key.empty() && rear_zone_contains(pe.x, pe.y)) key = kRearZoneKey;
        mode_ = Mode::Press;
        pressed_key_ = std::string(key);
        if (!key.empty()) {
            sel_ = std::string(key);
            const TouchRect b = (sel_ == kRearZoneKey && rz_on_) ? rear_zone_rect() : ctl_.group_bounds(sel_);
            grab_dx_ = b.x + b.w / 2 - pe.x, grab_dy_ = b.y + b.h / 2 - pe.y;
        }
    }

    void move(const PointerEvent& pe) {
        Pointer* p = find(pe.id);
        if (!p) return;
        p->x = pe.x, p->y = pe.y;
        if (mode_ == Mode::Pinch && ptrs_.size() >= 2) {
            const float f = spread() / pinch_d0_;
            if (sel_ == kRearZoneKey && rz_on_) {
                rz_w_ = pinch_rz_w0_ * f;
                rz_h_ = pinch_rz_h0_ * f;
                clamp_rear_zone();
                rz_dirty_ = true;
            } else {
                TouchPlacement pl = cfg_.placement(sel_);
                const float s = snap_scale(pinch_s0_ * f);
                if (s != pl.scale) {
                    pl.scale = s;
                    edit(pl);
                }
            }
            return;
        }
        if (ptrs_.size() != 1) return;
        if (mode_ == Mode::Panel) {
            if (!panel_moved_ && std::hypot(pe.x - start_x_, pe.y - start_y_) <= kDragStart) return;
            panel_moved_ = true; // stays where it is put from now on
            panel_.x = pe.x + grab_dx_, panel_.y = pe.y + grab_dy_;
            return;
        }
        if (mode_ == Mode::ResizeRear) {
            const TouchRect sc = ctl_.screen();
            const bool left = (rz_corner_ == 0 || rz_corner_ == 2);
            const bool top = (rz_corner_ == 0 || rz_corner_ == 1);
            float x0 = left ? pe.x : rz_anchor_.x;
            float x1 = left ? (rz_anchor_.x + rz_anchor_.w) : pe.x;
            float y0 = top ? pe.y : rz_anchor_.y;
            float y1 = top ? (rz_anchor_.y + rz_anchor_.h) : pe.y;
            const float min_w = kRzMinW * sc.w, max_w = kRzMaxW * sc.w;
            const float min_h = kRzMinH * sc.h, max_h = kRzMaxH * sc.h;
            x0 = std::clamp(x0, sc.x, sc.x + sc.w);
            x1 = std::clamp(x1, sc.x, sc.x + sc.w);
            y0 = std::clamp(y0, sc.y, sc.y + sc.h);
            y1 = std::clamp(y1, sc.y, sc.y + sc.h);
            if (x1 - x0 < min_w) { if (left) x0 = x1 - min_w; else x1 = x0 + min_w; }
            if (x1 - x0 > max_w) { if (left) x0 = x1 - max_w; else x1 = x0 + max_w; }
            if (y1 - y0 < min_h) { if (top) y0 = y1 - min_h; else y1 = y0 + min_h; }
            if (y1 - y0 > max_h) { if (top) y0 = y1 - max_h; else y1 = y0 + max_h; }
            rz_w_ = (x1 - x0) / sc.w;
            rz_h_ = (y1 - y0) / sc.h;
            rz_x_ = ((x0 + x1) * 0.5f - sc.x) / sc.w;
            rz_y_ = ((y0 + y1) * 0.5f - sc.y) / sc.h;
            clamp_rear_zone();
            rz_dirty_ = true;
            return;
        }
        if (mode_ == Mode::Press && !pressed_key_.empty() && std::hypot(pe.x - start_x_, pe.y - start_y_) > kDragStart)
            mode_ = Mode::Move;
        if (mode_ != Mode::Move) return;
        float cx = pe.x + grab_dx_, cy = pe.y + grab_dy_;
        const TouchRect sc = ctl_.screen();
        snapped_ = std::fabs(cx - (sc.x + sc.w / 2)) < kSnap;
        if (snapped_) cx = sc.x + sc.w / 2;
        if (sel_ == kRearZoneKey && rz_on_) {
            rz_x_ = (cx - sc.x) / sc.w;
            rz_y_ = (cy - sc.y) / sc.h;
            clamp_rear_zone();
            rz_dirty_ = true;
            return;
        }
        const TouchPlacement pl = ctl_.placement_at(sel_, cx, cy);
        if (pl != cfg_.placement(sel_)) edit(pl);
    }

    void up(App& app, const PointerEvent& pe) {
        Pointer* p = find(pe.id);
        if (!p) return;
        const float x = pe.x, y = pe.y;
        std::erase_if(ptrs_, [&](const Pointer& q) { return q.id == pe.id; });
        if (!ptrs_.empty()) return; // the gesture ends with its last finger
        const Mode mode = std::exchange(mode_, Mode::None);
        snapped_ = false;
        switch (mode) {
        case Mode::Tool:
            repeat_delay_ = 0.0;
            repeat_acc_ = 0.0;
            if (!is_nudge(tool_)) {
                if (const ToolButton* b = tool_at(x, y); b && b->id == tool_) press_tool(app, tool_);
            }
            break;
        case Mode::Press:
            if (pressed_key_.empty()) sel_.clear(); // a tap on nothing: deselect
            break;
        default: break;
        }
        commit(app);
    }

    void press_tool(App& app, Button id) {
        TouchPlacement p = cfg_.placement(sel_);
        switch (id) {
        case kDriving: switch_layout(TouchLayout::Driving); break;
        case kMenus: switch_layout(TouchLayout::Menu); break;
        case kResetLayout:
            cfg_.reset_placements(layout_);
            if (layout_ == TouchLayout::Driving) reset_rear_zone();
            rebuild();
            dirty_ = true;
            break;
        case kDone: leave(app); break;
        case kSmaller:
            if (sel_ == kRearZoneKey && rz_on_) scale_rear_zone_by(1.0f / 1.1f);
            else p.scale = snap_scale(p.scale - kScaleStep), edit(p);
            break;
        case kBigger:
            if (sel_ == kRearZoneKey && rz_on_) scale_rear_zone_by(1.1f);
            else p.scale = snap_scale(p.scale + kScaleStep), edit(p);
            break;
        case kHide: {
            if (sel_ == kRearZoneKey) {
                set_rear_mode((rear_mode() + 1) % 3); // Button -> Zone -> Hide
                break;
            }
            // A control hidden by default (the song buttons) is shown for good, and hidden again
            // by its default.
            const bool hide = !cfg_.hidden(sel_);
            p.hidden = hide && !cfg_.default_hidden(sel_);
            p.shown = !hide && cfg_.default_hidden(sel_);
            edit(p);
            break;
        }
        case kResetOne:
            if (sel_ == kRearZoneKey) {
                reset_rear_zone();
                edit(TouchPlacement{});
            } else {
                edit(TouchPlacement{});
            }
            break;
        case kMore:
            more_open_ = !more_open_;
            break;
        case kLeft:
        case kRight:
        case kUp:
        case kDown:
            nudge_selected(id);
            break;
        }
    }

    void nudge_selected(Button id) {
        if (sel_.empty()) return;
        float nx = 0.0f, ny = 0.0f;
        if (id == kLeft) nx = -kNudgeStep;
        else if (id == kRight) nx = kNudgeStep;
        else if (id == kUp) ny = -kNudgeStep;
        else if (id == kDown) ny = kNudgeStep;
        if (nx == 0.0f && ny == 0.0f) return;

        const TouchRect sc = ctl_.screen();
        if (sel_ == kRearZoneKey && rz_on_) {
            rz_x_ += nx / std::max(sc.w, 1.0f);
            rz_y_ += ny / std::max(sc.h, 1.0f);
            clamp_rear_zone();
            rz_dirty_ = true;
            return;
        }
        const TouchRect b = ctl_.group_bounds(sel_);
        if (b.w <= 0 || b.h <= 0) return;
        const float cx = b.x + b.w * 0.5f + nx;
        const float cy = b.y + b.h * 0.5f + ny;
        const TouchPlacement pl = ctl_.placement_at(sel_, cx, cy);
        if (pl != cfg_.placement(sel_)) edit(pl);
    }

    // --- drawing (UI units; everything shifted by dx, dy) -------------------------------------

    void draw(Ui& ui, float dx, float dy) {
        const TouchRect sc = ctl_.screen();
        // A stand-in for the race: sky, ground and road over the whole screen.
        const float x0 = sc.x + dx, y0 = sc.y + dy, w = sc.w, h = sc.h, hy = dy + 360 * 0.45f;
        ui.fill(x0, y0, w, hy - y0, Color{46, 62, 84});
        ui.fill(x0, hy, w, y0 + h - hy, Color{42, 50, 40});
        const float cx = dx + 320;
        SDL_FColor road{0.2f, 0.21f, 0.23f, 1};
        SDL_Vertex v[4] = {{{cx - 4, hy}, road, {0, 0}},
                           {{cx + 4, hy}, road, {0, 0}},
                           {{cx + (y0 + h - hy) * 0.95f, y0 + h}, road, {0, 0}},
                           {{cx - (y0 + h - hy) * 0.95f, y0 + h}, road, {0, 0}}};
        const int idx[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(ui.renderer(), nullptr, v, 4, idx, 6);
        ui.frame(dx, dy, 640, 360, Color{255, 255, 255, 36}); // the game area

        // Flat-style illustration of the in-game rear-view mirror (matches GT4's (190, 18) 259x63 on 640x480
        // mapped into the 640x360 game area: x=190, y=13.5, w=259, h=47.25) for accurate REAR ZONE placement.
        if (layout_ == TouchLayout::Driving) {
            const float mx = dx + 190.0f, my = dy + 13.5f, mw = 259.0f, mh = 47.25f;
            const float mhy = my + mh * 0.48f, mcx = mx + mw * 0.5f;
            // Housing / bezel
            ui.fill_round(mx - 3.0f, my - 3.0f, mw + 6.0f, mh + 6.0f, 5.0f, Color{18, 22, 28, 220});
            ui.frame_round(mx - 3.0f, my - 3.0f, mw + 6.0f, mh + 6.0f, 5.0f, 1.0f, Color{180, 196, 214, 130});
            // Reflected sky & ground matching the editor's flat background palette
            ui.fill(mx, my, mw, mhy - my, Color{56, 74, 98, 235});
            ui.fill(mx, mhy, mw, (my + mh) - mhy, Color{46, 56, 44, 235});
            // Reflected road converging away
            SDL_FColor mroad{0.24f, 0.26f, 0.29f, 0.96f};
            SDL_Vertex mv[4] = {{{mcx - 3.0f, mhy}, mroad, {0, 0}},
                                {{mcx + 3.0f, mhy}, mroad, {0, 0}},
                                {{mcx + (my + mh - mhy) * 1.65f, my + mh}, mroad, {0, 0}},
                                {{mcx - (my + mh - mhy) * 1.65f, my + mh}, mroad, {0, 0}}};
            SDL_RenderGeometry(ui.renderer(), nullptr, mv, 4, idx, 6);
            // Subtle center dashed stripe + glass sheen
            ui.fill(mcx - 0.75f, mhy + 4.0f, 1.5f, 5.0f, Color{220, 225, 230, 100});
            ui.fill(mcx - 0.75f, mhy + 13.0f, 1.5f, 7.0f, Color{220, 225, 230, 120});
            ui.fill(mx, my, mw, 6.0f, Color{255, 255, 255, 22});
            ui.frame(mx, my, mw, mh, Color{255, 255, 255, 55});
            ui.text_center_in(mx, mw, my + mh - 12.0f, "MIRROR", Color{220, 232, 245, 130});
        }

        // The steering zone (drag steering): the controls over it take their touches first.
        for (const TouchControls::Widget& wd : ctl_.widgets())
            if (wd.kind == TouchControls::Widget::Kind::Steering && cfg_.steering == TouchConfig::Steering::Drag)
                ui.fill(wd.x + dx, wd.y + dy, wd.w, wd.h, Color{255, 255, 255, 12});

        if (snapped_) ui.fill(sc.x + sc.w / 2 + dx - 0.5f, y0, 1, h, alpha(colors::kAccent, 0.5f));
        draw_touch_controls(ui, ctl_, dx, dy);
        draw_rear_zone(ui, dx, dy);
        draw_hidden(ui, dx, dy);
        if (!sel_.empty()) draw_selection(ui, dx, dy);

        layout_panel();
        if (panel_shown_) draw_panel(ui, dx, dy);
    }

    void draw_rear_zone(Ui& ui, float dx, float dy) {
        if (layout_ != TouchLayout::Driving || !rz_on_) return;
        const TouchRect r = rear_zone_rect();
        const float x = r.x + dx, y = r.y + dy;
        ui.fill_round(x, y, r.w, r.h, 6, Color{80, 170, 255, 42});
        ui.frame_round(x, y, r.w, r.h, 6, 1.25f, Color{120, 200, 255, 175});
        ui.text_center_in(x, r.w, std::floor(y + r.h * 0.5f - Ui::kChar * 0.5f), "REAR ZONE", Color{215, 240, 255, 220});
    }

    void draw_hidden(Ui& ui, float dx, float dy) {
        std::vector<std::string_view> done;
        for (const TouchControls::Widget& wd : ctl_.widgets()) {
            if (!wd.hidden || (rz_on_ && std::string_view(wd.key) == kRearZoneKey)) continue;
            const bool round = wd.shape == TouchControls::Widget::Shape::Circle;
            const float x = (round ? wd.x - wd.w : wd.x) + dx, y = (round ? wd.y - wd.h : wd.y) + dy;
            const float bw = round ? 2 * wd.w : wd.w, bh = round ? 2 * wd.h : wd.h;
            ui.fill_round(x, y, bw, bh, round ? wd.w : 6, Color{0, 0, 0, 50});
            ui.frame_round(x, y, bw, bh, round ? wd.w : 6, 1, Color{255, 255, 255, 70});
            if (std::find(done.begin(), done.end(), std::string_view(wd.key)) != done.end()) continue;
            done.push_back(wd.key);
            const TouchRect b = ctl_.group_bounds(wd.key);
            ui.text_center_in(b.x + dx - 20, b.w + 40, std::floor(b.y + b.h / 2 + dy - Ui::kChar / 2.0f), "HIDDEN",
                              Color{255, 255, 255, 140});
        }
    }

    void draw_selection(Ui& ui, float dx, float dy) {
        const bool is_rz = (sel_ == kRearZoneKey && rz_on_);
        const TouchRect b = is_rz ? rear_zone_rect() : ctl_.group_bounds(sel_);
        if (b.w <= 0) return;
        const float x = b.x + dx - 4, y = b.y + dy - 4, w = b.w + 8, h = b.h + 8;
        ui.frame_round(x, y, w, h, 6, 1.5f, colors::kAccent);
        const float hs = is_rz ? 8.0f : 6.0f;
        for (float hx : {x, x + w})
            for (float hy : {y, y + h}) ui.fill_round(hx - hs * 0.5f, hy - hs * 0.5f, hs, hs, 2.0f, colors::kAccent);
        // Size while resizing, above the control (below it near the top of the screen).
        if (mode_ == Mode::Pinch || mode_ == Mode::Move || mode_ == Mode::ResizeRear) {
            const std::string s = (mode_ == Mode::Pinch || mode_ == Mode::ResizeRear)
                                      ? (is_rz ? rear_zone_size_label() : pct(cfg_.placement(sel_).scale))
                                      : std::string(control_name(sel_));
            const float tw = Ui::text_width(s) + 12, ty = y - 18 < ctl_.screen().y + dy ? y + h + 4 : y - 18;
            ui.fill_round(x + w / 2 - tw / 2, ty, tw, 14, 4, Color{20, 20, 26, 220});
            ui.text_center_in(x + w / 2 - tw / 2, tw, ty + 3, s, colors::kAccent);
        }
    }

    static std::string pct(float s) { return std::to_string(int(std::lround(s * 100))) + "%"; }

    // The toolbar: the free spot of the game area nearest its middle. When the controls
    // leave none, the spot covering least, never most of a control (the selected one least
    // of all), so every control can still be grabbed. Once dragged by its background it
    // stays where it was put. Hidden while a control is being dragged or pinched.
    void layout_panel() {
        constexpr float kW = 376, kRow = 32, kPad = 6, kGap = 4;
        const bool show_row3 = more_open_ && !sel_.empty();
        const float kH = (show_row3 ? 3 : 2) * kRow + (show_row3 ? 4 : 3) * kPad;
        constexpr float kEdge = 6, kClear = 4, kStep = 4;
        panel_shown_ = mode_ != Mode::Move && mode_ != Mode::Pinch && mode_ != Mode::ResizeRear;
        if (panel_moved_) {
            const TouchRect sc = ctl_.screen();
            panel_ = {std::clamp(panel_.x, sc.x + kEdge, std::max(sc.x + kEdge, sc.x + sc.w - kEdge - kW)),
                      std::clamp(panel_.y, sc.y + kEdge, std::max(sc.y + kEdge, sc.y + sc.h - kEdge - kH)), kW, kH};
        } else {
            struct Block {
                TouchRect r;
                bool selected;
            };
            std::vector<Block> blocks;
            for (const TouchControls::Widget& w : ctl_.widgets())
                if (*w.key) blocks.push_back({ctl_.group_bounds(w.key), sel_ == w.key});
            auto cost = [&](float x, float y) {
                float c = 0;
                for (const Block& b : blocks) {
                    const float ox = std::min(x + kW + kClear, b.r.x + b.r.w) - std::max(x - kClear, b.r.x);
                    const float oy = std::min(y + kH + kClear, b.r.y + b.r.h) - std::max(y - kClear, b.r.y);
                    if (ox <= 0 || oy <= 0) continue;
                    const float area = ox * oy;
                    c += b.selected ? 4 * area : area;
                    if (area > 0.5f * b.r.w * b.r.h) c += 1e6f; // mostly hidden: hard to grab
                }
                return c;
            };
            const float cx = 320 - kW / 2, cy = 180 - kH / 2;
            float best_x = cx, best_y = cy, best = cost(cx, cy), best_d = 0;
            for (float y = kEdge; y <= 360 - kEdge - kH; y += kStep)
                for (float x = kEdge; x <= 640 - kEdge - kW; x += kStep) {
                    const float c = cost(x, y), d = std::hypot(x - cx, y - cy);
                    if (c < best - 0.5f || (std::fabs(c - best) <= 0.5f && d < best_d)) best = c, best_d = d, best_x = x, best_y = y;
                }
            panel_ = {best_x, best_y, kW, kH};
        }

        tools_.clear();
        float x = panel_.x + kPad, y = panel_.y + kPad;
        auto add = [&](float& at, float w, Button id, std::string label, bool primary = false, bool right = false) {
            UiRect r{right ? at - w : at, y, w, kRow};
            tools_.push_back({r, id, std::move(label), primary});
            at = right ? at - w - kGap : at + w + kGap;
        };
        add(x, 66, kDriving, "Driving", layout_ == TouchLayout::Driving);
        add(x, 66, kMenus, "Menus", layout_ == TouchLayout::Menu);
        float rx = panel_.right() - kPad;
        add(rx, 56, kDone, "Done", false, true);
        add(rx, 90, kResetLayout, "Reset layout", false, true);
        if (sel_.empty()) return;
        // Row 2: yellow control name on the left; - 100% +, Hide, Reset, More shifted neatly left.
        y += kRow + kPad, rx = panel_.right() - kPad;
        add(rx, 42, kMore, more_open_ ? "Less" : "More", more_open_, true);
        add(rx, 46, kResetOne, "Reset", false, true);
        add(rx, 44, kHide, sel_ == kRearZoneKey ? rear_mode_label() : (cfg_.hidden(sel_) ? "Show" : "Hide"), false, true);
        add(rx, 26, kBigger, "+", false, true);
        rx -= 42 + kGap; // the size between - and +
        add(rx, 26, kSmaller, "-", false, true);
        if (!show_row3) return;
        // Row 3 (collapsible): precision directional nudge controls (<, >, ^, v).
        y += kRow + kPad, rx = panel_.right() - kPad;
        add(rx, 40, kDown, "v", false, true);
        add(rx, 40, kUp, "^", false, true);
        add(rx, 40, kRight, ">", false, true);
        add(rx, 40, kLeft, "<", false, true);
    }

    void draw_panel(Ui& ui, float dx, float dy) {
        const UiRect p{panel_.x + dx, panel_.y + dy, panel_.w, panel_.h};
        const bool dragging = mode_ == Mode::Panel && panel_moved_;
        ui.fill_round(p.x, p.y, p.w, p.h, 8, Color{18, 20, 27, 236});
        ui.frame_round(p.x, p.y, p.w, p.h, 8, dragging ? 1.5f : 1, dragging ? colors::kAccent : colors::kOutline);
        // A grip between the tabs and the page buttons: the background drags the toolbar.
        float gx0 = p.x, gx1 = p.right();
        for (const ToolButton& b : tools_) {
            if (b.id == kMenus) gx0 = b.r.right() + dx;
            if (b.id == kResetLayout) gx1 = b.r.x + dx;
        }
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 2; ++j)
                ui.fill_circle((gx0 + gx1) / 2 + (float(i) - 1) * 5, p.y + 6 + 16 + (float(j) - 0.5f) * 5, 1.2f,
                               dragging ? colors::kAccent : colors::kOutline);
        const bool held = mode_ == Mode::Tool;
        for (const ToolButton& b : tools_) {
            const UiRect r{b.r.x + dx, b.r.y + dy, b.r.w, b.r.h};
            const bool pressed = held && tool_ == b.id && ptrs_.size() == 1 && b.r.contains(ptrs_[0].x, ptrs_[0].y);
            ui.button(r, b.label, false, pressed, b.primary);
        }
        const float row2 = p.y + 6 + 32 + 6, ty = std::floor(row2 + (32 - Ui::kChar) / 2.0f);
        if (sel_.empty()) {
            ui.text_center_in(p.x, p.w, ty,
                              ui.touch() ? "Tap a control to edit it. Drag to move, pinch to resize."
                                         : "Click a control to edit it. Drag to move, scroll to resize.",
                              colors::kDim);
            return;
        }
        ui.text(p.x + 10, ty, Ui::clip(control_name(sel_), 104), colors::kAccent);
        float x0 = 0, x1 = 0; // the size goes between - and +
        for (const ToolButton& b : tools_) {
            if (b.id == kSmaller) x0 = b.r.right();
            if (b.id == kBigger) x1 = b.r.x;
        }
        ui.text_center_in(x0 + dx, x1 - x0, ty, (sel_ == kRearZoneKey && rz_on_) ? rear_zone_size_label() : pct(cfg_.placement(sel_).scale), colors::kText);
        if (more_open_) {
            const float row3 = row2 + 32 + 6, ty3 = std::floor(row3 + (32 - Ui::kChar) / 2.0f);
            ui.text(p.x + 10, ty3, "Fine move (hold: fast)", colors::kDim);
        }
    }

    TouchConfig cfg_;   // the layout being edited (mode etc. as saved)
    TouchControls ctl_; // cfg_ on the screen, always shown
    TouchLayout layout_ = TouchLayout::Driving;
    bool ready_ = false, dirty_ = false, left_ = false;
    std::string sel_;           // selected control's key
    std::string pressed_key_;   // control under the press (empty: none)
    std::vector<Pointer> ptrs_; // pointers down
    Mode mode_ = Mode::None;
    Button tool_ = kDone;
    float start_x_ = 0, start_y_ = 0, grab_dx_ = 0, grab_dy_ = 0;
    float pinch_d0_ = 1, pinch_s0_ = 1;
    float pinch_rz_w0_ = kRzDefW, pinch_rz_h0_ = kRzDefH;
    float rz_x_ = kRzDefX, rz_y_ = kRzDefY, rz_w_ = kRzDefW, rz_h_ = kRzDefH;
    bool rz_on_ = false, rz_dirty_ = false;
    int rz_corner_ = -1;
    TouchRect rz_anchor_{};
    bool snapped_ = false;
    std::vector<ToolButton> tools_;
    UiRect panel_;
    bool panel_shown_ = true;
    bool panel_moved_ = false; // dragged by its background: no longer placed automatically
    bool more_open_ = false;   // Row 3 directional nudge toolbar expanded
    double repeat_delay_ = 0.0;
    double repeat_acc_ = 0.0;
};

} // namespace

std::unique_ptr<Screen> make_touch_editor_screen() { return std::make_unique<TouchEditorScreen>(); }

} // namespace gt4r
