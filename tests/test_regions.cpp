// The releases of Gran Turismo 4 (docs/formats/menu.md "The release's region and language"): each disc's region, card
// product and language, and its menus booted as its own program boots them.

#include "test_framework.h"

#include "gt4r/formats/db/race_events.h"
#include "gt4r/formats/db/race_labels.h"
#include "gt4r/menu/font.h"
#include "gt4r/menu/kanji_font.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/menu/text_table.h"
#include "gt4r/race/dive_camera.h"
#include "gt4r/race/race_display.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/program.h"

#include <algorithm>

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

// Japan's and the US disc's boots go straight to the memory card's question, in their own language.
TEST(disc_regions_boot_without_language_page) {
    int ran = 0;
    for (const char* serial : {"SCUS_973.28", "SCPS_170.01"}) {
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
        if (d->info().game != Game::GT4) continue;
        ++ran;
        db::SpecDb sdb = sim::ai::open_specdb(*d);
        gt3r::Volume* vol = &d->volume();
        const db::RaceEvents events(sdb, [vol](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        });
        const std::string own = db::race_labels("l0b0001", d->info().region)[1];
        CHECK(own == d->info().region + "l0b0001");
        CHECK(events.event(own).has_value());
        CHECK(vol->find("replay/license/" + own) != nullptr);
    }
    if (!ran) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}

// The tables the race's pictures read of the program (the display's places and dials, the replay's dive cameras), found in
// every release's program: Europe's at v1.01's places, Japan's and Korea's at their own.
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
    CHECK(menu::system_font_path("tw") == "font/tw_system.fnt");
    CHECK(menu::race_kanji_font_path("us").empty() && menu::race_kanji_font_path("uk").empty());
    CHECK(menu::race_kanji_font_path("jp") == "font/jp_race.kf" && menu::race_kanji_font_path("kr") == "font/kr_race.kf");
}

// Korea's race words (rtext/raceKR.rt2: the penalty, the B-spec pace and the monitor's line in hangul) have their cells in
// kr_race.kf's face for the race display's fonts, as its system font kr_system.fnt sizes them.
TEST(disc_regions_korea_race_words_have_cells) {
    Disc* d = release_disc("SCKA_300.01");
    if (!d) SKIP("needs Gran Turismo 4 (Korea), SCKA-30001 (GT4R_DISC)");
    auto read = [d](const std::string& path) {
        const gt3r::Volume::Entry* e = d->volume().find(path);
        return e ? std::optional<Bytes>(d->volume().read(*e)) : std::nullopt;
    };
    const std::optional<Bytes> system = read(menu::system_font_path(d->info().region)), race = read(menu::race_kanji_font_path(d->info().region));
    const std::optional<Bytes> words = read("rtext/raceKR.rt2");
    CHECK(system && race && words);
    if (!system || !race || !words) return;
    const gt3r::text::FontFile fonts = menu::read_fonts(*system);
    const menu::KanjiFont kanji = menu::KanjiFont::parse(*race);
    const menu::TextTable table = menu::TextTable::parse(*words);
    size_t hangul = 0, missing = 0;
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
                if (c >= 0xAC00 && c <= 0xD7A3) ++hangul, missing += face->cell(u32(c)) < 0;
    }
    std::printf("  %zu hangul characters, %zu without a cell\n", hangul, missing);
    CHECK(hangul > 100 && missing == 0);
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
