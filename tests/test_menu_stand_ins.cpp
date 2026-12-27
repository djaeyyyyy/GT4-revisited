// The menus run on the program's own classes, not on stand-ins: long flows on each Gran Turismo 4 disc (the title,
// arcade to a race, Gran Turismo mode's places, the garage, a tune shop, the dealers, the licenses, saving and loading,
// the options, the replay theater), and every stand-in they reach must be one menu/stand_ins.cpp lists with its reason
// (docs/formats/script.md, "Stand-ins"). A check of script::StubMode itself is in test_vm.cpp.

#include "menu_run_flow.h"

#include "gt4r/menu/no_card.h"
#include "gt4r/menu/project.h"
#include "gt4r/menu/stand_ins.h"

#include <cstdio>
#include <filesystem>
#include <map>

namespace {

// The Korean disc's lists are Korea's (KR_carlist), whatever region the disc is read as.
std::string region_of(Disc& d) { return d.info().serial.rfind("SCKA", 0) == 0 ? "kr" : std::string(); }

// A widget of that name on the page shown.
bool has_widget(Flow& f, const std::string& name) {
    std::function<bool(const menu::LiveWidget&)> look = [&](const menu::LiveWidget& w) {
        if (w.name == name) return true;
        for (const auto& c : w.children)
            if (look(*c)) return true;
        return false;
    };
    return f.rt->current_page() && look(*f.rt->current_page());
}

// Back to Gran Turismo mode's map (cancel until it shows).
bool to_map(Flow& f) {
    for (int i = 0; i < 12 && !(f.page() == "TopRoot" && f.rt->open_pages().size() == 1); ++i) f.press({menu::Key::Cancel});
    if (f.page() != "TopRoot") std::printf("    (stays on %s)\n", f.page().c_str());
    return f.page() == "TopRoot";
}

// Back on the map: a project the menus went on to (a race, the photo shoot) is left at once for Gran Turismo mode again.
bool back(Flow& f) {
    // A menu project the menus asked for (the replay theater, the music's slide show) is run a little first.
    bool elsewhere = false;
    if (f.rt->finished() && !f.rt->race_request()) {
        const std::string next = f.rt->wanted_project();
        if (next != "gtmode" && f.rt->advance()) {
            elsewhere = true;
            f.rt->settle();
            std::printf("      %s: %s [%s]\n", next.empty() ? "(sequence)" : next.c_str(), f.page().c_str(), f.focus().c_str());
            f.press({menu::Key::Down, menu::Key::Accept, menu::Key::Cancel, menu::Key::Cancel, menu::Key::Cancel});
        }
    }
    if (elsewhere || f.rt->finished() || f.rt->open_pages().empty()) {
        f.rt->game().next_menu_project.clear();
        f.rt->start_project("gtmode");
        f.rt->settle();
    }
    return to_map(f);
}

// A place of the map opened, `keys` pressed there, and back.
void visit(Flow& f, const std::string& place, std::initializer_list<menu::Key> keys = {}) {
    if (f.page() != "TopRoot") return;
    f.map_focus(place);
    f.rt->settle();
    f.press({menu::Key::Accept});
    for (int i = 0; i < 60; ++i) f.rt->update();
    f.rt->settle();
    std::printf("    %s: %s [%s]", place.c_str(), f.page().c_str(), f.focus().c_str());
    f.press(keys);
    std::printf(" -> %s [%s]\n", f.rt->finished() ? ("project " + f.rt->wanted_project()).c_str() : f.page().c_str(), f.focus().c_str());
    back(f);
}

struct Inventory {
    std::map<std::string, u32> uses;
    void add(Flow& f) {
        for (const auto& [what, n] : f.rt->vm().stub_uses) uses[what] += n;
    }
};

// The flows on one disc; what they reached of stand-ins.
Inventory run_flows(Disc& disc) {
    Inventory inv;
    const std::string region = region_of(disc);
    {
        // The title, arcade, a single race asked for; strict (script::StubMode::Fail): a stand-in not on the list stops a script,
        // and the flow with it.
        struct Strict {
            script::StubMode was = script::stub_mode;
            Strict() { script::stub_mode = script::StubMode::Fail; }
            ~Strict() { script::stub_mode = was; }
        } strict;
        Flow f(disc, "US", {}, true, {}, region);
        f.rt->game().card.has_game_data = true, f.rt->game().username = "Player";
        f.rt->boot();
        f.rt->start_project(f.rt->first_project());
        f.rt->settle();
        if (f.page() == "MovieRoot") f.press({menu::Key::Start});
        CHECK(f.rt->finished() && f.rt->advance());
        f.rt->settle();
        // (the online public test's title comes up on Online, its network pages: Arcade is below it)
        if (test::online_test(disc) && f.focus() == "Online") f.press({menu::Key::Down});
        CHECK(f.page() == "TopRoot" && f.focus() == "Arcade");
        CHECK(has_widget(f, "Save")); // (the title's Save Game: the app's saves page without a console's card, runtime.cpp)
        for (int i = 0; i < 24 && !f.rt->race_request(); ++i) {
            const bool refused = f.page() == "ConfirmDialog"; // (a car the course does not take: the next one)
            f.press({menu::Key::Accept});
            if (refused && f.page() == "CarRoot") f.press({menu::Key::Right});
            if (f.rt->finished() && !f.rt->race_request()) f.rt->advance(), f.rt->settle();
        }
        CHECK(f.rt->race_request().has_value());
        CHECK(f.clean());
        inv.add(f);
    }
    {
        // Gran Turismo mode: a car bought, then each place of the map.
        Flow f(disc, "US", {}, true, {}, region);
        CHECK(f.gt_mode_with_a_car());
        for (const char* place : {"RealCircuit", "RoadTrack", "CityCourse", "DirtAndSnow", "DrivingPark", "PhotoTravel", "DealerJapan", "DealerKorea",
                                  "DealerUSA", "DealerGerman", "TunerCar", "UsedCarUSA", "UsedCarAsia", "UsedCarEU", "RaceAmerican", "RaceJapanese",
                                  "RaceEuropean", "BeginnerHall", "ProfessionalHall", "ExtremeHall", "PowerAndSpeed", "Rally", "Mission", "Endurance",
                                  "License", "ReplayTheater", "MusicTheater", "GTAuto"})
            visit(f, place, {menu::Key::Accept, menu::Key::Down, menu::Key::Accept});
        // The camera is connected and sees the T-shirt: the USA dealers offer Nike, whose page gives the Nike One 2022 once
        // nothing has been pressed for a while (EyetoyRoot's onGTShirtRecognized), and its OK goes back.
        if (f.page() == "TopRoot" && !test::spec_ii(disc)) { // (Spec II sells that car as any other: no camera page)
            f.map_focus("DealerUSA");
            f.press({menu::Key::Accept});
            CHECK(f.page() == "NationRoot" && f.focus_on("nike"));
            const int cars = f.rt->game().garage_count();
            f.press({menu::Key::Accept}); // "now checking USB Camera", then "USB Camera found"
            for (int i = 0; i < 4 && f.page() != "EyetoyRoot"; ++i) f.press({menu::Key::Accept});
            std::printf("    Nike: %s", f.page().c_str());
            CHECK(f.page() == "EyetoyRoot");
            for (int i = 0; i < 60 * 40 && f.focus() != "OK"; ++i) f.rt->update();
            std::printf(" [%s], %d cars\n", f.focus().c_str(), f.rt->game().garage_count());
            CHECK(f.focus() == "OK" && f.rt->game().garage_count() == cars + 1);
            f.press({menu::Key::Accept});
            to_map(f);
        }
        // The car's maker's tune shop: a part bought and fitted (its "now working" wait).
        if (f.page() == "TopRoot") {
            f.map_focus("DealerItaly");
            f.press({menu::Key::Accept});
            f.focus_on("alfaromeo");
            f.press({menu::Key::Accept});
            const bool tuner = f.focus_on("Tuner");
            f.press({menu::Key::Accept});
            std::printf("    tune shop%s: %s [%s]", tuner ? "" : " (not found)", f.page().c_str(), f.focus().c_str());
            for (int i = 0; i < 6; ++i) {
                if (f.focus() == "Cancel") f.press({menu::Key::Left}); // the dialog's buy
                f.press({menu::Key::Accept});
                for (int k = 0; k < 120; ++k) f.rt->update();
                f.rt->settle();
                std::printf(" -> %s [%s]", f.page().c_str(), f.focus().c_str());
            }
            std::printf("\n");
            back(f);
        }
        // Home's buttons: the garage, the photo lab, the diary, the status page, the options, the trade, saving.
        for (const char* item : {"Garage", "Labo", "Diary", "Status", "Option", "Trade", "Save"}) {
            if (f.page() != "TopRoot") break;
            f.map_focus("Home");
            f.press({menu::Key::Accept});
            const bool there = f.focus_on(item);
            f.press({menu::Key::Accept});
            std::printf("    Home %s%s: %s [%s]", item, there ? "" : " (not found)", f.page().c_str(), f.focus().c_str());
            f.press({menu::Key::Accept, menu::Key::Down, menu::Key::Accept});
            std::printf(" -> %s [%s]\n", f.rt->finished() ? ("project " + f.rt->wanted_project()).c_str() : f.page().c_str(), f.focus().c_str());
            back(f);
        }
        CHECK(f.clean());
        inv.add(f);
    }
    {
        // Without a console's card (menu/no_card.h), a first boot: the questions answered, the game's name entry, the title.
        const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-test-stand-ins";
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        Flow f(disc, "US", dir.string(), false, {}, region);
        f.rt->boot();
        f.rt->start_project(f.rt->first_project());
        for (int i = 0; i < 400 && f.page() != "EntryRoot" && f.page() != "LanguageRoot" && !f.rt->finished(); ++i) f.rt->update();
        f.rt->settle();
        // (the European disc asks for the language first: the one the page focuses, then the boot again)
        if (f.page() == "LanguageRoot") {
            f.press({menu::Key::Accept});
            for (int i = 0; i < 600 && f.page() != "EntryRoot"; ++i) {
                if (f.rt->finished()) f.rt->advance();
                f.rt->update();
            }
            f.rt->settle();
        }
        if (test::spec_ii(disc)) { // (its welcome and what the name is for, and its keys in another order)
            for (int i = 0; i < 4 && f.page() == "ConfirmDialog"; ++i) f.press({menu::Key::Accept});
            CHECK(f.focus_on("key_1_8"));
            f.press({menu::Key::Accept});
            CHECK(f.focus_on("key_enter"));
            f.press({menu::Key::Accept});
        } else {
            std::printf("    no card: %s [%s]", f.page().c_str(), f.focus().c_str());
            for (menu::Key k : {menu::Key::Up, menu::Key::Left, menu::Key::Accept, menu::Key::Right, menu::Key::Down}) {
                f.press({k});
                std::printf(" -> %s [%s]", f.page().c_str(), f.focus().c_str());
            }
            for (int i = 0; i < 8 && f.focus() != "key_enter"; ++i) f.press({menu::Key::Right});
            f.press({menu::Key::Accept});
            std::printf(" => %s [%s]", f.page().c_str(), f.focus().c_str());
        }
        f.press({menu::Key::Accept});
        for (int i = 0; i < 40 && !f.rt->finished() && f.page() != "MovieRoot"; ++i) f.rt->settle(), f.press({menu::Key::Accept});
        if (f.page() == "MovieRoot") f.press({menu::Key::Start});
        if (f.rt->finished()) f.rt->advance(), f.rt->settle();
        std::printf(" => %s [%s] (%s)\n", f.page().c_str(), f.focus().c_str(), f.rt->game().username.c_str());
        CHECK(f.page() == "TopRoot" && f.rt->game().valid_game_data);
        CHECK(f.clean());
        inv.add(f);
        std::filesystem::remove_all(dir);
    }
    return inv;
}

} // namespace

TEST(disc_menu_reaches_only_known_stand_ins) {
    bool any = false;
    for (const auto& d : test::discs()) {
        if (d->info().game != Game::GT4) continue;
        any = true;
        std::printf("  %s (%s)\n", d->info().serial.c_str(), d->info().region.c_str());
        const Inventory inv = run_flows(*d);
        for (const auto& [what, n] : inv.uses) {
            const menu::KnownStandIn* k = menu::known_stand_in(what);
            std::printf("    %s %5u  %s\n", k ? "known" : "NEW  ", n, what.c_str());
            CHECK(k != nullptr);
        }
    }
    if (!any) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
}

// The script names our side is keyed on (docs/formats/script.md, "Where our side names the scripts"): each is on every Gran
// Turismo 4 disc, so none of those places is passed over on one of them. The projects' modules and functions by path, and the
// texts the answers without a card (menu/no_card.h) are keyed on.
TEST(disc_menu_script_names_we_use_are_on_each_disc) {
    static const struct {
        const char* project;
        std::initializer_list<const char*> paths;
    } kNames[] = {
        {"boot", {"BootProject::CheckRoot", "BootProject::EntryRoot", "BootProject::ExplainRoot", "BootProject::MovieRoot", "StartProject"}},
        {"arcade",
         {"ArcadeProject::TopRoot", "ArcadeProject::GameRoot", "ArcadeProject::GameRoot::set_enemy_cars", "ArcadeProject::GameRoot::current_game",
          "ArcadeProject::CourseRoot::current_crs", "ArcadeProject::CarRoot::current_car", "ArcadeProject::CarRoot::current_col",
          "ArcadeProject::MakerData", "ArcadeProject::MakerRoot"}},
        {"gtmode",
         {"GTmodeProject::TopRoot", "GTmodeProject::HomeRoot", "GTmodeProject::StatusRoot", "GTmodeProject::NationData", "GTmodeProject::DealerData",
          "GTmodeProject::TuningApplyRoot", "GTmodeProject::TuningApplyRoot::getPartsCondition", "GTmodeProject::TuningApplyRoot::set_parts_consistent",
          "GTmodeProject::openProgressDialog", "GTmodeProject::setProgress", "GTmodeProject::closeProgressDialog", "GTmodeProject::getPartsShopName",
          "GTmodeProject::getPartsName", "GTmodeProject::getViolatedRegulatoin", "GTmodeProject::getRaceEventRecordStatistics",
          "GTmodeProject::EventData::AllEvents", "GTmodeProject::EventData::PhotoStageList", "GTmodeProject::getEventLevelByRaceCode",
          "GTmodeProject::EventCourseRoot::last_select_race", "GTmodeProject::CourseEntryRoot",
          "GTmodeProject::isChampionship", "GTmodeProject::extractSubRaceCode", "GTmodeProject::wonRace", "GTmodeProject::PresentData",
          "GTmodeProject::PresentData::condition_carlist", "GTmodeProject::PresentRoot::makeColumn"}},
        {"labomode", {"LaboModeProject::ReplayTheaterRoot"}},
        {"option", {"OptionProject::KeyconfigRoot", "OptionProject::KeyconfigRoot::port", "OptionProject::KeyconfigRoot::peripheral",
                    "OptionProject::ControllerRoot", "OptionProject::SteeringRoot"}},
    };
    bool any = false;
    for (const auto& d : test::discs()) {
        if (d->info().game != Game::GT4) continue;
        any = true;
        Flow f(*d, "US", {}, true, {}, region_of(*d));
        f.rt->boot();
        std::map<std::pair<std::string, std::string>, bool> texts; // the answers' texts, found in some project
        for (const auto& [page, key] : menu::card_answer_keys()) texts[{page, key}] = false;
        for (const auto& p : kNames) {
            f.rt->start_project(p.project);
            f.rt->settle();
            for (const char* path : p.paths) {
                // Defined: a static the scripts leave nil is there too.
                const std::string whole = path;
                // (the online public test's own names where ours ask for another first: car_database.cpp, screen_quick_race.cpp)
                static const std::map<std::string, std::string> kOnlineTest = {
                    {"GTmodeProject::getViolatedRegulatoin", "GTmodeProject::getViolatedRegulation"},
                    {"ArcadeProject::CarRoot::current_col", "ArcadeProject::CarRoot::last_color_index"},
                };
                const auto has = [&](const std::string& w) {
                    const std::string u = w.rfind("::") == std::string::npos ? std::string() : w.substr(0, w.rfind("::"));
                    const std::shared_ptr<script::Module> m = u.empty() ? f.rt->vm().root() : f.rt->vm().lookup(u).as<script::Module>();
                    return !f.rt->vm().lookup(w).is_nil() || (m && m->find(w.substr(u.empty() ? 0 : u.size() + 2)));
                };
                const auto alt = kOnlineTest.find(whole);
                const bool there = has(whole) || (test::online_test(*d) && alt != kOnlineTest.end() && has(alt->second));
                if (!there) std::printf("  %s: no %s\n", d->info().serial.c_str(), path);
                CHECK(there);
            }
            if (const menu::Project* project = f.rt->project())
                for (auto& [k, found] : texts)
                    if (const std::string* t = project->text().find(k.first, k.second); t && !t->empty()) found = true;
        }
        for (const auto& [k, found] : texts) {
            if (found) continue;
            // Japan's disc has no second "different card, retry?" (its answer is never asked for there).
            const bool known = d->info().region == "jp" && k.second == "different_card_retry?_2";
            std::printf("  %s: no text %s / %s%s\n", d->info().serial.c_str(), k.first.c_str(), k.second.c_str(), known ? " (known)" : "");
            CHECK(known);
        }
    }
    if (!any) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
}
