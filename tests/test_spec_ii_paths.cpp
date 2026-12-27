// Gran Turismo 4 Spec II's own script functions, each reached the way a player reaches it, on a played game: the Quick Menu, the
// Spec II Settings pages, the Event Synthesizer's setup, the garage's sorts, the car pages' buttons and the event pages' windows
// (docs/formats/spec_ii.md). The scripts' coverage (GT4R_VM_COVERAGE, `gt4tool script-coverage`) found these paths run by no
// other test.

#include "menu_run_flow.h"

#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/menu/game_progress.h"
#include "gt4r/menu/runtime_internal.h"
#include "gt4r/menu/stand_ins.h"

#include <cstdio>
#include <filesystem>
#include <functional>
#include <set>

namespace fs = std::filesystem;
using script::Value;

namespace {

// A game played forward once per run (menu::default_progress_plan: every license, the Beginner and Professional halls, cars),
// kept on a card in a folder of its own. Empty when it could not be made.
const fs::path& played_card(Disc& d) {
    static fs::path made;
    static bool tried = false;
    if (tried) return made;
    tried = true;
    const fs::path dir = fs::temp_directory_path() / "gt4r-spec-ii-paths-card";
    fs::remove_all(dir);
    fs::create_directories(dir);
    {
        Flow f(d, "US", dir.string());
        menu::ProgressPlan plan = menu::default_progress_plan(*f.rt);
        const menu::ProgressReport r = menu::play_progress(*f.rt, plan);
        if (!r.ok) {
            std::printf("  the played game: %s\n", r.error.c_str());
            return made;
        }
    }
    made = dir;
    return made;
}

// A copy of the played card in a folder of the test's own, and the menus on it.
struct Played {
    fs::path dir;
    std::unique_ptr<Flow> flow;
    Played(Disc& d, const std::string& name) {
        const fs::path& card = played_card(d);
        if (card.empty()) return;
        dir = fs::temp_directory_path() / ("gt4r-spec-ii-paths-" + name);
        fs::remove_all(dir);
        fs::create_directories(dir);
        fs::copy(card / "memorycard", dir / "memorycard", fs::copy_options::recursive);
        flow = std::make_unique<Flow>(d, "US", dir.string());
    }
    ~Played() {
        flow.reset();
        std::error_code ec;
        if (!dir.empty()) fs::remove_all(dir, ec);
    }
    explicit operator bool() const { return flow != nullptr; }
    Flow& f() { return *flow; }
};

// From power on with the played card to Gran Turismo mode's map: one key past the start (the card loads, the game goes into
// Gran Turismo mode), its presents taken.
bool to_map(Flow& f) {
    f.rt->boot();
    f.rt->start_project(f.rt->first_project());
    f.rt->settle();
    for (int i = 0; i < 6 && !f.rt->finished(); ++i) f.press({f.page() == "MovieRoot" ? menu::Key::Start : menu::Key::Accept});
    if (f.rt->wanted_project() != "gtmode") return false;
    f.rt->start_project("gtmode");
    f.rt->settle();
    for (int n = 0; n < 200 && f.page() != "TopRoot"; ++n) {
        if (f.page() == "PresentRoot") {
            f.frames(900);
            f.rt->settle();
            f.press({menu::Key::Accept});
        } else f.press({f.page() == "ConfirmDialog" ? menu::Key::Accept : menu::Key::Cancel});
    }
    return f.page() == "TopRoot";
}

// The stand-ins a flow reached that are not on the known list (menu/stand_ins.h).
int unknown_stand_ins(Flow& f, const std::string& where) {
    int n = 0;
    for (const auto& [what, uses] : f.rt->vm().stub_uses)
        if (!menu::known_stand_in(what)) ++n, std::printf("  %s: stand-in %s (%u)\n", where.c_str(), what.c_str(), uses);
    return n;
}

std::string pages(Flow& f) {
    std::string out;
    for (const auto& p : f.rt->open_pages()) out += (out.empty() ? "" : " > ") + p->name;
    return out;
}

// The first widget named `name` inside the open page `page`, depth first.
menu::LiveWidget* widget_in(Flow& f, const std::string& page, const std::string& name) {
    std::function<menu::LiveWidget*(menu::LiveWidget&)> find = [&](menu::LiveWidget& w) -> menu::LiveWidget* {
        if (w.name == name) return &w;
        for (const auto& c : w.children)
            if (menu::LiveWidget* at = find(*c)) return at;
        return nullptr;
    };
    for (const auto& p : f.rt->open_pages())
        if (p->name == page) return find(*p);
    return nullptr;
}

// The widget `path` ("Pane/Buttons/OK") of the page shown, focused.
bool focus_path(Flow& f, const std::string& path) {
    menu::LiveWidget* page = f.rt->current_page();
    if (!page) return false;
    std::shared_ptr<menu::LiveWidget> at = page->self();
    size_t from = 0;
    for (;;) {
        const size_t slash = path.find('/', from);
        const std::string part = path.substr(from, slash == std::string::npos ? std::string::npos : slash - from);
        std::function<std::shared_ptr<menu::LiveWidget>(const std::shared_ptr<menu::LiveWidget>&)> look =
            [&](const std::shared_ptr<menu::LiveWidget>& w) -> std::shared_ptr<menu::LiveWidget> {
            if (w != at && w->name == part) return w;
            for (const auto& c : w->children)
                if (auto x = look(c)) return x;
            return nullptr;
        };
        at = look(at);
        if (!at) return false;
        if (slash == std::string::npos) break;
        from = slash + 1;
    }
    f.rt->set_focus(*page, at);
    f.rt->settle();
    return true;
}

std::string settings_text(Flow& f) { return f.rt->game().option_text("entrance_addr"); }

// The name of the focused widget's parent ("Randomizer" for a setting's option menu).
std::string focus_parent(Flow& f) {
    const menu::LiveWidget* w = f.rt->focused();
    const auto up = w ? w->parent.lock() : nullptr;
    return up ? up->name : std::string();
}

} // namespace

// The Quick Menu (SELECT on the map) opens on Cancel; GT World and Cancel close it, Home opens the home page, Car Settings and Options
// leave for their projects, Event Halls lists the nine halls and each opens its page.
TEST(disc_spec_ii_quick_menu_items) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    struct Item {
        const char* name;
        const char* pages; // after it, "" when the project finished
        const char* next;  // the project asked for
    };
    for (const Item& item : {Item{"Close", "TopRoot", ""}, Item{"Map", "TopRoot", ""}, Item{"Home", "HomeRoot", ""},
                             Item{"Setting", "", "setting"}, Item{"Option", "", "option"}}) {
        Played p(*disc, std::string("quick-") + item.name);
        if (!p) { CHECK(false); return; }
        Flow& f = p.f();
        CHECK(to_map(f));
        f.press({menu::Key::Select});
        CHECK(pages(f) == "TopRoot > QuickMenuPopup" && f.focus() == "Close");
        CHECK(focus_path(f, std::string("Pane/") + item.name));
        f.press({menu::Key::Accept});
        f.frames(60);
        f.rt->settle();
        const std::string got = f.rt->finished() ? std::string() : pages(f);
        if (got != item.pages) std::printf("  %s: %s\n", item.name, got.c_str());
        CHECK(got == item.pages);
        if (*item.next) CHECK(f.rt->finished() && f.rt->wanted_project() == item.next);
        CHECK(f.clean() && unknown_stand_ins(f, item.name) == 0);
    }
    // Event Halls: the halls in the order of the window, each to its page.
    const std::pair<const char*, const char*> halls[] = {
        {"Beginner", "EventHallRoot"}, {"Professional", "EventHallRoot"}, {"Extreme", "EventHallRoot"}, {"Endurance", "EventHallRoot"},
        {"American", "EventHallRoot"}, {"European", "EventHallRoot"},     {"Japanese", "EventHallRoot"}, {"Rally", "EventHallRoot"},
        {"Mission", "MissionRoot"}};
    for (const auto& [hall, page] : halls) {
        Played p(*disc, std::string("hall-") + hall);
        if (!p) { CHECK(false); return; }
        Flow& f = p.f();
        CHECK(to_map(f));
        f.press({menu::Key::Select});
        CHECK(focus_path(f, "Pane/EventHall"));
        f.press({menu::Key::Accept});
        CHECK(pages(f) == "TopRoot > QuickMenuPopup > EventHallPopup" && f.focus() == "Close");
        CHECK(focus_path(f, std::string("Pane/") + hall));
        f.press({menu::Key::Accept});
        f.frames(60);
        f.rt->settle();
        // (a hall the game does not open yet shows a notice over its page)
        std::string got = f.page();
        if (got == "ConfirmDialog" || got == "EventInfoDialog") got = f.rt->open_pages().front()->name;
        if (got != page) std::printf("  %s: %s\n", hall, pages(f).c_str());
        CHECK(got == page);
        CHECK(f.clean() && unknown_stand_ins(f, hall) == 0);
    }
}

// Spec II Settings (START on the map): every setting turned once with Right, OK keeps the text the page made, Cancel leaves the
// one before. The same page of Options keeps the randomizers alone.
TEST(disc_spec_ii_settings_pages_kept) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    std::string kept;
    for (const bool ok : {true, false}) {
        Played p(*disc, ok ? "settings-ok" : "settings-cancel");
        if (!p) { CHECK(false); return; }
        Flow& f = p.f();
        CHECK(to_map(f));
        const std::string before = settings_text(f);
        f.press({menu::Key::Start});
        CHECK(pages(f) == "TopRoot > SpecIISettingRoot" && f.focus() == "OptionMenu");
        std::set<std::string> seen;
        // (an option menu opens its list on Cross; Down takes the next row, Cross keeps it)
        for (int i = 0; i < 16 && focus_parent(f) != "Buttons" && seen.insert(focus_parent(f)).second; ++i)
            f.press({menu::Key::Accept, menu::Key::Down, menu::Key::Accept, menu::Key::Down});
        CHECK(seen.size() >= 10);
        CHECK(focus_path(f, ok ? "Pane/Buttons/OK" : "Pane/Buttons/Cancel"));
        f.press({menu::Key::Accept});
        f.frames(30);
        f.rt->settle();
        CHECK(pages(f) == "TopRoot");
        const std::string after = settings_text(f);
        std::printf("  %s: \"%s\" -> \"%s\"\n", ok ? "OK" : "Cancel", before.c_str(), after.c_str());
        if (ok) {
            CHECK(after != before);
            kept = after;
        } else CHECK(after == before);
        CHECK(f.clean() && unknown_stand_ins(f, ok ? "settings OK" : "settings Cancel") == 0);
    }
    // Options' tile of the same name: the two randomizers.
    for (const bool ok : {true, false}) {
        Played p(*disc, ok ? "options-ok" : "options-cancel");
        if (!p) { CHECK(false); return; }
        Flow& f = p.f();
        CHECK(to_map(f));
        const std::string before = settings_text(f);
        f.press({menu::Key::Select});
        CHECK(focus_path(f, "Pane/Option"));
        f.press({menu::Key::Accept});
        CHECK(f.rt->finished() && f.rt->wanted_project() == "option" && f.rt->advance());
        f.rt->settle();
        // (the tiles are numbered by what shows: the Spec II group's Settings tile is the last tile named Settings)
        std::shared_ptr<menu::LiveWidget> tile;
        std::function<void(const std::shared_ptr<menu::LiveWidget>&)> look = [&](const std::shared_ptr<menu::LiveWidget>& w) {
            if (w->name.rfind("Item", 0) == 0 && w->child("label") && w->child("label")->data.text("text") == "Settings") tile = w;
            for (const auto& c : w->children) look(c);
        };
        if (f.rt->current_page()) look(f.rt->current_page()->self());
        CHECK(f.page() == "OptionRoot" && tile);
        if (tile) f.rt->set_focus(*f.rt->current_page(), tile), f.rt->settle();
        f.press({menu::Key::Accept});
        if (f.page() != "SpecIISettingRoot") std::printf("  Options: %s [%s]\n", pages(f).c_str(), f.focus().c_str());
        CHECK(f.page() == "SpecIISettingRoot");
        f.press({menu::Key::Accept, menu::Key::Down, menu::Key::Accept, menu::Key::Down, menu::Key::Accept, menu::Key::Down, menu::Key::Accept});
        CHECK(focus_path(f, ok ? "Pane/Buttons/OK" : "Pane/Buttons/Cancel"));
        f.press({menu::Key::Accept});
        CHECK(f.page() == "OptionRoot");
        const std::string after = settings_text(f);
        std::printf("  Options %s: \"%s\" -> \"%s\"\n", ok ? "OK" : "Cancel", before.c_str(), after.c_str());
        CHECK(ok ? after != before : after == before);
        CHECK(f.clean() && unknown_stand_ins(f, "options") == 0);
    }
}

// The Event Synthesizer (its place on the map): the setup window's difficulty, laps and Multi-Category, OK asks for a race of the
// event row eventgen_0000 with the car driven.
TEST(disc_spec_ii_event_synthesizer_setup) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Played p(*disc, "synth");
    if (!p) { CHECK(false); return; }
    Flow& f = p.f();
    CHECK(to_map(f));
    f.map_focus("EventGen");
    f.press({menu::Key::Accept});
    CHECK(pages(f) == "TopRoot > SettingPopup" && focus_parent(f) == "Difficulty");
    // Each slider opens with Cross, Right moves it, Cross keeps it.
    menu::LiveWidget* laps = widget_in(f, "SettingPopup", "Laps");
    menu::LiveWidget* laps_bar = laps ? laps->child("slider").get() : nullptr;
    CHECK(laps_bar != nullptr);
    const int laps_before = laps_bar ? laps_bar->index() : 0;
    f.press({menu::Key::Accept, menu::Key::Right, menu::Key::Accept, menu::Key::Down});
    CHECK(focus_parent(f) == "Laps");
    f.press({menu::Key::Accept, menu::Key::Right, menu::Key::Right, menu::Key::Accept});
    CHECK(laps_bar && laps_bar->index() == laps_before + 2);
    std::printf("  laps slider %d -> %d\n", laps_before, laps_bar ? laps_bar->index() : -1);
    f.press({menu::Key::Down, menu::Key::Right, menu::Key::Down});
    CHECK(f.rt->focused() && f.rt->focused()->name == "OK");
    f.press({menu::Key::Accept});
    const std::optional<menu::RaceRequest> race = f.rt->race_request();
    CHECK(f.rt->finished() && race && race->race == "eventgen_0000" && race->sequence == "solo_event");
    // The laps go to Spec II's lap switch (overrideLaps), which the race takes over its own.
    const int laps_set = f.rt->game().spec_ii.laps;
    CHECK(laps_set > 0);
    if (race) std::printf("  %s: %s at %s, %d laps\n", race->race.c_str(), race->car.c_str(), race->course.c_str(), laps_set);
    CHECK(f.clean() && unknown_stand_ins(f, "synth") == 0);
}

namespace {

// The Beginner hall's first event (the Sunday Cup) with its window open.
bool sunday_cup_window(Flow& f) {
    f.map_focus("BeginnerHall");
    f.press({menu::Key::Accept});
    for (int i = 0; i < 6 && f.page() != "EventInfoDialog"; ++i) f.press({menu::Key::Accept});
    return f.page() == "EventInfoDialog";
}

} // namespace

// The event's window: Garage opens the garage, a car taken there comes back to the window; Select opens and shuts its list of
// cars; R1 passes the regulations of an event
// won; Typical Opponents opens its list and Close shuts it; R1 on the race's step opens the race length (x1 to x10), OK asks to go on.
TEST(disc_spec_ii_event_window_paths) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    {
        Played p(*disc, "event-garage");
        if (!p) { CHECK(false); return; }
        Flow& f = p.f();
        CHECK(to_map(f) && sunday_cup_window(f));
        CHECK(focus_path(f, "Pane/Buttons/Garage"));
        f.press({menu::Key::Accept});
        CHECK(f.page() == "GarageRoot");
        CHECK(f.focus_on("Cars"));
        f.press({menu::Key::Accept});
        CHECK(pages(f) == "EventHallRoot > EventInfoDialog");
        CHECK(f.clean() && unknown_stand_ins(f, "event garage") == 0);
    }
    Played p(*disc, "event-length");
    if (!p) { CHECK(false); return; }
    Flow& f = p.f();
    CHECK(to_map(f) && sunday_cup_window(f));
    // Select opens the window's list of cars that may enter, and shuts it again.
    const auto expanded = [&] { return f.rt->vm().lookup("GTmodeProject::EventInfoDialog::list_expanded").truthy(); };
    const bool shut = expanded();
    f.press({menu::Key::Select});
    const bool opened = expanded();
    f.press({menu::Key::Select});
    std::printf("  car list expanded: %d, Select %d, Select %d\n", shut, opened, expanded());
    CHECK(opened != shut && expanded() == shut && f.page() == "EventInfoDialog");
    f.press({menu::Key::R1});
    CHECK(f.page() == "EventCourseRoot");
    CHECK(f.focus_on("TypicalOpponents"));
    f.press({menu::Key::Accept});
    CHECK(pages(f) == "EventCourseRoot > TypicalOpponentsPopup" && f.focus() == "Close");
    f.press({menu::Key::Accept});
    CHECK(pages(f) == "EventCourseRoot");
    f.press({menu::Key::Accept}); // the race: its steps
    CHECK(f.focus() == "ModeItem");
    f.press({menu::Key::R1});
    CHECK(pages(f) == "EventCourseRoot > SettingPopup" && focus_parent(f) == "LengthMult");
    // The slider opens with Cross, Right moves it, Cross keeps it; the event page's lap line follows.
    menu::LiveWidget* spec = widget_in(f, "EventCourseRoot", "spec");
    const std::string laps_before = spec ? spec->data.text("text") : std::string();
    f.press({menu::Key::Accept, menu::Key::Right, menu::Key::Right, menu::Key::Accept});
    const std::string laps_after = spec ? spec->data.text("text") : std::string();
    std::printf("  event page: \"%s\" -> \"%s\"\n", laps_before.c_str(), laps_after.c_str());
    CHECK(!laps_after.empty() && laps_after != laps_before);
    f.press({menu::Key::Down});
    CHECK(f.focus() == "OK");
    f.press({menu::Key::Accept});
    CHECK(pages(f) == "EventCourseRoot > SettingPopup > ConfirmDialog");
    CHECK(f.clean() && unknown_stand_ins(f, "event length") == 0);
}

// The garage: its column buttons and the two sort menus (length, displacement, engine type and the others); a car's page: Description
// opens the car's text and Close shuts it, Assessment asks to sell, Change rides the car.
TEST(disc_spec_ii_garage_and_car_pages) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    const auto to_garage = [](Flow& f) {
        f.map_focus("Home");
        f.press({menu::Key::Accept});
        if (!f.focus_on("Garage")) return false;
        f.press({menu::Key::Accept});
        return f.page() == "GarageRoot";
    };
    {
        Played p(*disc, "garage-sort");
        if (!p) { CHECK(false); return; }
        Flow& f = p.f();
        CHECK(to_map(f) && to_garage(f));
        for (const char* column : {"ButtonColor", "ButtonYear", "ButtonName", "ButtonItem0", "ButtonItem1"}) {
            CHECK(f.focus_on(column));
            f.press({menu::Key::Accept});
        }
        for (const char* menu_name : {"SortMenu0", "SortMenu1"}) {
            CHECK(f.focus_on(menu_name));
            f.press({menu::Key::Accept, menu::Key::Down, menu::Key::Down, menu::Key::Accept});
        }
        CHECK(f.page() == "GarageRoot" && f.clean() && unknown_stand_ins(f, "garage") == 0);
    }
    for (const char* button : {"Description", "Assessment", "Change"}) {
        Played p(*disc, std::string("car-") + button);
        if (!p) { CHECK(false); return; }
        Flow& f = p.f();
        CHECK(to_map(f) && to_garage(f) && f.focus_on("Cars"));
        f.press({menu::Key::Accept});
        CHECK(f.page() == "CarViewRoot");
        CHECK(focus_path(f, std::string("Pane/") + button));
        f.press({menu::Key::Accept});
        const std::string b = button;
        if (b == "Description") {
            CHECK(pages(f) == "CarViewRoot > DescriptionPopup");
            f.press({menu::Key::Accept});
            CHECK(pages(f) == "CarViewRoot");
        } else if (b == "Assessment") {
            CHECK(pages(f) == "CarViewRoot > BuyCarDialog");
        } else {
            CHECK(f.page() == "GarageRoot");
        }
        CHECK(f.clean() && unknown_stand_ins(f, button) == 0);
    }
}

// Power and Speed's Las Vegas has the Event Synthesizer's race: its setup window, OK asks for a race of the event rows.
TEST(disc_spec_ii_las_vegas_race_event) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Played p(*disc, "vegas");
    if (!p) { CHECK(false); return; }
    Flow& f = p.f();
    CHECK(to_map(f));
    f.map_focus("PowerAndSpeed");
    f.press({menu::Key::Accept});
    CHECK(f.page() == "CourseEntryRoot");
    f.press({menu::Key::Right, menu::Key::Accept}); // (Las Vegas, second)
    CHECK(f.focus_on("RaceEvent"));
    f.press({menu::Key::Accept});
    CHECK(pages(f) == "CourseEntryRoot > SettingPopup");
    CHECK(f.focus_on("OK"));
    f.press({menu::Key::Accept});
    const std::optional<menu::RaceRequest> race = f.rt->race_request();
    CHECK(f.rt->finished() && race && race->course == "lasvegas" && race->race.rfind("eventgen", 0) == 0);
    if (race) std::printf("  %s %s: %s at %s, %d cars\n", race->sequence.c_str(), race->race.c_str(), race->car.c_str(), race->course.c_str(), race->max_entry);
    CHECK(f.clean() && unknown_stand_ins(f, "vegas") == 0);
}

// An Event Synthesizer race won: its prize page works the prize out from the course's length, the laps and the place.
TEST(disc_spec_ii_event_synthesizer_prize) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Played p(*disc, "synth-prize");
    if (!p) { CHECK(false); return; }
    Flow& f = p.f();
    CHECK(to_map(f));
    f.map_focus("EventGen");
    f.press({menu::Key::Accept});
    CHECK(f.focus_on("OK"));
    f.press({menu::Key::Accept});
    const std::optional<menu::RaceRequest> race = f.rt->race_request();
    CHECK(race && race->race == "eventgen_0000");
    if (!race) return;
    const s64 before = f.rt->game().money;
    Sequence s(f, *race);
    s.fill();
    CHECK(s.menus({menu::Key::Accept}) == "COMMAND_START");
    const s64 paid = s.ran(s.result(0));
    // The race's menus again, with the course's length as a race sets it (the road's lap, whole metres): the prize page shows
    // the prize and counts it into the credits (its OK shows), then the results page.
    float lap = 0;
    if (const gt3r::Volume::Entry* e = disc->volume().find("crs/" + race->course)) {
        const Bytes data = disc->volume().read(*e);
        lap = course::Runway::parse(course::CourseFile::parse(data).section(data, course::kSlotRunway)).length;
    }
    CHECK(lap > 0);
    s.work().set("CourseLength", s32(lap));
    f.rt->start_project(s.project);
    f.rt->settle();
    CHECK(f.page() == "PrizeRoot");
    const std::string shown = f.text_of("Prize");
    for (int i = 0; i < 8000 && f.page() == "PrizeRoot" && !(f.rt->current_page()->child("OK") && f.rt->current_page()->child("OK")->visible() && f.focus() == "OK"); ++i)
        f.rt->update();
    f.rt->settle();
    f.press({menu::Key::Accept});
    CHECK(f.page() == "AfterRoot");
    const s64 won = f.rt->game().money - before;
    std::printf("  %s, %.1f m a lap: race prize %lld, shown %s, credited %lld\n", race->course.c_str(), lap, static_cast<long long>(paid),
                shown.c_str(), static_cast<long long>(won));
    // The amount shown first is the amount credited (the race's own prize, the row's, is not shown).
    std::string digits;
    for (char c : shown)
        if (c >= '0' && c <= '9') digits += c;
    CHECK(!digits.empty() && std::stoll(digits) == won);
    CHECK(f.rt->game().money > before);
    CHECK(f.clean() && unknown_stand_ins(f, "synth prize") == 0);
}

// A license test and a driving mission started from their pages ask for their races.
TEST(disc_spec_ii_license_and_mission_start) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    for (const char* place : {"License", "Mission"}) {
        Played p(*disc, std::string("start-") + place);
        if (!p) { CHECK(false); return; }
        Flow& f = p.f();
        CHECK(to_map(f));
        f.map_focus(place);
        for (int i = 0; i < 6 && !f.rt->finished(); ++i) f.press({menu::Key::Accept});
        const std::optional<menu::RaceRequest> race = f.rt->race_request();
        CHECK(race && race->sequence == (std::string(place) == "License" ? "license" : "mission"));
        if (race) std::printf("  %s: %s %s at %s\n", place, race->sequence.c_str(), race->race.c_str(), race->course.c_str());
        CHECK(f.clean() && unknown_stand_ins(f, place) == 0);
    }
}

namespace {

// Options from the map's Quick Menu, on the front page.
bool options_from_map(Flow& f) {
    if (!to_map(f)) return false;
    f.press({menu::Key::Select});
    if (!focus_path(f, "Pane/Option")) return false;
    f.press({menu::Key::Accept});
    if (!f.rt->finished() || f.rt->wanted_project() != "option" || !f.rt->advance()) return false;
    f.rt->settle();
    return f.page() == "OptionRoot";
}

// The front page's tiles, in order (the page makes them again each time it opens).
std::vector<std::shared_ptr<menu::LiveWidget>> option_tiles(Flow& f) {
    std::vector<std::shared_ptr<menu::LiveWidget>> out;
    if (f.page() != "OptionRoot") return out;
    for (const auto& w : f.rt->current_page()->child("ScrollWindow")->child("clip")->child("space")->children)
        if (w->name.rfind("Item", 0) == 0) out.push_back(w);
    return out;
}

} // namespace

// Options' pages left with their Cancel button, then kept with OK: each page's apply runs and the front page comes back; the
// Screen page's settings changed and left with Cancel. (Arcade's Cancel runs the handler given last: the Screen page's file
// gives that button one too.)
TEST(disc_spec_ii_option_pages_ok) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Played p(*disc, "option-pages");
    if (!p) { CHECK(false); return; }
    Flow& f = p.f();
    CHECK(options_from_map(f));
    std::set<std::string> kept;
    const size_t count = option_tiles(f).size();
    for (size_t i = 0; i < count && f.page() == "OptionRoot"; ++i) {
        const auto tiles = option_tiles(f);
        if (i >= tiles.size()) break;
        f.rt->set_focus(*f.rt->current_page(), tiles[i]);
        f.rt->settle();
        f.press({menu::Key::Accept});
        const std::string page = f.page();
        if (page == "OptionRoot" || f.rt->finished()) continue;
        if (page == "ScreenRoot") {
            // Wide and HiVision: their lists open with Cross, Down picks the next, Cross keeps; the sliders: Cross, Right, Cross.
            for (const char* row : {"Wide", "HiVision"})
                if (menu::LiveWidget* w = widget_in(f, page, row); w && w->child("OptionMenu") && w->child("OptionMenu")->visible()) {
                    f.rt->set_focus(*f.rt->current_page(), w->child("OptionMenu")), f.rt->settle();
                    f.press({menu::Key::Accept, menu::Key::Down, menu::Key::Accept});
                    if (f.page() == "ConfirmDialog") f.press({menu::Key::Accept}); // (the new screen mode kept)
                    std::printf("  Screen %s: %s [%s]\n", row, pages(f).c_str(), f.focus().c_str());
                }
            for (const char* row : {"Vertical", "Horizontal"})
                if (menu::LiveWidget* w = widget_in(f, page, row); w && w->child("slider")) {
                    f.rt->set_focus(*f.rt->current_page(), w->child("slider")), f.rt->settle();
                    f.press({menu::Key::Accept, menu::Key::Right, menu::Key::Accept});
                    std::printf("  Screen %s: %s [%s]\n", row, pages(f).c_str(), f.focus().c_str());
                }
            CHECK(focus_path(f, "Pane/Buttons/Cancel"));
            f.press({menu::Key::Accept});
            CHECK(f.page() == "OptionRoot");
            if (f.page() != "OptionRoot" || option_tiles(f).size() <= i) break;
            f.rt->set_focus(*f.rt->current_page(), option_tiles(f)[i]), f.rt->settle();
            f.press({menu::Key::Accept});
            CHECK(f.page() == "ScreenRoot");
        }
        // The page's Cancel button first: the front page comes back; then the page again.
        if (page != "ScreenRoot" && focus_path(f, "Pane/Buttons/Cancel")) {
            f.press({menu::Key::Accept});
            for (int k = 0; k < 3 && f.page() == "ConfirmDialog"; ++k) f.press({menu::Key::Accept});
            CHECK(f.page() == "OptionRoot");
            if (f.page() != "OptionRoot" || option_tiles(f).size() <= i) break;
            f.rt->set_focus(*f.rt->current_page(), option_tiles(f)[i]), f.rt->settle();
            f.press({menu::Key::Accept});
            CHECK(f.page() == page);
        }
        const bool ok = focus_path(f, "Pane/Buttons/OK") || focus_path(f, "Pane/Buttons/CancelOK/Yes") || focus_path(f, "OK");
        if (!ok) {
            std::printf("  %s: no OK\n", page.c_str());
            for (int k = 0; k < 3 && f.page() != "OptionRoot"; ++k) f.press({menu::Key::Cancel});
            continue;
        }
        f.press({menu::Key::Accept});
        for (int k = 0; k < 3 && f.page() == "ConfirmDialog"; ++k) f.press({menu::Key::Accept});
        if (f.page() != "OptionRoot") std::printf("  %s OK: %s [%s]\n", page.c_str(), pages(f).c_str(), f.focus().c_str());
        for (int k = 0; k < 3 && f.page() != "OptionRoot" && !f.rt->finished(); ++k) f.press({menu::Key::Cancel});
        CHECK(f.page() == "OptionRoot");
        kept.insert(page);
    }
    std::string list;
    for (const std::string& s : kept) list += " " + s;
    std::printf("  kept:%s\n", list.c_str());
    for (const char* page : {"ScreenRoot", "SoundRoot", "ReplayRoot", "ArcadeRoot", "KeyconfigRoot", "SpecIISettingRoot"}) CHECK(kept.count(page));
    CHECK(f.clean() && unknown_stand_ins(f, "option pages") == 0);
}

// A dealer's car page: Start hides the list and the page's lines (a view of the car alone) and shows them again; R1 and L1 move
// the list ten cars, held at its ends.
TEST(disc_spec_ii_dealer_car_view) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Played p(*disc, "dealer-view");
    if (!p) { CHECK(false); return; }
    Flow& f = p.f();
    CHECK(to_map(f));
    f.map_focus("DealerItaly");
    f.press({menu::Key::Accept});
    CHECK(f.page() == "NationRoot" && f.focus_on("alfaromeo"));
    f.press({menu::Key::Accept});
    CHECK(f.page() == "DealerRoot" && f.focus_on("New"));
    f.press({menu::Key::Accept});
    CHECK(f.page() == "BuyCarRoot");
    menu::LiveWidget* list = widget_in(f, "BuyCarRoot", "CarScroll");
    menu::LiveWidget* box = list ? list->child("SelectBox").get() : nullptr;
    CHECK(list && box);
    if (!list || !box) return;
    const auto shown = [&] { return list->visible(); };
    const auto row_top = [&] {
        const menu::LiveWidget* row = f.rt->cursor_widget();
        return row ? row->screen_rect().y : -1.0f;
    };
    const bool before = shown();
    const float y_before = list->get("y").as_float(), row_before = row_top();
    f.press({menu::Key::Start});
    f.frames(60);
    // Hidden, the list keeps the place the script gives it (its move actor stands still while it is hidden), so the
    // pointer, which aims at the focused car whether it shows or not, goes to the screen's bottom edge, out of sight.
    const bool hidden = shown();
    const float y_hidden = list->get("y").as_float(), row_hidden = row_top();
    f.press({menu::Key::Start});
    f.frames(60);
    const bool again = shown();
    const float y_again = list->get("y").as_float();
    std::printf("  list shown: %d, after Start %d, after Start again %d; its y %.0f, %.0f, %.0f; focused car's top %.0f, %.0f\n",
                before, hidden, again, y_before, y_hidden, y_again, row_before, row_hidden);
    CHECK(before && !hidden && again);
    CHECK(y_hidden == 900 && y_again == y_before && row_before < 480 && row_hidden >= 480);
    const int at = box->index();
    f.press({menu::Key::R1});
    const int ahead = box->index();
    f.press({menu::Key::L1});
    const int rows = int(box->children.size());
    std::printf("  list index %d of %d, R1 %d, L1 %d\n", at, rows, ahead, box->index());
    CHECK(ahead == std::min(at + 10, rows - 1) && ahead != at); // (held at the last car)
    CHECK(box->index() == std::max(ahead - 10, 0));
    CHECK(f.page() == "BuyCarRoot" && f.clean() && unknown_stand_ins(f, "dealer view") == 0);
}

// A game saved by the online public test, then played on Spec II: the test's game has the option narration 1 (its new game's, as
// the program's option constructor makes it) and the online address in `entrance_addr`, so Spec II's first start leaves both
// (the original's Spec II Settings then show the scripts' starting values: both randomizers off); OK on the page writes Spec II's
// settings over the address.
TEST(disc_spec_ii_on_a_saved_online_test_game) {
    Disc* spec = test::spec_ii_disc();
    Disc* beta = nullptr;
    for (const auto& d : test::discs())
        if (test::online_test(*d) && !test::spec_ii(*d)) beta = d.get();
    if (!spec || !beta) SKIP("needs the online public test and Spec II (GT4R_DISC)");
    const fs::path dir = fs::temp_directory_path() / "gt4r-spec-ii-beta-save";
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::string before;
    {
        Flow f(*beta, "US", dir.string());
        menu::ProgressPlan plan = menu::default_progress_plan(*f.rt);
        plan.cars.resize(1);
        const menu::ProgressReport r = menu::play_progress(*f.rt, plan);
        if (!r.ok) std::printf("  the online test's game: %s\n", r.error.c_str());
        CHECK(r.ok && f.rt->game().option_int("narration") == 1);
        before = settings_text(f);
    }
    {
        Flow f(*spec, "US", dir.string());
        CHECK(to_map(f));
        std::printf("  online test: \"%s\"; Spec II's first start: \"%s\"\n", before.c_str(), settings_text(f).c_str());
        CHECK(!before.empty() && settings_text(f) == before && f.rt->game().option_int("narration") == 1);
        f.press({menu::Key::Start});
        CHECK(pages(f) == "TopRoot > SpecIISettingRoot" && focus_path(f, "Pane/Buttons/OK"));
        f.press({menu::Key::Accept});
        f.frames(30);
        f.rt->settle();
        std::printf("  after OK: \"%s\"\n", settings_text(f).c_str());
        CHECK(pages(f) == "TopRoot" && settings_text(f).rfind("r=0;", 0) == 0);
        CHECK(f.clean());
    }
    std::error_code ec;
    fs::remove_all(dir, ec);
}

// The License Center's button code: R1 R1 L2 L2 R2 R2 L1 L1 on a license gives gold on its sixteen tests, a day each (the
// original's saved game after the code: every B test gold, the date sixteen days on). A wrong key starts the code again.
// Select opens the Quick Menu there.
TEST(disc_spec_ii_license_center_keys) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Played p(*disc, "license-code");
    if (!p) { CHECK(false); return; }
    Flow& f = p.f();
    CHECK(to_map(f));
    f.map_focus("License");
    f.press({menu::Key::Accept});
    CHECK(f.page() == "LicenseRoot" && f.focus() == "l0b");
    script::Vm& vm = f.rt->vm();
    const Value record = vm.attribute(vm.lookup("game"), "race_record");
    { // (one test made bronze first: the played game has them all gold)
        const Value label[1] = {Value::string("l0b0005")};
        const Value unit = vm.call(vm.attribute(record, "getUnit"), label);
        vm.member(unit, "result")->set(vm, Value::string("bronze"));
    }
    const auto golds = [&] {
        int n = 0;
        for (int i = 1; i <= 16; ++i) {
            char code[16];
            std::snprintf(code, sizeof code, "l0b%04d", i);
            const Value label[1] = {Value::string(code)};
            n += vm.attribute(vm.call(vm.attribute(record, "getUnit"), label), "result").as_string() == "gold";
        }
        return n;
    };
    const int before = golds();
    const u32 day = f.rt->game().today;
    const size_t days = f.rt->game().diary.size();
    using K = menu::Key;
    for (K k : {K::R1, K::R1, K::L2, K::L2, K::R2, K::R1}) f.press({k}); // (wrong at the sixth)
    CHECK(golds() == before && f.rt->game().today == day);
    for (K k : {K::R1, K::R1, K::L2, K::L2, K::R2, K::R2, K::L1, K::L1}) f.press({k});
    std::printf("  B golds %d -> %d, day %u -> %u\n", before, golds(), day, f.rt->game().today);
    CHECK(before == 15 && golds() == 16 && f.rt->game().today == day + 16 && f.page() == "LicenseRoot");
    const auto& diary = f.rt->game().diary;
    CHECK(diary.size() == std::min(days + 16, menu::GameState::kDiaryDays));
    for (size_t i = diary.size() - 16; i < diary.size(); ++i) CHECK(diary[i].type == 4); // (RUN_LICENSE)
    f.press({K::Select});
    CHECK(f.rt->current_page() && f.rt->current_page()->name == "QuickMenuPopup");
    CHECK(f.clean() && unknown_stand_ins(f, "license center") == 0);
}

// The button codes of the map, a license's page of tests, the Driving Missions page and an event's list of races, each page's own
// (its script's craft_command), as on the original: the map's gives 10,000,000 Cr; the license page's gold on the focused test and
// a day; the missions page's the hovered mission cleared (MISSION CLEAR shows) and a day; the event list's the focused race won
// and a day (not compared: the played game's events are all won). Select opens the Quick Menu on its Cancel ("Close") on the three pages.
TEST(disc_spec_ii_page_codes) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Played p(*disc, "page-codes");
    if (!p) { CHECK(false); return; }
    Flow& f = p.f();
    CHECK(to_map(f));
    using K = menu::Key;
    script::Vm& vm = f.rt->vm();
    const Value record = vm.attribute(vm.lookup("game"), "race_record");
    const auto result = [&](const std::string& code) {
        const Value label[1] = {Value::string(code)};
        return vm.attribute(vm.call(vm.attribute(record, "getUnit"), label), "result").as_string();
    };
    const auto set_result = [&](const std::string& code, const char* to) {
        const Value label[1] = {Value::string(code)};
        vm.member(vm.call(vm.attribute(record, "getUnit"), label), "result")->set(vm, Value::string(to));
    };
    // A page's code as its script has it: its keys by their key codes.
    const auto press_code = [&](const std::string& module) {
        const auto list = vm.lookup("GTmodeProject::" + module + "::craft_command").as<script::Array>();
        size_t n = 0;
        for (const Value& sym : list ? list->items : std::vector<Value>{})
            for (K k : {K::Up, K::Down, K::Left, K::Right, K::L1, K::R1, K::L2, K::R2})
                if (menu::keysym(k) == sym.i) f.press({k}), ++n;
        return n;
    };
    const auto quick_menu = [&] {
        f.press({K::Select});
        const bool open = f.rt->current_page() && f.rt->current_page()->name == "QuickMenuPopup" && f.focus() == "Close";
        f.press({K::Accept}); // (its Cancel)
        return open;
    };
    menu::GameState& g = f.rt->game();
    // The map's: from the License Center's place (the original's start; the arrows move the map's focus too).
    f.map_focus("License");
    const s64 money = g.money;
    const size_t map_keys = press_code("TopRoot");
    std::printf("  map: %zu keys, %lld -> %lld Cr [%s]\n", map_keys, (long long)money, (long long)g.money, f.focus().c_str());
    CHECK(map_keys == 14 && g.money == money + 10'000'000 && f.page() == "TopRoot");
    // The license page's: the first test (made bronze first: the played game has it gold).
    f.map_focus("License");
    f.press({K::Accept, K::Accept});
    CHECK(f.page() == "LicenseDetailRoot" && f.focus() == "l0001");
    set_result("l0b0001", "bronze");
    u32 day = g.today;
    CHECK(press_code("LicenseDetailRoot") == 8);
    std::printf("  license page: l0b0001 %s, day +%u\n", result("l0b0001").c_str(), g.today - day);
    CHECK(result("l0b0001") == "gold" && g.today == day + 1 && f.page() == "LicenseDetailRoot");
    CHECK(quick_menu() && f.page() == "LicenseDetailRoot");
    f.press({K::Cancel});
    f.press({K::Cancel});
    // The missions page's: the first mission, not run yet.
    CHECK(f.page() == "TopRoot");
    f.map_focus("Mission");
    f.press({K::Accept});
    CHECK(f.page() == "MissionRoot" && result("l0m0001") == "NONE");
    menu::LiveWidget* clear = widget_in(f, "MissionRoot", "Clear");
    CHECK(clear && !clear->visible());
    day = g.today;
    CHECK(press_code("MissionRoot") == 13);
    std::printf("  missions: l0m0001 %s, day +%u\n", result("l0m0001").c_str(), g.today - day);
    CHECK(result("l0m0001") != "NONE" && g.today == day + 1 && clear && clear->visible());
    CHECK(quick_menu() && f.page() == "MissionRoot");
    f.press({K::Cancel});
    // The event list's: the Sunday Cup's page (R1 past its rules), the focused race (made third first).
    CHECK(f.page() == "TopRoot" && sunday_cup_window(f));
    f.press({K::R1});
    const Value race = vm.call(vm.attribute(vm.lookup("GTmodeProject::EventCourseRoot"), "getFocusedWidget"), {});
    const Value race_code = race.is_nil() ? Value{} : vm.attribute(race, "racecode");
    const std::string code = race_code.is_nil() ? std::string() : race_code.as_string();
    std::printf("  event page: %s [%s] %s\n", pages(f).c_str(), f.focus().c_str(), code.c_str());
    CHECK(f.page() == "EventCourseRoot" && !code.empty());
    if (!code.empty()) {
        set_result(code, "3");
        day = g.today;
        CHECK(press_code("EventCourseRoot::RaceSelect::ScrollBox::SelectBox") == 8);
        std::printf("  %s %s, day +%u\n", code.c_str(), result(code).c_str(), g.today - day);
        CHECK(result(code) == "1" && g.today == day + 1 && f.page() == "EventCourseRoot");
    }
    CHECK(quick_menu() && f.page() == "EventCourseRoot");
    CHECK(f.clean() && unknown_stand_ins(f, "page codes") == 0);
}

// A license test's Ranking page (the podium on the test's page), as on the original with the played game: its one time, dated
// day/month/year as Spec II's program puts it; Cross asks to delete it (Yes focused, Right moves between the two), and Yes
// empties the row.
TEST(disc_spec_ii_license_ranking) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Played p(*disc, "license-ranking");
    if (!p) { CHECK(false); return; }
    Flow& f = p.f();
    CHECK(to_map(f));
    using K = menu::Key;
    f.map_focus("License");
    f.press({K::Accept, K::Accept, K::Accept});
    const std::optional<menu::RaceRequest> race = f.rt->race_request();
    CHECK(race && race->sequence == "license" && race->race == "l0b0001");
    if (!race) return;
    // The test's first ranking entry as the saved game holds it (the original's 20/12/2026).
    const Bytes& record = f.rt->game().license_record;
    const int year = record[4] | record[5] << 8, month = record[6], day = record[7];
    char date[32];
    std::snprintf(date, sizeof date, "%d/%d/%d", day, month, year);
    Sequence s(f, *race);
    s.fill(1);
    CHECK(s.menus().empty() && f.page() == "LicenseRoot" && f.focus() == "Start");
    f.press({K::Right});
    f.press({K::Accept});
    const auto first_row = [&]() -> menu::LiveWidget* {
        menu::LiveWidget* box = widget_in(f, "RankingRoot", "SelectBox");
        return box && !box->children.empty() ? box->children[0].get() : nullptr;
    };
    const auto row_text = [&](const char* part) {
        menu::LiveWidget* row = first_row();
        return row && row->child(part) ? row->child(part)->data.text("text") : std::string();
    };
    std::printf("  row 1: %s %s (saved %d-%d-%d)\n", row_text("date").c_str(), row_text("time").c_str(), year, month, day);
    CHECK(f.page() == "RankingRoot" && year > 0 && row_text("date") == date);
    f.press({K::Accept});
    CHECK(f.page() == "ConfirmDialog" && f.focus() == "Yes");
    f.press({K::Right});
    CHECK(f.focus() == "No");
    f.press({K::Right});
    CHECK(f.focus() == "Yes");
    f.press({K::Accept});
    std::printf("  deleted: %s [%s] row 1 '%s'\n", pages(f).c_str(), f.focus().c_str(), row_text("date").c_str());
    CHECK(f.page() == "RankingRoot" && row_text("date").empty() &&
          u32(record[0] | record[1] << 8 | record[2] << 16 | u32(record[3]) << 24) == menu::kNoTime);
    f.press({K::Cancel});
    CHECK(f.page() == "LicenseRoot" && f.clean() && unknown_stand_ins(f, "license ranking") == 0);
}

namespace {

// From the map out of Gran Turismo mode (Triangle, Yes) to the title, then Arcade's 2-Player Battle up to its page of the two
// players' cars, the course the first of the World Circuits.
bool to_split_battle(Flow& f) {
    if (!to_map(f)) return false;
    f.press({menu::Key::Cancel});
    if (f.page() != "ConfirmDialog" || !f.focus_on("Yes")) return false;
    f.press({menu::Key::Accept});
    for (int i = 0; i < 300 && !f.rt->finished(); ++i) f.rt->update();
    if (f.rt->wanted_project() != "arcade") return false;
    f.rt->start_project("arcade");
    f.rt->settle();
    if (!f.focus_on("Arcade")) return false;
    f.press({menu::Key::Accept});
    if (f.page() != "GameRoot" || !f.focus_on("SplitBattle")) return false;
    for (int i = 0; i < 4 && f.page() != "SplitRoot"; ++i) f.press({menu::Key::Accept});
    return f.page() == "SplitRoot";
}

} // namespace

// Arcade's 2-Player Battle from a played game, as on the original: a player's car taken from the saved game's garage (the car page's
// "1" tab), Cancel on the players' page with a car chosen (a question, then the course page) and without, Cancel on the course page,
// the garage list paged with Right and Left, and the battle's own laps on the Driving Options slider (2 to 5 with three Rights,
// held at 99, and 99 when the window opens again).
TEST(disc_spec_ii_split_battle_garage) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Played p(*disc, "split-garage");
    if (!p) { CHECK(false); return; }
    Flow& f = p.f();
    CHECK(to_split_battle(f));
    using K = menu::Key;
    // No car chosen: Cancel goes straight back to the course page, and Cross comes back.
    f.press({K::Cancel});
    std::printf("  no car, Cancel: %s\n", pages(f).c_str());
    CHECK(f.page() == "CourseRoot");
    f.press({K::Accept});
    CHECK(f.page() == "SplitRoot");
    // The first player's car from the garage: the car page's "1" tab, a car, the setting window.
    f.press({K::Accept});
    CHECK(f.page() == "MakerRoot" && f.focus_on("Slot1"));
    f.press({K::Accept});
    CHECK(f.page() == "GarageRoot");
    for (int i = 0; i < 8 && f.focus() != "Line1"; ++i) f.press({K::Down});
    CHECK(f.focus() == "Line1" && focus_parent(f) == "Cars");
    // Right and Left page the list ten cars, the focus on the same row (page 1, 2, 3, 2, 1).
    const auto page_text = [&] {
        menu::LiveWidget* info = widget_in(f, "GarageRoot", "Info");
        return info && info->child("page") ? info->child("page")->data.text("text") : std::string();
    };
    const auto row_text = [&] {
        std::string out;
        std::function<void(const menu::LiveWidget&)> walk = [&](const menu::LiveWidget& w) {
            if (w.data.has("text") && !w.data.text("text").empty()) out += (out.empty() ? "" : " | ") + w.data.text("text");
            for (const auto& c : w.children) walk(*c);
        };
        if (const menu::LiveWidget* w = f.rt->focused()) walk(*w);
        return out;
    };
    std::vector<std::string> paging, rows;
    const std::string first_row = row_text();
    for (K k : {K::Right, K::Right, K::Left, K::Left}) {
        f.press({k});
        paging.push_back(page_text()), rows.push_back(row_text());
        std::printf("  %s: %s [%s] %s\n", menu::key_name(k), page_text().c_str(), f.focus().c_str(), row_text().c_str());
    }
    CHECK(paging.size() == 4 && paging[0].find("Page 2 of") == 0 && paging[1].find("Page 3 of") == 0 && paging[2].find("Page 2 of") == 0 &&
          paging[3].find("Page 1 of") == 0 && f.focus() == "Line1");
    CHECK(rows.size() == 4 && rows[0] != first_row && rows[1] != rows[0] && rows[2] == rows[0] && rows[3] == first_row);
    f.press({K::Accept});
    std::printf("  car: %s [%s]\n", pages(f).c_str(), f.focus().c_str());
    CHECK(f.page() == "SettingPopup" && f.focus() == "OK");
    // The battle's laps: the slider opens with Cross, Right moves it (held at 99), Cross keeps it.
    menu::LiveWidget* laps = widget_in(f, "SettingPopup", "Laps");
    menu::LiveWidget* bar = laps ? laps->child("slider").get() : nullptr;
    CHECK(bar && laps->visible());
    for (int i = 0; i < 6 && bar && f.rt->focused() != bar; ++i) f.press({K::Up});
    CHECK(bar && f.rt->focused() == bar);
    const int laps_before = f.rt->game().option_int("split_race_laps", -1);
    const int race_laps = f.rt->game().option_int("race_laps", -1);
    f.press({K::Accept, K::Right, K::Right, K::Right, K::Accept});
    const int laps_three = f.rt->game().option_int("split_race_laps", -1);
    f.press({K::Accept});
    for (int i = 0; i < 110; ++i) f.press({K::Right});
    f.press({K::Accept});
    const int laps_most = f.rt->game().option_int("split_race_laps", -1);
    std::printf("  laps %d -> %d -> %d\n", laps_before, laps_three, laps_most);
    CHECK(laps_three == laps_before + 3 && laps_most == 99 && bar && bar->index() == 99);
    CHECK(f.rt->game().option_int("race_laps", -1) == race_laps); // (a single race's laps stay)
    for (int i = 0; i < 6 && f.focus() != "OK"; ++i) f.press({K::Down});
    f.press({K::Accept});
    CHECK(f.page() == "SplitRoot");
    // With a car chosen, Cancel asks first, its OK (Yes) focused; OK goes to the course page.
    f.press({K::Cancel});
    std::printf("  car, Cancel: %s [%s]\n", pages(f).c_str(), f.focus().c_str());
    CHECK(f.page() == "ConfirmDialog" && f.focus() == "Yes");
    f.press({K::Accept});
    CHECK(f.page() == "CourseRoot");
    // Cancel on the course page: back to the course groups on the World Circuits. Back in, the first player's car is still there,
    // and the second player's Select Car is focused.
    f.press({K::Cancel});
    CHECK(f.page() == "CategoryRoot" && f.focus() == "Real");
    f.press({K::Accept, K::Accept});
    const auto player = [&](const char* name) { return widget_in(f, "SplitRoot", name); };
    const auto pad_shown = [&](const char* name) {
        menu::LiveWidget* p = player(name);
        return p && p->child("Pad") && p->child("Pad")->visible();
    };
    const menu::LiveWidget* focus = f.rt->focused();
    CHECK(f.page() == "SplitRoot" && !pad_shown("P1") && pad_shown("P2") && focus && focus->name == "Select" &&
          focus->parent_widget() && focus->parent_widget()->parent_widget() == player("P2"));
    // The second player's car: the window keeps the battle's 99 laps; OK, and Start Race is focused.
    f.press({K::Accept});
    CHECK(f.page() == "MakerRoot" && f.focus_on("Slot1"));
    f.press({K::Accept});
    for (int i = 0; i < 8 && f.page() == "GarageRoot" && f.focus() != "Line1"; ++i) f.press({K::Down});
    f.press({K::Accept});
    laps = widget_in(f, "SettingPopup", "Laps");
    bar = laps ? laps->child("slider").get() : nullptr;
    CHECK(f.page() == "SettingPopup" && f.focus() == "OK" && bar && bar->index() == 99);
    f.press({K::Accept});
    menu::LiveWidget* start = widget_in(f, "SplitRoot", "RaceStart");
    std::printf("  both cars: %s [%s]\n", pages(f).c_str(), f.focus().c_str());
    CHECK(f.page() == "SplitRoot" && !pad_shown("P2") && start && start->visible() && f.rt->focused() == start);
    CHECK(f.clean() && unknown_stand_ins(f, "split garage") == 0);
}

// Arcade's 2-Player Battle on Dirt & Snow's first course (Ice Arena), as on the original: Cancel on the course groups goes back to
// the modes on 2-Player Battle, Cancel there to the title (its logos back, Arcade Mode focused), and a race car from the garage
// (page 3's Lexus IS200 GT-1 Race Car on the played game) is refused with an error ("this car cannot run a dirt course and a snow
// course"), OK leaving the garage on the same car.
TEST(disc_spec_ii_split_battle_dirt_refusal) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Played p(*disc, "split-dirt");
    if (!p) { CHECK(false); return; }
    Flow& f = p.f();
    CHECK(to_split_battle(f));
    using K = menu::Key;
    f.press({K::Cancel, K::Cancel}); // (no car: the course page, then the course groups)
    CHECK(f.page() == "CategoryRoot");
    f.press({K::Cancel}); // (the modes, on 2-Player Battle)
    CHECK(f.page() == "GameRoot" && f.focus_on("SplitBattle"));
    f.press({K::Cancel}); // (the title, its logos back)
    menu::LiveWidget* logo = widget_in(f, "TopRoot", "SpecII");
    CHECK(f.page() == "TopRoot" && f.focus_on("Arcade") && logo && logo->shown());
    f.press({K::Accept});
    CHECK(f.page() == "GameRoot" && f.focus_on("SplitBattle"));
    f.press({K::Accept});
    CHECK(f.page() == "CategoryRoot");
    f.press({K::Right, K::Down});
    std::printf("  groups: [%s]\n", f.focus().c_str());
    f.press({K::Accept});
    for (int i = 0; i < 3 && f.page() != "SplitRoot"; ++i) f.press({K::Accept}); // (the course, its direction)
    CHECK(f.page() == "SplitRoot");
    f.press({K::Accept});
    CHECK(f.page() == "MakerRoot" && f.focus_on("Slot1"));
    f.press({K::Accept});
    for (int i = 0; i < 8 && f.page() == "GarageRoot" && f.focus() != "Line1"; ++i) f.press({K::Down});
    f.press({K::Right, K::Right, K::Down});
    const std::string focus = f.focus();
    f.press({K::Accept});
    const auto text_in = [&](const menu::LiveWidget& page) {
        std::string out;
        std::function<void(const menu::LiveWidget&)> walk = [&](const menu::LiveWidget& w) {
            if (!menu::condition_holds(w)) return; // (not shown, nor what is in it)
            if (w.data.has("text") && !w.data.text("text").empty()) out += (out.empty() ? "" : " | ") + w.data.text("text");
            for (const auto& c : w.children) walk(*c);
        };
        walk(page);
        return out;
    };
    const std::string shown = f.rt->current_page() ? text_in(*f.rt->current_page()) : std::string();
    std::printf("  [%s] Accept: %s [%s] %s\n", focus.c_str(), pages(f).c_str(), f.focus().c_str(), shown.c_str());
    CHECK(focus == "Line2" && shown.find("this car cannot run a dirt course and a snow course") != std::string::npos);
    f.press({K::Accept});
    std::printf("  OK: %s [%s]\n", pages(f).c_str(), f.focus().c_str());
    CHECK(f.page() == "GarageRoot" && f.focus() == "Line2");
    CHECK(f.clean() && unknown_stand_ins(f, "split dirt") == 0);
}

// Arcade's 2-Player Battle, as on the original: By Make, Ford, its car list; Cancel goes back to the makers on Ford, and Cancel
// again to the players' page on player 1's Select Car.
TEST(disc_spec_ii_split_battle_car_list_cancel) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Played p(*disc, "split-car-list");
    if (!p) { CHECK(false); return; }
    Flow& f = p.f();
    CHECK(to_split_battle(f));
    using K = menu::Key;
    f.press({K::Accept});
    CHECK(f.page() == "MakerRoot" && f.focus() == "Maker");
    f.press({K::Accept});
    CHECK(f.page() == "MakerRoot" && f.focus() == "ford");
    f.press({K::Accept});
    CHECK(f.page() == "CarRoot" && f.focus() == "SelectBox");
    f.press({K::Cancel});
    std::printf("  Cancel: %s [%s]\n", pages(f).c_str(), f.focus().c_str());
    CHECK(f.page() == "MakerRoot" && f.focus() == "ford");
    f.press({K::Cancel});
    std::printf("  Cancel: %s [%s]\n", pages(f).c_str(), f.focus().c_str());
    CHECK(f.page() == "SplitRoot" && f.focus() == "Select" && f.clean() && unknown_stand_ins(f, "split car list") == 0);
}

// The garage's order of cars with an equal value after its Driven column is flipped (the played card: the Ford GT driven
// first, the Skyline second, the other 57 never). The online public test's program starts every sort from the garage's own
// order and sorts down with the comparison's two sides swapped (0x12A190), so the never-driven cars come first in an order of
// its sort's own. ✔ The original's first page on the same card: Lancer Evolution VI Rally Car, Honda N360, Nissan MICRA, Mazda
// MX-Crossport, Hyundai Clix, NISMO Fairlady Z Z-tune, Shelby Cobra 427, Pontiac Sunfire GXP Concept, Chevrolet Silverado SST
// Concept, Mazda RX-8 Concept (Type-I).
TEST(disc_spec_ii_garage_driven_flipped_ties) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Played p(*disc, "garage-driven");
    if (!p) { CHECK(false); return; }
    Flow& f = p.f();
    CHECK(to_map(f));
    f.map_focus("Home");
    f.press({menu::Key::Accept});
    CHECK(f.focus_on("Garage"));
    f.press({menu::Key::Accept});
    CHECK(f.page() == "GarageRoot");
    const auto first_page = [&] {
        std::vector<std::string> names;
        std::function<void(const menu::LiveWidget&)> look = [&](const menu::LiveWidget& w) {
            if (w.name.rfind("Line", 0) == 0)
                for (const auto& c : w.children)
                    if (c->name == "name" && c->is("TextFace")) names.push_back(c->data.text("text"));
            for (const auto& c : w.children) look(*c);
        };
        if (f.rt->current_page()) look(*f.rt->current_page());
        return names;
    };
    const std::vector<std::string> before = first_page();
    CHECK(before.size() == 10 && before[0] == "Ford GT" && before[1] == "Nissan SKYLINE GT-R V-spec II Nur");
    CHECK(f.focus_on("ButtonItem1"));
    f.press({menu::Key::Accept});
    const std::vector<std::string> after = first_page();
    const std::vector<std::string> original = {"Mitsubishi Lancer Evolution VI Rally Car", "Honda N360", "Nissan MICRA", "Mazda MX-Crossport",
                                               "Hyundai Clix", "NISMO Fairlady Z Z-tune (Z33)", "Shelby Cobra 427", "Pontiac Sunfire GXP Concept",
                                               "Chevrolet Silverado SST Concept", "Mazda RX-8 Concept (Type-I)"};
    for (const std::string& n : after) std::printf("  %s\n", n.c_str());
    CHECK(after == original);
    CHECK(f.clean());
}
