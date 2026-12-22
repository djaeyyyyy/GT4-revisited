// Quick race's game unlocks nothing: every race of Gran Turismo mode's event lists starts with A-spec offered (the race menus'
// IsASpec, which asks for the event's license), every license test and mission makes its race.

#include "menu_run_flow.h"

#include "gt4r/formats/db/specdb.h"
#include "gt4r/menu/game.h"
#include "gt4r/menu/race_natives.h"
#include "gt4r/menu/save_editor.h"

#include <cstdio>

namespace {

menu::RuntimeConfig editor_config(Disc& d) {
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

} // namespace

TEST(disc_quick_race_every_event_offers_aspec) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const menu::FileReader read = [disc](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = disc->volume().find(path);
        return e ? std::optional<Bytes>(disc->volume().read(*e)) : std::nullopt;
    };
    menu::SaveEditor editor(read, editor_config(*disc));
    editor.start(menu::GameState{});
    // Quick race's own menus (a new game's).
    menu::Runtime rt(read, editor_config(*disc));
    rt.boot();
    menu::GameState& g = rt.game();
    const auto run = [&](const char* sequence, const std::string& race) {
        menu::RaceRequest q;
        q.sequence = sequence, q.race = race;
        menu::start_quick_work(rt, q);
        return menu::quick_work(g).get("IsASpec");
    };
    // A new game: the events that ask for a license refuse A-spec.
    int asking = 0, races = 0;
    for (const menu::SaveEditor::EventList& l : editor.events())
        for (const menu::SaveEditor::Event& e : l.events)
            for (const menu::SaveEditor::EventRace& r : e.races) ++races, asking += run("solo_event", r.label) == 0;
    menu::hold_every_license(rt);
    int refused = 0;
    std::string first;
    for (const menu::SaveEditor::EventList& l : editor.events())
        for (const menu::SaveEditor::Event& e : l.events)
            for (const menu::SaveEditor::EventRace& r : e.races)
                if (run("solo_event", r.label) != 1 && ++refused == 1) first = r.label;
    // Every license test and mission: its request completed as the menus complete it (the test's car, course and grid).
    int tests = 0, missions = 0, incomplete = 0;
    for (const menu::SaveEditor::License& l : editor.licenses())
        for (const menu::SaveEditor::LicenseTest& t : l.tests) {
            menu::RaceRequest q;
            q.sequence = "license", q.race = t.label;
            menu::complete_race_request(rt, q);
            ++tests, incomplete += q.course.empty();
        }
    for (const menu::SaveEditor::Mission& m : editor.missions()) {
        menu::RaceRequest q;
        q.sequence = "mission", q.race = m.label;
        menu::complete_race_request(rt, q);
        ++missions, incomplete += q.course.empty();
    }
    std::printf("  %d event races (%d ask for a license on a new game), %d refused with every license held (%s); %d license tests, %d missions, %d without a course\n",
                races, asking, refused, first.c_str(), tests, missions, incomplete);
    CHECK(races > 500 && asking > 50);
    CHECK(refused == 0);
    CHECK(tests >= 80 && missions > 30 && incomplete == 0);
}

// The free run's and the time trial's pages write the car's drivetrain on their top bar before they give an icon the focus: every
// car, those the car pages show "--" for too (DRIVETRAIN +0x0F not 1: the Mazda MX-Crossport), has one the script can read.
TEST(disc_free_run_page_of_a_car_without_catalog_drivetrain) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    if (disc->info().game != Game::GT4) SKIP("a Gran Turismo 4 disc");
    gt3r::Volume* vol = &disc->volume();
    db::SpecDb sdb(
        [vol](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        },
        [vol](const std::string& dir) { return vol->list_dir(dir); });
    const db::Table* trains = sdb.table("DRIVETRAIN");
    const db::Labels* cars = sdb.labels("GENERIC_CAR");
    CHECK(trains && cars);
    if (!trains || !cars) return;
    Flow f(*disc);
    f.rt->boot();
    int count = 0, wrong = 0;
    std::vector<std::string> unlisted;
    for (const auto& [label, id] : cars->entries) {
        const std::optional<u32> part = sdb.default_part(label, 10);
        const ByteSpan train = part ? trains->row(*part) : ByteSpan();
        if (train.size() <= 0x10) continue;
        menu::QuickWork w;
        menu::fill_player_car(*f.rt, w, label);
        ++count, wrong += w.get("driveTrainType") != s32(train[0x10]);
        if (train[0x0F] != 1) unlisted.push_back(label);
    }
    std::printf("  %d cars, %d with another drivetrain than their row's, %zu without one in the catalog:", count, wrong, unlisted.size());
    for (const std::string& l : unlisted) std::printf(" %s", l.c_str());
    std::printf("\n");
    CHECK(count > 600 && wrong == 0);
    CHECK(!unlisted.empty());
    if (unlisted.empty()) return;
    for (const char* sequence : {"freerun", "time_trial"}) {
        Flow page(*disc);
        page.rt->boot();
        menu::RaceRequest q;
        q.sequence = sequence, q.race = sequence, q.course = "tsukuba", q.car = unlisted.front();
        menu::start_quick_work(*page.rt, q);
        Sequence s(page, q);
        s.fill(1);
        menu::fill_player_car(*page.rt, s.work(), q.car);
        s.menus();
        std::printf("  %s: %s, focus %s\n", sequence, page.page().c_str(), page.focus().c_str());
        CHECK(page.focus() == "Start");
        CHECK(page.clean());
    }
}
