// The free photo mode (app/race_free_photo.h).

#include "gt4r/app/race_free_photo.h"

#include "base/file.h"
#include "base/log.h"
#include "formats/png_writer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace gt4r {

namespace {

namespace race3 = gt3r::race;
namespace render = gt3r::render;
using gt3r::PadAxis;
using gt3r::PadState;
using gt3r::TouchAction;
using gt3r::TouchControls;
using gt3r::TouchGesture;
using gt3r::TouchLayout;

constexpr float kDeadZone = 0.15f;

float stick(const PadState& p, PadAxis a) {
    const float v = p.axis_f(a);
    return std::fabs(v) < kDeadZone ? 0.0f : (v - std::copysign(kDeadZone, v)) / (1 - kDeadZone);
}

// The pad's part (Triangle held: L1 / R1 roll instead of zooming), and the touch roll buttons'.
race3::PhotoInput photo_input(const PadState& p, const TouchControls& touch, bool fast) {
    race3::PhotoInput in;
    in.move_x = stick(p, PadAxis::LX);
    in.move_y = -stick(p, PadAxis::LY); // (the stick's up is 0)
    in.turn_x = stick(p, PadAxis::RX);
    in.turn_y = -stick(p, PadAxis::RY);
    in.rise = (p.down(PadButton::R2) ? 1.0f : 0.0f) - (p.down(PadButton::L2) ? 1.0f : 0.0f);
    const float lr = (p.down(PadButton::R1) ? 1.0f : 0.0f) - (p.down(PadButton::L1) ? 1.0f : 0.0f);
    (p.down(PadButton::Triangle) ? in.roll : in.zoom) = lr;
    in.roll += (touch.action_held(TouchAction::RollRight) ? 1.0f : 0.0f) - (touch.action_held(TouchAction::RollLeft) ? 1.0f : 0.0f);
    in.roll = std::clamp(in.roll, -1.0f, 1.0f);
    in.fast = fast;
    return in;
}

std::string shutter_name(int i) { return "1/" + std::to_string(race3::kShutterDenominators[i]) + " s"; }

std::string fstop_name(int i) {
    char b[16];
    std::snprintf(b, sizeof b, "f/%g", double(race3::kFStops[i]));
    return b;
}

// A line `t` units thick.
void thick_line(SDL_Renderer* r, float x0, float y0, float x1, float y1, float t, Color c) {
    const float dx = x1 - x0, dy = y1 - y0, len = std::hypot(dx, dy);
    if (len < 1e-4f) return;
    const float nx = -dy / len * t / 2, ny = dx / len * t / 2, ex = dx / len * t / 2, ey = dy / len * t / 2;
    const SDL_FColor fc{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f};
    const SDL_Vertex v[4] = {{{x0 + nx - ex, y0 + ny - ey}, fc, {0, 0}},
                             {{x0 - nx - ex, y0 - ny - ey}, fc, {0, 0}},
                             {{x1 - nx + ex, y1 - ny + ey}, fc, {0, 0}},
                             {{x1 + nx + ex, y1 + ny + ey}, fc, {0, 0}}};
    const int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(r, nullptr, v, 4, idx, 6);
}

// A rounded corner bracket of the viewfinder: arms `arm` long from the corner (`sx`, `sy` the way each runs), rounded at `rad`.
void bracket(SDL_Renderer* r, float x, float y, float sx, float sy, float arm, float rad, float t, Color c) {
    thick_line(r, x + sx * rad, y, x + sx * arm, y, t, c);
    thick_line(r, x, y + sy * rad, x, y + sy * arm, t, c);
    const float cx = x + sx * rad, cy = y + sy * rad;
    constexpr int kSteps = 6;
    for (int i = 0; i < kSteps; ++i) {
        const float a0 = 1.5707964f * float(i) / kSteps, a1 = 1.5707964f * float(i + 1) / kSteps;
        thick_line(r, cx - sx * rad * std::cos(a0), cy - sy * rad * std::sin(a0), cx - sx * rad * std::cos(a1), cy - sy * rad * std::sin(a1), t, c);
    }
}

render::Vec3 position(const render::Mat4& m) { return {m.at(0, 3), m.at(1, 3), m.at(2, 3)}; }

} // namespace

RaceFreePhoto::RaceFreePhoto(App& app, Race race, const race::ViewPose& from) : race_(std::move(race)) {
    buttons_ = app.input().pad(0).buttons; // (a button held on the way in is no press)
    const Vec3 car = position(race_.car_matrix(race_.followed, 0));
    // From an on-board view the camera would start inside the car, whose body it draws: behind and above the car instead, looking
    // at it along the view's heading.
    Vec3 eye = from.eye;
    Mat4 view = from.view;
    if (from.on_board || from.body_hidden) {
        Vec3 fwd{-view.at(2, 0), 0, -view.at(2, 2)};
        const float len = render::length(fwd);
        fwd = len > 1e-3f ? fwd * (1.0f / len) : Vec3{0, 0, 1};
        eye = car - fwd * 7.0f + Vec3{0, 2.2f, 0};
        view = render::look_at(eye, car + Vec3{0, 0.6f, 0}, {0, 1, 0});
    }
    camera_.begin(eye, view, from.fovy(), car);
    camera_.set_ground(race_.ground);
    target_ = race_.followed;
    resolve_follow(); // (no focus yet: Roadside stays put, Fixed to car rides the followed car)
    LOG_INFO("Photo mode: on");
}

RaceFreePhoto::~RaceFreePhoto() {
    if (race_.world) race_.world->release_accumulation(); // (its picture-sized target too)
    LOG_INFO("Photo mode: off");
}

float RaceFreePhoto::focus_distance() const {
    return focus_ ? *focus_ : render::length(position(race_.car_matrix(race_.followed, 0)) - camera_.eye());
}

float RaceFreePhoto::frame_aspect() const {
    return frame_.w > 0 && frame_.h > 0 ? frame_.w / frame_.h : race3::photo_frame_ratio(aspect_, orientation_);
}

float RaceFreePhoto::focal_mm() const { return race3::photo_focal_mm(camera_.fovy(), frame_aspect()); }

bool RaceFreePhoto::finished() const { return camera_.still() && race_.world && race_.world->accumulated() >= race3::kPhotoSamples; }

// A pose whose picture `aspect` wide is the camera's vertical angle high (ViewPose keeps a 4:3 width on a narrower picture).
race::ViewPose RaceFreePhoto::pose(const Vec3& eye, const Mat4& view, float aspect) const {
    race::ViewPose p;
    p.eye = eye, p.view = view;
    const float t = std::tan(camera_.fovy() * 0.5f);
    p.fov = 2 * std::atan(aspect >= 4.0f / 3.0f ? t / 0.75f : t * std::max(aspect, 0.1f));
    p.near = race::kScreenNear;
    p.focus = focus_distance();
    return p;
}

void RaceFreePhoto::resolve_follow() {
    const race3::PhotoMode mode = race3::photo_follow_mode(camera_.follow(), focus_car_ >= 0);
    const int target = focus_car_ >= 0 ? focus_car_ : race_.followed;
    if (mode == mode_ && target == target_) return;
    mode_ = mode, target_ = target;
}

void RaceFreePhoto::focus() {
    const std::optional<std::pair<float, int>> hit = race_.hit ? race_.hit(camera_.eye(), camera_.forward(), 2000.0f) : std::nullopt;
    if (!hit) {
        say("Nothing under the crosshair to focus on");
        return;
    }
    focus_ = hit->first, focus_car_ = hit->second;
    resolve_follow();
    camera_.wake(), save_ = false; // (a new photo, focused there)
    focus_flash_ = kFocusFlashTime;
    char t[48];
    std::snprintf(t, sizeof t, "Focus %.1f m%s", double(hit->first), hit->second >= 0 ? " (a car)" : "");
    say(t);
}

float RaceFreePhoto::ui_alpha(App& app) const {
    const TouchControls& tc = app.touch_controls();
    if (tc.visible() && tc.layout() == TouchLayout::Photo) return std::clamp(tc.alpha(), 0.0f, 1.0f);
    return legend_ && (!finished() || input_idle_ < kLegendIdleHide) ? 1.0f : 0.0f;
}

void RaceFreePhoto::update(App& app, const MenuInput& m, double dt) {
    TouchControls& touch = app.touch_controls();
    message_time_ = std::max(0.0, message_time_ - dt);
    if (m.pressed(PadButton::Circle) || m.pressed(PadButton::Select)) { // (Select: out, as it came in from a replay)
        closed_ = true;
        return;
    }
    // The pad's own buttons for the D-pad, L3 and Select, not the menus': those count the left stick as a D-pad too.
    const u16 buttons = app.input().pad(0).buttons, edge = u16(buttons & ~buttons_), let_go = u16(buttons_ & ~buttons);
    buttons_ = buttons;
    auto pressed = [&](PadButton b) { return (edge & (1u << unsigned(b))) != 0; };
    auto down = [&](PadButton b) { return (buttons & (1u << unsigned(b))) != 0; };
    // Triangle: held with L1 / R1 it rolls; held with the D-pad's Right it asks for the video export (video_asked: the screen's,
    // nothing of the camera changed); pressed and let go alone it goes back as Circle does.
    video_asked_ = false;
    if (pressed(PadButton::Triangle)) triangle_rolled_ = false;
    if (down(PadButton::Triangle) && (down(PadButton::L1) || down(PadButton::R1))) triangle_rolled_ = true;
    if (down(PadButton::Triangle) && pressed(PadButton::Right)) triangle_rolled_ = video_asked_ = true;
    if (down(PadButton::Triangle) && (down(PadButton::Up) || down(PadButton::Down) || down(PadButton::Left) || down(PadButton::Right)))
        triangle_rolled_ = true; // (the D-pad with it: not a going back)
    if ((let_go & (1u << unsigned(PadButton::Triangle))) && !triangle_rolled_) {
        closed_ = true;
        return;
    }
    if (pressed(PadButton::L3)) {
        fast_ = !fast_;
        say(fast_ ? "Fast move on" : "Fast move off");
    }
    // The camera menu: Start / MENU shows or hides it; Up / Down its row, Left / Right the row's value (touch: < and >).
    if (pressed(PadButton::Start) || touch.action_pressed(TouchAction::PhotoMenu)) menu_ = !menu_;
    int step[kMenuRows] = {};
    for (int i = 0; i < kMenuRows; ++i)
        step[i] = touch.action_pressed(gt3r::kPhotoMenuActions[i][1]) ? 1 : touch.action_pressed(gt3r::kPhotoMenuActions[i][0]) ? -1 : 0;
    if (menu_ && !down(PadButton::Triangle)) { // (Triangle held: the D-pad is the video export's, not the menu's)
        if (pressed(PadButton::Down)) menu_row_ = (menu_row_ + 1) % kMenuRows;
        if (pressed(PadButton::Up)) menu_row_ = (menu_row_ + kMenuRows - 1) % kMenuRows;
        step[menu_row_] += pressed(PadButton::Right) ? 1 : pressed(PadButton::Left) ? -1 : 0;
    }
    auto cycle = [](auto v, int dir, int n) { return decltype(v)(((int(v) + dir) % n + n) % n); };
    if (step[0]) camera_.step_follow(step[0]), resolve_follow();
    if (step[1]) camera_.step_shutter(step[1]);
    if (step[2]) fstop_ = std::clamp(fstop_ + step[2], 0, race3::kFStopCount - 1), camera_.wake();
    if (step[3]) aspect_ = cycle(aspect_, step[3], int(race3::PhotoAspect::Count)), camera_.wake();
    if (step[4]) orientation_ = cycle(orientation_, step[4], int(race3::PhotoOrientation::Count)), camera_.wake();
    if (step[5]) grid_ = cycle(grid_, step[5], int(race3::PhotoGrid::Count)); // (over it only)
    if (step[0] || step[1] || step[2] || step[3] || step[4]) save_ = false;
    touch.set_photo_menu(menu_, menu_values());
    // Touch: a finger on the open screen drags the view with it, two pinch the zoom.
    const TouchGesture g = touch.take_gesture();
    const float per_unit = camera_.fovy() / std::max(1.0f, ui_height_);
    bool moved = g.any() && camera_.aim(g.drag_x * per_unit, g.drag_y * per_unit, g.pinch);
    moved = camera_.update(photo_input(app.input().pad(0), touch, fast_), dt) || moved;
    if (moved) save_ = false; // (a new photo: saved only when asked again)
    // Autofocus: Square (touch: the crosshair) held kFocusHold seconds focuses, once a hold.
    if (down(PadButton::Square) || touch.action_held(TouchAction::Focus)) {
        const bool was_short = focus_hold_ < kFocusHold;
        focus_hold_ += dt;
        if (was_short && focus_hold_ >= kFocusHold) focus();
    } else {
        focus_hold_ = 0;
    }
    focus_flash_ = std::max(0.0, focus_flash_ - dt);
    if (m.pressed(PadButton::Cross)) {
        save_ = true;
        if (!finished()) say("The photo is saved when it is finished");
    }
    // The camera menu hides once the photo is finished and nothing has been pressed for a while (touch: the controls fade with it).
    input_idle_ = edge != 0 || moved || g.any() ? 0.0 : input_idle_ + dt;
    const bool touch_shown = touch.visible() && touch.layout() == TouchLayout::Photo;
    if (menu_ && !touch_shown && finished() && input_idle_ >= kMenuIdleHide) menu_ = false;
}

void RaceFreePhoto::render(App& app, Ui& ui, const SDL_FRect& screen) {
    using A = render::DrawOptions::Accumulate;
    ui_height_ = ui.height();
    // The frame: the menu's aspect and orientation, the largest that fits, centred, black round it.
    const float want = race3::photo_frame_ratio(aspect_, orientation_);
    SDL_FRect f = screen;
    if (screen.w > screen.h * want) f.w = screen.h * want, f.x = screen.x + (screen.w - f.w) / 2;
    else f.h = screen.w / want, f.y = screen.y + (screen.h - f.h) / 2;
    ui.fill(screen.x, screen.y, screen.w, screen.h, Color{0, 0, 0, 255});
    frame_ = f;
    const float aspect = f.w / std::max(f.h, 1.0f);

    RaceWorld::Lens lens;
    lens.photo_lists = false, lens.photo_map = false; // (the race's own lists and reflections: a frame a picture, as the replay's)
    lens.full_detail = true;
    float t = 0;
    int opened = 0;
    Vec3 eye = camera_.eye();
    Mat4 view = camera_.view();
    if (!camera_.still()) {
        race_.world->reset_accumulation(); // (moving: a new photo once it stops)
    } else if (race_.world->accumulated() >= race3::kPhotoSamples) {
        lens.accumulate = A::Show;
    } else {
        lens.accumulate = A::Add;
        const float length = camera_.shutter_seconds() * 60.0f; // (in steps)
        const race3::PhotoShutter sh = race3::photo_shutter(0, length, race_.earliest);
        const race3::PhotoSample s = race3::photo_sample(race_.world->accumulated(), race3::kPhotoSamples, sh);
        t = s.t, opened = int(std::lround(std::max(0.0f, t - sh.open)));
        // The camera at the render's time by the mode, then through the render's point of the lens.
        race3::PhotoView v{eye, view};
        if (mode_ != race3::PhotoMode::Free) v = race3::photo_view(mode_, eye, view, race_.car_matrix(target_, 0), race_.car_matrix(target_, t));
        const float r = race3::photo_aperture_radius(focal_mm(), race3::kFStops[fstop_]);
        const race3::PhotoLens l = race3::photo_lens(v.eye, v.view, s.lens_x * r, s.lens_y * r, focus_distance());
        eye = l.eye, view = l.view;
        lens.after = l.shear;
        lens.jitter_x = s.dx, lens.jitter_y = s.dy;
        RaceWorld::soft_points(lens, race_.world->accumulated()); // (the wet road's gloss, the shadows' light, the smoke's depth)
    }
    race_.draw(ui, f, pose(eye, view, aspect), lens, t, opened);
    if (save_ && finished()) save(app); // (the mean just drawn)
    draw_finder(app, ui, f);
}

void RaceFreePhoto::save(App& app) {
    save_ = false;
    std::vector<u32> px;
    int w = 0, h = 0;
    if (!race_.world->read_picture(px, w, h)) {
        say("Could not save the photo");
        return;
    }
    const std::string dir = app.data_dir() + "screenshots";
    SDL_CreateDirectory(dir.c_str());
    char stamp[40];
    const std::time_t now = std::time(nullptr);
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H.%M.%S", std::localtime(&now));
    std::string path = dir + "/GT4R photo " + stamp + ".png";
    for (int n = 2; gt3r::host_path_exists(path); ++n) path = dir + "/GT4R photo " + stamp + " (" + std::to_string(n) + ").png";
    if (gt3r::write_host_file(path, gt3r::encode_png(u32(w), u32(h), px))) {
        LOG_INFO("Photo saved: %s (%dx%d)", path.c_str(), w, h);
        say("Photo saved");
    } else {
        say("Could not save the photo");
    }
}

std::vector<std::string> RaceFreePhoto::menu_values() const {
    return {race3::photo_follow_name(camera_.follow()), shutter_name(camera_.shutter()), fstop_name(fstop_), race3::photo_aspect_name(aspect_),
            race3::photo_orientation_name(orientation_), race3::photo_grid_name(grid_)};
}

std::string RaceFreePhoto::status() const {
    std::string s = race3::photo_follow_name(camera_.follow());
    s += ", " + shutter_name(camera_.shutter()) + ", " + fstop_name(fstop_);
    char mm[16];
    std::snprintf(mm, sizeof mm, " %.0f mm", double(focal_mm()));
    s += mm;
    s += ", " + std::string(race3::photo_aspect_name(aspect_));
    if (orientation_ == race3::PhotoOrientation::Portrait) s += " portrait";
    if (focus_) {
        char b[24];
        std::snprintf(b, sizeof b, ", focus %.1f m", double(*focus_));
        s += b;
    }
    if (fast_) s += ", fast";
    return s;
}

void RaceFreePhoto::draw_finder(App& app, Ui& ui, const SDL_FRect& fr) {
    const float W = ui.width(), H = ui.height();
    const TouchControls& tc = app.touch_controls();
    const bool touch = tc.visible() && tc.layout() == TouchLayout::Photo;
    const bool done = finished();
    SDL_Renderer* r = ui.renderer();
    // The viewfinder: rounded brackets round the frame's middle quarter and the focus point in its centre, and the grid; gone once
    // the photo is finished (touch: as the controls fade).
    const float cross_a = touch ? std::max(tc.alpha(), focus_flash_ > 0 ? 1.0f : 0.0f) : done && focus_flash_ <= 0 ? 0.0f : 1.0f;
    if (cross_a > 0 && grid_ != race3::PhotoGrid::Off)
        for (const auto& l : race3::photo_grid_lines(grid_, fr.w / std::max(fr.h, 1.0f)))
            thick_line(r, fr.x + l[0] * fr.w, fr.y + l[1] * fr.h, fr.x + l[2] * fr.w, fr.y + l[3] * fr.h, 0.6f, Color{240, 242, 246, u8(150 * cross_a)});
    if (cross_a > 0) {
        const float cx = fr.x + fr.w / 2, cy = fr.y + fr.h / 2, cr = 10, plus = 4.5f;
        const float bw = fr.w / 2, bh = fr.h / 2, arm = std::min(bw, bh) * 0.22f, rad = arm * 0.35f;
        const float x0 = cx - bw / 2, x1 = cx + bw / 2, y0 = cy - bh / 2, y1 = cy + bh / 2;
        // Focused: the marks red, on and off kFocusFlashes times.
        const double flashed = kFocusFlashTime - focus_flash_, period = kFocusFlashTime / kFocusFlashes;
        const bool red = focus_flash_ > 0 && std::fmod(flashed, period) < period / 2;
        const Color lite = red ? Color{235, 40, 40, u8(255 * cross_a)} : Color{240, 242, 246, u8(230 * cross_a)};
        constexpr float kLine = 1.2f;
        bracket(r, x0, y0, 1, 1, arm, rad, kLine, lite);
        bracket(r, x1, y0, -1, 1, arm, rad, kLine, lite);
        bracket(r, x0, y1, 1, -1, arm, rad, kLine, lite);
        bracket(r, x1, y1, -1, -1, arm, rad, kLine, lite);
        constexpr int kSegs = 32;
        for (int i = 0; i < kSegs; ++i) {
            const float a0 = 6.2831853f * float(i) / kSegs, a1 = 6.2831853f * float(i + 1) / kSegs;
            thick_line(r, cx + cr * std::cos(a0), cy + cr * std::sin(a0), cx + cr * std::cos(a1), cy + cr * std::sin(a1), kLine, lite);
        }
        thick_line(r, cx - plus, cy, cx + plus, cy, kLine, lite);
        thick_line(r, cx, cy - plus, cx, cy + plus, kLine, lite);
    }
    // The camera menu (touch: the controls' own rows).
    if (menu_ && !touch) {
        static constexpr const char* kNames[kMenuRows] = {"Camera", "Shutter", "Aperture", "Aspect", "Orientation", "Grid"};
        const std::vector<std::string> values = menu_values();
        const float mw = 240, x = W / 2 - mw / 2, y = 14;
        ui.fill(x, y, mw, 26 + 18.0f * kMenuRows, Color{0, 0, 0, 170});
        ui.text(x + 8, y + 6, "CAMERA MENU   ({Start} hides)", colors::kAccent);
        for (int i = 0; i < kMenuRows; ++i) {
            const float ry = y + 24 + float(i) * 18;
            if (i == menu_row_) ui.fill(x + 4, ry - 3, mw - 8, 15, colors::kHighlight);
            ui.text(x + 8, ry, kNames[i], colors::kText);
            ui.text(x + 72, ry, "< " + values[size_t(i)] + " >", colors::kText);
        }
    }
    if (message_time_ > 0 && !message_.empty()) {
        const float w = std::ceil(Ui::text_width(message_)) + 16, y = menu_ && !touch ? 150.0f : 14.0f;
        ui.fill(W / 2 - w / 2, y, w, 18, Color{0, 0, 0, 170});
        ui.text(W / 2 - w / 2 + 8, y + 5, message_, colors::kText);
    }
    // While the photo builds, a line along the bottom shows how far it has come.
    const int n = std::min(race_.world->accumulated(), race3::kPhotoSamples);
    const bool building = camera_.still() && n < race3::kPhotoSamples;
    if (building) ui.fill(0, H - 3, W * float(n) / float(race3::kPhotoSamples), 3, colors::kAccent);
    const bool legend = legend_ && (!done || input_idle_ < kLegendIdleHide);
    if (legend) {
        const std::string head = "PHOTO MODE   " + status();
        const char* l1 = touch ? "Stick move   Drag aim   Pinch zoom   Hold crosshair focus"
                               : "{LStick} move ({L3} fast)   {RStick} turn   {L2}/{R2} height   {L1}/{R1} zoom   {Triangle}+{L1}/{R1} roll";
        const char* l2 = touch ? "UP/DOWN height   ROLL   MENU camera, shutter   SAVE   BACK"
                               : "Hold {Square} focus   {Start} camera menu   {Cross} save   {Select}/{Circle} exit";
        const float w = std::ceil(std::max({Ui::text_width(l1), Ui::text_width(l2), Ui::text_width(head)})) + 16;
        const float top = H - (touch ? 58.0f : 66.0f); // (on a touch screen between the stick and UP / DOWN, under the finder)
        ui.fill(W / 2 - w / 2, top, w, 54, Color{0, 0, 0, 170});
        ui.text(W / 2 - w / 2 + 8, top + 5, head, colors::kAccent);
        ui.text(W / 2 - w / 2 + 8, top + 23, l1, colors::kText);
        ui.text(W / 2 - w / 2 + 8, top + 41, l2, colors::kText);
        return;
    }
    if (building) { // what this photo took from the crosshair
        std::string what = mode_ == race3::PhotoMode::Pan ? "Panning with the car" : mode_ == race3::PhotoMode::Fixed ? "Fixed to the car" : "Still camera";
        if (focus_) {
            char b[32];
            std::snprintf(b, sizeof b, ", focus %.1f m", double(*focus_));
            what += b;
        }
        const float w = std::ceil(Ui::text_width(what)) + 12, x = touch ? W / 2 - w / 2 : 8;
        ui.fill(x, H - 22, w, 16, Color{0, 0, 0, 120});
        ui.text(x + 6, H - 18, what, colors::kText);
    }
    if (touch) return;
    const std::string hint = !building && camera_.still() && !save_ ? "{Cross} save photo   {Start} camera menu" : "{Start} camera menu";
    const float w = std::ceil(Ui::text_width(hint)) + 16;
    ui.fill(W - w - 8, H - 26, w, 18, Color{0, 0, 0, 120});
    ui.text(W - w, H - 21, hint, colors::kText);
}

} // namespace gt4r
