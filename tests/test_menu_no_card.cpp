// The game without a memory card to be missing (menu/no_card.h): the boot, a new game, several of them, saving by itself, what is
// told when the folder cannot be written; both games.

#include "menu_run_flow.h"

#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/no_card.h"
#include "gt4r/save/card_image.h"
#include "gt4r/save/save_library.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using script::Value;

namespace {

fs::path fresh(const char* name) {
    const fs::path dir = fs::temp_directory_path() / name;
    std::error_code ec;
    fs::permissions(dir, fs::perms::owner_all, ec);
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

struct NoCard : Flow {
    NoCard(Disc& d, const fs::path& dir, const std::string& new_card = {})
        : Flow(d, d.info().game == Game::Prologue ? "JP" : "US", dir.string(), false, new_card) {}
    std::vector<std::string> dialogs; // the dialogs seen
    void see() {
        if (page() == "ConfirmDialog") {
            const auto text = rt->current_page()->child("Dialog")->child("Message")->child("message");
            dialogs.push_back(text->data.text("text"));
        }
    }
    // Keys pressed as press does, each one's page looked at for a dialog.
    void press_seen(std::initializer_list<menu::Key> keys) {
        for (menu::Key k : keys) press({k}), see();
    }
    // From power on to the title page: no question on the way.
    bool title() {
        rt->boot();
        rt->start_project(rt->first_project());
        for (int i = 0; i < 600 && page() != "MovieRoot"; ++i) {
            if (test::spec_ii(disc) && page() == "LanguageRoot" && rt->idle()) press({menu::Key::Accept}); // (asked at every start)
            if (rt->finished() && (rt->wanted_project() != "boot" || !rt->advance())) break;
            rt->update(), see();
        }
        rt->settle();
        if (page() != "MovieRoot" && !rt->finished()) std::printf("  at page %s, wants %s\n", page().c_str(), rt->wanted_project().c_str());
        if (page() == "MovieRoot") press({menu::Key::Start});
        // (Spec II goes on in Gran Turismo mode when the game was left there.)
        const bool to_map = test::spec_ii(disc) && rt->wanted_project() == "gtmode";
        if (!rt->finished() || (rt->wanted_project() != "arcade" && !to_map) || !rt->advance()) return false;
        rt->settle();
        if (page() != "TopRoot" || !dialogs.empty()) std::printf("  at page %s, %zu dialogs: %s\n", page().c_str(), dialogs.size(), dialogs.empty() ? "" : dialogs[0].c_str());
        return page() == "TopRoot" && dialogs.empty();
    }
    // A first boot (no game yet): no card question, the game's name entry at once; a name entered, the game made, the title.
    bool first_boot() {
        boot_to_name_entry();
        see();
        return dialogs.empty() && enter_name() && rt->game().valid_game_data;
    }
    // The same, then Gran Turismo mode's map.
    bool first_boot_to_gt_mode() { return first_boot() && to_gt_mode(); }
    // From the title: Gran Turismo mode's map.
    bool to_gt_mode() {
        for (int i = 0; i < 6 && focus() != "GTmode"; ++i) press({menu::Key::Down});
        press({menu::Key::Accept});
        if (!rt->finished() || rt->wanted_project() != "gtmode" || !rt->advance()) return false;
        rt->settle();
        past_messages();
        return page() == "TopRoot";
    }
    // A name of one letter entered, to the title again.
    bool enter_name() {
        if (page() != "EntryRoot") return false;
        if (!type_p()) return false;
        rt->key(menu::Key::Accept);
        rt->settle();
        see(); // "The name entered is": the game's own question
        press({menu::Key::Accept});
        for (int i = 0; i < 40 && !rt->finished() && page() != "MovieRoot"; ++i) rt->settle(), see();
        if (page() == "MovieRoot") press({menu::Key::Start});
        if (!rt->finished() || !rt->advance()) return false;
        rt->settle();
        return page() == "TopRoot";
    }
};

} // namespace

TEST(menu_card_text_templates) {
    CHECK(menu::matches_template("A 12KB b", "A %dKB b") && menu::matches_template("A 12KB b 3", "A %dKB b %d") && menu::matches_template("same", "same"));
    CHECK(!menu::matches_template("A 12KB c", "A %dKB b") && !menu::matches_template("same!", "same") && !menu::matches_template("B 12KB b", "A %dKB b"));
    CHECK(menu::matches_template("x at y in z", "x at %s in z") && !menu::matches_template("x at y", "x at %s in z"));
}

TEST(menu_save_notices_by_language) {
    using menu::SaveNotice;
    for (const SaveNotice what : {SaveNotice::NoGame, SaveNotice::NoOtherGame, SaveNotice::SaveFailed, SaveNotice::LoadFailed}) {
        const std::string english = menu::save_notice(what, "US", "/saves");
        const bool folder = what == SaveNotice::SaveFailed || what == SaveNotice::LoadFailed;
        CHECK(english == menu::save_notice(what, "GB", "/saves") && english == menu::save_notice(what, "JP", "/saves"));
        for (const char* language : {"US", "ES", "FR", "DE", "IT"}) {
            const std::string t = menu::save_notice(what, language, "/saves");
            CHECK(!t.empty() && t.find("{}") == std::string::npos && (t.find("\n/saves") != std::string::npos) == folder);
            CHECK(std::string(language) == "US" || t != english);
        }
    }
}

TEST(disc_menu_no_card_new_game) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const fs::path dir = fresh("gt4r-test-nocard");
    {
        NoCard f(*disc, dir);
        f.boot_to_name_entry(), f.see();
        // A first boot: no card question, the game's name entry.
        CHECK(f.page() == "EntryRoot" && f.dialogs.empty());
        // No way back from it, as in the original: Cancel deletes a letter, an empty name is told, No at the question stays.
        f.press({menu::Key::Cancel, menu::Key::Cancel});
        CHECK(f.page() == "EntryRoot" && !f.rt->finished());
        if (test::spec_ii(*disc)) f.focus_on("key_enter"); // (its keys are in another order)
        else for (int i = 0; i < 8 && f.focus() != "key_enter"; ++i) f.press({menu::Key::Right});
        CHECK(f.focus() == "key_enter");
        if (f.focus() == "key_enter") {
            f.rt->key(menu::Key::Accept);
            f.rt->settle(), f.see();
            CHECK(f.dialogs.size() == 1); // "No letters"
            f.press({menu::Key::Accept});
            CHECK(f.page() == "EntryRoot");
        }
        f.dialogs.clear();
        const bool named = f.enter_name();
        for (const std::string& d : f.dialogs) std::printf("  shown: %s\n", d.c_str());
        if (!named)
            for (const auto& line : f.rt->log()) std::printf("  %s\n", line.c_str());
        // The name's question, then the game's own introduction; the title with the game made.
        std::printf("  named %d, project %s, page %s, \"%s\"\n", named, f.rt->project()->name().c_str(), f.page().c_str(), f.rt->game().username.c_str());
        CHECK(named && f.rt->project()->name() == "arcade" && f.rt->game().username == "P");
        CHECK(fs::exists(dir / "memorycard" / (disc->info().product + "GAMEDATA") / (disc->info().product + "GAMEDATA")) && f.rt->game().valid_game_data);
        // Gran Turismo mode: its map at once, no name asked again.
        CHECK(f.to_gt_mode() && f.rt->project()->name() == "gtmode");
        CHECK(f.clean());
    }
    {
        // The next launch: the game loaded, no name entry.
        NoCard f(*disc, dir);
        CHECK(f.title() && f.rt->game().valid_game_data && f.rt->game().username == "P");
    }
    fs::remove_all(dir);
}

// The European disc asks for the language when there is no game; a game saved brings its language back at the next launch,
// which then asks for none (the boot loads the game first): the menus in the game's language.
TEST(disc_menu_no_card_europe_language_kept) {
    Disc* disc = nullptr;
    for (const std::unique_ptr<Disc>& d : test::discs())
        if (d->info().serial == "SCES_517.19") disc = d.get();
    if (!disc) SKIP("needs Gran Turismo 4 (Europe), SCES-51719 (GT4R_DISC)");
    const fs::path dir = fresh("gt4r-test-nocard-europe");
    {
        NoCard f(*disc, dir);
        f.rt->boot();
        f.rt->start_project(f.rt->first_project());
        f.rt->settle();
        CHECK(f.page() == "LanguageRoot");
        f.press({menu::Key::Down, menu::Key::Down, menu::Key::Down, menu::Key::Down, menu::Key::Accept}); // Español
        for (int i = 0; i < 600 && f.page() != "EntryRoot"; ++i) {
            if (f.rt->finished()) f.rt->advance();
            f.rt->update();
        }
        f.rt->settle();
        CHECK(f.rt->language() == "ES" && f.enter_name() && f.rt->game().valid_game_data);
        CHECK(f.rt->project() && f.rt->project()->language() == "ES");
    }
    {
        NoCard f(*disc, dir);
        CHECK(f.title() && f.rt->game().valid_game_data && f.rt->game().option_text("language") == "ES");
        CHECK(f.rt->language() == "ES" && f.rt->project() && f.rt->project()->language() == "ES");
    }
    fs::remove_all(dir);
}

// What Arcade writes into the game data (a favorite car, a single race's best A-spec points, an option) is in the game made at
// the first boot, saved by itself, and there at the next launch.
TEST(disc_menu_no_card_arcade_kept) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const fs::path dir = fresh("gt4r-test-nocard7");
    auto call = [](NoCard& f, const Value& o, const char* m, std::vector<Value> a) {
        return f.rt->vm().call(f.rt->vm().attribute(o, m), std::span<const Value>(a.data(), a.size()));
    };
    auto record = [&](NoCard& f, const char* what) { return f.rt->vm().attribute(f.rt->vm().lookup("game"), what); };
    {
        NoCard f(*disc, dir);
        CHECK(f.first_boot());
        // append answers whether the car was added: the first is, the same again is not.
        CHECK(call(f, record(f, "favorite_car"), "append", {Value::string("nsx_r_02")}).i == 1);
        CHECK(call(f, record(f, "favorite_car"), "append", {Value::string("nsx_r_02")}).i == 0);
        f.rt->game().options["race_display_map"] = s32(0);
        f.rt->game().race_session.sequence = "single_race";
        menu::RaceResult r;
        r.kind = menu::RaceResult::Kind::Course, r.course_kind = 7, r.course = "tsukuba", r.finished = true, r.place = 0, r.score = 42, r.time_ms = 60000;
        for (int e = 0; e < 6; ++e) {
            menu::RaceResult::Finisher c;
            c.entry = e, c.car = "nsx_r_02", c.time_ms = u32(60000 + e);
            r.order.push_back(c);
        }
        f.rt->race_finished(r);
        f.rt->game().race_session = {};
        menu::autosave(*f.rt); // (as at the next page)
        CHECK(f.clean());
    }
    NoCard f(*disc, dir);
    CHECK(f.title() && f.rt->game().valid_game_data);
    CHECK(call(f, record(f, "favorite_car"), "has", {Value::string("nsx_r_02")}).truthy());
    const Value unit = call(f, record(f, "course_record"), "getUnit", {Value::string("tsukuba")});
    CHECK(unit.p && f.rt->vm().attribute(unit, "best_score").i == 42);
    CHECK(f.rt->game().option_int("race_display_map", 1) == 0);
    fs::remove_all(dir);
}

// With a game: loaded at the boot, Gran Turismo mode at once; saved by itself when it has changed and is left; a second game
// beside it; the other loaded; the title's Save Game is the saved games' page.
TEST(disc_menu_no_card_games) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const fs::path dir = fresh("gt4r-test-nocard2");
    {
        NoCard f(*disc, dir);
        CHECK(f.first_boot() && f.rt->game().username == "P");
    }
    save::SaveLibrary lib(dir.string(), disc->info().product);
    const std::string first = lib.current();
    save::Codes codes;
    {
        NoCard f(*disc, dir);
        CHECK(f.title() && f.rt->game().valid_game_data && f.rt->game().username == "P");
        codes = menu::natives_of(*f.rt)->codes();
        // The title's Save Game.
        for (int i = 0; i < 6 && f.focus() != "Save"; ++i) f.press_seen({menu::Key::Down});
        CHECK(f.focus() == "Save");
        f.press_seen({menu::Key::Accept});
        CHECK(f.rt->take_saves_asked() && !f.rt->take_saves_asked() && f.page() == "TopRoot");
        for (int i = 0; i < 6 && f.focus() != "GTmode"; ++i) f.press_seen({menu::Key::Up});
        f.press_seen({menu::Key::Accept});
        CHECK(f.rt->finished() && f.rt->wanted_project() == "gtmode" && f.rt->advance());
        f.rt->settle();
        CHECK(f.page() == "TopRoot" && f.dialogs.empty());
        // A change, then the next page: not saved (the scripts save where the program does); left: saved, with no question.
        const u64 mark = lib.change_mark(first);
        f.rt->game().money = 123456;
        f.press({menu::Key::Accept});
        f.rt->settle(), f.see();
        CHECK(lib.change_mark(first) == mark);
        menu::autosave(*f.rt);
        f.rt->settle(), f.see();
        CHECK(lib.change_mark(first) != mark && f.dialogs.empty());
        for (const auto& line : f.rt->log())
            if (line.rfind("autosave", 0) == 0) std::printf("  %s\n", line.c_str());
        const std::vector<save::SavedGame> games = lib.games(codes);
        CHECK(games.size() == 1 && games[0].readable && games[0].current && games[0].name == "P" && games[0].money == 123456 && games[0].day == 1);
        // No other game: the slot 2 of a console.
        script::Vm& vm = f.rt->vm();
        const Value args[2] = {Value::string("MODE_LOAD_GAME"), Value::integer(1)};
        const Value manager = vm.call(vm.lookup("menu::MMemoryCardManager"), args);
        CHECK(vm.call(vm.attribute(manager, "isConnect"), {}).i == 0);
        const std::optional<menu::CardAnswer> a = menu::card_answer(*f.rt, *f.rt->project()->text().find("MemoryCard", "no_memory_card_on_slot_2"));
        CHECK(a && a->answer == 0 && a->shown == "There is no other saved game.");
        CHECK(!menu::card_answer(*f.rt, "Do you really want to quit Gran Turismo Mode?"));
        CHECK(f.clean());
    }
    {
        // A second game: in its own folder, the first as it was.
        const u64 mark = lib.change_mark(first);
        const std::string second = lib.new_card();
        NoCard f(*disc, dir, second);
        f.rt->boot();
        f.rt->game().next_menu_arg = "EntryRoot";
        f.rt->start_project("boot");
        f.rt->settle();
        f.past_messages();
        CHECK(f.enter_name() && f.rt->game().valid_game_data && f.rt->game().money == test::starting_money(*disc));
        CHECK(lib.current() == second && second != first && lib.cards().size() == 2 && lib.change_mark(first) == mark);
        // The other one is what slot 2 is.
        script::Vm& vm = f.rt->vm();
        const Value args[2] = {Value::string("MODE_LOAD_GAME"), Value::integer(1)};
        const Value manager = vm.call(vm.lookup("menu::MMemoryCardManager"), args);
        CHECK(vm.call(vm.attribute(manager, "isConnect"), {}).i == 1);
        const Value file = vm.call(vm.attribute(manager, "getNewFile"), {});
        const Value instance[1] = {manager};
        const Value loaded = vm.call(vm.attribute(file, "loadInstance"), instance);
        CHECK(loaded.items() && loaded.items()->size() == 2 && (*loaded.items())[0].to_string() == "OK" && !(*loaded.items())[1].is_nil());
        CHECK(f.clean());
    }
    // The first one again.
    CHECK(lib.set_current(first));
    NoCard f(*disc, dir);
    f.title(); // (saved on Gran Turismo mode's map: the boot leads there, as the program's does)
    CHECK(f.dialogs.empty() && (f.rt->wanted_project() == "gtmode" || f.rt->project()->name() == "gtmode") && f.rt->game().money == 123456);
    fs::remove_all(dir);
}

// No save by itself while a championship runs (its page with no series and no menu stack would load into nothing); left
// (kept) or closed, the next page saves again.
TEST(disc_menu_no_card_no_autosave_in_a_championship) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const fs::path dir = fresh("gt4r-test-nocard6");
    NoCard f(*disc, dir);
    CHECK(f.first_boot_to_gt_mode());
    save::SaveLibrary lib(dir.string(), disc->info().product);
    const std::string game = lib.current();
    menu::GameState& s = f.rt->game();
    menu::autosave(*f.rt); // (the game as saved, known)
    s.money += 100;
    const u64 before = lib.change_mark(game);
    menu::autosave(*f.rt);
    CHECK(lib.change_mark(game) != before); // (a change saves)
    s.series = {"tcgp", 1, 5, {}}; // (the Tuning Car Grand Prix after its first race)
    const u64 mark = lib.change_mark(game);
    s.money += 500;
    menu::autosave(*f.rt);
    CHECK(lib.change_mark(game) == mark);
    s.suspend_series(true); // left with EXIT: kept, saved
    menu::autosave(*f.rt);
    CHECK(lib.change_mark(game) != mark);
    s.suspend_series(false); // closed: no series left
    CHECK(s.series.label.empty() && !s.suspended);
    CHECK(f.clean());
    fs::remove_all(dir);
}

// No save by itself while a race's own menus run (an event's before its race): Gran Turismo mode's place then is the race's way
// back (its stack, the last race's page), which a game loaded from it would open with nothing on it; the map after it saves.
TEST(disc_menu_no_card_no_autosave_in_a_race) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const fs::path dir = fresh("gt4r-test-nocard7");
    NoCard f(*disc, dir);
    CHECK(f.first_boot_to_gt_mode());
    save::SaveLibrary lib(dir.string(), disc->info().product);
    const std::string game = lib.current();
    menu::GameState& s = f.rt->game();
    menu::autosave(*f.rt); // (the game as saved, known)
    s.money += 100;
    menu::autosave(*f.rt);
    const u64 mark = lib.change_mark(game);
    s.during_quick_menu = true;
    s.money += 500;
    menu::autosave(*f.rt);
    CHECK(lib.change_mark(game) == mark);
    s.during_quick_menu = false; // back on the map
    s.need_save = true;           // (a race's day in the diary: the map's own save comes)
    menu::autosave(*f.rt);
    CHECK(lib.change_mark(game) != mark && f.clean());
    CHECK(s.need_save); // (left for the map's save, which names the map)
    fs::remove_all(dir);
}

// A license test's medal is saved at once, among the tests: the game loaded from it has the license and opens on the map.
TEST(disc_menu_no_card_saves_a_license_in_its_tests) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const fs::path dir = fresh("gt4r-test-nocard8");
    save::SaveLibrary lib(dir.string(), disc->info().product);
    std::array<u32, 768> kept{};
    u32 day = 0;
    {
        NoCard f(*disc, dir);
        CHECK(f.first_boot_to_gt_mode());
        const std::string game = lib.current();
        menu::GameState& s = f.rt->game();
        const std::array<u32, 768> none = s.race_units;
        menu::autosave(*f.rt); // (the game as saved, known)
        s.major_menu_project = "gtmode", s.major_menu_page = "LicenseRoot", s.major_menu_widget = "B1";
        s.during_quick_menu = true;
        s.race_session.sequence = "license";
        s.race_session.license_open = true;
        day = s.today;
        const auto run = [&](const char* result) {
            menu::RaceResult r;
            r.kind = menu::RaceResult::Kind::License, r.race = "l0b0001", r.course = "testcourse_100m";
            r.finished = true, r.time_ms = 10'100, r.result = result;
            f.rt->race_finished(r);
        };
        u64 mark = lib.change_mark(game);
        menu::autosave_license(*f.rt);
        CHECK(lib.change_mark(game) == mark); // (nothing new)
        run("gold");
        menu::autosave(*f.rt);
        CHECK(lib.change_mark(game) == mark); // (not the page's own)
        menu::autosave_license(*f.rt);
        CHECK(lib.change_mark(game) != mark && f.clean());
        CHECK(s.major_menu_page == "LicenseRoot" && s.major_menu_widget == "B1" && s.during_quick_menu); // (the race's way back stays)
        CHECK(s.today == day && s.race_session.license_open && s.race_session.license_day.type == 4);
        mark = lib.change_mark(game);
        menu::autosave_license(*f.rt);
        CHECK(lib.change_mark(game) == mark);
        s.options["auto_save"] = 0;
        s.money += 5;
        menu::autosave_license(*f.rt);
        CHECK(lib.change_mark(game) == mark); // (the option off)
        kept = s.race_units;
        CHECK(kept != none);
    }
    NoCard again(*disc, dir);
    again.title(); // Spec II has already advanced to the map here.
    if (again.rt->project_name() != "gtmode")
        CHECK(again.rt->finished() && again.rt->wanted_project() == "gtmode" && again.rt->advance());
    again.rt->settle(), again.past_messages();
    CHECK(again.rt->project_name() == "gtmode" && again.page() == "TopRoot" && again.clean());
    CHECK(again.rt->game().valid_game_data);
    const menu::GameState& s = again.rt->game();
    CHECK(s.race_units == kept);
    CHECK(s.today == day + 1 && !s.diary.empty() && s.diary.back().type == 4 && s.diary.back().word == 10'100);
    fs::remove_all(dir);
}

// A folder that cannot be written: said once (the game left twice), with the folder; a game that cannot be read: said once at the boot, which goes on
// to the name entry as with no game, and stays as it is when the new one is made.
TEST(disc_menu_no_card_failures) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const fs::path dir = fresh("gt4r-test-nocard3");
    {
        NoCard f(*disc, dir);
        CHECK(f.first_boot() && test::title_item(*f.rt, "GTmode"));
        f.press({menu::Key::Accept});
        for (int i = 0; i < 6 && !f.rt->finished(); ++i) f.press({menu::Key::Down, menu::Key::Accept});
        CHECK(f.rt->finished() && f.rt->advance());
        f.rt->settle();
        const fs::path folder = dir / "memorycard" / (disc->info().product + "GAMEDATA");
        fs::permissions(folder, fs::perms::owner_read | fs::perms::owner_exec);
#if defined(_WIN32)
        // (Windows writes into a read-only folder: its files read-only too, which a save cannot replace.)
        for (const auto& e : fs::directory_iterator(folder)) fs::permissions(e.path(), fs::perms::owner_read);
#endif
        f.dialogs.clear();
        f.rt->game().money = 5;
        f.press({menu::Key::Accept});
        menu::autosave(*f.rt); // (left)
        f.rt->settle(), f.see();
        CHECK(f.dialogs.size() == 1 && f.dialogs[0].find("could not be saved") != std::string::npos &&
              f.dialogs[0].find("GAMEDATA") != std::string::npos);
        if (!f.dialogs.empty()) std::printf("  shown: %s\n", f.dialogs[0].c_str());
        f.press({menu::Key::Accept});
        f.rt->game().money = 6;
        menu::autosave(*f.rt);
        f.rt->settle(), f.see();
        CHECK(f.dialogs.size() == 1); // (told once)
        f.press({menu::Key::Cancel});
        f.rt->settle();
        f.see();
        // (Spec II asks before it leaves the map.)
        CHECK(f.page() != "ConfirmDialog" || (test::spec_ii(*disc) && f.dialogs.back().find("want to quit") != std::string::npos));
        fs::permissions(folder, fs::perms::owner_all);
#if defined(_WIN32)
        for (const auto& e : fs::directory_iterator(folder)) fs::permissions(e.path(), fs::perms::owner_all);
#endif
    }
    // The file cut short.
    const fs::path file = dir / "memorycard" / (disc->info().product + "GAMEDATA") / (disc->info().product + "GAMEDATA");
    std::ofstream(file, std::ios::binary | std::ios::trunc) << "no game";
    {
        NoCard f(*disc, dir);
        f.rt->boot();
        f.rt->start_project(f.rt->first_project());
        for (int i = 0; i < 400 && f.page() != "ConfirmDialog" && f.page() != "MovieRoot"; ++i) f.rt->update();
        f.rt->settle(), f.see();
        CHECK(f.dialogs.size() == 1 && f.dialogs[0].find("could not be read") != std::string::npos &&
              f.dialogs[0].find("GAMEDATA") != std::string::npos);
        if (f.dialogs.empty())
            for (const auto& line : f.rt->log()) std::printf("  %s\n", line.c_str());
        if (!f.dialogs.empty()) std::printf("  shown: %s\n", f.dialogs[0].c_str());
        f.press({menu::Key::Accept});
        // Then as with no game: the name entry, and the new game in a folder of its own.
        f.to_name_entry(); // PAL asks for the language again after the unreadable save.
        if (f.page() != "EntryRoot") std::printf("  then: page %s, finished %d, wants %s\n", f.page().c_str(), f.rt->finished(), f.rt->wanted_project().c_str());
        CHECK(f.page() == "EntryRoot" && !f.rt->game().valid_game_data);
        CHECK(f.enter_name() && f.rt->game().valid_game_data && fs::file_size(file) == 7);
        const save::SaveLibrary lib(dir.string(), disc->info().product);
        CHECK(lib.cards().size() == 2 && lib.current() != (dir / "memorycard").string());
        CHECK(f.clean());
    }
    fs::remove_all(dir);
}

// Every text a rule names is the disc's, in every project that has the card's texts, and is answered with its numbers in it.
TEST(disc_menu_no_card_texts) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const fs::path dir = fresh("gt4r-test-nocard4");
    NoCard f(*disc, dir);
    f.rt->boot();
    for (const char* project : {"boot", "arcade", "gtmode", "labomode", "photo_shoot"}) {
        f.rt->start_project(project);
        const menu::TextTable& text = f.rt->project()->text();
        const auto* page = text.page("MemoryCard");
        CHECK(page != nullptr);
        if (!page) continue;
        int answered = 0, left = 0;
        for (const auto& [key, value] : *page) {
            std::string message = value;
            for (size_t at; (at = message.find("%d")) != std::string::npos;) message.replace(at, 2, "12");
            if (menu::card_answer(*f.rt, message)) ++answered;
            else ++left;
        }
        std::printf("  %s: %d of the card's texts are answered, %d shown\n", project, answered, left);
        CHECK(answered >= 25);
        // No text left to the player asks for a card.
        for (const auto& [key, value] : *page)
            if (value.find("Insert a memory card") != std::string::npos || value.find("o memory card") != std::string::npos) {
                std::string message = value;
                for (size_t at; (at = message.find("%d")) != std::string::npos;) message.replace(at, 2, "12");
                if (!menu::card_answer(*f.rt, message)) std::printf("    left: %s\n", key.c_str());
            }
    }
    fs::remove_all(dir);
}

// Prologue: no question at the boot; its save and load items are the saved games' page; its first progress makes the game.
TEST(disc_prologue_no_card) {
    Disc* disc = test::prologue_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 Prologue disc");
    const fs::path dir = fresh("gt4r-test-nocard5");
    const save::SaveLibrary lib(dir.string(), disc->info().product);
    auto board = [](NoCard& f) {
        f.rt->boot();
        f.rt->start_project(f.rt->first_project());
        for (int i = 0; i < 8; ++i) {
            f.rt->settle();
            if (f.page() == "SchoolRoot") return true;
            if (f.rt->finished()) f.rt->advance();
            else f.press({menu::Key::Start});
        }
        f.rt->settle();
        return f.page() == "SchoolRoot";
    };
    {
        NoCard f(*disc, dir);
        CHECK(board(f));
        std::printf("  at %s of %s\n", f.page().c_str(), f.rt->project() ? f.rt->project()->name().c_str() : "-");
        CHECK(lib.cards().empty());
        // A name in the license record: the game's first change.
        script::Vm& vm = f.rt->vm();
        const Value license = vm.attribute(vm.lookup("game"), "license");
        const Value name[1] = {Value::string("XYZ")};
        vm.call(vm.attribute(license, "setDefaultName"), name);
        menu::autosave(*f.rt); // (as at the next page)
        // A state no boot has set up is not saved over a game.
        NoCard bare(*disc, dir);
        bare.rt->boot();
        bare.rt->start_project("prologue");
        bare.rt->settle();
        const u64 mark = lib.change_mark(lib.current());
        menu::autosave(*bare.rt), menu::autosave(*bare.rt);
        CHECK(mark != 0 && lib.change_mark(lib.current()) == mark && !menu::save_game_now(*bare.rt).empty());
        CHECK(lib.cards().size() == 1 && lib.current() == lib.cards()[0]);
        CHECK(f.clean());
    }
    NoCard f(*disc, dir);
    CHECK(board(f) && f.rt->game().username == "XYZ");
    f.rt->game().next_menu_arg = "save_game";
    f.rt->start_project("memcard");
    f.rt->settle();
    CHECK(f.rt->take_saves_asked() && f.rt->project()->name() != "memcard");
    fs::remove_all(dir);
}
