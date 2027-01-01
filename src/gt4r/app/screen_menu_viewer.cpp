// The menu pages as the game's files describe them: a project's layout drawn with its own
// pictures, text and fonts; and the menus running (menu::Runtime): the game's scripts on those
// pages, from the boot project on. How the properties are drawn is in docs/formats/menu.md.

#include "gt4r/app/app.h"
#include "gt4r/race/gt4_achievements.h"
#include "gt4r/app/game_options.h"
#include "gt4r/app/page.h"
#include "gt4r/app/sixtieths.h"
#include "gt4r/app/menu_cars.h"
#include "gt4r/app/menu_advertise.h"
#include "gt4r/app/menu_cursor.h"
#include "gt4r/app/menu_loading.h"
#include "gt4r/app/menu_models.h"
#include "gt4r/app/menu_movies.h"
#include "gt4r/app/screen_saves.h"
#include "gt4r/save/host_files.h"
#include "gt4r/app/suspend_resume.h"
#include "gt4r/race/suspend_career.h"
#include "gt4r/race/suspend_checkpoint.h"
#include "gt4r/race/suspend_ux.h"
#include "gt4r/menu/app_button.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/keyboard_typing.h"
#include "gt4r/menu/game_network.h"
#include "gt4r/menu/no_card.h"
#include "gt4r/app/menu_page_drawer.h"
#include "gt4r/app/text_field.h"
#include "gt4r/app/logger_face.h"
#include "gt4r/app/menu_painter.h"
#include "gt4r/app/menu_pointer.h"
#include "app/menu_tools.h"
#include "gt4r/app/menu_slides.h"
#include "gt4r/app/online.h"
#include "gt4r/app/options_tiles.h"
#include "gt4r/app/photo_faces.h"
#include "gt4r/app/presence.h"
#include "gt4r/net/lobby.h"

#include "base/log.h"
#include "formats/text/charset.h"
#include "formats/text/text_layout.h"
#include "platform/render_scale.h"
#include "gt4r/audio/app_sound.h"
#include "gt4r/menu/font.h"
#include "gt4r/menu/game_settings.h"
#include "gt4r/menu/project.h"
#include "gt4r/menu/race_natives.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/photo/photo_camera.h"
#include "gt4r/menu/native.h"
#include "gt4r/menu/runtime_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <map>
#include <set>

namespace gt4r {

namespace {

// Resume paths from Home and the title both need the card the checkpoint verified. Initialize
// autosave at load time so the first result after a cold start is recognized as a change.
bool resume_career(menu::Runtime& rt, const sim::suspend::LaunchShell& launch, std::string& err) {
    const auto handle = menu::active_save_handle(rt, launch.save_card_id);
    const auto natives = menu::natives_of(rt);
    if (!handle || !handle->save || !natives || handle->save->exists() != 0) {
        err = race::suspend::failure_message(race::suspend::FailureKind::SaveMissing);
        return false;
    }
    std::string why;
    if (!race::suspend::restore_career(launch, *handle->save, handle->codes, rt.game(), &why)) {
        LOG_WARN("Resume: career restore refused: %s", why.c_str());
        err = race::suspend::failure_message(race::suspend::FailureKind::CareerMovedOn);
        return false;
    }
    natives->card_save = handle->save;
    natives->game_loaded();
    return true;
}

// A call of the scripts' sound object, played (audio/menu_sound.h has what each does). The
// calls of its `midi` and `stream` objects are not played yet.
void play_sound_call(audio::MenuSound& s, const menu::SoundCall& c) {
    if (c.object != "sound") return;
    auto text = [&c](size_t i) { return i < c.args.size() ? c.args[i].to_string() : std::string(); };
    auto number = [&c](size_t i, float otherwise) { return i < c.args.size() && c.args[i].is_number() ? c.args[i].as_float() : otherwise; };
    const std::string& m = c.method;
    if (m == "play") s.play(text(0));
    else if (m == "load") c.args.empty() ? s.load() : s.load(text(0));
    else if (m == "unload") s.unload();
    else if (m == "keepMusic") s.keep_music(text(0));
    else if (m == "startMusic") s.start_music(text(0));
    else if (m == "stopMusic") s.stop_music();
    else if (m == "fadeOutMusic") s.fade_out_music(number(0, 1.0f));
    else if (m == "fadeInMusic") s.fade_in_music(text(0), number(1, 1.0f));
    else if (m == "startStream") s.start_stream(text(0), text(1));
    else if (m == "startStreamEx") s.start_stream(text(0), text(1), int(number(2, -1)), number(3, 0) != 0, number(4, 1.0f));
    else if (m == "stopStream") s.stop_stream();
    else if (m == "pauseStream") s.pause_stream(number(0, 1) != 0);
}


class MenuViewer : public Screen {
public:
    // `player`: the game itself (make_game_screen): from power on, no lists, no log beside the
    // pages; leaving the menus leaves the screen.
    int title_frames_ = 0; // frames the game's title has been up (the update dialog waits for it: update_prompts)
    bool autodemo_ = false; // the title's time-out is playing its demonstrations (menu::autodemo_step)
    bool attract_replay_ = false; // the race asked for is one of them (RaceStart::attract)

    explicit MenuViewer(App& app, bool player = false, campaign::Launch launch = {}, bool online = false,
                        std::optional<race::suspend::Checkpoint> resume = std::nullopt)
        : launch_(std::move(launch)), previous_(app.playing_campaign()), player_(player), pending_resume_(std::move(resume)) {
        if (player_ && !online) app.achievements.reset_progress();
        if (launch_.fresh) new_card_ = launch_.card;
        start_boot_ = player;
        online_start_ = online;
        const auto list = [&app](const std::string& folder) { return app.vfs()->list_dir(folder); };
        for (const std::string& name : menu::list_projects(list)) {
            const std::vector<std::string> languages = menu::project_languages(list, name);
            // (the disc's own language where the project has it: Europe's projects also hold DB, the text's ids)
            std::string language = languages.empty() ? std::string("US") : languages[0];
            if (Disc* disc = app.disc(); disc && std::find(languages.begin(), languages.end(), disc->info().language) != languages.end())
                language = disc->info().language;
            projects_.push_back({name, language});
        }
        // GT4R_MENU="project=boot,page=LanguageRoot,state=2,full=1,run=1": what a scripted run opens.
        // "arg=MusicRoot": the project's argument, the page it opens on;
        // "boot=1": the menus run from the game's first project, as from power on; "card=none"
        // (no memory card), "card=saved" (one with a saved game), "credits=N" for that run;
        // "timing=1" logs the frame times and the pages' drawing every 300 frames.
        if (const char* env = std::getenv("GT4R_MENU")) {
            std::string spec = env;
            size_t at = 0;
            while (at < spec.size()) {
                const size_t end = std::min(spec.find(',', at), spec.size());
                const std::string item = spec.substr(at, end - at);
                at = end + 1;
                const size_t eq = item.find('=');
                if (eq == std::string::npos) continue;
                const std::string key = item.substr(0, eq), value = item.substr(eq + 1);
                if (key == "project") start_project_ = value;
                else if (key == "page") start_page_ = value;
                else if (key == "state") state_ = std::atoi(value.c_str());
                else if (key == "full") full_ = value != "0";
                else if (key == "run") start_run_ = value != "0";
                else if (key == "boot") start_boot_ = value != "0";
                else if (key == "card") card_ = value;
                else if (key == "arg") arg_ = value; // the project's argument (main::game.next_menu_arg)
                else if (key == "credits") credits_ = std::atoll(value.c_str());
                else if (key == "timing") timing_ = value != "0";
                else if (key == "photo") start_photo_ = value; // a photo shoot on this course, of `car`
                else if (key == "car") start_car_ = value;
                else if (key == "advertise") advertise_on_ = value != "0";
            }
        }
    }

    bool follows_aspect() const override { return runtime_ || player_; }
    bool landscape_ui() const override { return !follows_aspect(); }
    bool menu_input_any_device() const override { return landscape_ui(); }
    bool holds_dynamic_resolution() const override { return true; }
    void on_event(App&, const SDL_Event& e) override {
        if (car_zoom_) car_zoom_->event(e, *runtime_, boxes_, page_x_, page_scale_);
        // The app sent to the background (a phone's system may end it there): the game saved as when the player leaves it.
        if (e.type == SDL_EVENT_WILL_ENTER_BACKGROUND && runtime_ && player_) menu::autosave(*runtime_);
        if (!typing_on_) return;
        if (e.type == SDL_EVENT_TEXT_INPUT && e.text.text) typing_.type(e.text.text);
        if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) {
            const SDL_Keycode k = e.key.key;
            const bool enter = k == SDLK_RETURN || k == SDLK_KP_ENTER, back = k == SDLK_BACKSPACE;
            if (!enter && !back && !(k >= 0x20 && k < 0x7F)) return; // (arrows, Escape and the rest keep their menu meaning)
            if (e.type == SDL_EVENT_KEY_UP) return void(typing_held_.erase(int(e.key.scancode)));
            typing_held_.insert(int(e.key.scancode));
            if (enter && !e.key.repeat) typing_.type("\n");
            if (back) typing_.type("\b");
        }
    }
    gt3r::TouchLayout touch_layout() const override { return follows_aspect() && !suspend_prompt_.active ? gt3r::TouchLayout::Menu : gt3r::TouchLayout::None; } // (the game's menus: the pad)

    // The game's title (Arcade's top page): the update dialog may open over it; the Discord status says which menus run.
    std::pair<std::string, std::string> where() const {
        if (!runtime_ || !runtime_->project() || runtime_->open_pages().empty()) return {};
        return {runtime_->project()->name(), runtime_->open_pages().front()->data.name()};
    }
    void cancel_contact() override { drag_ = {}; }
    bool update_prompts() const override { return player_ && title_frames_ >= 180; } // (the title shown a moment: faded in)
    bool presence(App&, net::PresenceText& t) override {
        if (!player_) return false;
        const auto [project, page] = where();
        t = net::menu_presence(project, page);
        if (const net::Lobby& l = net::lobby(); l.active()) { // the Multi-LAN Race's lobby, whatever page is up
            t.details = "Multi-LAN Race";
            t.state = l.host() ? "Hosting a lobby" : "In a lobby";
            t.party_size = l.count(), t.party_max = 6; // (six players at most: the pregrid's slots)
        }
        return !t.details.empty();
    }

    void update(App& app, double dt) override {
        step_time_ += dt;
        title_frames_ = where() == std::pair<std::string, std::string>{"arcade", "TopRoot"} ? title_frames_ + 1 : 0;
        const MenuInput& m = app.menu();
        if (start_boot_) {
            start_boot_ = false, start_project_.clear();
            run(app, true);
            if (resume_launched_) {
                resume_launched_ = false;
                return;
            }
            if (runtime_ && !start_photo_.empty() && app.gpu()) {
                menu::RaceRequest q;
                q.sequence = "photo_shoot", q.course = start_photo_, q.car = start_car_;
                race_ = q;
                start_photo_.clear();
                return rt_photo(app);
            }
        }
        if (!start_project_.empty()) {
            for (size_t i = 0; i < projects_.size(); ++i)
                if (projects_[i].name == start_project_) project_sel_ = int(i);
            start_project_.clear();
            open(app);
            for (size_t i = 0; i < pages_.size(); ++i)
                if (pages_[i]->name == start_page_) page_sel_ = int(i);
            projects_list_.focus(project_sel_);
            pages_list_.focus(page_sel_);
            if (start_run_ && project_) run(app, false);
        }
        if (runtime_) return update_running(app, m);
        if (player_) { // the menus left (or failed to start: the error shown until a key)
            if (error_.empty() || m.pressed(PadButton::Cross) || m.pressed(PadButton::Triangle)) app.pop();
            return;
        }
        // The inspection tools own the pointer only until a script begins.
        const auto& actions = app.pointer();
        const int tool = tools_.clicked(actions, Back);
        if (tool == Back || m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) {
            if (full_) full_ = false, pages_list_.focus(page_sel_);
            else if (project_) close();
            else app.pop();
            return;
        }
        if (m.pressed(PadButton::Square) || tool == State)
            state_ = state_ == 0 ? kFocusBits : state_ == kFocusBits ? kActive : state_ == kActive ? kInsensitive : 0;
        if (!project_) {
            if (projects_.empty()) return;
            const int hit = projects_list_.update(m, actions, dt, int(projects_.size()), 25);
            project_sel_ = projects_list_.selected;
            if (hit >= 0) return open(app);
            if (m.pressed(PadButton::Start) || tool == Boot) run(app, true);
            return;
        }
        const int count = int(pages_.size());
        if (count) {
            if (!full_) {
                pages_list_.update(MenuInput{}, actions, dt, count);
                page_sel_ = pages_list_.selected;
            }
            const int delta = m.vertical() - (m.pressed(PadButton::L1) ? 25 : 0);
            if (delta) pages_list_.focus(page_sel_ = std::clamp(page_sel_ + delta, 0, count - 1));
            if (tool == Expand || m.pressed(PadButton::Cross)) {
                if (full_) pages_list_.focus(page_sel_);
                full_ = !full_;
                pages_list_.cancel();
            }
        }
        if (tool == Run || m.pressed(PadButton::R1)) run(app, false);
    }

    void render(App& app, Ui& ui) override {
        if (runtime_) return render_running(ui);
        if (player_) {
            // Black before the menus start (the frame drawn before the first update) and after they end (before the pop);
            // the message only when they failed to start.
            ui.fill(0, 0, ui.width(), Ui::kHeight, {0, 0, 0});
            if (error_.empty()) return;
            float y = Ui::kHeight / 2 - 20;
            for (const std::string& line : Ui::wrap("The game could not start: " + error_, ui.width() - 80)) ui.text_center(y, line, colors::kBad), y += 12;
            ui.footer("{Cross}: back");
            return;
        }
        const auto& palette = ui.palette();
        gt3r::UiRect body = gt3r::menu_body(ui);
        if (project_ && full_ && page_sel_ < int(pages_.size())) {
            // A clean, full-height 4:3 page. Tap the image to return to the list.
            tools_.clear();
            tools_.add({0, 0, ui.width(), ui.height()}, Expand);
            const float scale = std::min(ui.width() / 640, ui.height() / 480);
            ui.fill(0, 0, ui.width(), ui.height(), {0, 0, 0});
            drawer_->draw(*project_, *pages_[size_t(page_sel_)], (ui.width() - 640 * scale) / 2,
                          (ui.height() - 480 * scale) / 2, scale, state_);
            return;
        }
        if (!project_) {
            tools_.header(ui, "Menu projects", std::to_string(projects_.size()) + " projects", Back, {{Boot, "Run from boot"}});
            if (!error_.empty()) body = gt3r::menu_message(ui, body, error_, true);
            projects_list_.draw(ui, body, int(projects_.size()), [&](int i, gt3r::UiRect box, bool current, bool held) {
                const auto& entry = projects_[size_t(i)];
                gt3r::menu_row(ui, box, entry.name, entry.language + "   >", current, false, true, held);
            });
            if (projects_.empty()) gt3r::menu_note(ui, body, "No menu projects found");
            gt3r::menu_footer(ui, "{Cross} Open   {L1}/{R1} Page   {Start} Run from boot   {Triangle} Back");
            return;
        }
        const char* state = state_ == kFocusBits ? "Focused" : state_ == kActive ? "Active" : state_ == kInsensitive ? "Unavailable" : "At rest";
        tools_.header(ui, project_->name(), project_->module_name() + "   /   " + project_->language(), Back,
                      {{State, state, state_ != 0, 106}, {Expand, "Full screen"}, {Run, "Run script"}});
        if (!error_.empty()) body = gt3r::menu_message(ui, body, error_, true);
        const float list = std::floor(body.w * 0.38f);
        const int n = int(pages_.size());
        pages_list_.draw(ui, {body.x, body.y, list, body.h}, n, [&](int i, gt3r::UiRect box, bool current, bool held) {
            gt3r::menu_row(ui, box, pages_[size_t(i)]->name, "", current, false, true, held);
        });
        const gt3r::UiRect preview{body.x + list + 4, body.y, body.w - list - 4, body.h};
        if (page_sel_ < n) {
            const auto& page = *pages_[size_t(page_sel_)];
            const float scale = std::min(preview.w / 640, (preview.h - 24) / 480);
            const float x = preview.x + (preview.w - 640 * scale) / 2, y = preview.y + (preview.h - 24 - 480 * scale) / 2;
            ui.fill(x, y, 640 * scale, 480 * scale, {0, 0, 0});
            drawer_->draw(*project_, page, x, y, scale, state_);
            tools_.add(preview, Expand);
            ui.label({preview.x, preview.bottom() - 24, preview.w, 24},
                     std::to_string(drawer_->widgets_drawn) + " widgets", 14, palette.muted, 0.5f);
        } else gt3r::menu_note(ui, preview, "No pages");
        gt3r::menu_footer(ui, "{Up/Down} Page   {Cross} Full screen   {Square} State   {R1} Run script   {Triangle} Back");
    }

private:
    enum { Back = 1, Boot, Expand, State, Run };
    gt3r::MenuTools tools_;
    gt3r::MenuList projects_list_, pages_list_;
    struct Entry {
        std::string name, language;
    };

    void open(App& app) {
        if (projects_.empty()) return;
        const Entry& e = projects_[size_t(project_sel_)];
        try {
            project_ = std::make_unique<menu::Project>([&app](const std::string& path) { return app.vfs()->read(path); }, e.name, e.language);
            drawer_ = std::make_unique<PageDrawer>(app);
            pages_.clear();
            for (const Widget& page : project_->pages()) pages_.push_back(LiveWidget::build(page, nullptr));
            page_sel_ = 0;
            pages_list_.reset();
            error_.clear();
        } catch (const std::exception& ex) {
            close();
            error_ = ex.what();
            LOG_WARN("Menu viewer: %s", ex.what());
        }
    }
    void close() {
        for (auto& p : pages_) p->clear();
        pages_.clear(), drawer_.reset(), project_.reset(), error_.clear();
    }

    // The menus running: the game's scripts on its pages. `from_boot`: from the project the
    // game starts with; else the project selected, in the world the main script sets up.
    void run(App& app, bool from_boot) {
        try {
            menu::Runtime::Config config;
            gt3r::Vfs* vfs = app.vfs();
            config.list = [vfs](const std::string& folder) { return vfs->list_dir(folder); };
            Disc* disc = app.disc();
            if (disc) config.program_image = [disc] { return disc->program_image(); };
            if (disc) config.region = disc->info().region, config.product = disc->info().product; // (Prologue: "jp", its units, PS and kgfm)
            config.data_dir = launch_.dir.empty() ? app.games_dir() : launch_.dir;
            if (player_) {
                app_ = &app;
                app.play_campaign(launch_.campaign);
                config.campaign = launch_.campaign;
                config.overlays = &app.overlays;
                config.campaign_test = launch_.test;
                mods_seen_ = app.mods_generation();
                if (!launch_.test && !online_start_ && !launch_.dir.empty())
                    config.remember_career = [libs = app.campaigns().libraries(), id = launch_.id()] { return libs.remember(id); };
                if (config.campaign) app.db(); // install liveries before the menus build the race database
            }
            config.console_card = !card_.empty(); // (GT4R_MENU card=: the original's card pages)
            // A suspended championship can belong to a different slot than
            // the library's current one. Open the exact slot we validated.
            config.new_card = launch_.card;
            config.gt3r_dir = gt3r_data_dir(), config.choose_earlier_save = true; // (the Status page's transfer: screen_earlier_saves.cpp)
            if (config.campaign && config.campaign->rules.transfer) config.earlier_save_dir = app.games_dir();
            while (!config.data_dir.empty() && (config.data_dir.back() == '/' || config.data_dir.back() == '\\')) config.data_dir.pop_back();
            if (!projects_.empty()) config.language = projects_[size_t(std::clamp(project_sel_, 0, int(projects_.size()) - 1))].language;
            achievement_files_ = {};
            runtime_ = std::make_unique<menu::Runtime>([vfs, this](const std::string& path) {
                achievement_files_.read(path);
                return vfs->read(path);
            }, config);
            car_zoom_ = MenuCarZoom::for_disc(disc);
            if (card_ == "none") runtime_->game().card.connected = false;
            else if (card_ == "saved") runtime_->game().card.has_game_data = true, runtime_->game().username = "Player"; // a stand-in for a saved game
            if (credits_ >= 0) runtime_->game().money = credits_;
            if (!arg_.empty()) runtime_->game().next_menu_arg = arg_, arg_.clear();
            app_ = &app;
            online_ = std::make_unique<OnlineMenus>(app, *runtime_);
            runtime_->stream_playing = [&app] { return app.sound() && app.sound()->menu().is_playing_stream(); };
            runtime_->on_sound = [&app](const menu::SoundCall& call) {
                audio::AppSound* sound = app.sound();
                // (The photo mode's camera: its shutter's effect bank.)
                if (sound && call.object == "sound" && call.method == "loadShutter") sound->library_ptr()->set_shutter(call.args.empty() ? std::string() : call.args[0].to_string());
                else if (sound) play_sound_call(sound->menu(), call);
            };
            // The options' menu volumes (game_settings.h).
            // Prologue's options have the music on or off only (its option object's menu_bgm, race_bgm, replay_bgm: no volume
            // property), and its music plays at full level (its saved states' music master 16383).
            const bool prologue_disc = disc && disc->info().game == Game::Prologue;
            if (prologue_disc)
                if (audio::AppSound* sound = app.sound()) sound->menu().set_music_option(1.0f);
            runtime_->on_options = [&app, prologue_disc](const menu::GameSettings& s) {
                if (audio::AppSound* sound = app.sound())
                    sound->menu().set_music_option(prologue_disc ? 1.0f : s.menu.music), sound->menu().set_effect_option(s.menu.effects);
            };
            // A transition that covered the page comes in once the next page has been drawn out of sight (see
            // build_next_page) and its cars are built; at once when it brings no page (no page drawn and the scripts
            // with nothing left to do but wait for events), or when the menus are not being drawn (more steps without a
            // picture than a slow picture's catching up makes). A cross transition's frozen picture is held until it has
            // darkened to black first (kFrozenFrames). Times are the menus' steps, not pictures: the display's rate and a
            // slow picture's catching up change neither.
            runtime_->transition_ready = [this] {
                if (runtime_->frame() > drawn_frame_ + kUndrawnFrames) return true;
                if (!gate_on_) return false; // not drawn waiting yet: the next picture starts the hold
                const u64 held = runtime_->frame() - gate_start_;
                if (gate_frozen_ && held < kFrozenFrames) return false;
                // (A page opened since the hold began is drawn out of sight first, even with the scripts idle: coming in
                // before that, its own script's cover, put up as it opens, would darken it again.)
                if (gate_built_ ? !cars_loading() : !runtime_->script_running() && !page_opened()) return true;
                return held > u64((gate_frozen_ ? kFrozenFrames : 0) + kGateFrames);
            };
            // The page a transition leaves is drawn once before the next opens: a slow picture's catching up takes several
            // steps at once, and the next page opened in them was the one held and darkened, then came in again.
            runtime_->transition_shown = [this] { return gate_on_ || runtime_->frame() > drawn_frame_ + kUndrawnFrames; };
            live_drawer_ = std::make_unique<PageDrawer>(app);
            PageDrawer* drawer = live_drawer_.get();
            // The movie faces: played in their place; their events go to the scripts' event thread.
            movies_ = std::make_unique<MenuMovies>(app.renderer(), *vfs, app.audio().output_device_id(), app.audio().music_volume());
            menu::Runtime* runtime = runtime_.get();
            movies_->on_event = [runtime](LiveWidget& face, const std::string& function) {
                auto e = std::make_shared<menu::Object>("MScriptEvent");
                e->set("module", menu::widget_value(face.self()));
                e->set("function", script::Value::string(function));
                runtime->push_event(menu::object_value(e));
            };
            MenuMovies* movies = movies_.get();
            movies_->other_still = [&app](const std::string& name) -> const gt3r::Tex1::Image* {
                const size_t slash = name.find_last_of('/');
                return app.db() ? app.db()->mod_course_screen(slash == std::string::npos ? name : name.substr(slash + 1)) : nullptr;
            };
            movies_->expand_alpha = [runtime] { return runtime->movie_expand_alpha; };
            cars_ = std::make_unique<MenuCars>(app);
            cars_->movies = movies_.get(), cars_->on_event = movies_->on_event;
            MenuCars* cars = cars_.get();
            models_ = std::make_unique<MenuModels>(app);
            loading_ = std::make_unique<MenuLoading>(app);
            if (from_boot && advertise_on_) advertise_ = std::make_unique<MenuAdvertise>(app);
            MenuModels* models = models_.get();
            slides_ = std::make_unique<MenuSlides>(app);
            MenuSlides* slides = slides_.get();
            if (!photos_) photos_ = std::make_unique<PhotoFaces>(app);
            PhotoFaces* photos = photos_.get();
            photos->picture = [this]() { return runtime_ ? runtime_->photo_picture.get() : nullptr; };
            slides->card_list = [this]() { return runtime_ ? menu::slide_folders(*runtime_) : std::vector<std::string>{}; };
            slides->card_photo = [this](const std::string& folder) { return runtime_ ? menu::slide_photo(*runtime_, folder) : std::nullopt; };
            drawer->draw_live = [movies, cars, models, slides, photos](const LiveWidget& face, menu::Project* project, const std::string& page, const Rect& at, const SDL_FRect& dst, float opacity) {
                if (face.is("MovieFace")) movies->draw(face, dst, opacity);
                else if (face.is("CarFace")) cars->draw(face, project, page, at, dst, opacity);
                else if (face.is("ModelFace")) models->draw(face, project, page, at, dst, opacity);
                else if (face.is("SlideShowFace")) slides->draw(face, at, dst, opacity);
                else if (face.is("PhotoRenderFace")) photos->draw(at, dst, opacity);
            };
            menu::text_measure().measure = [drawer](const LiveWidget& face, float& w, float& h) { drawer->measure(face, w, h); };
            cursor_ = {};
            runtime_->boot();
            if (pending_resume_) {
                race::suspend::Checkpoint cp = std::move(*pending_resume_);
                pending_resume_.reset();
                std::string err;
                if (!resume_career(*runtime_, cp.launch, err)) {
                    stop();
                    error_ = err;
                    return;
                }
                runtime_->finish();
                std::unique_ptr<Screen> race = make_suspended_race_screen(app, std::move(cp), runtime_.get());
                resume_launched_ = true;
                cover(app, std::move(race));
                return;
            }
            if (const script::Value root = runtime_->vm().lookup("MpegRoot"); root.kind == script::Kind::String) movies_->set_root(root.as_string());
            if (const script::Value n = runtime_->vm().lookup("DemonstrationSlideNum"); n.is_number()) slides_->set_count(int(n.as_float()));
            race_.reset();
            // A new game chosen on the saved games' page: Gran Turismo 4's boot at its name entry (Prologue has no such page).
            if (from_boot && !new_card_.empty() && !runtime_->is_prologue()) runtime_->game().next_menu_arg = "EntryRoot";
            if (from_boot && online_start_ && online_->available()) {
                // The home screen's Online battle: Arcade's Multi-LAN Race asked for at once (the online lobby next), the saved game
                // loaded; leaving the lobby is leaving for the home screen.
                menu::ask_for_lan_battle(*runtime_);
            } else {
                online_start_ = false;
                runtime_->start_project(from_boot || projects_.empty() ? runtime_->first_project() : projects_[size_t(project_sel_)].name);
            }
            new_card_.clear();
        } catch (const std::exception& ex) {
            stop();
            error_ = ex.what();
            LOG_WARN("Menu viewer: %s", ex.what());
        }
    }
    // The game from its start again with another game (`load`: its folder) or a new one (`new_card`), the one played saved before.
    std::string restart(campaign::Launch next) {
        if (!runtime_ || !app_) return "The game is no longer running.";
        App& app = *app_;
        if (const auto n = menu::natives_of(*runtime_); n && runtime_->game().valid_game_data && !n->unreadable &&
                n->saved_print && n->saved_print != menu::game_print(*n)) {
            const auto why = menu::save_game_now(*runtime_);
            if (!why.empty()) return why;
        } else menu::autosave(*runtime_);
        if (!next.fresh && !app.campaigns().libraries().select(next.id(), next.card)) return "Could not select this saved game.";
        stop();
        app.achievements.reset_progress();
        launch_ = std::move(next);
        new_card_ = launch_.fresh ? launch_.card : std::string();
        advertise_on_ = false, skip_opening_ = true;
        run(app, true);
        return {};
    }
    // The transitions' pictures (the screen can go without stop(): another disc chosen; the app ends with the screens
    // before the renderer).
public:
    ~MenuViewer() override {
        if (runtime_ && player_) menu::autosave(*runtime_); // (the app ends with the game being played: saved as when it is left)
        release_pictures();
        if (app_ && player_) app_->play_campaign(previous_);
        if (launch_.test) host::remove_all(launch_.dir);
    }

private:
    void release_pictures() {
        for (SDL_Texture** t : {&held_, &trail_, &built_, &page_picture_})
            if (*t) SDL_DestroyTexture(*t), *t = nullptr;
    }
    // Another screen over the menus (a race, a photo shoot, the saves, our controls): they are not drawn under it, so
    // their pictures and the cars' and models' drawing targets are let go now, and made again when the menus are next drawn.
    void cover(App& app, std::unique_ptr<Screen> screen) {
        release_pictures();
        if (cars_) cars_->release_pictures();
        if (models_) models_->release_pictures();
        app.push(std::move(screen));
    }
    void stop() {
        typing_stop();
        car_zoom_.reset();
        if (app_) app_->course_ahead().drop();
        release_pictures();
        gate_on_ = false;
        menu::text_measure().measure = nullptr;
        movies_.reset(), cars_.reset(), models_.reset(), slides_.reset(), loading_.reset(), advertise_.reset(), live_drawer_.reset(), online_.reset(), runtime_.reset(), race_.reset();
        if (app_)
            if (audio::AppSound* sound = app_->sound()) sound->stop();
    }

    void update_running(App& app, const MenuInput& m) {
        if (runtime_->take_suspend_exit()) {
            stop();
            if (player_) app.pop();
            return;
        }
        if (player_ && app.disc()) {
            const std::string stamp = suspend_saves_of(app).stamp();
            if (stamp != suspend_stamp_) {
                suspend_stamp_ = stamp;
                suspend_runs_ = suspend_saves_of(app).runs();
            }
        }
        if (suspend_prompt_.active) {
            const SuspendPrompt::Choice c = suspend_prompt_.update(app, m);
            if (c == SuspendPrompt::Choice::Resume) {
                const u64 id = suspend_prompt_.run_id;
                const auto it = std::find_if(suspend_runs_.begin(), suspend_runs_.end(),
                                             [id](const race::suspend::SuspendedRun& r) { return r.probe.resume && r.probe.resume->run_id == id; });
                if (it != suspend_runs_.end()) {
                    const race::suspend::SuspendSaves saves = suspend_saves_of(app);
                    std::string io_err;
                    if (const auto rec = saves.store(it->kind).read(&io_err)) {
                        try {
                            race::suspend::Checkpoint cp = race::suspend::parse_checkpoint(rec->bytes);
                            std::string err;
                            if (check_suspend_identity(app, cp.identity, &err) &&
                                race::suspend::valid_launch_context(cp.context, cp.launch, &err)) {
                                if (cp.launch.career_linked) {
                                    if (resume_career(*runtime_, cp.launch, err)) {
                                        pending_start_.reset();
                                        if (!runtime_->finished()) runtime_->finish();
                                        if (audio::AppSound* sound = app.sound()) sound->menu().stop_music(), sound->menu().stop_stream();
                                        cover(app, make_suspended_race_screen(app, std::move(cp), runtime_.get()));
                                        return;
                                    }
                                } else {
                                    pending_start_.reset();
                                    if (audio::AppSound* sound = app.sound()) sound->menu().stop_music(), sound->menu().stop_stream();
                                    cover(app, make_suspended_race_screen(app, std::move(cp)));
                                    return;
                                }
                            }
                            if (!err.empty()) error_ = err;
                        } catch (const std::exception& e) {
                            LOG_WARN("Suspend prompt resume failed: %s", e.what());
                        }
                    }
                }
                pending_start_.reset();
                cover(app, make_suspended_screen(app));
            } else if (c == SuspendPrompt::Choice::StartAnyway) {
                end_suspended_run(app, suspend_prompt_.run_id);
                suspend_stamp_.clear();
                if (pending_start_) {
                    RaceStart start = std::move(*pending_start_);
                    pending_start_.reset();
                    if (audio::AppSound* sound = app.sound()) sound->menu().stop_music(), sound->menu().stop_stream();
                    cover(app, make_race_screen(app, start));
                }
            } else if (c == SuspendPrompt::Choice::Cancel) {
                pending_start_.reset();
                menu::GameState& g = runtime_->game();
                if (g.next_menu_project.empty()) g.next_menu_project = g.major_menu_project.empty() ? std::string("arcade") : g.major_menu_project;
                runtime_->advance();
            }
            return;
        }
        // Title screen discovery button click/tap.
        if (resume_button_.w > 0 && where() == std::pair<std::string, std::string>{"arcade", "TopRoot"}) {
            for (const gt3r::PointerInput::Action& a : app.pointer())
                if (a.kind == gt3r::PointerInput::Action::Kind::Click && resume_button_.contains(a.x, a.y)) {
                    cover(app, make_suspended_screen(app));
                    return;
                }
        }
        // Mods installed or switched since: their new cars into the menus' database and makers' lists (an online download).
        if (app.mods_generation() != mods_seen_) {
            mods_seen_ = app.mods_generation();
            if (launch_.campaign) {
                std::string why;
                const auto checked = app.campaigns().find(launch_.id(), why);
                if (!checked || checked->fingerprint != launch_.campaign->fingerprint) {
                    menu::autosave(*runtime_);
                    stop();
                    error_ = why.empty() ? "Campaign changed. Reopen the save to use the new version." : why;
                    return;
                }
            }
            if (const std::vector<std::string> added = menu::refresh_mod_cars(*runtime_); !added.empty())
                LOG_INFO("Menus: %zu mod cars added (%s ...)", added.size(), added[0].c_str());
        }
        // The developer's viewer: Select and Start together stop the running menus.
        if (!player_ && m.held(PadButton::Select) && m.pressed(PadButton::Start)) return stop();
        // The game: the GT4R menu button beside the title or the map (a click or a tap) leaves it for GT4 Revisited's own menu underneath; the
        // Controller Settings button in place of the Options' button configurations and Display Settings in place of its Screen page
        // open ours over them.
        if (menu_button_.w > 0)
            for (const gt3r::PointerInput::Action& a : app.pointer())
                if (a.kind == gt3r::PointerInput::Action::Kind::Click && menu_button_.contains(a.x, a.y)) return use_button(app);
        try {
            // The pictures before the menus: the menus start after them.
            if (advertise_ && advertise_->active()) {
                const int n = take_sixtieths(step_time_);
                advertise_->step(float(n) / 60.0f);
                return;
            }
            // The chosen race's course is begun a frame after the page it was chosen on is left: that frame reads the next page's pictures.
            if (!race_) app.course_ahead().want(app.vfs(), app.gpu(), menu::chosen_course(*runtime_));
            // (The loading page takes no keys.)
            const bool keys_on = !loading_ || !loading_->active();
            // Select does the same as the button (where the page's scripts do nothing with it).
            if (player_ && keys_on && m.pressed(PadButton::Select) && select_is_ours()) return use_button(app);
            // The Options' tiles as ours (app/options_tiles.h), before the keys reach the page.
            if (player_) options_tiles_.tidy(*runtime_);
            // A button configuration or the Screen page: its table is hidden (hide_key_table); Cross (or Circle) is the button in its place,
            // Triangle (and Square) the page's Cancel, back to the Options; nothing else reaches the page.
            const bool key_page = player_ && table_hidden();
            if (key_page) {
                hide_key_table();
                if (keys_on && (m.pressed(PadButton::Cross) || m.pressed(PadButton::Circle))) return use_button(app);
            }
            // A page with a keyboard of its own (the name entry): a real keyboard types on it (menu/keyboard_typing.h); a typing key
            // held is no menu key meanwhile.
            typing_frame(app);
            const bool typing_keys = typing_on_ && (!typing_held_.empty() || typing_.pending());
            // The opening movie: any button skips it (the page's script skips on Start alone).
            if (player_ && keys_on && opening_movie_page()) {
                for (size_t b = 0; b < gt3r::kPadButtonCount; ++b)
                    if (m.pressed(PadButton(b))) {
                        runtime_->key(menu::Key::Start);
                        break;
                    }
            } else {
                send_menu_directions(*runtime_, m, keys_on && !key_page);
                for (const auto& [button, key] : menu_button_keys())
                    if (keys_on && !typing_keys && m.pressed(button) && (!key_page || key == menu::Key::Cancel)) runtime_->key(key);
            }
            if (keys_on && typing_on_) typing_.step(*runtime_);
            // The mouse and fingers on the shown page (app/menu_pointer.h), where it was drawn last.
            if (keys_on && !key_page && live_drawer_) menu_pointer_actions(app.pointer(), *runtime_, boxes_, drag_, page_x_, page_scale_, car_zoom_.get());
            else if (car_zoom_) *car_zoom_ = {};
            // The Options' Screen and Settings: the game's own question over the Options in place of their pages, OK ours.
            if (player_ && keys_on) options_tiles_.take_accept(*runtime_);
            if (const OptionsTiles::Tile tile = options_tiles_.take_wanted(); tile == OptionsTiles::Tile::Screen) return app.push(make_settings_screen(app, kDisplayPage));
            else if (tile == OptionsTiles::Tile::Controller) return cover(app, make_controls_screen(app, 0, true, ControlsSection::Top, running_game_options(runtime_->game())));
            // The menus run at the program's 60 pictures a second, whatever the display's rate.
            const int steps = take_sixtieths(step_time_);
            const Uint64 u0 = SDL_GetTicksNS();
            const menu::Runtime::Pad pad = menu_runtime_pad(app.menu_pad());
            for (int i = 0; i < steps; ++i) {
                runtime_->set_pad(car_zoom_ ? car_zoom_->pad(*runtime_, pad) : pad), runtime_->update();
                if (player_ && app.achievements.active()) {
                    const auto& pages = runtime_->open_pages();
                    const auto page = pages.empty() ? "" : pages.back()->data.name();
                    const auto parent = pages.size() < 2 ? "" : pages[pages.size() - 2]->data.name();
                    const bool r1 = (runtime_->pad().buttons & menu::Runtime::Pad::kR1) != 0;
                    race::gt4_menu(*app.achievements.memory(), runtime_->game(), runtime_->project_name(), page,
                                   r1, achievement_files_.update(page, parent));
                    app.achievements.frame();
                }
                // A cross transition covering the page and waiting covered: the pointer stays where it was, and goes to the
                // next page's focus once that page comes in (a recording of the original's GT mode pages; ❓ the program's
                // mechanism is not read).
                const script::Value transition = runtime_->vm().attribute(runtime_->context(), "transition");
                const int phase = menu::transition_phase(transition);
                if (!(menu::transition_defers_focus(transition) && (phase == 0 || phase == 1))) cursor_.step(*runtime_);
            }
            if (timing_) uneven_ += steps != 1;
            if (loading_) loading_->step(float(steps) / 60.0f);
            if (timing_ && double(SDL_GetTicksNS() - u0) / 1e6 > 20) LOG_INFO("Menu timing: the scripts took %.1f ms", double(SDL_GetTicksNS() - u0) / 1e6);
            // The online lobby in place of the LAN Battle's pages (online.h).
            if (online_ && online_->finished(app)) return;
            // Opened by the home screen's Online battle: back from the lobby, the home screen.
            if (online_start_ && !net::lobby().active() && runtime_->finished() && !runtime_->race_request() && runtime_->wanted_project() == "arcade")
                return menu::autosave(*runtime_), stop();
            // Started again from the saved games' page: without the opening movie.
            if (skip_opening_ && !runtime_->finished() && runtime_->current_page() && runtime_->current_page()->name == "MovieRoot") skip_opening_ = !runtime_->key(menu::Key::Start);
            // The saved games' page (the title's Save Game, Prologue's save and load items).
            if (runtime_->take_saves_asked()) {
                SavesHooks hooks;
                hooks.save_now = [this]() { return menu::save_game_now(*runtime_); };
                if (launch_.test) {
                    menu::save_game_now(*runtime_);
                    return;
                }
                if (const auto n = menu::natives_of(*runtime_)) hooks.active_card = n->card().card();
                hooks.start = [this](campaign::Launch next) { return restart(std::move(next)); };
                cover(app, make_saves_screen(app, hooks));
                return;
            }
            // The Status page's transfer asks which earlier game's save to take.
            if (std::optional<menu::TransferChoice> choice = menu::take_transfer_choice(*runtime_)) {
                std::weak_ptr<int> life = life_;
                cover(app, make_earlier_saves_screen(std::move(*choice), [this, life](std::optional<save::EarlierGame> g) {
                    if (life.lock() && runtime_) menu::answer_transfer_choice(*runtime_, std::move(g));
                }));
                return;
            }
            // A script that ended its project names the next one, or asks for a race.
            if (runtime_->finished() && (!race_ || (loading_ && loading_->active()))) {
                if (!race_) {
                    race_ = runtime_->race_request();
                    // (A license test's and a mission's course has its road section's own cones, a replay's is the recording's;
                    // the title's demonstrations have none of their own.)
                    static const std::set<std::string> own = {"license", "license_race", "mission", "replay", "photo_develop", "autodemo"};
                    if (race_ && !own.count(race_->sequence)) app.course_ahead().want(app.vfs(), app.gpu(), race_->course);
                }
                // The title left alone (its `timeout_count_to_autodemo`, 20 s) asks for the
                // "autodemo" sequence (0x10BE20): its demonstrations one after another
                // (menu::autodemo_step: the opening movie, demo_movie after the Polyphony logo,
                // when the movie's count has run out; else the disc's recorded races of its
                // demonstration list, played as the Replay Theater plays them, a key ending the
                // time-out), then the project the title is in (Gran Turismo 4's arcade, Prologue's prologue). Prologue's
                // sequence (0x10A1F0) plays its own list: its replays and its opening movie (menu::autodemo_step).
                menu::GameState& g = runtime_->game();
                auto run_demo = [&](const menu::DemoStep& step) {
                    g.menu_result.clear();
                    if (!step.replay.empty()) {
                        menu::RaceRequest r;
                        r.sequence = "replay", r.replay_file = step.replay;
                        g.replay_file = step.replay;
                        race_ = r, attract_replay_ = true;
                        return;
                    }
                    g.next_menu_arg = step.arg;
                    runtime_->start_project(step.project);
                    g.next_menu_project.clear(), g.next_menu_arg.clear();
                };
                if (race_ && race_->sequence == "autodemo") {
                    race_.reset();
                    // Then the project the game was on (the sequence keeps next_menu_project as it found it: the project that
                    // ran, which ours clears once it starts; 0x10BE20 / Prologue's 0x10A1F0 with 0x3FC640): the title's.
                    const std::string back = !g.next_menu_project.empty() ? g.next_menu_project : runtime_->project() ? runtime_->project()->name() : std::string("arcade");
                    g.last_menu_project = runtime_->project() ? runtime_->project()->name() : std::string();
                    g.last_sequence = g.next_sequence, g.next_sequence.clear();
                    g.major_menu_project = back;
                    if (const auto step = menu::autodemo_step(*runtime_, true)) autodemo_ = true, run_demo(*step);
                    else g.next_menu_project = back; // (nothing played: the title again, 0x42FC50)
                } else if (!race_ && autodemo_) {
                    // A demonstration's project ended: the sequence's next, or the project it named.
                    const bool key = g.menu_result == "terminate"; // (left with a key: the title's wait starts from it)
                    if (const auto step = menu::autodemo_step(*runtime_, false)) run_demo(*step);
                    else autodemo_ = false, key ? runtime_->note_input() : void();
                }
                if (!race_ && runtime_->finished()) {
                    // Between two projects, the loading page: the next project starts once its
                    // black covers the last page, and the page fades out over it.
                    if (loading_ && !loading_->active()) loading_->set_quick(app.video().quick_loading), loading_->begin(unsigned(runtime_->frame() / 7));
                    if (!loading_ || loading_->covered()) {
                        if (!runtime_->advance()) runtime_->note("the menus ended and asked for nothing");
                        if (loading_) loading_->end();
                    }
                }
                // A photo shoot runs its own project on these menus (screen_photo.cpp).
                if (race_ && race_->sequence == "photo_shoot" && app.gpu()) {
                    rt_photo(app);
                    return;
                }
                // A race with its own menus: the race screen runs them over the race on these menus
                // and leaves them where the race sequence ends (race_natives.h).
                if (race_ && (!menu::quick_project(race_->sequence).empty() || race_->sequence == "replay" || race_->sequence == "race_view" || race_->sequence == "split_battle" || race_->sequence == "photo_develop") && app.gpu()) {
                    // The loading page before it, when the scripts asked for the last page held.
                    if (loading_ && runtime_->game().loading_mode == "capture") {
                        if (!loading_->active()) loading_->set_quick(app.video().quick_loading), loading_->begin_capture();
                        if (!loading_->covered()) return;
                        // (its picture fades out over the race's menus in 0.25 s, the race read under it first)
                        app.fade_out_picture(loading_->take_picture(), 0.25f);
                        loading_->stop();
                        runtime_->game().loading_mode = "default"; // (the race's menus', quick.pp)
                    }
                    RaceStart start;
                    start.course = race_->course, start.car = race_->car, start.paint = race_->paint;
                    start.cars = std::max(1, race_->max_entry);
                    if (race_->laps > 0) start.laps = race_->laps;
                    start.menus = runtime_.get();
                    start.sequence = race_->sequence;
                    start.attract = std::exchange(attract_replay_, false);
                    if (player_ && !start.attract && start.sequence != "replay" && start.sequence != "race_view" &&
                        start.sequence != "photo_develop" && !suspend_runs_.empty() && app.disc() &&
                        app.disc()->info().game != Game::Prologue) {
                        const race::suspend::SuspendSaves saves = suspend_saves_of(app);
                        if (const auto handle = menu::active_save_handle(*runtime_)) {
                            for (const race::suspend::SuspendedRun& sr : suspend_runs_) {
                                std::string io_err;
                                const auto rec = saves.store(sr.kind).read(&io_err);
                                if (!rec) continue;
                                const auto launch = race::suspend::read_launch_shell(rec->bytes);
                                if (!launch || !race::suspend::moves_career_on(*launch, *race_)) continue;
                                if (!launch->save_card_id.empty() && launch->save_card_id != handle->card_id) continue;
                                if (race::suspend::career_unchanged(*launch, *handle->save)) {
                                    pending_start_ = std::move(start);
                                    race_.reset();
                                    suspend_prompt_.open(sr);
                                    return;
                                }
                            }
                        }
                    }
                    race_.reset();
                    if (audio::AppSound* sound = app.sound()) sound->menu().stop_music(), sound->menu().stop_stream();
                    cover(app, make_race_screen(app, start));
                }
            } else if (race_ && m.pressed(PadButton::Cross)) {
                // The race the menus asked for, on the course as it is driven forward (a reversed
                // course's code is the course's with "r_" before it).
                RaceStart start;
                start.course = race_->course;
                if (!app.vfs()->exists("crs/" + start.course) && start.course.rfind("r_", 0) == 0) start.course = start.course.substr(2);
                start.car = race_->car, start.paint = race_->paint;
                start.cars = std::max(1, race_->max_entry);
                if (race_->laps > 0) start.laps = race_->laps;
                if (audio::AppSound* sound = app.sound()) sound->menu().stop_music(), sound->menu().stop_stream();
                cover(app, make_race_screen(app, start));
            }
        } catch (const std::exception& ex) {
            runtime_->note(std::string("stopped: ") + ex.what());
        }
    }

    void rt_photo(App& app) {
        const menu::RaceRequest request = *race_;
        race_.reset();
        if (audio::AppSound* sound = app.sound()) sound->menu().stop_music(), sound->menu().stop_stream();
        cover(app, make_photo_screen(app, *runtime_, request));
    }

    void render_running(Ui& ui) {
        const float scale = float(Ui::kHeight) / 480.0f, x = (ui.width() - 640 * scale) / 2;
        ui.fill(0, 0, ui.width(), Ui::kHeight, {0, 0, 0});
        if (player_ && table_hidden()) hide_key_table(); // (from the page's first picture)
        if (player_) options_tiles_.tidy(*runtime_);
        const Uint64 t0 = SDL_GetTicksNS();
        if (advertise_ && advertise_->active()) return advertise_->draw(x, scale);
        movies_->begin_frame();
        cars_->begin_frame(runtime_->frame(), runtime_->motion_frame());
        models_->begin_frame();
        auto option = [this](const char* name, int otherwise) {
            const auto& o = runtime_->game().options;
            const auto it = o.find(name);
            return it != o.end() && std::holds_alternative<s32>(it->second) ? int(std::get<s32>(it->second)) : otherwise;
        };
        slides_->set_options(option("album_slide_play_time", 8), option("album_slide_transition_time", 4), option("album_slide_effect", 1) != 0);
        slides_->begin_frame(runtime_->frame());
        const menu::TransitionPicture tp = menu::transition_picture(runtime_->vm().attribute(runtime_->context(), "transition"));
        cars_->set_still(tp.trail), cars_->set_page_scale(tp.page_scale); // (a cross transition running: the cars fade in once their page is in)
        models_->set_page_scale(tp.page_scale);
        // A cross transition coming in: the pages grown about the screen's middle.
        Affine grown;
        grown.a = grown.d = tp.page_scale, grown.e = 320 * (1 - tp.page_scale), grown.f = 240 * (1 - tp.page_scale);
        live_drawer_->menu_frame = runtime_->frame();
        live_drawer_->tip_hold = (runtime_->pad().buttons & menu::Runtime::Pad::kL3) != 0;
        // A transition that shows an earlier picture (blocks, a trail), the capture loading page and a car fading in (its
        // face reads what is behind it: MenuCars::draw) need the pages as a picture: then they are drawn into one of their
        // own, in the screen's pixels.
        const bool hold = loading_ && !loading_->active() && runtime_->game().loading_mode == "capture" && !runtime_->finished();
        SDL_Renderer* r = app_->renderer();
        SDL_FRect shown{};
        const float pixels = SDL_GetRenderLogicalPresentationRect(r, &shown) && shown.w > 0 ? shown.w / ui.width() : 1.0f;
        const int tw = std::max(1, int(640 * scale * pixels + 0.5f)), th = std::max(1, int(480 * scale * pixels + 0.5f));
        const bool own = (hold || tp.trail || tp.blocks || cars_->fading()) && page_target(page_picture_, tw, th);
        SDL_Texture* before = SDL_GetRenderTarget(r);
        const float ox = own ? 0 : x, ps = own ? float(tw) / 640 : scale;
        if (own) {
            SDL_SetRenderTarget(r, page_picture_);
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
            SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
            SDL_RenderClear(r);
        }
        // Going out and waiting (a cross transition's frozen phase) the pages are not drawn: the last picture trails
        // alone (draw_trail). The first picture of it is the pages as they stand.
        const bool frozen = own && tp.frozen && trail_;
        build_next_page(tw, th, grown, own && tp.frozen, tp.trail && !tp.frozen && tp.page_opacity == 0);
        boxes_.clear(), live_drawer_->boxes = &boxes_, page_x_ = x, page_scale_ = scale; // (what the pointer is over)
        if (!frozen)
            for (const auto& page : runtime_->open_pages())
                if (menu::Project* project = runtime_->project_of(*page)) live_drawer_->draw(*project, *page, ox, 0, ps, 0, grown, tp.page_opacity);
        live_drawer_->boxes = nullptr;
        movies_->end_frame();
        cars_->end_frame();
        models_->end_frame();
        slides_->end_frame();
        // A cross transition's trail reads back the whole last picture, the pointer in it: the pointer is drawn into the
        // pages' picture, so it trails with them (a recording of the original's GT mode pages).
        const bool cursor = !(player_ && table_hidden()); // (the game's arrow points at the hidden table)
        const bool cursor_trails = cursor && own && tp.trail;
        if (own) {
            draw_trail(tp, ps, frozen);
            if (cursor_trails) draw_cursor(0, ps);
            SDL_SetRenderTarget(r, before);
            const SDL_FRect dst{x, 0, 640 * scale, 480 * scale};
            SDL_SetTextureBlendMode(page_picture_, SDL_BLENDMODE_NONE);
            SDL_SetTextureAlphaMod(page_picture_, 255);
            SDL_RenderTexture(r, page_picture_, nullptr, &dst);
            if (hold) loading_->keep(page_picture_);
        }
        if (cursor && !cursor_trails) draw_cursor(x, scale);
        draw_blocks(tp, x, scale);
        if (tp.trail && own) std::swap(page_picture_, trail_);
        else if (trail_) SDL_DestroyTexture(trail_), trail_ = nullptr;
        if (!own && page_picture_ && !cars_->has_faces()) SDL_DestroyTexture(page_picture_), page_picture_ = nullptr; // (kept for the next car's fade: MenuCars::has_faces)
        // The transition's colour over the pages.
        if (timing_) {
            // The pages' drawing (movies and 3D included) and the whole frame, in ms.
            const Uint64 t1 = SDL_GetTicksNS();
            draw_ms_ += double(t1 - t0) / 1e6;
            if (last_frame_) frame_ms_ += double(t1 - last_frame_) / 1e6, frame_max_ = std::max(frame_max_, double(t1 - last_frame_) / 1e6);
            if (last_frame_ && double(t1 - last_frame_) / 1e6 > 33.4)
                LOG_INFO("Menu timing: a frame of %.1f ms on %s (pages drawn in %.1f ms)", double(t1 - last_frame_) / 1e6,
                         runtime_->current_page() ? runtime_->current_page()->name.c_str() : "-", double(t1 - t0) / 1e6);
            last_frame_ = t1;
            if (++timed_ == 300) {
                LOG_INFO("Menu timing on %s: frame %.2f ms (max %.2f), pages drawn in %.2f ms, %d frames not one step", runtime_->current_page() ? runtime_->current_page()->name.c_str() : "-",
                         frame_ms_ / 299, frame_max_, draw_ms_ / 300, uneven_);
                timed_ = 0, draw_ms_ = frame_ms_ = frame_max_ = 0, last_frame_ = 0, uneven_ = 0;
            }
        }
        if (const float cover = runtime_->fade_cover(); cover > 0) ui.fill(x, 0, 640 * scale, 480 * scale, Color{0, 0, 0, u8(std::clamp(cover, 0.0f, 1.0f) * 255.0f)});
        if (loading_) loading_->draw(x, scale);
        // What the scripts did, beside the page (the game itself: only what stopped them).
        const std::deque<std::string>& log = runtime_->log();
        if (player_) {
            float y = 2;
            for (size_t i = log.size() > 6 ? log.size() - 6 : 0; i < log.size(); ++i)
                if (log[i].find("stopped:") != std::string::npos || log[i].find("script error") != std::string::npos)
                    for (const std::string& line : Ui::wrap(log[i], x - 4)) ui.text(2, y, line, colors::kBad), y += 12;
        }
        if (player_) {
            draw_menu_button(ui, x, scale);
            draw_resume_button(ui, x);
        }
        suspend_prompt_.render(*app_, ui);
        const size_t lines = player_ ? 0 : std::min<size_t>(log.size(), 26);
        for (size_t i = 0; i < lines; ++i) ui.text(2, 14 + float(i) * 12, Ui::clip(log[log.size() - lines + i], x - 4), colors::kDim);
        if (!player_) {
            ui.text(2, 2, runtime_->project() ? runtime_->project()->name() : std::string("-"), colors::kAccent);
            ui.text(x + 640 * scale + 2, 2, "Select+Start:", colors::kDim);
            ui.text(x + 640 * scale + 2, 14, "stop", colors::kDim);
        }
        if (race_ && !(loading_ && loading_->active())) {
            // The menus' work is done: this is what a race would be started from.
            const float px = x + 60 * scale, py = 150 * scale, pw = 520 * scale;
            ui.fill(px, py, pw, 84, colors::kPanel);
            ui.text(px + 8, py + 6, "The menus ask for a race: " + race_->sequence, colors::kAccent);
            ui.text(px + 8, py + 22, "Course " + race_->course + (race_->race.empty() ? std::string() : "   event " + race_->race), colors::kText);
            ui.text(px + 8, py + 36, "Car " + race_->car + "   paint " + std::to_string(race_->paint) + "   " + std::to_string(race_->max_entry) + " cars", colors::kText);
            ui.text(px + 8, py + 50, std::string(race_->manual ? "Manual" : "Automatic") + " gears   difficulty " + race_->difficulty, colors::kText);
            ui.text(px + 8, py + 66, "Cross: drive it", colors::kDim);
        }
    }

    // The page's project and name (empty: none).
    std::pair<std::string, std::string> page_id() const {
        const LiveWidget* page = runtime_ ? runtime_->current_page() : nullptr;
        if (!page || !runtime_->project()) return {};
        return {runtime_->project()->name(), page->name};
    }
    // Prologue's board with the focus in its ring of signs (its Blocks).
    bool in_ring() const {
        const LiveWidget* page = runtime_ ? runtime_->current_page() : nullptr;
        if (!page) return false;
        const std::shared_ptr<LiveWidget> focus = page->focus.lock();
        for (const LiveWidget* w = focus.get(); w && w != page; w = w->parent_widget())
            if (w->name == "Blocks") return true;
        return false;
    }

    // The pages with a button of ours (menu/app_button.h): the title and Gran Turismo mode's map (GT4R menu beside it: our menu
    // underneath the game) and the Options' controller pages, the button configurations of every device and both players
    // (KeyconfigRoot), Vibration (ControllerRoot) and Steering (SteeringRoot): Controller Settings in place of their tables, our
    // Controls over the game, which shows and sets what those pages set (app/game_options.h). Their model is narrower than our
    // controls (keyboard, touch, triggers, wheels' own buttons), so the page shows only the way to ours, as GT3 Revisited's Key
    // Configuration page does. The Options' Screen page (ScreenRoot: 16:9, the picture's place, 480p / 1080i) is the same with
    // Display Settings: the app makes the picture, so its shape and size are Settings > Display's (the scripts read the game's
    // `wide_mode` as 4:3 in GameNatives::build_option). The online public test's Network page (NetRoot, the console's
    // connection, proxy and ports) has Online Battle, the same lobby reached from the title.
    using Way = menu::AppButton;
    Way way() const {
        const auto [project, page] = page_id();
        const Way w = menu::app_button(project, page);
        return w == Way::Online && !(online_ && online_->available()) ? Way::None : w;
    }
    // A page whose table the button stands in place of.
    bool table_hidden() const {
        const Way w = way();
        return w == Way::Keys || w == Way::Display || w == Way::Online;
    }
    // The opening movie's page (the boot project's MovieRoot, demo_movie's at the title's time-out).
    bool opening_movie_page() const {
        return runtime_ && !runtime_->finished() && runtime_->current_page() && runtime_->current_page()->name == "MovieRoot";
    }
    // Select does what the button does where the page's scripts do nothing with it.
    bool select_is_ours() const {
        const auto [project, page] = page_id();
        return menu::select_is_app_button(project, page, in_ring(), quick_menu());
    }
    // Spec II's Gran Turismo mode: Select opens a menu of the game's own on its pages.
    bool quick_menu() const { return runtime_ && !runtime_->finished() && runtime_->vm().lookup("GTmodeProject::QuickMenuPopup").kind != script::Kind::Nil; }
    void use_button(App& app) {
        // Leaving for our menu: the game saved first as the game saves itself (menu::autosave: when it changed since it was last
        // saved or loaded, the options' Autosave on), so nothing done since the last save is lost.
        // The game's cancel sound (the menus' `cancel`), after the game's sounds are stopped.
        if (way() == Way::Menu) {
            menu::autosave(*runtime_), stop();
            if (audio::AppSound* sound = app.sound()) sound->menu().play("cancel");
            return;
        }
        if (way() == Way::Display) return app.push(make_settings_screen(app, kDisplayPage));
        if (way() == Way::Online) return cover(app, make_online_lobby_screen(app, *runtime_));
        // A button configuration's port (0 the first player's, 1 the second's) and device ("DUALSHOCK 2", or a wheel's: "CHEETAH"
        // the Driving Force Pro, "JAGUAR" the Driving Force, "COUGAR" the GT FORCE): that player's controls, at the wheel's settings
        // for a wheel. Vibration and Steering (both players' on one page): the first player's, at the rumble or the steering.
        const std::string page = runtime_->current_page()->name;
        int player = 0;
        ControlsSection section = page == "ControllerRoot" ? ControlsSection::Rumble : page == "SteeringRoot" ? ControlsSection::Steering : ControlsSection::Top;
        if (page == "KeyconfigRoot") {
            const script::Value port = runtime_->vm().lookup("OptionProject::KeyconfigRoot::port");
            const script::Value device = runtime_->vm().lookup("OptionProject::KeyconfigRoot::peripheral");
            player = port.is_number() && port.as_float() == 1 ? 1 : 0;
            if (device.kind == script::Kind::String && device.as_string() != "DUALSHOCK 2") section = ControlsSection::Wheel;
        }
        cover(app, make_controls_screen(app, player, true, section, running_game_options(runtime_->game())));
    }
    // The page's table, its buttons (Cancel, Default, OK) and its tool tip hidden: the page's frame and title stay.
    void hide_key_table() {
        LiveWidget* page = runtime_->current_page();
        if (const std::shared_ptr<LiveWidget> pane = page->child("Pane"))
            for (const std::shared_ptr<LiveWidget>& c : pane->children)
                if (c->name != "bg" && c->name != "Title" && c->visible()) c->set_property("visible", script::Value::integer(0));
        if (const std::shared_ptr<LiveWidget> tip = page->child("ToolTip"); tip && tip->visible()) tip->set_property("visible", script::Value::integer(0));
    }

    // The button beside the page (UI units; Select does the same): at the bottom of the bar left of the page when
    // there is room (the game area's own, else the window's beside a game area that has none), else in the window's bar under
    // the page, else over the page at its upper left (menu::app_button_over_page); moved clear of the on-screen controls, down
    // over the page (L1 is in that corner), else up.
    // `whole`: outside the game area, drawn across the whole window; `over`: over the page, no bar having room for it.
    gt3r::UiRect menu_button_rect(App& app, const Ui& ui, float x, bool prompt, bool& whole, bool& over) const {
        const float kMinBar = ui.touch() ? 84 : 60, kH = Ui::kHeight;
        float wx0 = 0, wy1 = kH; // the window's left edge and bottom, in UI units
        float safe_x0 = -1e9f;     // phones and tablets: the left edge clear of an iPhone's camera housing and the rounded corners
        int ww = 0, wh = 0;
        if (SDL_GetWindowSize(SDL_GetRenderWindow(app.renderer()), &ww, &wh) && ww > 0 && wh > 0) {
            float y0 = 0, x1 = 0;
            if (!SDL_RenderCoordinatesFromWindow(app.renderer(), 0, 0, &wx0, &y0) || !SDL_RenderCoordinatesFromWindow(app.renderer(), float(ww), float(wh), &x1, &wy1))
                wx0 = 0, wy1 = kH;
            if (app.touch_ui()) {
                const SDL_FRect sa = app.safe_area_window();
                float sx = 0, sy = 0;
                if (SDL_RenderCoordinatesFromWindow(app.renderer(), sa.x, sa.y, &sx, &sy)) safe_x0 = sx;
            }
        }
        wx0 = std::min(wx0, 0.0f), wy1 = std::max(wy1, kH);
        const float left = std::max(ui.touch() || x < kMinBar ? wx0 : 0.0f, safe_x0); // the bar's left edge
        gt3r::UiRect b;
        const float bh = ui.touch() ? 44 : 22;
        if (x - left >= kMinBar) b = {left + 6, kH - 24 - bh, std::min(x - left - 12, 96.0f), bh};
        else if (wy1 - kH >= bh + 12) b = {x + 6, kH + 6, 90, bh};
        else {
            const menu::OverPage at = menu::app_button_over_page(page_id().first);
            b = {std::max(left, x) + std::round(at.x * kH / 480), std::round(at.y * kH / 480), ui.touch() ? 92.0f : 74.0f, bh}, over = true;
        }
        if (over) {
            const std::vector<SDL_FRect> controls = app.touch_control_bounds();
            for (bool again = true; again;) { // (each move goes down, so once below a control it stays below it)
                again = false;
                for (const SDL_FRect& c : controls)
                    if (b.x < c.x + c.w && c.x < b.right() && b.y < c.y + c.h && c.y < b.bottom()) b.y = c.y + c.h + 4, again = true;
            }
        } else {
            // Keep the mapped button below the shortcut clear of a visible D-pad too.
            const float extra = prompt && b.right() <= x ? 16.0f : 0.0f;
            b.y = app.touch_overlay().clear_above({b.x, b.y, b.w, b.h + extra}).y;
        }
        whole = b.x < 0 || b.y < 0 || b.right() > ui.width() || b.bottom() > kH;
        return b;
    }

    // Controller Settings (Display Settings on the Screen page, Online Battle on the Network page) in the middle of the page's frame (its Pane), focused: Cross,
    // Select, a click or a tap opens ours.
    void draw_key_button(Ui& ui, float x, float scale) {
        menu::Rect pane{130, 20, 380, 406}; // (the button configuration's)
        if (const std::shared_ptr<LiveWidget> p = runtime_->current_page()->child("Pane"))
            if (const std::optional<menu::Rect> g = p->data.rect("geometry")) pane = *g;
        const float cx = pane.x + pane.w / 2, cy = pane.y + std::max(pane.h, 120.0f) / 2;
        const float bh = ui.touch() ? std::max(44.0f, 44 * scale) : 44 * scale;
        const gt3r::UiRect b = menu_button_ = {x + (cx - 110) * scale, cy * scale - bh / 2, 220 * scale, bh};
        ui.touch_first(b);
        float mx = 0, my = 0;
        const bool hover = app_->mouse_at(mx, my) && b.contains(mx, my);
        ui.button(b, way() == Way::Display ? "Display Settings" : way() == Way::Online ? "Online Battle" : "Controller Settings", true, hover, true);
    }

    void draw_menu_button(Ui& ui, float x, float scale) {
        menu_button_ = {};
        const Way w = way();
        if (w == Way::None || (loading_ && loading_->active())) return;
        if (table_hidden()) return draw_key_button(ui, x, scale);
        // Prologue's board while the focus is in its ring of signs: Select is the board's (to the status), and the button is
        // not shown; it is back with the focus out of the ring.
        // (On the map of a game with a quick menu of its own the button stays, without Select beside it.)
        const bool selects = select_is_ours();
        if (!selects && !quick_menu()) return void(button_shown_ = false);
        bool whole = false, over = false;
        const bool prompt = selects && !ui.touch();
        gt3r::UiRect to = menu_button_rect(*app_, ui, x, prompt, whole, over);
        // Show Select under the button in a side bar, beside it below the picture, or inside it over the page.
        const float inside = prompt && over ? std::ceil(Ui::text_width("{Select}")) + 8 : 0;
        to.w += inside;
        const gt3r::UiRect b = menu_button_ = slide_menu_button(to);
        ui.touch_first(b);
        float mx = 0, my = 0;
        const bool hover = app_->mouse_at(mx, my) && b.contains(mx, my);
        fade_menu_button(hover);
        const bool under = b.right() <= x && b.bottom() + 16 <= Ui::kHeight;
        auto draw = [&](float dx, float dy) {
            const gt3r::UiRect d{b.x + dx, b.y + dy, b.w, b.h};
            if (ui.touch()) return gt3r::menu_button(ui, d, "GT4R menu", hover);
            const bool game = draw_game_button(d, inside);
            if (!game) ui.button(d, inside > 0 ? "GT4R menu {Select}" : "GT4R menu", hover, false);
            if (!prompt || (over && !game)) return;
            if (over) ui.text(d.right() - inside, d.y + 8, "{Select}", Color{24, 20, 10});
            else if (under) ui.label({d.x, d.bottom(), d.w, 16}, "{Select}", 14, colors::kText, 0.5f);
            else ui.text(d.right() + 5, d.y + 8, "{Select}", colors::kText);
        };
        if (whole) app_->touch_overlay().draw_whole_window(ui, draw);
        else draw(0, 0);
    }

    // The GT4R menu button moves to a new place (the on-screen controls shown or hidden, the window's shape) as the game's
    // dialogs slide in (the cursor project's ConfirmDialog: an MMoveActor of ratio 0.2): each sixtieth of a second by a fifth
    // of the way left, its place and size alike. First shown, it is at its place.
    gt3r::UiRect slide_menu_button(const gt3r::UiRect& to) {
        const Uint64 now = SDL_GetTicksNS();
        if (!button_shown_ || now - button_time_ > 500'000'000) {
            button_at_ = to, button_shown_ = true, button_time_ = now;
            return to;
        }
        const float sixtieths = float(double(now - button_time_) * 60e-9);
        button_time_ = now;
        const float left = std::pow(0.8f, sixtieths);
        auto step = [&](float& v, float target) { v = std::fabs(target - v) < 0.05f ? target : target - (target - v) * left; };
        step(button_at_.x, to.x), step(button_at_.y, to.y), step(button_at_.w, to.w), step(button_at_.h, to.h);
        return button_at_;
    }
    // Its lit frame fades in under the mouse and out after it as the dialog's buttons' (an MFadeActor of period 0.25 s).
    void fade_menu_button(bool lit) {
        const Uint64 now = SDL_GetTicksNS();
        const float step = button_fade_time_ ? float(double(now - button_fade_time_) * 1e-9 / 0.25) : 1.0f;
        button_fade_time_ = now;
        button_lit_ = std::clamp(button_lit_ + (lit ? step : -step), 0.0f, 1.0f);
    }
    // The game's button the GT4R menu button is drawn as: Gran Turismo 4's dialog button (the cursor project's ConfirmDialog OK:
    // its frame `bg`, its lit frame `bgf`, its label in hm_16); Prologue's option button (option2 OptionRoot, the replay BGM's
    // On: its shadow, its face `bg`, its chosen face `bga` and its label in the menus' own font). Nothing when the disc has
    // neither.
    struct GameButton {
        menu::Project* files = nullptr;
        std::string page;
        std::shared_ptr<LiveWidget> button;
        const char* lit = "";
        const char* label = "";
        const char* hidden = ""; // a face the button shows only with the game's focus
    };
    std::optional<GameButton> game_button() {
        GameButton g;
        std::shared_ptr<LiveWidget> root;
        std::vector<const char*> path;
        if (runtime_->is_prologue()) {
            root = runtime_->borrowed_page("option2", "OptionRoot", g.files);
            path = {"RacePane", "ReplayBGM", "On"}, g.lit = "bga", g.label = "text", g.hidden = "bgfa";
        } else {
            g.files = runtime_->common_project();
            root = runtime_->common_page("ConfirmDialog");
            path = {"Dialog", "Buttons", "OK"}, g.lit = "bgf", g.label = "label";
        }
        std::shared_ptr<LiveWidget> w = root;
        for (const char* name : path) w = w ? w->child(name) : nullptr;
        if (!g.files || !w || !w->child(g.lit) || !w->child(g.label)) return std::nullopt;
        g.page = root->name, g.button = w;
        return g;
    }
    // Drawn at `d`, at its own height (a frame's corners need it: a lower one folds them over), its parts' rectangles as wide
    // as it, its lit face as lit as button_lit_, "GT4R menu" on it, narrowed to fit, with `free` UI units at its right left for
    // the key's name. False when the disc has no such button.
    bool draw_game_button(const gt3r::UiRect& d, float free) {
        const std::optional<GameButton> g = game_button();
        if (!g) return false;
        const menu::Rect own = g->button->data.rect("geometry").value_or(menu::Rect{});
        if (own.h <= 0) return false;
        const float scale = d.h / own.h;
        const float w = d.w / scale, h = own.h;
        auto copy = [](const LiveWidget& from, float x, float y, float cw, float ch, float opacity) {
            LiveWidget c;
            c.data = from.data;
            c.set_property("x", script::Value::number(x)), c.set_property("y", script::Value::number(y));
            c.set_property("w", script::Value::number(cw)), c.set_property("h", script::Value::number(ch));
            c.set_property("opacity", script::Value::number(opacity));
            c.set_property("visible", script::Value::integer(1));
            return c;
        };
        for (const std::shared_ptr<LiveWidget>& part : g->button->children) {
            const std::string& name = part->name;
            const bool lit = name == g->lit;
            if (name == g->hidden || (lit && button_lit_ <= 0)) continue;
            const menu::Rect r = part->data.rect("geometry").value_or(menu::Rect{0, 0, own.w, own.h});
            // (The label clear of the button's sides; Prologue's font draws a little wider than it measures.)
            const bool label = name == g->label;
            const float part_x = label ? std::max(r.x, 6.0f) : r.x;
            const float part_w = label ? std::min(r.x + r.w + w - own.w, w - (runtime_->is_prologue() ? 12 : 6)) - part_x - free / scale : r.w + w - own.w;
            LiveWidget c = copy(*part, part_x, r.y, std::max(1.0f, part_w), std::max(1.0f, r.h + h - own.h), lit ? button_lit_ : 1);
            if (label) {
                c.set_property("text", script::Value::string("GT4R menu"));
                c.set_property("align", script::Value::integer(4));
                c.set_property("adjust_scale", script::Value::integer(1));
            }
            live_drawer_->draw_at(*g->files, g->page, c, d.x, d.y, scale);
        }
        return true;
    }

    // A block transition: the screen held when it started, in blocks that fade by their timers
    // (32 x 24 of 20 x 20 page pixels).
    void draw_blocks(const menu::TransitionPicture& tp, float x, float scale) {
        if (!tp.blocks) {
            if (held_) SDL_DestroyTexture(held_), held_ = nullptr;
            return;
        }
        SDL_Renderer* r = app_->renderer();
        if ((tp.capture || !held_) && page_picture_ && page_target(held_, page_picture_->w, page_picture_->h)) {
            SDL_Texture* before = SDL_GetRenderTarget(r);
            SDL_SetRenderTarget(r, held_);
            SDL_SetTextureBlendMode(page_picture_, SDL_BLENDMODE_NONE);
            SDL_RenderTexture(r, page_picture_, nullptr, nullptr);
            SDL_SetRenderTarget(r, before);
        }
        if (!held_) return;
        float tw = 1, th = 1;
        SDL_GetTextureSize(held_, &tw, &th);
        SDL_SetTextureBlendMode(held_, SDL_BLENDMODE_BLEND);
        for (int row = 0; row < 24; ++row)
            for (int col = 0; col < 32; ++col) {
                const float timer = (*tp.blocks)[size_t(row * 32 + col)];
                if (timer <= 0) continue;
                SDL_SetTextureAlphaMod(held_, u8(std::min(timer, 1.0f) * 255));
                const SDL_FRect src{tw * float(col) / 32, th * float(row) / 24, tw / 32, th / 24};
                const SDL_FRect dst{x + float(col) * 20 * scale, float(row) * 20 * scale, 20 * scale, 20 * scale};
                SDL_RenderTexture(r, held_, &src, &dst);
            }
    }

    // A cross transition's trail (0x2182E0): the picture shown last is drawn over the one just drawn at the
    // transition's weight, from its rectangle cut by `magnify_diff` page pixels a side (so magnified), then black at
    // 0.1 (`with_black`); the result is the next picture's last. (The first picture of the trail has none before
    // it.) Frozen, nothing was drawn under it: the last picture again, read back a quarter page pixel aside, one way
    // and the other by turns (the softening and the drift of the original's frame buffer read back as a texture), and
    // the black once for two of our pictures (the original's pace: brightness 0.9 to a thirtieth of a second, measured
    // from a recording of the original; ❓ its menus' pictures a second here are not read).
    void draw_trail(const menu::TransitionPicture& tp, float scale, bool frozen) {
        const u64 steps = runtime_->frame() - darkened_frame_; // (the menus' steps since the last picture)
        darkened_frame_ = runtime_->frame();
        if (!tp.trail || !trail_) return;
        SDL_Renderer* r = app_->renderer();
        const float tw = float(trail_->w), th = float(trail_->h);
        float black = 0.1f;
        if (frozen) {
            // Darkened and moved by the steps gone by, not the pictures: a picture with none shows the last again.
            const float q = steps == 0 ? 0.0f : (runtime_->frame() & 1 ? 0.25f : -0.25f) * scale;
            const SDL_FRect dst{q, q, tw, th};
            SDL_SetTextureBlendMode(trail_, SDL_BLENDMODE_NONE);
            SDL_SetTextureAlphaMod(trail_, 255);
            SDL_RenderTexture(r, trail_, nullptr, &dst);
            black = 1 - std::pow(0.9f, float(std::min<u64>(steps, 8)) / 2);
        } else {
            const float cut = std::clamp(tp.trail_diff * scale, 0.0f, std::min(tw, th) / 2 - 1);
            const SDL_FRect src{cut, cut * th / tw, tw - 2 * cut, th - 2 * cut * th / tw};
            SDL_SetTextureBlendMode(trail_, SDL_BLENDMODE_BLEND);
            SDL_SetTextureAlphaMod(trail_, u8(tp.trail_ratio * 255));
            SDL_RenderTexture(r, trail_, &src, nullptr);
        }
        if (tp.trail_black) {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 0, 0, 0, u8(black * 255 + 0.5f));
            SDL_RenderFillRect(r, nullptr);
        }
    }

    // While a transition covers the screen and waits, the page it brings is drawn once out of sight, so its models,
    // pictures and movies are read under the cover rather than while it comes in; until then the runtime holds the
    // transition (menu::Runtime::transition_ready). `frozen`: a cross transition's frozen picture is on the screen;
    // `covered_in`: one started covered (panIn), whose page is the one open already.
    void build_next_page(int tw, int th, const Affine& grown, bool frozen, bool covered_in) {
        const int phase = menu::transition_phase(runtime_->vm().attribute(runtime_->context(), "transition"));
        drawn_frame_ = runtime_->frame();
        std::vector<const LiveWidget*> pages;
        for (const auto& page : runtime_->open_pages()) pages.push_back(page.get());
        // Pages the scripts opened in this picture's steps are drawn in the next picture: opening a page (its scripts
        // building it) and drawing it the first time are each a picture's work, and both in one missed the display's.
        const bool just_opened = pages != pages_before_;
        pages_before_ = pages;
        if (phase != 0 && phase != 1) {
            gate_on_ = false;
            if (built_) SDL_DestroyTexture(built_), built_ = nullptr; // (wanted only while a transition waits)
            return;
        }
        if (!gate_on_) gate_on_ = true, gate_built_ = false, gate_start_ = runtime_->frame(), gate_open_ = pages,
                       gate_pages_ = covered_in ? std::vector<const LiveWidget*>{} : pages;
        gate_frozen_ = frozen;
        // (Drawn again while its cars are being built: they go on only while drawn.)
        if ((gate_built_ && !cars_loading()) || pages.empty() || pages == gate_pages_ || just_opened || !page_target(built_, tw, th)) return;
        SDL_Renderer* r = app_->renderer();
        SDL_Texture* before = SDL_GetRenderTarget(r);
        SDL_SetRenderTarget(r, built_);
        for (const auto& page : runtime_->open_pages())
            if (menu::Project* project = runtime_->project_of(*page)) live_drawer_->draw(*project, *page, 0, 0, float(tw) / 640, 0, grown, 1);
        SDL_SetRenderTarget(r, before);
        gate_built_ = true;
    }
    bool cars_loading() const { return cars_ && cars_->loading(); }
    // Whether a page is open that was not when the transition's hold began (a page it brings). A page closed, or the page a
    // transition started covered keeps (build_next_page's `covered_in`), is none.
    bool page_opened() const {
        for (const auto& page : runtime_->open_pages())
            if (std::find(gate_open_.begin(), gate_open_.end(), page.get()) == gate_open_.end()) return true;
        return false;
    }
    // A texture the pages are drawn into, of this size (made when it has another).
    bool page_target(SDL_Texture*& t, int w, int h) {
        if (t && (t->w != w || t->h != h)) SDL_DestroyTexture(t), t = nullptr;
        if (!t && (t = SDL_CreateTexture(app_->renderer(), SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, w, h))) SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
        return t != nullptr;
    }

    // The menus' pointer (menu_cursor.h).
    void draw_cursor(float x, float scale) { cursor_.draw(*runtime_, *live_drawer_, x, scale); }

    std::vector<Entry> projects_;
    std::unique_ptr<menu::Project> project_;
    std::unique_ptr<PageDrawer> drawer_;
    std::vector<std::shared_ptr<LiveWidget>> pages_;
    race::AchievementMenuFiles achievement_files_;
    std::unique_ptr<menu::Runtime> runtime_;
    u32 mods_seen_ = 0; // App::mods_generation when the menus last looked
    // The GT4R menu button: where it is drawn now (slide_menu_button) and how lit (fade_menu_button), and when they last moved.
    gt3r::UiRect button_at_{};
    bool button_shown_ = false;
    Uint64 button_time_ = 0, button_fade_time_ = 0;
    float button_lit_ = 0;
    // Typing on the page's own keyboard: SDL's text input on while the page has one (start_typing: the system's screen
    // keyboard stays closed), the letters and the typing keys held.
    menu::KeyboardTyping typing_;
    bool typing_on_ = false;
    SDL_Window* typing_window_ = nullptr;
    std::set<int> typing_held_;
    void typing_frame(App& app) {
        const bool want = runtime_ && menu::KeyboardTyping::keyboard_of(runtime_->current_page()) != nullptr;
        if (want == typing_on_) return;
        if (!want) return typing_stop();
        typing_window_ = SDL_GetRenderWindow(app.renderer());
        start_typing(typing_window_);
        typing_on_ = true;
    }
    void typing_stop() {
        if (typing_on_) gt3r::stop_text_input(typing_window_);
        typing_on_ = false, typing_window_ = nullptr;
        typing_held_.clear(), typing_.clear();
    }
    std::shared_ptr<int> life_ = std::make_shared<int>(0); // (what outlives this page, such as the transfer's choice, asks it whether it is still there)
    std::unique_ptr<OnlineMenus> online_; // the online races' part of the menus
    std::unique_ptr<PageDrawer> live_drawer_;
    std::unique_ptr<MenuMovies> movies_; // the running menus' movie faces
    campaign::Launch launch_;
    std::shared_ptr<const campaign::Resolved> previous_;
    std::string new_card_;               // a new game to make there (started so)
    bool skip_opening_ = false;
    bool online_start_ = false; // the home screen's Online battle: the connection first, the home screen after
    std::unique_ptr<MenuCars> cars_;     // and car faces
    std::unique_ptr<MenuModels> models_; // and model faces
    std::unique_ptr<MenuSlides> slides_; // and slide shows
    std::unique_ptr<MenuLoading> loading_; // the page between projects
    std::unique_ptr<MenuAdvertise> advertise_; // the pictures before the first menus
    // The copyright notice and "Presents" before the menus are not shown: the game starts at the Polyphony Digital logo
    // (GT4R_MENU advertise=1 shows them).
    bool advertise_on_ = false;
    MenuCursor cursor_;
    std::vector<menu::DrawnBox> boxes_; // the pages' widgets as last drawn, and where (app/menu_pointer.h)
    menu::PointerDrag drag_;
    std::unique_ptr<MenuCarZoom> car_zoom_;
    float page_x_ = 0, page_scale_ = 0;
    SDL_Texture* page_picture_ = nullptr; // the pages as a picture, while something needs it
    SDL_Texture* held_ = nullptr; // a block transition's screen
    SDL_Texture* trail_ = nullptr; // a cross transition's last picture
    SDL_Texture* built_ = nullptr; // the next page drawn out of sight (build_next_page)
    // The transition being held: the pages when it started, whether the next page has been drawn, the menus' step it
    // started at, the step when the pages were last drawn, the step the frozen picture was last darkened at.
    static constexpr int kGateFrames = 30; // the longest a transition waits for its page and cars (past the frozen hold)
    static constexpr u64 kUndrawnFrames = 8; // (a slow picture is caught up with 4 steps at most: sixtieths.h)
    // A cross transition's frozen picture is held one second at least: at 0.9 a thirtieth of a second it has darkened to
    // 0.04 of itself, black, as in a recording of the original, where it always reaches black before the page comes in
    // (❓ what moves the program's transition on is not read).
    static constexpr int kFrozenFrames = 60;
    bool gate_on_ = false, gate_built_ = false, gate_frozen_ = false;
    std::vector<const LiveWidget*> gate_pages_;
    std::vector<const LiveWidget*> gate_open_; // the pages open when the hold began (page_opened)
    std::vector<const LiveWidget*> pages_before_; // the pages open in the last picture (build_next_page)
    u64 gate_start_ = 0, drawn_frame_ = 0, darkened_frame_ = 0;
    int project_sel_ = 0, page_sel_ = 0, state_ = 0;
    bool player_ = false; // the game itself
    OptionsTiles options_tiles_; // the Options' Screen and Settings tiles
    bool full_ = false, start_run_ = false, start_boot_ = false;
    std::string start_photo_, start_car_;
    std::unique_ptr<PhotoFaces> photos_; // a photo's preview (Photo Lab)
    std::string error_, start_project_, start_page_, card_, arg_;
    double step_time_ = 0; // display time not yet stepped by the menus
    bool timing_ = false;
    int timed_ = 0, uneven_ = 0; // (uneven_: frames that stepped the menus other than once)
    double draw_ms_ = 0, frame_ms_ = 0, frame_max_ = 0;
    Uint64 last_frame_ = 0;
    long long credits_ = -1; // a scripted run's credits; -1: the game's own
    std::optional<menu::RaceRequest> race_; // what the running menus asked for at their end
    App* app_ = nullptr;                    // set when the menus start running
    void draw_resume_button(Ui& ui, float x) {
        resume_button_ = {};
        if (!player_ || suspend_runs_.empty() || (loading_ && loading_->active()) || suspend_prompt_.active) return;
        if (where() != std::pair<std::string, std::string>{"arcade", "TopRoot"}) return;
        if (!app_ || !app_->disc() || app_->disc()->info().game == Game::Prologue) return;
        const float bw = 96.0f, bh = ui.touch() ? 44.0f : 28.0f;
        float bx = menu_button_.w > 0 ? menu_button_.x : std::max(8.0f, x > bw + 12.0f ? 6.0f : 12.0f);
        bx = std::clamp(bx, 4.0f, std::max(4.0f, ui.width() - bw - 4.0f));
        float by = menu_button_.w > 0 ? std::max(8.0f, menu_button_.y - bh - 6.0f) : Ui::kHeight - 74.0f;
        by = app_->touch_overlay().clear_above({bx, by, bw, bh}).y;
        resume_button_ = {bx, by, bw, bh};
        float mx = 0, my = 0;
        const bool hover = app_->mouse_at(mx, my) && resume_button_.contains(mx, my);
        ui.touch_first(resume_button_);
        gt3r::menu_button(ui, resume_button_, "Resume race", hover);
    }

    gt3r::UiRect menu_button_{};            // the button beside the page as last drawn (UI units), empty when not shown (way())
    gt3r::UiRect resume_button_{};          // title-screen "Resume race" button when a suspended race exists
    std::optional<race::suspend::Checkpoint> pending_resume_;
    bool resume_launched_ = false;
    std::string suspend_stamp_;
    std::vector<race::suspend::SuspendedRun> suspend_runs_;
    SuspendPrompt suspend_prompt_;
    std::optional<RaceStart> pending_start_;
};

} // namespace

std::unique_ptr<Screen> make_menu_viewer(App& app) { return std::make_unique<MenuViewer>(app); }
std::unique_ptr<Screen> make_career_screen(App& app, campaign::Launch launch) { return std::make_unique<MenuViewer>(app, true, std::move(launch)); }
std::unique_ptr<Screen> make_game_screen(App& app, const std::string& new_card) {
    SavesHooks fallback;
    const auto id = new_card.empty() ? app.campaigns().libraries().active() : std::string();
    auto launch = app.campaigns().prepare(id, "", !new_card.empty(), fallback.message);
    if (!launch) return make_saves_screen(app, std::move(fallback));
    if (!new_card.empty()) launch->card = new_card;
    return make_career_screen(app, std::move(*launch));
}
std::unique_ptr<Screen> make_online_game_screen(App& app) { return std::make_unique<MenuViewer>(app, true, campaign::Launch{}, true); }
std::unique_ptr<Screen> make_resumed_game_screen(App& app, race::suspend::Checkpoint&& cp) {
    SavesHooks fallback;
    auto launch = app.campaigns().resume(cp.launch.save_card_id, fallback.message);
    if (!launch) return make_saves_screen(app, std::move(fallback));
    return std::make_unique<MenuViewer>(app, true, std::move(*launch), false, std::move(cp));
}

} // namespace gt4r

// ---- The running menus drawn over another screen (menu_painter.h).

namespace gt4r {

namespace {

class RuntimePainter : public MenuPainter {
public:
    explicit RuntimePainter(App& app) : drawer_(app), cars_(app), models_(app), photos_(app) {
        drawer_.draw_live = [this](const LiveWidget& face, menu::Project* project, const std::string& page, const Rect& at, const SDL_FRect& dst, float opacity) {
            if (face.is("CarFace")) cars_.draw(face, project, page, at, dst, opacity);
            else if (face.is("ModelFace")) models_.draw(face, project, page, at, dst, opacity);
            else if (face.is("PhotoRenderFace")) photos_.draw(at, dst, opacity); // (the photo pause's photo_save page)
            else if (face.is("LoggerFace")) draw_logger_face(drawer_, face, at, opacity);
            else if (face.is("RaceCourseMapFace") && course_map) course_map(face, dst, at.w > 0 ? dst.w / at.w : drawer_.screen_scale(), opacity);
        };
        photos_.picture = [this]() { return rt_ ? rt_->photo_picture.get() : nullptr; };
        // The texts' sizes for the pages' packing (a dialog grows to its message) by this drawer's fonts when nothing else
        // measures them (a scripted race with menus of its own; under the menu viewer its drawer does).
        if (!menu::text_measure().measure) {
            menu::text_measure().measure = [this](const LiveWidget& face, float& w, float& h) { drawer_.measure(face, w, h); };
            measures_ = true;
        }
    }
    ~RuntimePainter() override {
        if (measures_) menu::text_measure().measure = nullptr;
    }
    void draw(menu::Runtime& rt, float x, float scale) override {
        rt_ = &rt;
        const menu::TransitionPicture tp = menu::transition_picture(rt.vm().attribute(rt.context(), "transition"));
        Affine grown;
        grown.a = grown.d = tp.page_scale, grown.e = 320 * (1 - tp.page_scale), grown.f = 240 * (1 - tp.page_scale);
        drawer_.menu_frame = rt.frame();
        drawer_.tip_hold = (rt.pad().buttons & menu::Runtime::Pad::kL3) != 0;
        drawer_.beside = scale > 0 ? x / scale : 0;
        cars_.begin_frame(rt.frame(), rt.motion_frame()), models_.begin_frame();
        cars_.set_page_scale(tp.page_scale), models_.set_page_scale(tp.page_scale);
        boxes_.clear(), drawer_.boxes = &boxes_, x_ = x, scale_ = scale; // (what the pointer is over)
        for (const auto& page : rt.open_pages())
            if (menu::Project* project = rt.project_of(*page)) drawer_.draw(*project, *page, x, 0, scale, 0, grown, tp.page_opacity);
        drawer_.boxes = nullptr;
        cars_.end_frame(), models_.end_frame();
        // The pointer (menu_cursor.h), a step a picture of the menus.
        if (stepped_ > rt.frame()) stepped_ = 0;
        for (int n = 0; stepped_ < rt.frame() && n < 10; ++n, ++stepped_) cursor_.step(rt);
        stepped_ = rt.frame();
        cursor_.draw(rt, drawer_, x, scale);
    }
    void pointer(App& app, menu::Runtime& rt) override {
        if (rt_ == &rt) menu_pointer_frame(app, rt, boxes_, drag_, x_, scale_); // (nothing before the pages were first drawn)
    }

private:
    PageDrawer drawer_;
    std::vector<menu::DrawnBox> boxes_; // the pages' widgets as last drawn, and where
    menu::PointerDrag drag_;
    float x_ = 0, scale_ = 0;
    MenuCars cars_;     // the prize pages' models
    MenuModels models_;
    PhotoFaces photos_;
    menu::Runtime* rt_ = nullptr; // while drawn
    MenuCursor cursor_;
    u64 stepped_ = 0; // the menus' picture the pointer was last stepped to
    bool measures_ = false; // the texts are measured by drawer_
};

} // namespace

std::unique_ptr<MenuPainter> make_menu_painter(App& app) { return std::make_unique<RuntimePainter>(app); }

menu::Runtime::Pad menu_runtime_pad(const gt3r::PadState& p) {
    using Pad = menu::Runtime::Pad;
    static const std::pair<PadButton, u32> bits[] = {
        {PadButton::Up, Pad::kUp},         {PadButton::Down, Pad::kDown},         {PadButton::Left, Pad::kLeft},     {PadButton::Right, Pad::kRight},
        {PadButton::L1, Pad::kL1},         {PadButton::L2, Pad::kL2},             {PadButton::L3, Pad::kL3},         {PadButton::R1, Pad::kR1},
        {PadButton::R2, Pad::kR2},
        {PadButton::Cross, Pad::kCross},   {PadButton::Circle, Pad::kCircle},     {PadButton::Triangle, Pad::kTriangle}, {PadButton::Square, Pad::kSquare},
        {PadButton::R3, Pad::kR3},         {PadButton::Start, Pad::kStart},       {PadButton::Select, Pad::kSelect},
    };
    Pad out;
    for (const auto& [b, bit] : bits)
        if (p.down(b)) out.buttons |= bit;
    const gt3r::PadAxis axes[4] = {gt3r::PadAxis::RX, gt3r::PadAxis::RY, gt3r::PadAxis::LX, gt3r::PadAxis::LY};
    for (int i = 0; i < 4; ++i) out.sticks[i] = photo::stick(p.axis(axes[i]));
    return out;
}

void send_menu_directions(menu::Runtime& rt, const MenuInput& m, bool on) {
    static const std::pair<PadButton, menu::Key> dirs[] = {{PadButton::Up, menu::Key::Up}, {PadButton::Down, menu::Key::Down}, {PadButton::Left, menu::Key::Left}, {PadButton::Right, menu::Key::Right}};
    unsigned held = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (m.held(dirs[i].first)) held |= 1u << i;
        if (on && m.pressed(dirs[i].first) && !m.pressed(dirs[i ^ 1].first)) rt.key(dirs[i].second, (rt.directions_held >> i & 1) != 0);
    }
    rt.directions_held = held;
}

std::span<const std::pair<PadButton, menu::Key>> menu_button_keys() {
    static const std::pair<PadButton, menu::Key> keys[] = {
        {PadButton::Cross, menu::Key::Accept}, {PadButton::Circle, menu::Key::Accept}, {PadButton::Triangle, menu::Key::Cancel},
        {PadButton::Square, menu::Key::Cancel}, {PadButton::Start, menu::Key::Start},  {PadButton::Select, menu::Key::Select},
        {PadButton::L1, menu::Key::L1},         {PadButton::R1, menu::Key::R1},        {PadButton::L2, menu::Key::L2},
        {PadButton::R2, menu::Key::R2},
    };
    return keys;
}

void send_menu_keys(menu::Runtime& rt, const MenuInput& m) {
    send_menu_directions(rt, m, true);
    for (const auto& [button, key] : menu_button_keys())
        if (m.pressed(button)) rt.key(key);
}

} // namespace gt4r
