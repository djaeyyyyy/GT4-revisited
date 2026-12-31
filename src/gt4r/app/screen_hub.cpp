// The home screen with a disc open, and its Developer tools: the cars and courses by name, the menu
// pages, the asset browser.

#include "gt4r/app/app.h"
#include "gt4r/app/campaign_session.h"
#include "gt4r/app/screen_campaign_creator.h"
#include "gt4r/app/suspend_resume.h"
#include "gt4r/settings/wheel_choice.h"
#include "gt4r/app/screen_saves.h"
#include "app/launcher.h"
#include "gt4r/app/updates.h"
#include "gt4r/save/save_library.h"
#include "gt4r/race/suspend_ux.h"

#include "base/log.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/formats/model/mdls.h"
#include "gt4r/menu/project.h"
#include "gt4r/net/identity.h"
#include "disc/disc.h"
#include "gt4r_version.h"

#include <algorithm>

namespace gt4r {

namespace {

// The 3D viewer over the database's cars: each car's showroom model (car/menu/<model>), else its
// race model (car/lod/<model>).
std::unique_ptr<Screen> make_cars_screen(App& app) {
    std::vector<db::CarEntry> cars = app.db()->cars();
    std::vector<std::string> items;
    for (const db::CarEntry& c : cars) items.push_back(c.name.empty() ? c.label : c.name);
    return make_model_viewer("Cars", std::move(items), [cars](App& a, size_t i) {
        const db::CarEntry& c = cars[i];
        // The showroom model (its paints inside), else the race model with its paint file.
        for (const char* folder : {"car/menu/", "car/lod/"}) {
            const std::optional<Bytes> data = a.vfs()->read(folder + c.model);
            if (!data || !car::CarFile::is_car(*data)) continue;
            const std::optional<Bytes> pat = a.vfs()->read(folder + c.model + ".pat");
            db::SpecDb::WheelLayout l;
            car::Wheels w;
            if (a.db()->car_wheels(c.label, l)) {
                w.wheelbase = l.wheelbase;
                for (int k = 0; k < 2; ++k) w.outer_width[k] = l.outer_width[k], w.tire_diameter[k] = l.tire_diameter[k], w.tire_width[k] = l.tire_width[k];
            }
            return car::build_car(*data, pat ? ByteSpan(*pat) : ByteSpan{}, &w, car::Options{}, c.label);
        }
        throw FormatError("This car has no model on the disc (" + c.model + ").");
    });
}

// The same over the courses that have a file (crs/<label>).
std::unique_ptr<Screen> make_courses_screen(App& app) {
    std::vector<db::CourseEntry> courses;
    for (db::CourseEntry& c : app.db()->courses())
        if (app.vfs()->exists("crs/" + c.label)) courses.push_back(std::move(c));
    std::vector<std::string> items;
    for (const db::CourseEntry& c : courses) items.push_back(c.name.empty() || c.name == c.label ? c.label : c.name + "  (" + c.label + ")");
    return make_model_viewer("Courses", std::move(items), [courses](App& a, size_t i) {
        const std::optional<Bytes> data = a.vfs()->read("crs/" + courses[i].label);
        if (!data) throw FormatError("Could not read crs/" + courses[i].label);
        course::ModelOptions o;
        o.sky = true;
        return course::build_course_model(*data, o, courses[i].label);
    });
}

using gt3r::Launcher;
using gt3r::MenuIcon;

class HubScreen : public Screen {
public:
    explicit HubScreen(bool developer) : developer_(developer) {}

    bool menu_input_any_device() const override { return true; } // (a way to Settings whatever the controllers are set to)
    bool update_prompts() const override { return true; }      // (the update dialog at startup: app/updates.h)

    bool landscape_ui() const override { return true; }
    void cancel_contact() override { home_.cancel(); }

    void update(App& app, double dt) override {
        const std::string stamp = !developer_ && app.disc() ? suspend_saves_of(app).stamp() : std::string();
        if (home_.items.empty() || disc_ != app.disc() || stamp != suspend_stamp_) {
            suspend_stamp_ = stamp;
            build(app);
        }
        home_.badge = developer_ ? "" : updates().badge_text();
        const int action = home_.update(app.menu(), app.pointer(), dt);
        if (action == Launcher::kNone) return;
        try {
            switch (action) {
            case 0: app.push(make_cars_screen(app)); break;
            case 1: app.push(make_courses_screen(app)); break;
            case 2: app.push(make_browser_screen()); break;
            case 29: app.push(make_wheel_choice_screen()); break;
            case 31: { // Resolution beside the frame rate: on / off
                settings::Video v = app.video();
                v.fps_resolution = !v.fps_resolution;
                app.set_video(v);
                break;
            }
            case 3: app.show_open_dialog(); break;
            case 5: app.push(make_menu_viewer(app)); break;
            case 6: app.push(make_race_screen(app)); break;
            case 7: app.push(make_game_screen(app)); break;
            case 32: app.push(make_suspended_screen(app)); break;
            case 26: app.push(make_quick_race_screen(app)); break;
            case 30: app.push(make_event_creator_screen(app)); break;
            case 33: app.push(make_campaign_creator_screen(app)); break;
            case 28: app.push(make_online_game_screen(app)); break;
            case 8: app.push(make_controls_screen(app)); break;
            case 9: app.push(make_saves_screen(app)); break;
            case 22: app.push(make_save_editor(app)); break;
            case 27: app.push(make_database_screen(app)); break;
            case 34: app.push(make_achievements_screen()); break;
            case 20: app.push(make_settings_screen(app)); break;
            case 21: app.push(make_settings_screen(app, kModsPage)); break;
            case 23: app.push(make_hub_screen(true)); break;
            case Launcher::kDisc: app.push(make_settings_screen(app, kDiscPage)); break;
            case Launcher::kBack: app.pop(); return;
            case Launcher::kQuit: app.quit(); return;
            case Launcher::kUpdates: updates().open_dialog(); return;
            default: return;
            }
            error_.clear();
            disc_ = nullptr; // refresh notes on return without losing the focused action
        } catch (const std::exception& e) {
            error_ = e.what();
            LOG_WARN("Home screen: %s", e.what());
        }
    }

    void render(App& app, Ui& ui) override {
        if (home_.items.empty()) build(app);
        const DiscInfo& d = app.disc()->info();
        home_.notice = error_.empty() ? app.last_error() : error_;
        if (!d.problem.empty()) home_.notice = d.problem + "  " + home_.notice;
        else if (!d.verified) home_.notice += d.modified ? "  Modified release" : "  Unknown release. Compatibility may vary.";
        for (auto& item : home_.items)
            if (item.key == 8) item.note = ui.touch() ? "Touch screen" : app.input().device_name(0);
        home_.render(ui);
    }

private:
    void build(App& app) {
        disc_ = app.disc();
        const DiscInfo& d = disc_->info();
        home_.items.clear();
        home_.developer = developer_;
        home_.disc = d.description.empty() ? gt3r::short_serial(d.serial) : d.description;
        home_.release = gt3r::short_serial(d.serial) + "  v" + d.version;
        home_.version = "v" GT4R_VERSION;
        auto add = [this](int key, const char* name, MenuIcon icon, int col = 0, std::string note = {}) {
            home_.items.push_back({key, name, std::move(note), icon, col});
        };
        if (!developer_) {
#if !defined(SDL_PLATFORM_IOS)
            home_.quit = true;
#endif
            add(7, "Play", MenuIcon::Play);
            const bool prologue = d.game == Game::Prologue;
            if (!prologue) {
                const auto runs = suspend_saves_of(app).runs(race::suspend::RunList::IncludeOlder);
                if (!runs.empty())
                    add(32, runs.front().older_format() ? "Suspended race" : "Resume race", MenuIcon::Resume,
                        0, race::suspend::run_title(runs.front()));
            }
            add(26, "Quick race", MenuIcon::Flag);
            if (net::online_disc(d)) add(28, "Online battle", MenuIcon::Network);
            if (!prologue) {
                add(30, "Event creator", MenuIcon::Edit);
                add(33, "Campaign creator", MenuIcon::Edit);
            }
            add(27, "Car database", MenuIcon::Car);
            std::string player;
            try {
                const auto libraries = app.campaigns().libraries();
                const auto active = libraries.active();
                const auto saves = libraries.library(active);
                if (active.empty()) {
                    if (saves.holds_game(saves.current()))
                        if (db::SpecDb* db = app.db())
                            if (const auto game = saves.current_game(save::database_codes(*db)); game && game->readable) player = game->name;
                } else {
                    player = active;
                    for (const auto& m : app.campaigns().installed()) if (m.id == active) player = m.name;
                    home_.items.front().note = player;
                }
            } catch (const std::exception& e) {
                LOG_WARN("Current save: %s", e.what());
            }
            const auto& mods = app.vfs()->mods();
            const auto active = std::count_if(mods.begin(), mods.end(), [](const auto& mod) { return mod.active(); });
            add(20, "Settings", MenuIcon::Settings, 1);
            add(8, "Controls", MenuIcon::Controls, 1);
            add(21, "Mods", MenuIcon::Mods, 1, std::to_string(active) + " active");
            add(9, "Saved games", MenuIcon::Save, 1, player);
            add(22, "Save editor", MenuIcon::Edit, 1);
            add(34, "RetroAchievements", MenuIcon::Trophy, 1, "Casual Mode");
            add(23, "Developer tools", MenuIcon::Tools, 1);
            return;
        }
        size_t cars = 0, courses = 0;
        try {
            if (db::SpecDb* sdb = app.db()) {
                cars = sdb->cars().size();
                for (const db::CourseEntry& c : sdb->courses()) courses += app.vfs()->exists("crs/" + c.label);
            }
        } catch (const std::exception& e) {
            error_ = e.what();
        }
        if (cars) add(0, "Cars", MenuIcon::Car, 0, std::to_string(cars));
        const size_t menus = menu::list_projects([&app](const std::string& f) { return app.vfs()->list_dir(f); }).size();
        if (menus) add(5, "Menu pages", MenuIcon::Files, 0, std::to_string(menus) + " projects");
        if (cars) {
            const size_t own = settings::load_wheel_choice(app.save_dir()).size();
            add(29, "Wheel textures", MenuIcon::Settings, 1, own ? std::to_string(own) + " kept" : "");
        }
        if (courses) add(1, "Courses", MenuIcon::Flag, 0, std::to_string(courses));
        if (cars && courses && app.gpu()) add(6, "Test race", MenuIcon::Timer, 1);
        add(2, "Asset browser", MenuIcon::Files, 1, std::to_string(disc_->files().size()) + " files");
        add(31, "Show resolution with FPS", MenuIcon::Settings, 1, app.video().fps_resolution ? "On" : "Off");
    }
    bool developer_ = false;
    Launcher home_;
    const Disc* disc_ = nullptr;
    std::string suspend_stamp_;
    std::string error_;
};

} // namespace

std::unique_ptr<Screen> make_hub_screen(bool developer) { return std::make_unique<HubScreen>(developer); }

} // namespace gt4r
