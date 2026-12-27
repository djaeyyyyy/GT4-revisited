// The releases of Gran Turismo 4 (docs/formats/menu.md "The release's region and language"): each disc's region, card
// product and language, and its menus booted as its own program boots them.

#include "test_framework.h"

#include "gt4r/formats/db/race_events.h"
#include "gt4r/formats/db/race_labels.h"
#include "gt4r/menu/font.h"
#include "gt4r/menu/game.h"
#include "gt4r/menu/image_pack.h"
#include "gt4r/menu/kanji_font.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/menu/text_table.h"
#include "gt4r/race/dive_camera.h"
#include "gt4r/race/license_rules.h"
#include "gt4r/race/race_display.h"
#include "gt4r/race/strobe.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/save/memory_card.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/program_prologue.h"

#include <algorithm>
#include <set>

using namespace gt4r;

namespace {

Disc* release_disc(const char* serial) {
    for (const std::unique_ptr<Disc>& d : test::discs())
        if (d->info().serial == serial) return d.get();
    return nullptr;
}

std::unique_ptr<menu::Runtime> runtime_of(Disc& d) {
    menu::Runtime::Config config;
    config.region = d.info().region, config.language = d.info().language, config.product = d.info().product;
    config.console_card = true;
    config.list = [&d](const std::string& folder) {
        std::vector<std::string> out;
        for (const gt3r::Volume::Entry& e : d.volume().entries()) {
            if (e.path.compare(0, folder.size(), folder) != 0) continue;
            const size_t slash = e.path.find('/', folder.size());
            std::string name = e.path.substr(folder.size(), slash == std::string::npos ? slash : slash + 1 - folder.size());
            if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(std::move(name));
        }
        return out;
    };
    config.program = [&d] { return d.read_program(); };
    return std::make_unique<menu::Runtime>(
        [&d](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = d.volume().find(path);
            if (!e) return std::nullopt;
            return d.volume().read(*e);
        },
        config);
}

std::string page_of(menu::Runtime& rt) { return rt.current_page() ? rt.current_page()->name : std::string(); }

} // namespace

// Each release known by its serial: verified, its region as its program names it, its card folder's product and its
// menus' first language; the program's release by its code.
TEST(disc_regions_identified) {
    struct Want {
        const char* serial;
        const char* region;
        const char* product;
        const char* language;
        sim::Release release;
        bool named = true; // the program one of sim::Release's (Korea's: another build, v1.01's rules)
    };
    const Want wants[] = {
        {"SCUS_973.28", "us", "BASCUS-97328", "US", sim::Release::Us},
        {"SCES_517.19", "uk", "BESCES-51719", "GB", sim::Release::Europe},
        {"SCPS_170.01", "jp", "BISCPS-17001", "JP", sim::Release::Japan},
        {"SCKA_300.01", "kr", "BKSCKA-30001", "KR", sim::Release::Us, false},
        {"SCCS_600.02", "cn", "BCSCCS-60002", "CN", sim::Release::SimplifiedChinese},
        {"SCAJ_300.07", "tw", "BISCAJ-30007", "TW", sim::Release::Japan},
    };
    int ran = 0;
    for (const Want& w : wants) {
        Disc* d = release_disc(w.serial);
        if (!d) continue;
        ++ran;
        const DiscInfo& i = d->info();
        CHECK(i.game == Game::GT4 && i.verified && !i.modified);
        CHECK(i.region == w.region && i.product == w.product && i.language == w.language);
        const sim::Program p = sim::Program::load(*d);
        CHECK(p.known() && p.release_known() == w.named && p.release() == w.release);
    }
    if (!ran) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}

// Europe's boot asks for the language before anything else; French chosen, the menus are French with French units (km/h,
// ch, kgf.m) and the car database's names are the French table's.
TEST(disc_regions_europe_language_page) {
    Disc* d = release_disc("SCES_517.19");
    if (!d) SKIP("needs Gran Turismo 4 (Europe), SCES-51719 (GT4R_DISC)");
    std::unique_ptr<menu::Runtime> rt = runtime_of(*d);
    rt->boot();
    rt->start_project(rt->first_project());
    rt->settle();
    CHECK(page_of(*rt) == "LanguageRoot");
    rt->key(menu::Key::Down), rt->settle();
    rt->key(menu::Key::Accept), rt->settle();
    CHECK(rt->language() == "FR");
    CHECK(rt->game().option_text("language") == "FR");
    CHECK(rt->game().option_text("unit_velocity") == "KMPH" && rt->game().option_text("unit_power") == "CH" && rt->game().option_text("unit_torque") == "KGFM");
    // (the page asks for the boot project again: it starts in French, at the memory card's question)
    if (rt->finished()) rt->advance(), rt->settle();
    CHECK(rt->project() && rt->project()->language() == "FR" && page_of(*rt) == "ConfirmDialog");
}

// Japan's, the US and the two Chinese discs' boots go straight to the memory card's question, in their own language.
TEST(disc_regions_boot_without_language_page) {
    int ran = 0;
    for (const char* serial : {"SCUS_973.28", "SCPS_170.01", "SCCS_600.02", "SCAJ_300.07"}) {
        Disc* d = release_disc(serial);
        if (!d) continue;
        ++ran;
        std::unique_ptr<menu::Runtime> rt = runtime_of(*d);
        rt->boot();
        rt->start_project(rt->first_project());
        rt->settle();
        CHECK(page_of(*rt) == "ConfirmDialog");
        CHECK(rt->project() && rt->project()->language() == d->info().language);
    }
    if (!ran) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}

// A license test's code under each release's own prefix (0x430D20): "usl0b0001", "ukl0b0001", "jpl0b0001", its event row and
// its demonstration's file both there.
TEST(disc_regions_license_labels) {
    int ran = 0;
    for (const std::unique_ptr<Disc>& d : test::discs()) {
        if (d->info().game != Game::GT4 || test::online_test(*d)) continue;
        ++ran;
        db::SpecDb sdb = sim::ai::open_specdb(*d);
        gt3r::Volume* vol = &d->volume();
        const db::RaceEvents events(sdb, [vol](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        });
        const bool traditional_chinese = d->info().region == "tw"; // (its tests are Japan's, under "jp")
        const std::string own = db::race_labels("l0b0001", d->info().region)[traditional_chinese ? 2 : 1];
        CHECK(own == (traditional_chinese ? std::string("jp") : d->info().region) + "l0b0001");
        CHECK(events.event(own).has_value());
        CHECK(vol->find("replay/license/" + own) != nullptr);
    }
    if (!ran) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}

// The tables the race's pictures read of the program (the display's places and dials, the replay's dive cameras), found in
// every release's program: Europe's at v1.01's places, Japan's, Korea's and the two Chinese releases' at their own.
TEST(disc_regions_program_pictures) {
    int ran = 0;
    for (const std::unique_ptr<Disc>& d : test::discs()) {
        if (d->info().game != Game::GT4) continue;
        ++ran;
        const std::shared_ptr<const gt3r::CoreImage> image = d->program_image();
        CHECK(race::read_single_race_layout(image->program, image->load_address).valid());
        CHECK(race::read_mode1_layout(image->program, image->load_address).valid());
        CHECK(race::read_split_layout(image->program, image->load_address, false).valid() && race::read_split_layout(image->program, image->load_address, true).valid());
        CHECK(!race::read_rev_faces(image->program, image->load_address).empty());
        CHECK(!race::read_speed_faces(image->program, image->load_address, false).empty() && !race::read_speed_faces(image->program, image->load_address, true).empty());
        race::DiveDirector dive;
        CHECK(dive.load(image->program, image->load_address));
    }
    if (!ran) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}

// The fonts each region's program loads (0x108CB8, 0x108D80): Korea's and Taiwan's own system fonts, the double-byte race
// fonts of Japan, Korea and Taiwan, none for the US and Europe.
TEST(regions_font_files) {
    CHECK(menu::system_font_path("us") == "font/system.fnt" && menu::system_font_path("uk") == "font/system.fnt");
    CHECK(menu::system_font_path("jp") == "font/system.fnt" && menu::system_font_path("kr") == "font/kr_system.fnt");
    CHECK(menu::system_font_path("tw") == "font/tw_system.fnt" && menu::system_font_path("cn") == "font/cn_system.fnt");
    CHECK(menu::system_font_path("tw", true) == "font/system.fnt" && menu::system_font_path("jp", true) == "font/system.fnt");
    CHECK(menu::race_kanji_font_path("us").empty() && menu::race_kanji_font_path("uk").empty());
    CHECK(menu::race_kanji_font_path("jp") == "font/jp_race.kf" && menu::race_kanji_font_path("kr") == "font/kr_race.kf");
    CHECK(menu::race_kanji_font_path("cn") == "font/cn_race.kf");
    CHECK(menu::kanji_font_paths("CN") == std::vector<std::string>{"font/cn_menu.kf"});
    // The online public test's American menus and race have Japan's, for the marks its texts use.
    CHECK(menu::kanji_font_paths("US", true) == std::vector<std::string>{"font/jp_menu.kf"});
    CHECK(menu::race_kanji_font_path("us", true) == "font/jp_race.kf");
}

// Each region's zone (its car lists' name), as a new game's options have it.
TEST(regions_game_zone) {
    const std::pair<const char*, const char*> zones[] = {{"us", "US"}, {"uk", "EU"}, {"jp", "JP"}, {"kr", "KR"}, {"cn", "CN"}, {"tw", "JP"}};
    for (const auto& [region, zone] : zones) {
        menu::GameState s;
        s.option_defaults(region);
        CHECK(menu::game_zone_of(region) == zone && s.option_text("game_zone") == zone);
    }
}

namespace {

// A release's race words (raceKR.rt2, raceCN.rt2: the penalty, the B-spec pace and the monitor's line) have their cells in its
// race font's face for the race display's fonts, as its own system font sizes them: the characters from `first` to `last`.
void race_words_have_cells(Disc* d, char32_t first, char32_t last) {
    auto read = [d](const std::string& path) {
        const gt3r::Volume::Entry* e = d->volume().find(path);
        return e ? std::optional<Bytes>(d->volume().read(*e)) : std::nullopt;
    };
    const std::optional<Bytes> system = read(menu::system_font_path(d->info().region)), race = read(menu::race_kanji_font_path(d->info().region));
    const std::optional<Bytes> words = read("rtext/race" + d->info().language + ".rt2");
    CHECK(system && race && words);
    if (!system || !race || !words) return;
    const gt3r::text::FontFile fonts = menu::read_fonts(*system);
    const menu::KanjiFont kanji = menu::KanjiFont::parse(*race);
    const menu::TextTable table = menu::TextTable::parse(*words);
    size_t count = 0, missing = 0;
    for (const char* name : {"hm_16", "hn_20R", "hb_24"}) {
        const gt3r::text::LatinFont* font = nullptr;
        for (const gt3r::text::LatinFont& f : fonts.fonts)
            if (f.name == name) font = &f;
        CHECK(font != nullptr);
        if (!font) continue;
        const menu::KanjiFace* face = kanji.face_for_height(font->kanji_height);
        CHECK(face != nullptr);
        if (!face) continue;
        for (const auto& [key, text] : *table.page("RaceDisplay"))
            for (char32_t c : menu::decode_utf8(text))
                if (c >= first && c <= last) ++count, missing += face->cell(u32(c)) < 0;
    }
    std::printf("  %zu characters, %zu without a cell\n", count, missing);
    CHECK(count > 100 && missing == 0);
}

} // namespace

TEST(disc_regions_korea_race_words_have_cells) {
    Disc* d = release_disc("SCKA_300.01");
    if (!d) SKIP("needs Gran Turismo 4 (Korea), SCKA-30001 (GT4R_DISC)");
    race_words_have_cells(d, 0xAC00, 0xD7A3);
}

TEST(disc_regions_simplified_chinese_race_words_have_cells) {
    Disc* d = release_disc("SCCS_600.02");
    if (!d) SKIP("needs Gran Turismo 4 (Simplified Chinese), SCCS-60002 (GT4R_DISC)");
    race_words_have_cells(d, 0x4E00, 0x9FFF);
}

TEST(disc_regions_traditional_chinese_race_words_have_cells) {
    Disc* d = release_disc("SCAJ_300.07");
    if (!d) SKIP("needs Gran Turismo 4 (Traditional Chinese), SCAJ-30007 (GT4R_DISC)");
    race_words_have_cells(d, 0x4E00, 0x9FFF);
}

// Prologue's Traditional Chinese release: its region, its own database's Chinese names and its race words, every character with a
// cell in its font; its race display's pictures and its Chinese race movies.
TEST(disc_regions_prologue_traditional_chinese) {
    Disc* d = release_disc("SCAJ_200.66");
    if (!d) SKIP("needs Gran Turismo 4 Prologue (Traditional Chinese), SCAJ-20066 (GT4R_DISC)");
    const DiscInfo& i = d->info();
    CHECK(i.game == Game::Prologue && i.verified && i.region == "tw" && i.language == "TW" && i.product == "BISCAJ-20066");
    CHECK(save::is_prologue_product(i.product));
    const sim::PrologueProgram build = sim::PrologueProgram::locate(sim::Program::load(*d));
    CHECK(build.recognized() && build.build() == sim::PrologueProgram::Build::Scaj20066);
    auto read = [d](const std::string& path) {
        const gt3r::Volume::Entry* e = d->volume().find(path);
        return e ? std::optional<Bytes>(d->volume().read(*e)) : std::nullopt;
    };
    const std::optional<Bytes> font = read("font/big5.kf"), words = read("rtext/raceTW.rt2");
    CHECK(font && words);
    if (!font || !words) return;
    const menu::KanjiFont kanji = menu::KanjiFont::parse(*font);
    size_t count = 0, missing = 0;
    auto look = [&](const std::string& text) {
        for (char32_t c : menu::decode_utf8(text))
            if (c >= 0x2E80)
                for (const menu::KanjiFace& face : kanji.faces) ++count, missing += face.cell(u32(c)) < 0;
    };
    const menu::TextTable table = menu::TextTable::parse(*words);
    for (const auto& [key, text] : *table.page("RaceDisplay")) look(text);
    const size_t race = count;
    db::SpecDb sdb(read, [d](const std::string& dir) { return d->volume().list_dir(dir); }, "big5");
    for (const db::CarEntry& c : sdb.cars()) {
        CHECK(!c.name.empty());
        look(c.name);
    }
    for (const db::CourseEntry& c : sdb.courses()) look(c.name);
    std::printf("  %s: %zu cells of race words, %zu of names, %zu missing\n", sdb.folder().c_str(), race, count - race, missing);
    CHECK(race > 50 && missing == 0);
    CHECK(read("race/TW/display/display.imgs").has_value());
    for (const char* name : {"pause.strb", "result.strb"}) CHECK(read(race::race_movie_paths(name, i.language, true)[1]).has_value());
    CHECK(read(race::license_results_paths("", i.language, true)[0]).has_value());
    // Every font its movies name is in the files the race loads (sw_20: the name entry's letters).
    std::set<std::string> fonts;
    for (const std::string& path : {menu::system_font_path(i.region, true), std::string("font/menu.fnt"), std::string("font/race.fnt")}) {
        const std::optional<Bytes> file = read(path);
        CHECK(file.has_value());
        if (file)
            for (const auto& f : menu::read_fonts(*file).fonts) fonts.insert(f.name);
    }
    for (const std::string& path : {race::race_movie_paths("pause.strb", i.language, true)[1], race::race_movie_paths("result.strb", i.language, true)[1],
                                    race::license_results_paths("", i.language, true)[0]}) {
        const std::optional<Bytes> file = read(path);
        if (!file) continue;
        for (const std::string& f : race::StrobeMovie::parse(*file).fonts) CHECK(fonts.count(f.substr(0, f.find_first_of("*#"))) == 1);
    }
}

// Europe's options: Language, another language chosen and applied: the options end asking for no project and run again, in
// that language (the menu sequence runs the project named next, the running one until another is asked for).
TEST(disc_regions_europe_options_language) {
    Disc* d = release_disc("SCES_517.19");
    if (!d) SKIP("needs Gran Turismo 4 (Europe), SCES-51719 (GT4R_DISC)");
    std::unique_ptr<menu::Runtime> rt = runtime_of(*d);
    auto press = [&rt](std::initializer_list<menu::Key> keys) {
        for (menu::Key k : keys) rt->key(k), rt->settle();
    };
    auto focus = [&rt] { return rt->focused() ? rt->focused()->name : std::string(); };
    rt->boot();
    rt->start_project(rt->first_project());
    rt->settle();
    CHECK(page_of(*rt) == "LanguageRoot");
    press({menu::Key::Accept}); // English
    for (int k = 0; k < 600 && page_of(*rt) != "ConfirmDialog"; ++k) {
        if (rt->finished()) rt->advance();
        rt->update();
    }
    rt->settle();
    CHECK(page_of(*rt) == "ConfirmDialog");
    press({menu::Key::Left, menu::Key::Accept, menu::Key::Right, menu::Key::Accept});
    if (page_of(*rt) == "MovieRoot") press({menu::Key::Start});
    CHECK(rt->finished() && rt->wanted_project() == "arcade" && rt->advance());
    rt->settle();
    for (int i = 0; i < 6 && focus() != "Option"; ++i) press({menu::Key::Down});
    press({menu::Key::Accept});
    CHECK(rt->finished() && rt->wanted_project() == "option" && rt->advance());
    rt->settle();
    CHECK(page_of(*rt) == "OptionRoot");
    // (the items in a scroll box: Language is in the last group, two to the right of its first)
    for (int i = 0; i < 6 && focus() != "Exit"; ++i) press({menu::Key::Right});
    press({menu::Key::Left});
    for (int i = 0; i < 6; ++i) press({menu::Key::Down});
    for (int i = 0; i < 3 && page_of(*rt) != "LanguageRoot"; ++i) {
        press({menu::Key::Accept});
        if (page_of(*rt) != "LanguageRoot") press({menu::Key::Cancel}), press({menu::Key::Right});
    }
    CHECK(page_of(*rt) == "LanguageRoot" && focus() == "OptionMenu");
    press({menu::Key::Accept, menu::Key::Down, menu::Key::Accept}); // Français
    press({menu::Key::Down});
    CHECK(focus() == "OK");
    press({menu::Key::Accept});
    CHECK(rt->finished() && rt->language() == "FR" && rt->game().option_text("language") == "FR");
    // (no project asked for: the options again, in French)
    CHECK(rt->wanted_project().empty() && rt->advance());
    rt->settle();
    CHECK(rt->project() && rt->project()->name() == "option" && rt->project()->language() == "FR" && page_of(*rt) == "OptionRoot");
}

// Japan's new game: its language (Option +0x0C) is the console's, as language_for_unit is (Japan's reset 0x42EEC0 copies the
// program's language into both); the other releases' defaults keep "US". The game's language picks the race display's pack.
TEST(regions_japan_new_game_language) {
    menu::GameState us;
    us.option_defaults("us");
    CHECK(us.option_text("language") == "US" && !us.options.count("language_for_unit"));
    menu::GameState jp;
    jp.unit_language = "JP";
    jp.option_defaults("jp");
    CHECK(jp.option_text("language") == "JP" && jp.option_text("language_for_unit") == "JP" && jp.option_text("unit_velocity") == "KMPH");
}

// On Japan's disc a new game's language is JP, and that language's race display pack (race_display/gt4/JP/display.gpb) has
// every dial face the program's tables name (the disc's US pack lacks speed_240km, rev_7000 and six others: docs/formats/
// race_display.md "In other builds").
static void race_display_language(Disc* d) {
    std::unique_ptr<menu::Runtime> rt = runtime_of(*d);
    rt->boot();
    rt->start_project(rt->first_project());
    rt->settle();
    const std::string language = rt->game().option_text("language");
    std::printf("  a new game's language %s, language_for_unit %s\n", language.c_str(), rt->game().option_text("language_for_unit").c_str());
    CHECK(language == d->info().language && rt->game().option_text("language_for_unit") == language);
    const gt3r::Volume::Entry* e = d->volume().find("race_display/gt4/" + language + "/display.gpb");
    CHECK(e != nullptr);
    if (!e) return;
    const Bytes file = d->volume().read(*e);
    const menu::ImagePack pack = menu::ImagePack::parse(file);
    const std::shared_ptr<const gt3r::CoreImage> image = d->program_image();
    std::vector<race::DialFace> faces = race::read_rev_faces(image->program, image->load_address);
    for (const race::DialFace& f : race::read_speed_faces(image->program, image->load_address, false)) faces.push_back(f);
    CHECK(faces.size() > 8);
    for (const race::DialFace& f : faces) {
        const bool there = pack.find("image/" + f.picture + ".png") != nullptr;
        if (!there) std::printf("  %s missing\n", f.picture.c_str());
        CHECK(there);
    }
}

// Every language's pack of a disc: the dial faces it lacks come from another of the disc's packs, and a face two packs have is the
// same picture in both.
TEST(disc_regions_dial_faces_in_every_language) {
    size_t ran = 0;
    for (const auto& disc : test::discs()) {
        if (disc->info().game == Game::Prologue) continue;
        const auto read = [&](const std::string& path) {
            const gt3r::Volume::Entry* e = disc->volume().find(path);
            return e ? std::optional<Bytes>(disc->volume().read(*e)) : std::nullopt;
        };
        const std::shared_ptr<const gt3r::CoreImage> image = disc->program_image();
        std::vector<race::DialFace> faces = race::read_rev_faces(image->program, image->load_address);
        for (const race::DialFace& f : race::read_speed_faces(image->program, image->load_address, false)) faces.push_back(f);
        for (const char* language : {"JP", "US", "GB", "FR", "DE", "ES", "IT", "TW", "KR", "CN"}) {
            const std::optional<Bytes> file = read("race_display/gt4/" + std::string(language) + "/display.gpb");
            if (!file) continue;
            ++ran;
            const menu::ImagePack pack = menu::ImagePack::parse(*file);
            size_t lacked = 0;
            for (const race::DialFace& f : faces) {
                const std::optional<Bytes> found = race::find_dial_face(read, f.picture);
                CHECK(found.has_value());
                const menu::ImagePack::Entry* own = pack.find("image/" + f.picture + ".png");
                if (!own) ++lacked;
                else if (found) CHECK(pack.read(*own) == *found);
            }
            std::printf("  %s %s: %zu of %zu faces from another pack\n", disc->info().serial.c_str(), language, lacked, faces.size());
        }
    }
    if (!ran) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}

TEST(disc_regions_japan_race_display_language) {
    Disc* d = release_disc("SCPS_170.01");
    if (!d) SKIP("needs Gran Turismo 4 (Japan), SCPS-17001 (GT4R_DISC)");
    race_display_language(d);
}

TEST(disc_regions_traditional_chinese_race_display_language) {
    Disc* d = release_disc("SCAJ_300.07");
    if (!d) SKIP("needs Gran Turismo 4 (Traditional Chinese), SCAJ-30007 (GT4R_DISC)");
    race_display_language(d);
}
