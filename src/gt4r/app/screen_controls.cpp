// A player's controls: the device, how the race reads it, its motors, triggers and force feedback, the game's own steering and
// vibration options, what each race control and each menu button is bound to, and the songs' controls. The game's Options pages
// for these (the button configurations, Vibration, Steering) show only a way here; what they set is shown and set here, in the
// game's own options (app/game_options.h). Ours are kept in config.ini.

#include "gt4r/app/app.h"
#include "gt4r/app/game_options.h"
#include "gt4r/app/page.h"
#include "gt4r/input/player_controls.h"
#include "platform/render_scale.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <functional>

namespace gt4r {

namespace {

using gt3r::PadTarget;

std::string percent(float v) { return std::to_string(int(std::lround(v * 100))) + "%"; }

class ControlsScreen : public Screen {
public:
    ControlsScreen(App& app, int player, bool to_game, ControlsSection section, std::shared_ptr<GameOptions> options)
        : player_(player), to_game_(to_game), options_(options ? std::move(options) : saved_game_options(app)),
          wheel_(input::WheelSettings::load(app.config())) {
        first_row_ = section == ControlsSection::Wheel ? "Wheel driven as" : section == ControlsSection::Rumble ? "Rumble" : section == ControlsSection::Steering ? "Active steering" : "";
    }

    // (a wrong choice of device can be taken back with any other)
    bool landscape_ui() const override { return true; }
    bool menu_input_any_device() const override { return true; }

    void update(App& app, double dt) override {
        gt3r::InputManager& in = app.input();
        if (note_left_ > 0 && (note_left_ -= dt) <= 0) note_.clear();
        if (test_left_ > 0) { // the motors' test
            test_left_ -= dt;
            in.set_rumble(player_, test_left_ > 0 ? gt3r::PadRumble{160, 160} : gt3r::PadRumble{});
        }
        if (capturing_) {
            capture(app, dt);
            build(app);
            return;
        }
        const MenuInput& m = app.menu();
        if (confirm_.open()) return confirm_.update(app);
        build(app);
        if (rows_.choosing()) {
            if (rows_.update(app).changed) changed_ = true;
            return build(app);
        }
        meters_.tick(dt);
        for (const auto& a : app.pointer()) meters_.input(a);
        // Opened from one of the game's pages: its part selected.
        if (const std::string first = std::exchange(first_row_, std::string()); !first.empty())
            for (size_t i = 0; i < rows_.rows.size(); ++i)
                if (rows_.rows[i].label == first) {
                    rows_.selected = int(i);
                    break;
                }
        if (m.pressed(PadButton::Triangle)) {
            if (changed_) save(app);
            if (const std::string error = options_->close(); !error.empty()) {
                message_ = "Your saved game could not be changed: " + error;
                return;
            }
            in.set_rumble(player_, {});
            app.pop();
            return;
        }
        if (m.pressed(PadButton::Select) && selected_binding()) clear_selected();
        else if (rows_.update(app).changed) changed_ = true;
        build(app);
    }

    // Delete clears the highlighted binding, as Select does (no menu button is the Delete key).
    // Escape can arrive before InputManager starts capture. Android Back
    // is handled by the app, or by the menu while waiting for release.
    void on_event(App& app, const SDL_Event& e) override {
        if (releasing_ && e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE) return end_capture(app);
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_DELETE && !e.key.repeat && !capturing_ && !confirm_.open() && !rows_.choosing() && selected_binding())
            clear_selected();
    }

    void render(App& app, Ui& ui) override {
        gt3r::InputManager& in = app.input();
        page_header(app, ui, "Player " + std::to_string(player_ + 1) + " controls", in.device_name(player_), to_game_ ? "Back to game" : "Back");
        const auto& p = ui.palette();
        auto area = gt3r::menu_body(ui);
        const float width = std::clamp(area.w * 0.30f, 152.0f, 280.0f);
        const gt3r::UiRect side{area.right() - width, area.y, width, area.h};
        area.w -= width;
        rows_.render(ui, area);
        {
            gt3r::MenuClip clip(ui, side);
            // What the race would be given now.
            const input::RaceInput now = input::read_player(in, player_, wheel_);
            const sim::rules::PadFrame& f = now.frame;
            const float x = side.x + 14, w = side.w - 28;
            const float top = side.y + 8 - meters_.offset();
            ui.label({x, top, w, 25}, "Live input", 18, p.bright, 0, gt3r::FontFace::Title);
            const auto bar = [&](float y, const char* name, float v, bool center) {
                y = top + (y - 50) * 1.16f + 32;
                ui.label({x, y, w, 16}, name, 15, p.ink);
                ui.fill(x, y + 19, w, 5, p.panel);
                if (center) ui.fill(x + w / 2 + std::min(0.0f, v) * w / 2, y + 19, std::fabs(v) * w / 2, 5, p.bright);
                else ui.fill(x, y + 19, v * w, 5, p.bright);
            };
            const auto pedal = [](bool analog, int v) { return analog ? float(v) / 4096.0f : v ? 1.0f : 0.0f; };
            const float steer = f.flags & 1 ? -float(f.steer) / 4096.0f : f.steer > 0 ? -1.0f : f.steer < 0 ? 1.0f : 0.0f;
            bar(50, "Steering", steer, true);
            bar(76, "Accelerator", pedal(f.flags & 2, f.throttle), false);
            bar(102, "Brake", pedal(f.flags & 4, f.brake), false);
            bar(128, "Reverse", pedal(f.flags & 8, f.back), false);
            // A clutch pedal's bar only while one is bound; the lines below move down to make room.
            const float below = now.has_clutch ? 26 : 0;
            if (now.has_clutch) bar(154, "Clutch", float(f.clutch) / 255.0f, false);
            std::string more = std::string("Steered by ") + (f.kind == 6 ? "a wheel, 900 degrees" : f.kind == 4 ? "a wheel, 200 degrees" : f.kind == 2 ? "a stick" : "buttons");
            if (f.shift) more += f.shift > 0 ? ", shift up" : ", shift down";
            if (f.third) more += ", handbrake";
            if (f.nitrous) more += ", nitrous";
            if (now.views & input::RaceInput::kPlayView) more += ", change view";
            if (now.views & (input::RaceInput::kBackView | input::RaceInput::kRearView)) more += ", look back";
            float y = top + 158 + below * 1.16f;
            const auto detail = [&](const std::string& text, Color c) {
                for (const auto& line : Ui::wrap(text, w * Ui::kBodyEm / 14)) {
                    ui.label({x, y, w, 17}, line, 14, c);
                    y += 17;
                }
                y += 6;
            };
            detail(more, p.ink);
            if (!in.wheel_steering(player_) && in.race_uses_menu_pad(player_))
                detail("Editing an original GT4 binding creates a custom race layout.", p.muted);
            for (const std::string* text : {&message_, &note_})
                if (!text->empty()) detail(*text, Color{255,160,147});
            meters_.layout(side, y - top + 12, 24);
            meters_.draw(ui);
        }
        std::string hint = rows_.hint();
        if (selected_binding()) hint += "  {Select|Delete} Clear";
        ui.footer(hint + (to_game_ ? "   {Triangle} Return to game" : "   {Triangle} Back"));
        rows_.overlay(ui);
        if (capturing_) {
            std::string held;
            if (!releasing_ && chord_ >= 0)
                for (const gt3r::InputSource& s : in.chord_so_far()) held += (held.empty() ? "" : " + ") + in.describe(player_, s);
            const auto safe = ui.safe();
            const float w = std::min(safe.w - 24, 400.0f), x = safe.x + (safe.w - w) / 2, y = safe.y + (safe.h - 148) / 2;
            ui.fill(0, 0, ui.width(), ui.height(), Color{0,0,0,170});
            ui.fill(x, y, w, 148, p.panel);
            ui.label({x + 16, y + 6, w - 32, 34}, target_.label, 20, p.bright, 0, gt3r::FontFace::Title);
            const auto remaining = std::to_string(int(std::ceil(std::max(0.0, capture_left_))));
            ui.label({x + 16, y + 40, w - 32, 24}, releasing_ ? "Release all buttons, keys and pedals" : "Press a control  (" + remaining + " s)", 16, p.ink);
            ui.label({x + 16, y + 65, w - 32, 20}, held, 15, p.bright);
            gt3r::menu_button(ui, {x + 12, y + 91, w - 24, 48}, ui.touch() ? "Cancel" : "{Triangle} Cancel");
        }
        if (confirm_.open()) confirm_.render(ui);
    }

private:
    struct Binding {
        std::string label;
        PadTarget target;
        bool menu = false;  // the menus' binding, not the race's
        int action = -1;    // a song's control
        bool halves = false; // a whole axis that also lists its halves' inputs (-, +)
    };

    // First waits for every input to be let go, so the press that chose the row is not what it binds (at most 1.5 s: a
    // stick resting off center does not hold it up). Then waits for the input; Esc, Back (InputManager), a tap or a click
    // (a phone has nothing else to press), or 6 s without one leave the binding as it is.
    void capture(App& app, double dt) {
        gt3r::InputManager& in = app.input();
        capture_left_ -= dt;
        const auto& pointer = app.pointer();
        const bool cancel = std::any_of(pointer.begin(), pointer.end(), [](const gt3r::PointerInput::Action& a) {
            return a.kind == gt3r::PointerInput::Action::Kind::Click || a.kind == gt3r::PointerInput::Action::Kind::Back;
        });
        if (releasing_) {
            const auto at_rest = [](const gt3r::PadState& s) {
                bool rest = s.buttons == 0;
                for (u8 v : s.axes) rest &= std::abs(int(v) - 128) < 40;
                return rest;
            };
            if (cancel || app.menu().pressed(PadButton::Triangle)) return end_capture(app);
            if ((at_rest(in.any_device_pad()) && at_rest(in.pad(player_))) || capture_left_ <= 0) {
                releasing_ = false, capture_left_ = 6.0;
                if (chord_ >= 0) in.begin_chord_capture(player_);
                else in.begin_capture(player_);
            }
            return;
        }
        if (cancel || (capture_left_ <= 0 && in.chord_so_far().empty())) in.cancel_capture();
        if (chord_ >= 0) {
            if (const auto got = in.poll_chord()) {
                in.bind_action(player_, gt3r::PadAction(chord_), *got, replace_);
                changed_ = true;
            } else if (in.capturing()) return;
        } else if (const auto got = in.poll_capture()) {
            const bool bound = target_.menu ? in.bind(player_, target_.target, got->source, replace_, got->rest)
                                            : in.bind_race(player_, target_.target, got->source, replace_, got->rest);
            if (bound) {
                changed_ = true;
                if (!target_.menu) {
                    if (const auto other = in.steering_conflict(player_, target_.target, got->source)) {
                        const std::string text = in.describe(player_, got->source) + " now controls " + target_.label + " and " +
                                                 std::string(gt3r::race_action_name(*other)) + ". Remove it from the other steering control?";
                        confirm_.ask("Confirm change", {text}, "Remove", "Keep both",
                                     [this, &in, t = *other, key = got->source] { in.remove_race_key(player_, t, key); });
                    }
                }
            } else { // a button or key on a whole axis
                const gt3r::PadAxis axis = target_.target.axis;
                note_ = axis == gt3r::PadAxis::RX   ? "A button or key can't look both ways: bind it to Look left or Look right."
                        : axis == gt3r::PadAxis::RY ? "A button or key can't look both ways: bind it to Look back."
                                                    : "A button or key can't steer both ways: bind it to Steer left or Steer right.";
                note_left_ = 4;
            }
        } else if (in.capturing()) return;
        end_capture(app);
    }

    void end_capture(App& app) {
        app.input().cancel_capture();
        capturing_ = releasing_ = false, chord_ = -1;
        app.menu().suppress(); // the captured (or cancelling) press is not also a menu press
    }

    void begin(gt3r::InputManager& in, const Binding& b, bool replace) {
        guard_edit(in, b, [this, b, replace] { target_ = b, replace_ = replace, capturing_ = releasing_ = true, chord_ = b.action, capture_left_ = 1.5; });
    }

    // The highlighted row's binding, if it is one.
    const Binding* selected_binding() const {
        return rows_.selected >= 0 && rows_.selected < int(bound_.size()) && bound_[size_t(rows_.selected)] ? &*bound_[size_t(rows_.selected)] : nullptr;
    }
    // (Each row with a binding has its own clear.)
    void clear_selected() { rows_.rows[size_t(rows_.selected)].clear(); }

    // An edit while a layout is chosen makes new custom bindings from it plus the edit. When custom ones are kept, that
    // replaces them: asked first, Cancel selected.
    void guard_edit(gt3r::InputManager& in, const Binding& b, std::function<void()> edit) {
        const bool race = !b.menu;
        if (b.action >= 0 || (race ? in.is_race_custom(player_) : in.is_custom(player_)) || !in.has_custom(player_, race)) return edit();
        static const char* const kKinds[] = {"the controller layout", "the wheel layout", "the keyboard layout", "no buttons"};
        const std::string text = race ? std::string("Replace your custom race controls with ") + (in.race_layout(player_) == "gt3" ? "Gran Turismo 4 original" : "Modern") + " plus this change?"
                                      : std::string("Replace your custom menu buttons with ") + kKinds[size_t(in.kind(player_))] + " plus this change?";
        confirm_.ask("Replace bindings?", {text}, "Replace", "Cancel", [this, edit] { edit(), changed_ = true; });
    }

    void clear(gt3r::InputManager& in, const Binding& b) {
        const auto s = rows_.keyboard_column ? gt3r::BindingSet::Keyboard : gt3r::BindingSet::Controller;
        if (b.action >= 0) in.clear_action(player_, gt3r::PadAction(b.action), s);
        else if (b.menu) in.clear_target(player_, b.target, s);
        else in.clear_race_target(player_, b.target, s);
    }

    void build(App& app) {
        gt3r::InputManager& in = app.input();
        const int p = player_;
        rows_.rows.clear();
        bound_.clear();
        std::vector<std::pair<std::string, std::string>> devices{{"auto", "Automatic"}};
        for (const std::string& n : in.device_names())
            if (std::none_of(devices.begin(), devices.end(), [&](const auto& d) { return d.first == n; })) devices.emplace_back(n, n);
        if (in.device_filter(p) != "auto" && !in.keyboard_only(p) && std::none_of(devices.begin(), devices.end(), [&](const auto& d) { return d.first == in.device_filter(p); }))
            devices.emplace_back(in.device_filter(p), in.device_filter(p) + " (not connected)");
        devices.emplace_back(gt3r::InputManager::kKeyboardOnly, "Keyboard only");
        rows_.pick("Controller", devices, in.device_filter(p), [&in, p](const std::string& v) { in.set_device_filter(p, v); });
        const bool wheel = in.wheel_steering(p);
        if (!wheel) {
            std::vector<std::pair<std::string, std::string>> layouts{{"modern", "Modern"}, {"gt3", "Gran Turismo 4 original"}};
            const bool custom = in.is_race_custom(p);
            if (custom || in.has_custom(p, true)) layouts.emplace_back("custom", "Custom");
            rows_.pick("Race controls", layouts, custom ? "custom" : in.race_layout(p), [&in, p](const std::string& v) {
                if (v == "custom") in.use_custom(p, true);
                else in.set_race_layout(p, v);
            });
        }
        rows_.slider("Steering dead zone", in.steering_deadzone(p), 0, gt3r::InputManager::kSteeringDeadzoneMax, 0.01f, percent, [&in, p](float v) { in.set_steering_deadzone(p, v); });
        rows_.slider("Steering response", in.steering_curve(p), gt3r::InputManager::kSteeringCurveMin, gt3r::InputManager::kSteeringCurveMax, 0.05f,
                     [](float v) {
                         char b[48];
                         std::snprintf(b, sizeof b, v > 1.001f ? "%.2f, finer near the center" : v < 0.999f ? "%.2f, quicker off the center" : "%.2f, as you steer", double(v));
                         return std::string(b);
                     },
                     [&in, p](float v) { in.set_steering_curve(p, v); });
#if !GT3R_XR
        // Mouse steering (ours, the engine's as GT3 Revisited has it; computers): the arrow's place across the window steers like
        // a wheel, its middle straight ahead; with the pedals, the left button accelerates and the right one brakes. It adds to
        // the race controls in use.
        if (!gt3r::platform::is_mobile()) {
            using MS = gt3r::InputManager::MouseSteering;
            const MS ms = in.mouse_steering(p);
            rows_.pick("Mouse steering", {{"off", "Off"}, {"steer", "Steer"}, {"pedals", "Steer, left button gas, right button brake"}},
                       ms == MS::Pedals ? "pedals" : ms == MS::Steer ? "steer" : "off",
                       [&in, p](const std::string& v) { in.set_mouse_steering(p, v == "pedals" ? MS::Pedals : v == "steer" ? MS::Steer : MS::Off); });
            if (ms != MS::Off)
                rows_.slider("Mouse steering width, lock to lock", in.mouse_steering_width(p), gt3r::InputManager::kMouseWidthMin, gt3r::InputManager::kMouseWidthMax, 0.05f,
                             [](float v) { return percent(v) + " of the window"; }, [&in, p](float v) { in.set_mouse_steering_width(p, v); });
        }
#endif
        gt3r::ForceFeedbackConfig ffb = in.ffb_config();
        const auto set_ffb = [&in, ffb](auto&& change) {
            gt3r::ForceFeedbackConfig c = ffb;
            change(c);
            in.set_ffb_config(c);
        };
        if (wheel) {
            rows_.pick("Wheel driven as", {{"3", "Driving Force Pro (900 degrees)"}, {"2", "Driving Force (200 degrees)"}}, std::to_string(int(wheel_.wheel)),
                       [this](const std::string& v) { wheel_.wheel = u8(std::atoi(v.c_str())); });
            rows_.slider("Wheel's rotation, as its driver has it", wheel_.rotation, 180, 1440, 30, [](float v) { return std::to_string(int(v)) + " degrees"; }, [this](float v) { wheel_.rotation = v; });
            // One setting with the game's own ("WHEEL FEEDBACK", per player): the force is sent when both are on.
            GameOptions* o = options_->state() ? options_.get() : nullptr;
            const bool forces = ffb.wheel && (!o || o->wheel_feedback(p));
            rows_.pick("Force feedback", {{"off", "None"}, {"on", "From the road"}}, forces ? "on" : "off", [set_ffb, o, p](const std::string& v) {
                const bool on = v == "on";
                if (o) o->set_wheel_feedback(p, on);
                if (on || !o) set_ffb([&](auto& c) { c.wheel = on; }); // (ours stays on while the game's is per player)
            });
            rows_.pick("Force model", {{"auto", "Automatic (Modern)"}, {"modern", "Modern"}, {"gt3", "Gran Turismo 4 original"}}, ffb.wheel_mode,
                       [set_ffb](const std::string& v) { set_ffb([&](auto& c) { c.wheel_mode = v; }); });
            rows_.slider("Strength", ffb.strength, 0, 2, 0.05f, percent, [set_ffb](float v) { set_ffb([&](auto& c) { c.strength = v; }); });
            rows_.slider("Steering force", ffb.steering, 0, 1, 0.05f, percent, [set_ffb](float v) { set_ffb([&](auto& c) { c.steering = v; }); });
            rows_.slider("Centering spring", ffb.spring, 0, 1, 0.05f, percent, [set_ffb](float v) { set_ffb([&](auto& c) { c.spring = v; }); });
            if (!ffb.gt3_wheel()) rows_.slider("Lighter in understeer by", ffb.understeer, 0, 1, 0.05f, percent, [set_ffb](float v) { set_ffb([&](auto& c) { c.understeer = v; }); });
            rows_.pick("Force's direction", {{"off", "As the wheel gives it"}, {"on", "The other way"}}, ffb.invert ? "on" : "off",
                       [set_ffb](const std::string& v) { set_ffb([&](auto& c) { c.invert = v == "on"; }); });
        }
        {
            // Off is the game's own vibration option (the DualShock 2's "ON", per player), which the race honors whatever the kind.
            GameOptions* o = options_->state() ? options_.get() : nullptr;
            std::vector<std::pair<std::string, std::string>> kinds{{"auto", "Automatic (Modern)"}, {"modern", "Modern"}, {"gt3", "Gran Turismo 4 original"}};
            if (o) kinds.insert(kinds.begin(), {"off", "Off"});
            rows_.pick("Rumble", kinds, o && !o->vibration(p) ? "off" : in.rumble_mode(p), [&in, p, o](const std::string& v) {
                if (o) o->set_vibration(p, v != "off");
                if (v != "off") in.set_rumble_mode(p, v);
            });
            rows_.slider("Rumble strength", in.rumble_strength(p), 0, gt3r::InputManager::kRumbleStrengthMax, 0.05f, percent,
                         [&in, p](float v) { in.set_rumble_strength(p, v); });
        }
        if (!wheel) {
            rows_.pick("Triggers", {{"off", "Free"}, {"on", "Brake resistance, the edge of grip"}}, ffb.triggers ? "on" : "off",
                       [set_ffb](const std::string& v) { set_ffb([&](auto& c) { c.triggers = v == "on"; }); });
            if (ffb.triggers) {
                rows_.slider("Brake trigger's resistance", ffb.trigger_force, 0, 1, 0.05f, percent, [set_ffb](float v) { set_ffb([&](auto& c) { c.trigger_force = v; }); });
                rows_.slider("Throttle trigger's buzz", ffb.throttle_buzz, 0, 1, 0.05f, percent, [set_ffb](float v) { set_ffb([&](auto& c) { c.throttle_buzz = v; }); });
            }
            rows_.action("Try the motors", "half a second", "try", [this] { test_left_ = 0.5; });
            const Binding steer = axis("", gt3r::InputSource::Half::Full);
            const bool tilts = tilt_bound(in, steer.target);
            if (in.kind(p) == gt3r::DeviceKind::Pad)
                rows_.pick("Tilting the controller", {{"off", "Does nothing"}, {"on", "Steers"}}, tilts ? "on" : "off", [&in, p, steer](const std::string& v) {
                    gt3r::InputSource tilt;
                    tilt.kind = gt3r::InputSource::Kind::Tilt;
                    if (v == "on") in.bind_race(p, steer.target, tilt, false);
                    else in.clear_race_target(p, steer.target, gt3r::BindingSet::Keyboard);
                });
        }
        rows_.pick("Keyboard", {{"off", "Does nothing while a controller is there"}, {"on", "Also drives"}}, in.keyboard_enabled(p) ? "on" : "off", [&in, p](const std::string& v) { in.set_keyboard(p, v == "on"); });

        steering_rows(p);

        rows_.heading("Race controls").keys = "";
        const auto add = [&](const Binding& b) {
            bound_.resize(rows_.rows.size());
            auto [controller, keys] = bound(in, b);
            PageRow& r = rows_.action(b.label, controller, "bind", [this, &in, b] { begin(in, b, true); });
            r.keys = keys;
            r.other = [this, &in, b] { begin(in, b, false); }, r.other_hint = "Add binding";
            r.clear = [this, &in, b] { guard_edit(in, b, [this, &in, b] { clear(in, b), changed_ = true; }); };
            if (capturing_ && target_.label == b.label && target_.menu == b.menu && target_.action == b.action) (rows_.keyboard_column ? *r.keys : r.value) = releasing_ ? "let go first" : "press it now";
            bound_.push_back(b);
        };
        for (const Binding& b : bindings(in)) add(b);
        rows_.action("Every race control", in.is_race_custom(p) ? "as bound here" : "as it comes", "as it comes", [&in, p] { in.set_race_layout(p, in.race_layout(p)); });
        rows_.heading("Clutch and H-pattern shifter (manual gearbox)").keys = "";
        Binding clutch;
        clutch.label = "Clutch";
        clutch.target = gt3r::clutch_target();
        add(clutch);
        if (rows_.rows.back().value != "-" || *rows_.rows.back().keys != "-") {
            const float grip = in.clutch_grip(p), engaged = in.clutch_engaged(p);
            rows_.slider("Clutch starts to grip at", grip, gt3r::InputManager::kClutchGapMin, 1, 0.01f,
                         [](float v) { return percent(v) + " pressed"; },
                         [&in, p](float v) { in.set_clutch_grip(p, v); });
            rows_.slider("Clutch fully engaged at", engaged, 0, 1 - gt3r::InputManager::kClutchGapMin, 0.01f,
                         [](float v) { return percent(v) + " pressed"; },
                         [&in, p](float v) { in.set_clutch_engaged(p, v); });
        }
        for (int gear = 0; gear < gt3r::kGearSlotCount; ++gear) {
            Binding gate;
            gate.label = gear == 0 ? "Gear R" : "Gear " + std::to_string(gear);
            gate.target = gt3r::gear_slot(gear);
            add(gate);
        }
        rows_.heading("Songs (any buttons or keys, held together)").keys = "";
        for (const gt3r::PadAction a : {gt3r::PadAction::NextSong, gt3r::PadAction::PreviousSong}) {
            Binding b;
            b.label = a == gt3r::PadAction::NextSong ? "Next song" : "Song before", b.action = int(a);
            add(b);
        }
        rows_.heading("Menu buttons").keys = "";
        for (const auto& [name, button] : {std::pair<const char*, PadButton>{"Cross (confirm)", PadButton::Cross}, {"Triangle (back)", PadButton::Triangle}, {"Circle", PadButton::Circle},
                                           {"Square", PadButton::Square}, {"Up", PadButton::Up}, {"Down", PadButton::Down}, {"Left", PadButton::Left}, {"Right", PadButton::Right},
                                           {"L1", PadButton::L1}, {"R1", PadButton::R1}, {"L2", PadButton::L2}, {"R2", PadButton::R2}, {"Start", PadButton::Start}, {"Select", PadButton::Select}})
            add(this->button(name, button, true));
        rows_.action("Every menu button", in.is_custom(p) ? "as bound here" : "as it comes", "as it comes", [&in, p] { in.reset_bindings(p); });
        bound_.resize(rows_.rows.size());
    }

    // The game's steering options (its Options' Steering page), this player's.
    void steering_rows(int p) {
        rows_.heading("Steering (the game's own options)");
        GameOptions* o = options_->state() ? options_.get() : nullptr;
        if (!o) {
            rows_.info(options_->why(), "");
            return;
        }
        rows_.pick("Active steering", {{"off", "Not used"}, {"on", "Helps against spins"}}, o->active_steering(p) ? "on" : "off",
                   [o, p](const std::string& v) { o->set_active_steering(p, v == "on"); });
        rows_.pick("Steering type (GT FORCE, Driving Force)", {{"AMATEUR", "Amateur"}, {"PROFESSIONAL", "Professional"}, {"SIMULATION", "Simulation"}},
                   o->steering_type(p), [o, p](const std::string& v) { o->set_steering_type(p, v); });
        rows_.pick("Power assist (Driving Force Pro)", {{"off", "None"}, {"on", "Assisted"}}, o->power_assist(p) ? "on" : "off",
                   [o, p](const std::string& v) { o->set_power_assist(p, v == "on"); });
        rows_.pick("Force strength (Driving Force Pro)", {{"0", "Weak"}, {"1", "Strong"}}, o->force_strength(p) > 0 ? "1" : "0",
                   [o, p](const std::string& v) { o->set_force_strength(p, v == "1" ? 1 : 0); });
    }

    static Binding button(const char* label, PadButton b, bool menu = false) {
        Binding x;
        x.label = label, x.menu = menu;
        x.target.kind = PadTarget::Kind::Button, x.target.button = b;
        return x;
    }
    static Binding axis(const char* label, gt3r::InputSource::Half half) {
        Binding x;
        x.label = label;
        x.target.kind = PadTarget::Kind::Axis, x.target.axis = gt3r::PadAxis::LX, x.target.half = half;
        return x;
    }
    // A race pad axis, by the engine's name for it.
    static Binding axis(gt3r::InputSource::Half half, gt3r::PadAxis on) {
        Binding x;
        x.target.kind = PadTarget::Kind::Axis, x.target.axis = on, x.target.half = half;
        x.label = std::string(gt3r::race_action_name(x.target));
        return x;
    }

    std::vector<Binding> bindings(const gt3r::InputManager& in) const {
        const bool wheel = in.wheel_steering(player_);
        using Half = gt3r::InputSource::Half;
        std::vector<Binding> out{axis(Half::Full, gt3r::PadAxis::LX), axis(Half::Negative, gt3r::PadAxis::LX), axis(Half::Positive, gt3r::PadAxis::LX)};
        if (!wheel) {
            out.push_back(button("Steer left (digital)", PadButton::Left));
            out.push_back(button("Steer right (digital)", PadButton::Right));
        }
        for (const Binding& b : {button("Accelerate", PadButton::Cross), button("Brake", PadButton::Square), button("Handbrake", PadButton::Circle), button("Reverse", PadButton::Triangle)})
            out.push_back(b);
        // The nitrous (player_controls.h kNitrousControl): the engine's extra control, on every device.
        Binding nitrous;
        nitrous.label = "Nitrous", nitrous.target = gt3r::extra_control(input::kNitrousControl);
        if (wheel) {
            for (const Binding& b : {button("Right paddle", PadButton::R1), button("Left paddle", PadButton::L1), button("Lever: shift up", PadButton::R2), button("Lever: shift down", PadButton::L2),
                                     button("Change view", PadButton::Select, true), button("Look back (wheel's Down)", PadButton::Down), button("Ghost (wheel's Up)", PadButton::Up),
                                     button("Pause", PadButton::Start)})
                out.push_back(b);
            out.push_back(nitrous);
        } else {
            // The look round the car after Look back, as the shared engine's settings have it (gt3r::race_action_name): the
            // right stick on the whole axes, buttons and keys on Look left / right (RX's halves; behind is Look back's).
            // Look left / right lists its stick only, its halves having rows of their own; Look ahead / behind its halves too.
            using H = gt3r::InputSource::Half;
            Binding ahead = axis(H::Full, gt3r::PadAxis::RY);
            ahead.halves = true;
            for (const Binding& b : {button("Shift up", PadButton::R2), button("Shift down", PadButton::L2), button("Change view", PadButton::R1), button("Look back", PadButton::L1),
                                     axis(H::Full, gt3r::PadAxis::RX), ahead, axis(H::Negative, gt3r::PadAxis::RX), axis(H::Positive, gt3r::PadAxis::RX),
                                     nitrous, button("Driving line (license tests)", PadButton::Down), button("Ghost", PadButton::Up), button("Pause", PadButton::Start)})
                out.push_back(b);
        }
        return out;
    }

    bool tilt_bound(const gt3r::InputManager& in, const PadTarget& target) const {
        for (const gt3r::Binding& x : in.race_profile(player_).bindings)
            if (x.target == target && x.source.kind == gt3r::InputSource::Kind::Tilt) return true;
        return false;
    }

    std::array<std::string, 2> bound(const gt3r::InputManager& in, const Binding& b) const {
        std::array<std::string, 2> columns;
        const auto append = [&](gt3r::BindingSet set, const std::string& label) {
            auto& out = columns[set == gt3r::BindingSet::Keyboard ? 1 : 0];
            if (!out.empty()) out += ", ";
            out += label;
        };
        if (b.action >= 0) {
            for (const gt3r::Chord& c : in.actions(player_).of(gt3r::PadAction(b.action))) append(c.set(), in.describe(player_, c));
        } else {
            const gt3r::Profile& p = b.menu ? in.profile(player_) : in.race_profile(player_);
            // (under "original" the menu bindings, each on the race control it does: input::original_race_copy)
            const bool original = !b.menu && in.race_uses_menu_pad(player_) && !in.wheel_steering(player_);
            for (const gt3r::Binding& x : p.bindings)
                for (const gt3r::Binding& r : original ? input::original_race_copy(x) : std::vector<gt3r::Binding>{x})
                    if (r.target == b.target) append(gt3r::binding_set(r.source), in.describe(player_, r.source));
                    else if (b.halves && r.target.kind == PadTarget::Kind::Axis && r.target.axis == b.target.axis)
                        append(gt3r::binding_set(r.source), std::string(r.target.half == gt3r::InputSource::Half::Positive ? "+" : "-") + in.describe(player_, r.source));
        }
        for (auto& column : columns) if (column.empty()) column = "-";
        return columns;
    }

    void save(App& app) {
        input::save_config(app.input(), app.config());
        wheel_.save(app.config());
        app.save_config();
        changed_ = false;
    }

    int player_ = 0;
    bool to_game_ = false;                  // opened from the game's pages (the Options' controller pages): back goes to them
    std::string first_row_;                 // the row of the section the page was opened at, selected once the rows are there
    std::shared_ptr<GameOptions> options_;  // the game's own options shown here
    gt3r::MenuScroll meters_;
    PageQuestion confirm_;                 // Replace your custom bindings? (guard_edit)
    std::string message_;                   // a write of the saved game that failed
    std::string note_;                      // why the last input was not bound, for note_left_ seconds
    double note_left_ = 0;
    input::WheelSettings wheel_;
    PageRows rows_;
    std::vector<std::optional<Binding>> bound_; // per row: what it binds
    Binding target_;                            // being captured
    double capture_left_ = 0;                   // seconds before the capture gives up
    int chord_ = -1;
    bool replace_ = true, capturing_ = false, releasing_ = false, changed_ = false;
    double test_left_ = 0;
};

} // namespace

std::unique_ptr<Screen> make_controls_screen(App& app, int player, bool to_game, ControlsSection section, std::shared_ptr<GameOptions> options) {
    return std::make_unique<ControlsScreen>(app, std::clamp(player, 0, gt3r::InputManager::kMaxPlayers - 1), to_game, section, std::move(options));
}

} // namespace gt4r
