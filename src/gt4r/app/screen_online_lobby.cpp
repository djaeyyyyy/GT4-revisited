// The online lobby (online.h): the shared engine's lobby (app/online_lobby.h) with Gran Turismo 4's side on our lobby records
// (net/lobby.h, docs/specs/net.md "The lobby"). The courses are every course of the disc's lists that has a course file; the
// cars the disc's (the app's car picker) and the saved game's garage, an arcade car on the tires its player chooses; the
// rules the host's: laps, ghost cars, tire wear, boost, which cars may race (a power limit, garage cars, every car or each
// player's favorites) and the tire kinds allowed.
//
// A machine's readiness is its record's sequence (8: ready, with its car); the host's Start is its own record at 8 and the
// course wanted (Lobby::want_race): the race loads once every player is ready and every car races on every machine.

#include "gt4r/app/car_picker.h"
#include "gt4r/app/online.h"
#include "gt4r/app/race_common.h"

#include "app/online_lobby.h"
#include "app/text_keyboard.h"
#include "base/config.h"
#include "base/log.h"
#include "gt4r/audio/app_sound.h"
#include "gt4r/menu/game.h"
#include "gt4r/menu/game_network.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/menu/save_editor.h"
#include "gt4r/menu/text_table.h"
#include "gt4r/net/identity.h"
#include "gt4r/app/presence.h"
#include "gt4r/net/presence_text.h"
#include "net/socket.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace gt4r {

namespace {

namespace rv = gt3r::net;

bool loopback_only() {
    const char* e = std::getenv("GT4R_NET_LOOPBACK");
    return e && *e && *e != '0';
}

class OnlineLobbyScreen : public Screen, public gt3r::OnlineLobby {
public:
    OnlineLobbyScreen(App& app, menu::Runtime& rt) : app_(app), rt_(rt) {
        available_ = online_setup(app);
        net::Lobby& l = net::lobby();
        l.observe = [this](const rv::Event& e) { session_event(e); };
        const menu::GameState::Unit u = rt.game().power_unit();
        power_factor_ = u.factor, power_name_ = u.name ? u.name : "PS";
        online_power_unit(rt.game());
        read_disc(app);
        load_lobby_config("tsukuba");
        gt3r::IniDocument& cfg = app.config();
        auto number = [&](const char* key, int otherwise) { return std::atoi(cfg.get("online", key).value_or(std::to_string(otherwise)).c_str()); };
        limits_.max_power = u16(std::clamp(number("max_power", 0), 0, 1500));
        limits_.garage_cars = number("garage_cars", 1) != 0, limits_.any_car = number("any_car", 1) != 0;
        limits_.tires = u16(number("allowed_tires", net::kAllTires) & net::kAllTires);
        rules_.tire_wear = number("tire_wear", 0) != 0;
        rules_.boost = std::clamp(number("boost", 0), 0, 2);
        choice_.label = cfg.get("online", "car").value_or(cars_ && !cars_->cars().empty() ? cars_->cars().front().label : std::string());
        choice_.paint = u8(std::clamp(number("paint", 0), 0, 127));
        choice_.automatic = cfg.get("online", "gearbox").value_or("at") != "mt";
        choice_.asm_on = number("asm", 1) != 0, choice_.tcs_on = number("tcs", 1) != 0;
        choice_.tire = std::clamp(number("tire", -1), -1, net::kTireKinds - 1);
        menu::driving_aids(rt.game(), choice_);
        if (cars_ && !cars_->find(choice_.label) && !cars_->cars().empty()) choice_.label = cars_->cars().front().label, choice_.paint = 0, choice_.tire = -1;
        search_.search(loopback_only());
        if (!available_) status("This disc has no online races", true);
    }

    ~OnlineLobbyScreen() override {
        net::Lobby& l = net::lobby();
        l.observe = {};
        l.end();
    }

    void update(App& app, double) override {
        if (!available_) {
            if (app.menu().pressed(PadButton::Triangle) || app.menu().pressed(PadButton::Circle) || app.menu().pressed(PadButton::Cross))
                app.pop();
            return;
        }
        if (playlist_) playlist_to(*playlist_, rt_.game().bgm_playlist); // (the last race's songs: the next one goes on from them)
        search_.poll();
        lobby_update(app.menu());
    }
    void render(App&, Ui& ui) override { lobby_render(ui); }
    void on_event(App& app, const SDL_Event& e) override { lobby_event(app.menu(), e); }
    bool presence(App&, net::PresenceText& t) override {
        const rv::Session& s = net::lobby().session();
        t.details = "Online battle";
        t.state = page() == kPageStart || !s.joined() ? "Finding a lobby" : s.is_host() ? "Hosting" : "Waiting for the race";
        if (page() != kPageStart && s.joined()) t.party_size = int(s.players().size()), t.party_max = net::kMaxLobbyPlayers;
        return true;
    }
    gt3r::TouchLayout touch_layout() const override { return keyboard_open() ? gt3r::TouchLayout::None : gt3r::TouchLayout::Menu; }
    // Joining from Discord (app/presence.h).
    std::optional<std::string> take_discord_join() override { return discord_status().take_join(); }

private:
    struct Page {
        enum : int { Courses = kFirstSidePage, CarRules, Tires };
    };
    // Our rows of the lobby page.
    enum Row { kWear, kBoost, kCarRules, kAllowedTires, kCar, kColor, kTires, kGearbox, kAsm, kTcs };
    // The car rules' page.
    enum RulesRow { kRPower, kRGarage, kRAnyCar, kRBack, kRRows };
    // The allowed tires' page: a row per kind, then these.
    enum TiresRow { kTAll = net::kTireKinds, kTBack, kTRows };
    // Garage cars on the Change car row: their place in garage_, or -1 for the disc car.
    static constexpr int kDiscCar = -1;

    // ---- The disc and the saved game.

    void read_disc(App& app) {
        try {
            cars_ = CarCatalog::of(app);
        } catch (const std::exception& e) {
            LOG_WARN("Online: the cars: %s", e.what());
        }
        garage_ = menu::garage_choices(rt_);
        // The tires' names: the race's words in the game's language (rtext/race<language>.rt2, as the race display's).
        if (gt3r::Vfs* vfs = app.vfs())
            for (const std::string& region : {app.disc()->info().language, std::string("US"), std::string("GB"), std::string("JP")})
                if (const std::optional<Bytes> t = vfs->read("rtext/race" + region + ".rt2"); t && menu::TextTable::is_table(*t)) {
                    words_.emplace(menu::TextTable::parse(*t));
                    break;
                }
        favorites_ = rt_.game().favorite_cars;
        // Every course of the disc's lists that has a course file (Quick race's Arcade list), whatever the saved game has open.
        std::vector<gt3r::LobbyCourse> courses;
        std::set<std::string> seen;
        try {
            gt3r::Vfs* vfs = app.vfs();
            menu::SaveEditor editor([vfs](const std::string& path) { return vfs->read(path); }, menus_config(app, "boot"));
            editor.start(menu::GameState{});
            for (const menu::SaveEditor::Course& c : editor.courses())
                if (seen.insert(c.label).second && vfs->exists("crs/" + c.label))
                    courses.push_back({c.label, can_show(c.name) && !c.name.empty() ? c.name : c.label});
        } catch (const std::exception& e) {
            LOG_WARN("Online: the courses: %s", e.what());
        }
        set_courses(std::move(courses));
    }

    // ---- The lobby's side (app/online_lobby.h).

    gt3r::IniDocument& config() override { return app_.config(); }
    void save_config() override { app_.save_config(); }
    SDL_Window* window() const override { return SDL_GetRenderWindow(app_.renderer()); }
    bool game_keyboard() const override { return !Ui::prompts_keyboard() || app_.touch_ui(); }
    void leave_screen() override { app_.pop(); }
    std::string start_hint() const override { return "Race other copies over the local network or the internet"; }
    u16 default_port() const override { return net::kLanPort; }
    std::string default_server() const override { return online_server(app_.config()); }
    std::string suggested_server() const override { return kOfferedServer; }
    std::string default_name() const override { return net::online_name(std::nullopt); }
    void clean_name(std::string& name) const override { name = net::online_name(name); }
    std::string join_address(const std::string& address) const override {
        return address.find(':') == std::string::npos ? address + ":" + std::to_string(port_) : address;
    }
    // The lobbies found on the local network, after the relay server.
    std::vector<gt3r::LobbyRow> start_rows() override {
        found_.clear();
        const std::string disc = app_.disc() ? net::online_disc(app_.disc()->info()).value_or(rv::OnlineDisc{}).id : std::string();
        for (const net::FoundLobby& f : search_.found())
            if (f.disc == disc && found_.size() < 3) found_.push_back(f);
        std::vector<gt3r::LobbyRow> rows;
        for (size_t i = 0; i < found_.size(); ++i)
            rows.push_back(gt3r::lobby_row_of(int(i), "Join " + found_[i].name + "'s lobby",
                                              std::to_string(found_[i].players) + " of " + std::to_string(found_[i].limit) +
                                                  (found_[i].open ? "" : ", racing"),
                                              true, false));
        return rows;
    }
    void start_row_action(int id, int h) override {
        if (h || id < 0 || size_t(id) >= found_.size()) return;
        address_ = found_[size_t(id)].address;
        join();
    }
    // The host's session on the first free of four ports.
    bool open_host(u16 port, std::string* error) override {
        for (int i = 0; i < 4; ++i)
            if (net::lobby().session().host(u16(port + i), name_, "", 0, error)) return true;
        return false;
    }
    void session_opened(bool host) override {
        net::Lobby& l = net::lobby();
        l.begin(name_);
        ready_ = starting_ = false;
        if (host) settings_changed();
        l.enter_sync();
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
        // The local network's lobbies are found while the host's is open.
        net::Lobby& l = net::lobby();
        const bool answers = l.host() && !l.session().via_server();
        if (answers && !discovery_.open()) discovery_.host(loopback_only());
        if (!answers && discovery_.open()) discovery_.close();
        if (answers) {
            net::Discovery::Answer a;
            a.port = l.session().port(), a.name = l.name(0);
            a.disc = net::online_disc(app_.disc()->info()).value_or(rv::OnlineDisc{}).id;
            a.players = l.count(), a.limit = net::kMaxLobbyPlayers, a.open = l.session().in_lobby();
            discovery_.poll(a);
        }
        // The host's tire rule changed: our car onto tires it allows, when it has some.
        if (l.active() && l.heard(0)) {
            const u16 mask = l.host_member().limits.tires;
            if (mask != tires_rule_seen_) {
                tires_rule_seen_ = mask;
                if (onto_allowed_tires()) announce();
            }
        }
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

    void open_course_page() override {
        course_top_ = std::max(0, course_sel_ - 8);
        course_pick_ = course_sel_;
        open_page(Page::Courses);
    }
    void settings_changed() override {
        rules_.laps = laps_, rules_.ghost_ping_ms = ghost_ms_;
        announce();
    }
    std::string shown_course() const override { return net::lobby().host_member().course; }
    int shown_laps() const override { return net::lobby().host_member().rules.laps; }
    u16 shown_ghost_ms() const override {
        return u16(net::lobby().host() ? ghost_ms_ : net::lobby().host_member().rules.ghost_ping_ms);
    }

    Layout lobby_layout() const override { return {{}, {kWear, kBoost, kCarRules, kAllowedTires}, {kCar, kColor, kTires, kGearbox, kAsm, kTcs}}; }

    gt3r::LobbyRow lobby_row(int id) override {
        net::Lobby& l = net::lobby();
        const bool host = l.host();
        const net::RaceRules& rules = host ? rules_ : l.host_member().rules;
        static const char* const kBoostNames[] = {"None", "Weak", "Strong"};
        gt3r::LobbyRow r;
        switch (id) {
        case kWear: r = gt3r::lobby_row_of(kWear, "Tire wear", rules.tire_wear ? "On" : "Off", host, host); break;
        case kBoost:
            r = gt3r::lobby_row_of(kBoost, "Boost", kBoostNames[std::clamp(rules.boost, 0, 2)], host, host);
            break;
        case kCarRules:
            r = gt3r::lobby_row_of(kCarRules, "Car rules", limits_text(host ? limits_ : l.host_member().limits), true, false,
                                   host ? "{Cross}: edit car rules" : "{Cross}: view car rules");
            r.opens = true;
            break;
        case kAllowedTires:
            r = gt3r::lobby_row_of(kAllowedTires, "Allowed tires", tire_rule_text(host ? limits_.tires : l.host_member().limits.tires), true, false,
                                   host ? "{Cross}: choose the tires allowed" : "{Cross}: view the tires allowed");
            r.opens = true;
            break;
        case kCar: {
            const std::string problem = ready_problem();
            r = gt3r::lobby_row_of(kCar, "Change car", car_text(), !ready_, !ready_,
                                   !problem.empty()              ? problem
                                   : ready_                      ? "Unready to change your car"
                                   : usable_garage().empty() ? "{Cross}: choose a car"
                                                             : "{Cross}: choose a car   {Left/Right}: your garage's cars");
            r.hint_color = problem.empty() ? colors::kDim : colors::kBad;
            break;
        }
        case kColor: {
            const std::vector<CarCatalog::Paint>* paints = paints_of(choice_.label);
            const std::string name = paints && choice_.paint < paints->size() ? (*paints)[choice_.paint].name : std::string();
            if (choice_.garage) r = gt3r::lobby_row_of(kColor, "Color", name.empty() ? "The garage car's" : name, false, false);
            else
                r = gt3r::lobby_row_of(kColor, "Color",
                                       (name.empty() ? "" : name + "  ") + std::to_string(choice_.paint + 1) + " of " +
                                           std::to_string(paints ? paints->size() : 1),
                                       !ready_, !ready_);
            r.indent = 26;
            break;
        }
        case kTires: {
            const std::array<int, 2> t = our_tires();
            std::string value = t[0] >= 0 ? tire_name(t[0]) : "-";
            if (t[1] >= 0 && t[1] != t[0]) value += " / " + tire_name(t[1]) + " (rear)";
            const bool allowed = tires_allowed(t, l.host_member().limits.tires);
            const bool open = !ready_ && !choice_.garage;
            r = gt3r::lobby_row_of(kTires, "Tires", value, open, open,
                                   choice_.garage ? "A garage car races on the tires it has"
                                   : !allowed     ? "The host does not allow these tires"
                                   : ready_       ? "Unready to change your tires"
                                                  : "{Left/Right}: the tires the host allows for your car");
            r.hint_color = allowed ? colors::kDim : colors::kBad;
            break;
        }
        case kGearbox: r = gt3r::lobby_row_of(kGearbox, "Transmission", choice_.automatic ? "Automatic" : "Manual", true, true); break;
        case kAsm: r = gt3r::lobby_row_of(kAsm, "Stability (ASM)", choice_.asm_on ? "On" : "Off", true, true); break;
        case kTcs: r = gt3r::lobby_row_of(kTcs, "Traction (TCS)", choice_.tcs_on ? "On" : "Off", true, true); break;
        default: break;
        }
        return r;
    }

    void row_action(int id, int h, bool cross) override {
        net::Lobby& l = net::lobby();
        const bool host = l.host();
        switch (id) {
        case kWear:
            if (!host || (!h && !cross)) return;
            rules_.tire_wear = !rules_.tire_wear;
            settings_changed();
            break;
        case kBoost:
            if (!host || !h) return;
            rules_.boost = std::clamp(rules_.boost + (h > 0 ? 1 : -1), 0, 2);
            settings_changed();
            break;
        case kCarRules:
            if (!cross) return;
            rules_sel_ = 0;
            open_page(Page::CarRules);
            break;
        case kAllowedTires:
            if (!cross) return;
            tires_sel_ = 0;
            open_page(Page::Tires);
            break;
        case kCar: {
            if (ready_) return;
            if (cross) return open_car_picker();
            if (!h) return;
            // Left / Right: the disc car, then the garage's cars.
            const std::vector<int> garage = usable_garage();
            if (garage.empty()) return;
            const int n = int(garage.size()) + 1;
            int at = 0;
            for (int k = 0; k < int(garage.size()); ++k)
                if (garage_at_ == garage[size_t(k)]) at = k + 1;
            at = (at + (h > 0 ? 1 : -1) + n) % n;
            take_garage(at == 0 ? kDiscCar : garage[size_t(at - 1)]);
            announce();
            break;
        }
        case kColor: {
            if (ready_ || choice_.garage || !h) return;
            const std::vector<CarCatalog::Paint>* paints = paints_of(choice_.label);
            const int n = paints ? std::max(1, int(paints->size())) : 1;
            choice_.paint = u8((choice_.paint + (h > 0 ? 1 : -1) + n) % n);
            disc_paint_ = choice_.paint;
            announce();
            break;
        }
        case kTires: {
            if (ready_ || choice_.garage || !h) return;
            const std::vector<int> ok = allowed_tire_choices(l.host_member().limits.tires);
            if (ok.empty()) return status("The host allows none of this car's tires", true);
            const int now = our_tires()[0];
            int k = int(std::find(ok.begin(), ok.end(), now) - ok.begin());
            k = k >= int(ok.size()) ? (h > 0 ? 0 : int(ok.size()) - 1) : (k + (h > 0 ? 1 : -1) + int(ok.size())) % int(ok.size());
            choice_.tire = ok[size_t(k)];
            announce();
            remember();
            break;
        }
        case kGearbox:
            if (!h && !cross) return;
            choice_.automatic = !choice_.automatic;
            announce();
            break;
        case kAsm:
        case kTcs:
            if (!h && !cross) return;
            (id == kAsm ? choice_.asm_on : choice_.tcs_on) ^= true;
            announce();
            break;
        default: break;
        }
    }

    void draw_row_extra(Ui& ui, int id, float y, float value_x, bool arrows) override {
        if (id != kColor) return;
        if (const std::vector<CarCatalog::Paint>* paints = paints_of(choice_.label); paints && choice_.paint < paints->size()) {
            const std::array<u8, 3>& c = (*paints)[choice_.paint].rgb;
            gt3r::draw_paint_chip(ui, value_x + (arrows ? 12 : 0), y - 1, 18, 9, u32(c[0]) | u32(c[1]) << 8 | u32(c[2]) << 16, false);
        }
    }
    std::string car_warning() override { return net::lobby().session().joined() ? ready_problem() : ""; }
    std::string car_card_name() const override { return car_text(); }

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
        out.text = (m.choice->garage ? "Garage: " : "") + (cars_ ? cars_->name(m.choice->label) : m.choice->label);
        if (const std::vector<CarCatalog::Paint>* paints = paints_of(m.choice->label); paints && m.choice->paint < paints->size()) {
            const std::array<u8, 3>& c = (*paints)[m.choice->paint].rgb;
            out.rgb = u32(c[0]) | u32(c[1]) << 8 | u32(c[2]) << 16;
        }
        out.blocked = !l.car_problem(i).empty();
        return out;
    }

    // Readiness: our record's sequence.
    bool my_ready() const override { return ready_ && !net::lobby().host(); }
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
        if (l.count() < 2) return false;
        for (int i = 1; i < l.count(); ++i)
            if (const rv::Player* p = l.session().player(l.id_of(i)); !p || !player_ready(*p)) return false;
        return true;
    }
    void start() override {
        starting_ = true;
        announce();
        net::lobby().want_race(course_label());
        status("Starting the race...", false);
    }
    std::string start_problem() override {
        net::Lobby& l = net::lobby();
        for (int i = 0; i < l.count(); ++i)
            if (const std::string why = l.car_problem(i); !why.empty())
                return (i == l.my_index() ? std::string("Your car") : l.name(i) + "'s car") + ": " + why;
        return {};
    }
    std::string ready_problem() const override {
        net::Lobby& l = net::lobby();
        if (choice_.label.empty()) return "no car chosen";
        if (!l.host_member().limits.any_car && !choice_.garage &&
            std::find(favorites_.begin(), favorites_.end(), choice_.label) == favorites_.end())
            return "the host allows each player's favorites alone";
        return l.check_car ? l.check_car(with_digest(), l.host_member().limits) : std::string();
    }
    std::string remote_problem() const override {
        net::Lobby& l = net::lobby();
        for (int i = 0; i < l.count(); ++i)
            if (i != l.my_index())
                if (const std::string why = l.car_problem(i); !why.empty()) return l.name(i) + "'s car: " + why;
        return {};
    }

    // ---- Our pages: the courses, the car rules.

    void side_page_update(MenuInput& m) override {
        if (page() == Page::Courses) update_courses(m);
        else if (page() == Page::Tires) update_tires(m);
        else update_rules(m);
    }
    void side_page_render(Ui& ui) override {
        if (page() == Page::Courses) render_courses(ui);
        else if (page() == Page::Tires) render_tires(ui);
        else render_rules(ui);
    }

    static constexpr int kCourseRows = 16;
    static constexpr float kListY = 46, kListH = 15;

    void update_courses(MenuInput& m) {
        const int n = int(courses_.size());
        if (n == 0) return back_to_lobby();
        bool back = false;
        float scroll = float(course_top_) * kListH;
        const float before = scroll;
        row_pointer(course_pick_, [&](int row, int, bool cross) {
            if (row < 0) {
                back = true;
                return false;
            }
            if (cross) choose_course(row);
            return page() == Page::Courses;
        }, n, &back, &scroll, nullptr, 3 * kListH);
        if (page() != Page::Courses) return;
        if (scroll != before) course_top_ = std::clamp(int(scroll / kListH + 0.5f), 0, std::max(0, n - kCourseRows));
        if (back || m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) return back_to_lobby();
        int step = m.vertical();
        if (m.pressed(PadButton::L1)) step = -10;
        if (m.pressed(PadButton::R1)) step = 10;
        if (step) course_pick_ = std::clamp(course_pick_ + step, 0, n - 1);
        if (course_pick_ < course_top_) course_top_ = course_pick_;
        if (course_pick_ >= course_top_ + kCourseRows) course_top_ = course_pick_ - kCourseRows + 1;
        if (m.pressed(PadButton::Cross)) choose_course(course_pick_);
    }
    void choose_course(int i) {
        course_sel_ = i;
        settings_changed();
        remember();
        back_to_lobby();
    }
    void render_courses(Ui& ui) {
        ui.fill(0, 20, Ui::kWidth, Ui::kHeight - 36, colors::kBackground);
        themed_header(ui, "COURSE", std::to_string(courses_.size()) + " courses", kBlue);
        const int n = int(courses_.size());
        for (int i = course_top_; i < n && i < course_top_ + kCourseRows; ++i)
            draw_row(ui, i, kListY + float(i - course_top_) * kListH, i == course_pick_, courses_[size_t(i)].name,
                     i == course_sel_ ? "Chosen" : "", true, false, 400, 620, 0, {}, colors::kDim, 20, {&kBlue});
        if (n > kCourseRows)
            ui.text_right(Ui::kWidth - 24, kListY + float(kCourseRows) * kListH + 8,
                          std::to_string(course_top_ + 1) + "-" + std::to_string(std::min(n, course_top_ + kCourseRows)) + " of " +
                              std::to_string(n),
                          colors::kDim);
        gt3r::footer_actions(ui, "{Up/Down}: choose   {L1}/{R1}: by ten   {Cross}: race here", {{"{Triangle}: back to the lobby", 0}}, hits_,
                             kHitFooter, pointer_);
    }

    void update_rules(MenuInput& m) {
        bool back = false;
        row_pointer(rules_sel_, [&](int row, int h, bool cross) {
            if (row < 0) row = kRBack, cross = true;
            rules_action(row, h, cross);
            return page() == Page::CarRules;
        }, kRRows, &back);
        if (page() != Page::CarRules) return;
        rules_sel_ = (rules_sel_ + m.vertical() + kRRows) % kRRows;
        if (back || m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) return rules_action(kRBack, 0, true);
        const int h = m.horizontal();
        const bool cross = m.pressed(PadButton::Cross);
        if (h || cross) rules_action(rules_sel_, h, cross);
    }
    void rules_action(int row, int h, bool cross) {
        if (row == kRBack) {
            if (cross) back_to_lobby(kCarRules);
            return;
        }
        if (!net::lobby().host() || (!h && !cross)) return;
        switch (row) {
        case kRPower: limits_.max_power = u16(std::clamp(int(limits_.max_power) + 25 * (h ? h : 1), 0, 1500)); break;
        case kRGarage: limits_.garage_cars = !limits_.garage_cars; break;
        case kRAnyCar: limits_.any_car = !limits_.any_car; break;
        default: return;
        }
        settings_changed();
        remember();
    }
    void render_rules(Ui& ui) {
        net::Lobby& l = net::lobby();
        const bool host = l.host();
        const net::LobbyLimits& r = host ? limits_ : l.host_member().limits;
        ui.fill(0, 20, Ui::kWidth, Ui::kHeight - 36, colors::kBackground);
        themed_header(ui, "CAR RULES", host ? "Which cars may race in your lobby" : "The host sets them", kRed);
        ui.text(24, 30, host ? "Every car must meet these rules before its player can ready up."
                             : "Your car must meet these rules before you can ready up.",
                colors::kDim);
        const std::string values[kRRows] = {r.max_power ? "Up to " + power_text(r.max_power) : std::string("No limit"),
                                            r.garage_cars ? "Allowed, with their parts and settings" : "Not allowed",
                                            r.any_car ? "Every car" : "Each player's favorites", ""};
        const char* labels[kRRows] = {"Power limit", "Garage cars", "Cars", "Back to the lobby"};
        static const char* const kHelp[kRRows] = {"The car's power as it races, its parts and settings counted.",
                                                  "Gran Turismo mode's cars from your saved game.",
                                                  "Each player's favorites alone, or every car of the disc.", ""};
        for (int i = 0; i < kRRows; ++i)
            draw_row(ui, i, 52 + float(i) * 18 + (i == kRBack ? 6 : 0), i == rules_sel_, labels[i], values[i], host || i == kRBack,
                     host && i != kRBack, 160, 620);
        if (kHelp[rules_sel_][0]) ui.text(36, 52 + float(kRRows) * 18 + 14, kHelp[rules_sel_], colors::kDim);
        const std::string why = ready_problem();
        ui.text(36, 52 + float(kRRows) * 18 + 32, Ui::clip(car_text() + (why.empty() ? std::string(" is allowed") : ": " + why), 580),
                why.empty() ? colors::kGood : colors::kBad);
        gt3r::footer_actions(ui, host ? "{Up/Down}: choose   {Left/Right}: change" : "{Up/Down}: choose",
                             {{"{Triangle}: back to the lobby", 0}}, hits_, kHitFooter, pointer_);
    }

    void update_tires(MenuInput& m) {
        bool back = false;
        row_pointer(tires_sel_, [&](int row, int h, bool cross) {
            if (row < 0) row = kTBack, cross = true;
            tires_action(row, h, cross);
            return page() == Page::Tires;
        }, kTRows, &back);
        if (page() != Page::Tires) return;
        tires_sel_ = (tires_sel_ + m.vertical() + kTRows) % kTRows;
        if (back || m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) return tires_action(kTBack, 0, true);
        const int h = m.horizontal();
        const bool cross = m.pressed(PadButton::Cross);
        if (h || cross) tires_action(tires_sel_, h, cross);
    }
    void tires_action(int row, int h, bool cross) {
        if (row == kTBack) {
            if (cross) back_to_lobby(kAllowedTires);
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
        settings_changed();
        remember();
    }
    void render_tires(Ui& ui) {
        net::Lobby& l = net::lobby();
        const bool host = l.host();
        const u16 mask = host ? limits_.tires : l.host_member().limits.tires;
        ui.fill(0, 20, Ui::kWidth, Ui::kHeight - 36, colors::kBackground);
        themed_header(ui, "ALLOWED TIRES", host ? "Which tires players may race on" : "The host sets them", kRed);
        ui.text(24, 30, "Both axles' tires must be allowed. Dirt and snow courses put every car on dirt or snow tires.", colors::kDim);
        const std::array<int, 2> mine = our_tires();
        const std::vector<int> choices = tire_choices();
        for (int i = 0; i < kTRows; ++i) {
            const float y = 46 + float(i) * 16 + (i >= kTAll ? 6 : 0);
            std::string label, value, hint;
            if (i < net::kTireKinds) {
                label = tire_name(i), value = (mask >> i) & 1 ? "Allowed" : "Not allowed";
                if (i == mine[0] || i == mine[1]) hint = "On your car";
                else if (!choice_.label.empty() && std::find(choices.begin(), choices.end(), i) == choices.end()) hint = "Not for your car";
            } else {
                label = i == kTAll ? "Allow all tires" : "Back to the lobby";
            }
            draw_row(ui, i, y, i == tires_sel_, label, value, host || i == kTBack, host && i < net::kTireKinds, 250, 620, 0, hint);
        }
        gt3r::footer_actions(ui, host ? "{Up/Down}: choose   {Left/Right} or {Cross}: allow or not" : "{Up/Down}: choose",
                             {{"{Triangle}: back to the lobby", 0}}, hits_, kHitFooter, pointer_);
    }

    void remember_side(gt3r::IniDocument& cfg) override {
        cfg.set("online", "max_power", std::to_string(limits_.max_power));
        cfg.set("online", "garage_cars", limits_.garage_cars ? "1" : "0");
        cfg.set("online", "any_car", limits_.any_car ? "1" : "0");
        cfg.set("online", "allowed_tires", std::to_string(limits_.tires));
        cfg.set("online", "tire_wear", rules_.tire_wear ? "1" : "0");
        cfg.set("online", "boost", std::to_string(rules_.boost));
        if (!choice_.garage) cfg.set("online", "car", choice_.label), cfg.set("online", "paint", std::to_string(choice_.paint));
        if (!choice_.garage) cfg.set("online", "tire", std::to_string(choice_.tire));
        cfg.set("online", "gearbox", choice_.automatic ? "at" : "mt");
        cfg.set("online", "asm", choice_.asm_on ? "1" : "0");
        cfg.set("online", "tcs", choice_.tcs_on ? "1" : "0");
    }

    // ---- Our car.

    std::string car_text() const {
        if (choice_.label.empty()) return "";
        return (choice_.garage ? "Garage: " : "") + (cars_ ? cars_->name(choice_.label) : choice_.label);
    }
    const std::vector<CarCatalog::Paint>* paints_of(const std::string& label) {
        if (!cars_ || label.empty() || !cars_->find(label)) return nullptr;
        return &cars_->paints(label);
    }
    // The garage's cars the host lets race (their places in garage_).
    std::vector<int> usable_garage() const {
        std::vector<int> out;
        if (!net::lobby().host_member().limits.garage_cars) return out;
        for (size_t k = 0; k < garage_.size(); ++k) out.push_back(int(k));
        return out;
    }
    // A garage car (its place in garage_), or the disc car last chosen.
    void take_garage(int at) {
        const bool automatic = choice_.automatic, asm_on = choice_.asm_on, tcs_on = choice_.tcs_on;
        if (at == kDiscCar) {
            choice_.garage = false, choice_.equipment = {}, choice_.condition = {};
            choice_.label = disc_label_.empty() ? choice_.label : disc_label_, choice_.paint = disc_paint_, choice_.tire = disc_tire_;
        } else {
            if (!choice_.garage) disc_label_ = choice_.label, disc_paint_ = choice_.paint, disc_tire_ = choice_.tire;
            choice_ = garage_[size_t(at)].choice;
        }
        garage_at_ = at;
        choice_.automatic = automatic, choice_.asm_on = asm_on, choice_.tcs_on = tcs_on;
        menu::driving_aids(rt_.game(), choice_);
    }
    void open_car_picker() {
        if (!cars_) return;
        CarPickerOptions o;
        o.title = "ONLINE BATTLE: YOUR CAR";
        o.now = {choice_.garage ? disc_label_ : choice_.label, choice_.garage ? disc_paint_ : choice_.paint};
        if (!net::lobby().host_member().limits.any_car) {
            std::set<std::string> favorites(favorites_.begin(), favorites_.end());
            o.allowed = [favorites](const CarCatalog::Car& c) { return favorites.count(c.label) > 0; };
        }
        o.keep_open = [](App&) {
            net::Lobby& l = net::lobby();
            l.poll();
            return !l.closed() && (!l.active() || l.session().in_lobby());
        };
        app_.push(make_car_picker(app_, cars_, o, [this](const PickedCar& c) {
            take_garage(kDiscCar);
            const bool same = choice_.label == c.label;
            choice_.label = c.label, choice_.paint = u8(std::clamp(c.paint, 0, 127));
            if (!same) {
                const std::vector<int> ok = tire_choices();
                if (std::find(ok.begin(), ok.end(), choice_.tire) == ok.end()) choice_.tire = -1;
                onto_allowed_tires();
            }
            disc_label_ = choice_.label, disc_paint_ = choice_.paint, disc_tire_ = choice_.tire;
            announce();
            remember();
        }));
    }
    net::CarChoice with_digest() const {
        net::CarChoice c = choice_;
        if (net::lobby().digest_car) c.digest = net::lobby().digest_car(c);
        return c;
    }
    // Our record: our car, ready or not; the host's settings too.
    void announce() {
        net::Lobby& l = net::lobby();
        if (!l.active() && !l.session().active()) return;
        const net::CarChoice c = with_digest();
        const bool host = l.session().is_host();
        const int sequence = ready_ || starting_ ? 8 : 2;
        l.change([&](net::Member& m) {
            m.choice = c, m.sequence = sequence;
            if (host) m.rules = rules_, m.limits = limits_, m.course = course_label();
        });
    }
    int index_of(u8 id) const {
        net::Lobby& l = net::lobby();
        for (int i = 0; i < l.count(); ++i)
            if (l.id_of(i) == id) return i;
        return -1;
    }

    // ---- The race.

    void race(net::OnlineRace online) {
        RaceStart start;
        start.course = online.course;
        const net::RaceCar& mine = online.cars[size_t(online.ours)];
        start.car = mine.label, start.paint = int(mine.paint), start.cars = int(online.cars.size()), start.laps = online.rules.laps;
        start.online = std::make_shared<const net::OnlineRace>(std::move(online));
        start.options = rt_.game().options;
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
    std::string limits_text(const net::LobbyLimits& l) const {
        std::string t = l.any_car ? "Any car" : "Favorites only";
        if (l.max_power) t += ", up to " + power_text(l.max_power);
        if (!l.garage_cars) t += ", no garage cars";
        return t;
    }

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
    std::string tire_rule_text(u16 mask) const {
        int n = 0, one = -1;
        for (int k = 0; k < net::kTireKinds; ++k)
            if ((mask >> k) & 1) ++n, one = k;
        if (n == net::kTireKinds) return "All tires";
        if (n == 0) return "None";
        if (n == 1) return tire_name(one) + " only";
        return std::to_string(n) + " of " + std::to_string(net::kTireKinds) + " kinds";
    }
    static bool tires_allowed(const std::array<int, 2>& t, u16 mask) {
        for (int k : t)
            if (k >= 0 && !((mask >> k) & 1)) return false;
        return true;
    }
    // Our car's tires and the kinds it can have (net::CarBuilder's), built again when the car changes.
    std::string tire_key() const {
        std::string k = choice_.label + '/' + std::to_string(choice_.tire) + (choice_.garage ? "/g" : "/d");
        if (choice_.garage) k.append(reinterpret_cast<const char*>(choice_.equipment.bytes.data()), choice_.equipment.bytes.size());
        return k;
    }
    std::array<int, 2> our_tires() const {
        const net::Lobby& l = net::lobby();
        if (choice_.label.empty() || !l.tires_of) return {-1, -1};
        if (const std::string k = tire_key(); k != tires_key_) tires_key_ = k, tires_ = l.tires_of(choice_);
        return tires_;
    }
    std::vector<int> tire_choices() const {
        const net::Lobby& l = net::lobby();
        if (choice_.label.empty() || !l.tire_choices) return {};
        if (const std::string k = choice_.label + (choice_.garage ? tire_key() : std::string()); k != choices_key_)
            choices_key_ = k, choices_ = l.tire_choices(choice_);
        return choices_;
    }
    // An arcade car, not ready, whose tires the host does not allow: onto the allowed kind nearest its own (the softer of
    // two as near; false: unchanged).
    bool onto_allowed_tires() {
        if (ready_ || choice_.garage || choice_.label.empty()) return false;
        const u16 mask = net::lobby().host_member().limits.tires;
        const std::array<int, 2> now = our_tires();
        if (tires_allowed(now, mask)) return false;
        const std::vector<int> ok = allowed_tire_choices(mask);
        if (ok.empty()) return false;
        int best = ok.front();
        for (int k : ok)
            if (std::abs(k - now[0]) <= std::abs(best - now[0])) best = k;
        choice_.tire = best;
        return true;
    }
    std::vector<int> allowed_tire_choices(u16 mask) const {
        std::vector<int> out;
        for (int k : tire_choices())
            if ((mask >> k) & 1) out.push_back(k);
        return out;
    }

    App& app_;
    menu::Runtime& rt_;
    bool available_ = false;
    std::shared_ptr<CarCatalog> cars_;
    std::vector<menu::GarageChoice> garage_;
    std::vector<std::string> favorites_;
    net::Discovery search_, discovery_;
    std::vector<net::FoundLobby> found_;
    net::RaceRules rules_;
    net::LobbyLimits limits_;
    net::CarChoice choice_;
    std::string disc_label_; // the disc car last chosen, while a garage car is
    u8 disc_paint_ = 0;
    int disc_tire_ = -1;
    u16 tires_rule_seen_ = net::kAllTires;
    std::optional<menu::TextTable> words_;
    mutable std::string tires_key_, choices_key_;
    mutable std::array<int, 2> tires_{-1, -1};
    mutable std::vector<int> choices_;
    int garage_at_ = kDiscCar;
    std::shared_ptr<audio::RacePlaylist> playlist_; // the last race's music
    bool ready_ = false, starting_ = false, code_written_ = false;
    float power_factor_ = 1;
    std::string power_name_ = "PS";
    int course_top_ = 0, course_pick_ = 0, rules_sel_ = 0, tires_sel_ = 0;
};

} // namespace

std::unique_ptr<Screen> make_online_lobby_screen(App& app, menu::Runtime& rt) { return std::make_unique<OnlineLobbyScreen>(app, rt); }

} // namespace gt4r
