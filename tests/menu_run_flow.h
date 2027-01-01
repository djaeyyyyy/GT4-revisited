#pragma once

// The game's own menus run from a disc as a player goes through them (tests of the menus
// running): power on, the title, a new game, Gran Turismo mode with a car.

#include "test_framework.h"
#include "title_page.h"

#include "gt4r/menu/race_natives.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/menu/stand_ins.h"

#include <algorithm>
#include <functional>
#include <string>

using namespace gt4r;

namespace {

// The menus' configuration for reading the disc's projects without running them (menu::SaveEditor), as the app's menus_config.
inline menu::RuntimeConfig editor_config(Disc& d) {
    menu::RuntimeConfig c;
    c.list = [&d](const std::string& folder) {
        std::vector<std::string> out;
        const std::string f = !folder.empty() && folder.back() == '/' ? folder : folder + "/";
        for (const gt3r::Volume::Entry& e : d.volume().entries()) {
            if (e.path.compare(0, f.size(), f) != 0) continue;
            const size_t slash = e.path.find('/', f.size());
            std::string name = e.path.substr(f.size(), slash == std::string::npos ? slash : slash + 1 - f.size());
            if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(std::move(name));
        }
        return out;
    };
    c.program = [&d] { return d.read_program(); };
    c.region = d.info().region, c.product = d.info().product; // (as the app's menus: the program's region names the tests)
    if (const std::vector<std::string> languages = menu::project_languages(c.list, "boot"); !languages.empty()) {
        c.language = languages[0];
        if (std::find(languages.begin(), languages.end(), d.info().language) != languages.end()) c.language = d.info().language;
    }
    return c;
}

// From power on with a game standing in for a saved one (card.has_game_data set): the game loaded, its opening skipped, the title.
inline void saved_game_to_title(menu::Runtime& rt) {
    rt.boot();
    rt.start_project(rt.first_project());
    rt.settle();
    if (rt.current_page() && rt.current_page()->name == "MovieRoot") rt.key(menu::Key::Start), rt.settle();
    CHECK(rt.finished() && rt.advance());
    rt.settle();
}
// From the title: Gran Turismo mode's map.
inline void title_to_gt_mode(menu::Runtime& rt) {
    CHECK(test::title_item(rt, "GTmode"));
    rt.key(menu::Key::Accept), rt.settle();
    CHECK(rt.finished() && rt.wanted_project() == "gtmode" && rt.advance());
    rt.settle();
}

struct Flow {
    Disc& disc;
    std::unique_ptr<menu::Runtime> rt;

    // `console_card`: with a console's memory card and its dialogs (the original's pages); else saves of their own (menu/no_card.h).
    // `region`: another region's lists than the disc's own (empty: the disc's). `files`: what the menus read (a file layer with
    // mods); empty: the disc's files. `overlays`: host for GT Auto services.
    explicit Flow(Disc& d, const std::string& language = "US", const std::string& data_dir = {}, bool console_card = true, const std::string& new_card = {},
                  const std::string& region = {}, menu::FileReader files = {}, std::shared_ptr<const campaign::Resolved> career = {},
                  gt4r::mods::Host* overlays = nullptr)
        : disc(d) {
        menu::Runtime::Config config;
        config.overlays = overlays;
        config.language = language;
        config.campaign = std::move(career);
        config.data_dir = data_dir;
        config.console_card = console_card, config.new_card = new_card;
        config.list = test::lister(d);
        config.program = [&d] { return d.read_program(); };
        // The disc's region and product (the program's zone: its lists of cars, EU_carlist on the European disc), and its own
        // language where the one asked for is not on it (the European disc's GB, the Japanese disc's JP for "US"), as the app's
        // (Prologue's tests keep the region they were written with, but for the Traditional Chinese release's).
        if (d.info().game == Game::GT4 || d.info().region == "tw") config.region = d.info().region, config.product = d.info().product;
        if (!region.empty()) config.region = region;
        if (const std::vector<std::string> langs = menu::project_languages(config.list, "boot"); !langs.empty() && std::find(langs.begin(), langs.end(), config.language) == langs.end())
            config.language = std::find(langs.begin(), langs.end(), d.info().language) != langs.end() ? d.info().language : langs[0];
        if (!files) files = test::reader(d);
        rt = std::make_unique<menu::Runtime>(std::move(files), config);
    }
    void press(std::initializer_list<menu::Key> keys) {
        for (menu::Key k : keys) {
            rt->key(k);
            rt->settle();
        }
    }
    // Frames run without a key: what slides or fades in comes to its place (settle waits for the scripts, not for that).
    void frames(int n) {
        for (int i = 0; i < n; ++i) rt->update();
    }
    std::string page() const { return rt->current_page() ? rt->current_page()->name : std::string(); }
    std::string focus() const { return rt->focused() ? rt->focused()->name : std::string(); }
    bool clean() const {
        for (const std::string& line : rt->log())
            if (line.find("script error") != std::string::npos) {
                std::printf("  %s\n", line.c_str());
                return false;
            }
        return true;
    }
    // The language page answered with the language it focuses: true once the next question is there.
    bool answer_language() {
        press({menu::Key::Accept});
        for (int i = 0; i < 600 && page() != "ConfirmDialog"; ++i) {
            if (rt->finished()) rt->advance();
            rt->update();
        }
        rt->settle();
        return page() == "ConfirmDialog";
    }
    // From power on to the title page, with a memory card that has no saved game: the game
    // offers to make one (no), says what cannot be saved (continue), plays its opening movie
    // (start skips it) and ends the boot project asking for arcade.
    // `answer_language`: the European disc's language page, first on it, answered with the language it focuses (else false there);
    // Spec II's is always answered.
    bool boot_to_title(bool answer_language = false) {
        rt->boot();
        rt->start_project(rt->first_project());
        rt->settle();
        if ((answer_language || test::spec_ii(disc)) && page() == "LanguageRoot") this->answer_language();
        if (test::online_test(disc)) return online_test_to_title();
        if (page() != "ConfirmDialog") return false;
        press({menu::Key::Left, menu::Key::Accept}); // "create game data?": no
        press({menu::Key::Right, menu::Key::Accept}); // "you cannot play GT mode": continue
        if (page() != "MovieRoot") return false;
        press({menu::Key::Start});
        if (!rt->finished() || rt->wanted_project() != "arcade") return false;
        if (!rt->advance()) return false;
        rt->settle();
        return page() == "TopRoot";
    }
    // The online public test's way to the title: a game has to be made first (its boot asks at once, and No only asks again): the
    // name typed, its explanations, the opening skipped, the title (its focus taken from Online to Arcade, where retail's starts). `typed_at_boot`: the name.
    std::string typed_at_boot;
    bool online_test_to_title() {
        if (page() == "ConfirmDialog") press({menu::Key::Accept});
        if (page() == "ConfirmDialog") press({menu::Key::Accept}); // (Spec II says first what the name is for)
        if (page() != "EntryRoot") return false;
        if (test::spec_ii(disc)) { // (its keys are in another order)
            for (const char* key : {"key_1_8", "key_1_7"}) {
                if (!focus_on(key)) return false;
                press({menu::Key::Accept});
            }
        } else press({menu::Key::Left, menu::Key::Accept, menu::Key::Left, menu::Key::Accept});
        typed_at_boot = rt->current_page()->child("Keyboard")->child("input")->data.text("value");
        if (!focus_on("key_enter")) return false;
        for (int i = 0; i < 40 && page() != "MovieRoot" && !rt->finished(); ++i) press({menu::Key::Accept});
        if (page() == "MovieRoot") press({menu::Key::Start});
        if (!rt->finished() || rt->wanted_project() != "arcade" || !rt->advance()) return false;
        rt->settle();
        return page() == "TopRoot" && focus_on("Arcade");
    }
    // From the title: GT mode, "make the game's data", a name of two letters, yes to every
    // question until the title is back; then GT mode's map. The name typed, "" when it failed.
    std::string new_game() {
        if (test::online_test(disc)) { // (its game was made on the way to the title)
            if (!test::title_item(*rt, "GTmode")) return {};
            press({menu::Key::Accept});
            if (!rt->finished() || rt->wanted_project() != "gtmode" || !rt->advance()) return {};
            rt->settle();
            past_messages();
            return page() == "TopRoot" ? typed_at_boot : std::string();
        }
        press({menu::Key::Down});
        if (focus() != "GTmode") return {};
        press({menu::Key::Accept, menu::Key::Accept});
        if (!rt->finished() || !rt->advance()) return {};
        rt->settle();
        press({menu::Key::Left, menu::Key::Accept, menu::Key::Left, menu::Key::Accept});
        const std::string typed = rt->current_page()->child("Keyboard")->child("input")->data.text("value");
        press({menu::Key::Right, menu::Key::Right});
        for (int i = 0; i < 6 && focus() != "key_enter"; ++i) press({menu::Key::Right});
        press({menu::Key::Accept});
        for (int i = 0; i < 24 && !rt->finished(); ++i) press({menu::Key::Accept});
        if (!rt->finished() || !rt->advance()) return {};
        rt->settle();
        if (!test::title_item(*rt, "GTmode")) return {};
        press({menu::Key::Accept});
        if (!rt->finished() || rt->wanted_project() != "gtmode" || !rt->advance()) return {};
        rt->settle();
        return page() == "TopRoot" ? typed : std::string();
    }
    // On a used car lot: down to the first car whose price when new is at most `most`, as the Sunday Cup of Spec II asks (its
    // own regulation: 30,000 credits). On other discs the first car is fine.
    bool used_car_for_the_sunday_cup(s32 most = 30000) {
        if (!test::spec_ii(disc)) return true;
        script::Vm& vm = rt->vm();
        for (int i = 0; i < 40 && rt->focused(); ++i, press({menu::Key::Down})) {
            const script::Value label[1] = {vm.attribute(vm.attribute(script::Value::of(script::Kind::Object, rt->focused()->self()), "gcar"), "car_code")};
            if (vm.call(vm.attribute(vm.attribute(vm.lookup("menu"), "MCarData"), "GetPrice"), label).i <= most) return true;
        }
        return false;
    }
    // GT mode's map with a game standing in for a saved one: credits, a car bought at Alfa
    // Romeo's and driven. True on the map.
    bool gt_mode_with_a_car(s64 credits = 500000) {
        rt->game().card.has_game_data = true, rt->game().username = "Player", rt->game().money = credits;
        rt->boot();
        rt->start_project(rt->first_project());
        rt->settle();
        if (page() == "MovieRoot") press({menu::Key::Start}); // the opening after a game is loaded
        if (!rt->finished() || !rt->advance()) return false;
        rt->settle();
        // (Gran Turismo mode below Arcade; the online public test's page starts on Online, above Arcade)
        if (!test::title_item(*rt, "GTmode")) return false;
        press({menu::Key::Accept});
        if (!rt->finished() || !rt->advance()) return false;
        rt->settle();
        past_messages();
        // Italy's dealers, Alfa Romeo's new cars (named: the European and Japanese pages keep the focus elsewhere), the first car
        // and color bought and driven.
        map_focus("DealerItaly");
        press({menu::Key::Accept});
        if (page() != "NationRoot" || !focus_on("alfaromeo")) return false;
        press({menu::Key::Accept});
        if (page() != "DealerRoot" || !focus_on("New")) return false;
        press({menu::Key::Accept, menu::Key::Accept, menu::Key::Accept, menu::Key::Accept, menu::Key::Right, menu::Key::Accept, menu::Key::Accept, menu::Key::Accept});
        for (int i = 0; i < 6 && page() != "TopRoot"; ++i) press({menu::Key::Cancel});
        return page() == "TopRoot" && rt->game().garage_count() == 1 && rt->game().riding_car == 0;
    }
    // `key` pressed with every license passed (each record a license test's gold for that one press).
    void press_licensed(menu::Key key) {
        const auto before = rt->game().race_units;
        for (u32& unit : rt->game().race_units) unit = (unit & ~0xFFu) | 0x91u;
        press({key});
        rt->game().race_units = before;
    }
    // Spec II's Sunday Cup takes cars of less than 30,000 credits (its textdata/raw/CustomRegulations/): the Ka '01 got and driven
    // there in place of the car driven.
    void drive_a_cheap_car() {
        if (!test::spec_ii(disc)) return;
        script::Vm& vm = rt->vm();
        const script::Value garage = vm.attribute(vm.lookup("main::game"), "garage");
        const script::Value add[2] = {script::Value::string("ka_01"), script::Value::integer(0)};
        const script::Value ride[1] = {vm.call(vm.attribute(garage, "addNewCar"), add)};
        CHECK(vm.call(vm.attribute(garage, "changeRidingCar"), ride).as_string() == "OK");
    }
    // The messages Spec II shows over a page the first time it is there, answered.
    void past_messages() {
        for (int i = 0; i < 8 && test::spec_ii(disc) && page() == "ConfirmDialog"; ++i) press({menu::Key::Accept});
    }
    // From power on, without a card to ask about, to name entry. PAL and Spec II ask for a language first.
    void boot_to_name_entry() {
        rt->boot();
        rt->start_project(rt->first_project());
        to_name_entry();
    }
    // The same from a page on the way.
    void to_name_entry() {
        rt->settle();
        if (page() == "LanguageRoot") {
            press({menu::Key::Accept});
            if (rt->finished()) rt->advance(); // The European disc leaves the language project here.
        }
        for (int i = 0; i < 600 && page() != "EntryRoot" && !(test::spec_ii(disc) && page() == "ConfirmDialog"); ++i) {
            if (rt->finished() && (!test::spec_ii(disc) || !rt->advance())) break;
            rt->update();
        }
        rt->settle();
        past_messages();
    }
    // "P" typed on the name entry, the focus on Enter.
    bool type_p() {
        if (test::spec_ii(disc)) { // (its keys are in another order)
            if (!focus_on("key_0_9")) return false;
            press({menu::Key::Accept});
            focus_on("key_enter");
        } else press({menu::Key::Up, menu::Key::Left, menu::Key::Accept, menu::Key::Right, menu::Key::Down});
        return focus() == "key_enter";
    }
    // A widget of the page shown by its name (depth first).
    std::shared_ptr<menu::LiveWidget> widget(const std::string& name) const {
        std::function<std::shared_ptr<menu::LiveWidget>(const std::shared_ptr<menu::LiveWidget>&)> find = [&](const std::shared_ptr<menu::LiveWidget>& w) {
            if (w->name == name) return w;
            for (const auto& c : w->children)
                if (auto f = find(c)) return f;
            return std::shared_ptr<menu::LiveWidget>();
        };
        return rt->current_page() ? find(rt->current_page()->self()) : nullptr;
    }
    // The same, focused.
    bool focus_on(const std::string& name) {
        const auto w = widget(name);
        if (w) rt->set_focus(*rt->current_page(), w);
        rt->settle();
        return w != nullptr;
    }
    // Arcade's car page: Right until the car `label` is the one shown.
    bool arcade_car(const std::string& label) {
        const auto there = [&] { return rt->vm().lookup("ArcadeProject::CarRoot::current_car").to_string() == label; };
        for (int i = 0; i < 80 && !there(); ++i) press({menu::Key::Right});
        return there();
    }
    std::string text_of(const std::string& name) {
        std::function<std::string(const menu::LiveWidget&)> find = [&](const menu::LiveWidget& w) -> std::string {
            if (w.name == name && w.is("TextFace")) return w.data.text("text");
            for (const auto& c : w.children)
                if (std::string t = find(*c); !t.empty()) return t;
            return {};
        };
        return rt->current_page() ? find(*rt->current_page()) : std::string();
    }
    // The map's place by its name, focused.
    void map_focus(const std::string& place) {
        rt->set_focus(*rt->current_page(), rt->current_page()->child("ScrollWindow")->child("clip")->child("space")->child(place));
    }
};

// The stand-ins a flow reached that are not on the known list (menu/stand_ins.h).
inline int unknown_stand_ins(Flow& f, const std::string& where) {
    int n = 0;
    for (const auto& [what, uses] : f.rt->vm().stub_uses)
        if (!menu::known_stand_in(what)) ++n, std::printf("  %s: stand-in %s (%u)\n", where.c_str(), what.c_str(), uses);
    return n;
}

// The race sequence's part around a race the menus asked for, as the program's sequence
// routines run it (docs/formats/race_flow.md): the race's menus (the sequence's quick project)
// before the run, the run itself stood in for by a made-up result, the menus after it with what
// the result routines wrote, until the scripts leave; then the menus they named.
struct Sequence {
    Flow& f;
    menu::RaceRequest request;
    std::string project;

    Sequence(Flow& flow, const menu::RaceRequest& r) : f(flow), request(r), project(menu::quick_project(r.sequence)) {}
    menu::QuickWork& work() { return menu::quick_work(f.rt->game()); }
    // The work before a race (the event's fill, 0x114250): the grid's rows, the race and course,
    // the player may drive, no prize, nothing run yet.
    void fill(int cars = 6) {
        menu::QuickWork& w = work();
        w.rows.assign(size_t(cars), menu::QuickRow{});
        for (menu::QuickRow& row : w.rows) row.car = request.car, row.paint = request.paint;
        w.set("numberOfEntries", cars);
        w.set("playerGridNumber", cars - 1);
        w.race_label = request.race, w.course_label = request.course, w.player_car = request.car;
        w.set("IsASpec", 1), w.set("prize", 0), w.set("canReplay", 0), w.set("IsSessionFinished", 0);
        w.set("Laps", std::max(1, request.laps));
    }
    // The race's menus run to their end: the command chosen ("" when they did not end).
    std::string menus(std::initializer_list<menu::Key> keys = {}) {
        f.rt->game().during_quick_menu = true;
        f.rt->start_project(project);
        f.rt->settle();
        f.press(keys);
        return f.rt->finished() ? work().take_command() : std::string();
    }
    // A made-up race: the player in `place` of six (or not finished), the others in order.
    menu::RaceResult result(int place, bool finished = true) const {
        menu::RaceResult r;
        r.race = request.race, r.course = request.course, r.finished = finished, r.place = place;
        r.time_ms = 120'000 + u32(place) * 1'500, r.distance_m = 6'000, r.garage_slot = request.garage_slot, r.score = 20;
        int other = 1;
        for (int i = 0; i < 6; ++i) {
            menu::RaceResult::Finisher c;
            c.entry = (finished && i == place) ? 0 : other++;
            if (!finished && i == 5) c.entry = 0;
            c.car = request.car, c.paint = request.paint, c.time_ms = 120'000 + u32(i) * 1'500;
            c.finished = finished || c.entry != 0;
            if (!c.finished) c.time_ms = menu::kNoTime;
            r.order.push_back(c);
        }
        return r;
    }
    // After a run: the result written, the session finished.
    s64 ran(const menu::RaceResult& r) {
        const s64 prize = f.rt->race_finished(r);
        work().set("IsSessionFinished", 1), work().set("canReplay", 1);
        return prize;
    }
    // The sequence is over: the menus go on at the project the scripts named (race_flow.md).
    bool leave() {
        menu::GameState& g = f.rt->game();
        g.during_quick_menu = false;
        g.next_sequence.clear();
        g.last_sequence = request.sequence;
        if (g.next_menu_project.empty()) g.next_menu_project = g.major_menu_project;
        if (!f.rt->advance()) return false;
        f.rt->settle();
        return true;
    }
};

using test::gt4_disc;

} // namespace
