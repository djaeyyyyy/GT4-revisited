// Gran Turismo 4 Spec II's menus outside Gran Turismo mode, every page opened in each of the disc's languages: no script error and
// no stand-in but the known ones (docs/formats/spec_ii.md, "Title, Arcade and options").

#include "menu_run_flow.h"

#include "gt4r/app/options_tiles.h"
#include "gt4r/menu/keyboard_typing.h"
#include "gt4r/menu/stand_ins.h"
#include "gt4r/race/drive_camera.h"
#include "gt4r/race/split_battle.h"
#include "gt4r/sim/program.h"

#include <bit>
#include <cmath>
#include <cstdio>
#include <set>

using script::Value;

namespace {

constexpr const char* kLanguages[] = {"US", "FR", "DE", "IT", "ES"};

// The stand-ins a flow reached that are not on the known list (menu/stand_ins.h).
int unknown_stand_ins(Flow& f, const std::string& where) {
    int n = 0;
    for (const auto& [what, uses] : f.rt->vm().stub_uses)
        if (!menu::known_stand_in(what)) ++n, std::printf("  %s: stand-in %s (%u)\n", where.c_str(), what.c_str(), uses);
    return n;
}

// From power on to the title in a language of the language page, with a new game.
bool title_in(Flow& f, const std::string& language) {
    f.rt->boot();
    f.rt->start_project(f.rt->first_project());
    f.rt->settle();
    if (f.page() != "LanguageRoot" || !f.focus_on(language)) return false;
    f.press({menu::Key::Accept});
    for (int i = 0; i < 600 && f.page() != "ConfirmDialog"; ++i) {
        if (f.rt->finished()) f.rt->advance();
        f.rt->update();
    }
    f.rt->settle();
    return f.online_test_to_title();
}

// The page shown, noted with its project.
void note_page(Flow& f, std::set<std::string>& seen) {
    f.frames(20);
    f.rt->settle();
    if (f.rt->project()) seen.insert(f.rt->project()->name() + "/" + f.page());
}

bool has(const std::set<std::string>& seen, const char* page) {
    if (seen.count(page)) return true;
    std::printf("  not opened: %s\n", page);
    return false;
}

void print_pages(const std::string& where, const std::set<std::string>& seen) {
    std::printf("  %s:", where.c_str());
    for (const std::string& p : seen) std::printf(" %s", p.c_str());
    std::printf("\n");
}

// Arcade from its game's item to the race asked for; a car the race does not take gives way to the one ten places on.
bool to_race(Flow& f, const char* game, std::set<std::string>& seen) {
    note_page(f, seen);
    if (!f.focus_on("Arcade")) return false;
    f.press({menu::Key::Accept});
    note_page(f, seen);
    if (f.page() != "GameRoot" || !f.focus_on(game)) {
        std::printf("  no %s on %s\n", game, f.page().c_str());
        return false;
    }
    f.press({menu::Key::Accept});
    for (int n = 0; n < 60 && !f.rt->race_request(); ++n) {
        note_page(f, seen);
        const std::string page = f.page();
        f.press({menu::Key::Accept});
        if (page == "ConfirmDialog" && f.page() == "CarRoot") f.press({menu::Key::R1}); // (ten cars on)
    }
    if (!f.rt->race_request()) std::printf("  stopped at %s [%s]%s\n", f.page().c_str(), f.focus().c_str(), f.rt->finished() ? ", finished" : "");
    return f.rt->race_request().has_value();
}

} // namespace

// The start: the language page, the name page with its four boards and its 30 characters, the explanations, the opening, the title.
TEST(disc_spec_ii_start_pages) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    for (const char* language : kLanguages) {
        Flow f(*disc);
        CHECK(title_in(f, language));
        CHECK(f.rt->game().option_text("language") == language);
        // (a new game's units go by the language: miles in English only)
        const std::string l = language;
        CHECK(f.rt->game().option_text("unit_velocity") == (l == "US" ? "MPH" : "KMPH"));
        CHECK(f.rt->game().option_text("unit_power") == (l == "US" ? "HP" : l == "FR" ? "CH" : l == "DE" ? "PS" : "CV"));
        CHECK(f.page() == "TopRoot" && f.typed_at_boot.size() == 2 && f.rt->game().username == f.typed_at_boot);
        CHECK(f.clean() && unknown_stand_ins(f, std::string("start ") + language) == 0);
    }
}

// No game made, with a card and without one: No to going on asks again, Yes goes on to the opening and the title.
TEST(disc_spec_ii_start_without_a_game) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    for (const bool card : {true, false}) {
        Flow f(*disc);
        f.rt->game().card.connected = card;
        f.rt->boot();
        f.rt->start_project(f.rt->first_project());
        f.rt->settle();
        CHECK(f.page() == "LanguageRoot" && f.focus_on("US"));
        f.press({menu::Key::Accept});
        for (int i = 0; i < 600 && f.page() != "ConfirmDialog"; ++i) {
            if (f.rt->finished()) f.rt->advance();
            f.rt->update();
        }
        f.rt->settle();
        const auto text = [&] { return f.rt->current_page()->child("Dialog")->child("Message")->child("message")->data.text("text"); };
        CHECK(text().find(card ? "create game data?" : "without creating game data?") != std::string::npos && f.focus() == "Yes");
        const std::string asked = text();
        f.press({card ? menu::Key::Left : menu::Key::Accept});
        if (card) f.press({menu::Key::Accept});
        CHECK(f.page() == "ConfirmDialog" && text().find("not playable") != std::string::npos && f.focus() == "No");
        f.press({menu::Key::Accept}); // (No: the question again)
        for (int i = 0; i < 600 && f.page() != "ConfirmDialog"; ++i) f.rt->update();
        f.rt->settle();
        CHECK(f.page() == "ConfirmDialog" && text() == asked);
        f.press({card ? menu::Key::Left : menu::Key::Accept});
        if (card) f.press({menu::Key::Accept});
        CHECK(f.page() == "ConfirmDialog" && f.focus() == "No");
        f.press({menu::Key::Left, menu::Key::Accept}); // (Yes)
        CHECK(f.page() == "MovieRoot");
        f.press({menu::Key::Start});
        CHECK(f.rt->finished() && f.rt->wanted_project() == "arcade" && f.rt->advance());
        f.rt->settle();
        CHECK(f.page() == "TopRoot" && !f.rt->game().valid_game_data);
        CHECK(f.clean());
    }
}

// The name typed on a real keyboard: the boards turn to each character's own, and the field takes 30.
TEST(disc_spec_ii_name_typed) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    f.rt->boot();
    f.rt->game().next_menu_arg = "CheckRoot"; // (the page after the language page)
    f.rt->start_project(f.rt->first_project());
    f.rt->settle();
    for (int i = 0; i < 3 && f.page() == "ConfirmDialog"; ++i) f.press({menu::Key::Accept});
    CHECK(f.page() == "EntryRoot");
    menu::LiveWidget* keyboard = menu::KeyboardTyping::keyboard_of(f.rt->current_page());
    CHECK(keyboard && keyboard->name == "Keyboard");
    if (!keyboard) return;
    const std::shared_ptr<menu::LiveWidget> input = keyboard->child("input");
    const auto typed = [&](const std::string& text) {
        menu::KeyboardTyping t;
        t.type(text);
        for (int i = 0; i < 1200 && t.pending(); ++i) t.step(*f.rt), f.rt->update();
        f.rt->settle();
        return input ? input->data.text("value") : std::string();
    };
    const std::string name = typed("dRIVER 7!");
    std::printf("  typed \"dRIVER 7!\": \"%s\"\n", name.c_str());
    CHECK(name == "dRIVER 7!");
    CHECK(typed("\b\b?") == "dRIVER ?");
    CHECK(typed("{a}[B]\x7F") == "dRIVER ?{a}[B]");
    CHECK(typed("012345678901234567890123456789").size() == 30);
    CHECK(f.clean());
}

// The title's items and Arcade's pages up to a race, in every language.
TEST(disc_spec_ii_title_and_arcade_pages) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    for (const char* language : kLanguages) {
        std::set<std::string> seen;
        for (const char* game : {"SingleRace", "TimeTrial"}) {
            Flow f(*disc);
            CHECK(title_in(f, language));
            if (std::string(game) == "SingleRace")
                for (const char* credits : {"Credit", "ModCredit"}) {
                    CHECK(test::title_item(*f.rt, credits));
                    f.press({menu::Key::Accept});
                    note_page(f, seen);
                    f.frames(120);
                    for (int i = 0; i < 4 && f.page() != "TopRoot"; ++i) f.press({menu::Key::Cancel}), f.frames(30);
                    CHECK(f.page() == "TopRoot");
                }
            CHECK(to_race(f, game, seen));
            if (const std::optional<menu::RaceRequest> race = f.rt->race_request())
                std::printf("  %s %s: %s at %s, %d entries\n", language, race->sequence.c_str(), race->car.c_str(), race->course.c_str(), race->max_entry);
            CHECK(f.clean() && unknown_stand_ins(f, std::string(game) + " " + language) == 0);
        }
        print_pages(language, seen);
        for (const char* page : {"arcade/TopRoot", "arcade/GameRoot", "arcade/CategoryRoot", "arcade/CourseRoot", "arcade/MakerRoot", "arcade/CarRoot",
                                 "arcade/SettingPopup", "arcade/CreditRoot", "arcade/ModCreditsRoot"})
            CHECK(has(seen, page));
    }
}

// Arcade's other ways to a car: by era, a garage of the 2-player battle's players, and the battle itself with its own laps.
TEST(disc_spec_ii_split_battle_and_history_pages) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    for (const char* language : kLanguages) {
        std::set<std::string> seen;
        const auto to_makers = [&](Flow& f, const char* game) {
            CHECK(title_in(f, language));
            CHECK(f.focus_on("Arcade"));
            f.press({menu::Key::Accept});
            CHECK(f.page() == "GameRoot" && f.focus_on(game));
            for (int i = 0; i < 6 && f.page() != "MakerRoot"; ++i) f.press({menu::Key::Accept}), note_page(f, seen);
            CHECK(f.page() == "MakerRoot");
        };
        {
            Flow f(*disc);
            to_makers(f, "SingleRace");
            CHECK(f.focus_on("History"));
            f.press({menu::Key::Accept});
            note_page(f, seen);
            CHECK(f.page() == "HistoryRoot");
            for (menu::Key k : {menu::Key::Down, menu::Key::Right, menu::Key::Down, menu::Key::Accept}) f.press({k});
            note_page(f, seen);
            CHECK(f.page() == "CarRoot");
            CHECK(f.clean() && unknown_stand_ins(f, std::string("by era ") + language) == 0);
        }
        {
            Flow f(*disc);
            to_makers(f, "SplitBattle");
            for (int player = 0; player < 2; ++player) {
                if (f.page() == "SplitRoot") f.press({menu::Key::Accept});
                for (int i = 0; i < 40 && f.page() != "SplitRoot"; ++i) {
                    const std::string page = f.page();
                    if (page == "SettingPopup") { // (its laps: the battle's own, up to 99)
                        const auto laps = f.rt->current_page()->child("Pane")->child("Laps");
                        CHECK(laps && laps->visible() && laps->child("slider")->data.number("max") == 99);
                    }
                    note_page(f, seen);
                    f.press({menu::Key::Accept});
                    if (page == "ConfirmDialog" && f.page() == "CarRoot") f.press({menu::Key::R1});
                }
                note_page(f, seen);
                CHECK(f.page() == "SplitRoot");
            }
            f.rt->game().options["split_race_laps"] = 99;
            f.press({menu::Key::Accept});
            CHECK(f.rt->race_request() && f.rt->race_request()->sequence == "split_battle");
            CHECK(race::SplitRules::from_options(f.rt->game().options).laps == 99);
            CHECK(f.clean() && unknown_stand_ins(f, std::string("split battle ") + language) == 0);
        }
        print_pages(language, seen);
        for (const char* page : {"arcade/HistoryRoot", "arcade/SplitRoot", "arcade/MakerRoot", "arcade/CarRoot", "arcade/SettingPopup"}) CHECK(has(seen, page));
    }
}

// The theater, the Photo Lab and the theater's and the lab's dialogs, in every language.
TEST(disc_spec_ii_labo_pages) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    for (const char* language : kLanguages) {
        std::set<std::string> seen;
        Flow f(*disc);
        CHECK(title_in(f, language));
        for (const bool photo : {false, true}) {
            size_t others = 0; // (the pages and dialogs its items opened)
            if (photo) {
                f.rt->game().next_sequence = "photo_labo";
                f.rt->game().last_menu_project = "arcade";
                f.rt->start_project("labomode");
            } else {
                CHECK(test::title_item(*f.rt, "ReplayTheater"));
                f.press({menu::Key::Accept});
                CHECK(f.rt->finished() && f.rt->advance());
            }
            f.rt->settle();
            for (int i = 0; i < 3 && f.page() == "ConfirmDialog"; ++i) f.press({menu::Key::Accept});
            note_page(f, seen);
            // (each column's items, each opened and left again)
            for (menu::Key k : {menu::Key::Right, menu::Key::Down, menu::Key::Down, menu::Key::Down, menu::Key::Down, menu::Key::Down, menu::Key::Down}) {
                f.press({k, menu::Key::Accept});
                note_page(f, seen);
                others += f.page() != "ReplayTheaterRoot" && f.page() != "PhotoRoot";
                for (int i = 0; i < 4 && f.page() != "ReplayTheaterRoot" && f.page() != "PhotoRoot" && !f.rt->finished(); ++i) f.press({menu::Key::Cancel});
                if (f.rt->finished()) break;
            }
            std::printf("  %s %s: %zu of its items opened something\n", language, photo ? "Photo Lab" : "Replay Theater", others);
            CHECK(others > 0);
        }
        CHECK(f.clean() && unknown_stand_ins(f, std::string("labo ") + language) == 0);
        print_pages(language, seen);
        for (const char* page : {"labomode/ReplayTheaterRoot", "labomode/PhotoRoot"}) CHECK(has(seen, page));
    }
}

// The language changed in Options: the pages come back in it, and the title and the next project are in it too.
TEST(disc_spec_ii_language_changed_in_options) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    CHECK(title_in(f, "US"));
    std::set<std::string> titles;
    for (const char* language : {"FR", "DE", "IT", "ES", "US"}) {
        CHECK(test::title_item(*f.rt, "Option"));
        f.press({menu::Key::Accept});
        CHECK(f.rt->finished() && f.rt->advance());
        f.rt->settle();
        // The Language tile, its list set to the language, OK: the project starts again in it.
        script::Vm& vm = f.rt->vm();
        const auto space = f.rt->current_page()->child("ScrollWindow")->child("clip")->child("space");
        for (const auto& item : space->children) {
            const auto picture = item->child("bg");
            if (!picture || picture->data.text("image_path") != "image/option/Language.png") continue;
            f.rt->set_focus(*f.rt->current_page(), item);
            f.rt->settle();
            f.press({menu::Key::Accept});
            break;
        }
        CHECK(f.page() == "LanguageRoot");
        const std::vector<Value>* languages = vm.lookup("main::UsingLanguages").items();
        CHECK(languages != nullptr);
        int index = -1;
        for (size_t i = 0; languages && i < languages->size(); ++i)
            if ((*languages)[i].to_string() == language) index = int(i);
        CHECK(index >= 0);
        const auto choice = f.rt->current_page()->child("Pane")->child("Language")->child("OptionMenu");
        vm.call(vm.attribute(menu::widget_value(choice), "setIndex"), std::vector<Value>{f.rt->context(), Value::integer(index)});
        f.rt->settle();
        CHECK(f.focus_on("OK"));
        f.press({menu::Key::Accept});
        for (int i = 0; i < 600 && (f.page() != "OptionRoot" || f.rt->language() != language); ++i) {
            if (f.rt->finished()) f.rt->advance();
            f.rt->update();
        }
        f.rt->settle();
        CHECK(f.page() == "OptionRoot" && f.rt->language() == language && f.rt->project()->language() == language);
        const std::string title = f.text_of("label"); // (the first tile's name)
        std::printf("  %s: \"%s\"\n", language, title.c_str());
        titles.insert(title);
        f.press({menu::Key::Cancel});
        if (f.page() == "ConfirmDialog") f.press({menu::Key::Accept});
        CHECK(f.rt->finished() && f.rt->advance());
        f.rt->settle();
        CHECK(f.page() == "TopRoot" && f.rt->project()->name() == "arcade" && f.rt->project()->language() == language);
        CHECK(f.rt->game().option_text("language") == language);
    }
    CHECK(titles.size() == 4 && !titles.count("")); // (the same word in English and Spanish)
    CHECK(f.clean());
}

// Options: every item of the front page opened from it by Accept, and left by Cancel, in every language of the disc.
TEST(disc_spec_ii_option_pages) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    for (const char* language : kLanguages) {
        Flow f(*disc);
        CHECK(title_in(f, language));
        CHECK(test::title_item(*f.rt, "Option"));
        f.press({menu::Key::Accept});
        CHECK(f.rt->finished() && f.rt->advance());
        f.rt->settle();
        CHECK(f.page() == "OptionRoot");
        if (f.page() != "OptionRoot") continue;
        std::set<std::string> opened;
        const size_t count = f.rt->current_page()->child("ScrollWindow")->child("clip")->child("space")->children.size();
        for (size_t i = 0; i < count && f.page() == "OptionRoot"; ++i) {
            const auto space = f.rt->current_page()->child("ScrollWindow")->child("clip")->child("space"); // (made again each time the page opens)
            const std::shared_ptr<menu::LiveWidget> item = i < space->children.size() ? space->children[i] : nullptr;
            if (!item || item->name.rfind("Item", 0) != 0) continue; // (a group's heading)
            f.rt->set_focus(*f.rt->current_page(), item);
            f.rt->settle();
            f.press({menu::Key::Accept});
            const std::string page = f.page();
            CHECK(page != "OptionRoot" && !f.rt->finished());
            opened.insert(page);
            f.frames(30);
            f.press({menu::Key::Cancel});
            for (int k = 0; k < 3 && f.page() != "OptionRoot" && !f.rt->finished(); ++k) f.press({menu::Key::Cancel});
            CHECK(f.page() == "OptionRoot");
            if (!f.clean()) std::printf("  (%s, item %zu: %s)\n", language, i, page.c_str());
        }
        print_pages(language, opened);
        for (const char* page : {"RaceRoot", "ReplayRoot", "ScreenRoot", "ColorRoot", "SoundRoot", "ArcadeRoot", "SplitBattleRoot", "LANPopup", "CourseRoot", "AlbumRoot",
                                 "ControllerRoot", "KeyconfigRoot", "SteeringRoot", "MiscRoot", "UnitRoot", "LanguageRoot", "SecretRoot", "MonitorRoot", "SpecIISettingRoot"})
            CHECK(has(opened, page));
        CHECK(f.clean() && unknown_stand_ins(f, std::string("options ") + language) == 0);
    }
}

// The race's menus before and after a race: the free run's and the time trial's pages, and the quick challenge's (no item of the
// disc leads to it; the program's "challenge" sequence shows it).
TEST(disc_spec_ii_race_menus) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    for (const char* language : kLanguages)
        for (const char* project : {"quick-arcade", "quick-tt", "quick-freerun", "quick-practice", "quick-challenge"}) {
            Flow f(*disc);
            CHECK(title_in(f, language));
            menu::RaceRequest request;
            request.sequence = std::string(project) == "quick-tt" ? "time_trial" : std::string(project) == "quick-freerun" ? "freerun" : "single_race";
            request.car = "nsx_r_02", request.course = "laguna", request.laps = 2;
            Sequence s(f, request);
            s.project = project;
            s.fill(std::string(project) == "quick-arcade" ? 6 : 1);
            menu::fill_player_car(*f.rt, s.work(), request.car);
            for (const bool after : {false, true}) {
                if (after) s.work().set("IsSessionFinished", 1), s.work().set("canReplay", 1);
                f.rt->game().during_quick_menu = true;
                f.rt->start_project(project);
                f.rt->settle();
                f.frames(30);
                CHECK(!f.page().empty() && f.focus() == "Start");
                for (int i = 0; i < 12; ++i) f.press({i < 6 ? menu::Key::Right : menu::Key::Left});
                std::printf("  %s %s%s: %s [%s]\n", language, project, after ? " after a run" : "", f.page().c_str(), f.focus().c_str());
                f.rt->game().during_quick_menu = false;
            }
            CHECK(f.clean() && unknown_stand_ins(f, std::string(project) + " " + language) == 0);
        }
}

// The free run's page after a run, each button pressed: the command it gives the race (the page closes), Ranking's own page and
// back, and Select hiding the page's parts and the pointer (any key of the page's then shows them again).
TEST(disc_spec_ii_free_run_buttons) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    struct Button {
        const char* name;
        const char* command; // "" a page of the project's own
    };
    const Button buttons[] = {{"Start", "COMMAND_START"},         {"Replay", "COMMAND_REPLAY"},   {"SaveReplay", "COMMAND_SAVE_REPLAY"},
                              {"SaveGhost", "COMMAND_SAVE_GHOST"}, {"LoadGhost", "COMMAND_LOAD_GHOST"}, {"Ranking", ""},
                              {"Setting", "COMMAND_SETTINGS"},    {"Logger", "COMMAND_LOGGER"},   {"Spectator", "COMMAND_SPECTATOR"},
                              {"Option", "COMMAND_OPTION"},       {"Exit", "COMMAND_EXIT"}};
    Flow f(*disc);
    CHECK(title_in(f, "US"));
    menu::RaceRequest request;
    request.sequence = "freerun", request.car = "nsx_r_02", request.course = "laguna", request.laps = 1;
    Sequence s(f, request);
    const auto open = [&] {
        s.fill(1);
        menu::fill_player_car(*f.rt, s.work(), request.car);
        s.work().set("IsSessionFinished", 1), s.work().set("canReplay", 1), s.work().set("canSaveGhost", 1), s.work().set("canLoadGhost", 1);
        f.rt->game().during_quick_menu = true;
        f.rt->start_project(s.project);
        f.rt->settle();
        f.frames(30);
        return f.page() == "FreeRunRoot";
    };
    for (const Button& b : buttons) {
        CHECK(open());
        CHECK(f.focus_on(b.name));
        f.press({menu::Key::Accept});
        f.frames(60);
        f.rt->settle();
        const std::string command = f.rt->finished() ? s.work().take_command() : std::string();
        std::printf("  %s: %s%s\n", b.name, command.empty() ? f.page().c_str() : command.c_str(), f.rt->finished() ? " (closed)" : "");
        CHECK(command == b.command);
        if (!*b.command) { // Ranking: its page, then back
            CHECK(f.page() == "RankingRoot");
            f.press({menu::Key::Cancel});
            f.frames(30);
            CHECK(f.page() == "FreeRunRoot");
        }
        f.rt->game().during_quick_menu = false;
    }
    CHECK(open());
    menu::LiveWidget* page = f.rt->current_page();
    const std::shared_ptr<menu::LiveWidget> row = page ? page->child("Buttons") : nullptr;
    CHECK(row && row->visible() && f.rt->cursor_visible());
    f.press({menu::Key::Select});
    CHECK(row && !row->visible() && !f.rt->cursor_visible() && f.page() == "FreeRunRoot");
    f.press({menu::Key::Accept}); // (shows them again, and does nothing else)
    CHECK(row && row->visible() && f.rt->cursor_visible() && !f.rt->finished());
    f.rt->game().during_quick_menu = false;
    CHECK(f.clean() && unknown_stand_ins(f, "free run buttons") == 0);
}

// The Monitor page's figures: read as eleven numbers, the last four one list; written and kept as the player set them.
TEST(disc_spec_ii_monitor_figures) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    CHECK(f.boot_to_title());
    script::Vm& vm = f.rt->vm();
    const Value option = vm.attribute(vm.lookup("main::game"), "option");
    const Value now = vm.attribute(option, "physical_monitor_size");
    CHECK(now.items() && now.items()->size() == 11);
    if (!now.items() || now.items()->size() != 11) return;
    CHECK((*now.items())[1].as_float() == 1.0f && (*now.items())[3].as_float() > (*now.items())[4].as_float());
    std::vector<Value> mine = *now.items();
    mine[1] = Value::number(1.5f), mine[10] = Value::number(12.0f);
    option.p->member(vm, option, "physical_monitor_size")->set(vm, Value::array(mine));
    vm.call(vm.attribute(option, "apply"), {});
    const Value kept = vm.attribute(option, "physical_monitor_size");
    CHECK(kept.items() && kept.items()->size() == 11 && (*kept.items())[1].as_float() == 1.5f && (*kept.items())[10].as_float() == 12.0f);
    CHECK(f.clean());
}

// The app takes Screen to Display Settings but lets Spec II's Monitor tile open the two camera controls.
TEST(disc_spec_ii_monitor_camera) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    CHECK(f.boot_to_title());
    CHECK(test::title_item(*f.rt, "Option"));
    f.press({menu::Key::Accept});
    CHECK(f.rt->finished() && f.rt->advance());
    f.rt->settle();
    OptionsTiles tiles;
    const auto open = [&] {
        if (f.page() != "OptionRoot") return false;
        tiles.tidy(*f.rt);
        const auto space = f.rt->current_page()->child("ScrollWindow")->child("clip")->child("space");
        for (const auto& w : space->children) {
            const auto bg = w->child("bg");
            if (!bg || bg->data.text("image_path") != "image/option/Monitor.png") continue;
            f.rt->set_focus(*f.rt->current_page(), w);
            f.rt->settle();
            f.rt->key(menu::Key::Accept);
            tiles.take_accept(*f.rt);
            f.rt->settle();
            tiles.tidy(*f.rt);
            f.frames(10);
            return f.page() == "MonitorRoot" && f.focus() == "slider" && f.rt->focused()->parent_widget()->name == "Zoom";
        }
        return false;
    };
    const bool opened = open();
    CHECK(opened);
    if (!opened) return;
    const sim::Program program = sim::Program::load(*disc);
    const Bytes& params = f.rt->game().monitor_params;
    const Bytes initial = params;
    const auto lens = [&] { return race::MonitorLens::from_options(program, params); };
    CHECK(lens().driving == 1 && lens().scaled == 1);
    using K = menu::Key;
    f.press({K::Accept, K::Right, K::Accept, K::Cancel});
    CHECK(params == initial);
    const bool reopened = open();
    CHECK(reopened);
    if (!reopened) return;
    f.press({K::Accept, K::Right, K::Accept, K::Down});
    CHECK(f.focus() == "slider" && f.rt->focused()->parent_widget()->name == "Distance");
    f.press({K::Accept, K::Right, K::Accept, K::Down});
    CHECK(f.focus() == "OK" || f.focus() == "Cancel");
    if (f.focus() == "Cancel") f.press({K::Right});
    f.press({K::Accept});
    CHECK(f.page() == "OptionRoot");
    CHECK(params.size() == 44 && initial.size() == 44);
    if (params.size() != 44 || initial.size() != 44) return;
    const auto value = [](const Bytes& b, size_t at) { return std::bit_cast<float>(rd32(b, at)); };
    CHECK(value(params, 4) > value(initial, 4) && value(params, 8) > value(initial, 8));
    CHECK(rd32(params, 0) == rd32(initial, 0) && std::equal(params.begin() + 12, params.end(), initial.begin() + 12));
    const float d = value(params, 4) * value(params, 8);
    const float base = value(initial, 8), half = value(initial, 16) / 2;
    CHECK(std::abs(std::tan(lens().angle(1, false) / 2) / std::tan(0.5f) - base / d) < 1e-5f);
    CHECK(std::abs(lens().scaled - base * std::atan(half / base) / (d * std::atan(half / d))) < 1e-5f);
    CHECK(lens().angle(1, false) < 1 && lens().angle(1) < race::shown_angle(1));
    CHECK(race::MonitorLens::from_options(program.without_module(), params).driving == 1);
    CHECK(f.clean());
}

// Race Options: Meter Display chosen Off turns the G meter and the suggested gear Off at once and closes both lists to the
// focus; On opens them again (their script's onValueChanged, on a widget whose layout has no has_script).
TEST(disc_spec_ii_meter_display_turns_its_parts_off) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    CHECK(f.boot_to_title());
    CHECK(test::title_item(*f.rt, "Option"));
    f.press({menu::Key::Accept});
    CHECK(f.rt->finished() && f.rt->advance());
    f.rt->settle();
    f.press({menu::Key::Accept});
    CHECK(f.page() == "RaceRoot");
    if (f.page() != "RaceRoot") return;
    const auto list = [&](const char* row) { return f.rt->current_page()->child("Pane")->child(row)->child("OptionMenu"); };
    const auto off = [&](const char* row) { return list(row)->index() == 1 && list(row)->data.number("insensitive") != 0; };
    CHECK(!off("GMeter") && !off("SuggestedGear"));
    f.press({menu::Key::Down, menu::Key::Down, menu::Key::Accept, menu::Key::Down, menu::Key::Accept});
    CHECK(list("Meter")->index() == 1 && off("GMeter") && off("SuggestedGear"));
    f.press({menu::Key::Accept, menu::Key::Up, menu::Key::Accept});
    CHECK(list("Meter")->index() == 0 && list("GMeter")->data.number("insensitive") == 0 && list("SuggestedGear")->data.number("insensitive") == 0);
    CHECK(f.clean());
}

// The Secret page's Special Tuner lists the program's tuners that have a car the player may take (getAllTunerList).
TEST(disc_spec_ii_secret_tuners) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    CHECK(f.boot_to_title());
    script::Vm& vm = f.rt->vm();
    const Value tuners = vm.call(vm.lookup("main::menu::MDatabase::getAllTunerList"), {});
    CHECK(tuners.items() && tuners.items()->size() > 50);
    if (tuners.items())
        for (const Value& t : *tuners.items()) CHECK(!t.to_string().empty() && t.to_string() != "nothing");
    CHECK(f.clean());
}
