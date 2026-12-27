// 3D viewer: a list of models on the left, the selected one drawn with an orbit camera.
// GT4R_VIEWER="yaw=0.6,pitch=0.3,zoom=1,spin=0,full=1,lod=0,grid=0,wire=0,item=2" sets it up for
// pictures.

#include "gt4r/app/app.h"
#include "gt4r/app/page.h"

#include "base/log.h"
#include "render/camera.h"
#include "render/test_models.h"
#include "render/view3d.h"

#include <algorithm>
#include <optional>

namespace gt4r {

namespace {

namespace render = gt3r::render;
namespace scene = gt3r::scene;

class ModelViewerScreen : public Screen {
public:
    ModelViewerScreen(std::string title, std::vector<std::string> items, ModelLoader load, int initial)
        : title_(std::move(title)), items_(std::move(items)), load_(std::move(load)) {
        sel_ = std::clamp(initial, 0, std::max(0, int(items_.size()) - 1));
        apply_debug_state();
        list_.focus(sel_);
    }
    ~ModelViewerScreen() override {
        model_.reset();
        grid_.reset();
        view_.reset();
    }

    bool landscape_ui() const override { return !clean_; }

    void update(App& app, double dt) override {
        const auto& m = app.menu();
        const int n = int(items_.size());
        gt3r::PadState pad = app.input().pad(0);
        int action = -1;
        for (const auto& a : app.pointer())
            if (a.kind == gt3r::MenuAction::Kind::Click)
                if (const auto* h = buttons_.at(a.x, a.y)) action = h->id;
        if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) {
            if (!fullscreen_) return app.pop();
            fullscreen_ = false;
            list_.focus(sel_);
            return;
        }
        if (!fullscreen_) {
            if (n > 0) {
                list_.update(MenuInput{}, app.pointer(), dt, n);
                if (m.vertical()) list_.focus(std::clamp(list_.selected + m.vertical(), 0, n - 1));
                if (sel_ != list_.selected) settle_ = 0;
                sel_ = list_.selected;
            }
            using gt3r::PadAxis;
            pad.buttons = u16(pad.buttons & ~((1u << unsigned(PadButton::Up)) | (1u << unsigned(PadButton::Down)) |
                                              (1u << unsigned(PadButton::Left)) | (1u << unsigned(PadButton::Right))));
            pad.axes[size_t(PadAxis::LX)] = pad.axes[size_t(PadAxis::LY)] = 128;
            if ((m.pressed(PadButton::Cross) || action == Expand) && n > 0) {
                if (loaded_ != sel_) load(app, sel_);
                fullscreen_ = true;
            }
        } else if (action == Expand) {
            fullscreen_ = false;
            list_.focus(sel_);
        } else if (m.pressed(PadButton::Cross)) action = Spin;
        settle_ += dt;
        if (n > 0 && loaded_ != sel_ && settle_ > 0.25) load(app, sel_);
        if (action == Spin) camera_.turntable = !camera_.turntable;
        if (action == Wire || m.pressed(PadButton::Square)) options_.wire = render::WireMode((int(options_.wire) + 1) % 3);
        if (action == Detail || m.pressed(PadButton::Select)) {
            options_.lod = options_.lod >= max_lod_ ? -1 : options_.lod + 1;
            update_stats();
        }
        if (action == Grid || m.pressed(PadButton::L3)) show_grid_ = !show_grid_;
        camera_.update(pad, dt);
    }

    void on_event(App&, const SDL_Event& e) override {
        if (gt3r::menu_view_event(view_box_, e)) camera_.handle_event(e);
    }

    void render(App& app, Ui& ui) override {
        if (app.gpu() && !view_) view_ = std::make_unique<render::View3D>(*app.gpu());
        if (clean_) { // Only the model, over the whole window.
            if (view_ && model_) {
                std::vector<render::DrawItem> draw{{model_.get(), {}, -2}};
                view_->draw(ui.renderer(), {0, 0, ui.width(), ui.height()}, camera_, draw, options_);
            }
            return;
        }
        const auto s = ui.safe();
        const float w = std::clamp((s.w - 180) / 5, 48.0f, 78.0f), x = s.right() - 5 * w - 3;
        gt3r::UiRect back;
        gt3r::menu_header(ui, title_, {}, &back, fullscreen_ ? "List" : "Back", x);
        app.set_back_button(back);
        buttons_.clear();
        auto button = [&](int key, const char* name, bool on = false) {
            const gt3r::UiRect r{x + float(key) * w, s.y, w, ui.header_height()};
            gt3r::menu_button(ui, r, name, on);
            buttons_.add(r, key);
        };
        button(Spin, "Spin", camera_.turntable);
        button(Grid, "Grid", show_grid_);
        button(Wire, "Wire", int(options_.wire) != 0);
        button(Detail, "Detail", options_.lod >= 0);
        button(Expand, fullscreen_ ? "List" : "View");
        auto area = gt3r::menu_body(ui);
        if (!fullscreen_) {
            const float lw = std::clamp(area.w * 0.36f, 180.0f, 380.0f);
            list_.draw(ui, {area.x, area.y, lw, area.h}, int(items_.size()), [&](int i, gt3r::UiRect r, bool selected, bool pressed) {
                gt3r::menu_row(ui, r, items_[size_t(i)], {}, selected, false, true, pressed);
            });
            area.x += lw;
            area.w -= lw;
        }
        view_box_ = area;
        const SDL_FRect vr{area.x, area.y, area.w, area.h};
        if (view_ && model_) {
            std::vector<render::DrawItem> draw{{model_.get(), {}, -2}};
            if (show_grid_ && grid_) draw.push_back({grid_.get(), {}, -1, true});
            view_->draw(ui.renderer(), vr, camera_, draw, options_);
            draw_stats(ui, vr);
        } else {
            ui.fill(vr.x, vr.y, vr.w, vr.h, ui.palette().panel);
            const char* msg = !app.gpu() ? "3D rendering unavailable" : items_.empty() ? "Nothing to show" : "Loading...";
            ui.label(gt3r::inset(area, 10), error_.empty() ? msg : error_, 16, error_.empty() ? ui.palette().muted : colors::kBad, 0.5f);
        }
        ui.footer(fullscreen_ ? "{LStick} Orbit    {L1}/{R1} Zoom    {Cross} Spin    {Square} Wire    {Select} Detail    {Triangle} List"
                              : "{Up/Down} Select    {Cross} View    {Square} Wire    {L1}/{R1} Zoom    {Triangle} Back");
    }

private:
    void apply_debug_state() {
        const char* env = SDL_getenv("GT4R_VIEWER");
        if (!env) return;
        const std::string s = env;
        for (size_t pos = 0; pos < s.size();) {
            size_t end = s.find(',', pos);
            if (end == std::string::npos) end = s.size();
            const std::string kv = s.substr(pos, end - pos);
            pos = end + 1;
            const size_t eq = kv.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = kv.substr(0, eq);
            const float v = std::strtof(kv.c_str() + eq + 1, nullptr);
            if (k == "clean") clean_ = v != 0, fullscreen_ = fullscreen_ || clean_;
            else if (k == "item") sel_ = std::clamp(int(v), 0, std::max(0, int(items_.size()) - 1));
            else if (k == "wire") options_.wire = render::WireMode(std::clamp(int(v), 0, 2));
            else if (k == "lod") debug_lod_ = int(v);
            else if (k == "full") fullscreen_ = v != 0;
            else if (k == "yaw") debug_yaw_ = v;
            else if (k == "pitch") debug_pitch_ = v;
            else if (k == "zoom") debug_zoom_ = v;
            else if (k == "spin") camera_.turntable = v != 0;
            else if (k == "grid") show_grid_ = v != 0;
        }
    }

    void draw_stats(Ui& ui, const SDL_FRect& vr) {
        char line[160];
        char lod[16];
        if (options_.lod < 0) std::snprintf(lod, sizeof(lod), "all");
        else std::snprintf(lod, sizeof(lod), "%d of %d", options_.lod, max_lod_);
        std::snprintf(line, sizeof(line), "%zu meshes  %zu vertices  %zu triangles  %zu textures  detail level %s", stats_.meshes,
                      stats_.vertices, stats_.triangles, stats_.textures, lod);
        const float y = vr.y + vr.h - 24;
        ui.fill(vr.x, y, vr.w, 24, Color{10, 11, 14, 178});
        ui.label({vr.x + 10, y, vr.w - 20, 24}, line, 14, ui.palette().ink);
    }

    void update_stats() {
        const size_t i = size_t(options_.lod + 1);
        stats_ = i < lod_stats_.size() ? lod_stats_[i] : render::ModelStats{};
    }

    void load(App& app, int index) {
        loaded_ = index;
        settle_ = 0;
        error_.clear();
        model_.reset();
        grid_.reset();
        stats_ = {};
        lod_stats_.clear();
        try {
            scene::Model model = load_(app, size_t(index));
            model.compute_bounds();
            lod_stats_.push_back(render::model_stats(model, -1));
            max_lod_ = lod_stats_[0].max_lod;
            for (int l = 0; l <= max_lod_; ++l) lod_stats_.push_back(render::model_stats(model, l));
            if (options_.lod > max_lod_) options_.lod = 0;
            camera_.frame(model.bounds_min, model.bounds_max);
            if (debug_lod_ != -2) options_.lod = std::min(debug_lod_, max_lod_);
            if (debug_yaw_) camera_.yaw = *debug_yaw_;
            if (debug_pitch_) camera_.pitch = *debug_pitch_;
            if (debug_zoom_) camera_.distance *= *debug_zoom_;
            update_stats();
            if (app.gpu()) {
                model_ = std::make_unique<render::GpuModel>(*app.gpu(), model, false, true);
                const scene::Model grid = render::make_ground_grid(model.bounds_min, model.bounds_max);
                grid_ = std::make_unique<render::GpuModel>(*app.gpu(), grid);
            }
            LOG_INFO("Viewer: loaded '%s' (%zu meshes, %zu vertices, %zu triangles, %zu textures)", items_[size_t(index)].c_str(),
                     stats_.meshes, stats_.vertices, stats_.triangles, stats_.textures);
        } catch (const std::exception& e) {
            error_ = e.what();
            LOG_WARN("Viewer: could not load '%s': %s", items_[size_t(index)].c_str(), e.what());
        }
    }

    std::string title_;
    std::vector<std::string> items_;
    ModelLoader load_;
    enum { Spin, Grid, Wire, Detail, Expand };
    gt3r::HitList buttons_;
    gt3r::MenuList list_;
    gt3r::UiRect view_box_{};
    int sel_ = 0, loaded_ = -1, max_lod_ = 0;
    double settle_ = 1.0; // load the first item at once
    bool fullscreen_ = false, show_grid_ = true, clean_ = false;
    std::string error_;
    int debug_lod_ = -2;
    std::optional<float> debug_yaw_, debug_pitch_, debug_zoom_;
    render::ModelStats stats_;
    std::vector<render::ModelStats> lod_stats_; // [0] = all levels, [1 + n] = level n
    render::OrbitCamera camera_;
    render::DrawOptions options_;
    std::unique_ptr<render::View3D> view_;
    std::unique_ptr<render::GpuModel> model_, grid_;
};

} // namespace

std::unique_ptr<Screen> make_model_viewer(std::string title, std::vector<std::string> items, ModelLoader load, int initial) {
    return std::make_unique<ModelViewerScreen>(std::move(title), std::move(items), std::move(load), initial);
}

} // namespace gt4r
