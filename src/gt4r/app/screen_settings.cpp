// The app's settings: the display, the sound, the controls, the discs and saved games, the mods. The game's own Options keep the
// game's own settings (volumes, units, the race display, the picture, the aids, the button configurations). Kept in config.ini and
// applied at once, except where a row says when.

#include "gt4r/app/app.h"
#include "gt4r/app/car_picker.h"
#include "gt4r/campaign/campaign.h"
#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/db/mod_events.h"
#include "gt4r/formats/db/mod_makers.h"
#include "gt4r/app/app_identity.h"
#include "platform/device_test_process.h"
#include "gt4r/app/online.h"
#include "gt4r/app/screen_saves.h"
#include "gt4r/app/settings_vr.h"
#include "gt4r/app/page.h"
#include "gt4r/app/sound_editor.h"
#include "gt4r/app/presence.h"
#include "gt4r/app/text_field.h"
#include "gt4r/app/updates.h"
#include "gt4r/app/texture_dump.h"
#include "gt4r/input/player_controls.h"
#include "gt4r/settings/mod_files.h"
#include "disc/disc.h"
#include "formats/pcsx2_textures.h"
#include "race/custom_cameras.h"

#include "app/frame_rate_choices.h"
#include "app/overlay_settings.h"
#include "base/build_info.h"
#include "base/file.h"
#include "base/log.h"
#include "base/log_file.h"
#include "gt3r_version.h"
#include "gt4r_version.h"
#include "platform/document_tree.h"
#include "platform/music_folder.h"
#include "platform/render_scale.h"
#include "platform/user_files.h"
#include "render/mod_shaders.h"
#include "vfs/mod_archive.h"
#include "app/mod_browser.h"
#include "app/mod_settings_editor.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <map>
#include <set>
#include <thread>

namespace gt4r {

namespace {

namespace fs = std::filesystem;
using gt3r::UiRect;
using Pointer = gt3r::PointerInput::Action;

constexpr SDL_DialogFileFilter kZipFilters[] = {{"Mods (.zip)", "zip"}, {"All files", "*"}};
constexpr SDL_DialogFileFilter kCameraFilters[] = {{"Cameras (.ini)", "ini"}, {"All files", "*"}};

std::string count_text(size_t n, const char* one, const char* many) { return std::to_string(n) + " " + (n == 1 ? one : many); }

// Reading a mod's archive and unpacking it, off the app's thread.
class InstallJob {
public:
    enum class Stage { Reading, Planned, Installing, Done, Failed };
    InstallJob(std::string path, std::string mods_dir, std::string staging) : mods_dir_(std::move(mods_dir)), staging_(std::move(staging)) {
        thread_ = std::thread([this, path = std::move(path)] {
            zip_ = gt3r::ZipArchive::open(path, &error_);
            if (zip_) plan_ = gt3r::plan_mod_install(*zip_, gt3r::platform::picked_file_name(path), mods_dir_, &error_);
            stage_.store(plan_ ? Stage::Planned : Stage::Failed, std::memory_order_release);
        });
    }
    ~InstallJob() {
        if (thread_.joinable()) thread_.join();
    }
    void install() {
        thread_.join();
        stage_ = Stage::Installing;
        thread_ = std::thread([this] {
            const bool ok = gt3r::install_mod_archive(*zip_, *plan_, mods_dir_, staging_, &progress_, &error_);
            stage_.store(ok ? Stage::Done : Stage::Failed, std::memory_order_release);
        });
    }
    Stage stage() const { return stage_.load(std::memory_order_acquire); }
    const gt3r::ModArchivePlan& plan() const { return *plan_; } // from Planned on
    const std::string& error() const { return error_; }         // once Failed
    float progress() const {
        const u64 total = progress_.total;
        return total ? float(double(progress_.done) / double(total)) : 0.0f;
    }

private:
    std::string mods_dir_, staging_, error_;
    std::atomic<Stage> stage_{Stage::Reading};
    std::thread thread_;
    std::unique_ptr<gt3r::ZipArchive> zip_;
    std::optional<gt3r::ModArchivePlan> plan_;
    gt3r::ModInstallProgress progress_;
};

class SettingsScreen : public Screen {
    gt3r::FrameRateMenu frame_rates_;

public:
    enum Page { kDisplay, kAudio, kControls, kViews, kDisc, kMods, kTouch, kGameplay, kPages };
    static_assert(int(kDisplay) == kDisplayPage && int(kMods) == kModsPage && int(kDisc) == kDiscPage);

    SettingsScreen(App& app, int page, std::string install) : scripted_(app.scripted()), page_(std::clamp(page, 0, int(kPages) - 1)), install_(std::move(install)) {}

    bool landscape_ui() const override { return true; }
    bool menu_input_any_device() const override { return true; }
    // (nothing is taken in while a job reads the disc or the mods)
    bool takes_dropped_file(const std::string& path) const override { return dump_.running() || job_ || is_zip(path); }
    static bool is_zip(const std::string& path) { return path.size() > 4 && gt3r::to_lower(path.substr(path.size() - 4)) == ".zip"; }

    void on_event(App& app, const SDL_Event& e) override {
        if (editor_.active()) return editor_.event(e);
        if (browser_.active()) return browser_.event(e);
        if (name_field_.active()) return name_field_.event(e);
        if (!sub_page() && !rows_.choosing() && !question_.open() && !job_ && !dump_.running()) {
            const bool was_focused = sections_.focused;
            if (int d = sections_.key_event(e, app.menu())) return turn_by(app, d, sections_.focused);
            if (was_focused && !sections_.focused) rows_.reveal();
        }
        if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && is_zip(e.drop.data)) install(app, e.drop.data);
        // (back from a file manager: what was copied in or taken away)
        if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED) look_again_ = true;
    }

    void update(App& app, double seconds) override {
        if (editor_.active()) {
            const auto result = editor_.update(app.menu(), app.pointer(), app.menu_dt());
            if (result != gt3r::ModSettingsEditor::Result::Editing) {
                if (result == gt3r::ModSettingsEditor::Result::Saved && mod_.empty()) focus_mod_ = editor_.folder;
                if (!editor_.message.empty()) say(editor_.message, result == gt3r::ModSettingsEditor::Result::Failed);
                build(app);
            }
            return;
        }
        if (browser_.active()) {
            if (browser_.update(app.menu(), app.pointer(), app.menu_dt())) {
                app.rescan_mods(&browser_.scanned);
                build(app);
            }
            return;
        }
        if (editing_sound_) sound_editor_->update(seconds);
        if (!install_.empty()) {
            const std::string path = std::move(install_);
            install_.clear();
            install(app, path);
        }
        poll(app);
        poll_music_pick(app);
        poll_save_pick(app);
        poll_camera_file(app);
        if (name_field_.active()) return name_camera(app);
        if (look_again_ && !job_ && !dump_.running()) {
            look_again_ = false;
            discs_known_ = false;
            if (page_ == kMods) app.rescan_mods();
            if (page_ == kAudio) app.follow_music_folder(true); // (songs copied in meanwhile)
        }
        if (question_.open()) return question_.update(app);
        if (job_ && job_->stage() != InstallJob::Stage::Planned) return; // (unpacking: it waits)
        const MenuInput& m = app.menu();
        // (a benchmark run from here that ends with a result: its results page)
        const bool bench_running = app.device_test_status().running;
        if (bench_running_ && !bench_running && app.device_test_result()) open_bench_results();
        bench_running_ = bench_running;
        if (dump_.running()) {
            if (m.pressed(PadButton::Triangle)) dump_.cancel();
            for (const auto& a : app.pointer())
                if (a.kind == Pointer::Kind::Click && stop_.contains(a.x, a.y)) dump_.cancel();
            return;
        }
        build(app);
        if (rows_.choosing()) {
            rows_.update(app);
            return build(app);
        }
        if (!sub_page()) {
            const int next = sections_.input(app.pointer(), app.menu_dt());
            if (next >= 0 && next < (app.touch_ui() ? kPages : kTouch)) return turn_to(app, page_at(app, next));
        }
        if (m.pressed(PadButton::Triangle)) {
            back(app);
            return build(app); // (the page it came back to, drawn this frame)
        }
        if (!sub_page() && (m.pressed(PadButton::L1) || m.pressed(PadButton::R1)))
            return turn_by(app, m.pressed(PadButton::R1) ? 1 : -1, false);
        if (sections_.focused) {
            if (m.vertical()) return turn_by(app, m.vertical(), true);
            if (m.horizontal() > 0 || m.pressed(PadButton::Cross)) {
                sections_.focused = false;
                return rows_.reveal();
            }
            if (app.pointer().empty()) return;
            for (const Pointer& a : app.pointer())
                if (a.kind == Pointer::Kind::Click) sections_.focused = false;
        }
        if (m.pressed(PadButton::L2) && !selected_mod_.empty()) return configure_mod(app, selected_mod_);
        const PageRows::Done done = rows_.update(app);
        if (done.above && !sub_page()) sections_.focused = true;
        build(app);
    }

    void render(App& app, Ui& ui) override {
        if (editor_.active()) return editor_.draw(ui);
        if (browser_.active()) return browser_.draw(ui);
        if (name_field_.keyboard_open()) {
            page_header(app, ui, "SETTINGS", "Camera name");
            return name_field_.draw(ui);
        }
        const bool sub = sub_page();
        page_header(app, ui, sub ? page_title_ : "Settings", "GT4 Revisited " GT4R_VERSION,
                    sub ? kNames[page_] : "Back");
        UiRect area = gt3r::menu_body(ui);
        if (!sub) {
            const size_t count = app.touch_ui() ? kPages : (kPages - 1);
            const char* names[kPages];
            for (size_t i = 0; i < count; ++i) names[i] = kNames[page_at(app, int(i))];
            area = sections_.draw(ui, area, {names, count}, section(app));
        }
        if (name_field_.active()) area = gt3r::menu_message(ui, area, name_field_.text + "_");
        else if (editing_sound_ && !sound_editor_->message().empty())
            area = gt3r::menu_message(ui, area, sound_editor_->message(), sound_editor_->error());
        else if (!message_.empty()) area = gt3r::menu_message(ui, area, message_, message_bad_);
        else if (page_ == kMods && !editing_sound_ && mod_.empty() && app.vfs() && app.vfs()->mods().empty())
            area = gt3r::menu_message(ui, area, "No mods installed.");
        rows_.render(ui, area, !sections_.focused);
        std::string hint = sections_.focused ? "{Up/Down} Section   {Cross} Open" : rows_.hint();
        if (!sections_.focused && !selected_mod_.empty()) hint += "   {L2} Settings";
        const bool keyboard = Ui::prompts_keyboard() && !sub;
        const auto cycle = sub ? "" : keyboard ? "   {L1|Tab} Next section" : "   {L1} {R1} Section";
        ui.footer(hint + cycle + (keyboard && !sections_.focused ? "   {Triangle|Escape} Sections" : "   {Triangle} Back"));
        rows_.overlay(ui);
        if (job_ && (job_->stage() == InstallJob::Stage::Reading || job_->stage() == InstallJob::Stage::Installing)) work(ui, job_->stage() == InstallJob::Stage::Reading ? "Reading the archive" : "Installing", job_->progress());
        if (dump_.running()) work(ui, "Saving the textures (" + std::to_string(dump_.saved()) + ")", dump_.progress(), "{Triangle}: stop");
        if (question_.open()) question_.render(ui);
    }

private:
    static constexpr const char* kNames[kPages] = {"Display", "Audio", "Controls", "Views & replays", "Disc & saves", "Mods", "Touch", "Gameplay"};

    // Keep the public page numbers stable for launch shortcuts.
    static constexpr Page kTouchOrder[] = {kDisplay, kAudio, kControls, kGameplay, kTouch, kViews, kDisc, kMods};
    static constexpr Page kDesktopOrder[] = {kDisplay, kAudio, kControls, kGameplay, kViews, kDisc, kMods};
    int section(App& app) const {
        if (app.touch_ui()) {
            for (int i = 0; i < kPages; ++i)
                if (kTouchOrder[i] == page_) return i;
        } else {
            for (int i = 0; i < kPages - 1; ++i)
                if (kDesktopOrder[i] == page_) return i;
        }
        return 0;
    }

    // A sub-page (a camera's, the song list, the benchmark's results, a mod's): its own page under its tab, back one step to it.
    bool sub_page() const {
        return (page_ == kViews && camera_page_) || (page_ == kAudio && song_list_) || (page_ == kDisplay && bench_results_) ||
               (page_ == kMods && (editing_sound_ || !mod_.empty()));
    }

    static int page_at(App& app, int index) { return app.touch_ui() ? int(kTouchOrder[index]) : int(kDesktopOrder[index]); }
    void turn_by(App& app, int delta, bool keep_tabs) {
        const int count = app.touch_ui() ? kPages : (kPages - 1);
        turn_to(app, page_at(app, (section(app) + delta + count) % count), keep_tabs);
    }
    void turn_to(App& app, int page, bool keep_tabs = false) {
        if (page == page_) {
            sections_.focused = keep_tabs;
            return;
        }
        stop_preview(app);
        page_ = page, mod_.clear(), message_.clear(), song_list_ = false, bench_results_ = false, camera_page_ = 0;
        rows_.selected = 0, rows_.scroll.first = 0;
        sections_.focused = keep_tabs;
        look_again_ = page == kMods || page == kDisc;
        rows_.reveal();
        build(app);
    }
    void back(App& app) {
        if (editing_sound_) {
            if (sound_editor_->busy()) return;
            sound_editor_->stop();
            editing_sound_ = false;
            rows_.selected = list_row_, rows_.scroll.first = list_first_;
            return;
        }
        if (camera_page_) { // a camera's page: back to the list, at it
            select_camera_ = std::exchange(camera_page_, 0);
            return;
        }
        if (song_list_) { // (back at its row)
            song_list_ = false, rows_.selected = 0, rows_.scroll.first = 0, select_label_ = kSongListRow;
            return;
        }
        if (bench_results_) {
            bench_results_ = false, rows_.selected = 0, rows_.scroll.first = 0, select_label_ = kBenchRow;
            return;
        }
        if (!mod_.empty()) {
            focus_mod_ = mod_;
            mod_.clear(), message_.clear();
            rows_.selected = list_row_, rows_.scroll.first = list_first_;
            return;
        }
        stop_preview(app);
        app.pop();
    }
    void say(std::string text, bool bad = false) { message_ = std::move(text), message_bad_ = bad; }

    void work(Ui& ui, const std::string& what, float done, const char* hint = nullptr) {
        const auto& p = ui.palette();
        const auto s = ui.safe();
        const float w = std::min(390.0f, s.w - 20), h = hint ? 124.0f : 80.0f;
        const float x = s.x + (s.w - w) / 2, y = s.y + (s.h - h) / 2;
        ui.fill(0, 0, ui.width(), ui.height(), Color{0, 0, 0, 170});
        ui.fill(x, y, w, h, p.panel);
        ui.label({x + 15, y, w - 30, 48}, what, 17, p.ink);
        ui.bar(x + 15, y + 52, w - 30, 5, done, p.bright);
        if (hint) {
            stop_ = {x + w - 117, y + 69, 105, 48};
            gt3r::menu_button(ui, stop_, ui.touch() ? "Stop" : "{Triangle} Stop");
        }
    }

    void build(App& app) {
        rows_.rows.clear();
        page_title_.clear();
        selected_mod_.clear();
        pages(app);
        focus_mod_.clear();
        if (select_label_.empty()) return;
        for (size_t i = 0; i < rows_.rows.size(); ++i) // (back from a sub-page: the row that opened it)
            if (rows_.rows[i].label == select_label_) rows_.selected = int(i), rows_.scroll.keep(int(i), int(rows_.rows.size()), 16);
        select_label_.clear();
    }
    void pages(App& app) {
        switch (page_) {
        case kDisplay:
            if (bench_results_) return bench_results(app);
            return display(app), vr_display_rows(app, rows_); // (a headset's build: its rows first)
        case kAudio: return song_list_ ? song_list(app) : audio(app);
        case kControls: return controls(app);
        case kGameplay: return gameplay(app);
        case kTouch: return touch(app);
        case kViews: return views(app);
        case kDisc: return disc(app);
        default:
            if (editing_sound_) {
                page_title_ = "Car sound editor";
                return sound_editor_->build(app, rows_, question_);
            }
            // Both the list and a mod's details show counts, including for disabled mods after a rescan.
            if (app.vfs()) app.vfs()->list_textures();
            // Campaigns live outside the shared engine's list of add-ons.
            // Scan manifests once per change, including disabled packs.
            if (app.vfs() && app.disc() && mods_seen_ != app.mods_generation()) {
                campaigns_ = campaign::discover(app.vfs()->mods(), app.disc()->info());
                check_mod_formats(app);
                mods_seen_ = app.mods_generation();
            }
            return mod_.empty() ? mods(app) : mod(app);
        }
    }

    // --- Display ---

    void display(App& app) {
        App* a = &app;
        const settings::Video v = app.video();
        const auto set = [a](auto&& change) {
            settings::Video n = a->video();
            change(n);
            a->set_video(n);
        };
        if (!gt3r::platform::is_mobile()) // (phones and tablets: always the whole screen)
            rows_.choice("Screen", {"Window", "Full screen"}, v.fullscreen, [set](size_t i) { set([&](auto& n) { n.fullscreen = i == 1; }); });
        {
            using gt3r::platform::Aspect;
            static constexpr Aspect kShapes[] = {Aspect::Fill, Aspect::Wide, Aspect::Classic};
            const size_t at = v.aspect == Aspect::Wide ? 1 : v.aspect == Aspect::Classic ? 2 : 0;
            rows_.choice("Aspect ratio", {"Fill the screen", "16:9", "4:3"}, at, [set](size_t i) { set([&](auto& n) { n.aspect = kShapes[std::min<size_t>(i, 2)]; }); });
            // (Side by side needs a picture of 16:9 or wider: at 4:3 the halves are one above the other.)
            PageRow& r = rows_.choice("Two-player split", {"Top and bottom", "Side by side"}, v.split_side_by_side,
                                      [set](size_t i) { set([&](auto& n) { n.split_side_by_side = i == 1; }); });
            if (v.split_side_by_side && v.aspect == Aspect::Classic) r.tag = "top and bottom at 4:3";
        }
        // (for mods drawn for a TV that stretches the console's 4:3 picture to 16:9: their pictures drawn narrow, each drawn wider)
        {
            using settings::Stretch;
            static constexpr Stretch kWays[] = {Stretch::Automatic, Stretch::On, Stretch::Off};
            const size_t at = v.stretch_16_9 == Stretch::On ? 1 : v.stretch_16_9 == Stretch::Off ? 2 : 0;
            // (Automatic: on while an enabled mod has pictures drawn narrow for a TV that stretches the console's picture)
            const std::string automatic = app.stretches_16_9() && v.stretch_16_9 == Stretch::Automatic ? "Automatic, on for your mods" : "Automatic";
            rows_.choice("Stretch images to 16:9", {automatic, "On", "Off"}, at, [set](size_t i) { set([&](auto& n) { n.stretch_16_9 = kWays[std::min<size_t>(i, 2)]; }); });
        }
        rows_.choice("VSync", {"Lowest input delay", "No tearing"}, v.vsync, [set](size_t i) { set([&](auto& n) { n.vsync = i == 1; }); });
        auto rates = frame_rates_.choices(app.window(), v.frame_rate_target);
        rows_.choice("Frame rate target", std::move(rates.labels), rates.selected,
                     [set, targets = std::move(rates.targets)](size_t i) { set([&](auto& n) { n.frame_rate_target = targets.at(i); }); });
#if defined(SDL_PLATFORM_ANDROID) && !GT3R_XR
        // ([video] thermal: the frame rate stepped down as the device warms and back up as it cools; app/app_thermal.cpp)
        rows_.choice("Thermal control", {"Automatic", "Off"}, !v.thermal, [set](size_t i) { set([&](auto& n) { n.thermal = i == 0; }); });
#endif
        rows_.choice("Frame rate counter", {"Hidden", "Shown"}, v.show_fps, [set](size_t i) { set([&](auto& n) { n.show_fps = i == 1; }); });
        rows_.slider("Gamma", v.gamma, gt3r::render::kGammaMin, gt3r::render::kGammaMax, gt3r::render::kGammaStep,
                     [](float g) {
                         char b[32];
                         std::snprintf(b, sizeof b, "%.2f", double(g));
                         return std::string(b);
                     },
                     [set](float g) { set([&](auto& n) { n.gamma = gt3r::render::gamma_changes(g) ? g : 1.0f; }); });
        PageRow& gamma = rows_.rows.back();
        gamma.other = [set] { set([](auto& n) { n.gamma = 1.0f; }); }, gamma.other_hint = "Reset gamma";
        gamma.enabled = app.gpu() != nullptr;

        // The device test (app/device_test.cpp): what Automatic means on this device for anti-aliasing, tire smoke, car detail
        // and the 3D resolution, measured in a copy of the game.
        if (gt3r::platform::device_test_available()) {
            const App::DeviceTestStatus t = app.device_test_status();
            const std::string value = t.running ? "Running" : t.done ? "Done" : t.failed ? "Failed" : t.stopped ? "Stopped" : "Uses its own settings";
            const bool results = app.device_test_result() != nullptr;
            PageRow& r = rows_.action(kBenchRow, value, results ? "results" : "run", [this, &app, results] {
                if (results) open_bench_results();
                else app.start_device_test();
            });
            r.enabled = app.gpu() != nullptr && app.disc() && !t.running;
        }
        const std::vector<int> levels = app.gpu() ? app.gpu()->msaa_levels() : std::vector<int>{1, 2, 4, 8};
        const int in_use = app.gpu() ? app.gpu()->msaa() : app.msaa();
        const auto level_name = [](int n) { return n > 1 ? std::to_string(n) + "x MSAA" : std::string("None"); };
        // (Automatic names the level it draws: one the GPU lacks is the next lower, 2x is 4x: GpuContext::set_msaa)
        int automatic_msaa = std::atoi(app.automatic_value("msaa", std::to_string(gt3r::platform::default_msaa(gt3r::platform::is_mobile()))).c_str());
        const auto offers = [&levels](int n) { return std::find(levels.begin(), levels.end(), n) != levels.end(); };
        if (automatic_msaa == 2 && !offers(2) && offers(4)) automatic_msaa = 4;
        std::vector<std::string> names{""};
        size_t at = 0;
        int automatic_level = 1;
        for (size_t i = 0; i < levels.size(); ++i) {
            names.push_back(level_name(levels[i]));
            if (in_use >= levels[i]) at = i + 1;
            if (automatic_msaa >= levels[i]) automatic_level = levels[i];
        }
        names[0] = "Automatic (" + level_name(automatic_level) + ")";
        rows_.choice("Anti-aliasing", names, v.msaa ? at : 0, [set, levels](size_t i) {
            set([&](auto& n) { n.msaa = i ? std::optional<int>(levels[i - 1]) : std::nullopt; });
        }).enabled = app.gpu() != nullptr;
        static constexpr int kAniso[] = {1, 2, 4, 8, 16};
        const int aniso = app.gpu() ? app.gpu()->anisotropy() : v.anisotropy;
        at = 0;
        for (size_t i = 0; i < 5; ++i)
            if (aniso >= kAniso[i]) at = i;
        rows_.choice("Anisotropic filtering", {"None", "2x", "4x", "8x", "16x"}, at, [set](size_t i) { set([&](auto& n) { n.anisotropy = kAniso[i]; }); }).enabled =
            app.gpu() && app.gpu()->anisotropy_supported();
        rows_.choice("Texture compression", {"Off", "On"}, v.texture_compression,
                     [set](size_t i) { set([&](auto& n) { n.texture_compression = i == 1; }); })
            .enabled = app.gpu() && app.gpu()->texture_compression_supported();
        int pw = 0, ph = 0;
        SDL_GetWindowSizeInPixels(app.window(), &pw, &ph);
        const float automatic = gt3r::platform::auto_render_scale(pw, ph, gt3r::platform::is_mobile());
        const std::vector<settings::Resolution> sizes = settings::resolutions(automatic, v.dynamic_resolution ? std::max(automatic, gt3r::platform::dynamic_ceiling(pw, ph)) : automatic,
                                                                              gt3r::platform::supersample_limit(float(pw), float(ph)));
        names.clear();
        const auto [picture_w, picture_h] = settings::race_picture_pixels(v.aspect, pw, ph); // (a split screen's views share it)
        for (const settings::Resolution& r : sizes) names.push_back(settings::resolution_name(r, picture_w, picture_h)); // (its pixels beside the percent)
        rows_.choice("3D resolution", names, settings::resolution_index(sizes, v.render_scale), [set, sizes](size_t i) { set([&](auto& n) { n.render_scale = sizes[i].scale; }); }).enabled = app.gpu() != nullptr;
        std::string lowered = "Lowered when the GPU is too slow";
        if (const auto* d = app.dynamic_scale()) lowered += " (now " + settings::percent(d->scale()) + ")";
        rows_.choice("Dynamic resolution", {"Never lowered", lowered}, v.dynamic_resolution, [set](size_t i) { set([&](auto& n) { n.dynamic_resolution = i == 1; }); }).enabled = app.gpu() != nullptr;
        // The tire smoke on the courses whose data divides its picture: at the view's size (Full), or a quarter of its width and
        // height (Reduced).
        const bool smoke_smaller = settings::smaller_smoke(settings::SmokePicture::Automatic, app.automatic_value("smoke_picture", ""));
        const std::string smoke_auto = smoke_smaller ? "Automatic (Reduced)" : "Automatic (Full)";
        rows_.choice("Tire smoke quality", {smoke_auto, "Full", "Reduced"}, size_t(v.smoke_picture),
                     [set](size_t i) { set([&](auto& n) { n.smoke_picture = settings::SmokePicture(i); }); })
            .enabled = app.gpu() != nullptr;
        // The cars' reflections weighted per pixel or per triangle (render/car_reflections.h): the Automatic choice names what it
        // draws here, the tag what Per pixel draws where that is not per pixel now.
        {
            const bool mobile = gt3r::platform::is_mobile();
            const bool stencil = app.gpu() && app.gpu()->stencil(), supported = app.gpu() && app.gpu()->stencil_supported();
            PageRow& r = rows_.choice("Car reflection method", gt3r::render::car_reflections_choices(mobile, stencil, supported), size_t(v.car_reflections),
                                      [set](size_t i) { set([&](auto& n) { n.car_reflections = settings::CarReflections(i); }); });
            r.enabled = app.gpu() != nullptr;
            if (const std::string note = gt3r::render::car_reflections_note(v.car_reflections, mobile, stencil, supported); !note.empty()) r.tag = note;
        }
        // The course's solid scenery drawn grouped (less GPU and driver time on phones and tablets) or in the game's order.
        rows_.choice("Scenery draw order",
                     {gt3r::platform::is_mobile() ? "Automatic (grouped)" : "Automatic (original order)", "Grouped", "Original order"},
                     size_t(v.scenery_sort), [set](size_t i) { set([&](auto& n) { n.scenery_sort = settings::ScenerySort(i); }); })
            .enabled = app.gpu() != nullptr;
        // A mod course's rain, lightning and storm light (the shared engine's race/weather.h), from the next race: as the course
        // asks (Full), fewer raindrops (Reduced), or none of it (Off: no rain, flashes or thunder, the course's own light).
        rows_.choice("Weather effects",
                     {gt3r::platform::is_mobile() ? "Automatic (Reduced)" : "Automatic (Full)", "Full", "Reduced", "Off"},
                     size_t(v.weather_effects), [set](size_t i) { set([&](auto& n) { n.weather_effects = settings::WeatherEffects(i); }); })
            .enabled = app.gpu() != nullptr;
        rows_.choice("Cars and prizes in menus", {"640x448 (PS2)", "Match 3D resolution"}, v.sharp_menu_models, [set](size_t i) { set([&](auto& n) { n.sharp_menu_models = i == 1; }); }).enabled = app.gpu() != nullptr;
        // The car pages' floor reflection, stage shadow and Arcade backdrop: at the page's size with anti-aliasing (Enhanced), or
        // at most 640x480 without it, the console's size and look (Original).
        const std::string stage_auto = settings::smaller_menu_car_stage(settings::MenuCarStage::Automatic, gt3r::platform::is_mobile()) ? "Automatic (Original)" : "Automatic (Enhanced)";
        rows_.choice("Menu car reflections", {stage_auto, "Enhanced", "Original"}, size_t(v.menu_car_stage),
                     [set](size_t i) { set([&](auto& n) { n.menu_car_stage = settings::MenuCarStage(i); }); })
            .enabled = app.gpu() != nullptr;

        const std::string detail_auto = app.automatic_value("car_detail", "original");
        rows_.choice("Car detail in races", {detail_auto == "full" ? "Automatic (Full)" : detail_auto == "high" ? "Automatic (High)" : "Automatic (Original)", "Original", "High", "Full"},
                     v.car_detail ? size_t(*v.car_detail) + 1 : 0,
                     [set](size_t i) { set([&](auto& n) { n.car_detail = i ? std::optional(settings::CarDetail(i - 1)) : std::nullopt; }); });
        rows_.choice("Generate LODs for mod cars", {"Off", "On"}, v.generate_mod_lods,
                     [set](size_t i) { set([&](auto& n) { n.generate_mod_lods = i == 1; }); });
        rows_.choice("Draw distance in races", {"Original", "Unlimited"}, size_t(v.draw_distance),
                     [set](size_t i) { set([&](auto& n) { n.draw_distance = settings::DrawDistance(i); }); });
        rows_.choice("Showroom wheels in races", {"Off", "On"}, v.showroom_wheels, [set](size_t i) { set([&](auto& n) { n.showroom_wheels = i == 1; }); });
        {
            const bool active_vk = app.gpu() != nullptr && app.gpu()->cinema_supported();
            const bool chosen_non_vk = v.gpu == settings::Gpu::Gles || v.gpu == settings::Gpu::GlesDriver || v.gpu == settings::Gpu::Off;
            const bool cinema_ok = active_vk && !chosen_non_vk;
            const std::string note = !active_vk ? "needs Vulkan or Metal"
                                   : chosen_non_vk ? "not on OpenGL ES"
                                   : "";
            // (Automatic: the performance benchmark's for this device, else the default)
            const std::string ls_auto = app.automatic_value("lighting_shading", "original"), rt_auto = app.automatic_value("ray_tracing", "off");
            const char* ls_name = ls_auto == "full" ? "Automatic (Full)" : ls_auto == "hdr" ? "Automatic (HDR & bloom)" : "Automatic (Original)";
            const char* rt_name = rt_auto == "full" ? "Automatic (Full)" : rt_auto == "standard" ? "Automatic (Standard)" : rt_auto == "shadows" ? "Automatic (Shadows only)" : "Automatic (Off)";
            config_row(app, "Lighting & shading", "video", "lighting_shading",
                       {{"auto", ls_name}, {"original", "Original"}, {"hdr", "HDR & bloom"}, {"full", "Full"}}, "auto");
            PageRow& ls = rows_.rows.back();
            ls.enabled = cinema_ok;
            if (!note.empty()) ls.tag = note;
            const bool full_ls = app.effect_settings().use_full_lighting();
            config_row(app, "Ray tracing", "video", "ray_tracing",
                       {{"auto", rt_name}, {"off", "Off"}, {"shadows", "Shadows only"}, {"standard", "Standard"}, {"full", "Full"}}, "auto");
            PageRow& rt = rows_.rows.back();
            rt.enabled = cinema_ok && full_ls;
            if (!note.empty()) rt.tag = note;
            else if (!full_ls) rt.tag = "needs Full lighting";
            config_row(app, "Tire spray & dust", "video", "tire_spray",
                       {{"original", "Original"}, {"original_plus", "Thick"}, {"volumetric", "Volumetric"}}, "original");
            PageRow& ts = rows_.rows.back();
            ts.enabled = cinema_ok;
            if (!note.empty()) ts.tag = note;
        }
        rows_.choice("Loading pages", {"Quick", "Original"}, !v.quick_loading, [set](size_t i) { set([&](auto& n) { n.quick_loading = i == 0; }); });

        std::vector<std::pair<std::string, std::string>> gpus{{"0", automatic_renderer(app)}};
#if GT3R_GLES
#ifdef SDL_PLATFORM_WINDOWS
        gpus.emplace_back("1", "OpenGL ES (ANGLE)"), gpus.emplace_back("2", "OpenGL ES (the driver's)");
#else
        gpus.emplace_back("1", "OpenGL ES");
#endif
#endif
        gpus.emplace_back("3", "None: the 2D pages only");
        PageRow& gpu = rows_.pick("3D renderer", gpus, std::to_string(int(v.gpu)), [set](const std::string& s) { set([&](auto& n) { n.gpu = settings::Gpu(std::atoi(s.c_str())); }); });
        if (app.renderer_needs_restart()) gpu.tag = "after a restart";
#if GT3R_GLES
        if (app.gpu() && app.gpu()->gles()) rows_.info("Graphics driver", gt3r::render::gles::description());
        else
#endif
            rows_.info("Graphics driver", driver_name(app));
    }

    // "Automatic" with what it took at this start. Another choice was running: not known until the restart.
    static std::string automatic_renderer(App& app) {
        if (app.video().gpu != settings::Gpu::Automatic || app.renderer_needs_restart()) return "Automatic";
        if (!app.gpu()) return "Automatic (2D pages only)";
        return "Automatic (" + (app.gpu()->gles() ? std::string("OpenGL ES") : driver_name(app)) + ")";
    }

    static std::string driver_name(App& app) {
        std::string d = app.gpu() ? app.gpu()->driver_name() : SDL_GetRendererName(app.renderer());
        return d == "metal" ? "Metal" : d == "vulkan" ? "Vulkan" : d == "direct3d12" ? "Direct3D 12" : d;
    }

    // --- Audio ---

    void audio(App& app) {
        App* a = &app;
        const App::Sound s = app.sound_settings();
        const auto set = [a](auto&& change) {
            App::Sound n = a->sound_settings();
            change(n);
            a->set_sound(n);
        };
        std::vector<std::pair<std::string, std::string>> devices{{"", "System default"}};
        for (const std::string& d : gt3r::AudioEngine::playback_devices()) devices.emplace_back(d, d);
        if (std::none_of(devices.begin(), devices.end(), [&](const auto& d) { return d.first == s.device; })) devices.emplace_back(s.device, s.device + " (not connected)");
        rows_.pick("Output device", devices, s.device, [set](const std::string& d) { set([&](auto& n) { n.device = d; }); });
        rows_.slider("Music volume", s.music, 0, 1, 0.05f, settings::percent, [this, set, a](float v) {
            set([&](auto& n) { n.music = v; });
            preview(*a);
        });
        rows_.slider("Effects volume", s.effects, 0, 1, 0.05f, settings::percent, [set, a](float v) {
            set([&](auto& n) { n.effects = v; });
            if (audio::AppSound* sound = a->sound()) sound->menu().play("ok");
        });
        rows_.choice("Rear audio", {"Stereo", "PS2 surround (requires decoder)"}, s.rear_cue, [set](size_t i) { set([&](auto& n) { n.rear_cue = i == 1; }); });
        rows_.choice("Sample interpolation", {"PS2 (Gaussian)", "Cubic", "Sinc (high CPU use)"}, size_t(std::clamp(s.interpolation, 0, 2)),
                     [set](size_t i) { set([&](auto& n) { n.interpolation = int(i); }); });
        {
            static constexpr int kLimits[] = {gt3r::VoiceMixer::kVoices, 64, 96, 128, gt3r::VoiceMixer::kMaxVoices};
            size_t li = 0;
            for (size_t k = 0; k < 5; ++k)
                if (kLimits[k] <= s.voices) li = k;
            rows_.choice("Simultaneous sounds", {"46 (PS2)", "64", "96", "128", "256"}, li, [set](size_t i) { set([&](auto& n) { n.voices = kLimits[i]; }); });
        }
        your_music(app);
    }

    // Your music (audio/your_music.h): the songs' source, the next race's first song, the folder, what is in it, the pause's song.
    void your_music(App& app) {
        App* a = &app;
        audio::YourMusic& music = app.your_music();
        const gt3r::race::MusicLibrary& lib = music.library();
        const auto keep = [a](const char* key, const char* value) {
            a->config().set("music", key, value);
            a->save_config();
        };
        rows_.heading("Music (MP3, FLAC, WAV, Ogg)");
        static constexpr audio::SongSource kSources[] = {audio::SongSource::Game, audio::SongSource::Yours, audio::SongSource::Both};
        const size_t source = music.source() == audio::SongSource::Game ? 0 : music.source() == audio::SongSource::Yours ? 1 : 2;
        PageRow& src = rows_.choice("Race music", {"Original soundtrack", "Your songs", "Both"}, source, [a, keep](size_t i) {
            a->your_music().set_source(kSources[std::min<size_t>(i, 2)]);
            keep("source", std::string(audio::song_source_name(kSources[std::min<size_t>(i, 2)])).c_str());
        });
        if (source != 0 && !lib.has_songs()) src.tag = "Using original soundtrack";
        rows_.choice("Music at race start", {"Next track", "Repeat last track"}, music.same_song(), [a, keep](size_t i) {
            a->your_music().set_same_song(i == 1);
            keep("next_race", i == 1 ? "same" : "next");
        });
        // Phones and tablets: a chosen folder by its name (its path is long), the game's as the Files app shows it.
        const bool mobile = gt3r::platform::is_mobile(), chosen = app.music_folder_chosen();
        std::string shown = app.music_folder();
        while (shown.size() > 1 && (shown.back() == '/' || shown.back() == '\\')) shown.pop_back();
        if (mobile) shown = shown.substr(shown.find_last_of("/\\") + 1);
        PageRow& folder = rows_.action("Music folder", chosen ? shown : mobile ? "GT4 Revisited > music" : "Default", "choose folder", [this, a] { choose_music_folder(*a); });
        if (chosen) folder.other = [a] { a->set_music_folder(""); }, folder.other_hint = "restore default";
        if (!mobile || !chosen) rows_.action("Open music folder", "", mobile ? "open in Files" : "open folder", [this, a] { show(*a, a->music_folder()); });
        // Android: reading audio files not allowed (refused, or turned off in its settings).
        if (music_refused_ || (chosen && !app.music_access()))
            rows_.action("Allow music access", "Permissions > Music and audio", "open Android settings", [this] {
                if (!gt3r::platform::open_app_settings()) say("Could not open Android settings", true);
            });
        std::string songs = lib.scanning() ? "Scanning..." : lib.has_songs() ? count_text(lib.songs().size(), "song", "songs") : "None";
        if (!lib.scanning()) {
            if (chosen && !app.music_access()) songs = "Music access disabled";
            else if (!lib.folder_found() && !app.music_folder().empty() && !lib.has_songs()) songs = "Folder not found";
            else if (lib.capped()) songs += " (library limit reached)";
            // Files in other formats (AAC, Opus...) and damaged ones are skipped: said, as they are missing.
            if (const size_t skipped = lib.unplayable() + lib.broken())
                songs += ", " + count_text(skipped, "file", "files") + " skipped (" + (lib.broken() ? "damaged, or not MP3, FLAC, WAV or Ogg)" : "not MP3, FLAC, WAV or Ogg)");
        }
        rows_.action("Songs", songs, "rescan music folder", [a] { a->your_music().rescan(); });
        if (lib.has_songs()) {
            const std::string checked = std::to_string(music.playlist().checked_count()) + " of " + std::to_string(lib.songs().size()) + " on the list";
            rows_.action(kSongListRow, checked, "select songs", [this] { song_list_ = true, rows_.selected = 0, rows_.scroll.first = 0; });
        }
        rows_.choice("Show track on pause", {"Off", "On ({L1} / {R1} to skip)"}, app.show_song(), [keep](size_t i) { keep("show_song", i ? "on" : "off"); });
    }

    // The performance benchmark's results (app/device_test.cpp): what it measured and what each Automatic setting is now.
    static constexpr const char* kBenchRow = "Performance benchmark";
    void open_bench_results() { bench_results_ = true, page_ = kDisplay, sections_.focused = false, rows_.selected = 0, rows_.scroll.first = 0; }
    void bench_results(App& app) {
        const App::DeviceTestStatus t = app.device_test_status();
        const gt3r::render::device_test::FileState* f = app.device_test_result();
        page_title_ = kBenchRow;
        if (t.running) rows_.info("Running", "");
        else if (t.failed) rows_.info("The benchmark could not finish.", "");
        else if (t.stopped) rows_.info("The benchmark was stopped.", "");
        rows_.info("These results use the benchmark preset.", "");
        if (f && !t.running) {
            const gt3r::render::device_test::Result& r = *f->result;
            if (app.device_test_hand_set()) rows_.action("Apply benchmark settings", "", "use", [&app] { app.use_device_result(); });
            rows_.info("Graphics", app.device_test_gpu());
            for (const gt3r::render::device_test::ResultRow& row : gt3r::render::device_test::measured_rows(*f, "Ray tracing")) {
                if (row.heading) rows_.heading(row.label);
                else rows_.info(row.label, row.value);
            }
            rows_.heading("Automatic settings");
            const auto value = [&](const char* key) {
                for (const auto& [k, v] : r.values)
                    if (k == key) return v;
                return std::string();
            };
            // (a setting chosen by hand keeps its value: shown beside the benchmark's)
            const auto row = [&](const char* label, const char* key, const std::string& shown) {
                PageRow& p = rows_.info(label, shown);
                if (gt3r::render::device_test::set_by_hand(app.config(), key)) p.tag = "set by you";
            };
            const std::string msaa = value("msaa");
            row("Anti-aliasing", "msaa", msaa.empty() || msaa == "1" ? "None" : msaa + "x MSAA");
            const std::string detail = value("car_detail");
            row("Car detail in races", "car_detail", detail == "full" ? "Full" : detail == "high" ? "High" : "Original");
            row("Tire smoke quality", "smoke_picture", value("smoke_picture") == "smaller" ? "Reduced" : "Full");
            // Lighting and ray tracing: tried where the passes run, when the highest settings hold 60 fps.
            const std::string lighting = value("lighting_shading"), rt = value("ray_tracing");
            if (lighting.empty()) {
                rows_.info("Lighting & shading", "Original").tag = "ray tracing needs Vulkan or Metal";
                rows_.info("Ray tracing", "Not tried");
            } else {
                row("Lighting & shading", "lighting_shading", lighting == "full" ? "Full" : lighting == "hdr" ? "HDR & bloom" : "Original");
                row("Ray tracing", "ray_tracing", rt == "full" ? "Full" : rt == "standard" ? "Standard" : rt == "shadows" ? "Shadows only" : "Off");
                PageRow& p = rows_.rows.back();
                if (p.tag.empty()) p.tag = r.trials.empty() ? "tried at 60 fps only" : r.trial < 0 ? "no tier held 60 fps" : "";
            }
            // (the 3D resolution is dynamic resolution's to move; the benchmark only lets it go lower)
            row("3D resolution", "render_scale", "Automatic");
            if (app.video().dynamic_resolution)
                rows_.info("Minimum resolution", settings::percent(r.low_floor ? gt3r::platform::kMinRenderScale : gt3r::render::DynamicScale::kMin));
        }
        rows_.action("Run again", "", "run", [&app] { app.start_device_test(); }).enabled = app.gpu() != nullptr && app.disc() && !t.running;
    }

    static constexpr const char* kSongListRow = "Custom playlist";
    void song_list(App& app) {
        App* a = &app;
        audio::YourMusic& music = app.your_music();
        page_title_ = "Your songs";
        rows_.heading("Choose songs for the race playlist");
        for (const gt3r::race::CustomSong& song : music.library().songs()) {
            const bool on = music.playlist().checked(song.id);
            std::string label = song.title.empty() ? song.rel : song.title;
            if (!song.artist.empty()) label += " / " + song.artist;
            PageRow& r = rows_.action(Ui::elide(label, 420), on ? "Included" : "Excluded", on ? "remove" : "include", [a, id = song.id, on] { a->your_music().set_checked(id, !on); });
            r.bad = !on;
        }
    }

    void choose_music_folder(App& app) {
        if (music_picking_ || save_picking_) return;
        if (app.scripted()) { // (a scripted run's answer: GT4R_DIALOG)
            if (const char* path = SDL_getenv("GT4R_DIALOG")) app.set_music_folder(path);
            return;
        }
        if (!gt3r::platform::start_folder_pick(app.window(), app.music_folder(), gt3r::platform::FolderUse::Music)) return say("Could not open the folder picker", true);
        music_picking_ = true;
    }

    void poll_music_pick(App& app) {
        if (pack_picking_ || save_picking_) return;
        // (also a picker left open by an earlier Settings page: answered here)
        const std::optional<gt3r::platform::FolderAnswer> answer = gt3r::platform::take_folder_pick();
        if (!answer) return;
        music_picking_ = false;
        using Kind = gt3r::platform::FolderAnswer::Kind;
        music_refused_ = answer->kind == Kind::NoAccess;
        switch (answer->kind) {
        case Kind::Picked: app.set_music_folder(answer->path); return;
        case Kind::Cancelled: break;
        case Kind::NoAccess: say("Select Allow music access to enable the permission in Android settings.", true); break;
        case Kind::Elsewhere: say("Choose a local music folder on this device or its memory card.", true); break;
        default: say("Could not open the folder picker", true); break;
        }
        app.follow_music_folder(false); // (access may have been allowed before a cancel)
    }
    // The menus' music while its volume is changed.
    void preview(App& app) {
        if (previewing_) return;
        if (audio::AppSound* sound = app.sound(); sound && sound->menu().start_music("arcade")) previewing_ = true;
    }
    void stop_preview(App& app) {
        if (!previewing_) return;
        previewing_ = false;
        if (audio::AppSound* sound = app.sound()) sound->menu().stop_music();
    }

    // --- Controls ---

    void controls(App& app) {
        App* a = &app;
        gt3r::InputManager& in = app.input();
        // (a touch screen's on-screen controls are player 1's whenever no controller is)
        const std::string first = in.device_name(0);
        rows_.action("Player 1 controls", app.touch_ui() && first == "Keyboard" ? std::string("Touch screen") : first, "open", [a] { a->push(make_controls_screen(*a, 0)); });
        rows_.action("Player 2 controls", in.device_name(1), "open", [a] { a->push(make_controls_screen(*a, 1)); });
        const auto keep = [a] {
            input::save_config(a->input(), a->config());
            a->save_config();
        };
        if (!gt3r::platform::is_mobile()) // (a phone's app in the background stops)
            rows_.choice("When out of focus", {"Pause race", "Keep playing"}, in.background(), [&in, keep](size_t i) { in.set_background(i == 1), keep(); });
#ifdef SDL_PLATFORM_WINDOWS
        PageRow& xbox = rows_.choice("Xbox controllers", {"XInput", "Raw Input (trigger vibration)"}, in.xbox_rawinput(), [&in, keep](size_t i) { in.set_xbox_rawinput(i == 1), keep(); });
        if (const char* started = SDL_GetHint(SDL_HINT_JOYSTICK_RAWINPUT); started && in.xbox_rawinput() != (*started == '1')) xbox.tag = "after a restart";
#endif
        rows_.heading("Connected");
        const std::vector<std::string> names = in.device_names();
        for (const std::string& n : names) rows_.info(n, "");
        if (names.empty()) rows_.info(app.touch_ui() ? "Only the touch screen" : "Only the keyboard", "");
    }

    // Phones and tablets: the on-screen controls (the shared engine's, input/touch_controls.h) and the phone's own vibration.
    void touch(App& app) {
        App* a = &app;
        const gt3r::TouchConfig c = app.touch_config();
        using TC = gt3r::TouchConfig;
        const auto set = [a, c](const std::function<void(TC&)>& change) {
            TC n = c;
            change(n);
            a->set_touch_config(n);
        };
        const auto percent = [](float v) { return std::to_string(int(std::lround(v * 100))) + " %"; };
        rows_.heading("Touch screen");
        rows_.action("Layout", "", "edit layout", [a] { a->push(make_touch_editor_screen()); });
        rows_.choice("On-screen controls", {"Show on touch", "Always shown", "Never shown"}, size_t(c.mode), [set](size_t i) { set([&](TC& n) { n.mode = TC::Mode(i); }); });
        rows_.choice("Steering", {"Drag on the left", "Tilt the device", "Direction buttons"}, size_t(c.steering),
                     [set](size_t i) { set([&](TC& n) { n.steering = TC::Steering(i); }); });
        rows_.choice("Pedals", {"Touch position", "Touch pressure", "Full input"}, size_t(c.pedals),
                     [set](size_t i) { set([&](TC& n) { n.pedals = TC::Pedals(i); }); });
        rows_.slider("Pedal minimum", c.pedal_min, 0.0f, 1.0f, 0.05f, percent,
                     [set](float v) { set([&](TC& n) { n.pedal_min = v; }); });
        rows_.slider("Steering drag for full lock", c.steer_range, 0.03f, 0.5f, 0.01f, [percent](float v) { return percent(v) + " of the screen"; },
                     [set](float v) { set([&](TC& n) { n.steer_range = v; }); });
        rows_.slider("Tilt for full lock", c.tilt_range, 10, 90, 1, [](float v) { return std::to_string(int(std::lround(v))) + " degrees"; },
                     [set](float v) { set([&](TC& n) { n.tilt_range = v; }); });
        rows_.choice("Look around", {"Off", "Swipe horizontally"}, c.look, [set](size_t i) { set([&](TC& n) { n.look = i == 1; }); });
        rows_.slider("Control opacity", c.opacity, 0.05f, 1, 0.05f, percent, [set](float v) { set([&](TC& n) { n.opacity = v; }); });
        rows_.slider("Control size", c.size, 0.6f, 1.6f, 0.05f, percent, [set](float v) { set([&](TC& n) { n.size = v; }); });
        rows_.choice("Pedal position", {"Right", "Left"}, c.left_handed,
                     [set](size_t i) { set([&](TC& n) { n.left_handed = i == 1; }); });
        if (gt3r::InputManager::phone_vibration_available()) {
            gt3r::InputManager& in = app.input();
            rows_.choice("Phone vibration", {"Off", "When controller vibration is unavailable"}, in.phone_vibration(), [a, &in](size_t i) {
                in.set_phone_vibration(i == 1);
                input::save_config(a->input(), a->config());
                a->save_config();
            });
        }
    }

    // --- Views & replays ---

    // The race reads these from the config as it starts and as its pause closes (race/replay_effects.h). `otherwise`:
    // the value while the config has none of `options`.
    void config_row(App& app, const char* label, const char* section, const char* key, const std::vector<std::pair<std::string, std::string>>& options, const char* otherwise) {
        App* a = &app;
        std::string now = gt3r::to_lower(app.config().get(section, key).value_or(otherwise));
        if (std::none_of(options.begin(), options.end(), [&](const auto& o) { return o.first == now; })) now = otherwise;
        rows_.pick(label, options, now, [a, section, key](const std::string& v) {
            a->config().set(section, key, v);
            a->save_config();
            a->prepare_rendering_passes();
            a->log_display(); // (the replays' passes are among its settings)
        });
    }

    // --- Gameplay (global AI mode/tier & HUD settings, including B-Spec support) ---

    void gameplay(App& app) {
        rows_.heading("Computer drivers & B-Spec (offline races)");
        config_row(app, "AI mode", "ai", "ai_mode",
                   {{"original", "Original"}, {"enhanced", "Enhanced"}}, "original");
        config_row(app, "AI difficulty", "ai", "ai_tier",
                   {{"exact", "Exact"}, {"normal", "Normal"}, {"hard", "Hard"}, {"aggressive", "Aggressive"}, {"pro", "Pro"}}, "exact");
        config_row(app, "AI rubber-band", "ai", "ai_rubberband",
                   {{"0", "Off"}, {"0.5", "50%"}, {"1", "Full"}}, "1");
        config_row(app, "AI mechanical DNF", "ai", "ai_dnf",
                   {{"off", "Off"}, {"on", "On"}}, "off");
        config_row(app, "AI class profiles", "ai", "tier_class_profiles",
                   {{"on", "On"}, {"off", "Off"}}, "on");
        config_row(app, "AI traffic safety", "ai", "tier_safety",
                   {{"on", "On"}, {"off", "Off"}}, "on");
        rows_.heading("Race HUD & B-Spec display");
        config_row(app, "Position HUD", "hud", "position_style",
                   {{"number", "Number only"}, {"with_total", "With grid total (1/32)"}}, "number");
        config_row(app, "B-Spec help strip", "hud", "bspec_help",
                   {{"on", "Shown"}, {"off", "Hidden"}}, "on");
        rows_.heading("Protected modes");
        rows_.info("Online / Replay / Demo", "Always Original + Exact");
        rows_.info("License / Mission / Solo", "Always Original + Exact");
    }

    void views(App& app) {
        const std::vector<gt3r::race::CustomCamera> cams = gt3r::race::load_custom_cameras(app.config());
        if (new_camera_ && gt3r::race::find_custom_camera(cams, new_camera_)) // a new camera saved: its page
            camera_page_ = std::exchange(new_camera_, 0), rows_.selected = 0, rows_.scroll.first = 0;
        if (camera_page_ && gt3r::race::find_custom_camera(cams, camera_page_)) return camera_page(app, cams);
        camera_page_ = 0;
        rows_.heading("Races");
        config_row(app, "Views", "cameras", "race_views", {{"original", "Original views"}, {"all", "All"}}, "original");
        config_row(app, "Camera shake", "cameras", "in_car_shake", {{"off", "Off"}, {"on", "Original"}}, "on");
        your_cameras(app, cams);
        rows_.heading("Replays");
        // (screen_race.cpp: on, the Replay Theater's and the photo drive's Select opens Gran Turismo 4's own photo pause, as the
        // original; off, it holds the replay still as every other replay's does, with our photo mode and the video export.)
        config_row(app, "Replay pause", "replays", "gt4_photo_pause", {{"on", "Original photo mode"}, {"off", "Photo mode and video export"}}, "on");
        const std::vector<std::pair<std::string, std::string>> drawn{{"off", "Off"}, {"on", "On"}};
        const bool full_lighting = app.effect_settings().use_full_lighting() &&
                                   app.gpu() && app.gpu()->cinema_supported() &&
                                   app.video().gpu == settings::Gpu::Automatic;
        config_row(app, "Heat haze", "video", "heat_haze", drawn, "off");
        config_row(app, "Vignette", "video", "replay_vignette", drawn, "on");
        config_row(app, "Motion blur", "video", "replay_trail",
                   {{"off", "Off"}, {"trail", "Original trail"}, {"on", "Shutter blur"}}, "on");
        if (!full_lighting && gt3r::to_lower(app.config().get("video", "replay_trail").value_or("on")) == "on")
            rows_.rows.back().tag = "Using original trail without full lighting";
        config_row(app, "Depth of field", "video", "depth_of_field", {{"off", "Off"}, {"standard", "Standard"}, {"high", "High"}}, "high");
        if (full_lighting && gt3r::to_lower(app.config().get("video", "depth_of_field").value_or("high")) != "off")
            rows_.rows.back().tag = "optical bokeh";
        if (!app.gpu())
            for (PageRow& r : rows_.rows) r.enabled = false;
    }

    // --- Your cameras (engine race/custom_cameras.h): the change-view button comes to them after the built-in views, in the
    // list's order. A camera's row opens its page (camera_page_) to rename, switch, edit, reorder, copy, export or delete it.
    // The camera editor is a race (make_camera_editor_screen): it needs a disc, and saves the camera itself.

    void your_cameras(App& app, const std::vector<gt3r::race::CustomCamera>& cams) {
        App* a = &app;
        rows_.heading("Your cameras");
        for (const gt3r::race::CustomCamera& c : cams) {
            const int id = c.id;
            if (select_camera_ == id) rows_.selected = int(rows_.rows.size()), select_camera_ = 0;
            rows_.action(c.name, c.enabled ? "Enabled" : "Disabled", "open", [this, id] {
                camera_page_ = id, message_.clear(), rows_.selected = 0, rows_.scroll.first = 0;
            });
        }
        const bool disc = app.db() != nullptr, room = int(cams.size()) < gt3r::race::CustomCamera::kMaxCameras;
        PageRow& add = rows_.action("New camera", !disc ? "Open a disc first" : room ? "Set camera position" : "Camera limit reached", "position camera", [this, a, cams] {
            gt3r::race::CustomCamera c;
            c.id = gt3r::race::new_custom_camera_id(cams);
            c.name = gt3r::race::new_custom_camera_name(cams);
            new_camera_ = c.id; // (its page once saved)
            a->push(make_camera_editor_screen(*a, std::move(c), true));
        });
        add.enabled = disc && room;
        PageRow& in = rows_.action("Import cameras", room ? "Add cameras from a file" : "Camera limit reached", "choose file", [this, a] {
            camera_import_ = true;
            camera_file_.open_file(*a, kCameraFilters, int(SDL_arraysize(kCameraFilters)));
        });
        in.enabled = room && !camera_file_.waiting();
        PageRow& out = rows_.action("Export all cameras", "Save to file", "choose location", [this, a, cams] { export_cameras(*a, cams, "GT4R cameras.ini"); });
        out.enabled = !cams.empty() && !camera_file_.waiting();
    }

    void camera_page(App& app, const std::vector<gt3r::race::CustomCamera>& cams) {
        App* a = &app;
        const size_t i = size_t(std::find_if(cams.begin(), cams.end(), [&](const gt3r::race::CustomCamera& c) { return c.id == camera_page_; }) - cams.begin());
        const gt3r::race::CustomCamera c = cams[i];
        const auto store = [a](const std::vector<gt3r::race::CustomCamera>& v) {
            gt3r::race::save_custom_cameras(a->config(), v);
            a->save_config();
        };
        page_title_ = c.name;
        rows_.action("Name", c.name, "rename", [this, a, c] {
            naming_id_ = c.id;
            name_field_.open(*a, "Camera name", "OK", c.name);
        });
        rows_.choice("Status", {"Disabled", "Enabled"}, c.enabled ? 1 : 0, [cams, i, store](size_t v) {
            std::vector<gt3r::race::CustomCamera> n = cams;
            n[i].enabled = v == 1;
            store(n);
        });
        PageRow& edit = rows_.action("Edit the view", app.db() ? "Adjust camera position" : "Open a disc first", "position camera", [a, c] { a->push(make_camera_editor_screen(*a, c, false)); });
        edit.enabled = app.db() != nullptr;
        rows_.info("Order", std::to_string(i + 1) + " of " + std::to_string(cams.size()) + ", after the built-in views");
        PageRow& up = rows_.action("Move earlier", "Move up in the camera list", "move", [cams, i, store] {
            std::vector<gt3r::race::CustomCamera> n = cams;
            std::swap(n[i], n[i - 1]);
            store(n);
        });
        up.enabled = i > 0;
        PageRow& down = rows_.action("Move later", "Move down in the camera list", "move", [cams, i, store] {
            std::vector<gt3r::race::CustomCamera> n = cams;
            std::swap(n[i], n[i + 1]);
            store(n);
        });
        down.enabled = i + 1 < cams.size();
        PageRow& copy = rows_.action("Duplicate", "Create an editable copy", "duplicate", [this, cams, i, store] {
            std::vector<gt3r::race::CustomCamera> n = cams;
            gt3r::race::CustomCamera k = n[i];
            k.id = gt3r::race::new_custom_camera_id(n);
            k.name = (k.name + " copy").substr(0, gt3r::race::CustomCamera::kMaxName);
            n.insert(n.begin() + std::ptrdiff_t(i) + 1, k);
            store(n);
            camera_page_ = k.id, rows_.selected = 0;
        });
        copy.enabled = int(cams.size()) < gt3r::race::CustomCamera::kMaxCameras;
        PageRow& out = rows_.action("Export this camera", "Save to file", "choose location", [this, a, c] { export_cameras(*a, {c}, gt3r::race::camera_file_name(c.name)); });
        out.enabled = !camera_file_.waiting();
        rows_.action("Delete", "", "delete", [this, cams, i, store] {
            question_.ask("Delete the camera?", {"\"" + cams[i].name + "\" is removed."}, "Delete", "Keep", [this, cams, i, store] {
                std::vector<gt3r::race::CustomCamera> n = cams;
                n.erase(n.begin() + std::ptrdiff_t(i));
                store(n);
                camera_page_ = 0;
                if (!n.empty()) select_camera_ = n[std::min(i, n.size() - 1)].id;
            });
        });
    }

    void export_cameras(App& app, std::vector<gt3r::race::CustomCamera> cams, const std::string& name) {
        camera_import_ = false, camera_export_ = std::move(cams);
        camera_file_.save_file(app, kCameraFilters, int(SDL_arraysize(kCameraFilters)), name);
    }

    // The file window's answer: the cameras written to it, or the ones in it added.
    void poll_camera_file(App& app) {
        std::string path, error;
        if (!camera_file_.take(path, error)) return;
        if (path.empty()) {
            if (!error.empty()) say(error, true);
            return;
        }
        const std::string file = gt3r::platform::picked_file_name(path);
        if (!camera_import_) {
            const std::string text = gt3r::race::export_custom_cameras(camera_export_);
            const bool ok = gt3r::write_host_file(path, ByteSpan(reinterpret_cast<const u8*>(text.data()), text.size()));
            say(ok ? "Exported " + count_text(camera_export_.size(), "camera", "cameras") + " to " + file : "Could not save " + file, !ok);
            return;
        }
        const std::optional<Bytes> b = gt3r::read_host_file(path);
        const std::vector<gt3r::race::CustomCamera> in = b ? gt3r::race::import_custom_cameras(std::string_view(reinterpret_cast<const char*>(b->data()), b->size())) : std::vector<gt3r::race::CustomCamera>{};
        if (in.empty()) return say(b ? "No cameras found in " + file : "Could not read " + file, true);
        std::vector<gt3r::race::CustomCamera> cams = gt3r::race::load_custom_cameras(app.config());
        const int added = gt3r::race::add_custom_cameras(cams, in);
        gt3r::race::save_custom_cameras(app.config(), cams);
        app.save_config();
        std::string said = "Imported " + count_text(size_t(added), "camera", "cameras") + " from " + file;
        if (size_t(added) < in.size()) said += " (" + std::to_string(gt3r::race::CustomCamera::kMaxCameras) + " cameras at most)";
        say(said);
        if (added > 0) select_camera_ = cams[cams.size() - size_t(added)].id, camera_page_ = 0;
    }

    // A camera's name: a real keyboard's typing, or ours on a pad.
    void name_camera(App& app) {
        const TextField::Result r = name_field_.update(app);
        if (r == TextField::Result::None) return;
        std::string name(gt3r::trim(name_field_.text));
        if (r != TextField::Result::Done || name.empty()) return;
        std::vector<gt3r::race::CustomCamera> cams = gt3r::race::load_custom_cameras(app.config());
        for (gt3r::race::CustomCamera& c : cams)
            if (c.id == naming_id_) c.name = name.substr(0, gt3r::race::CustomCamera::kMaxName);
        gt3r::race::save_custom_cameras(app.config(), cams);
        app.save_config();
    }

    // --- Disc & saves ---

    void disc(App& app) {
        App* a = &app;
        if (!discs_known_) {
            discs_known_ = true;
            discs_.clear();
            for (const std::string& p : app.recent_discs()) discs_.push_back({p, p.find("://") != std::string::npos || gt3r::host_path_exists(p), app.disc_record(p)});
        }
        const std::string current = app.disc() ? app.config().get("game", "disc").value_or("") : "";
        if (app.disc()) {
            const DiscInfo& d = app.disc()->info();
            rows_.info("Current disc", d.description + (d.serial.empty() ? std::string() : ", " + gt3r::short_serial(d.serial) + " v" + d.version));
            // The program and archive indexes identify the release. They cannot verify every file.
            if (d.problem.empty()) {
                rows_.info("Disc status", d.modified ? "Modified release" : d.verified ? "Known release" : "Unknown release");
            } else {
                rows_.info("Disc status", "Missing data").bad = true;
                for (const std::string& line : Ui::wrap(d.problem, 560)) rows_.info(line, "");
            }
            if (d.mod == DiscMod::SpecII) {
                rows_.info("Spec II was created by TheAdmiester and the Spec II Mod contributors.", "");
                rows_.info("Spec II in GT4 Revisited is an independent implementation of the game, not an emulator.", "");
                rows_.info("Please report bugs to matt-pulsipher/GT4-Revisited on GitHub.", "");
            }
        }
        rows_.action("Open disc image", "ISO or CHD", "choose file", [a] { a->show_open_dialog(); });
        if (!app.last_error().empty()) {
            rows_.info("Disc error", "Could not open file").bad = true;
            for (const std::string& line : Ui::wrap(app.last_error(), 560)) rows_.info(line, "");
        }
        if (!discs_.empty()) rows_.heading("Disc library");
        for (const Known& k : discs_) {
            const bool open = !current.empty() && gt3r::platform::same_disc_path(k.path, current);
            const std::string what = k.record ? k.record->description + (k.record->modified ? ", modified" : "") : std::string();
            PageRow& r = rows_.action(gt3r::platform::disc_file_name(k.path), open ? "In use" : !k.there ? "Missing" : what, open || !k.there ? "" : "switch disc", [a, open, k] {
                if (!open && k.there) a->request_disc(k.path);
            });
            r.bad = !k.there;
            r.other = [this, a, path = k.path] { a->forget_disc(path), discs_known_ = false; }, r.other_hint = "Forget disc";
        }
        save_rows(app);
        rows_.action("Saved games", "", "manage saves", [a] { a->push(make_saves_screen(*a)); });
        updates_rows(app);
        rows_.heading("RetroAchievements");
        rows_.action("Casual Mode", a->achievements.signed_in() ? a->achievements.account() : "Sign in",
                     "view achievements", [a] { a->push(make_achievements_screen()); });
        // The server online battles meet through (the offered one until another or none is chosen; the lobby's first page takes a
        // name typed).
        rows_.heading("Online battle");
        {
            const std::string now = online_server(app.config());
            std::vector<std::pair<std::string, std::string>> servers{{"", "None"}, {kOfferedServer, kOfferedServer}};
            if (!now.empty() && now != kOfferedServer) servers.emplace_back(now, now);
            rows_.pick("Relay server", servers, now, [a](const std::string& v) {
                a->config().set("online", "server", v);
                a->save_config();
            });
        }
        // The liveries other players' cars wear (online_liveries.cpp): downloaded, asked about first, or their cars in the livery's paint.
        {
            const std::string v = online_livery_setting(app.config());
            rows_.choice("Other players' liveries", {"Download", "Ask first", "Off"}, v == "show" ? 0 : v == "off" ? 2 : 1, [a](size_t i) {
                a->config().set("online", "liveries", i == 0 ? "show" : i == 2 ? "off" : "ask");
                a->save_config();
            });
        }
        rows_.heading("Application");
        rows_.choice("Start screen", {"Game", "Home screen"}, app.config().get("game", "start").value_or("game") == "hub", [a](size_t i) {
            a->config().set("game", "start", i ? "hub" : "game");
            a->save_config();
        });
        rows_.action("Data folder", app.data_dir(), "open folder", [this, a] { show(*a, a->data_dir()); });
        rows_.action("Screenshots (F12)", "", "open folder", [this, a] {
            SDL_CreateDirectory((a->data_dir() + "screenshots").c_str());
            show(*a, a->data_dir() + "screenshots");
        });
        const std::string log = gt3r::log_file::path();
        if (!log.empty()) {
            rows_.action("Current log", "", "open log", [this, a, log] { show(*a, log); });
            const std::string before = app.data_dir() + log_file_name(true);
            if (gt3r::host_path_exists(before)) rows_.action("Previous log", "", "open log", [this, a, before] { show(*a, before); });
            rows_.action("Copy logs to clipboard", "", "copy", [this, log, before] { copy_logs(log, before); });
        }
        rows_.info("Settings file", app.config_path());
        about_rows();
    }

    // Where the game comes from (the engine's base/build_info.h). A fork's build names its own repository, then the project's.
    void about_rows() {
        const gt3r::SourceInfo& src = gt3r::build_info().source;
        rows_.heading("About");
        rows_.info("Version", "GT4 Revisited " GT4R_VERSION ", engine " GT3R_VERSION);
        rows_.info("Developers", src.made_by());
        auto page = [this](const char* label, const std::string& address) {
            rows_.action(label, address, "open page", [url = "https://" + address] { open_web_page(url); });
        };
        if (src.fork()) page("Source code", src.repository);
        page(src.fork() ? "Original project" : "Project page", src.upstream);
    }

    // The update check (app/updates.h) and the Discord status (app/presence.h).
    void updates_rows(App& app) {
        App* a = &app;
        Updates& up = updates();
        rows_.heading("Updates");
        const bool launcher = started_by_launcher(); // (it installs every release: only online play's minimum here, no download)
        rows_.choice(launcher ? "Online version check" : "Check for updates", {"Manually", "At startup"}, Updates::enabled(app),
                     [a](size_t i) { Updates::set_enabled(*a, i == 1); });
        rows_.action("Check now", up.status_text(), "check for updates", [a] { updates().check_now(*a); });
        rows_.info("Installed version", net::this_version().to_string());
        rows_.info("Latest version", (up.latest().known() ? up.latest().number() : std::string("Unknown")) + (up.checked().empty() ? "" : "  (as of " + up.checked() + ")"));
        // (races through the relay server need it; the local network and addresses never do)
        rows_.info("Minimum version for online play", up.min_online().known() ? up.min_online().number() : up.checked().empty() ? "Unknown" : "None");
        const gt3r::net::UpdateLinks links = up.links();
        const bool due = up.prompt() != gt3r::net::UpdatePrompt::None;
        if (!launcher) {
            const std::string version = due ? "Version " + gt3r::net::prompt_version(up.latest(), up.min_online()).number()
                                            : up.latest().known() ? "Up to date" : "Unavailable";
            rows_.action("Download update", version, "view update", [] { updates().open_dialog(); }).enabled = due;
        }
        rows_.action("Release notes", links.notes.empty() ? std::string("Unavailable") : links.notes, "open release notes", [] { updates().open_notes(); }).enabled = !links.notes.empty();
        if (Presence::supported() && !Presence::app_id(app).empty()) {
            rows_.heading("Discord");
            rows_.choice("Show what you're playing", {"No", "Yes"}, Presence::enabled(app), [a](size_t i) { discord_status().set_enabled(*a, i == 1); });
            // (online through a relay server: the session code, for friends to join with)
            rows_.choice("Show the join code", {"No", "Yes"}, Presence::show_join_code(app), [a](size_t i) { discord_status().set_show_join_code(*a, i == 1); });
            rows_.info("Discord", discord_status().status_text(app));
        }
    }

    // The save folder: another one (such as one a sync app keeps the same on the player's other devices; Android: any folder its
    // picker offers, read and written through its provider), or the data folder again.
    void save_rows(App& app) {
        App* a = &app;
        rows_.heading("Saves");
        const bool mobile = gt3r::platform::is_mobile(), chosen = app.save_dir_chosen();
        const bool picked = gt3r::platform::is_document_tree_path(app.save_dir()); // (Android's)
        // Looked at again when the folder changes (a picked folder's name and access are its provider's).
        if (saves_view_.folder != app.save_dir()) {
            saves_view_.folder = app.save_dir();
            saves_view_.reachable = app.save_dir_reachable();
            std::string shown = saves_view_.folder;
            while (shown.size() > 1 && (shown.back() == '/' || shown.back() == '\\')) shown.pop_back();
#if defined(SDL_PLATFORM_ANDROID)
            if (picked) shown = gt3r::platform::document_tree_name(gt3r::platform::document_tree_of(shown));
            if (picked && shown.empty()) shown = "Selected folder";
#endif
            // Phones and tablets: a chosen folder by its name (its path is long), the game's as the Files app shows it.
            if (mobile && !picked) shown = shown.substr(shown.find_last_of("/\\") + 1);
            if (!chosen) shown = mobile ? "GT4 Revisited" : "Default";
            saves_view_.shown = std::move(shown);
        }
        PageRow& saves = rows_.action("Save folder", saves_view_.shown, "choose folder", [this, a] { choose_save_folder(*a); });
        if (chosen) saves.other = [this, a] { use_save_folder(*a, ""); }, saves.other_hint = "restore default";
        if (chosen && !saves_view_.reachable) {
            rows_.info("Folder access", "Unavailable").bad = true;
            for (const std::string& line : Ui::wrap("Check the drive and folder permissions. Choose the folder again or restore the default.", 560))
                rows_.info(line, "");
        }
        if (!picked && (!mobile || !chosen)) rows_.action("Open save folder", "", mobile ? "open in Files" : "open folder", [this, a] { show(*a, a->save_dir()); });
    }

    void choose_save_folder(App& app) {
        if (save_picking_ || music_picking_ || pack_picking_) return;
        if (app.scripted()) { // (a scripted run's answer: GT4R_DIALOG)
            if (const char* path = SDL_getenv("GT4R_DIALOG")) use_save_folder(app, path);
            return;
        }
        if (!gt3r::platform::start_folder_pick(app.window(), app.save_dir_chosen() ? app.save_dir() : std::string(), gt3r::platform::FolderUse::Saves))
            return say("Could not open the folder picker", true);
        save_picking_ = true;
    }

    void poll_save_pick(App& app) {
        if (!save_picking_) return;
        const std::optional<gt3r::platform::FolderAnswer> answer = gt3r::platform::take_folder_pick();
        if (!answer) return;
        save_picking_ = false;
        using Kind = gt3r::platform::FolderAnswer::Kind;
        switch (answer->kind) {
        case Kind::Picked: use_save_folder(app, answer->path); break;
        case Kind::Cancelled: break;
        case Kind::NotKept: say("Access to this folder expires when the game closes. Choose another folder.", true); break;
        default: say("Could not open the folder picker", true); break;
        }
    }

    void use_save_folder(App& app, const std::string& path) {
        bool its_own = false;
        const std::string why = app.set_save_dir(path, &its_own);
        if (!why.empty()) return say(why, true);
        saves_view_.folder.clear(); // (shown again)
        std::string where = app.save_dir_chosen() ? app.save_dir() : std::string("the default folder");
        if (gt3r::platform::is_document_tree_path(where)) where = "the selected folder";
        say((its_own ? "Using existing saves in " : "Saves, replays and photos now go to ") + where);
    }

    void show(App& app, const std::string& path) {
        if (app.scripted()) return say("(not opened in a scripted run) " + path);
        if (!gt3r::platform::open_user_folder(path, app.data_dir())) say("Could not open " + path, true);
    }

    void copy_logs(const std::string& now, const std::string& before) {
        std::string text;
        for (const std::string& p : {before, now})
            if (const auto b = gt3r::read_host_file(p)) text += "--- " + fs::path(p).filename().string() + "\n" + std::string(b->begin(), b->end()) + "\n";
        // (the clipboard of a scripted run is left alone)
        if (scripted_ || SDL_SetClipboardText(text.c_str())) say("Copied (" + std::to_string(text.size() / 1024 + 1) + " KB).");
        else say(std::string("Not copied: ") + SDL_GetError(), true);
    }

    // --- Mods ---

    size_t campaign_count(const std::string& mod) const {
        return size_t(std::count_if(campaigns_.begin(), campaigns_.end(), [&](const auto& c) { return c.mod == mod; }));
    }

    bool standalone_overlay(const gt3r::ModInfo& m) const {
        // GT Mode discovers campaigns separately from the shared mod catalog.
        return gt3r::overlay::standalone(m) && campaign_count(m.id) == 0;
    }

    std::string contents(const gt3r::ModInfo& m) const {
        std::string out = m.overlay ? gt3r::overlay::menu_labels(*m.overlay).section : "";
        const auto add = [&out](const std::string& s) { out += (out.empty() ? "" : ", ") + s; };
        if (!m.files.empty()) add(count_text(m.files.size(), "file", "files"));
        if (!m.makers.empty()) add(count_text(m.makers.size(), "manufacturer", "manufacturers"));
        if (!m.cars.empty()) add(count_text(m.cars.size(), "car", "cars"));
        if (!m.courses.empty()) add(count_text(m.courses.size(), "course", "courses"));
        if (const auto n = campaign_count(m.id)) add(count_text(n, "campaign", "campaigns"));
        if (!m.events.empty()) add(count_text(m.events.size(), "event", "events"));
        if (!m.liveries.empty()) add(count_text(m.liveries.size(), "livery", "liveries"));
        if (!m.wheels.empty()) add(count_text(m.wheels.size(), "wheel", "wheels"));
        if (m.texture_count() != 0) add(count_text(m.texture_count(), "texture", "textures"));
        if (!m.sound_gains.empty()) add(count_text(m.sound_gains.size(), "sound", "sounds"));
        if (!m.shaders.empty()) add(count_text(m.shaders.size(), "shader pass", "shader passes"));
        return out.empty() ? "No supported files found" : out;
    }

    void open_mod(const std::string& id) {
        if (mod_ == id) return;
        mod_ = id;
        message_.clear();
        list_row_ = rows_.selected;
        list_first_ = rows_.scroll.first;
        rows_.selected = rows_.scroll.first = 0;
    }

    void enable_mod(App& app, const std::string& id, bool on) {
        app.set_mod_enabled(id, on);
        if (on) check_installed_.insert(id);
    }

    // Queue the same warnings for changes made in the shared editor or browser.
    // The next Mods page rebuild shows them after the shared screen closes.
    gt3r::ModSettingsEditor::Host mod_callbacks(App& app) {
        auto host = gt3r::ModSettingsEditor::callbacks(app);
        host.set_enabled = [this, &app](const std::string& id, bool on) { enable_mod(app, id, on); };
        host.rescan = [this, &app](auto* mods) {
            for (const auto& m : *mods) {
                if (!m.active() || m.cars.empty()) continue;
                const auto* old = find(app, m.id);
                if (!old || old->version != m.version || old->cars != m.cars) check_installed_.insert(m.id);
            }
            app.rescan_mods(mods);
        };
        return host;
    }

    // One dialog for an install or enable, even for a pack of many cars. Mods copied into
    // the folder get the same warning on the list without interrupting a rescan.
    void check_mod_formats(App& app) {
        format_warnings_.clear();
        const auto& mods = app.vfs()->mods();
        if (std::any_of(mods.begin(), mods.end(), [](const auto& m) { return m.active() && !m.cars.empty(); })) {
            if (db::SpecDb* sdb = app.db(); sdb && !sdb->prologue()) {
                const auto& cars = sdb->mod_cars();
                for (const auto& status : cars.statuses()) {
                    if (!status.loaded()) continue;
                    const auto* car = cars.def(status.label);
                    if (car && !car->skipped_settings.empty())
                        format_warnings_[status.mod].insert(car->skipped_settings.begin(), car->skipped_settings.end());
                }
            }
        }
        std::vector<std::string> lines;
        std::string first;
        for (const auto& m : mods) {
            const auto it = format_warnings_.find(m.id);
            if (it == format_warnings_.end() || !check_installed_.count(m.id)) continue;
            if (first.empty()) first = m.id;
            lines.push_back(m.name);
            lines.insert(lines.end(), it->second.begin(), it->second.end());
        }
        check_installed_.clear();
        if (!lines.empty())
            question_.ask("Mod warning", lines, "View details", "OK", [this, first] { open_mod(first); });
    }

    void mods(App& app) {
        App* a = &app;
        rows_.action("Install mod", gt3r::platform::is_mobile() ? ".zip" : "Choose or drop a ZIP file", "choose file", [this, a] { archive_.open_file(*a, kZipFilters, SDL_arraysize(kZipFilters)); });
        rows_.action("Browse Mods", "GameBanana", "browse", [this, a] {
            browser_.open(kGameBananaGame, a->data_dir(), a->window(), a->vfs(), a->config(), mod_callbacks(*a));
        });
        rows_.action("Mods folder", app.mods_dir(), "open", [this, a] { show(*a, a->mods_dir()); });
        {
            const settings::Video v = app.video();
            rows_.choice("Texture packs", {"Original textures", "Mod textures"}, v.texture_packs, [a](size_t i) {
                settings::Video n = a->video();
                n.texture_packs = i == 1;
                a->set_video(n);
            });
        }
        rows_.action("Export textures", "Create a texture pack", "export", [this, a] {
            question_.ask("Export textures?", {"Export car, course and character textures as PNG files.", "This takes a few minutes and requires about 1 GB.", Ui::elide(dump_dir(*a), 340)}, "Export", "Cancel",
                          [this, a] { dump_.start(*a, dump_dir(*a)); });
        });
        rows_.action("Add a PCSX2 texture pack", "Folder or ZIP", "choose source", [this, a] {
            if (pack_picking_ || save_picking_ || job_ || dump_.running()) return;
            question_.ask("Add a PCSX2 texture pack",
                          {"Choose a folder to use it in place, or a ZIP to unpack into Mods."},
                          "Choose ZIP", "Choose folder",
                          [this, a] { archive_.open_file(*a, kZipFilters, SDL_arraysize(kZipFilters)); },
                          [this, a] {
                              if (a->scripted()) {
                                  if (const char* path = SDL_getenv("GT4R_DIALOG")) register_pack(*a, path);
                                  return;
                              }
                              pack_picking_ = gt3r::platform::start_folder_pick(a->window(), "", gt3r::platform::FolderUse::Saves);
                              if (!pack_picking_) say("Could not open the folder picker.", true);
                          });
        });
        rows_.action("Car sound editor", "Build engine and exhaust banks", "open", [this, a] {
            if (!sound_editor_) sound_editor_ = std::make_unique<SoundEditor>(a->audio().voices());
            list_row_ = rows_.selected;
            list_first_ = rows_.scroll.first;
            rows_.selected = rows_.scroll.first = 0;
            editing_sound_ = true;
            message_.clear();
        });
        if (!app.vfs() || app.vfs()->mods().empty()) return;
        rows_.heading("Mods higher in the list take priority");
        for (const settings::ModPlace& place : places(app))
            for (const gt3r::ModInfo& m : app.vfs()->mods())
                if (m.id == place.id) {
                    const std::string name = m.version.empty() ? m.name : m.name + "  " + m.version;
                    auto open = [this, id = m.id] { open_mod(id); };
                    const auto* ext = app.overlays.find(m.id);
                    const bool single = ext && standalone_overlay(m);
                    PageRow& r = single
                        ? rows_.action(name, !ext->error.empty() ? "Error" : ext->active ? "On" : "Off", "settings", open)
                        : rows_.choice(name, {"Disabled", "Enabled"}, m.enabled, [this, a, id = m.id](size_t i) { enable_mod(*a, id, i == 1); });
                    if (!single) {
                        r.value = (m.for_disc ? r.value : "Incompatible disc") + "   " + contents(m);
                        if (format_warnings_.count(m.id)) r.value += "   Warning", r.bad = true;
                        if (!m.for_disc) r.change = nullptr;
                        r.press = open;
                        r.press_hint = "open";
                    }
                    const int index = int(rows_.rows.size()) - 1;
                    if (m.id == focus_mod_) rows_.selected = index, rows_.reveal();
                    if (m.for_disc && rows_.selected == index) selected_mod_ = m.id;
                    r.other = [this, a, id = m.id] { ask_remove(*a, id); }, r.other_hint = "Remove mod";
                }
    }

    static std::vector<settings::ModPlace> places(App& app) {
        std::vector<settings::ModPlace> out;
        for (const gt3r::ModInfo& m : app.vfs()->mods()) out.push_back({m.id, m.priority});
        settings::sort_places(out);
        return out;
    }

    const gt3r::ModInfo* find(App& app, const std::string& id) const {
        if (app.vfs())
            for (const gt3r::ModInfo& m : app.vfs()->mods())
                if (m.id == id) return &m;
        return nullptr;
    }

    void configure_mod(App& app, const std::string& id) {
        if (const auto* m = find(app, id); m && m->for_disc)
            editor_.open(app.window(), app.mods_dir(), *app.vfs(), app.config(), *m, mod_callbacks(app));
    }

    // One mod's page.
    void mod(App& app) {
        App* a = &app;
        const gt3r::ModInfo* m = find(app, mod_);
        if (!m) {
            mod_.clear();
            return mods(app);
        }
        page_title_ = m->name;
        rows_.heading(m->version.empty() ? m->name : m->name + "  " + m->version);
        const std::string id = m->id;
        const bool single = standalone_overlay(*m);
        if (m->for_disc) {
            selected_mod_ = id;
            std::string summary = "Priority " + std::to_string(m->priority);
            if (!m->settings.empty()) summary += "   " + count_text(m->settings.size(), "custom setting", "custom settings");
            else if (!m->shader_params.empty()) summary += "   " + count_text(m->shader_params.size(), "shader parameter", "shader parameters");
            rows_.action("Mod settings", summary, "open", [this, a, id] { configure_mod(*a, id); });
            if (!single) rows_.choice("Status", {"Disabled", "Enabled"}, m->enabled, [this, a, id](size_t i) { enable_mod(*a, id, i == 1); });
        } else {
            std::string discs;
            for (const std::string& d : m->discs) discs += (discs.empty() ? "" : ", ") + d;
            rows_.info("Compatible discs", discs);
        }
        if (const auto it = format_warnings_.find(id); it != format_warnings_.end())
            for (const auto& warning : it->second) rows_.info("Warning", warning).bad = true;
        if (const auto* ext = app.overlays.find(id); ext && !ext->error.empty())
            for (const auto& line : Ui::wrap(ext->error, 500)) rows_.info(line, "").bad = true;
        const std::vector<settings::ModPlace> all = places(app);
        size_t at = 0;
        for (size_t i = 0; i < all.size(); ++i)
            if (all[i].id == id) at = i;
        if (at > 0) rows_.action("Move up", "Above " + name_of(app, all[at - 1].id), "move", [this, a, all, at] { reorder(*a, all, at, -1); });
        if (at + 1 < all.size()) rows_.action("Move down", "Below " + name_of(app, all[at + 1].id), "move", [this, a, all, at] { reorder(*a, all, at, 1); });
        rows_.action("Mod folder", m->root, "open", [this, a, root = m->root] { show(*a, root); });
        rows_.action("Remove", "", "remove", [this, a, id] { ask_remove(*a, id); });
        rows_.info("Contents", contents(*m));
        if (!m->author.empty()) rows_.info("Author", m->author);
        for (const std::string& line : Ui::wrap(m->description, 560)) rows_.info(line, "");
        if (campaign_count(id)) {
            rows_.heading("GT Mode campaigns");
            for (const auto& c : campaigns_) {
                if (c.mod != id) continue;
                rows_.info(c.name, c.problem.empty() ? c.id : c.problem).bad = !c.problem.empty();
                if (!c.discs.empty()) rows_.info("Disc", campaign::join(c.discs, " or "));
                if (!c.parents.empty()) rows_.info("Parent campaigns", campaign::join(c.parents));
                if (!c.mods.empty()) rows_.info("Required mods", campaign::join(c.mods));
                if (!c.liveries.empty()) rows_.info("Required liveries", campaign::join(c.liveries));
            }
            rows_.info("Start a campaign", "Saved games > New game");
        }
        mod_shader_errors(app, *m);
        mod_makers(app, *m);
        mod_cars(app, *m);
        mod_events(app, *m);
    }
    // A mod's shader passes that are not drawn (the engine's render/mod_shaders.h), each with the first of the compiler's
    // messages (all of them in the log).
    void mod_shader_errors(App& app, const gt3r::ModInfo& m) {
        gt3r::render::ModShaders* shaders = app.gpu() ? app.gpu()->mod_shaders() : nullptr;
        if (!shaders || !m.active()) return;
        for (const gt3r::render::ModShaders::Error& e : shaders->errors()) {
            if (std::find(m.shaders.begin(), m.shaders.end(), e.path) == m.shaders.end()) continue;
            const size_t slash = e.path.find_last_of("/\\");
            rows_.info((slash == std::string::npos ? e.path : e.path.substr(slash + 1)) + " is not drawn", e.message.substr(0, e.message.find('\n')));
        }
    }
    // A mod's events (formats/db/mod_events.h): each one's title and hall, or why it is not in the game, and what of its file
    // this game does otherwise or leaves out.
    void mod_events(App& app, const gt3r::ModInfo& m) {
        if (m.events.empty()) return;
        rows_.heading("Events");
        db::SpecDb* sdb = m.active() ? app.db() : nullptr;
        if (!sdb) {
            rows_.info(count_text(m.events.size(), "event", "events"), m.active() ? "Vehicle database unavailable" : "Inactive");
            return;
        }
        if (sdb->prologue()) {
            rows_.info(count_text(m.events.size(), "event", "events"), "Prologue does not support custom events");
            return;
        }
        const db::ModEvents& events = sdb->mod_events();
        // A dealer's maker as the disc names it ("Ford"), for a one-make event's line.
        std::map<std::string, std::string> makers;
        try {
            for (const auto& car : CarCatalog::of(app)->cars())
                if (!car.maker_key.empty() && !car.maker.empty()) makers.emplace(car.maker_key, car.maker);
        } catch (const std::exception&) {
        }
        for (const db::ModEventStatus& e : events.statuses()) {
            if (e.mod != m.id) continue;
            const db::ModEventSeries* s = e.loaded() ? events.series_of(e.series + "_0000") : nullptr;
            std::string name = s ? s->title : e.file.substr(e.file.find_last_of("/\\") + 1);
            std::string where = e.error;
            if (s) {
                const auto maker = makers.find(db::mod_event_dealer(s->league));
                where = db::mod_event_destination(s->league, maker != makers.end() ? maker->second : std::string()) + ", " +
                        count_text(s->races.size(), "race", "races");
            }
            rows_.info(name, e.loaded() && !e.warnings.empty() ? where + "; " + e.warnings.front() : where);
            if (e.loaded())
                for (size_t i = 1; i < e.warnings.size() && i < 6; ++i) rows_.info("", e.warnings[i]);
        }
    }
    // A mod's makers (formats/db/mod_makers.h): each one's name, or why it is not in the game.
    void mod_makers(App& app, const gt3r::ModInfo& m) {
        if (m.makers.empty()) return;
        rows_.heading("Manufacturers");
        db::SpecDb* sdb = m.active() ? app.db() : nullptr;
        if (!sdb) {
            rows_.info(count_text(m.makers.size(), "manufacturer", "manufacturers"), m.active() ? "Vehicle database unavailable" : "Inactive");
            return;
        }
        if (sdb->prologue()) {
            rows_.info(count_text(m.makers.size(), "manufacturer", "manufacturers"), "Prologue does not support custom manufacturers");
            return;
        }
        for (const db::ModMakers::Status& s : sdb->mod_makers().statuses()) {
            if (s.mod != m.id) continue;
            const db::ModMakerDef* def = s.error.empty() ? sdb->mod_makers().by_key(s.key) : nullptr;
            const bool replaced = s.error.empty() && def && def->file != s.file; // (a later mod's file of the same key)
            rows_.info(s.name.empty() ? s.key : s.name, !s.error.empty() ? s.error : replaced ? "Replaced by " + def->mod : s.warnings.empty() ? "Loaded" : "Loaded with warning - " + s.warnings.front());
            if (s.error.empty())
                for (size_t i = 1; i < s.warnings.size() && i < 4; ++i) rows_.info("", s.warnings[i]);
        }
    }
    // A mod's cars (formats/db/mod_cars.h): each one's name, or why it is not in the game.
    void mod_cars(App& app, const gt3r::ModInfo& m) {
        if (m.cars.empty()) return;
        rows_.heading("Cars");
        db::SpecDb* sdb = m.active() ? app.db() : nullptr;
        if (!sdb) {
            rows_.info(count_text(m.cars.size(), "car", "cars"), m.active() ? "Vehicle database unavailable" : "Inactive");
            return;
        }
        if (sdb->prologue()) {
            rows_.info(count_text(m.cars.size(), "car", "cars"), "Prologue does not support custom cars");
            return;
        }
        for (const db::ModCarStatus& c : sdb->mod_cars().statuses()) {
            if (c.mod != m.id) continue;
            rows_.info(c.name.empty() ? c.label : c.name, c.loaded() ? (c.warnings.empty() ? "Loaded" : "Loaded with warning - " + c.warnings.front()) : c.error);
            if (c.loaded())
                for (size_t i = 1; i < c.warnings.size() && i < 4; ++i) rows_.info("", c.warnings[i]);
        }
    }

    std::string name_of(App& app, const std::string& id) const {
        const gt3r::ModInfo* m = find(app, id);
        return m ? m->name : id;
    }

    void reorder(App& app, const std::vector<settings::ModPlace>& all, size_t at, int direction) {
        try {
            // Keep the same reset baseline as edits made in Mod settings.
            for (const settings::ModPlace& p : settings::move_mod(all, at, direction)) {
                auto edit = gt3r::read_mod_settings(app.mods_dir(), p.id);
                edit.fields.front().value = std::to_string(p.priority);
                gt3r::save_mod_settings(app.mods_dir(), p.id, edit, std::atomic<bool>{false});
            }
        } catch (const std::exception& e) {
            say(e.what(), true);
        }
        app.rescan_mods();
    }

    void ask_remove(App& app, const std::string& id) {
        App* a = &app;
        const gt3r::ModInfo* m = find(app, id);
        if (!m) return;
        const auto message = campaign_count(id) ? "All mod files and drafts will be deleted. Saves stay." :
                                                  "This will delete the mod folder and all its contents.";
        question_.ask("Remove " + m->name + "?", {message, Ui::elide(m->root, 340)}, "Remove", "Keep", [this, a, id] {
            std::string error;
            a->course_ahead().forget(); // (it may be reading the mod's files)
            if (gt3r::remove_mod_folder(a->mods_dir(), id, &error)) say("Removed.");
            else say(error, true);
            mod_.clear();
            a->rescan_mods();
        });
    }

    void install(App& app, const std::string& path) {
        if (job_ || dump_.running()) return;
        page_ = kMods, mod_.clear(), sections_.focused = false;
        say("");
        job_ = std::make_unique<InstallJob>(path, app.mods_dir(), app.data_dir() + "mods-staging");
    }

    void register_pack(App& app, const std::string& picked) {
        if (job_ || dump_.running() || !app.disc() || !app.vfs()) return;
        std::string error;
        const auto serial = gt3r::texture_pack::pcsx2_serial(app.disc()->info().serial);
        const auto id = gt3r::texture_pack::register_pcsx2_pack(app.mods_dir(), picked, serial, error);
        if (id.empty()) return say(error, true);
        app.config().set(app.vfs()->mods_section(), id, "on");
        app.save_config();
        app.rescan_mods();
        say("Texture pack added.");
    }

    static std::string dump_dir(App& app) { return app.data_dir() + "textures/" + app.disc()->info().key; }

    void poll(App& app) {
        std::string path, error;
        if (archive_.take(path, error)) {
            if (!error.empty()) say(error, true);
            else if (!path.empty()) install(app, path);
        }
        if (pack_picking_) {
            if (const auto answer = gt3r::platform::take_folder_pick()) {
                pack_picking_ = false;
                using Kind = gt3r::platform::FolderAnswer::Kind;
                if (answer->kind == Kind::Picked) register_pack(app, answer->path);
                else if (answer->kind != Kind::Cancelled) say("Could not keep access to the selected folder.", true);
            }
        }
        if (dump_.finished()) {
            std::string message = dump_.message();
            const bool ok = dump_.ok();
            dump_.close(app);
            say(message, !ok);
        }
        if (!job_) return;
        switch (job_->stage()) {
        case InstallJob::Stage::Planned: {
            if (question_.open() || asked_) break;
            const gt3r::ModArchivePlan& plan = job_->plan();
            bool replaces = false;
            std::vector<std::string> lines;
            for (const gt3r::ArchiveMod& m : plan.mods) {
                replaces = replaces || m.replaces;
                if (lines.size() < 6) lines.push_back(m.name + (m.version.empty() ? "" : " " + m.version) + (m.replaces ? "  (replaces " + (m.installed_version.empty() ? std::string("the one there") : m.installed_version) + ")" : ""));
            }
            if (!replaces) {
                job_->install();
                break;
            }
            asked_ = true;
            question_.ask("Replace what is installed?", lines, "Replace", "Cancel", [this] { job_->install(), asked_ = false; });
            break;
        }
        case InstallJob::Stage::Done: {
            std::string names;
            for (const gt3r::ArchiveMod& m : job_->plan().mods) {
                names += (names.empty() ? "" : ", ") + m.name;
                check_installed_.insert(m.id);
            }
            job_.reset();
            app.rescan_mods();
            say("Installed: " + names);
            break;
        }
        case InstallJob::Stage::Failed:
            say("Not installed: " + job_->error(), true);
            job_.reset();
            break;
        default: break;
        }
        if (job_ && asked_ && !question_.open() && job_->stage() == InstallJob::Stage::Planned) job_.reset(), asked_ = false; // (cancelled)
    }

    struct Known {
        std::string path;
        bool there = false;
        std::optional<gt3r::platform::DiscRecord> record;
    };

    bool scripted_ = false;
    int page_ = 0, list_row_ = 0, list_first_ = 0;
    bool look_again_ = true, discs_known_ = false, message_bad_ = false, previewing_ = false, asked_ = false;
    bool bench_results_ = false, bench_running_ = false; // (the benchmark's results page; a run seen going)
    std::string page_title_, select_label_; // a sub-page's name in the title; the row to select when the page is built next
    bool song_list_ = false, music_picking_ = false, music_refused_ = false; // (Your music)
    PageRows rows_;
    gt3r::MenuSections sections_;
    UiRect stop_{};
    PageQuestion question_;
    std::vector<Known> discs_;
    gt3r::ModBrowser browser_;
    gt3r::ModSettingsEditor editor_;
    std::string selected_mod_, focus_mod_;
    std::unique_ptr<SoundEditor> sound_editor_;
    bool editing_sound_ = false;
    FileWindow archive_;
    // The save folder as the page shows it (looked at again when it changes).
    struct SavesView {
        std::string folder, shown;
        bool reachable = true;
    } saves_view_;
    bool save_picking_ = false;
    bool pack_picking_ = false;
    std::unique_ptr<InstallJob> job_;
    TextureDump dump_;
    std::string install_, message_, mod_;
    std::optional<u32> mods_seen_;
    std::set<std::string> check_installed_;
    std::map<std::string, std::set<std::string>> format_warnings_;
    std::vector<campaign::Manifest> campaigns_;
    // Your cameras: the camera whose page is open (0: the list), one to select in the list, a new one the editor may save.
    int camera_page_ = 0, select_camera_ = 0, new_camera_ = 0;
    FileWindow camera_file_;
    bool camera_import_ = false;
    std::vector<gt3r::race::CustomCamera> camera_export_;
    int naming_id_ = 0;
    TextField name_field_;
};

} // namespace

std::unique_ptr<Screen> make_settings_screen(App& app, int page, const std::string& install) { return std::make_unique<SettingsScreen>(app, page, install); }

} // namespace gt4r
