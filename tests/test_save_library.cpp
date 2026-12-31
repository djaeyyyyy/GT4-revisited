// The saved games of a data folder (save/save_library.h): the first in memorycard/, the others in games/, the one played named.

#include "test_framework.h"

#include "gt4r/campaign/library.h"
#include "gt4r/save/campaign_files.h"
#include "gt4r/save/host_files.h"
#include "gt4r/save/prologue_data.h"
#include "gt4r/save/save_library.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>

using namespace gt4r;
namespace fs = std::filesystem;

namespace {

using test::fresh;

void put_game(const std::string& card, const std::string& folder = "BASCUS-97328GAMEDATA") {
    fs::create_directories(fs::path(card) / folder);
    std::ofstream(fs::path(card) / folder / folder) << "x";
}

Bytes bytes_of(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return Bytes((std::istreambuf_iterator<char>(in)), {});
}
void put_bytes(const fs::path& p, const Bytes& b) {
    std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
}

// Made-up codes: "car7" is row 7 of table 0. `asked` counts the labels looked up (what reading a save costs, whatever the machine).
save::Codes car_codes(int* asked = nullptr) {
    return {[](u32 table, const std::string& label) -> u64 { return table == 0 && label.rfind("car", 0) == 0 ? u64(std::stoul(label.substr(3))) : ~u64(0); },
            [asked](u64 code) -> std::string {
                if (asked) ++*asked;
                return code >> 32 ? std::string() : "car" + std::to_string(u32(code));
            }};
}

menu::GameState garage_of(const std::string& name, int cars) {
    menu::GameState s;
    s.username = name, s.money = 1'000 * cars + 7, s.today += u32(cars);
    for (int i = 0; i < cars; ++i) {
        menu::GarageEntry e;
        e.car = "car" + std::to_string(i + 1), e.day = s.today;
        e.record.emplace();
        e.record->set_odometer(u32(100 + i));
        s.add_car(e);
    }
    if (cars > 2) s.garage[2].used = false; // (sold: the place keeps its car)
    s.riding_car = cars ? 0 : -1;
    return s;
}

// A save as a load of the whole game describes it: what the list must show.
save::SavedGame whole(const save::SaveLibrary& lib, const std::string& card, const std::string& data_file) {
    save::SavedGame g;
    g.card = card, g.current = card == lib.current(), g.when = host::mtime(data_file).value_or(0);
    menu::GameState s;
    g.readable = lib.open(card, car_codes()).load(s) == save::Result::Ok;
    if (g.readable) g.name = s.username, g.money = s.money, g.day = int(s.today) - int(menu::GameState::kFirstDay) + 1, g.cars = s.garage_count();
    return g;
}

bool same(const save::SavedGame& a, const save::SavedGame& b) {
    return a.card == b.card && a.current == b.current && a.readable == b.readable && a.name == b.name && a.money == b.money && a.day == b.day &&
           a.cars == b.cars && a.when == b.when;
}

} // namespace

TEST(save_library_folders) {
    const fs::path dir = fresh("gt4r-test-library");
    save::SaveLibrary lib(dir.string(), "BASCUS-97328"), prologue(dir.string(), "BISCPS-15055");
    const std::string first = (dir / "memorycard").string();
    CHECK(lib.ok() && lib.cards().empty() && lib.current() == first && lib.new_card() == first && lib.change_mark(first) == 0);
    put_game(first);
    CHECK(lib.cards().size() == 1 && lib.current() == first && lib.holds_game(first) && prologue.cards().empty() && prologue.new_card() == first);
    const std::string second = lib.new_card();
    CHECK(second == (dir / "games" / "0002").string());
    // Named before it holds a game: the one played stays.
    CHECK(lib.set_current(second) && lib.current() == first);
    put_game(second);
    CHECK(lib.current() == second && lib.cards().size() == 2 && lib.new_card() == (dir / "games" / "0003").string());
    CHECK(save::SaveLibrary(dir.string(), "BASCUS-97328").current() == second && prologue.current() == first);
    const u64 mark = lib.change_mark(second);
    CHECK(mark != 0 && mark == lib.change_mark(second));
    std::ofstream(fs::path(second) / "BASCUS-97328GAMEDATA" / "BASCUS-97328GAMEDATA") << "longer";
    CHECK(lib.change_mark(second) != mark);
    // Taken away: its own files alone, and the other one is played.
    put_game(second, "BISCPS-15055GAMEDATA");
    CHECK(lib.remove(second) && !lib.remove(second) && lib.current() == first && prologue.holds_game(second));
    CHECK(prologue.remove(second) && !fs::exists(second));
    fs::remove_all(dir);
}

// A name that leads out of the data folder is not followed.
TEST(save_library_marker_stays_inside) {
    const fs::path dir = fresh("gt4r-test-library2");
    save::SaveLibrary lib(dir.string(), "BASCUS-97328");
    fs::create_directories(dir / "games");
    std::ofstream(dir / "games" / "current-BASCUS-97328") << "../elsewhere\n";
    CHECK(lib.current() == (dir / "memorycard").string());
    fs::remove_all(dir);
}

// The list and the home page's name do not decode the garage's cars. Every field is what a load of the whole game gives, for
// each release's saves, good ones and damaged ones, and a save a load refuses is one the list cannot read.
TEST(save_library_list_matches_a_whole_load) {
    struct Case {
        const char* name;
        bool readable;
        std::function<void(Bytes& data, Bytes& garage)> change;
        bool no_garage = false;
    };
    const std::vector<Case> cases = {
        {"good", true, [](Bytes&, Bytes&) {}},
        {"a car's slot damaged", true, [](Bytes&, Bytes& g) { g[0x40 + 0x500 + 0x90] ^= 0x10; }},
        {"every car's slot damaged", true, [](Bytes&, Bytes& g) { std::fill(g.begin() + 0x40, g.end(), u8(0x5A)); }},
        {"garage cut in the cars", true, [](Bytes&, Bytes& g) { g.resize(0x40 + 0x500 + 0x123); }},
        {"garage of its header alone", true, [](Bytes&, Bytes& g) { g.resize(0x40); }},
        {"garage cut in its header", false, [](Bytes&, Bytes& g) { g.resize(0x3F); }},
        {"garage empty", false, [](Bytes&, Bytes& g) { g.clear(); }},
        {"garage missing", false, [](Bytes&, Bytes&) {}, true},
        {"garage header damaged", false, [](Bytes&, Bytes& g) { std::fill(g.begin(), g.begin() + 0x40, u8(0x33)); }},
        {"game data damaged", false, [](Bytes& d, Bytes&) { d[0x5000] ^= 0x40; }},
        {"game data cut", false, [](Bytes& d, Bytes&) { d.resize(d.size() - 0x40); }},
        {"game data empty", false, [](Bytes& d, Bytes&) { d.clear(); }},
    };
    for (const std::string product : {"BASCUS-97328", "BISCPS-17001", "BASCUS-97436", "BISCPS-15055"}) {
        const bool prologue = save::is_prologue_product(product);
        const fs::path dir = fresh("gt4r-test-library-list");
        save::SaveLibrary lib(dir.string(), product);
        const std::string folder = product + "GAMEDATA";
        const std::string first = lib.new_card();
        menu::GameState s = garage_of("Driver", 5);
        CHECK(lib.open(first, car_codes()).save_new(s, "Game Data") == save::Result::Ok);
        const Bytes data = bytes_of(fs::path(first) / folder / folder), garage = bytes_of(fs::path(first) / folder / "garage");
        std::vector<std::pair<std::string, const Case*>> made;
        for (const Case& c : cases) {
            if (prologue && !c.no_garage && std::string(c.name).find("garage") != std::string::npos) continue; // (Prologue has no garage file)
            Bytes d = data, g = garage;
            if (g.empty()) g.resize(0x40 + 0x1000);
            c.change(d, g);
            const std::string card = lib.new_card();
            fs::create_directories(fs::path(card) / folder);
            put_bytes(fs::path(card) / folder / folder, d);
            if (!prologue && !c.no_garage) put_bytes(fs::path(card) / folder / "garage", g);
            made.emplace_back(card, &c);
        }
        // Another save's garage file, another release's game data, and an older game data of the same game.
        const auto beside = [&](const Bytes& d, const Bytes& g) {
            const std::string card = lib.new_card();
            fs::create_directories(fs::path(card) / folder);
            put_bytes(fs::path(card) / folder / folder, d);
            if (!g.empty()) put_bytes(fs::path(card) / folder / "garage", g);
        };
        menu::GameState other = garage_of("Other", 1);
        const std::string stranger = lib.new_card();
        CHECK(lib.open(stranger, car_codes()).save_new(other, "Another") == save::Result::Ok);
        beside(bytes_of(fs::path(stranger) / folder / folder), garage);
        for (const char* foreign : {"BASCUS-97328", "BISCPS-17001", "BASCUS-97436", "BISCPS-15055"}) {
            const fs::path far = fresh("gt4r-test-library-foreign");
            save::SaveLibrary there(far.string(), foreign);
            menu::GameState f = garage_of("Foreign", 3);
            const std::string card = there.new_card(), name = std::string(foreign) + "GAMEDATA";
            CHECK(there.open(card, car_codes()).save_new(f, "Game Data") == save::Result::Ok);
            beside(bytes_of(fs::path(card) / name / name), bytes_of(fs::path(card) / name / "garage"));
            fs::remove_all(far);
        }
        for (int i = 0; i < 3; ++i) {
            s.money += 5'000;
            CHECK(lib.open(first, car_codes()).save(s) == save::Result::Ok);
        }
        beside(data, bytes_of(fs::path(first) / folder / "garage"));

        const auto file = [&](const std::string& card) { return (fs::path(card) / folder / folder).string(); };
        const std::vector<save::SavedGame> list = lib.games(car_codes());
        const std::vector<std::string> cards = lib.cards();
        CHECK(list.size() == cards.size() && list.size() >= made.size() + 7);
        for (size_t i = 0; i < list.size(); ++i) {
            const save::SavedGame want = whole(lib, cards[i], file(cards[i]));
            if (!same(list[i], want)) std::printf("  %s %s differs from a whole load\n", product.c_str(), cards[i].c_str());
            CHECK(same(list[i], want));
        }
        for (const auto& [card, c] : made) {
            const auto it = std::find_if(list.begin(), list.end(), [&, at = card](const save::SavedGame& g) { return g.card == at; });
            if (it == list.end() || it->readable != (c->readable || (prologue && c->no_garage))) std::printf("  %s: %s\n", product.c_str(), c->name);
            CHECK(it != list.end() && it->readable == (c->readable || (prologue && c->no_garage)));
        }
        // The one played alone, whichever it is: the list's row of it.
        for (const std::string& card : cards) {
            CHECK(lib.set_current(card));
            const std::optional<save::SavedGame> now = lib.current_game(car_codes());
            CHECK(now && now->current && same(*now, whole(lib, card, file(card))));
        }
        fs::remove_all(dir);
    }
}

// What a summary leaves out: the cars' records but the driven one's, nothing else of the game. The home page's name takes one
// save's reading however many there are.
TEST(save_library_summary_reads_no_cars) {
    const fs::path dir = fresh("gt4r-test-library-summary");
    save::SaveLibrary lib(dir.string(), "BASCUS-97328");
    CHECK(!lib.current_game(car_codes()) && lib.games(car_codes()).empty()); // no saves
    menu::GameState s = garage_of("Driver", 6);
    const std::string first = lib.new_card();
    CHECK(lib.open(first, car_codes()).save_new(s, "Game Data") == save::Result::Ok);
    menu::GameState full, brief;
    int one = 0;
    CHECK(lib.open(first, car_codes()).load(full) == save::Result::Ok && lib.open(first, car_codes(&one)).load_summary(brief) == save::Result::Ok && one > 0);
    CHECK(brief.garage.size() == 6 && full.garage.size() == 6 && brief.garage_count() == full.garage_count());
    for (size_t i = 0; i < 6; ++i) {
        CHECK(full.garage[i].record.has_value() && brief.garage[i].record.has_value() == (i == 0));
        CHECK(brief.garage[i].car == full.garage[i].car && brief.garage[i].kept_flags == full.garage[i].kept_flags);
    }
    CHECK(brief.money == full.money && brief.garage_serial == full.garage_serial && brief.saved_image == full.saved_image);
    for (int i = 0; i < 4; ++i) {
        menu::GameState more = garage_of("More", 3);
        CHECK(lib.open(lib.new_card(), car_codes()).save_new(more, "Game Data") == save::Result::Ok);
    }
    CHECK(lib.set_current(first));
    int asked = 0;
    const std::optional<save::SavedGame> now = lib.current_game(car_codes(&asked));
    CHECK(now && now->name == "Driver" && now->cars == 5 && asked == one);
    // Damaged or taken away after the list was made: refused when it is opened, and no name to show.
    const std::vector<save::SavedGame> list = lib.games(car_codes());
    CHECK(list.size() == 5);
    const fs::path data = fs::path(first) / "BASCUS-97328GAMEDATA" / "BASCUS-97328GAMEDATA";
    put_bytes(data, Bytes(0x100, 0x11));
    menu::GameState gone;
    CHECK(lib.open(first, car_codes()).load(gone) == save::Result::InvalidFile && gone.username.empty());
    CHECK(lib.current_game(car_codes()) && !lib.current_game(car_codes())->readable);
    fs::remove(data);
    CHECK(lib.open(first, car_codes()).load(gone) == save::Result::DeviceError);
    CHECK(!lib.current_game(car_codes()) && lib.games(car_codes()).size() == 4);
    fs::remove_all(dir);
}

// A campaign's save is refused for a car whose slot does not decode, and the list says so as a whole load does.
TEST(save_library_list_checks_a_campaigns_cars) {
    const fs::path dir = fresh("gt4r_save_library_campaign");
    const save::SaveLibrary lib(dir.string(), "BASCUS-97328");
    auto catalog = std::make_shared<campaign::Catalog>();
    catalog->disc.key = "SCUS-97328";
    auto cup = std::make_shared<campaign::Resolved>();
    cup->manifest.id = "cup", cup->manifest.name = "Cup Days", cup->fingerprint = "1234", cup->catalog = catalog;
    save::Codes codes = car_codes();
    codes.campaign = cup;
    const std::string card = lib.new_card(), base = lib.game_file(card), garage = (fs::path(base).parent_path() / "garage").string();
    menu::GameState s = garage_of("Player", 4);
    CHECK(lib.open(card, codes).save_new(s, "Game Data") == save::Result::Ok);
    CHECK(lib.games(codes).size() == 1 && lib.games(codes)[0].readable && lib.games(codes)[0].cars == s.garage_count());
    // The fourth car's slot damaged, with the companion's sums made anew so that the slot alone is wrong.
    Bytes cars = bytes_of(garage);
    const size_t at = cars.size() % save::kSlotSize + 3 * save::kSlotSize; // (the file's header first)
    CHECK(cars.size() >= at + save::kSlotSize);
    if (cars.size() < at + save::kSlotSize) return;
    for (size_t i = 0; i < save::kSlotSize; ++i) cars[at + i] ^= u8(0x5A + i);
    const auto stamp = save::campaign_stamp(base);
    CHECK(stamp && save::write_campaign(base, *stamp, bytes_of(base), cars, ""));
    menu::GameState t;
    CHECK(lib.open(card, codes).load(t) == save::Result::InvalidFile);
    CHECK(lib.games(codes).size() == 1 && !lib.games(codes)[0].readable);
    fs::remove_all(dir);
}
