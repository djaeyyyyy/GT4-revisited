// The Replay Theater: the title's third item runs the program's load_replay sequence (the
// project labomode at ReplayTheaterRoot); its card manager lists the replays saved in the data
// folder's replays/; Play loads the one chosen and the sequence shows it ("replay", with its
// file); after it the theater comes back; Exit returns to the title.

#include "menu_run_flow.h"

#include "gt4r/race/replay_file.h"
#include "gt4r/save/best_lap_card.h"
#include "gt4r/save/card_icon.h"
#include "gt4r/save/replay_list.h"
#include "gt4r/save/photo_file.h"
#include "gt4r/menu/game_internal.h"

#include "base/file.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace {

void write_replay(const std::filesystem::path& p, const std::string& course, const std::string& car, const std::string& race = "sample_entry_6", const std::string& game = {}, const std::string& mode = {}, const std::string& title = {}) {
    race::ReplayFile f;
    f.course = course, f.sequence = "single_race", f.race = race, f.laps = 2;
    f.cars.push_back({car, 0});
    f.game = game, f.mode = mode, f.title = title;
    const Bytes b = f.encode();
    std::ofstream out(p, std::ios::binary);
    out.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
}

std::string pages(Flow& f) {
    std::string out;
    for (const auto& p : f.rt->open_pages()) out += p->name + " ";
    return out + "[" + f.focus() + "]";
}

// From the title: the Replay Theater's page.
bool to_replay_theater(Flow& f) {
    if (!test::title_item(*f.rt, "ReplayTheater")) return false;
    f.press({menu::Key::Accept});
    if (!f.rt->finished() || !f.rt->advance()) return false;
    f.rt->settle();
    return f.page() == "ReplayTheaterRoot";
}

// A replay shown (the app's part): the theater again, `frames` frames run on it, then Exit back to the title.
void replay_shown_to_title(Flow& f, int frames = 0) {
    menu::GameState& g = f.rt->game();
    g.next_sequence.clear(), g.last_sequence = "replay";
    CHECK(f.rt->advance());
    f.rt->settle();
    CHECK(f.page() == "ReplayTheaterRoot");
    f.frames(frames);
    CHECK(f.focus_on("Exit"));
    f.press({menu::Key::Accept});
    CHECK(f.rt->finished() && !f.rt->race_request() && f.rt->wanted_project() == "arcade");
    CHECK(f.rt->advance());
    f.rt->settle();
    CHECK(f.page() == "TopRoot");
}

} // namespace

TEST(disc_menu_replay_theater) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-menu-test-replays";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "replays");
    write_replay(dir / "replays" / "tsukuba-20261124-101500.gt4rrep", "tsukuba", "panda_super_ie_90");
    // Prologue's in the same folder: one that says so, and one that does not, with no title as its menus save them. Neither listed.
    write_replay(dir / "replays" / "prologue-new.gt4rrep", "tsukuba", "panda_super_ie_90", "sample_entry_6", race::ReplayFile::kPrologue, "ARCADE_TIME_TRIAL");
    write_replay(dir / "replays" / "prologue-old.gt4rrep", "tsukuba", "panda_super_ie_90", "sample_entry_6", "", "ARCADE_TIME_TRIAL");
    write_replay(dir / "replays" / "titled.gt4rrep", "tsukuba", "panda_super_ie_90", "sample_entry_6", "", "ARCADE_TIME_TRIAL", "A lap");
    Flow f(*disc, "US", dir.string());
    CHECK(f.boot_to_title());
    {
        const std::vector<std::string> listed = menu::replays_for(*menu::natives_of(*f.rt), "MODE_LOAD_REPLAY");
        CHECK(listed.size() == 2);
        for (const std::string& path : listed) CHECK(path.find("prologue-") == std::string::npos);
        std::filesystem::remove(dir / "replays" / "titled.gt4rrep");
    }
    CHECK(test::title_item(*f.rt, "ReplayTheater"));
    f.press({menu::Key::Accept});
    CHECK(f.rt->finished() && !f.rt->race_request());
    CHECK(f.rt->advance());
    f.rt->settle();
    std::printf("  the theater: %s\n", pages(f).c_str());
    for (const auto& line : f.rt->log())
        if (line.find("script error") != std::string::npos) std::printf("  %s\n", line.c_str());
    CHECK(f.rt->project() && f.rt->project()->name() == "labomode" && f.page() == "ReplayTheaterRoot");
    // The list shows the replay: with no title, by its file's name.
    CHECK(f.text_of("title") == "tsukuba-20261124-101500");
    // Right to the list, Accept chooses the replay, right to Play, Accept: the replay is loaded
    // and the theater's project ends asking for it to be shown.
    f.press({menu::Key::Right});
    CHECK(f.focus() == "List");
    f.press({menu::Key::Accept, menu::Key::Right});
    CHECK(f.focus() == "Play");
    f.press({menu::Key::Accept});
    const std::optional<menu::RaceRequest> replay = f.rt->race_request();
    CHECK(f.rt->finished() && replay && replay->sequence == "replay");
    if (replay) CHECK(replay->replay_file == (dir / "replays" / "tsukuba-20261124-101500.gt4rrep").string());
    replay_shown_to_title(f);
    std::printf("  back at %s\n", pages(f).c_str());
    CHECK(f.clean());
}

// The online public test's two USB commands: a replay of the list copied to the data folder's usb/, and the one there copied back
// to the replays; with nothing there, its page says that no file was found.
static void on_disc_menu_replay_theater_usb(Disc* beta) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-menu-test-usb";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "replays");
    const std::string name = "tsukuba-20261124-101500.gt4rrep";
    write_replay(dir / "replays" / name, "tsukuba", "panda_super_ie_90");
    const Bytes whole = gt3r::read_host_file((dir / "replays" / name).string()).value_or(Bytes{});
    Flow f(*beta, "US", dir.string());
    CHECK(f.boot_to_title());
    CHECK(to_replay_theater(f));
    // A command's questions and messages answered with the button that goes on, until the theater's page is back.
    auto command = [&](const char* button) {
        std::string seen;
        if (!f.focus_on(button)) return std::string("no button");
        f.press({menu::Key::Accept});
        for (int i = 0; i < 12 && f.page() != "ReplayTheaterRoot"; ++i) {
            seen += f.page() + "[" + f.focus() + "] ";
            for (const char* on : {"Yes", "OK"})
                if (f.focus_on(on)) break;
            f.press({menu::Key::Accept});
            f.frames(90);
            f.rt->settle();
        }
        return seen;
    };
    CHECK(!command("USBLoad").empty() && f.page() == "ReplayTheaterRoot"); // (no file there)
    CHECK(std::filesystem::exists(dir / "replays" / name) && !std::filesystem::exists(dir / "usb" / name));
    // The replay is chosen in the list, then the command.
    CHECK(f.focus_on("List"));
    f.press({menu::Key::Accept});
    std::printf("  to USB: %s\n", command("USBSave").c_str());
    CHECK(gt3r::read_host_file((dir / "usb" / name).string()).value_or(Bytes{}) == whole && !whole.empty());
    std::filesystem::remove(dir / "replays" / name);
    std::printf("  from USB: %s\n", command("USBLoad").c_str());
    CHECK(gt3r::read_host_file((dir / "replays" / name).string()).value_or(Bytes{}) == whole);
    // One there that cannot be read leaves the replay of its name as it is.
    std::ofstream(dir / "usb" / name, std::ios::binary | std::ios::trunc).close();
    std::printf("  from USB, nothing in it: %s\n", command("USBLoad").c_str());
    CHECK(gt3r::read_host_file((dir / "replays" / name).string()).value_or(Bytes{}) == whole);
    CHECK(f.clean());
    std::filesystem::remove_all(dir);
}
TEST(disc_menu_replay_theater_usb) { test::each_online_test_disc(on_disc_menu_replay_theater_usb); }

// Prologue's: the title's item runs the project memcard on its list of replays (MODE_LOAD_REPLAY), with the game's own saves
// (no card) too. The list holds Prologue's replays alone; a replay chosen and loaded is shown, then the list again; Cancel
// returns to the title.
TEST(disc_prologue_replay_theater) {
    Disc* disc = nullptr;
    for (const std::unique_ptr<Disc>& d : test::discs())
        if (d->info().game == Game::Prologue) disc = d.get();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 Prologue disc");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-menu-test-prologue-replays";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "replays");
    Flow f(*disc, disc->info().language, dir.string(), false);
    f.rt->boot();
    f.rt->start_project("prologue");
    f.rt->settle();
    CHECK(f.page() == "SchoolRoot");
    auto theater = [&f] {
        f.rt->game().next_sequence = "load_replay"; // (as the item ReplayTheater)
        f.rt->finish();
        CHECK(!f.rt->race_request() && f.rt->advance());
        f.rt->settle();
        CHECK(f.rt->project()->name() == "memcard" && f.page() == "FileSelector");
    };
    auto title = [&f] {
        CHECK(f.rt->finished() && !f.rt->race_request() && f.rt->advance());
        f.rt->settle();
        std::printf("  back at %s of %s\n", pages(f).c_str(), f.rt->project()->name().c_str());
        CHECK(f.rt->project()->name() == "prologue" && f.page() == "SchoolRoot" && f.rt->sequence() == "menu");
        CHECK(f.focus() == "SelectBar" && f.rt->focused()->index() == 5); // (the item again)
    };
    // No replay: the page says so, and Cancel leaves it.
    theater();
    std::printf("  no replay: %s\n", pages(f).c_str());
    CHECK(f.rt->current_page()->child("message")->data.number("visible", 1) == 1);
    f.press({menu::Key::Accept, menu::Key::Cancel});
    title();
    // A replay of this disc's, one of a car that is not on it, one run in Gran Turismo 4, one of an event not on it.
    menu::Database& db = menu::natives_of(*f.rt)->db();
    const std::filesystem::path own = dir / "replays" / "own.gt4rrep";
    CHECK(!db.courses.empty() && !db.cars.empty());
    write_replay(own, db.courses[0].label, db.cars[0].label, "");
    write_replay(dir / "replays" / "other.gt4rrep", db.courses[0].label, "no_such_car", "");
    write_replay(dir / "replays" / "gt4.gt4rrep", db.courses[0].label, db.cars[0].label, "", race::ReplayFile::kGt4);
    write_replay(dir / "replays" / "event.gt4rrep", db.courses[0].label, db.cars[0].label, "no_such_event");
    theater();
    const std::shared_ptr<menu::LiveWidget> list = f.rt->current_page()->child("info")->child("FileList");
    std::printf("  one replay: %s, %zu rows\n", pages(f).c_str(), list->children.size());
    CHECK(list->children.size() == 1);
    const std::string title_text = list->children[0]->child("title")->data.text("text");
    std::printf("  its title %s, its car %s\n", title_text.c_str(), list->children[0]->child("car")->data.text("text").c_str());
    CHECK(title_text == db.courses[0].name);
    // Chosen: the page asks first, No focused (its script's choice).
    f.press({menu::Key::Accept});
    CHECK(f.page() == "YesNoDialog" && f.focus() == "No");
    f.press({menu::Key::Left, menu::Key::Accept});
    const std::optional<menu::RaceRequest> replay = f.rt->race_request();
    CHECK(f.rt->finished() && replay && replay->sequence == "replay" && replay->replay_file == own.string());
    // Shown (the app's part), the list again with nothing loaded; Cancel: the title.
    f.rt->game().next_sequence.clear(), f.rt->game().last_sequence = "replay";
    CHECK(f.rt->advance());
    f.rt->settle();
    CHECK(f.page() == "FileSelector");
    f.press({menu::Key::Cancel});
    title();
    CHECK(f.clean());
    std::filesystem::remove_all(dir);
}

// The Demo tab: its list, a demo chosen and played: the theater's project ends asking for the disc's recorded race.
TEST(disc_menu_replay_theater_demo) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-menu-test-demos";
    std::filesystem::create_directories(dir);
    Flow f(*disc, "US", dir.string());
    CHECK(f.boot_to_title());
    CHECK(to_replay_theater(f));
    f.press({menu::Key::Up, menu::Key::Accept});
    std::printf("  the theater: %s\n", pages(f).c_str());
    if (test::online_test(*disc)) { // (its disc has no recorded races: the tab's list is empty, and nothing plays)
        f.press({menu::Key::Right, menu::Key::Accept, menu::Key::Accept});
        CHECK(!f.rt->race_request() && f.clean());
        return;
    }
    f.press({menu::Key::Right});
    CHECK(f.focus() == "List");
    f.press({menu::Key::Down, menu::Key::Accept, menu::Key::Right});
    CHECK(f.focus() == "Play");
    f.press({menu::Key::Accept});
    CHECK(f.rt->finished() && f.rt->game().replay_file == "replay/Rdemo1/Rdemo1");
    const std::optional<menu::RaceRequest> race = f.rt->race_request();
    CHECK(race && race->sequence == "replay" && race->replay_file == "replay/Rdemo1/Rdemo1");
    CHECK(f.clean());
}

// Save Replay: the race's menus open labomode on its save page, the run as the list's new file; its title is the mode's name
// and number, the keyboard gives it another, and saveNew writes it.
TEST(disc_menu_save_replay) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-menu-test-save-replay";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "replays");
    Flow f(*disc, "US", dir.string());
    CHECK(f.boot_to_title());
    menu::GameState& g = f.rt->game();
    auto q = std::make_shared<menu::GameState::PendingReplay>();
    q->course = "tsukuba", q->car = "panda_super_ie_90", q->mode = "GTMODE_LICENSE_B", q->submode = 3, q->time_ms = 61234, q->kb = 40;
    q->picture.assign(64 * 64, 0xFF336699u);
    std::vector<std::pair<std::string, std::string>> saved;
    q->save = [&](const std::string& title, const std::string& path) {
        saved.emplace_back(title, path);
        write_replay(dir / "replays" / "new.gt4rrep", "tsukuba", "panda_super_ie_90");
        return true;
    };
    g.pending_replay = q;
    g.next_menu_arg = "MODE_SAVE_FULL_REPLAY";
    f.rt->start_project("labomode");
    f.rt->settle();
    CHECK(f.page() == "SaveReplayRoot");
    std::printf("  %s: %s\n", pages(f).c_str(), f.text_of("title").c_str());
    f.press({menu::Key::Accept}); // Create new file: the keyboard, on enter
    f.rt->settle();
    std::printf("  %s\n", pages(f).c_str());
    f.press({menu::Key::Accept}); // enter
    f.rt->settle();
    for (int i = 0; i < 6 && saved.empty(); ++i) f.press({menu::Key::Accept}), f.rt->settle();
    std::printf("  saved %zu: \"%s\" over \"%s\"\n", saved.size(), saved.empty() ? "" : saved[0].first.c_str(), saved.empty() ? "" : saved[0].second.c_str());
    CHECK(saved.size() == 1 && !saved.empty() && !saved[0].first.empty() && saved[0].first.back() == '3' && saved[0].second.empty());
    CHECK(f.clean());
}

TEST(best_lap_folder_fields_and_overwrite) {
    namespace fs = std::filesystem;
    const fs::path card = fs::temp_directory_path() / "gt4r-best-lap-names";
    fs::remove_all(card);
    const std::string product = "BASCUS-97436";
    save::ReplayParticulars p;
    p.mode = 4, p.submode = 1, p.license = true;
    const Bytes data(1024, 42);
    auto write = [&](const std::string& over, std::string& folder) {
        return save::write_best_lap(card.string(), product, {}, data, p, 104, {}, "Best lap replay", over, &folder);
    };
    std::string first, second, replacement;
    CHECK(write("", first) == save::Result::Ok);
    CHECK(first == product + "BemU5YYY");
    CHECK(write("", second) == save::Result::Ok);
    CHECK(second == product + "B" + save::folder_letters(0x100808868ull));
    CHECK(fs::is_regular_file(card / first / first) && fs::is_regular_file(card / second / "thumbnail"));
    // The chosen file survives both invalid data and an invalid target.
    CHECK(save::write_best_lap(card.string(), product, {}, {}, p, 104, {}, "", first) == save::Result::InvalidFile);
    CHECK(write("BASCUS-97328BemU5YYY", replacement) == save::Result::InvalidFile);
    CHECK(fs::is_regular_file(card / first / first));
    p.submode = -1, p.mode = 2, p.license = false, p.spectator = true;
    CHECK(write(first, replacement) == save::Result::Ok);
    CHECK(replacement == product + "B" + save::folder_letters(0x2017F8468ull));
    CHECK(!fs::exists(card / first) && fs::is_regular_file(card / replacement / replacement));
    CHECK(fs::is_regular_file(card / second / second));
    fs::remove_all(card);
}

// Load Best Lap Replay (the race's menus' LOAD_GHOST: labomode in MODE_LOAD_BESTLAP_REPLAY): the list holds the best lap replays (a
// card's folders <product>B..., save/best_lap_card.h) of the race's course and car alone, not full replays nor another course's.
TEST(disc_menu_load_best_lap_list) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-menu-test-bestlap";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "replays");
    std::filesystem::create_directories(dir / "memorycard");
    Flow f(*disc, "US", dir.string());
    CHECK(f.boot_to_title());
    menu::Database& db = menu::natives_of(*f.rt)->db();
    auto best = [&](const std::string& title, const std::string& course, const std::string& car, bool license = false) {
        save::ReplayParticulars p;
        p.license = license;
        p.title = title, p.course_label = course, p.car = db.code(menu::kCarTable, car), p.course = db.code(menu::kCourseTable, course), p.time_ms = 83'457, p.mode = 2;
        const Bytes data(0x2000, 0x5A); // (the list reads the particulars; the data file is not opened)
        CHECK(save::write_best_lap((dir / "memorycard").string(), disc->info().product, {}, data, p, 0, {}, "Best lap replay", "") == save::Result::Ok);
    };
    best("mine", "tsukuba", "ka_01");
    best("other course", "fuji_90s", "ka_01");
    best("other car", "tsukuba", "panda_super_ie_90");
    write_replay(dir / "replays" / "tsukuba-20261124-101500.gt4rrep", "tsukuba", "ka_01");
    menu::GameState& g = f.rt->game();
    g.race.course = "tsukuba", g.race.car = "ka_01";
    g.next_menu_arg = "MODE_LOAD_BESTLAP_REPLAY";
    f.rt->start_project("labomode");
    f.rt->settle();
    std::printf("  the load page: %s, first row %s\n", pages(f).c_str(), f.text_of("title").c_str());
    CHECK(f.page() == "LoadReplayRoot" && f.text_of("title") == "mine");
    // The stripe over the row's picture: a best lap's, a license test's its own.
    const auto stripe = [&f] {
        std::string out;
        const std::function<void(const menu::LiveWidget&)> look = [&](const menu::LiveWidget& w) {
            if (!w.list_items.empty()) // (a list's rows as drawn)
                for (const auto& row : w.children)
                    if (const auto icon = row->child("Icon"); icon && out.empty())
                        for (const char* name : {"bg_best", "bg_full", "bg_license"})
                            if (const auto c = icon->child(name); c && c->data.number("visible", 1) != 0) out += std::string(name) + " ";
            for (const auto& c : w.children) look(*c);
        };
        if (f.rt->current_page()) look(*f.rt->current_page());
        return out;
    };
    CHECK(stripe() == "bg_best ");
    std::filesystem::remove_all(dir / "memorycard");
    std::filesystem::create_directories(dir / "memorycard");
    best("a test's", "tsukuba", "ka_01", true);
    g.next_menu_arg = "MODE_LOAD_BESTLAP_REPLAY";
    f.rt->start_project("labomode");
    f.rt->settle();
    std::printf("  a license test's: %s, stripe %s\n", f.text_of("title").c_str(), stripe().c_str());
    CHECK(f.text_of("title") == "a test's" && stripe() == "bg_license ");
    std::filesystem::remove_all(dir);
}

// A best lap's icon on the card: the disc's of its kind with the run's own picture in it; without a picture the disc's as it is.
TEST(disc_best_lap_icon) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const save::GameSave::Reader reader = test::reader(*disc);
    const std::filesystem::path card = std::filesystem::temp_directory_path() / "gt4r-best-lap-icon";
    std::filesystem::remove_all(card);
    std::vector<u32> picture(size_t(save::kIconPicture) * save::kIconPicture);
    for (size_t i = 0; i < picture.size(); ++i) picture[i] = 0xFF000000u | u32(i % 32 * 8) | u32(i / 64 % 32 * 8) << 8 | u32(i / 7 % 32 * 8) << 16;
    const Bytes data(0x2000, 0x5A);
    for (const bool license : {false, true}) {
        const std::optional<Bytes> own = reader(save::best_lap_icon(license));
        CHECK(own.has_value());
        if (!own) continue;
        for (const bool with : {false, true}) {
            save::ReplayParticulars p;
            p.license = license;
            std::string folder;
            CHECK(save::write_best_lap(card.string(), disc->info().product, reader, data, p, 0, with ? picture : std::vector<u32>{}, "Best lap replay", "", &folder) == save::Result::Ok);
            std::ifstream in(card / folder / "icon0.ico", std::ios::binary);
            const Bytes icon((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (!with) {
                CHECK(icon == *own);
                continue;
            }
            const std::optional<std::vector<u32>> back = save::icon_picture(icon);
            CHECK(back && back->size() == picture.size());
            size_t same = 0;
            for (size_t i = 0; back && i < picture.size(); ++i) same += ((*back)[i] & 0xF8F8F8) == (picture[i] & 0xF8F8F8);
            CHECK(same == picture.size());
        }
    }
    std::filesystem::remove_all(card);
}

// The play list's file (FileGT4ReplayList): 400 u64 entries, the count at 0xC80, 0xCC0 bytes; an entry is a card folder's
// letters as a number with the letter after the product on top.
TEST(save_replay_list_layout) {
    const std::vector<u64> entries = {0x52000000000123ull, 0x42000003FFFFFFFFull, 0x2Aull};
    const Bytes b = save::encode_play_list(entries);
    CHECK(b.size() == 0xCC0 && rd32(b, 0xC80) == 3 && rd32(b, 0) == 0x123 && rd32(b, 4) == 0x520000);
    const std::optional<std::vector<u64>> back = save::decode_play_list(b);
    CHECK(back && *back == entries);
    Bytes bad = b;
    bad[0xC80] = 0x91, bad[0xC81] = 0x01; // 401
    CHECK(!save::decode_play_list(bad));
    // "BASCUS-97328R" and seven letters: 'R' on top, the letters' number below (the first letter the lowest six bits).
    const std::optional<u64> e = save::folder_entry("BASCUS-97328RzYYYYYY", "BASCUS-97328");
    CHECK(e && *e == (u64('R') << 56 | 1));
    CHECK(!save::folder_entry("BASCUS-97328R", "BASCUS-97328"));
}

// The Replay Theater's play list: ToListMov puts the chosen replay on the card's list (asked first to make the list), the
// PlayList folder lists it, its Play plays the list one replay after another from the demonstration's count until the player
// ends one; shuffled, in the order the program draws from the seed.
TEST(disc_menu_replay_play_list) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-menu-test-playlist";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "replays");
    std::filesystem::create_directories(dir / "memorycard");
    const std::filesystem::path a = dir / "replays" / "tsukuba-20261124-101500.gt4rrep", b = dir / "replays" / "fuji_90s-20261124-101600.gt4rrep";
    write_replay(a, "tsukuba", "panda_super_ie_90");
    write_replay(b, "fuji_90s", "panda_super_ie_90");
    std::filesystem::last_write_time(a, std::filesystem::last_write_time(b) - std::chrono::seconds(60)); // (b the newest: first)
    Flow f(*disc, "US", dir.string());
    CHECK(f.boot_to_title());
    CHECK(to_replay_theater(f));
    // The first replay chosen, ToListMov: no list yet, the page asks to make one (and how much room it takes).
    f.press({menu::Key::Right, menu::Key::Accept});
    CHECK(f.focus_on("ToListMov"));
    std::printf("  %s\n", pages(f).c_str());
    f.press({menu::Key::Accept});
    for (int i = 0; i < 4 && !save::ReplayList((dir / "memorycard").string(), {}, disc->info().product).exists(); ++i) {
        std::printf("  asked: %s\n", pages(f).c_str());
        f.press({menu::Key::Accept});
        f.rt->settle();
    }
    std::vector<u64> on_card;
    CHECK(save::ReplayList((dir / "memorycard").string(), {}, disc->info().product).load(on_card) == save::Result::Ok && on_card.size() == 1);
    // The second too: the list is there, it is written at once.
    f.press({menu::Key::Accept}); // (save_done)
    f.press({menu::Key::Left});
    std::printf("  back: %s\n", pages(f).c_str());
    f.press({menu::Key::Down, menu::Key::Accept});
    std::printf("  then: %s\n", pages(f).c_str());
    CHECK(f.focus_on("ToListMov"));
    f.press({menu::Key::Accept});
    f.rt->settle();
    CHECK(save::ReplayList((dir / "memorycard").string(), {}, disc->info().product).load(on_card) == save::Result::Ok && on_card.size() == 2);
    std::printf("  on the card: %zu, %s\n", on_card.size(), pages(f).c_str());
    // The PlayList folder: its two rows, the newest added on top (addPlayList's rotate).
    CHECK(f.focus_on("PlayList"));
    f.press({menu::Key::Accept});
    f.rt->settle();
    std::printf("  the list: %s, first row %s\n", pages(f).c_str(), f.text_of("title").c_str());
    CHECK(f.text_of("title") == "tsukuba-20261124-101500");
    // Play: the list from the demonstration's count, the next after each replay, until the player ends one.
    menu::GameState& g = f.rt->game();
    g.demonstration.card_at = 0;
    CHECK(f.focus_on("Play"));
    f.press({menu::Key::Accept});
    std::optional<menu::RaceRequest> replay = f.rt->race_request();
    CHECK(f.rt->finished() && replay && replay->sequence == "replay" && replay->replay_file == a.string());
    CHECK(menu::play_list_next(*f.rt, false) && g.replay_file == b.string());
    CHECK(menu::play_list_next(*f.rt, false) && g.replay_file == a.string()); // (past the end, the first again)
    CHECK(!menu::play_list_next(*f.rt, false, true) && !g.replay_list);
    // A replay gone from the card is passed over.
    std::filesystem::remove(b);
    CHECK(menu::play_list_next(*f.rt, true) && g.replay_file == a.string());
    CHECK(!menu::play_list_next(*f.rt, false)); // (missed as many times as the list is long: over)
    // Shuffled: 0x6012C0's order from the seed: for two, the second swapped with the first when the draw x 2 is 0. Seed 1's
    // first draw is 1791095845, under 2^31: the two swap, so the second replay plays first.
    write_replay(b, "fuji_90s", "panda_super_ie_90");
    g.options["replay_play_mode"] = std::string("SHUFFLE");
    g.demonstration.card_seed = 1, g.demonstration.card_at = 0;
    const bool played = menu::play_list_next(*f.rt, true);
    std::printf("  shuffled (%s): %d %s\n", g.option_text("replay_play_mode").c_str(), played, g.replay_file.c_str());
    CHECK(played && g.replay_file == b.string());
    CHECK(menu::play_list_next(*f.rt, false) && g.replay_file == a.string());
    CHECK(f.clean());
    std::filesystem::remove_all(dir);
}

// Each game's list of replays by what the files are: whole, cut, damaged in their recordings, of the states' layout, empty. Gran
// Turismo 4 lists all but Prologue's, one it cannot read whatever game it says; Prologue lists its own that it can read.
static void on_replays_of_each_game(Disc* disc) {
    const bool prologue = disc->info().game == Game::Prologue;
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-menu-test-each-game";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "replays");
    Flow f(*disc, prologue ? disc->info().language : "US", dir.string(), !prologue);
    f.rt->boot();
    f.rt->start_project(prologue ? "prologue" : f.rt->first_project());
    menu::GameNatives& n = *menu::natives_of(*f.rt);
    const auto now = std::filesystem::file_time_type::clock::now();
    std::vector<std::string> expected;
    int minutes = 0;
    const auto put = [&](const std::string& name, const Bytes& b, bool gt4_lists, bool prologue_lists) {
        const std::filesystem::path p = dir / "replays" / (name + ".gt4rrep");
        std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
        std::filesystem::last_write_time(p, now - std::chrono::minutes(++minutes)); // (each older than the last: listed in this order)
        if (prologue ? prologue_lists : gt4_lists) expected.push_back(p.string());
    };
    const auto refused = [](const Bytes& b) {
        try {
            race::ReplayFile::decode(b);
            return false;
        } catch (const std::exception&) {
            return true;
        }
    };
    CHECK(!n.db().courses.empty() && !n.db().cars.empty());
    for (const std::string& game : {std::string(race::ReplayFile::kGt4), std::string(race::ReplayFile::kPrologue), std::string()})
        for (const bool titled : {false, true}) {
            race::ReplayFile r;
            r.course = n.db().courses[0].label, r.cars.push_back({n.db().cars[0].label, 0});
            r.game = game, r.mode = "ARCADE_TIME_TRIAL", r.title = titled ? "A lap" : "";
            Bytes record(50000);
            for (size_t i = 0; i < record.size(); ++i) record[i] = u8(i * i >> 7);
            r.other.emplace_back(race::ReplayFile::kWorldRecord, record);
            const Bytes whole = r.encode();
            const std::string name = (game.empty() ? "unsaid" : game) + (titled ? "-titled" : "-plain");
            // (Prologue takes one that does not say its game by its course and cars alone.)
            const bool of_prologue = game.empty() ? !titled : game == race::ReplayFile::kPrologue;
            put(name, whole, !of_prologue, game != race::ReplayFile::kGt4);
            put(name + "-cut", Bytes(whole.begin(), whole.end() - 100), true, false);
            Bytes damaged = whole;
            for (size_t i = damaged.size() - 600; i < damaged.size(); ++i) damaged[i] = 0xFF;
            CHECK(refused(damaged) && damaged.size() > race::ReplayFile::kStartBytes + 600);
            put(name + "-damaged", damaged, true, false);
            Bytes states = whole;
            states[7] = '1';
            put(name + "-states", states, true, false);
        }
    put("empty", {}, true, false);
    put("no-replay", Bytes(5000, 7), true, false);
    const std::vector<std::string> listed = menu::replays_for(n, "MODE_LOAD_REPLAY");
    std::printf("  %s: %zu of %d listed\n", disc->info().serial.c_str(), listed.size(), minutes);
    CHECK(listed == expected);
    std::filesystem::remove_all(dir);
}
TEST(disc_replays_of_each_game) {
    bool any = false;
    for (const std::unique_ptr<Disc>& d : test::discs()) any = true, on_replays_of_each_game(d.get());
    if (!any) SKIP("set GT4R_DISC to a disc");
}

// The play list's entries found: a replay listed twice, one not on the card, one of Prologue's, and one of Gran Turismo 4's own kept
// in two places, whose newest copy is damaged and passed over for the other.
TEST(disc_play_list_entries_found) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-menu-test-list-entries";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "replays");
    std::filesystem::create_directories(dir / "memorycard");
    const std::string product = disc->info().product;
    const auto ours = [&](const std::string& name, const std::string& game) {
        write_replay(dir / "replays" / name, "tsukuba", "panda_super_ie_90", "sample_entry_6", game, "ARCADE_TIME_TRIAL");
        u64 h = 0xCBF29CE484222325ull; // (as in disc_menu_title_card_replays)
        for (const char c : name) h = (h ^ u8(c)) * 0x100000001B3ull;
        return h & ((u64(1) << 42) - 1);
    };
    const u64 a = ours("a.gt4rrep", race::ReplayFile::kGt4), other = ours("other.gt4rrep", race::ReplayFile::kPrologue);
    const auto now = std::filesystem::file_time_type::clock::now();
    const auto own = [&](const char* place, u32 id, bool damaged, int minutes) {
        const std::string folder = product + "R" + save::folder_letters(id);
        const std::filesystem::path at = dir / place / folder;
        std::filesystem::create_directories(at);
        Bytes b = save::scramble(Bytes(0x2000 - 8, u8(id)), 0, 77, save::FileKind::Replay);
        if (damaged) b[0x1000] ^= 1;
        std::ofstream(at / folder, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
        std::ofstream(at / "thumbnail", std::ios::binary) << "x";
        std::filesystem::last_write_time(at / folder, now - std::chrono::minutes(minutes));
        return std::pair((at / folder).string(), save::folder_entry(folder, product).value_or(0));
    };
    const auto one = own("memorycard", 100, false, 3), damaged = own("replays", 200, true, 1), kept = own("memorycard", 200, false, 2), broken = own("replays", 300, true, 4);
    Flow f(*disc, "US", dir.string());
    CHECK(f.boot_to_title());
    const std::vector<std::pair<u64, std::string>> want = {{one.second, one.first}, {a, (dir / "replays" / "a.gt4rrep").string()}, {12345, ""},
                                                          {other, ""}, {kept.second, kept.first}, {broken.second, ""}, {a, (dir / "replays" / "a.gt4rrep").string()}};
    CHECK(damaged.second == kept.second);
    std::vector<u64> entries;
    for (const auto& w : want) entries.push_back(w.first);
    CHECK(save::ReplayList((dir / "memorycard").string(), {}, product).save(entries, "Replay list") == save::Result::Ok);
    f.rt->game().options["replay_play_mode"] = std::string("ORDER");
    f.rt->game().demonstration.card_at = 0;
    for (const auto& w : want) {
        std::string path;
        CHECK(menu::card_replay_pick(*f.rt, path) == s32(want.size()));
        CHECK(path == w.second);
    }
    // The theater's PlayList folder: the four that are on the card, in the list's order.
    f.rt->game().next_menu_arg = "ReplayTheaterRoot";
    f.rt->start_project("labomode");
    f.rt->settle();
    CHECK(f.page() == "ReplayTheaterRoot" && f.focus_on("PlayList"));
    f.press({menu::Key::Accept});
    f.rt->settle();
    std::vector<std::string> titles;
    const std::function<void(const menu::LiveWidget&)> look = [&](const menu::LiveWidget& w) {
        if (!w.list_items.empty())
            for (const auto& row : w.children)
                if (const auto t = row->child("title")) titles.push_back(t->data.text("text"));
        for (const auto& c : w.children) look(*c);
    };
    look(*f.rt->current_page());
    for (const std::string& t : titles) std::printf("  row: %s\n", t.c_str());
    CHECK(titles.size() == 4 && titles[1] == "a" && titles[3] == "a");
    CHECK(f.clean());
    std::filesystem::remove_all(dir);
}

// The title's time-out with replays on the card's play list (0x10BEF0 over 0x4349A8): each try of kind replay plays the
// list's next replay instead of the disc's recording; a list shorter than the time-out's tries (repeat_time) ends the
// time-out after one; a replay gone from the card plays nothing. No list: the disc's recordings.
TEST(disc_menu_title_card_replays) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-menu-test-title-card";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "replays");
    std::filesystem::create_directories(dir / "memorycard");
    std::vector<std::filesystem::path> files;
    std::vector<u64> entries;
    for (const char* name : {"tsukuba-20261124-101500.gt4rrep", "fuji_90s-20261124-101600.gt4rrep", "tsukuba-20261124-101700.gt4rrep"}) {
        files.push_back(dir / "replays" / name);
        write_replay(files.back(), "tsukuba", "panda_super_ie_90");
        u64 h = 0xCBF29CE484222325ull; // (our replays' entries: the file's name hashed, FNV-1a, in 42 bits)
        for (const char* c = name; *c; ++c) h = (h ^ u8(*c)) * 0x100000001B3ull;
        entries.push_back(h & ((u64(1) << 42) - 1));
    }
    Flow f(*disc, "US", dir.string());
    CHECK(f.boot_to_title());
    menu::GameState& g = f.rt->game();
    menu::GameState::Demonstration& d = g.demonstration;
    g.options["demo_movie_interval"] = 0; // (no movie: every try of the time-out is the list's kind replay)
    std::printf("  restart_from_beginning %d, tries %d\n", d.restart, d.repeat);
    d.restart = 0; // (the count kept from one time-out to the next)
    auto timeout = [&] {
        std::vector<std::string> played;
        for (auto step = menu::autodemo_step(*f.rt, true); step; step = menu::autodemo_step(*f.rt, false)) {
            played.push_back(step->replay);
            g.menu_result.clear();
        }
        return played;
    };
    const save::ReplayList list((dir / "memorycard").string(), {}, disc->info().product);
    // No list: the disc's recordings, three per time-out (the online public test has none, and four tries).
    const bool test = test::online_test(*disc);
    std::vector<std::string> seen = timeout();
    CHECK(test ? seen.empty() && d.repeat == 4 : seen.size() == 3 && seen[0].rfind("replay/Rdemo", 0) == 0);
    // Three on the list (as many as the tries): the card's replays in order from the count, for every try.
    CHECK(list.save(entries, "Replay list") == save::Result::Ok);
    d.card_at = 0;
    seen = timeout();
    for (const std::string& p : seen) std::printf("  played: %s\n", p.c_str());
    if (test) { // (its configuration has no setNextDemo, so no try is ever a replay's: the card's are not played either)
        CHECK(seen.empty() && f.clean());
        std::filesystem::remove_all(dir);
        return;
    }
    CHECK(seen.size() == 3 && seen[0] == files[0].string() && seen[1] == files[1].string() && seen[2] == files[2].string());
    seen = timeout(); // (the count goes on: the first again)
    CHECK(seen.size() == 3 && seen[0] == files[0].string());
    // Two on the list (fewer than the tries): one replay ends the time-out.
    CHECK(list.save({entries[0], entries[1]}, "Replay list") == save::Result::Ok);
    d.card_at = 1;
    seen = timeout();
    CHECK(seen.size() == 1 && seen[0] == files[1].string());
    // A replay gone from the card: nothing plays for it (and with the short list, the time-out is over).
    std::filesystem::remove(files[0]);
    seen = timeout();
    CHECK(seen.empty() && d.card_at == 1);
    // An empty list: the disc's recordings again.
    CHECK(list.save({}, "Replay list") == save::Result::Ok);
    seen = timeout();
    CHECK(seen.size() == 3 && seen[0].rfind("replay/Rdemo", 0) == 0);
    CHECK(f.clean());
    std::filesystem::remove_all(dir);
}

// Replay Theater with an unreadable / older-format ("GT4RRPL1") replay in the list: its row's
// isInfoValid() stays 0 so the list keeps rescheduling update_callback every 3 frames. Playing a
// valid replay (commandPlay: sync(0.5), start_page(context, nil), manager = nil) and returning to
// / exiting the theater must not run a stale update_callback with manager == nil.
TEST(disc_menu_replay_theater_old_replay_no_script_error) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-menu-test-old-replay";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "replays");
    const std::filesystem::path old_path = dir / "replays" / "0001-old.gt4rrep";
    {
        std::ofstream out(old_path, std::ios::binary);
        const char header[16] = {'G', 'T', '4', 'R', 'R', 'P', 'L', '1', 0, 0, 0, 0, 0, 0, 0, 0};
        out.write(header, sizeof header);
    }
    const std::filesystem::path good_path = dir / "replays" / "9999-good.gt4rrep";
    write_replay(good_path, "tsukuba", "panda_super_ie_90");
    // Ensure good_path sorts first (newer mtime/name) so row 0 is good and row 1 is the old replay.
    const auto now = std::filesystem::file_time_type::clock::now();
    std::filesystem::last_write_time(old_path, now - std::chrono::hours(1));
    std::filesystem::last_write_time(good_path, now);

    Flow f(*disc, "US", dir.string());
    CHECK(f.boot_to_title());
    CHECK(to_replay_theater(f));
    // Let the list run several frames so the old replay row schedules update_callback.
    for (int i = 0; i < 12; ++i) f.rt->update();
    f.press({menu::Key::Right, menu::Key::Accept, menu::Key::Right});
    CHECK(f.focus() == "Play");
    f.press({menu::Key::Accept});
    for (const auto& line : f.rt->log())
        if (line.find("script error") != std::string::npos) std::printf("  %s\n", line.c_str());
    const std::optional<menu::RaceRequest> replay = f.rt->race_request();
    CHECK(f.rt->finished() && replay && replay->sequence == "replay");
    if (replay) CHECK(replay->replay_file == good_path.string());
    CHECK(f.clean());
    replay_shown_to_title(f, 12); // (the list's rows run a while on the theater first)
    CHECK(f.clean());
    std::filesystem::remove_all(dir);
}
