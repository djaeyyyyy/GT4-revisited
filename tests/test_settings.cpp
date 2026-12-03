// The app's settings (src/gt4r/settings), the picture's shape (race/game_area.h), the mods' order and the textures a pack
// replaces, with the disc's own files.

#include "test_framework.h"

#include "base/config.h"
#include "base/file.h"
#include "formats/png_reader.h"
#include "formats/png_writer.h"
#include "formats/texture_pack.h"
#include "gt4r/app/loading_timing.h"
#include "gt4r/disc/disc.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/input/player_controls.h"
#include "gt4r/race/drive_camera.h"
#include "gt4r/race/game_area.h"
#include "gt4r/race/race_display.h"
#include "gt4r/settings/mod_files.h"
#include "gt4r/settings/pcsx2_pack.h"
#include "gt4r/settings/texture_files.h"
#include "gt4r/settings/video.h"

#include <cmath>
#include <map>
#include <set>

#include <filesystem>

using namespace gt4r;
using namespace gt4r::settings;

#define CHECK_EQ(a, b) CHECK((a) == (b))
#define REQUIRE(cond) \
    do { \
        CHECK(cond); \
        if (!(cond)) return; \
    } while (0)

TEST(settings_video_round_trip) {
    // Nothing written: the defaults, and saving them writes nothing.
    gt3r::IniDocument ini;
    Video v = Video::load(ini);
    CHECK(v == Video{});
    CHECK_EQ(v.msaa, 4);
    v.save(ini);
    CHECK(ini.serialize().find("video") == std::string::npos);
    // Every field changed comes back, and only the changed ones are written.
    v.fullscreen = true, v.vsync = false, v.limit_60fps = true, v.show_fps = true, v.dynamic_resolution = true, v.sharp_menu_models = false, v.texture_packs = false, v.quick_loading = false;
    v.showroom_wheels = !v.showroom_wheels;
    v.msaa = 8, v.anisotropy = 16, v.render_scale = 1.25f, v.gamma = 1.15f, v.aspect = gt3r::platform::Aspect::Classic, v.gpu = Gpu::Gles;
    v.save(ini);
    CHECK(Video::load(ini) == v);
    CHECK(Video::load(gt3r::IniDocument::parse(ini.serialize())) == v);
    // Back to the defaults: the same again (gamma's line goes).
    Video{}.save(ini);
    CHECK(Video::load(ini) == Video{});
    CHECK(!ini.get("video", "gamma"));
    // A hand-written file: other words, values out of range.
    const Video odd = Video::load(gt3r::IniDocument::parse("[video]\nmsaa = 6\nanisotropy = 100\nvsync = 0\nfullscreen = yes\nrender_scale = wide\naspect = 5:4\ngpu = 0\ngamma = 9\n"));
    CHECK_EQ(odd.msaa, 4);
    CHECK_EQ(odd.anisotropy, 16);
    CHECK(!odd.vsync && odd.fullscreen);
    CHECK(!odd.render_scale);
    CHECK(odd.aspect == gt3r::platform::Aspect::Fill);
    // The screen's shape by default; a config naming 16:9 or 4:3 keeps it.
    CHECK(Video{}.aspect == gt3r::platform::Aspect::Fill);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nvsync = on\n")).aspect == gt3r::platform::Aspect::Fill);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\naspect = 16:9\n")).aspect == gt3r::platform::Aspect::Wide);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\naspect = 4:3\n")).aspect == gt3r::platform::Aspect::Classic);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\naspect = Fill\n")).aspect == gt3r::platform::Aspect::Fill);
    {
        // Another setting changed leaves the shape unwritten (it stays the default); the shape chosen is written.
        gt3r::IniDocument c;
        Video d;
        d.vsync = false;
        d.save(c);
        CHECK(!c.get("video", "aspect"));
        d.aspect = gt3r::platform::Aspect::Wide;
        d.save(c);
        CHECK(c.get("video", "aspect").value_or("") == "16:9");
    }
    CHECK(odd.gpu == Gpu::Off);
    CHECK(std::fabs(odd.gamma - 2.0f) < 1e-6f);
}

TEST(settings_frame_limit) {
    CHECK_EQ(limited_rate(120, false), 0.0);
    CHECK_EQ(limited_rate(60, true), 0.0);
    CHECK_EQ(limited_rate(59.94, true), 0.0);
    CHECK_EQ(limited_rate(90, true), 0.0);
    CHECK_EQ(limited_rate(120, true), 60.0);
    CHECK_EQ(limited_rate(144, true), 72.0);
    CHECK_EQ(limited_rate(240, true), 60.0);
    CHECK(std::fabs(limited_rate(119.88, true) - 59.94) < 1e-9);
    CHECK_EQ(limited_rate(0, true), 0.0);
}

TEST(settings_resolutions) {
    std::vector<Resolution> r = resolutions(1.0f, 1.0f, 4.0f);
    CHECK_EQ(r.size(), size_t(13));
    CHECK_EQ(r.front().name, std::string("50%"));
    CHECK_EQ(r.back().name, std::string("400%"));
    size_t at = resolution_index(r, std::nullopt);
    CHECK_EQ(r[at].name, std::string("Automatic (100%)"));
    CHECK(r[at + 1].scale && *r[at + 1].scale == 1.0f); // (in its place among the sizes)
    CHECK_EQ(r[resolution_index(r, 0.74f)].name, std::string("75%"));
    r = resolutions(0.62f, 1.0f, 1.0f);
    CHECK_EQ(r.back().name, std::string("100%"));
    CHECK_EQ(r[resolution_index(r, std::nullopt)].name, std::string("Automatic (up to 100%)"));
}

TEST(settings_game_area) {
    using namespace race;
    CHECK(std::fabs(canvas_side(640) - 106.6667f) < 1e-3f);
    CHECK_EQ(canvas_side(480), 0.0f);
    // The program's 96 at 16:9 and none at 4:3; wider pictures carry the parts out with their edge, at the same margin.
    CHECK_EQ(anchor_push(canvas_side(640)), 96.0f);
    CHECK_EQ(anchor_push(0), 0.0f);
    const float wide = canvas_side(960);
    CHECK(std::fabs((wide - anchor_push(wide)) - (canvas_side(640) - 96.0f)) < 1e-3f);
    DisplayPlace right;
    right.x = 600, right.anchor_x = 1 | 4 | 8;
    CHECK_EQ(place_x(right, true), 696.0f);
    set_wide_push(anchor_push(wide));
    CHECK(std::fabs(place_x(right, true) - (600 + anchor_push(wide))) < 1e-3f);
    CHECK_EQ(place_x(right, false), 600.0f);
    set_wide_push(96.0f);
    // A picture narrower than 4:3 (fill on a screen squarer than 4:3): the canvas fits its width, in the middle, with room above
    // and below; at 4:3 and wider it is 360 tall with none.
    CHECK_EQ(canvas_scale(480), 0.75f);
    CHECK_EQ(canvas_scale(640), 0.75f);
    CHECK_EQ(canvas_top(480), 0.0f);
    CHECK_EQ(canvas_top(640), 0.0f);
    CHECK(std::fabs(canvas_scale(432) - 0.675f) < 1e-6f);
    CHECK(std::fabs(canvas_top(432) * 2 + 480 - 360 / canvas_scale(432)) < 1e-3f); // (the canvas and its room fill the 360)
    CHECK_EQ(canvas_side(432), 0.0f);
}

TEST(settings_picture_width) {
    using gt3r::platform::Aspect;
    // The Pixel Fold's inner screen (2208 x 1840, 1.2:1): a race fills it, the menus' pages stay 4:3.
    CHECK_EQ(picture_width(Aspect::Fill, 2208, 1840, true), 432);
    CHECK_EQ(picture_width(Aspect::Fill, 2208, 1840, false), 480);
    // Its outer screen (22:9), phones, PCs.
    CHECK_EQ(picture_width(Aspect::Fill, 2092, 856, true), 880);
    CHECK_EQ(picture_width(Aspect::Fill, 2400, 1080, false), 800);
    CHECK_EQ(picture_width(Aspect::Fill, 1920, 1080, true), 640);
    CHECK_EQ(picture_width(Aspect::Fill, 1920, 1200, true), 576);
    CHECK_EQ(picture_width(Aspect::Fill, 3440, 1440, true), 860);
    CHECK_EQ(picture_width(Aspect::Fill, 5120, 1440, true), 1280);
    CHECK_EQ(picture_width(Aspect::Fill, 1024, 768, true), 480);
    // Narrower than 1:1, and the limit of 4:1: bars.
    CHECK_EQ(picture_width(Aspect::Fill, 800, 1000, true), 360);
    CHECK_EQ(picture_width(Aspect::Fill, 8000, 1000, true), 1440);
    // The player's 16:9 and 4:3 whatever the screen.
    CHECK_EQ(picture_width(Aspect::Wide, 2208, 1840, true), 640);
    CHECK_EQ(picture_width(Aspect::Classic, 2560, 1080, true), 480);
    CHECK_EQ(picture_width(Aspect::Fill, 0, 0, true), 640);
    // The view: wider than 4:3 shows more at the sides (the vertical angle stays), narrower keeps 4:3's width of the scene.
    race::ViewPose v;
    v.fov = 1.2f;
    CHECK(std::fabs(v.fovy(4.0f / 3.0f) - v.fovy()) < 1e-6f);
    CHECK(std::fabs(v.fovy(21.0f / 9.0f) - v.fovy()) < 1e-6f);
    CHECK(std::fabs(std::tan(v.fovy(1.2f) * 0.5f) * 1.2f - std::tan(v.fov * 0.5f)) < 1e-5f);
    CHECK(v.fovy(1.0f) > v.fovy(1.2f));
}

TEST(settings_mod_priority_text) {
    CHECK_EQ(with_priority("", 3), std::string("[mod]\npriority = 3\n"));
    CHECK_EQ(with_priority("; note\n[mod]\nname = A\n", 3), std::string("; note\n[mod]\nname = A\npriority = 3\n"));
    CHECK_EQ(with_priority("[mod]\nname = A\npriority = 1 \nauthor = B\n", 12), std::string("[mod]\nname = A\npriority = 12\nauthor = B\n"));
    // Another section's line of that name is not it; line ends stay as they are.
    CHECK_EQ(with_priority("[mod]\r\nname = A\r\n\r\n[other]\r\npriority = 5\r\n", 2), std::string("[mod]\r\nname = A\r\npriority = 2\r\n\r\n[other]\r\npriority = 5\r\n"));
    const std::string text = with_priority("\xEF\xBB\xBF[mod]\nname = A\n", 7);
    CHECK_EQ(text.substr(3), std::string("[mod]\nname = A\npriority = 7\n"));
    CHECK_EQ(gt3r::IniDocument::parse(with_priority("[mod]\nname=A\n#priority = 9\n", 4)).get("mod", "priority").value_or(""), std::string("4"));
}

TEST(settings_mod_order) {
    const auto order = [](std::vector<ModPlace> mods) {
        sort_places(mods);
        std::string s;
        for (const ModPlace& m : mods) s += m.id;
        return s;
    };
    const auto moved = [&](std::vector<ModPlace> mods, size_t at, int d) {
        const std::vector<ModPlace> change = move_mod(mods, at, d);
        for (const ModPlace& c : change)
            for (ModPlace& m : mods)
                if (m.id == c.id) m.priority = c.priority;
        return std::pair<std::string, size_t>(order(mods), change.size());
    };
    // (equal numbers: the later name wins, as the shared engine's file layer has it)
    const std::vector<ModPlace> same{{"a", 0}, {"b", 0}, {"c", 0}};
    CHECK_EQ(order(same), std::string("cba"));
    CHECK_EQ(moved(same, 2, -1).first, std::string("cab"));
    CHECK_EQ(moved(same, 0, 1).first, std::string("bca"));
    CHECK_EQ(moved(same, 0, -1).second, size_t(0));
    CHECK_EQ(moved(same, 2, 1).second, size_t(0));
    const std::vector<ModPlace> spread{{"a", 10}, {"b", 5}, {"c", -3}};
    CHECK_EQ(order(spread), std::string("abc"));
    CHECK_EQ(moved(spread, 2, -1).first, std::string("acb"));
    CHECK_EQ(moved(spread, 0, 1).first, std::string("bac"));
    // Every move from every order comes out as asked.
    std::vector<ModPlace> mods{{"a", 0}, {"b", 2}, {"c", 2}, {"d", 1}, {"e", 0}};
    for (int round = 0; round < 40; ++round) {
        const size_t at = size_t(round * 7) % 5;
        const int d = round % 2 ? 1 : -1;
        std::string want = order(mods);
        if (int(at) + d >= 0 && int(at) + d < 5) std::swap(want[at], want[size_t(int(at) + d)]);
        for (const ModPlace& c : move_mod(mods, at, d))
            for (ModPlace& m : mods)
                if (m.id == c.id) m.priority = c.priority;
        CHECK_EQ(order(mods), want);
    }
}

TEST(settings_controls_words) {
    // The config keeps the game's words; the input layer reads its own.
    gt3r::InputManager in;
    gt3r::IniDocument ini = gt3r::IniDocument::parse("[player2]\nrace = original\nrumble = original\n");
    gt3r::IniDocument engine = ini;
    input::translate_config(engine);
    in.load(engine);
    CHECK(in.race_uses_menu_pad(1));
    in.set_background(true);
    gt3r::Chord c;
    CHECK(gt3r::Chord::parse("key.n+key.m", c));
    in.bind_action(0, gt3r::PadAction::NextSong, c, true);
    input::save_config(in, ini);
    CHECK_EQ(ini.get("player2", "race").value_or(""), std::string("original"));
    CHECK_EQ(ini.get("player2", "rumble").value_or(""), std::string("original"));
    CHECK_EQ(gt3r::to_lower(ini.get("input", "background").value_or("")), std::string("on"));
    CHECK(ini.get("player1.actions", "next_song").value_or("").size() > 4);
}

// A car's textures as the pack knows them: those its models are built from, in every paint; a picture put in the pack is what the
// model shows.
TEST(disc_texture_pack_car) {
    Disc* full = nullptr;
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4) full = d;
    if (!full) SKIP("no Gran Turismo 4 disc");
    Disc& disc = *full;
    const FileReader read = [&disc](const std::string& path) -> std::optional<Bytes> {
        if (const auto* e = disc.volume().find(path)) return disc.volume().read(*e);
        return std::nullopt;
    };
    std::string path;
    for (const ImageFile& f : disc.files())
        if (f.path.rfind("car/lod/", 0) == 0 && f.path.find('.') == std::string::npos && disc.volume().find(f.path + ".pat")) {
            path = f.path;
            break;
        }
    REQUIRE(!path.empty());
    REQUIRE(has_pack_textures(path));
    CHECK(!has_pack_textures(path + ".pat"));
    CHECK(!has_pack_textures("bgm/race_01.ads"));
    const Bytes file = *read(path), pat = *read(path + ".pat");
    const u32 paints = car::paint_count(pat);
    REQUIRE(paints > 1);
    std::map<u64, std::string> named;
    std::set<std::string> folders;
    for_each_texture(path, file, read, [&](const std::string& name, const gt3r::texture_pack::FileTexture& t) { named.emplace(t.key, name), folders.insert(name); });
    for (u32 p = 0; p < paints; ++p) {
        char folder[24];
        std::snprintf(folder, sizeof folder, "/paint%02u", p);
        CHECK(folders.count(path + folder));
        // (the plain textures of the model: those the decoder leaves as the set has them)
        car::Options o;
        o.paint = p, o.wheels = false;
        const gt3r::scene::Model m = car::build_car(file, pat, nullptr, o, "car");
        size_t found = 0;
        for (const gt3r::scene::Texture& t : m.textures) found += named.count(gt3r::texture_pack::key_of(t.width, t.height, t.rgba.data()));
        CHECK(found * 2 > m.textures.size());
    }
    // A pack's picture replaces the texture in the model.
    car::Options o;
    o.wheels = false;
    const gt3r::scene::Model plain = car::build_car(file, pat, nullptr, o, "car");
    const gt3r::scene::Texture* some = nullptr;
    for (const gt3r::scene::Texture& t : plain.textures)
        if (!some && named.count(gt3r::texture_pack::key_of(t.width, t.height, t.rgba.data()))) some = &t;
    REQUIRE(some != nullptr);
    const u64 key = gt3r::texture_pack::key_of(some->width, some->height, some->rgba.data());
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-test-texture-pack";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const std::string png = dir.string() + "/x-" + gt3r::texture_pack::key_name(key) + ".png";
    std::vector<u32> magenta(64 * 64, 0xFFFF00FFu);
    REQUIRE(gt3r::write_host_file(png, gt3r::encode_png(64, 64, magenta)));
    auto pack = std::make_shared<gt3r::texture_pack::Pack>();
    CHECK_EQ(pack->add_folder(dir.string()), size_t(1));
    gt3r::texture_pack::set_pack(pack);
    const gt3r::scene::Model changed = car::build_car(file, pat, nullptr, o, "car");
    gt3r::texture_pack::set_pack(nullptr);
    REQUIRE(changed.textures.size() == plain.textures.size());
    size_t replaced = 0;
    for (const gt3r::scene::Texture& t : changed.textures) replaced += t.width == 64 && t.height == 64 && t.rgba == magenta;
    CHECK(replaced >= 1);
    // Without the pack the same models as before.
    const gt3r::scene::Model again = car::build_car(file, pat, nullptr, o, "car");
    for (size_t i = 0; i < again.textures.size(); ++i) CHECK(again.textures[i].rgba == plain.textures[i].rgba);
    std::filesystem::remove_all(dir);
}

// A PCSX2 pack's folder and its mod's name.
TEST(settings_pcsx2_pack_folder) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-test-pcsx2-folder";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "textures" / "SCUS-97328" / "replacements");
    // (The folder found inside a picked one is joined with '/', which every system reads.)
    const std::string top = dir.string(), pack = top + "/textures/SCUS-97328";
    CHECK_EQ(pcsx2_pack_folder(pack, "SCUS-97328"), pack);
    CHECK_EQ(pcsx2_pack_folder(pack + "/", "SCUS-97328"), pack);
    CHECK_EQ(pcsx2_pack_folder(top + "/textures", "SCUS-97328"), pack);
    CHECK_EQ(pcsx2_pack_folder(top, "SCUS-97328"), pack);
    CHECK(pcsx2_pack_folder(dir.string(), "SCES-51719").empty());
    CHECK_EQ(pcsx2_mod_id(pack), std::string("pcsx2_scus_97328"));
    CHECK_EQ(pcsx2_mod_id("/x/My Pack"), std::string("pcsx2_my_pack"));
    std::filesystem::remove_all(dir);
}

// A PCSX2 pack's picture of a car's painted texture: recognized by its dump (PCSX2's alpha, 0x80 opaque) and saved under the key.
TEST(disc_pcsx2_pack_car) {
    Disc* full = nullptr;
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4) full = d;
    if (!full) SKIP("no Gran Turismo 4 disc");
    Disc& disc = *full;
    const FileReader read = [&disc](const std::string& path) -> std::optional<Bytes> {
        if (const auto* e = disc.volume().find(path)) return disc.volume().read(*e);
        return std::nullopt;
    };
    std::string path;
    for (const ImageFile& f : disc.files())
        if (f.path.rfind("car/lod/", 0) == 0 && f.path.find('.') == std::string::npos && disc.volume().find(f.path + ".pat")) {
            path = f.path;
            break;
        }
    REQUIRE(!path.empty());
    // An opaque texture of the second paint that the first paint does not have.
    std::set<u64> first;
    const Bytes file = *read(path);
    for_each_texture(path, file, read, [&](const std::string& name, const gt3r::texture_pack::FileTexture& t) {
        if (name == path + "/paint00") first.insert(t.key);
    });
    std::string name;
    u64 key = 0;
    gt3r::scene::Texture tex;
    for_each_texture(path, file, read, [&](const std::string& n, const gt3r::texture_pack::FileTexture& t) {
        if (key || n != path + "/paint01" || first.count(t.key)) return;
        for (u32 c : t.texture->rgba)
            if (c >> 24 != 0xFF) return;
        name = n, key = t.key, tex = *t.texture;
    });
    REQUIRE(key != 0);
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-test-pcsx2-pack";
    std::filesystem::remove_all(dir);
    std::vector<u32> dumped = tex.rgba;
    for (u32& c : dumped) c = (c & 0x00FFFFFFu) | 0x80000000u;
    const std::string png = "1234567890abcdef-00005678.png";
    std::filesystem::create_directories(dir / "pack" / "dumps");
    std::filesystem::create_directories(dir / "pack" / "replacements" / "cars");
    REQUIRE(gt3r::write_host_file((dir / "pack" / "dumps" / png).string(), gt3r::encode_png(tex.width, tex.height, dumped)));
    std::vector<u32> picture(size_t(tex.width) * 2 * tex.height * 2, 0x80336699u);
    REQUIRE(gt3r::write_host_file((dir / "pack" / "replacements" / "cars" / png).string(), gt3r::encode_png(tex.width * 2, tex.height * 2, picture)));
    REQUIRE(gt3r::write_host_file((dir / "pack" / "replacements" / "other-00000001.png").string(), gt3r::encode_png(2, 2, std::vector<u32>(4, 0x80FFFFFFu))));
    const Pcsx2Conversion r = convert_pcsx2_pack({path}, read, (dir / "pack").string(), (dir / "mod").string(), "Test pack");
    CHECK(r.ok);
    CHECK(r.message.find("Converted 1 of 2") == 0);
    const std::optional<Bytes> out = gt3r::read_host_file((dir / "mod" / "textures" / ("1234567890abcdef-00005678-" + gt3r::texture_pack::key_name(key) + ".png")).string());
    REQUIRE(out.has_value());
    const gt3r::PngImage img = gt3r::decode_png(*out);
    CHECK(img.width == tex.width * 2 && img.height == tex.height * 2 && img.rgba[0] == 0xFF336699u);
    CHECK(gt3r::host_path_exists((dir / "mod" / "mod.ini").string()));
    const std::optional<Bytes> report = gt3r::read_host_file((dir / "mod" / "pcsx2-import.txt").string());
    CHECK(report && std::string(report->begin(), report->end()).find("other-00000001.png") != std::string::npos);
    // The whole textures behind a name: those for_each_texture gives under it.
    size_t named = 0;
    textures_named(name, read, [&](const gt3r::texture_pack::FileTexture& t) { named += t.key == key; });
    CHECK_EQ(named, size_t(1));
    std::filesystem::remove_all(dir);
}

// A PCSX2 pack with replacements/ only: pictures named as PCSX2 2.8 named its dumps of a Daihatsu's textures in a race (a texture
// that fills its blocks, one whose region cuts its height, one whose region cuts its width) are recognized by name.
TEST(disc_pcsx2_pack_names) {
    Disc* full = nullptr;
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && d->info().key == "SCUS-97328") full = d;
    if (!full) SKIP("no Gran Turismo 4 (SCUS-97328) disc");
    Disc& disc = *full;
    const FileReader read = [&disc](const std::string& path) -> std::optional<Bytes> {
        if (const auto* e = disc.volume().find(path)) return disc.volume().read(*e);
        return std::nullopt;
    };
    const std::string path = "car/lod/daih0005";
    REQUIRE(read(path).has_value());
    const std::vector<std::string> names = {"10ae13583a7d109f-e28555b673f4182-00001554", "15726edb44386c64-a5ec404214701af6-r0x48-000019d4",
                                            "24cb212751442f2f-40bd1faa9755982b-r96x0-000019d4"};
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-test-pcsx2-names";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "pack" / "replacements" / "car");
    for (const std::string& n : names)
        REQUIRE(gt3r::write_host_file((dir / "pack" / "replacements" / "car" / (n + ".png")).string(), gt3r::encode_png(8, 8, std::vector<u32>(64, 0x80336699u))));
    REQUIRE(gt3r::write_host_file((dir / "pack" / "replacements" / "0123456789abcdef-00001554.png").string(), gt3r::encode_png(2, 2, std::vector<u32>(4, 0x80FFFFFFu))));
    const Pcsx2Conversion r = convert_pcsx2_pack({path}, read, (dir / "pack").string(), (dir / "mod").string(), "Test pack");
    CHECK(r.ok);
    CHECK(r.message.find("Converted 3 of 4") == 0);
    // Saved under the texture's key: "<name>-<key>.png".
    std::set<std::string> saved;
    for (const auto& e : std::filesystem::directory_iterator(dir / "mod" / "textures")) {
        const std::string f = e.path().filename().string();
        if (f.size() > 21 && gt3r::texture_pack::key_in_file_name(f)) saved.insert(f.substr(0, f.size() - 21));
    }
    for (const std::string& n : names) CHECK(saved.count(n) == 1);
    const std::optional<Bytes> report = gt3r::read_host_file((dir / "mod" / "pcsx2-import.txt").string());
    CHECK(report && std::string(report->begin(), report->end()).find("0123456789abcdef-00001554.png") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST(settings_loading_page_timing) {
    using gt4r::loading::Timing;
    // Quick is the default and "original" the other word.
    CHECK(Video{}.quick_loading);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nloading_page = original\n")).quick_loading == false);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nloading_page = Quick\n")).quick_loading);
    const Timing q{true}, o{false};
    // Between projects: the original's page is 2.75 s at the least (covered at 1 s, held to 2.5 s, out in 0.25 s).
    CHECK_EQ(o.cover(), 1.0f);
    CHECK_EQ(o.ends_at(1.0f), 2.5f);
    CHECK_EQ(o.ends_at(3.0f), 3.5f);
    CHECK(o.picture(2.0f) == 1.0f && o.picture(1.0f) == 0.0f);
    // Quick: covered in 0.25 s, no picture, no hold, 0.5 s in all.
    CHECK_EQ(q.cover(), 0.25f);
    CHECK_EQ(q.ends_at(0.25f), 0.25f);
    CHECK_EQ(q.picture(5.0f), 0.0f);
    CHECK_EQ(q.black(0.125f), 0.5f);
    CHECK(!Timing::gone(0.4f, 0.25f) && Timing::gone(0.5f, 0.25f));
    CHECK_EQ(Timing::out(0.375f, 0.25f), 0.5f);
    // Before a race: the original waits 1.2 s; quick shows the held page once and reads the race.
    CHECK(!o.capture_ready(1.0f, 60) && o.capture_ready(1.2f, 72));
    CHECK(!q.capture_ready(0.0f, 0) && q.capture_ready(0.0f, 1));
    CHECK_EQ(q.capture_tacho(0.2f), 0.0f);
    CHECK_EQ(q.capture_tacho(0.5f), 1.0f);
}
