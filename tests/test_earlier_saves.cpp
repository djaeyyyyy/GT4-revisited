// The earlier games' saves the Status page's transfer reads (save/earlier_game.h, menu/earlier_saves.h): Gran Turismo 3's data
// file as the program reads it, GT3 Revisited's saves where it keeps them, card images, Prologue's games; the program's rules;
// and the scripts' own flow on the Status page with them. Made-up saves only.

#include "menu_run_flow.h"

#include "gt4r/campaign/authoring.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/menu/earlier_saves.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/save/earlier_game.h"
#include "gt4r/save/prologue_data.h"

#include "formats/ps2/memcard.h"
#include "base/file.h"
#include "game/gt_save.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using script::Value;

namespace {

using test::fresh;

void put(const fs::path& path, ByteSpan b) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
}
void put(const fs::path& path, const std::string& s) { put(path, ByteSpan(reinterpret_cast<const u8*>(s.data()), s.size())); }

// A made-up Gran Turismo 3 data file in the layout the program reads (a 0x40-byte header, the payload inverted): `cars` cars,
// one wheel, the credits, the name, the first 16 license tests' medals.
Bytes gt3_file(s64 credits, const std::vector<int>& medals, u32 cars = 2, u16 minor = 1, const std::string& name = "Tester") {
    const size_t licenses = 0x130 + cars * 0x204 + 0x44;
    Bytes p(licenses + 48 * 0x154, 0);
    auto put32 = [&p](size_t at, u32 v) { std::memcpy(&p[at], &v, 4); };
    std::memcpy(&p[0x10], &credits, 8);
    put32(0x30, cars), put32(0x34, 1);
    std::memcpy(&p[0x70], name.data(), name.size());
    for (size_t k = 0; k < 48; ++k) put32(licenses + k * 0x154, k < medals.size() ? u32(s32(medals[k])) : ~0u);
    Bytes f(0x40, 0);
    const u32 header = 0x40, size = u32(p.size());
    std::memcpy(&f[0], &header, 4), std::memcpy(&f[4], &size, 4);
    f[8] = u8(minor), f[0xA] = 7;
    for (u8 b : p) f.push_back(u8(~b));
    return f;
}

std::vector<int> all(int medal, size_t n = 16) { return std::vector<int>(n, medal); }

// A GT3 Revisited save of its own format, made up.
std::string gt3r_save(s64 credits, const std::vector<int>& medals, const std::string& name) {
    gt3r::game::GameState s;
    s.credits = credits, s.file_comment = name, s.player_name = "Driver";
    for (size_t k = 0; k < medals.size(); ++k) s.license_tests[k].medal = gt3r::game::Medal(medals[k]);
    return gt3r::game::save_to_text(s);
}

// A Prologue game data file as ours writes it (a new game's, save/prologue_data.h) with this name and its first license units'
// medals (0 none .. 3 gold).
Bytes prologue_file(const std::vector<int>& medals, const std::string& name = "PRO") {
    Bytes f = save::new_prologue_payload();
    std::memcpy(&f[save::kPrologueName], name.data(), name.size());
    for (size_t k = 0; k < medals.size(); ++k) f[save::kPrologueLicense + 4 + k * save::kPrologueLicenseUnit] = u8(medals[k]);
    return f;
}

} // namespace

TEST(earlier_gt3_data_file_as_the_program_reads_it) {
    std::string why;
    // Credits: at most 100,000; none: nothing to take; Japan's yen / 100.
    std::vector<int> medals = all(2, 8);
    medals.insert(medals.end(), 7, 0), medals.push_back(-1); // B all passed, A's last test not
    const std::optional<save::EarlierGame> g = save::read_gt3_data_file(gt3_file(946'020, medals), "us", &why);
    CHECK(g && g->kind == save::EarlierGame::Kind::Gt3 && g->credits == 946'020 && g->name == "Tester" && g->medals.size() == 16);
    CHECK(save::transferred_credits(*g, "us") == 100'000 && save::transferred_licenses(*g, "us") == 1);
    const std::optional<save::EarlierGame> few = save::read_gt3_data_file(gt3_file(2'650, all(0), 5), "us");
    CHECK(few && save::transferred_credits(*few, "us") == 2'650 && save::transferred_licenses(*few, "us") == 2);
    CHECK(!save::transferred_credits(*save::read_gt3_data_file(gt3_file(0, all(-1)), "us"), "us"));
    CHECK(save::transferred_licenses(*save::read_gt3_data_file(gt3_file(10, all(-1)), "us"), "us") == 0);
    const std::optional<save::EarlierGame> yen = save::read_gt3_data_file(gt3_file(5'000'000, all(1), 1, 0), "jp");
    CHECK(yen && save::transferred_credits(*yen, "jp") == 50'000);
    // Another release's: not this disc's (its folder is another).
    CHECK(!save::read_gt3_data_file(gt3_file(10, all(0), 1, 2), "us", &why) && why.find("European") != std::string::npos);
    CHECK(!save::read_gt3_data_file(Bytes(0x400, 0), "us", &why));
    // The folders by region (0x1D4500, 0x1D4598).
    CHECK(save::gt3_folder("us") == "BASCUS-97102GAMEDATA" && save::gt3_folder("uk") == "BESCES-50294GAMEDATA" && save::gt3_folder("jp") == "BISCPS-15009GAMEDATA");
    CHECK(save::license_folder("us") == "BASCUS-97102GAMEDATA" && save::license_folder("jp") == "BISCPS-15055GAMEDATA" && save::license_folder("kr") == "BKSCKA-20022GAMEDATA");
}

TEST(earlier_files_the_player_chooses) {
    std::string why;
    // A card image with the US game and another one's folder.
    gt3r::ps2::McDir game{"BASCUS-97102GAMEDATA", {{"BASCUS-97102GAMEDATA", gt3_file(300'000, all(0))}, {"icon.sys", Bytes(964, 0)}}};
    gt3r::ps2::McDir other{"BASCUS-97328GAMEDATA", {{"BASCUS-97328GAMEDATA", Bytes(100, 1)}}};
    const Bytes card = gt3r::ps2::make_card({other, game});
    std::optional<save::EarlierGame> g = save::read_earlier_file(card, "/x/My card.ps2", "us", &why);
    CHECK(g && g->from == "PS2 memory card image" && g->credits == 300'000 && g->name == "Tester" && g->where == "/x/My card.ps2");
    // Only the European game on it.
    gt3r::ps2::McDir pal{"BESCES-50294GAMEDATA", {{"BESCES-50294GAMEDATA", gt3_file(1, all(0), 1, 2)}}};
    CHECK(!save::read_earlier_file(gt3r::ps2::make_card({pal}), "pal.ps2", "us", &why) && why.find("BESCES-50294GAMEDATA") != std::string::npos);
    std::printf("  a European card: %s\n", why.c_str());
    // A .psu, the data file alone, GT3 Revisited's save.
    CHECK(save::read_earlier_file(gt3r::ps2::write_psu(game), "save.psu", "us") && save::read_earlier_file(gt3r::ps2::write_psu(game), "content://x/7", "us"));
    CHECK(save::read_earlier_file(gt3_file(5, all(0)), "BASCUS-97102GAMEDATA", "us"));
    const std::string text = gt3r_save(1'234'567, all(1), "My GT3");
    g = save::read_earlier_file(ByteSpan(reinterpret_cast<const u8*>(text.data()), text.size()), "My GT3.sav", "us");
    CHECK(g && g->from == "GT3 Revisited" && g->name == "My GT3" && save::transferred_credits(*g, "us") == 100'000 && save::transferred_licenses(*g, "us") == 2);
    CHECK(!save::read_earlier_file(Bytes(5000, 7), "photo.jpg", "us", &why) && !why.empty());
}

TEST(earlier_gt3r_saves_where_it_keeps_them) {
    const fs::path dir = fresh("gt4r-test-gt3r");
    // Its library: the US release's in saves/, the others' in saves/eu/ and saves/jp/; the game being played first.
    put(dir / "saves" / "Old.sav", gt3r_save(10, all(0), "Old"));
    put(dir / "saves" / "Played.sav", gt3r_save(20, all(0), "Played"));
    put(dir / "saves" / "current.txt", std::string("Played.sav\n"));
    put(dir / "saves" / "eu" / "Euro.sav", gt3r_save(30, all(0), "Euro"));
    put(dir / "saves" / "broken.sav", std::string("GT3R-GTMODE 1\ncredits x\n"));
    std::string looked;
    std::vector<save::EarlierGame> found = save::find_gt3r_games(dir.string(), "us", &looked);
    CHECK(found.size() == 2 && found[0].name == "Played" && found[0].current && found[1].name == "Old" && looked == (dir / "saves" / "").string());
    found = save::find_gt3r_games(dir.string(), "uk");
    CHECK(found.size() == 1 && found[0].name == "Euro");
    // The save folder its Settings chose.
    const fs::path chosen = fresh("gt4r-test-gt3r-chosen");
    put(chosen / "saves" / "Synced.sav", gt3r_save(40, all(0), "Synced"));
    put(dir / "config.ini", "[saves]\nfolder = " + chosen.string() + "\n");
    found = save::find_gt3r_games(dir.string(), "us", &looked);
    CHECK(found.size() == 1 && found[0].name == "Synced" && looked.rfind(chosen.string(), 0) == 0);
    // Its first version's single save, before it had a library.
    const fs::path old = fresh("gt4r-test-gt3r-old");
    put(old / "gtmode.sav", gt3r_save(50, all(0), ""));
    found = save::find_gt3r_games(old.string(), "us");
    CHECK(found.size() == 1 && found[0].name == "gtmode" && found[0].credits == 50);
    // A card folder: the game's folder copied from a card, and a card image put there.
    const fs::path card = fresh("gt4r-test-gt3-card");
    put(card / "BASCUS-97102GAMEDATA" / "BASCUS-97102GAMEDATA", gt3_file(60, all(0)));
    put(card / "gt3.ps2", gt3r::ps2::make_card({{"BASCUS-97102GAMEDATA", {{"BASCUS-97102GAMEDATA", gt3_file(70, all(0))}}}}));
    found = save::find_card_games(card.string(), "us");
    CHECK(found.size() == 2 && found[0].credits == 60 && found[1].credits == 70 && found[1].from == "PS2 memory card image");
    for (const fs::path& p : {dir, chosen, old, card}) fs::remove_all(p);
}

TEST(earlier_prologue_games) {
    // The first 6 units passed open B; the first 25, A too (the Japanese program's rule, 0x1D4698).
    std::vector<int> medals = all(1, 6);
    std::optional<save::EarlierGame> g = save::read_prologue_data_file(prologue_file(medals));
    CHECK(g && g->name == "PRO" && save::transferred_licenses(*g, "jp") == 1 && save::transferred_licenses(*g, "us") == 1);
    g = save::read_prologue_data_file(prologue_file(all(3, 25)));
    CHECK(g && save::transferred_licenses(*g, "jp") == 2);
    g = save::read_prologue_data_file(prologue_file(all(0, 25)));
    CHECK(g && save::transferred_licenses(*g, "jp") == 0);
    // A Gran Turismo 3 game gives no licenses where the program reads Prologue's for them.
    CHECK(save::transferred_licenses(*save::read_gt3_data_file(gt3_file(1, all(0), 1, 0), "jp"), "jp") == 0);
    // Our library's Prologue games; a card's Prologue folder (Europe's: its medals 0x20 further on, 0x1D4698), a card image.
    const fs::path dir = fresh("gt4r-test-prologue-lib");
    put(dir / "memorycard" / "BISCPS-15055GAMEDATA" / "BISCPS-15055GAMEDATA", prologue_file(all(2, 25)));
    CHECK(save::find_prologue_games(dir.string()).size() == 1 && save::find_prologue_games(dir.string())[0].name == "PRO");
    Bytes pal = prologue_file({});
    for (size_t k = 0; k < 6; ++k) pal[0x54 + k * 0x2E0] = 3;
    const gt3r::ps2::McDir eu{"BESCES-52438GAMEDATA", {{"BESCES-52438GAMEDATA", pal}}};
    std::string why;
    g = save::read_earlier_file(gt3r::ps2::make_card({eu}), "eu.ps2", "us", &why, true);
    CHECK(g && g->kind == save::EarlierGame::Kind::Prologue && save::transferred_licenses(*g, "us") == 1);
    CHECK(!save::read_earlier_file(gt3r::ps2::make_card({eu}), "eu.ps2", "us", &why, false));
    const std::vector<save::EarlierGame> card = save::find_card_games((dir / "memorycard").string(), "us", true);
    CHECK(card.size() == 1 && card[0].kind == save::EarlierGame::Kind::Prologue && save::find_card_games((dir / "memorycard").string(), "us").empty());
    fs::remove_all(dir);
}

namespace {

// Gran Turismo mode without a card (menu/no_card.h), a new game, the Status page.
struct StatusFlow : Flow {
    std::vector<std::string> dialogs; // the dialogs' messages seen
    StatusFlow(Disc& d, const fs::path& dir, const std::string& gt3r, std::shared_ptr<const campaign::Resolved> career = {},
               const fs::path& earlier = {}, bool console_card = false) : Flow(d, "US", dir.string(), false) {
        menu::Runtime::Config config = rt->config();
        config.gt3r_dir = gt3r, config.console_card = console_card;
        config.campaign = std::move(career);
        config.earlier_save_dir = earlier.string();
        rt = std::make_unique<menu::Runtime>(test::reader(d), config);
    }
    std::string message() {
        if (page() != "ConfirmDialog") return {};
        return rt->current_page()->child("Dialog")->child("Message")->child("message")->data.text("text");
    }
    void see() {
        if (const std::string m = message(); !m.empty() && (dialogs.empty() || dialogs.back() != m)) dialogs.push_back(m);
    }
    // Power on to Gran Turismo mode's map with a new game (a first boot: the game's name entry at once).
    bool to_map() {
        boot_to_name_entry();
        if (page() != "EntryRoot" || !type_p()) return false;
        rt->key(menu::Key::Accept);
        rt->settle();
        press({menu::Key::Accept});
        for (int i = 0; i < 40 && !rt->finished() && page() != "MovieRoot"; ++i) rt->settle();
        if (page() == "MovieRoot") press({menu::Key::Start});
        if (!rt->finished() || !rt->advance()) return false;
        rt->settle();
        for (int i = 0; i < 6 && focus() != "GTmode"; ++i) press({menu::Key::Down});
        press({menu::Key::Accept});
        if (!rt->finished() || rt->wanted_project() != "gtmode" || !rt->advance()) return false;
        rt->settle();
        past_messages();
        return page() == "TopRoot";
    }
    bool to_status() {
        map_focus("Home");
        press({menu::Key::Accept});
        frames(30); // the buttons slide in from off the page
        press({menu::Key::Right, menu::Key::Accept});
        return page() == "StatusRoot";
    }
    // Every dialog answered with its focused (or the given) choice until the Status page is back.
    void answer_all(menu::Key key = menu::Key::Accept) {
        for (int i = 0; i < 12 && page() == "ConfirmDialog"; ++i) see(), press({key});
    }
    u32 unit(const std::string& label) {
        const int u = menu::natives_of(*rt)->db().race_unit(label);
        return u < 0 ? 0 : rt->game().race_units[size_t(u)];
    }
};

} // namespace

TEST(campaign_earlier_save_transfer) {
    Disc* disc = gt4_disc();
    if (!disc || disc->info().region != "us" || test::online_test(*disc)) SKIP("set GT4R_DISC to a US retail disc");
    const auto dir = fresh("gt4r-test-campaign-transfer");
    const auto earlier = dir / "original", gt3 = dir / "earlier";
    put(gt3 / "saves" / "Done.sav", gt3r_save(30000, all(0), "Done"));
    put(earlier / "memorycard" / "BISCPS-15055GAMEDATA" / "BISCPS-15055GAMEDATA", prologue_file(all(2, 25)));
    const auto catalog = campaign::Catalog::read(*disc);
    const auto mods = (dir / "mods").string();
    std::string error;
    const auto m = campaign::create(mods, "transfer", "Transfer", *catalog, campaign::Template::Disc, nullptr, error);
    CHECK(m);
    if (!m) return;
    gt3r::Vfs vfs(&disc->volume());
    vfs.scan_mods(mods, nullptr);
    db::SpecDb db([&](const auto& path) { return vfs.read(path); }, [&](const auto& path) { return vfs.list_dir(path); });
    struct Case { std::string name, rules; bool credits, licenses; };
    for (const Case& trial : {Case{"open", "preset = open", false, false},
                              Case{"disc", "preset = disc", true, true},
                              Case{"off", "preset = disc\ntransfer = none", false, false},
                              Case{"gate", "preset = open\ntransfer = disc\n[license:a]\nrequires_completion = 10", true, false}}) {
        put(m->root + "/progression.ini", "[progression]\nstarting_credits = 5200\n" + trial.rules + "\n");
        auto c = campaign::resolve(*m, catalog, vfs.mods(), db);
        if (!c->playable()) std::printf("  %s: %s\n", trial.name.c_str(), c->error().c_str());
        CHECK(c->playable() && c->rules.transfer == trial.credits);
        if (!c->playable()) continue;
        StatusFlow f(*disc, dir / trial.name, gt3.string(), c, earlier);
        CHECK(f.to_map() && f.to_status());
        CHECK(f.rt->game().money == 5200);
        menu::set_transfer_chooser(*f.rt, true);
        f.press({menu::Key::Start});
        const auto choice = menu::take_transfer_choice(*f.rt);
        CHECK(choice.has_value() == trial.credits);
        if (choice) {
            CHECK(choice->licenses == trial.licenses);
            CHECK(choice->found.size() == (trial.licenses ? 2u : 1u));
            auto save = std::find_if(choice->found.begin(), choice->found.end(), [](const auto& g) { return g.name == "Done"; });
            CHECK(save != choice->found.end());
            if (save == choice->found.end()) continue;
            menu::answer_transfer_choice(*f.rt, *save);
            f.rt->settle();
            for (int i = 0; i < 8 && f.page() == "ConfirmDialog"; ++i) {
                if (f.focus() != "Yes" && f.focus() != "OK") f.press({menu::Key::Right});
                f.press({menu::Key::Accept});
            }
        }
        CHECK(f.page() == "StatusRoot" && f.clean());
        CHECK(f.rt->game().money == (trial.credits ? 35200 : 5200));
        CHECK(((f.unit("l0a0016") & 0xFFF) == 0xCC1) == trial.licenses);
    }
    fs::remove_all(dir);
}

TEST(disc_earlier_gt3_transfer_on_the_status_page) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const fs::path dir = fresh("gt4r-test-transfer"), gt3r = fresh("gt4r-test-transfer-gt3r");
    put(gt3r / "saves" / "Done.sav", gt3r_save(946'020, all(0), "Done"));
    put(gt3r / "saves" / "Started.sav", gt3r_save(2'650, {2, 1, 2}, "Started"));
    put(gt3r / "saves" / "current.txt", std::string("Started.sav\n"));
    const auto read_saves = [&] {
        std::vector<std::optional<Bytes>> v;
        for (const char* name : {"Done.sav", "Started.sav", "current.txt"}) v.push_back(::gt3r::read_host_file((gt3r / "saves" / name).string()));
        return v;
    };
    const std::vector<std::optional<Bytes>> saves = read_saves();
    StatusFlow f(*disc, dir, gt3r.string());
    CHECK(f.to_map() && f.to_status());
    menu::set_transfer_chooser(*f.rt, true);
    const s64 money = f.rt->game().money;
    // Start: "Transfer game data". The game asks for the save: the choice is offered (the game being played first).
    f.press({menu::Key::Start});
    std::optional<menu::TransferChoice> c = menu::take_transfer_choice(*f.rt);
    if (test::online_test(*disc)) { // (its Status page takes nothing from an earlier game)
        CHECK(!c && f.page() == "StatusRoot" && f.clean());
        fs::remove_all(dir), fs::remove_all(gt3r);
        return;
    }
    CHECK(c && c->found.size() == 2 && c->found[0].name == "Started" && c->licenses && c->gt3 && !menu::take_transfer_choice(*f.rt));
    CHECK(f.page() == "StatusRoot"); // (the scripts wait)
    if (!c || c->found.size() < 2) return;
    menu::answer_transfer_choice(*f.rt, c->found[1]);
    f.rt->settle();
    // The licenses' question names the save; yes; then the credits'.
    f.see();
    CHECK(!f.dialogs.empty() && f.dialogs.back().rfind("GT3 game save data: Done\nThe B and A Licenses", 0) == 0);
    std::printf("  asked: %s\n", f.dialogs.back().c_str());
    for (int i = 0; i < 8 && f.page() == "ConfirmDialog"; ++i) {
        f.see();
        if (f.focus() != "Yes" && f.focus() != "OK") f.press({menu::Key::Right});
        f.press({menu::Key::Accept});
    }
    for (const std::string& d : f.dialogs) std::printf("  shown: %s\n", d.c_str());
    CHECK(f.page() == "StatusRoot");
    CHECK(f.rt->game().money == money + 100'000 && f.rt->game().withdrawn && f.rt->game().withdrawn_gt4p);
    // Every B and A test opened as passed ("red", 12), the license's kind (1).
    CHECK((f.unit("l0b0001") & 0xFFF) == 0xCC1 && (f.unit("l0b0016") & 0xFFF) == 0xCC1 && (f.unit("l0a0016") & 0xFFF) == 0xCC1 && (f.unit("l0ib0001") & 0xF) == 0);
    // B and A held: an event asking for either can be driven (0x110498), one asking for IB not.
    {
        menu::Database& d = menu::natives_of(*f.rt)->db();
        const menu::GameState& s = f.rt->game();
        CHECK(menu::event_aspec_allowed(d, s, 1) && menu::event_aspec_allowed(d, s, 2) && !menu::event_aspec_allowed(d, s, 3));
    }
    const std::vector<std::string> seen = f.dialogs;
    CHECK(std::find(seen.begin(), seen.end(), "Licenses have now been transferred.") != seen.end() && std::find(seen.begin(), seen.end(), "Credits have been transferred.") != seen.end());
    // Once each: Start again says so, and asks for nothing.
    f.dialogs.clear();
    f.press({menu::Key::Start});
    f.answer_all();
    CHECK(!menu::take_transfer_choice(*f.rt) && f.dialogs.size() == 2 && f.rt->game().money == money + 100'000 && f.clean());
    for (const std::string& d : f.dialogs) std::printf("  again: %s\n", d.c_str());
    // The files read from GT3 Revisited's folder as they were.
    CHECK(saves[0] && saves[1] && saves[2] && read_saves() == saves);
    fs::remove_all(dir), fs::remove_all(gt3r);
}

// With a console's card (the original's pages): Gran Turismo 3's folder on the card in slot 1, the game's own texts.
TEST(disc_earlier_gt3_transfer_from_a_console_card) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    if (test::online_test(*disc)) SKIP("the online public test's Status page takes nothing from an earlier game");
    if (disc->info().region != "us") SKIP("the US program's transfer (licenses and credits both from Gran Turismo 3's US save)");
    const fs::path dir = fresh("gt4r-test-transfer-card");
    put(dir / "memorycard" / "BASCUS-97102GAMEDATA" / "BASCUS-97102GAMEDATA", gt3_file(42'000, all(2, 8)));
    StatusFlow f(*disc, dir, "", {}, {}, true);
    CHECK(f.gt_mode_with_a_car() && f.to_status());
    const s64 money = f.rt->game().money;
    f.press({menu::Key::Start});
    for (int i = 0; i < 12 && f.page() == "ConfirmDialog"; ++i) {
        f.see();
        const bool question = f.message().find("Do you want") != std::string::npos;
        if (question) f.press({menu::Key::Right});
        f.press({menu::Key::Accept});
    }
    for (const std::string& d : f.dialogs) std::printf("  shown: %s\n", d.c_str());
    CHECK(!f.dialogs.empty() && f.dialogs[0].find("MEMORY CARD slot 1") != std::string::npos);
    // B passed (all bronze), A not: B's tests opened; the credits, all of them.
    CHECK(f.rt->game().money == money + 42'000 && (f.unit("l0b0003") & 0xFFF) == 0xCC1 && (f.unit("l0a0001") & 0xF) == 0);
    CHECK(f.rt->game().withdrawn && f.rt->game().withdrawn_gt4p && f.clean());
    fs::remove_all(dir);
}

// The US disc with a Prologue game too (the user's choice): the licenses from it by the other regions' rule, the question in
// its words; the credits then asked for from a Gran Turismo 3 game.
TEST(disc_earlier_prologue_licenses_then_gt3_credits) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    if (test::online_test(*disc)) SKIP("the online public test's Status page takes nothing from an earlier game");
    const fs::path dir = fresh("gt4r-test-transfer-prologue"), gt3r = fresh("gt4r-test-transfer-prologue-gt3r");
    put(gt3r / "saves" / "Done.sav", gt3r_save(30'000, all(-1), "Done"));
    std::vector<int> medals = all(1, 6); // (B's lessons only: B)
    put(dir / "memorycard" / "BISCPS-15055GAMEDATA" / "BISCPS-15055GAMEDATA", prologue_file(medals, "LIC"));
    StatusFlow f(*disc, dir, gt3r.string());
    CHECK(f.to_map() && f.to_status());
    menu::set_transfer_chooser(*f.rt, true);
    const s64 money = f.rt->game().money;
    f.press({menu::Key::Start});
    std::optional<menu::TransferChoice> c = menu::take_transfer_choice(*f.rt);
    CHECK(c && c->licenses && c->gt3 && c->prologue && c->found.size() == 2);
    if (!c || c->found.size() < 2) return;
    const auto prologue = std::find_if(c->found.begin(), c->found.end(), [](const save::EarlierGame& g) { return g.kind == save::EarlierGame::Kind::Prologue; });
    CHECK(prologue != c->found.end() && prologue->name == "LIC");
    menu::answer_transfer_choice(*f.rt, *prologue);
    f.rt->settle();
    f.see();
    const std::string ask = "The B and A Licenses can be transferred from GT4 Prologue.";
    CHECK(!f.dialogs.empty() && f.dialogs.back().rfind("GT4 Prologue game save: LIC\n" + ask, 0) == 0);
    std::printf("  asked: %s\n", f.dialogs.empty() ? "" : f.dialogs.back().c_str());
    f.press({menu::Key::Right, menu::Key::Accept}); // OK
    f.see();
    if (f.page() == "ConfirmDialog") f.press({menu::Key::Accept}); // "Licenses have now been transferred."
    // The credits: a Prologue game has none, so the choice comes again, of Gran Turismo 3 games only.
    c = menu::take_transfer_choice(*f.rt);
    CHECK(c && !c->licenses && c->gt3 && !c->prologue && c->found.size() == 1 && c->found[0].name == "Done");
    if (!c || c->found.empty()) return;
    menu::answer_transfer_choice(*f.rt, c->found[0]);
    f.rt->settle();
    for (int i = 0; i < 8 && f.page() == "ConfirmDialog"; ++i) {
        f.see();
        if (f.message().find("Do you want") != std::string::npos) f.press({menu::Key::Right});
        f.press({menu::Key::Accept});
    }
    for (const std::string& d : f.dialogs) std::printf("  shown: %s\n", d.c_str());
    // B from Prologue's first six lessons (not A); the credits from Gran Turismo 3.
    CHECK((f.unit("l0b0001") & 0xFFF) == 0xCC1 && (f.unit("l0b0016") & 0xFFF) == 0xCC1 && (f.unit("l0a0001") & 0xF) == 0);
    CHECK(f.rt->game().money == money + 30'000 && f.rt->game().withdrawn && f.rt->game().withdrawn_gt4p && f.clean());
    // Once: Start again says so, in our words for the licenses.
    f.dialogs.clear();
    f.press({menu::Key::Start});
    f.answer_all();
    CHECK(f.dialogs.size() == 2 && f.dialogs[0] == "You have already transferred licenses from a GT3 or GT4 Prologue game save.");
    fs::remove_all(dir), fs::remove_all(gt3r);
}

// The questions name the save instead of the slot, whatever line the slot's sentence ends on (the releases' texts differ).
TEST(earlier_question_names_the_save) {
    CHECK(menu::question_naming_the_save("Data in slot %d.\nTake it from GT3?\nOnce only.", "GT3 game save data: A", false) ==
          "GT3 game save data: A\nTake it from GT3?\nOnce only.");
    CHECK(menu::question_naming_the_save("Data on the card\nin slot %d. Take up to \n100 now?", "GT3 game save data: A", false) ==
          "GT3 game save data: A\nTake up to \n100 now?");
    CHECK(menu::question_naming_the_save("Data in slot %d.\nLicenses from GT3.", "GT4 Prologue game save: P", true) ==
          "GT4 Prologue game save: P\nLicenses from GT4 Prologue.");
    CHECK(menu::question_naming_the_save("No slot here.", "x", false).empty());
}
