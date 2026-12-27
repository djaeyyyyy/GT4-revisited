// The online lobby (online.h): the shared engine's lobby (app/online_lobby.h) and its car, course, rules, tires, settings and CPU
// cars pages with Gran Turismo 4's side on our lobby records (net/lobby.h, docs/specs/net.md "The lobby"). The course list has
// the disc's courses and the mods' own. Cars come from the saved game's garage, the disc and the mods (app/lobby_cars.h),
// on the tires and settings the player gives them for online races; the rules are the host's, as are the CPU cars.
//
// A machine's readiness is its record's sequence (8: ready, with its car); the host's Start is its own record at 8 and the
// course wanted (Lobby::want_race). Every player must be ready, have the course and be able to race every car.

#include "gt4r/app/car_icon.h"
#include "gt4r/app/car_picker.h"
#include "gt4r/app/course_picker.h"
#include "gt4r/app/lobby_cars.h"
#include "gt4r/app/lobby_side.h"
#include "gt4r/app/online.h"
#include "gt4r/app/presence.h"
#include "gt4r/app/race_common.h"
#include "gt4r/app/updates.h"

#include "app/lobby_pickers.h"
#include "app/online_lobby.h"
#include "race/custom_paints.h"
#include "app/opponent_grid.h"
#include "base/config.h"
#include "base/log.h"
#include "gt4r/audio/app_sound.h"
#include "gt4r/menu/game.h"
#include "gt4r/menu/game_network.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/menu/save_editor.h"
#include "gt4r/menu/text_table.h"
#include "gt4r/net/cpu_skill.h"
#include "gt4r/net/discovery.h"
#include "gt4r/net/identity.h"
#include "gt4r/net/presence_text.h"
#include "gt4r/sim/session.h"
#include "net/socket.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <set>

namespace gt4r {

namespace {

namespace rv = gt3r::net;
using gt3r::CarPages;
using gt3r::CoursePages;
using gt3r::LobbyRow;
using gt3r::lobby_row_of;
using gt3r::OpponentGrid;

bool loopback_only() {
    const char* e = std::getenv("GT4R_NET_LOOPBACK");
    return e && *e && *e != '0';
}

std::string capitalized(std::string s) {
    if (!s.empty()) s[0] = char(std::toupper(u8(s[0])));
    return s;
}

u32 rgb_of(const CarCatalog::Paint& p) { return u32(p.rgb[0]) | u32(p.rgb[1]) << 8 | u32(p.rgb[2]) << 16; }

class OnlineLobbyScreen : public Screen, public gt3r::OnlineLobby {
public:
    OnlineLobbyScreen(App& app, menu::Runtime& rt) : app_(app), rt_(rt), side_(app, nullptr), tuning_(app), course_pages_(app) {
        available_ = online_setup(app);
        net::Lobby& l = net::lobby();
        l.observe = [this](const rv::Event& e) { session_event(e); };
        l.ask_downloads = true;
        l.ask_liveries = online_livery_setting(app.config()) == "ask";
        const menu::GameState::Unit u = rt.game().power_unit();
        power_factor_ = u.factor, power_name_ = u.name ? u.name : "PS";
        online_power_unit(rt.game());
        if (available_) read_disc(app);
        load_lobby_config("tsukuba");
        read_config(app.config());
        if (!available_) status("This disc has no online races", true);
        // Too old for the relay: said at once, every time Online battle opens.
        else if (updates().required() && !app.scripted()) updates().open_dialog();
    }

    ~OnlineLobbyScreen() override {
        net::Lobby& l = net::lobby();
        l.observe = {};
        l.ask_downloads = false;
        l.end();
    }

    void update(App& app, double) override {
        if (!available_) {
            bool back = false;
            for (const auto& a : pointer_.take())
                back |= a.kind == gt3r::MenuAction::Kind::Back || (a.kind == gt3r::MenuAction::Kind::Click && unavailable_back_.contains(a.x, a.y));
            if (back || app.menu().pressed(PadButton::Triangle) || app.menu().pressed(PadButton::Circle) || app.menu().pressed(PadButton::Cross))
                app.pop();
            return;
        }
        if (playlist_) playlist_to(*playlist_, rt_.game().bgm_playlist); // (the last race's songs: the next one goes on from them)
        cars_.warm(2);
        lobby_update(app.menu());
    }
    void render(App&, Ui& ui) override {
        if (available_) return lobby_render(ui);
        ui.clear();
        gt3r::menu_header(ui, "Online battle", {}, &unavailable_back_);
        gt3r::menu_message(ui, gt3r::menu_body(ui), "This disc has no online races", true);
        gt3r::menu_footer(ui, "{Triangle} Back");
    }
    void on_event(App& app, const SDL_Event& e) override { lobby_event(app.menu(), e); }
    // The Discord status (app/presence.h): the lobby and its players.
    bool presence(App&, net::PresenceText& t) override {
        const rv::Session& s = net::lobby().session();
        if (page_ == Page::Start || !s.joined()) {
            t.details = "Online battle", t.state = "Finding a race";
            return true;
        }
        t.details = "Online battle lobby", t.state = s.is_host() ? "Hosting" : "Waiting for the race";
        t.party_size = int(s.players().size()), t.party_max = net::kMaxLobbyPlayers;
        return true;
    }
    bool landscape_ui() const override { return true; }

    // Joining from Discord (app/presence.h).
    std::optional<std::string> take_discord_join() override { return discord_status().take_join(); }

private:
    // The lobby's pages, then ours.
    struct Page {
        enum : int { Start = kPageStart, Lobby = kPageLobby, Cars = kFirstSidePage, Courses, Rules, Tires, Tuning, Cpu, Assists };
    };
    // Our rows of the lobby page.
    enum Row { kCpu, kWear, kBoost, kRules, kAllowedTires, kCar, kColor, kTires, kTuning, kGearbox, kAsm, kTcs, kAssists };
    enum StartRow { kStartAsm, kStartTcs };

    // ---- The disc and the saved game.

    void read_disc(App& app) {
        if (app.disc()->info().mod == DiscMod::SpecII) saved_assists_ = menu::spec_ii_assists(rt_.game());
        // The tires' names: the race's words in the game's language (rtext/race<language>.rt2, as the race display's).
        if (gt3r::Vfs* vfs = app.vfs())
            for (const std::string& region : {app.disc()->info().language, std::string("US"), std::string("GB"), std::string("JP")})
                if (const std::optional<Bytes> t = vfs->read("rtext/race" + region + ".rt2"); t && menu::TextTable::is_table(*t)) {
                    words_.emplace(menu::TextTable::parse(*t));
                    break;
                }
        read_cars();
        side_.facts = [this](const gt3r::PickerCar& c) { return car_facts(c); };
        side_.is_favorite = [this](const gt3r::PickerCar& c) { return cars_.favorite(c.label); };
        read_courses();
        // What the CPU cars' skills give their drivers, and the cars of an event for a first lineup.
        try {
            gt3r::Vfs* vfs = app.vfs();
            const db::RaceEvents events(*app.db(), [vfs](const std::string& path) { return vfs->read(path); });
            drivers_ = net::cpu_drivers(events);
            for (const std::string& label : events.labels()) {
                if (label.rfind("am_", 0) != 0 || first_lineup_.size() >= size_t(net::kMaxCpuCars)) continue;
                first_lineup_.clear();
                if (const std::optional<db::RaceEvent> e = events.event(label))
                    for (const db::Opponent& o : events.pool(*e))
                        if (cars_.find_disc(o.car) >= 0 && std::find(first_lineup_.begin(), first_lineup_.end(), o.car) == first_lineup_.end())
                            first_lineup_.push_back(o.car);
            }
        } catch (const std::exception& e) {
            LOG_WARN("Online: the events: %s", e.what());
        }
    }

    void read_courses() {
        // Every course of the disc's lists that has a course file (Quick race's Arcade list), whatever the saved game has open.
        std::vector<gt3r::LobbyCourse> courses;
        std::set<std::string> seen;
        try {
            gt3r::Vfs* vfs = app_.vfs();
            for (const menu::SaveEditor::Course& c : tuning_.editor().courses())
                if (seen.insert(c.label).second && !c.photo && vfs->exists("crs/" + c.label))
                    courses.push_back({c.label, can_show(c.name) && !c.name.empty() ? c.name : c.label});
            for (const auto& c : app_.db()->mod_courses())
                if (c.id && seen.insert(c.label).second && vfs->exists("crs/" + c.label))
                    courses.push_back({c.label, (can_show(c.name) && !c.name.empty() ? c.name : c.label) + " (mod)"});
        } catch (const std::exception& e) {
            LOG_WARN("Online: the courses: %s", e.what());
        }
        set_courses(std::move(courses));
    }

    // The cars, at first and again once a mod came.
    void read_cars() {
        try {
            catalog_ = CarCatalog::of(app_);
        } catch (const std::exception& e) {
            LOG_WARN("Online: the cars: %s", e.what());
        }
        cars_.read(app_, catalog_, menu::garage_choices(rt_), rt_.game().favorite_cars, online_builder());
        side_.set_cars(catalog_);
        for (OpponentGrid* g : {&cpu_grid_, &cpu_view_}) g->attach(cars_.list(), side_, [this](const std::string& label) { return cpu_car(label); });
        ours_key_.clear(), cpu_digests_.clear();
        roster_stats_ = {};
    }

    // ---- The lobby's side (app/online_lobby.h).

    gt3r::IniDocument& config() override { return app_.config(); }
    void save_config() override { app_.save_config(); }
    SDL_Window* window() const override { return SDL_GetRenderWindow(app_.renderer()); }
    bool game_keyboard() const override { return app_.touch_ui(); }
    void leave_screen() override { app_.pop(); }
    bool update_required() const override { return updates().required(); }
    // "Update required to play online: version 0.2.0" (the update check, or a relay's refusal).
    std::string update_text() const override {
        const net::GameVersion& v = updates().latest();
        return "Update required to play online" + (v.known() ? ": version " + v.number() : std::string());
    }
    void open_update_dialog() override { updates().open_dialog(); }
    void note_update_required(const rv::UpdateRequired& u) override { updates().note_required(app_, u); }
    std::string start_hint() const override { return "Internet & LAN"; }
    u16 default_port() const override { return net::kLanPort; }
    std::string default_server() const override { return online_server(app_.config()); }
    std::string suggested_server() const override { return kOfferedServer; }
    std::string default_name() const override { return net::online_name(std::nullopt); }
    void clean_name(std::string& name) const override { name = net::online_name(name); }
    std::string join_address(const std::string& address) const override {
        return address.find(':') == std::string::npos ? address + ":" + std::to_string(port_) : address;
    }
    // ASM / TCS on the start page.
    std::vector<LobbyRow> start_rows() override {
        if (saved_assists_) {
            std::vector<LobbyRow> rows;
            for (size_t i = 0; i < assist_choices_.size(); ++i)
                rows.push_back(lobby_row_of(int(i), kAssistNames[i], assist_value(i), true, true));
            return rows;
        }
        return {lobby_row_of(kStartAsm, "Stability control (ASM)", asm_on_ ? "On" : "Off", true, true),
                lobby_row_of(kStartTcs, "Traction control (TCS)", tcs_on_ ? "On" : "Off", true, true)};
    }
    void start_row_action(int id, int h) override {
        if (saved_assists_) change_assist(size_t(id), h);
        else (id == kStartAsm ? asm_on_ : tcs_on_) ^= true;
    }
    // The local network's lobbies of this disc.
    std::optional<Lan> lan() const override {
        const std::optional<rv::OnlineDisc> disc = app_.disc() ? net::online_disc(app_.disc()->info()) : std::nullopt;
        if (!disc) return std::nullopt;
        return Lan{net::kLanWire, disc->id, net::kMaxLobbyPlayers, loopback_only()};
    }
    // The host's session on the first free of four ports.
    bool open_host(u16 port, std::string* error) override {
        for (int i = 0; i < 4; ++i)
            if (net::lobby().session().host(u16(port + i), name_, "", 0, error)) return true;
        return false;
    }
    std::optional<gt3r::game::CourseLibrary> course_library() override {
        auto library = online_courses(app_);
        library.rescan = [this, rescan = library.rescan] {
            course_pages_.reset_pictures();
            tuning_.clear();
            rescan();
            read_courses();
            refresh_cars();
        };
        return library;
    }
    // Guests need the course offer as soon as the host chooses it, before anyone presses Ready.
    void publish_course() {
        auto& session = net::lobby().session();
        if (!session.is_host()) return;
        auto settings = session.settings();
        prepare_course(settings);
        if (settings.course != session.course() || settings.course_mod != session.settings().course_mod) {
            starting_ = false;
            session.set_settings(settings);
        }
    }
    void session_opened(bool) override {
        net::Lobby& l = net::lobby();
        l.begin(name_);
        ready_ = starting_ = false;
        prompts_.clear(), players_seen_ = 0;
        l.enter_sync();
        publish_course();
        announce();
    }

    void poll_session() override {
        net::Lobby& l = net::lobby();
        l.poll(); // (its events come to session_event through Lobby::observe)
        if (l.closed()) {
            l.end();
            return;
        }
        if (std::optional<net::OnlineRace> online = l.take_race()) race(std::move(*online));
    }
    void side_frame() override {
        net::Lobby& l = net::lobby();
        if (!l.active()) return;
        // A player came or went: the room left for the host's CPU cars.
        if (l.host() && l.count() != players_seen_) players_seen_ = l.count(), push_cpu();
        // The rules or the course changed: what the open car page lists.
        if (const auto now = std::pair{l.limits(), l.host_member().course}; !rules_seen_ || *rules_seen_ != now) {
            rules_seen_ = now;
            if (page_ == Page::Cars) car_pages_.refresh();
        }
        if (page_ != Page::Start && page_ != Page::Cars && page_ != Page::Courses)
            for (net::Lobby::Offer& o : l.offers()) prompts_.push_back(std::move(o));
        for (const net::Lobby::Fetched& f : l.take_fetched()) downloaded(f);
        // (Scripted runs: GT4R_LOBBY_CODEFILE=<file> gets the host's code.)
        if (static const char* code_file = std::getenv("GT4R_LOBBY_CODEFILE"); code_file && *code_file && !code_written_ && l.host() &&
                                                                               !l.session().code().empty()) {
            const std::string code = l.session().code();
            code_written_ = gt3r::write_host_file(code_file, ByteSpan(reinterpret_cast<const u8*>(code.data()), code.size()));
        }
    }
    void back_from_race() override {
        net::Lobby& l = net::lobby();
        l.end_race();
        ready_ = starting_ = false;
        if (!l.active()) return;
        l.enter_sync();
        announce();
    }

    void draw_course_preview(const std::string& course, const SDL_FRect& area) override {
        course_pages_.draw_preview(course, area);
    }
    void draw_vehicle_preview(Ui&, const SDL_FRect& area) override {
        if (cars_.has(car_sel_)) side_.draw_card(area, cars_[car_sel_], paint_);
    }
    void open_course_page() override {
        course_pages_.open(courses_, course_sel_);
        open_page(Page::Courses);
        page_sound(app_, "ok");
    }
    void settings_changed() override {
        rules_.laps = laps_, rules_.ghost_ping_ms = ghost_ms_;
        publish_course();
        announce();
        push_cpu();
        if (page_ == Page::Cars) car_pages_.refresh();
    }
    std::string shown_course() const override { return net::lobby().host_member().course; }
    int shown_laps() const override { return net::lobby().host_member().rules.laps; }
    u16 shown_ghost_ms() const override {
        return u16(net::lobby().host() ? ghost_ms_ : net::lobby().host_member().rules.ghost_ping_ms);
    }

    // ---- The lobby page.

    Layout lobby_layout() const override {
        if (saved_assists_) return {{kCpu}, {kWear, kBoost, kRules, kAllowedTires}, {kCar, kColor, kTires, kTuning, kGearbox, kAssists}};
        return {{kCpu}, {kWear, kBoost, kRules, kAllowedTires}, {kCar, kColor, kTires, kTuning, kGearbox, kAsm, kTcs}};
    }

    LobbyRow lobby_row(int id) override {
        net::Lobby& l = net::lobby();
        const bool host = l.session().is_host(), ready = my_ready();
        const net::RaceRules& race = host ? rules_ : l.host_member().rules;
        const net::LobbyLimits rules = rules_now();
        static const char* const kBoostNames[] = {"None", "Weak", "Strong"};
        LobbyRow r;
        switch (id) {
        case kCpu:
            r = lobby_row_of(kCpu, "CPU cars", cpu_summary(), true, host && cpu_limit() > 0,
                             host ? "{Cross}: edit lineup   {Left/Right}: remove / add CPU cars" : "{Cross}: view lineup");
            r.opens = true;
            break;
        case kWear:
            r = lobby_row_of(kWear, "Tire wear", race.tire_wear ? "On" : "Off", host, host, race.tire_wear ? "Pit for fresh tires" : "");
            break;
        case kBoost: r = lobby_row_of(kBoost, "Boost", kBoostNames[std::clamp(race.boost, 0, 2)], host, host); break;
        case kRules:
            r = lobby_row_of(kRules, "Car rules", capitalized(net::limits_summary(rules, power_factor_, power_name_)), true, false,
                             host ? "{Cross}: edit car rules" : "{Cross}: view car rules");
            r.opens = true;
            break;
        case kAllowedTires:
            r = lobby_row_of(kAllowedTires, "Allowed tires", tire_rule_text(), true, false,
                             host ? "{Cross}: set lobby tire restrictions" : "{Cross}: view lobby tire restrictions");
            r.opens = true;
            break;
        case kCar: {
            if (!cars_.count()) return lobby_row_of(kCar, "Change car", "-", false, false);
            const std::string problem = ready_problem();
            r = lobby_row_of(kCar, "Change car", cars_[car_sel_].name, !ready, !ready,
                             problem.empty() ? (ready ? "Unready to change your car" : "{Cross}: choose a car") : problem);
            r.opens = !ready;
            r.hint_color = problem.empty() ? colors::kDim : colors::kBad;
            break;
        }
        case kColor: return gt3r::lobby_paint_row(kColor, our_paints(), paint_, garage_selected(), ready);
        case kTires: {
            if (!cars_.count()) return lobby_row_of(kTires, "My tires", "-", false, false);
            const std::array<int, 2> t = ours().facts.tires;
            std::string value = t[0] >= 0 ? tire_name(t[0]) : "?";
            if (t[1] >= 0 && t[1] != t[0]) value += " / " + tire_name(t[1]) + " (rear)";
            const bool allowed = tires_allowed(t, rules.tires);
            const std::string loose = loose_tires();
            r = lobby_row_of(kTires, "My tires", value, !ready, !ready,
                             !loose.empty() ? "Every car uses " + loose + " tires on this course"
                             : !allowed     ? "These tires are restricted by the host"
                             : ready        ? "Unready to change your tires"
                                            : "{Left/Right}: choose among the allowed tires for your car");
            r.hint_color = allowed ? colors::kDim : colors::kBad;
            break;
        }
        case kTuning: {
            if (!cars_.count()) return lobby_row_of(kTuning, "Car setup", "-", false, false);
            const auto& facts = ours().facts;
            const bool stock_only = rules.stock_settings && facts.settings_changed;
            const char* setup = facts.settings_changed ? (!settings_.empty() ? "Changed in the lobby" : "The garage car's")
                                                       : facts.assists_changed ? "Assists only" : "Stock";
            r = lobby_row_of(kTuning, "Car setup", setup, true, false,
                             stock_only ? "The host allows stock settings only" : "{Cross}: adjust settings");
            r.hint_color = stock_only ? colors::kBad : colors::kDim;
            r.opens = true;
            break;
        }
        case kGearbox: r = lobby_row_of(kGearbox, "Transmission", automatic_ ? "Automatic" : "Manual", true, true); break;
        case kAsm: r = lobby_row_of(kAsm, "Stability (ASM)", asm_on_ ? "On" : "Off", true, true); break;
        case kTcs: r = lobby_row_of(kTcs, "Traction (TCS)", tcs_on_ ? "On" : "Off", true, true); break;
        case kAssists: {
            const auto [over, under, tcs] = assists();
            const std::string value = std::string("ASM ") + assist_name(over) + "/" + assist_name(under) + "   TCS " + assist_name(tcs);
            r = lobby_row_of(kAssists, "Driving assists", value, true, false, "{Cross} to adjust oversteer, understeer and traction control");
            r.opens = true;
            break;
        }
        default: break;
        }
        return r;
    }

    // Left / Right (`h`, or an arrow) and Cross (or a click) on one of our lobby rows.
    void row_action(int id, int h, bool cross) override {
        const bool host = net::lobby().host(), ready = my_ready();
        switch (id) {
        case kCpu: // the CPU cars' page (everyone sees it; the host changes it); Left / Right: how many
            if (cross) {
                open_page(Page::Cpu);
                reset_cpu_page();
                page_sound(app_, "ok");
                break;
            }
            if (!host || !h) break;
            cpu_grid_.set_limit(cpu_limit());
            if (cpu_grid_.limit() == 0) break;
            cpu_grid_.set_count(std::clamp(cpu_grid_.shown() + (h > 0 ? 1 : -1), 0, cpu_grid_.limit()));
            push_cpu();
            break;
        case kWear:
            if (!host || (!h && !cross)) break;
            rules_.tire_wear = !rules_.tire_wear;
            settings_changed();
            break;
        case kBoost:
            if (!host || (!h && !cross)) break;
            rules_.boost = cross ? (rules_.boost + 1) % 3 : std::clamp(rules_.boost + (h > 0 ? 1 : -1), 0, 2);
            settings_changed();
            break;
        case kRules: // the rules page (everyone sees it; the host changes it)
            if (!cross) break;
            open_page(Page::Rules);
            rules_sel_ = 0;
            page_sound(app_, "ok");
            break;
        case kAllowedTires:
            if (cross) open_tire_rules();
            break;
        case kCar:
            if (!cars_.count() || ready) break;
            if (cross) { // the car page
                open_car_page();
                page_sound(app_, "ok");
                break;
            }
            if (!h) break;
            take_car(((car_sel_ + h) % cars_.count() + cars_.count()) % cars_.count(), 0);
            break;
        case kColor: {
            if ((!h && !cross) || ready || garage_selected() || !cars_.count()) break; // (a garage car keeps its own paint)
            const int n = int(our_paints().size());
            if (n < 2) break;
            paint_ = (paint_ + (h > 0 ? 1 : -1) + n) % n;
            announce();
            break;
        }
        case kTires: {
            if (!cars_.count() || ready || (!h && !cross)) break;
            const std::vector<int> ok = cars_.tires(car_sel_, rules_now().tires);
            if (ok.empty()) {
                status("The host allows none of this car's tires", true);
                break;
            }
            // The next allowed kind after the car's (Cross steps forward); from one not allowed, the first or the last.
            const auto at = std::find(ok.begin(), ok.end(), ours().facts.tires[0]);
            const int k = at == ok.end() ? (h < 0 ? int(ok.size()) - 1 : 0) : (int(at - ok.begin()) + (h < 0 ? -1 : 1) + int(ok.size())) % int(ok.size());
            set_tires(ok[size_t(k)]);
            announce();
            break;
        }
        case kTuning:
            if (!cross || !cars_.count()) break;
            if (!open_sheet()) {
                status("This car's settings cannot be changed here", true);
                break;
            }
            open_page(Page::Tuning);
            tune_sel_ = tune_top_ = 0;
            page_sound(app_, "ok");
            break;
        case kGearbox:
            if (!h && !cross) break;
            automatic_ = !automatic_;
            announce();
            break;
        case kAssists:
            if (!cross) break;
            open_page(Page::Assists);
            assists_sel_ = 0;
            page_sound(app_, "ok");
            break;
        case kAsm:
        case kTcs: // our own car's, Ready or not
            if (!h && !cross) break;
            (id == kAsm ? asm_on_ : tcs_on_) ^= true;
            announce();
            break;
        default: break;
        }
    }

    // The paint chip on the Color row.
    void draw_row_extra(Ui& ui, int id, float y, float value_x, bool arrows) override {
        if (id != kColor) return;
        if (const std::vector<gt3r::PaintInfo> paints = our_paints(); !paints.empty())
            gt3r::draw_paint_chip(ui, value_x + (arrows ? 12 : 0), y - 1, 18, 9, paints[paint_at(paints)].rgb, false);
    }
    std::string car_warning() override { return net::lobby().session().joined() ? ready_problem() : ""; }
    bool roster_two_lines() const override { return true; }

    // The digest covers race equipment and condition. Rebuild only the seat whose setup changed.
    std::string roster_figures(int seat, const net::CarChoice& car) {
        net::CarBuilder* builder = online_builder();
        if (!builder || !car.digest || seat < 0 || seat >= net::kMaxLobbyPlayers) return {};
        auto& stats = roster_stats_[size_t(seat)];
        if (stats.digest != car.digest) {
            stats.digest = car.digest;
            const int ps = builder->power(car), kg = builder->weight(car);
            stats.text = ps > 0 && kg > 0 ? power_text(ps) + "  /  " + std::to_string(kg) + " kg" : "";
        }
        return stats.text;
    }
    gt3r::RosterCar roster_car(const rv::Player& p) override {
        net::Lobby& l = net::lobby();
        gt3r::RosterCar out;
        const int i = index_of(p.id);
        if (i < 0) return out;
        const net::Member& m = l.member(i);
        if (!m.choice) {
            out.text = l.heard(i) ? "Choosing a car" : "Joining";
            return out;
        }
        const net::CarChoice& c = *m.choice;
        out.text = (c.from_garage() ? "Garage: " : "") + name_of(c.label);
        if (!c.package.empty() || !c.donor.empty()) out.text += cars_.find_disc(c.label) >= 0 ? " (mod)" : " (mod, not installed)";
        out.rgb = paint_of(c.label, l.paint_here(c));
        out.blocked = i != l.my_index() && !l.car_problem(i).empty();
        if (!out.blocked) out.figures = roster_figures(i, c);
        return out;
    }
    // The host's CPU cars after the players.
    std::string roster_extra_title() const override { return "  +  " + std::to_string(roster_extra_count()) + " CPU"; }
    int roster_extra_count() const override { return int(net::lobby().cpu().size()); }
    std::vector<gt3r::RosterExtra> roster_extras(int first, int end) override {
        net::Lobby& l = net::lobby();
        std::vector<gt3r::RosterExtra> out;
        for (int k = first; k < std::min(end, int(l.cpu().size())); ++k) {
            const net::CpuCar& c = l.cpu()[size_t(k)];
            gt3r::RosterExtra r;
            r.name = "CPU " + std::to_string(k + 1), r.status = net::cpu_skill_name(c.skill);
            if (c.known) {
                r.car = name_of(c.choice.label);
                r.rgb = paint_of(c.choice.label, c.choice.paint);
                r.blocked = !l.host() && !l.cpu_problem(k).empty();
                if (!r.blocked) r.figures = roster_figures(l.count() + k, c.choice);
            }
            out.push_back(std::move(r));
        }
        return out;
    }

    // Readiness: our record's sequence.
    bool my_ready() const override { return ready_ && !net::lobby().session().is_host(); }
    void set_my_ready(bool ready) override {
        ready_ = ready;
        announce();
    }
    bool player_ready(const rv::Player& p) const override {
        net::Lobby& l = net::lobby();
        const int i = index_of(p.id);
        return i >= 0 && l.member(i).sequence >= 8 && l.member(i).choice && l.member(i).sync == l.round();
    }
    bool everyone_ready() const override {
        net::Lobby& l = net::lobby();
        if (l.count() < 2 || !l.session().course_ready()) return false;
        for (int i = 1; i < l.count(); ++i)
            if (const rv::Player* p = l.session().player(l.id_of(i)); !p || !player_ready(*p)) return false;
        return true;
    }
    void start() override {
        starting_ = true;
        announce();
        net::lobby().want_race(course_label());
    }
    // The host's Start: every player's car and the CPU cars against the rules, room on the course's grid for everyone, every
    // game new enough for CPU cars, every car as its owner races it.
    std::string start_problem() override {
        net::Lobby& l = net::lobby();
        push_cpu(); // (the CPU cars that fit the players there are now)
        if (const int most = grid_size(course_label()); most > 0 && l.count() > most)
            return "This course's grid has room for " + std::to_string(most) + " cars";
        if (const std::string why = ready_problem(); !why.empty()) return "Your car: " + why;
        for (int k = 0; k < int(l.cpu().size()); ++k) {
            std::string why = cpu_car_problem(cpu_grid_.car(k).car);
            if (why.empty()) why = l.cpu_problem(k);
            if (!why.empty()) return "CPU car " + std::to_string(k + 1) + ": " + why;
        }
        if (const std::string old = l.too_old_for_cpu(); !old.empty()) return old + "'s game is too old for CPU cars (they need to update)";
        return remote_problem();
    }
    std::string ready_problem() const override {
        if (!cars_.count()) return "no cars found on the disc";
        const net::LobbyLimits rules = rules_now();
        if (!rules.any_car && !garage_selected() && !cars_.favorite(cars_[car_sel_].label)) return "favorite cars only";
        if (std::string why = net::facts_problem(ours().facts, rules); !why.empty()) return why;
        return net::power_problem(ours().power, rules, power_factor_, power_name_);
    }
    std::string remote_problem() const override {
        net::Lobby& l = net::lobby();
        for (int i = 0; i < l.count(); ++i)
            if (i != l.my_index())
                if (const std::string why = l.car_problem(i); !why.empty()) return l.name(i) + "'s car: " + why;
        if (!l.host())
            for (int k = 0; k < int(l.cpu().size()); ++k) {
                if (!l.cpu()[size_t(k)].known) return "Waiting for the host's CPU cars";
                if (const std::string why = l.cpu_problem(k); !why.empty()) return "CPU car " + std::to_string(k + 1) + ": " + why;
            }
        return {};
    }

    // ---- Our pages.

    void side_page_update(MenuInput& m) override {
        switch (page_) {
        case Page::Cars: update_car_page(); break;
        case Page::Courses: update_course_page(); break;
        case Page::Rules: update_rows_page(m, rules_sel_, kRRows, [&](int row, int h, bool cross) { rules_action(row, h, cross); }); break;
        case Page::Tires: update_rows_page(m, tires_sel_, kTRows, [&](int row, int h, bool cross) { tires_action(row, h, cross); }); break;
        case Page::Assists:
            update_rows_page(m, assists_sel_, int(assist_choices_.size()) + 1, [&](int row, int h, bool cross) {
                if (size_t(row) == assist_choices_.size()) {
                    if (cross) {
                        back_to_lobby(kAssists);
                        page_sound(app_, "cancel");
                    }
                } else if (h || cross) {
                    change_assist(size_t(row), h);
                    announce();
                    remember();
                    page_sound(app_, "cursor");
                }
            });
            break;
        case Page::Tuning:
            update_list_page(m, tune_sel_, tune_top_, int(tune_rows().size()), [&](int row, int h, bool cross) { tune_action(tune_rows()[size_t(row)], h, cross); });
            break;
        case Page::Cpu: update_cpu(m); break;
        default: back_to_lobby(); break;
        }
    }
    void side_page_render(Ui& ui) override {
        switch (page_) {
        case Page::Cars: car_pages_.render(ui); break;
        case Page::Courses: course_pages_.render(ui); break;
        case Page::Rules: render_rules(ui); break;
        case Page::Tires: render_tires(ui); break;
        case Page::Assists: render_assists(ui); break;
        case Page::Tuning: render_tuning(ui); break;
        case Page::Cpu: render_cpu_page(ui, cpu_page_grid(), cpu_limit()); break;
        default: break;
        }
    }
    std::optional<bool> side_page_clickable(float x, float y) const override {
        if (page_ == Page::Cars) return car_pages_.clickable(x, y);
        if (page_ == Page::Courses) return course_pages_.clickable(x, y);
        return std::nullopt;
    }
    bool side_page_event(const SDL_Event& e) override {
        if (page_ == Page::Cars) car_pages_.event(e);
        else if (page_ == Page::Courses) course_pages_.event(e);
        else return false;
        return true;
    }
    void close_side_page() override {
        car_pages_.close();
        course_pages_.close();
        picking_cpu_ = -1;
    }

    // ---- The car and course pages.

    void open_car_page() {
        car_pages_.open(side_, cars_.list(), car_sel_, paint_,
                        [this](int i, int) {
                            const std::string why = net::lobby().session().joined() ? car_problem(i) : std::string();
                            return why.empty() ? std::string() : "Not allowed here: " + why;
                        },
                        [this](int i) { return car_problem(i).empty(); }, CarPages::Entry::Makers);
        open_page(Page::Cars);
    }
    void update_car_page() {
        const CarPages::Result r = car_pages_.update();
        if (r == CarPages::Result::None) return;
        if (picking_cpu_ >= 0) { // a CPU car's (the host's CPU cars page)
            const int k = std::exchange(picking_cpu_, -1);
            open_page(Page::Cpu);
            if (r == CarPages::Result::Chosen && net::lobby().host() && cpu_car_ok(car_pages_.car())) {
                cpu_grid_.set_car(k, car_pages_.car(), car_pages_.paint());
                push_cpu();
            }
            remember();
            return;
        }
        back_to_lobby();
        if (r == CarPages::Result::Chosen && !my_ready()) take_car(car_pages_.car(), car_pages_.paint());
        remember(); // (the page's filter too)
    }
    void update_course_page() {
        const CoursePages::Result r = course_pages_.update();
        if (r == CoursePages::Result::None) return;
        back_to_lobby();
        if (r != CoursePages::Result::Chosen || !net::lobby().host()) return;
        course_sel_ = course_pages_.course();
        settings_changed();
        remember();
    }
    // The car page's facts after the year.
    std::vector<std::pair<std::string, std::string>> car_facts(const gt3r::PickerCar& c) {
        int i = -1;
        for (int k = 0; k < cars_.count() && i < 0; ++k)
            if (cars_[k].label == c.label && cars_[k].garage == c.garage) i = k;
        std::vector<std::pair<std::string, std::string>> out;
        if (i < 0) return out;
        const net::CarFacts& f = cars_.facts(i);
        if (f.drive) out.emplace_back("Drive", net::drive_rule_name(f.drive));
        if (const int ps = cars_.power(i)) out.emplace_back("Power", power_text(ps));
        if (const int kg = cars_.weight(i)) out.emplace_back("Weight", std::to_string(kg) + " kg");
        return out;
    }

    // ---- The car rules.

    enum RulesRow { kRMods, kRTuned, kRSettings, kRTires, kRCars, kRType, kRDrive, kRAspiration, kRPower, kRReset, kRBack, kRRows };
    static constexpr int kPowerSteps[] = {0, 200, 250, 300, 350, 400, 450, 500, 600, 700};

    // Left / Right (or an arrow) and Cross (or a click) on a rules row; only the host changes them.
    void rules_action(int row, int h, bool cross) {
        if (row == kRBack) {
            if (!cross) return;
            back_to_lobby(kRules);
            page_sound(app_, "cancel");
            return;
        }
        if (row == kRTires) { // the tires' page (everyone sees it; the host changes it)
            if (cross) open_tire_rules();
            return;
        }
        if (!net::lobby().host() || (!h && !cross)) return;
        const int step = h ? (h > 0 ? 1 : -1) : 1; // Cross steps forward
        auto cycle = [&](u8& v, int n) { v = u8((int(v) + step + n + 1) % (n + 1)); };
        net::LobbyLimits& r = limits_;
        switch (row) {
        case kRMods: r.mods = !r.mods; break;
        case kRTuned: r.garage_cars = !r.garage_cars; break;
        case kRSettings: r.stock_settings = !r.stock_settings; break;
        case kRCars: r.any_car = !r.any_car; break;
        case kRType: cycle(r.type, net::kTypeRules); break;
        case kRDrive: cycle(r.drive, net::kDriveRules); break;
        case kRAspiration: cycle(r.aspiration, net::kAspirationRules); break;
        case kRPower: {
            const int n = int(std::size(kPowerSteps));
            int k = 0;
            while (k + 1 < n && kPowerSteps[k + 1] <= int(r.max_power)) ++k; // (a limit between two steps: the lower)
            r.max_power = u16(kPowerSteps[std::clamp(k + step, 0, n - 1)]);
            break;
        }
        case kRReset:
            if (!cross) return;
            r = net::LobbyLimits{};
            break;
        default: return;
        }
        page_sound(app_, "cursor");
        settings_changed();
        remember();
    }

    void render_rules(Ui& ui) {
        const bool host = net::lobby().host();
        const net::LobbyLimits r = rules_now();
        auto only = [](const std::string& name, int rule) { return capitalized(name + (rule ? " only" : "")); };
        RowsPage p;
        p.title = "Car rules", p.hint = host ? "" : "Set by host";
        p.text = host ? "Every car must meet these rules before its player can ready up." : "Your car must meet these rules before you can ready up.";
        // (a rule: its arrows the host's)
        auto rule = [&](const char* label, std::string value, const char* help) { p.rows.push_back({label, std::move(value), help, "", host, host}); };
        rule("Mod cars", r.mods ? "Allowed: other players can download them" : "Not allowed", "Cars added by mods. Players who don't have one can download it.");
        rule("Tuned cars", r.garage_cars ? "Allowed" : "Stock cars only", "GT Mode garage cars with parts the stock car doesn't have. Tires are a separate rule.");
        rule("Car settings", r.stock_settings ? "Stock only" : "Allowed",
             saved_assists_ ? "Stock settings allow changes to ASM and TCS on Spec II. Other settings must stay stock."
                            : "Car settings changed from stock, in GT Mode or in the lobby.");
        p.rows.push_back({"Tires", tire_rule_text(), "The tires players may choose. Dirt and snow courses always use their own.", ">"});
        rule("Cars", r.any_car ? "Any" : "Favorites only", "Each player's favorite cars. Garage cars are always allowed.");
        rule("Type", only(net::type_rule_name(r.type), r.type), "Production, race, tuned or concept cars.");
        rule("Drivetrain", only(net::drive_rule_name(r.drive), r.drive), "The car's drivetrain.");
        rule("Aspiration", only(net::aspiration_rule_name(r.aspiration), r.aspiration), "Naturally aspirated, turbocharged or supercharged engines.");
        rule("Power limit", r.max_power ? "At most " + power_text(r.max_power) : "No limit", "Engine power as the car races, with its parts and settings.");
        p.rows.push_back({"Clear all rules", "", "", "", host, false, true});
        p.rows.push_back({"Back to the lobby"});
        // Your cars under these rules.
        if (cars_.count() && net::lobby().session().joined()) {
            int allowed = 0;
            for (int i = 0; i < cars_.count(); ++i) allowed += car_problem(i).empty();
            const std::string why = ready_problem();
            // (one line: the rows reach down to it)
            const std::string count = std::to_string(allowed) + " of your " + std::to_string(cars_.count()) + " cars are allowed.";
            const float x = std::ceil(Ui::text_width(count)) + 8;
            p.notes.push_back({32, count});
            p.notes.push_back({32, Ui::clip(cars_[car_sel_].name + (why.empty() ? std::string(" is allowed") : ": " + why), 580 - x),
                               why.empty() ? colors::kGood : colors::kBad, x});
        }
        p.keys = host ? "{Up/Down}: choose   {Left/Right}: change" : "{Up/Down}: choose", p.back = "back to the lobby";
        render_rows_page(ui, p, rules_sel_);
    }

    // ---- The allowed tires.

    enum TiresRow { kTAll = net::kTireKinds, kTBack, kTRows };

    void open_tire_rules() {
        tires_return_ = page_;
        open_page(Page::Tires);
        tires_sel_ = 0;
        page_sound(app_, "ok");
    }
    void tires_action(int row, int h, bool cross) {
        if (row == kTBack) {
            if (!cross) return;
            if (tires_return_ == Page::Lobby) back_to_lobby(kAllowedTires);
            else open_page(tires_return_);
            rules_sel_ = kRTires;
            page_sound(app_, "cancel");
            return;
        }
        if (!net::lobby().host() || (!h && !cross)) return;
        if (row == kTAll) {
            if (!cross) return;
            limits_.tires = net::kAllTires;
        } else if (row >= 0 && row < net::kTireKinds) {
            limits_.tires ^= u16(1u << row);
        } else {
            return;
        }
        page_sound(app_, "cursor");
        settings_changed();
        remember();
    }
    void render_tires(Ui& ui) {
        const bool host = net::lobby().host();
        const u16 mask = host ? limits_.tires : net::lobby().host_member().limits.tires;
        const std::string loose = loose_tires();
        RowsPage p;
        p.title = "Allowed tires", p.hint = host ? "" : "Set by host", p.value_x = 250;
        p.text = loose.empty() ? "Every car must be on allowed tires before its player can ready up."
                               : capitalized(loose) + " course: every car races on " + loose + " tires, whatever is allowed here.";
        const std::vector<int> mine = cars_.tires(car_sel_, net::kAllTires);
        const int now = cars_.count() ? ours().facts.tires[0] : -1;
        for (int k = 0; k < net::kTireKinds; ++k) {
            std::string hint;
            if (k == now) hint = "On your car";
            else if (cars_.count() && std::find(mine.begin(), mine.end(), k) == mine.end()) hint = "Unavailable on current car";
            p.rows.push_back({tire_name(k), (mask >> k) & 1 ? "Allowed" : "Not allowed", "", hint, host, host});
        }
        p.back = tires_return_ == Page::Lobby ? "back to the lobby" : "back to the rules";
        p.rows.push_back({"Allow all tires", "", "", "", host, false, true});
        p.rows.push_back({capitalized(p.back)});
        p.keys = host ? "{Up/Down}: choose   {Left/Right} or {Cross}: allow or not" : "{Up/Down}: choose";
        render_rows_page(ui, p, tires_sel_);
    }

    // ---- Spec II driving assists. An unset lobby choice follows the current save, including after a save change.

    static constexpr const char* kAssistNames[] = {"ASM (Oversteer)", "ASM (Understeer)", "Traction control (TCS)"};
    static constexpr const char* kAssistKeys[] = {"spec_ii_asm_oversteer", "spec_ii_asm_understeer", "spec_ii_tcs"};

    net::SpecIIAssists assists() const {
        net::SpecIIAssists result = *saved_assists_;
        for (size_t i = 0; i < result.size(); ++i) {
            if (assist_choices_[i]) result[i] = *assist_choices_[i];
            // Keep an existing online Off when the save leaves this channel to the car.
            else if (result[i] == net::Assist::Car && !(i == 2 ? tcs_on_ : asm_on_)) result[i] = net::Assist::Off;
        }
        return result;
    }
    static const char* assist_name(net::Assist mode) {
        return mode == net::Assist::Car ? "Car" : mode == net::Assist::On ? "On" : "Off";
    }
    std::string assist_value(size_t i) const {
        if (!assist_choices_[i]) return std::string("Default (") + assist_name(assists()[i]) + ")";
        return *assist_choices_[i] == net::Assist::Car ? "Car setup" : assist_name(*assist_choices_[i]);
    }
    void change_assist(size_t i, int h) {
        static constexpr std::optional<net::Assist> choices[] = {std::nullopt, net::Assist::Car, net::Assist::Off, net::Assist::On};
        constexpr int n = int(std::size(choices));
        const int at = int(std::find(std::begin(choices), std::end(choices), assist_choices_[i]) - std::begin(choices));
        assist_choices_[i] = choices[(at + (h < 0 ? -1 : 1) + n) % n];
        ours_key_.clear();
    }
    void render_assists(Ui& ui) {
        RowsPage p;
        p.title = "DRIVING ASSISTS", p.hint = "Spec II", p.value_x = 240;
        p.text = "Default follows your Spec II settings. Changes here apply only to online races.";
        for (size_t i = 0; i < assist_choices_.size(); ++i) {
            const bool legacy = !assist_choices_[i] && (*saved_assists_)[i] == net::Assist::Car && assists()[i] == net::Assist::Off;
            p.rows.push_back({kAssistNames[i], assist_value(i), legacy ? "Your existing online setting turns this assist off." : "", "", true, true});
        }
        p.rows.push_back({"Back to the lobby", "", "", "", true, false, true});
        p.notes.push_back({32, "Car setup uses the level on your car. On sets level 1. Off disables the assist."});
        p.keys = "{Up/Down} to choose   {Left/Right} or {Cross} to change", p.back = "back to the lobby";
        render_rows_page(ui, p, assists_sel_);
    }

    // ---- The car's settings.

    enum TuneAction { kTuneStock = -1, kTuneGarage = -2, kTuneBack = -3 };
    // The settings the car's parts allow, then stock settings, the garage car's own and back.
    std::vector<int> tune_rows() const {
        std::vector<int> out;
        for (size_t k = 0; k < tuning_.settings().size(); ++k) out.push_back(int(k));
        out.push_back(kTuneStock);
        if (garage_selected()) out.push_back(kTuneGarage);
        out.push_back(kTuneBack);
        return out;
    }
    // Edit the underlying setup so changing another setting never copies a global override into the tune.
    bool open_sheet() {
        net::CarBuilder* b = online_builder();
        const std::optional<sim::Equipment> eq = b && cars_.count() ? b->raced(ours().choice, 0) : std::nullopt;
        return eq && tuning_.open(cars_[car_sel_].label, *eq);
    }
    void close_tuning() {
        back_to_lobby(kTuning);
        page_sound(app_, "cancel");
    }
    // Left / Right on a setting moves it (L1 / R1 by ten), Cross on the other rows does them.
    void tune_action(int row, int h, bool cross) {
        if (row == kTuneBack) {
            if (cross) close_tuning();
            return;
        }
        net::CarBuilder* b = online_builder();
        if (my_ready() || !b) return; // Ready: the car is fixed
        std::string text;
        if (row == kTuneStock || row == kTuneGarage) {
            if (!cross) return;
            if (row == kTuneStock)
                if (const std::optional<sim::Equipment> stock = b->own_settings(ours().choice)) text = net::settings_text(*stock);
        } else {
            if (!h || !tuning_.change(size_t(row), h)) return;
            const std::optional<sim::Equipment> eq = tuning_.equipment();
            if (eq) text = net::settings_text(*eq);
        }
        set_settings(text);
        open_sheet(); // (as the car took them)
        page_sound(app_, "cursor");
        announce();
        remember();
    }
    void render_tuning(Ui& ui) {
        const bool ready = my_ready();
        ListPage p;
        p.title = "Car settings", p.hint = cars_.count() ? cars_[car_sel_].name : std::string();
        p.text = ready               ? "Unready to change your settings."
                 : garage_selected() ? "Changes apply to online races only. Your garage car is not changed."
                                     : "Changes apply to online races only.";
        const bool changed = ours().facts.settings_changed || ours().facts.assists_changed;
        for (const int row : tune_rows()) {
            if (row == kTuneStock || row == kTuneGarage) {
                const bool is = row == kTuneStock ? !changed : settings_.empty();
                p.rows.push_back({row == kTuneStock ? "Reset to stock settings" : "Reset to garage settings", is ? "In use" : "", "", "", !ready && !is, false, true});
            } else if (row == kTuneBack) {
                p.rows.push_back({"Back to the lobby", "", "", "", true, false, true});
            } else {
                const menu::SaveEditor::Setting& s = tuning_.settings()[size_t(row)];
                std::string value = tuning_.value(s);
                if (saved_assists_ && (s.setter == "ASCC" || s.setter == "TCSC")) {
                    const net::Assist mode = assists()[s.setter == "TCSC" ? 2 : size_t(s.index)];
                    if (mode != net::Assist::Car) {
                        value += mode == net::Assist::On ? "  (Level 1 online)" : "  (Off online)";
                        if (!ready && int(p.rows.size()) == tune_sel_) p.text = "Choose Car setup in Driving assists to use this level online.";
                    }
                }
                p.rows.push_back({can_show(s.name) ? s.name : s.setter + " " + std::to_string(s.index), value, "", "", !ready, !ready});
            }
        }
        if (tuning_.settings().empty()) p.empty = "This car's parts have no adjustable settings.";
        if (rules_now().stock_settings && ours().facts.settings_changed) p.warning = "The host allows stock settings only.";
        p.keys = "{Up/Down}: choose   {Left/Right}: change   {L1}/{R1}: by ten", p.back = "back to the lobby";
        render_list_page(ui, p, tune_sel_, tune_top_);
    }

    // ---- The CPU cars.

    // A car the computer may drive: one of the disc (a garage car races only as its owner's; a mod car needs every machine to
    // have it).
    bool cpu_car_ok(int i) const { return cars_.has(i) && cars_[i].garage < 0 && !cars_[i].mod; }
    int cpu_car(const std::string& label) const {
        const int i = cars_.find_disc(label);
        return cpu_car_ok(i) ? i : -1;
    }
    std::string cpu_car_problem(int i) const {
        if (!cars_.has(i)) return "no such car";
        if (cars_[i].garage >= 0) return "garage cars can't be CPU cars";
        if (cars_[i].mod) return "mod cars can't be CPU cars";
        net::LobbyLimits rules = rules_now();
        rules.any_car = true; // (each player's favorites are the players')
        return cars_.problem(i, rules, power_factor_, power_name_);
    }
    // The most cars a course takes (0: not known).
    int grid_size(const std::string& course) const {
        db::SpecDb* db = app_.db();
        const db::Labels* labels = db ? db->labels("COURSE") : nullptr;
        const db::Table* table = db ? db->table("COURSE") : nullptr;
        const std::optional<u32> id = labels ? labels->id(course) : std::nullopt;
        const ByteSpan row = table && id ? table->row(*id) : ByteSpan{};
        return row.size() > 0x11 ? row[0x11] : 0;
    }
    // Room for CPU cars: six cars in all, fewer on a course that takes fewer, less the players.
    int cpu_limit() const {
        net::Lobby& l = net::lobby();
        const int most = grid_size(l.session().is_host() ? course_label() : l.host_member().course);
        return std::clamp((most > 0 ? std::min(most, net::kMaxLobbyPlayers) : net::kMaxLobbyPlayers) - std::max(1, l.count()), 0, net::kMaxCpuCars);
    }
    // Host: the lineup as the lobby sends it (as many CPU cars as fit).
    void push_cpu() {
        net::Lobby& l = net::lobby();
        net::CarBuilder* b = online_builder();
        if (!l.host() || !b) return;
        cpu_grid_.set_limit(cpu_limit());
        const u16 tires = rules_now().tires;
        std::vector<net::CpuCar> out;
        for (int k = 0; k < cpu_grid_.shown(); ++k) {
            const OpponentGrid::Car& c = cpu_grid_.car(k);
            if (!cpu_car_ok(c.car)) break; // (a car not on this disc's list: none from here on)
            net::CpuCar car;
            car.choice = cars_.choice(c.car, c.paint);
            onto_allowed_tires(car.choice, c.car, tires);
            u64& digest = cpu_digests_[car.choice.label + "/" + std::to_string(car.choice.paint) + "/" + std::to_string(car.choice.tire)];
            if (!digest) digest = b->digest(car.choice);
            car.choice.digest = digest;
            car.skill = u8(std::clamp(c.skill, 0, net::kCpuSkills - 1)), car.driver = net::pack_cpu_driver(drivers_[size_t(car.skill)]);
            out.push_back(std::move(car));
        }
        const int place = std::min(cpu_grid_.player_place(), int(out.size()));
        l.set_cpu(std::move(out), place);
    }
    // A CPU car whose own tires the rules do not allow: the allowed kind nearest them (the softer of two as near).
    void onto_allowed_tires(net::CarChoice& c, int i, u16 mask) const {
        const std::array<int, 2> own = cars_.facts(i).tires;
        const std::vector<int> ok = cars_.tires(i, mask);
        if (tires_allowed(own, mask) || ok.empty()) return;
        int best = ok.front();
        for (int k : ok)
            if (std::abs(k - own[0]) <= std::abs(best - own[0])) best = k;
        online_builder()->put_on_tires(c, best);
    }
    // Everyone else: the host's lineup on the page (read-only).
    void sync_cpu_view() {
        net::Lobby& l = net::lobby();
        cpu_view_.set_limit(OpponentGrid::kMaxCars);
        cpu_view_.set_count(int(l.cpu().size()));
        cpu_view_.set_player_place(l.cpu_place());
        for (size_t k = 0; k < l.cpu().size(); ++k) {
            OpponentGrid::Car c;
            c.label = l.cpu()[k].choice.label, c.paint = l.cpu()[k].choice.paint, c.skill = l.cpu()[k].skill;
            cpu_view_.set_place(int(k), c);
        }
    }
    OpponentGrid& cpu_page_grid() { return net::lobby().host() ? cpu_grid_ : cpu_view_; }
    // "None", "3 - Beginner", "2 - Mixed skills".
    std::string cpu_summary() const {
        net::Lobby& l = net::lobby();
        const std::vector<net::CpuCar>& cpu = l.cpu();
        if (cpu.empty()) return l.host() && cpu_limit() == 0 ? "Grid full" : "None";
        const bool same = std::all_of(cpu.begin(), cpu.end(), [&](const net::CpuCar& c) { return c.skill == cpu[0].skill; });
        return std::to_string(cpu.size()) + " - " + (same ? net::cpu_skill_name(cpu[0].skill) : "Mixed skills");
    }
    void update_cpu(MenuInput& m) {
        OpponentGrid& g = cpu_page_grid();
        if (net::lobby().host()) g.set_limit(cpu_limit());
        else sync_cpu_view();
        const CpuAction a = update_cpu_page(m, g);
        if (a.moved || a.changed) page_sound(app_, "cursor");
        if (a.changed) push_cpu(), remember();
        if (a.back) {
            back_to_lobby(kCpu);
            page_sound(app_, "cancel");
        } else if (a.pick >= 0) { // its car page
            picking_cpu_ = a.pick;
            const OpponentGrid::Car& c = cpu_grid_.car(a.pick);
            car_pages_.open(side_, cars_.list(), c.car, c.paint,
                            [this](int i, int) {
                                const std::string why = cpu_car_problem(i);
                                return why.empty() ? std::string() : "Not for CPU cars here: " + why;
                            },
                            [this](int i) { return cpu_car_problem(i).empty(); }, CarPages::Entry::Makers);
            open_page(Page::Cars);
            page_sound(app_, "ok");
        }
    }

    // ---- Other players' mod cars, wheels and liveries.

    bool modal_open() const override { return page_ != Page::Cars && page_ != Page::Courses && !prompts_.empty(); }
    void modal_update(MenuInput& m) override {
        const std::optional<bool> yes = download_answer(m);
        if (!yes) return;
        const net::Lobby::Offer p = std::move(prompts_.front());
        prompts_.pop_front();
        if (!p.wheels.empty()) {
            for (const auto& w : p.wheels) {
                if (*yes) net::lobby().accept(w.hash);
                else net::lobby().decline(w.hash);
            }
            status(*yes ? "Downloading wheels from " + p.from + "..." : "Skipped wheel download.", false);
        } else if (*yes) {
            net::lobby().accept(p.hash);
            status(p.livery ? "Downloading " + p.from + "'s livery..." : "Downloading " + p.car.label + " from " + p.from + "...", false);
        } else {
            net::lobby().decline(p.hash);
            status("Showing " + p.from + (p.livery ? "'s car without the livery." : "'s car in stock form."), false);
        }
    }
    void modal_render(Ui& ui) override {
        const net::Lobby::Offer& p = prompts_.front();
        if (!p.wheels.empty()) render_wheel_question(ui, p.from, p.wheels);
        else if (p.livery) render_download_question(ui, {DownloadKind::Livery, p.from, name_of(p.car.label), p.car.livery_size});
        else render_download_question(ui, {DownloadKind::Car, p.from, p.car.label, p.car.package_size});
    }
    bool overlay_busy() const override { return !net::lobby().fetching().empty(); }
    void render_overlay(Ui& ui) override {
        for (const net::Lobby::Fetching& f : net::lobby().fetching())
            if (f.total) return render_download_progress(ui, f.label, f.received, f.total);
    }
    // A mod rescan replaces the database and builder. Restore our selection by key.
    void refresh_cars() {
        const std::string car = cars_.key(car_sel_);
        read_cars();
        car_sel_ = std::max(0, cars_.find(car));
        sync_lineup();
        announce();
    }
    void downloaded(const net::Lobby::Fetched& f) {
        // A wheel can fail after a rescan and rollback. Refresh references in that case too.
        if (f.why.empty() || f.wheel) {
            if (!f.livery) tuning_.clear();
            refresh_cars();
        }
        if (!f.why.empty()) return status(f.label + " - " + f.why, true);
        if (f.livery) return status("Installed " + f.label, false);
        status("Installed " + (f.wheel ? f.label : name_of(f.label)) + " (from " + f.from + ")", false);
    }

    // ---- Our car.

    struct Ours {
        net::CarChoice choice; // on its lobby tires and settings
        net::CarChoice race;   // with the player's driving assists and the digest the other machines check
        net::CarFacts facts;
        int power = 0;
        std::string livery_why; // why its livery cannot be shared
    };
    // Worked out once per change.
    const Ours& ours() const {
        std::string key = std::to_string(car_sel_) + "/" + std::to_string(paint_) + "/" + std::to_string(tires_) + "/" + settings_;
        net::CarBuilder* b = online_builder();
        if (key != ours_key_ && b && cars_.count()) {
            ours_key_ = std::move(key);
            ours_.choice = cars_.choice(car_sel_, paint_);
            ours_.livery_why = online_livery(app_, ours_.choice); // (before the digest: the paint sent is the livery's)
            if (tires_ >= 0) b->put_on_tires(ours_.choice, tires_);
            if (!settings_.empty()) b->put_on_settings(ours_.choice, settings_);
            ours_.facts = b->facts(ours_.choice), ours_.power = b->power(ours_.choice);
            ours_.race = ours_.choice;
            if (saved_assists_) b->put_on_assists(ours_.race, assists());
            ours_.race.digest = b->digest(ours_.race);
        }
        return ours_;
    }
    bool garage_selected() const { return cars_.count() && cars_[car_sel_].garage >= 0; }
    std::vector<gt3r::PaintInfo> our_paints() { return cars_.count() ? side_.paints(cars_[car_sel_]) : std::vector<gt3r::PaintInfo>{}; }
    size_t paint_at(const std::vector<gt3r::PaintInfo>& p) const { return garage_selected() ? 0 : size_t(std::clamp(paint_, 0, int(p.size()) - 1)); }
    void take_car(int i, int paint) {
        if (!cars_.has(i)) return;
        car_sel_ = i, paint_ = cars_[i].garage >= 0 ? 0 : paint;
        load_tune(app_.config());
        announce();
        remember();
    }
    // Our car on tires of `kind` (none kept when they are its own).
    void set_tires(int kind) { tires_ = kind == cars_.facts(car_sel_).tires[0] ? -1 : kind; }
    // Our car with these settings ("" : its own), none kept when they are its own.
    void set_settings(const std::string& text) {
        net::CarBuilder* b = online_builder();
        settings_.clear();
        if (text.empty() || !b) return;
        net::CarChoice c = cars_.choice(car_sel_, paint_);
        const std::optional<sim::Equipment> own = c.garage ? std::optional(c.equipment) : b->own_settings(c);
        if (own && net::settings_text(*own) == text) return;
        if (tires_ >= 0) b->put_on_tires(c, tires_);
        if (b->put_on_settings(c, text)) settings_ = text;
        else LOG_WARN("Online: settings for %s refused", c.label.c_str());
    }
    // The car's lobby tires and settings as last kept ([online_tune]: "tires=7;settings=..."): dropped when the car no longer has
    // those tires, or its parts no longer those settings.
    void load_tune(const gt3r::IniDocument& cfg) {
        tires_ = -1, settings_.clear();
        net::CarBuilder* b = online_builder();
        if (!cars_.count() || !b) return;
        const std::string v = cfg.get("online_tune", cars_.key(car_sel_)).value_or("");
        std::string settings;
        for (std::string_view part : gt3r::split(v, ';')) {
            const std::string kv(gt3r::trim(part));
            if (kv.rfind("tires=", 0) == 0) {
                net::CarChoice c = cars_.choice(car_sel_, paint_);
                if (const int t = std::atoi(kv.c_str() + 6); b->put_on_tires(c, t)) tires_ = t;
            } else if (kv.rfind("settings=", 0) == 0) {
                settings = kv.substr(9);
            }
        }
        set_settings(settings);
    }
    void store_tune(gt3r::IniDocument& cfg) const {
        if (!cars_.count()) return;
        const std::string key = cars_.key(car_sel_);
        if (tires_ < 0 && settings_.empty()) return cfg.remove("online_tune", key);
        std::string v;
        if (tires_ >= 0) v = "tires=" + std::to_string(tires_);
        if (!settings_.empty()) v += (v.empty() ? "" : ";") + std::string("settings=") + settings_;
        cfg.set("online_tune", key, v);
    }

    // The rules our cars are held to: the host's (its own as set here), a dirt or snow course's tires not its own.
    net::LobbyLimits rules_now() const {
        net::Lobby& l = net::lobby();
        net::LobbyLimits r = l.host() || !l.active() ? limits_ : l.host_member().limits;
        if (l.loose_course && l.loose_course(course_now())) r.tires = net::kAllTires;
        return r;
    }
    std::string course_now() const {
        net::Lobby& l = net::lobby();
        return l.active() && !l.host() ? l.host_member().course : course_label();
    }
    // Car `i` of the list: ours on its lobby tires and settings, any other on any tires it has that the rules allow.
    std::string car_problem(int i) const { return i == car_sel_ ? ready_problem() : cars_.problem(i, rules_now(), power_factor_, power_name_); }

    // Our record: our car, ready or not; the host's settings too.
    void announce() {
        net::Lobby& l = net::lobby();
        if (!l.active() && !l.session().active()) return;
        net::CarChoice c = ours().race;
        c.automatic = automatic_;
        if (!saved_assists_) c.asm_on = asm_on_, c.tcs_on = tcs_on_;
        menu::driving_aids(rt_.game(), c);
        const bool host = l.session().is_host(), car = cars_.count() > 0;
        const int sequence = ready_ || starting_ ? 8 : 2;
        l.change([&](net::Member& m) {
            m.sequence = sequence;
            if (car) m.choice = c;
            if (host) m.rules = rules_, m.limits = limits_, m.course = l.session().course();
        });
        online_offer_livery(l, c);
        if (const std::string why = online_unshared(c.label); !why.empty() && unshared_told_.insert(c.label).second)
            status("Can't share " + name_of(c.label) + " (" + why + "). Other players see a substitute car.", true);
        if (const std::string& why = ours().livery_why; !why.empty() && unshared_told_.insert(c.label + "#" + std::to_string(paint_)).second)
            status(why + ". Other players see the base paint.", true);
    }
    int index_of(u8 id) const {
        net::Lobby& l = net::lobby();
        for (int i = 0; i < l.count(); ++i)
            if (l.id_of(i) == id) return i;
        return -1;
    }
    std::string name_of(const std::string& label) const { return catalog_ ? catalog_->name(label) : label; }
    std::optional<u32> paint_of(const std::string& label, int paint) {
        if (!catalog_ || !catalog_->find(label)) return std::nullopt;
        const std::vector<CarCatalog::Paint>& p = catalog_->paints(label);
        if (paint >= 0 && size_t(paint) < p.size()) return rgb_of(p[size_t(paint)]);
        // (a colour another player's car wears, added for the session)
        if (const gt3r::race::CustomPaint* c = gt3r::race::custom_paints()->at(gt3r::to_lower(label), paint)) return c->rgb & 0xFFFFFFu;
        return std::nullopt;
    }

    // ---- The race.

    void race(net::OnlineRace online) {
        RaceStart start;
        start.course = online.course;
        const net::RaceCar& mine = online.cars[size_t(online.ours)];
        start.car = mine.label, start.paint = int(mine.paint), start.cars = int(online.cars.size()), start.laps = online.rules.laps;
        start.online = std::make_shared<const net::OnlineRace>(std::move(online));
        start.online_game = &rt_.game();
        start.playlist = playlist_ = playlist_from(rt_.game().bgm_playlist);
        if (audio::AppSound* sound = app_.sound()) sound->menu().stop_music(), sound->menu().stop_stream();
        try {
            app_.push(make_race_screen(app_, start));
            begin_race();
        } catch (const std::exception& e) {
            status(std::string("The race could not be started: ") + e.what(), true);
            LOG_WARN("Online: the race: %s", e.what());
        }
    }

    std::string power_text(int ps) const { return std::to_string(int(float(ps) * power_factor_ + 0.5f)) + " " + power_name_; }

    // ---- Tires.

    // A kind's name: the race's word Tire_NN.
    std::string tire_name(int kind) const {
        char key[16];
        std::snprintf(key, sizeof key, "Tire_%02d", kind);
        if (words_) {
            if (const std::string* s = words_->find("RaceDisplay", key); s && can_show(*s)) return *s;
            for (const std::string& page : words_->pages())
                if (const std::string* s = words_->find(page, key); s && can_show(*s)) return *s;
        }
        return "Tire kind " + std::to_string(kind);
    }
    // "dirt" or "snow" on a course that puts every car on those tires, else "".
    std::string loose_tires() const {
        const std::optional<sim::CourseRow> row = app_.db() ? sim::course_row(*app_.db(), course_now()) : std::nullopt;
        return row && row->kind == 2 ? "dirt" : row && row->kind == 3 ? "snow" : "";
    }
    std::string tire_rule_text() const {
        if (const std::string loose = loose_tires(); !loose.empty()) return capitalized(loose) + " tires";
        const int n = std::popcount(unsigned(rules_now().tires & net::kAllTires));
        return n == net::kTireKinds ? "All types" : std::to_string(n) + " of " + std::to_string(net::kTireKinds) + " types";
    }
    static bool tires_allowed(const std::array<int, 2>& t, u16 mask) {
        return std::all_of(t.begin(), t.end(), [&](int k) { return k < 0 || (mask >> k) & 1; });
    }

    // ---- config.ini.

    void read_config(const gt3r::IniDocument& cfg) {
        auto number = [&](const char* key, int otherwise) { return std::atoi(cfg.get("online", key).value_or(std::to_string(otherwise)).c_str()); };
        limits_.mods = number("mods", 1) != 0, limits_.garage_cars = number("garage_cars", 1) != 0, limits_.any_car = number("any_car", 1) != 0;
        limits_.stock_settings = number("stock_settings", 0) != 0;
        limits_.max_power = u16(std::clamp(number("max_power", 0), 0, 1500));
        limits_.type = u8(std::clamp(number("category", 0), 0, net::kTypeRules));
        limits_.drive = u8(std::clamp(number("drive", 0), 0, net::kDriveRules));
        limits_.aspiration = u8(std::clamp(number("aspiration", 0), 0, net::kAspirationRules));
        limits_.tires = u16(number("allowed_tires", net::kAllTires) & net::kAllTires);
        rules_.tire_wear = number("tire_wear", 0) != 0;
        rules_.boost = std::clamp(number("boost", 0), 0, 2);
        rules_.laps = laps_, rules_.ghost_ping_ms = ghost_ms_;
        automatic_ = cfg.get("online", "gearbox").value_or("at") != "mt";
        asm_on_ = number("asm", 1) != 0, tcs_on_ = number("tcs", 1) != 0;
        if (saved_assists_)
            for (size_t i = 0; i < assist_choices_.size(); ++i) {
                const auto value = cfg.get("online", kAssistKeys[i]);
                if (value == "car") assist_choices_[i] = net::Assist::Car;
                else if (value == "0") assist_choices_[i] = net::Assist::Off;
                else if (value == "1") assist_choices_[i] = net::Assist::On;
            }
        car_sel_ = std::max(0, cars_.find(cfg.get("online", "car").value_or("")));
        paint_ = std::clamp(number("paint", 0), 0, 127);
        car_pages_.set_allowed_only(cfg.get("online", "car_page_filter").value_or("allowed") != "all");
        load_tune(cfg);
        // ([online] tire, for the car chosen then: read while it has nothing in [online_tune])
        if (const int t = number("tire", -1); t >= 0 && tires_ < 0 && settings_.empty() && cars_.count() && !garage_selected() && !cfg.get("online_tune", cars_.key(car_sel_)))
            if (const std::vector<int>& has = cars_.tires(car_sel_); std::find(has.begin(), has.end(), t) != has.end()) set_tires(t);
        // The CPU cars (the host's): none at first.
        for (OpponentGrid* g : {&cpu_grid_, &cpu_view_}) {
            g->set_min(0);
            g->set_texts("CPU cars", "Players start", "The players");
            g->set_skill_names({net::cpu_skill_name(0), net::cpu_skill_name(1), net::cpu_skill_name(2)}, net::kDefaultCpuSkill);
        }
        cpu_view_.set_read_only(true);
        cpu_grid_.read(cfg, "online_cpu");
        sync_lineup();
    }
    // The lineup's cars found on the list, the places not chosen yet filled.
    void sync_lineup() {
        if (!cars_.count()) return;
        for (int k = 0; k < OpponentGrid::kMaxCars; ++k) cpu_grid_.set_place(k, cpu_grid_.car(k));
        const int count = cpu_grid_.count();
        int fallback = 0;
        while (fallback + 1 < cars_.count() && !cpu_car_ok(fallback)) ++fallback;
        cpu_grid_.fill(first_lineup_, fallback, 0);
        cpu_grid_.set_count(count);
    }
    void remember_side(gt3r::IniDocument& cfg) override {
        auto flag = [&](const char* key, bool on) { cfg.set("online", key, on ? "1" : "0"); };
        flag("mods", limits_.mods), flag("garage_cars", limits_.garage_cars), flag("any_car", limits_.any_car), flag("stock_settings", limits_.stock_settings);
        cfg.set("online", "max_power", std::to_string(limits_.max_power));
        cfg.set("online", "category", std::to_string(limits_.type));
        cfg.set("online", "drive", std::to_string(limits_.drive));
        cfg.set("online", "aspiration", std::to_string(limits_.aspiration));
        cfg.set("online", "allowed_tires", std::to_string(limits_.tires));
        flag("tire_wear", rules_.tire_wear);
        cfg.set("online", "boost", std::to_string(rules_.boost));
        cfg.set("online", "gearbox", automatic_ ? "at" : "mt");
        if (saved_assists_) {
            for (size_t i = 0; i < assist_choices_.size(); ++i) {
                if (!assist_choices_[i]) cfg.remove("online", kAssistKeys[i]);
                else if (*assist_choices_[i] == net::Assist::Car) cfg.set("online", kAssistKeys[i], "car");
                else flag(kAssistKeys[i], *assist_choices_[i] == net::Assist::On);
            }
        } else flag("asm", asm_on_), flag("tcs", tcs_on_);
        if (cars_.count()) cfg.set("online", "car", cars_.key(car_sel_)), cfg.set("online", "paint", std::to_string(paint_));
        cfg.set("online", "car_page_filter", car_pages_.allowed_only() ? "allowed" : "all");
        cfg.remove("online", "tire"); // ([online_tune] has it)
        store_tune(cfg);
        cpu_grid_.write(cfg, "online_cpu");
    }

    App& app_;
    menu::Runtime& rt_;
    bool available_ = false;
    gt3r::UiRect unavailable_back_{};
    std::shared_ptr<CarCatalog> catalog_;
    LobbyCars cars_;
    LobbySide side_;
    LobbyTuning tuning_;
    CarPages car_pages_;
    CoursePicker course_pages_;
    std::optional<menu::TextTable> words_;
    // The host's rules, as set here.
    net::RaceRules rules_;
    net::LobbyLimits limits_;
    // Our car: its place in cars_, its paint, the lobby's tires (a kind; -1: its own) and settings ("" : its own).
    int car_sel_ = 0, paint_ = 0, tires_ = -1;
    std::string settings_;
    bool automatic_ = true, asm_on_ = true, tcs_on_ = true;
    std::optional<net::SpecIIAssists> saved_assists_;
    std::array<std::optional<net::Assist>, 3> assist_choices_{};
    int assists_sel_ = 0;
    mutable Ours ours_;
    mutable std::string ours_key_;
    std::set<std::string> unshared_told_;
    // The CPU cars: the host's (as set here, [online_cpu]), everyone else's view of them, the one whose car page is open.
    OpponentGrid cpu_grid_, cpu_view_;
    int picking_cpu_ = -1;
    std::array<net::CpuDriver, net::kCpuSkills> drivers_{};
    std::vector<std::string> first_lineup_;
    std::map<std::string, u64> cpu_digests_;
    struct RosterStats {
        u64 digest = 0;
        std::string text;
    };
    std::array<RosterStats, net::kMaxLobbyPlayers> roster_stats_{};
    std::deque<net::Lobby::Offer> prompts_; // other players' mod cars to ask about
    std::optional<std::pair<net::LobbyLimits, std::string>> rules_seen_;
    int players_seen_ = 0;
    std::shared_ptr<audio::RacePlaylist> playlist_; // the last race's music
    bool ready_ = false, starting_ = false, code_written_ = false;
    float power_factor_ = 1;
    std::string power_name_ = "PS";
    int rules_sel_ = 0, tires_sel_ = 0, tune_sel_ = 0, tune_top_ = 0, tires_return_ = Page::Rules;
};

} // namespace

std::unique_ptr<Screen> make_online_lobby_screen(App& app, menu::Runtime& rt) { return std::make_unique<OnlineLobbyScreen>(app, rt); }

} // namespace gt4r
