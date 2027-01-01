// The save editor on the disc's own game (menu/save_editor*.h): every list read by the scripts, the changes made by the game's
// natives, the save written and read back by our game, by the menus from power on and by the disc's own program
// (tools/gt4diff/save_check).

#include "menu_run_flow.h"

#include "orig.h"
#include "save_check.h"

#include "gt4r/formats/db/specdb.h"
#include "gt4r/menu/save_editor.h"
#include "gt4r/menu/save_editor_prologue.h"
#include "gt4r/net/car_choice.h"
#include "gt4r/race/car_liveries.h"
#include "gt4r/save/codec.h"
#include "gt4r/save/memory_card.h"
#include "gt4r/save/prologue_data.h"
#include "gt4r/save/save_edit.h"
#include "gt4r/sim/program.h"

#include <cstdio>
#include <filesystem>
#include <map>
#include <random>

using menu::SaveEditor;
namespace fs = std::filesystem;

namespace {

menu::FileReader reader(Disc& d) {
    return [&d](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = d.volume().find(path);
        if (!e) return std::nullopt;
        return d.volume().read(*e);
    };
}
menu::RuntimeConfig config(Disc& d) {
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
    return c;
}

// The disc's database, a new game on a card folder, and the editor over it.
struct Edit {
    Disc& disc;
    fs::path dir;
    db::SpecDb sdb;
    std::optional<save::SaveDocument> doc;
    std::unique_ptr<SaveEditor> editor;

    Edit(Disc& d, const char* name, const std::map<std::string, std::string>& options = {})
        : disc(d), dir(fs::temp_directory_path() / name), sdb(reader(d), config(d).list, "american") {
        fs::remove_all(dir);
        fs::create_directories(dir);
        save::GameSave card((dir / "memorycard").string(), save::database_codes(sdb), reader(d), d.info().product);
        menu::GameState s;
        s.option_defaults("us");
        for (const auto& [k, v] : options) s.options[k] = v;
        s.username = "Driver", s.money = 10'000;
        s.monitor_params.assign(0x2C, 1); // (a game's are its screen's)
        if (card.save_new(s, "Game Data") != save::Result::Ok) return;
        editor = std::make_unique<SaveEditor>(reader(d), config(d));
        open();
    }
    bool open() {
        std::string why;
        const auto place = save::edit_place((dir / "memorycard").string(), disc.info().product, &why);
        if (place) doc = save::SaveDocument::open(*place, save::database_codes(sdb), disc.info().product, &why);
        if (!doc) {
            std::printf("  %s\n", why.c_str());
            return false;
        }
        editor->start(doc->state);
        return true;
    }
    bool changed() {
        doc->state = editor->state();
        return doc->changed();
    }
    bool write() {
        doc->state = editor->state();
        const save::SaveDocument::Written w = doc->write((dir / "backups").string());
        if (!w.ok) std::printf("  %s\n", w.message.c_str());
        return w.ok;
    }
    // As the disc's program reads the files on disk.
    bool program_reads() {
        const auto files = save::read_files(doc->place(), disc.info().product);
        if (!files) return false;
        std::vector<int> slots;
        const menu::GameState& s = doc->state;
        for (size_t i = 0; i < s.garage.size(); ++i)
            if (s.garage[i].used && s.garage[i].record && int(i) != s.riding_car) slots.push_back(int(i));
        const diff::SaveCheck r = diff::check_save(disc, files->game, files->garage, slots);
        if (!r.ok())
            std::printf("  the program: ran %d, deciphered %d, valid %d, %zu bytes written differently (first 0x%zX), garage %d, %zu slots bad\n", r.ran, r.decoded, r.valid, r.differ, r.first,
                        r.garage, r.slots_bad.size());
        return r.ok() && r.money == s.money;
    }
};

} // namespace

TEST(disc_save_edit_lists) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Edit e(*disc, "gt4r-test-saveedit-lists");
    CHECK(e.doc && e.editor);
    if (!e.doc) return;
    SaveEditor& ed = *e.editor;
    CHECK(!e.changed()); // (opening and reading every list changes nothing)
    std::printf("  %zu cars, %zu licenses, %zu missions, %zu wheels, %zu wings\n", ed.cars().size(), ed.licenses().size(), ed.missions().size(), ed.wheels().size(), ed.wings().size());
    const bool spec_ii = test::spec_ii(*disc);
    CHECK(ed.cars().size() == (spec_ii ? 744 : test::online_test(*disc) ? 723 : 722) && ed.licenses().size() == 6 && ed.missions().size() == (spec_ii ? 40 : 34) && ed.wheels().size() > 100 && ed.wings().size() > 10);
    size_t events = 0, races = 0, prizes = 0;
    for (const SaveEditor::EventList& l : ed.events())
        for (const SaveEditor::Event& ev : l.events) ++events, races += ev.races.size(), prizes += !ev.prize.empty();
    std::printf("  %zu events, %zu races, %zu with a prize car, %zu presents, %zu courses\n", events, races, prizes, ed.presents().size(), ed.courses().size());
    if (spec_ii) CHECK(events == 160 && races == 479);
    else CHECK(events == 143 && races == 522);
    CHECK(prizes > 100 && ed.presents().size() > 20 && ed.courses().size() > 60);
    for (const SaveEditor::License& l : ed.licenses()) CHECK(l.tests.size() == (l.category == "l0c" ? 5u : 16u));
    for (const SaveEditor::CarKind& k : ed.cars()) CHECK(!k.name.empty() && !k.maker.empty());
    // Every page's reading of it changes nothing either.
    ed.completion(), ed.aspec_points(), ed.bspec(), ed.course_records(), ed.presents_waiting();
    for (const SaveEditor::License& l : ed.licenses()) ed.license_held(l);
    CHECK(!e.changed());
}

TEST(disc_save_edit_reserved_paints) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Edit e(*disc, "gt4r-test-saveedit-paints");
    CHECK(e.doc && e.editor);
    if (!e.doc || !e.editor) return;
    SaveEditor& ed = *e.editor;
    std::map<std::string, int> reserved;
    for (const db::CarEntry& car : e.sdb.cars()) {
        const int shown = race::paints_shown(e.sdb, car.label);
        if (shown >= int(car.paints)) continue;
        const auto paints = ed.paints(car.label);
        CHECK(paints.size() == car.paints);
        const int last = int(car.paints) - 1;
        const int slot = ed.add_car(car.label, last);
        CHECK(slot >= 0);
        if (slot < 0) continue;
        CHECK(ed.car_paint(slot) == last);
        ed.set_car_paint(slot, 0);
        CHECK(ed.car_paint(slot) == 0);
        ed.set_car_paint(slot, last);
        CHECK(ed.car_paint(slot) == last);
        reserved[car.label] = slot;
    }
    if (!test::spec_ii(*disc) && !test::online_test(*disc)) {
        CHECK(reserved.size() == 15);
        const char* toyota = reserved.contains("gt_one_race_exxon_99") ? "gt_one_race_exxon_99" : "gt_one_race_99";
        for (const char* label : {"_787b_91", "r92cp_92", "r390_race_98", toyota, "formula_gran_turismo_04"}) {
            const auto paints = ed.paints(label);
            CHECK(reserved.contains(label) && !paints.empty() && paints.back().name == "Black");
        }
    }
    CHECK(e.write());
    CHECK(e.open());
    for (const auto& [label, slot] : reserved) CHECK(ed.car_paint(slot) == int(ed.paints(label).size()) - 1);
}

TEST(disc_save_edit_career_and_records) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Edit e(*disc, "gt4r-test-saveedit-career");
    CHECK(e.doc.has_value());
    if (!e.doc) return;
    SaveEditor& ed = *e.editor;
    ed.set_name("Someone"), ed.set_money(123'456'789);
    CHECK(ed.state().username == "Someone");
    ed.set_name("");
    CHECK(ed.state().username == "Someone");
    // Days: on and back, a diary day each.
    ed.set_days(40);
    CHECK(ed.days() == 40 && ed.state().diary.size() == 40);
    ed.set_days(30);
    CHECK(ed.days() == 30 && ed.state().diary.size() == 30);
    ed.set_days(0);
    CHECK(ed.days() == 0 && ed.state().diary.empty());
    ed.set_days(100);
    // The B-spec driver.
    const SaveEditor::BSpec none = ed.bspec();
    CHECK(none.skill == 0);
    for (int k = 0; k < SaveEditor::kCarClasses; ++k) ed.set_bspec_class_level(k, 100);
    ed.set_bspec_course_level(100);
    const SaveEditor::BSpec most = ed.bspec();
    // (The courses' sums are the marks', at most the program's own most: 58 courses of four marks.)
    std::printf("  the courses' sums %u and %u of %u\n", ed.state().bspec_book[64 + 56], ed.state().bspec_book[128 + 56], 0xE718u);
    CHECK(ed.state().bspec_book[64 + 56] == ed.state().bspec_book[128 + 56] && ed.state().bspec_book[64 + 56] % 1020 == 0);
    std::printf("  B-spec at its most: %d, %d / %d / %d; courses %d %%\n", most.skill, most.machine, most.course, most.battle, ed.bspec_course_level());
    CHECK(most.skill >= 9'900 && most.machine >= 99 && most.course >= 99 && most.battle >= 99 && ed.bspec_course_level() == 100);
    ed.set_bspec_class_level(3, 40);
    CHECK(ed.bspec_class_level(3) == 40 && ed.bspec_class_level(2) == 100);
    // Licenses: medals and times by the tests' own limits.
    const SaveEditor::License& b = ed.licenses()[0];
    for (const SaveEditor::LicenseTest& t : b.tests) ed.set_medal(t, SaveEditor::kBronze);
    CHECK(ed.license_held(b) && ed.medal(b.tests[0]) == SaveEditor::kBronze && ed.best_time(b.tests[0]) == b.tests[0].limit[SaveEditor::kBronze]);
    ed.set_medal(b.tests[0], SaveEditor::kGold);
    CHECK(ed.best_time(b.tests[0]) == b.tests[0].limit[SaveEditor::kGold]);
    ed.set_medal(b.tests[0], SaveEditor::kSilver); // (the gold time leaves the ranking)
    CHECK(ed.medal(b.tests[0]) == SaveEditor::kSilver && ed.best_time(b.tests[0]) == b.tests[0].limit[SaveEditor::kSilver]);
    CHECK(ed.set_time(b.tests[1], b.tests[1].limit[SaveEditor::kGold] - 500) && ed.medal(b.tests[1]) == SaveEditor::kGold && ed.best_time(b.tests[1]) == b.tests[1].limit[SaveEditor::kGold] - 500);
    CHECK(!ed.set_time(b.tests[1], b.tests[1].limit[SaveEditor::kBronze] + 1));
    ed.set_medal(b.tests[2], SaveEditor::kNone);
    CHECK(ed.medal(b.tests[2]) == SaveEditor::kNone && ed.best_time(b.tests[2]) == menu::kNoTime && !ed.license_held(b));
    // Arcade.
    ed.open_all_courses(true), ed.open_all_cars(true);
    CHECK(ed.cars_open() == ed.cars().size());
    CHECK(e.write() && e.program_reads());
    // Read again: what was set.
    CHECK(e.open());
    CHECK(ed.state().username == "Someone" && ed.state().money == 123'456'789 && ed.days() == 100 && ed.medal(ed.licenses()[0].tests[0]) == SaveEditor::kSilver && ed.cars_open() == ed.cars().size());
    CHECK(ed.bspec_class_level(3) == 40);
}

TEST(disc_save_edit_events_and_prizes) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Edit e(*disc, "gt4r-test-saveedit-events");
    CHECK(e.doc.has_value());
    if (!e.doc) return;
    SaveEditor& ed = *e.editor;
    CHECK(ed.completion() == 0 && ed.presents_waiting() == 0);
    // One event won: no prize car waits until it is asked for.
    const SaveEditor::Event& sunday = ed.events()[0].events[0];
    ed.set_won(sunday, true);
    CHECK(ed.won(sunday) && !ed.prize_waiting(sunday) && ed.presents_waiting() == 0 && ed.completion() > 0);
    ed.set_prize_waiting(sunday, true);
    CHECK(ed.prize_waiting(sunday) && ed.presents_waiting() == 1);
    // A championship's own record.
    const SaveEditor::Event* cup = nullptr;
    for (const SaveEditor::Event& ev : ed.events()[1].events)
        if (ev.championship && !cup) cup = &ev;
    CHECK(cup != nullptr);
    ed.set_won(*cup, true);
    CHECK(ed.won(*cup) && !ed.prize_waiting(*cup));
    ed.set_place(*cup, 0, 2);
    CHECK(ed.place(cup->races[0].unit) == 2 && ed.won(*cup));
    CHECK(e.write() && e.program_reads());
    // The menus from power on: the save loads, Gran Turismo mode opens on the present page with that one car.
    {
        Flow f(*disc, "US", e.dir.string());
        f.rt->boot();
        f.rt->start_project(f.rt->first_project());
        f.rt->settle();
        for (int i = 0; i < 6 && !f.rt->finished(); ++i) f.press({f.page() == "MovieRoot" ? menu::Key::Start : menu::Key::Accept});
        CHECK(f.rt->finished() && f.rt->game().username == "Driver");
        CHECK(f.rt->advance());
        f.rt->settle();
        for (int i = 0; i < 6 && f.page() == "TopRoot" && f.focus() != "GTmode"; ++i) f.press({menu::Key::Down});
        for (int i = 0; i < 4 && !f.rt->finished(); ++i) f.press({menu::Key::Accept});
        CHECK(f.rt->finished() && f.rt->wanted_project() == "gtmode" && f.rt->advance());
        f.rt->settle(3);
        std::printf("  from power on: %s\n", f.page().c_str());
        CHECK(f.page() == "PresentRoot");
        const script::Value list = f.rt->vm().lookup("GTmodeProject::PresentRoot::current_list");
        CHECK(list.items() && list.items()->size() == 1);
        for (int k = 0; k < 900; ++k) f.rt->update();
        CHECK(f.rt->game().garage_count() == 1 && f.rt->game().garage[0].car == sunday.prize);
        CHECK(f.clean());
    }
    // Received here instead: the same car, a day gone by, nothing waiting.
    const int days = ed.days();
    CHECK(ed.receive_presents() == 1 && ed.state().garage_count() == 1 && ed.state().garage[0].car == sunday.prize && ed.days() == days + 1 && ed.presents_waiting() == 0);
    CHECK(ed.state().total_prize_cars == 1 && ed.state().available_cars.count(sunday.prize) == 1);
    // Everything won: 100 %.
    ed.win_all(true);
    for (const SaveEditor::Mission& m : ed.missions()) ed.set_mission(m, 0);
    for (const SaveEditor::License& l : ed.licenses())
        for (const SaveEditor::LicenseTest& t : l.tests) ed.set_medal(t, SaveEditor::kGold);
    CHECK(ed.completion() == 1'000);
    ed.all_prizes_waiting();
    const int waiting = ed.presents_waiting(), cars = ed.state().garage_count();
    bool full = false;
    const int got = ed.receive_presents(&full);
    std::printf("  everything won: %d prize cars waiting, %d received\n", waiting, got);
    CHECK(got == waiting && !full && ed.state().garage_count() == cars + got && ed.presents_waiting() == 0 && got > 120);
    for (const SaveEditor::Present& p : ed.presents()) {
        const bool for_points = p.kind.rfind("aspec_", 0) == 0; // (Spec II's, for the sum of A-spec points: none here)
        CHECK(p.ending || ed.present_given(p) != for_points);
    }
    ed.set_score(sunday.races[0].unit, 150);
    CHECK(ed.aspec_points() == 150);
    CHECK(e.write() && e.program_reads());
    ed.win_all(false);
    CHECK(!ed.won(sunday) && !ed.entered(sunday) && ed.completion() < 100);
}

// A garage slot's coding (save/codec.h encode_slot) as the disc's program reads it back (0x1CEEC0's steps), for 403 slots of
// random keys, places, stamps and records: the bit shuffle's draws on the EE's multiplier, which now and then gives one less
// than the chopped product (about one slot in 200 came out wrong while the shuffle took the exact product).
TEST(disc_save_slot_coding) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    using diff::Arg;
    db::SpecDb sdb = diff::open_db(*disc);
    diff::Ee ee;
    diff::boot(ee, *disc, sdb);
    ee.hle(diff::pa(0x5B8450), [](diff::Ee& e) { e.set_v0(12345); }, "clock"); // (as check_save: the timer and the locks' kernel calls)
    for (u32 call = 0x5AD880; call < 0x5ADF70; call += 16) ee.hle(diff::pa(0x5AD880) + (call - 0x5AD880), [](diff::Ee& e) { e.set_v0(1); }, "kernel");
    // (The online public test's records and slots are longer and its generator its own: codec.h.)
    const save::Layout layout = save::layout_of_product(disc->info().product);
    const save::Coding coding = save::coding_of_product(disc->info().product);
    const u32 size = u32(save::garage_slot(layout)), car = layout == save::Layout::OnlineTest ? 0x500 : 0x4B8;
    const u32 slot = ee.alloc(size, 64), mt = ee.alloc(0x9D0, 64), lcg = ee.alloc(16, 64);
    std::mt19937 random(20261126);
    int bad = 0;
    // (First three that came out wrong: on the exact product, and with the multiplication's operands the other way round.)
    const u32 known[3][3] = {{0xE9E064EB, 422, 0x751C9383}, {0xBFA8DE34, 173, 0x5DE34173}, {0x0FA3A624, 201, 0x55322BF3}};
    for (int n = 0; n < 403; ++n) {
        const u32 key = n < 3 ? known[n][0] : random(), index = n < 3 ? known[n][1] : random() % 1000, stamp = n < 3 ? known[n][2] : random();
        Bytes record(car);
        for (u8& b : record) b = u8(random());
        const Bytes coded = save::encode_slot(ByteSpan(record.data(), record.size()), key, index, stamp, coding);
        CHECK(coded.size() == size);
        std::memcpy(ee.host_ptr(slot, size), coded.data(), size);
        ee.call(diff::pa(0x579420), {Arg::ptr(mt), Arg::integer(s32(key + index))});
        ee.call(diff::pa(0x1D4BA0), {Arg::ptr(slot), Arg::integer(s32(size)), Arg::ptr(mt)});
        const u32 t = ee.r32(slot), crc = ee.r32(slot + 4);
        ee.call(diff::pa(0x579420), {Arg::ptr(mt), Arg::integer(s32(key ^ t))});
        ee.call(diff::pa(0x5792E8), {Arg::ptr(lcg), Arg::integer(s32(crc))});
        ee.call(diff::pa(0x5D2750), {Arg::ptr(slot + 8), Arg::integer(s32(size - 8)), Arg::ptr(mt), Arg::ptr(lcg)});
        const bool good = t == stamp && u32(ee.call(diff::pa(0x572C90), {Arg::ptr(slot + 8), Arg::integer(s32(size - 0x40))}).v0_s32()) == crc &&
                          std::memcmp(ee.host_ptr(slot + 8, car), record.data(), car) == 0;
        if (!good && bad++ < 5) std::printf("  key 0x%08X, slot %u, stamp 0x%08X: the program reads another record\n", key, index, stamp);
    }
    std::printf("  403 slots, %d read wrong\n", bad);
    CHECK(bad == 0);
}

// A new game and a garage car as our writer makes them, read by each release's own program (US v1.01, Japan's v1.05 and the
// online public test; the interpreter has no map for Europe's): its decoder's payload size, its check and read, its write giving back the same bytes,
// the garage header. Japan's options block is longer (save/game_data.h Layout): the Japanese program refuses the US layout,
// and the online public test's has a longer profile and car record too.
TEST(disc_save_layout_each_release) {
    int checked = 0;
    for (const std::unique_ptr<Disc>& d : test::discs()) {
        if (d->info().game != Game::GT4 || d->info().region == "uk") continue;
        if (d->info().region == "kr" || d->info().region == "cn" || d->info().region == "tw") { // (the interpreter has no address map for Korea's program or the Chinese ones: program_map.h)
            std::printf("  %s: not checked (no address map in the interpreter)\n", d->info().product.c_str());
            continue;
        }
        const fs::path dir = fs::temp_directory_path() / ("gt4r-test-save-layout-" + d->info().region);
        fs::remove_all(dir);
        db::SpecDb sdb(reader(*d), config(*d).list, "american");
        save::GameSave card((dir / "memorycard").string(), save::database_codes(sdb), reader(*d), d->info().product);
        menu::GameState s;
        s.option_defaults(d->info().region);
        s.username = "Driver", s.money = 123'456;
        s.monitor_params.assign(0x2C, 1);
        const bool saved = card.save_new(s, "Game Data") == save::Result::Ok;
        CHECK(saved);
        const auto place = save::edit_place((dir / "memorycard").string(), d->info().product);
        const auto files = saved && place ? save::read_files(*place, d->info().product) : std::nullopt;
        CHECK(files.has_value());
        if (!files) continue;
        const diff::SaveCheck r = diff::check_save(*d, files->game, files->garage, {});
        std::printf("  %s: decoded %d (0x%zX bytes), valid %d, %zu bytes written differently, garage %d, money %lld\n",
                    d->info().product.c_str(), r.decoded, r.payload, r.valid, r.differ, r.garage, static_cast<long long>(r.money));
        CHECK(r.ok() && r.money == s.money);
        ++checked;
    }
    if (!checked) SKIP("set GT4R_DISC to a Gran Turismo 4 disc (US, Japan or the online public test)");
}

// The online public test's garage: a car added in the editor has no racing number in the file, as one of a save the game writes.
static void check_racing_numbers(Disc* d) {
    Edit e(*d, "gt4r-test-save-edit-numbers");
    CHECK(e.doc && e.editor);
    if (!e.doc || !e.editor) return;
    CHECK(e.editor->add_car("panda_super_ie_90", 0) == 0 && e.editor->add_car("impreza_wrx_sti_02", 1) == 1);
    e.editor->set_active(1), e.editor->set_active(0); // (each changes the word the number is in)
    CHECK(e.changed() && e.write());
    const auto saved = e.doc->state.garage;
    const auto files = save::read_files(e.doc->place(), d->info().product);
    const std::optional<Bytes> file = files ? save::unscramble(files->game, 0) : std::nullopt;
    const std::optional<Bytes> game = file ? save::from_layout(*file, save::Layout::OnlineTest) : std::nullopt;
    CHECK(game.has_value());
    if (game) {
        Bytes numbered = *game;
        save::put_racing_numbers(numbered, e.doc->state);
        CHECK(numbered == *game);
    }
    // The three native sheets have their own number after the shared bytes.
    if (file && file->size() >= 0x1363C + 0x500)
        for (size_t s = 0; s < 3; ++s) CHECK((*file)[0x1363C + s * 0x190 + 0x169] == 0xFF);
    CHECK(e.program_reads());
    const bool reopened = e.open();
    CHECK(reopened);
    if (reopened) {
        const auto& garage = e.doc->state.garage;
        for (size_t i : {0u, 1u}) {
            CHECK(i < garage.size() && i < saved.size() && saved[i].record && garage[i].record && garage[i].record->bytes == saved[i].record->bytes);
        }
        CHECK(!e.changed());
    }
    fs::remove_all(e.dir);
}

TEST(disc_save_edit_racing_numbers) { test::each_online_test_disc(check_racing_numbers); }

TEST(disc_save_edit_garage) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Edit e(*disc, "gt4r-test-saveedit-garage");
    CHECK(e.doc.has_value());
    if (!e.doc) return;
    SaveEditor& ed = *e.editor;
    // What an online race takes of a garage car: its settings must be ones the pages give (net/car_choice.h).
    const sim::Program program = sim::Program::load(*disc);
    auto online_problem = [&](int slot) {
        sim::Equipment eq;
        const u8* sheet = ed.state().garage[size_t(slot)].record->active();
        std::copy_n(sheet, eq.bytes.size(), eq.bytes.begin());
        return net::settings_problem(e.sdb, program, eq);
    };
    // Every car of the disc, as a purchase makes it.
    for (size_t i = 0; i < ed.cars().size(); ++i) CHECK(ed.add_car(ed.cars()[i].label, int(i % 3)) == int(i));
    CHECK(size_t(ed.state().garage_count()) == ed.cars().size() && ed.cars().size() >= 722);
    size_t figures = 0;
    for (size_t i = 0; i < ed.cars().size(); ++i) figures += ed.figures(int(i)).hp > 0;
    std::printf("  %zu cars added, %zu with their power shown\n", ed.cars().size(), figures);
    CHECK(figures > 690);
    // A full garage takes no more.
    while (ed.state().garage_count() < 1'000) CHECK(ed.add_car("panda_super_ie_90", 0) >= 0);
    CHECK(ed.add_car("panda_super_ie_90", 0) == -1);
    for (int i = int(ed.cars().size()); i < 1'000; ++i) ed.remove_car(i);
    CHECK(size_t(ed.state().garage_count()) == ed.cars().size() && ed.cars().size() >= 722);
    auto slot_of = [&](const char* label) {
        for (size_t i = 0; i < ed.state().garage.size(); ++i)
            if (ed.state().garage[i].used && ed.state().garage[i].car == label) return int(i);
        return -1;
    };
    // A car tuned: every kind of part it takes, each option fitted in turn.
    for (const char* label : {"impreza_wrx_sti_02", "panda_super_ie_90", "ford_gt_05", "r390_race_98"}) {
        const int slot = slot_of(label);
        CHECK(slot >= 0);
        const int stock = ed.figures(slot).hp;
        const std::vector<SaveEditor::PartKind> kinds = ed.parts(slot);
        CHECK(!ed.state().garage[size_t(slot)].record); // (looking makes no record)
        CHECK(kinds.size() > 3);
        for (const SaveEditor::PartKind& k : kinds)
            for (const SaveEditor::PartOption& o : k.options) {
                ed.fit_part(slot, k.type, o.category);
                bool fitted = false, owned = false;
                for (const SaveEditor::PartKind& now : ed.parts(slot))
                    if (now.type == k.type)
                        for (const SaveEditor::PartOption& n : now.options)
                            if (n.category == o.category) fitted = n.fitted, owned = n.owned;
                if (!fitted || !owned) std::printf("  %s: %s, %s: fitted %d, owned %d\n", label, k.name.c_str(), o.name.c_str(), fitted, owned);
                CHECK(fitted && owned);
                const std::string why = online_problem(slot);
                if (!why.empty()) std::printf("  %s: %s, %s: online, %s\n", label, k.name.c_str(), o.name.c_str(), why.c_str());
                CHECK(why.empty());
            }
        ed.own_all_parts(slot);
        for (const SaveEditor::PartKind& k : ed.parts(slot))
            if (!k.permanent)
                for (const SaveEditor::PartOption& o : k.options) CHECK(o.owned);
        // Back as it was sold: what the last options left is undone by fitting the first again.
        for (const SaveEditor::PartKind& k : kinds) ed.fit_part(slot, k.type, k.options[size_t(k.fitted)].category);
        const int again = ed.figures(slot).hp;
        if (again != stock) std::printf("  %s: %d then %d HP\n", label, stock, again);
        CHECK(std::abs(again - stock) <= 1);
    }
    // Its settings, to both ends and back as they read.
    const int sti = slot_of("impreza_wrx_sti_02");
    ed.fit_part(sti, 3, 3), ed.fit_part(sti, 11, 3), ed.fit_part(sti, 24, 4), ed.fit_part(sti, 2, 1), ed.fit_part(sti, 10, 1), ed.fit_part(sti, 27, 1);
    const std::vector<SaveEditor::Setting> settings = ed.settings(sti);
    std::printf("  %zu settings\n", settings.size());
    CHECK(settings.size() >= 25);
    for (size_t i = 0; i < settings.size(); ++i)
        for (s32 v : {settings[i].lo, settings[i].hi}) {
            ed.set_setting(sti, settings[i], v);
            s32 now = -1;
            for (const SaveEditor::Setting& s : ed.settings(sti))
                if (s.name == settings[i].name && s.group == settings[i].group) now = s.value;
            if (now != v) std::printf("  %s: set %d, reads %d\n", settings[i].name.c_str(), v, now);
            CHECK(now == v);
            const std::string why = online_problem(sti);
            if (!why.empty()) std::printf("  %s set to %d: online, %s\n", settings[i].name.c_str(), v, why.c_str());
            CHECK(why.empty());
        }
    // Every differential the car takes, its settings to both ends: still a car an online race takes.
    for (const SaveEditor::PartKind& k : ed.parts(sti))
        if (k.type == 24)
            for (const SaveEditor::PartOption& o : k.options) {
                ed.fit_part(sti, 24, o.category);
                for (const SaveEditor::Setting& s : ed.settings(sti))
                    for (s32 v : {s.lo, s.hi}) {
                        ed.set_setting(sti, s, v);
                        const std::string why = online_problem(sti);
                        if (!why.empty()) std::printf("  %s, %s set to %d: online, %s\n", o.name.c_str(), s.name.c_str(), v, why.c_str());
                        CHECK(why.empty());
                    }
            }
    ed.fit_part(sti, 24, 4);
    // The nitrous kit taken off again: the strength it was set to stays on the sheet, and the car is still one an online race takes.
    for (const SaveEditor::Setting& s : ed.settings(sti))
        if (s.group == "NOS") ed.set_setting(sti, s, s.hi);
    ed.fit_part(sti, 27, 0);
    CHECK(ed.state().garage[size_t(sti)].record->active()[sim::Equipment::NosSetting] != 0);
    {
        const std::string why = online_problem(sti);
        if (!why.empty()) std::printf("  nitrous taken off: online, %s\n", why.c_str());
        CHECK(why.empty());
    }
    ed.fit_part(sti, 27, 1);
    // The sheets are apart; the paint is the car's.
    ed.set_sheet(sti, 1);
    ed.fit_part(sti, 3, 0);
    ed.set_sheet(sti, 0);
    for (const SaveEditor::PartKind& k : ed.parts(sti))
        if (k.type == 3) CHECK(k.options[size_t(k.fitted)].category == 3);
    ed.set_car_paint(sti, 2);
    for (int s = 0; s < 3; ++s) CHECK(ed.state().garage[size_t(sti)].record->sheet(s)[0x18] == 2);
    // The condition, the odometer.
    ed.set_odometer(sti, 12'345);
    CHECK(ed.odometer(sti) == 12'345 || ed.odometer(sti) == 12'344);
    ed.set_engine(sti, SaveEditor::kWorn);
    const int worn = ed.figures(sti).hp;
    ed.set_engine(sti, SaveEditor::kRunIn);
    CHECK(ed.engine(sti) == SaveEditor::kRunIn && worn < ed.figures(sti).hp);
    ed.set_oil_used(sti, 50), ed.set_body_worn(sti, 30), ed.set_dirt(sti, 80);
    CHECK(ed.oil_used(sti) == 50 && ed.body_worn(sti) == 30 && ed.dirt(sti) == 80);
    ed.set_wheel(sti, 0, ed.wheels()[3].label), ed.set_wing(sti, ed.wings()[0].label);
    CHECK(ed.wheel(sti, 0) == ed.wheels()[3].label && ed.wing(sti) == ed.wings()[0].label);
    // Driven; another driven then.
    ed.set_active(sti);
    const int panda = slot_of("panda_super_ie_90");
    ed.set_active(panda);
    CHECK(ed.state().riding_car == panda && ed.state().garage[size_t(sti)].ride_rank == 1);
    CHECK(e.write() && e.program_reads());
    CHECK(e.open());
    CHECK(ed.state().riding_car == panda && ed.wheel(sti, 0) == ed.wheels()[3].label && ed.dirt(sti) == 80 && ed.odometer(sti) >= 12'344);
    // Removing the car driven leaves none, as selling it does.
    ed.remove_car(panda);
    CHECK(ed.state().riding_car == -1 && size_t(ed.state().garage_count()) == ed.cars().size() - 1);
    CHECK(e.write() && e.program_reads());
}

TEST(disc_save_edit_prologue) {
    Disc* disc = test::prologue_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 Prologue disc");
    menu::GameState s;
    s.username = "ABC";
    save::EditFiles files;
    files.game = save::write_prologue(s);
    std::optional<save::SaveDocument> doc = save::SaveDocument::from_files(files, {}, "BISCPS-15055");
    CHECK(doc.has_value());
    menu::RuntimeConfig c = config(*disc);
    c.region = "jp", c.language = "JP";
    menu::PrologueSaveEditor ed(reader(*disc), c);
    ed.start(doc->state);
    std::printf("  %zu tests\n", ed.tests().size());
    CHECK(ed.tests().size() >= 40);
    if (ed.tests().empty()) return;
    doc->state = ed.state();
    CHECK(!doc->changed());
    for (size_t i = 0; i < ed.tests().size(); ++i) {
        ed.set_medal(i, 3);
        CHECK(ed.tests()[i].medal == 3 && (!ed.tests()[i].limit[3] || ed.tests()[i].best == ed.tests()[i].limit[3]));
    }
    ed.set_medal(1, 2);
    CHECK(ed.tests()[1].medal == 2 && ed.tests()[1].best == ed.tests()[1].limit[2]);
    ed.set_medal(2, 0);
    CHECK(ed.tests()[2].medal == 0 && ed.tests()[2].best == menu::kNoTime);
    ed.set_name("xyz");
    doc->state = ed.state();
    const std::optional<save::EditFiles> out = doc->files();
    CHECK(out.has_value());
    if (!out) return;
    const bool japan = disc->info().serial == "SCPS_150.55"; // (the program's own reader and writer, at its addresses)
    const diff::SaveCheck r = japan ? diff::check_prologue_save(*disc, out->game) : diff::SaveCheck{};
    if (japan && !r.ok()) std::printf("  the program: ran %d, valid %d, %zu bytes written differently (first 0x%zX)\n", r.ran, r.valid, r.differ, r.first);
    CHECK(!japan || r.ok());
    const std::optional<save::SaveDocument> back = save::SaveDocument::from_files(*out, {}, "BISCPS-15055");
    CHECK(back && back->state.username == "XYZ");
}

// A game of the online public test's layout (the beta, Spec II) whose network option holds Spec II's settings text, edited in the
// save editor (credits and name) and written: the game reads the text back as it was, and only the name's bytes and the check word
// of the game data differ. The editor does not show the text; it keeps the file's own bytes.
static void check_settings_text(Disc* disc) {
    const std::string text = "r=5;o=-1;u=1;t=-1;as=-1;so=1;vm=1;c=6;g=0;tm=2";
    Edit e(*disc, "gt4r-test-saveedit-settings-text", {{"entrance_addr", text}});
    CHECK(e.doc && e.editor);
    if (!e.doc || !e.editor) return;
    auto as_the_game_reads = [&] {
        save::GameSave card((e.dir / "memorycard").string(), save::database_codes(e.sdb), reader(*disc), disc->info().product);
        menu::GameState s;
        return card.load(s) == save::Result::Ok ? s : menu::GameState{};
    };
    CHECK(as_the_game_reads().option_text("entrance_addr") == text);
    const auto before = save::read_files(e.doc->place(), disc->info().product);
    e.editor->set_money(e.editor->state().money + 1), e.editor->set_name("Other");
    CHECK(e.write());
    const auto after = save::read_files(e.doc->place(), disc->info().product);
    const menu::GameState back = as_the_game_reads();
    CHECK(back.option_text("entrance_addr") == text && back.money == 10'001 && back.username == "Other");
    const std::optional<Bytes> a = before ? save::unscramble(before->game, 0) : std::nullopt;
    const std::optional<Bytes> b = after ? save::unscramble(after->game, 0) : std::nullopt;
    CHECK(a && b && a->size() == b->size());
    if (!a || !b || a->size() != b->size()) return;
    size_t differ = 0;
    for (size_t i = 0; i < a->size(); ++i) differ += (*a)[i] != (*b)[i];
    std::printf("  %zu bytes differ\n", differ);
    CHECK(differ > 0 && differ <= 12);
    fs::remove_all(e.dir);
}

TEST(disc_save_edit_keeps_the_settings_text) { test::each_online_test_disc(check_settings_text); }

// Garage cars as the game can make them, each an online race takes (net/car_choice.h): every third car of the disc with a wheel
// and a wing, the last option of each kind of part then the first, every setting to its ends and its middle.
TEST(disc_save_edit_online_garage_cars) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Edit e(*disc, "gt4r-test-saveedit-online");
    CHECK(e.doc && e.editor);
    if (!e.doc || !e.editor) return;
    SaveEditor& ed = *e.editor;
    const sim::Program program = sim::Program::load(*disc);
    std::map<std::string, int> seen;
    int cars = 0, checks = 0;
    const net::CarBuilder builder(e.sdb, program, reader(*disc)), other(e.sdb, program, reader(*disc));
    for (size_t i = 0; i < ed.cars().size(); i += 3) {
        const int slot = ed.add_car(ed.cars()[i].label, 0);
        if (slot < 0) continue;
        auto problem = [&](const std::string& what) {
            sim::Equipment eq;
            std::copy_n(ed.state().garage[size_t(slot)].record->active(), eq.bytes.size(), eq.bytes.begin());
            std::string w = net::settings_problem(e.sdb, program, eq);
            if (w.empty()) {
                net::CarChoice c;
                c.label = ed.cars()[i].label, c.garage = true, c.equipment = eq;
                const menu::CarRecord& rec = *ed.state().garage[size_t(slot)].record;
                std::copy_n(rec.bytes.begin() + 0x498, c.condition.size(), c.condition.begin());
                c.paint = u8(std::max<int>(0, gt3r::s8(eq.b(0x18))));
                c.digest = builder.digest(c);
                w = other.problem(c);
            }
            ++checks;
            if (!w.empty() && seen[w + " / " + what]++ < 2) std::printf("  %s: %s: %s\n", ed.cars()[i].label.c_str(), what.c_str(), w.c_str());
        };
        if (!ed.wheels().empty()) ed.set_wheel(slot, 0, ed.wheels()[i % ed.wheels().size()].label);
        if (!ed.wings().empty()) ed.set_wing(slot, ed.wings()[i % ed.wings().size()].label);
        problem("wheel and wing");
        for (int pass = 0; pass < 2; ++pass) {
            for (const SaveEditor::PartKind& k : ed.parts(slot)) {
                if (k.options.size() < 2) continue;
                ed.fit_part(slot, k.type, k.options[pass ? 1 : k.options.size() - 1].category);
                problem("fit " + k.name);
            }
            for (const SaveEditor::Setting& s : ed.settings(slot))
                for (s32 v : {s.lo, s.hi, (s.lo + s.hi) / 2}) {
                    ed.set_setting(slot, s, v);
                    problem(s.name);
                }
        }
        ed.remove_car(slot);
        ++cars;
    }
    std::printf("  %d cars, %d checks, %zu kinds of refusal\n", cars, checks, seen.size());
    for (const auto& [k, n] : seen) std::printf("    %5d  %s\n", n, k.c_str());
    CHECK(cars > 230 && checks > 40'000 && seen.empty());
}
