// The online public test's menus (SCUS-97436) from power on: its own configuration (the program's "config-beta"), a new
// game through its boot, then its Arcade's single race to the race the scripts ask for.

#include "menu_run_flow.h"

#include <cmath>
#include <cstdio>
#include <functional>

TEST(disc_online_test_boot_to_arcade_race) {
    Disc* disc = nullptr; // (Spec II's way there: test_spec_ii_pages.cpp)
    for (const auto& d : test::discs())
        if (test::online_test(*d) && !test::spec_ii(*d)) disc = d.get();
    if (!disc) SKIP("needs the online public test's disc (GT4R_DISC)");
    Flow f(*disc);
    f.rt->start_project("boot");
    f.rt->settle();
    using K = menu::Key;
    // The new game's dialog, a name of one letter, then its explanations.
    f.press({K::Accept, K::Left, K::Accept, K::Right, K::Accept});
    for (int n = 0; n < 20 && f.page() != "MovieRoot"; ++n) f.press({K::Accept});
    CHECK(f.page() == "MovieRoot");
    f.press({K::Cancel}); // (the opening skipped)
    for (int i = 0; i < 60; ++i) f.rt->update();
    CHECK(f.rt->finished() && f.rt->advance());
    f.rt->settle();
    // Its Arcade's first page starts on Online; Arcade below it.
    CHECK(f.page() == "TopRoot" && f.focus() == "Online");
    f.press({K::Down});
    CHECK(f.focus() == "Arcade");
    // (a car the course does not take, "this car cannot run this course by this car": its dialog closed, the next car)
    for (int n = 0; n < 24 && !f.rt->race_request(); ++n) {
        const bool refused = f.page() == "ConfirmDialog";
        f.press({K::Accept});
        if (refused && f.page() == "CarRoot") f.press({K::Right});
    }
    const std::optional<menu::RaceRequest> race = f.rt->race_request();
    CHECK(race && race->sequence == "single_race" && !race->course.empty() && !race->car.empty());
    if (race) std::printf("  single race: %s at %s, %d entries\n", race->car.c_str(), race->course.c_str(), race->max_entry);
    CHECK(f.clean());
}

// The regulations window of an event: its rows ask to fill the room (`pack_type_y` 4), so the list's height is shared between them.
static void on_disc_online_test_regulation_rows_fill_the_list(Disc* disc) {
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car());
    f.map_focus("BeginnerHall");
    f.press({menu::Key::Accept, menu::Key::Accept});
    CHECK(f.page() == "EventInfoDialog");
    if (f.page() != "EventInfoDialog") return;
    f.frames(5);
    std::shared_ptr<menu::LiveWidget> w = f.rt->current_page()->child("Pane");
    for (const char* n : {"VBox", "Regulation", "clip", "space"}) w = w ? w->child(n) : nullptr;
    CHECK(w != nullptr);
    if (!w) return;
    const auto height = [](const menu::LiveWidget& x) { return x.data.rect("geometry") ? x.data.rect("geometry")->h : 0.0f; };
    const size_t rows = w->children.size() / 2;
    std::printf("  %zu rows in %g (base %g):", rows, double(height(*w)), double(w->data.number("pack_bh")));
    for (const auto& c : w->children) std::printf(" %g+%g", double(c->data.rect("geometry")->y), double(height(*c)));
    std::printf("\n");
    if (test::spec_ii(*disc)) { // (more rows than the room has: the list is as high as they are, and the page scrolls it)
        float all = 0;
        for (size_t i = 0; i < w->children.size(); i += 2) all += height(*w->children[i]);
        CHECK(rows == 5 && all == height(*w) && height(*w) > 220);
        return;
    }
    CHECK(rows == 4 && height(*w) == 220);
    for (const auto& c : w->children) CHECK(height(*c) == 220.0f / float(rows));
}
TEST(disc_online_test_regulation_rows_fill_the_list) { test::each_online_test_disc(on_disc_online_test_regulation_rows_fill_the_list); }

// The boxes a script makes as small as their rows (`minimum_height = 0`): Arcade's Driving Options without its sixth row,
// its shadow as high as the rows shown.
static void on_disc_online_test_driving_options_box_fits_its_rows(Disc* disc) {
    Flow f(*disc);
    CHECK(f.boot_to_title());
    for (int n = 0; n < 24 && f.page() != "SettingPopup"; ++n) {
        const bool refused = f.page() == "ConfirmDialog"; // (a car the course does not take: the next one)
        f.press({menu::Key::Accept});
        if (refused && f.page() == "CarRoot") f.press({menu::Key::Right});
    }
    CHECK(f.page() == "SettingPopup");
    const auto page = f.rt->current_page();
    if (!page || page->name != "SettingPopup") return;
    f.frames(5);
    const auto pane = page->child("Pane");
    CHECK(pane != nullptr);
    if (!pane) return;
    const auto height = [](const menu::LiveWidget& x) { return x.data.rect("geometry") ? x.data.rect("geometry")->h : 0.0f; };
    float rows = 0;
    for (const auto& c : pane->children)
        if (c->name != "bg" && c->visible()) rows += height(*c);
    std::printf("  %g in %g:", double(rows), double(height(*pane)));
    for (const auto& c : pane->children)
        if (c->visible()) std::printf(" %s %g", c->name.c_str(), double(height(*c)));
    std::printf("\n");
    CHECK(!pane->child("Open")->visible());
    CHECK(rows == (test::spec_ii(*disc) ? 222 : 190) && height(*pane) == rows); // (Spec II: its laps too)
    CHECK(std::abs(height(*pane->child("bg")) - rows * 221.66f / 222.0f) < 0.01f);
}
TEST(disc_online_test_driving_options_box_fits_its_rows) { test::each_online_test_disc(on_disc_online_test_driving_options_box_fits_its_rows); }

// A label copied from a template page is looked up in the page it comes to: the Photo Lab's Slide Show folder has no text there and
// shows its key. The scripts ask the branch of the program's version too.
static void on_disc_online_test_copied_labels_show_their_keys(Disc* disc) {
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car());
    f.rt->game().next_sequence = "photo_labo";
    f.rt->start_project("labomode");
    for (int i = 0; i < 90; ++i) f.rt->update();
    f.rt->settle();
    const auto page = f.rt->current_page();
    CHECK(page && page->name == "PhotoRoot");
    if (!page) return;
    int slide_shows = 0;
    const std::function<void(const menu::LiveWidget&)> look = [&](const menu::LiveWidget& w) {
        if (const std::string key = w.data.text("key"); w.is("TextFace") && key == "Slide Show") {
            ++slide_shows;
            CHECK(!w.data.has("key_page") && f.rt->project()->translate(page->name, key) == key);
        }
        for (const auto& c : w.children) look(*c);
    };
    look(*page);
    CHECK(slide_shows == 1);
    CHECK(f.rt->vm().call(f.rt->vm().lookup("main::menu::MSystem::GetVersionBranch"), {}).to_string() == "beta");
}
TEST(disc_online_test_copied_labels_show_their_keys) { test::each_online_test_disc(on_disc_online_test_copied_labels_show_their_keys); }
