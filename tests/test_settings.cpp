// The app's settings (src/gt4r/settings), the picture's shape (race/game_area.h), the mods' order and the textures a pack
// replaces, with the disc's own files.

#include "test_framework.h"
#include "vfs/vfs.h"

#include "base/config.h"
#include "base/file.h"
#include "formats/png_reader.h"
#include "formats/png_writer.h"
#include "formats/texture_pack.h"
#include "gt4r/app/game_area.h"
#include "gt4r/app/menu_face3d.h"
#include "gt4r/app/menu_image_key.h"
#include "gt4r/app/picture_shape.h"
#include "gt4r/menu/picture_place.h"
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

// Automatic starts at Full on every platform. Only a benchmark recommendation can lower it.
TEST(settings_smoke_picture) {
    CHECK(Video{}.smoke_picture == SmokePicture::Automatic);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nsmoke_picture = full\n")).smoke_picture == SmokePicture::Full);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nsmoke_picture = Smaller\n")).smoke_picture == SmokePicture::Smaller);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nsmoke_picture = half\n")).smoke_picture == SmokePicture::Automatic);
    CHECK(!smaller_smoke(SmokePicture::Automatic));
    CHECK(!smaller_smoke(SmokePicture::Automatic, "full"));
    CHECK(!smaller_smoke(SmokePicture::Automatic, "unknown"));
    CHECK(smaller_smoke(SmokePicture::Automatic, "smaller"));
    CHECK(!smaller_smoke(SmokePicture::Full) && !smaller_smoke(SmokePicture::Full, "smaller"));
    CHECK(smaller_smoke(SmokePicture::Smaller) && smaller_smoke(SmokePicture::Smaller, "full"));
    gt3r::IniDocument ini;
    Video v;
    v.smoke_picture = SmokePicture::Full;
    v.save(ini);
    CHECK(ini.get("video", "smoke_picture") == std::optional<std::string>("full"));
    CHECK(Video::load(ini).smoke_picture == SmokePicture::Full);
    Video{}.save(ini);
    CHECK(ini.get("video", "smoke_picture") == std::optional<std::string>("auto"));
    CHECK(Video::load(ini) == Video{});
}

// The cars' reflections: Automatic unless the config says pixel or triangle (the shared engine's words, render/car_reflections.h).
TEST(settings_car_reflections) {
    CHECK(Video{}.car_reflections == CarReflections::Automatic);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\ncar_reflection_method = pixel\n")).car_reflections == CarReflections::PerPixel);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\ncar_reflection_method = Triangle\n")).car_reflections == CarReflections::PerTriangle);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\ncar_reflection_method = mirror\n")).car_reflections == CarReflections::Automatic);
    gt3r::IniDocument ini;
    Video v;
    v.car_reflections = CarReflections::PerPixel;
    v.save(ini);
    CHECK(ini.get("video", "car_reflection_method") == std::optional<std::string>("pixel"));
    CHECK(Video::load(ini).car_reflections == CarReflections::PerPixel);
    Video{}.save(ini);
    CHECK(ini.get("video", "car_reflection_method") == std::optional<std::string>("auto"));
}

// At the console resolution a car covers the whole page. A smaller model and its cached
// picture use the same pixels per page unit, even when the page is drawn into a fade texture.
TEST(settings_menu_models_console_resolution) {
    gt3r::render::DrawOptions o;
    menu_face3d::set_console_size(o, {0, 0, 640, 480});
    CHECK(o.fixed_width == 640 && o.fixed_height == 448);
    menu_face3d::set_console_size(o, {80, 100, 320, 120});
    CHECK(o.fixed_width == 320 && o.fixed_height == 112);
    menu_face3d::set_console_size(o, {0, 0, 37.6f, 20});
    CHECK(o.fixed_width == 38 && o.fixed_height == 19);
    menu_face3d::set_console_size(o, {0, 0, 0.2f, 0.2f});
    CHECK(o.fixed_width == 1 && o.fixed_height == 1);
}

// The car pages' stage pictures: Automatic unless the config says full or smaller; Automatic takes the smaller pictures (at most
// 640 x 480, one sample) on phones and tablets alone.
TEST(settings_menu_car_stage) {
    CHECK(Video{}.menu_car_stage == MenuCarStage::Automatic);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nmenu_car_stage = full\n")).menu_car_stage == MenuCarStage::Full);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nmenu_car_stage = Smaller\n")).menu_car_stage == MenuCarStage::Smaller);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nmenu_car_stage = tiny\n")).menu_car_stage == MenuCarStage::Automatic);
    CHECK(smaller_menu_car_stage(MenuCarStage::Automatic, true) && !smaller_menu_car_stage(MenuCarStage::Automatic, false));
    CHECK(!smaller_menu_car_stage(MenuCarStage::Full, true) && !smaller_menu_car_stage(MenuCarStage::Full, false));
    CHECK(smaller_menu_car_stage(MenuCarStage::Smaller, true) && smaller_menu_car_stage(MenuCarStage::Smaller, false));
    gt3r::IniDocument ini;
    Video v;
    v.menu_car_stage = MenuCarStage::Smaller;
    v.save(ini);
    CHECK(ini.get("video", "menu_car_stage") == std::optional<std::string>("smaller"));
    CHECK(Video::load(ini).menu_car_stage == MenuCarStage::Smaller);
    CHECK(Video::load(gt3r::IniDocument::parse(ini.serialize())).menu_car_stage == MenuCarStage::Smaller);
    Video{}.save(ini);
    CHECK(ini.get("video", "menu_car_stage") == std::optional<std::string>("auto"));
    CHECK(Video::load(ini) == Video{});
}

// Weather effects (a mod course's rain, lightning and darkness): Automatic, Full, Reduced or Off, written back as its word.
TEST(settings_weather_effects) {
    CHECK(Video{}.weather_effects == WeatherEffects::Automatic);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nweather_effects = reduced\n")).weather_effects == WeatherEffects::Reduced);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nweather_effects = Off\n")).weather_effects == WeatherEffects::Off);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nweather_effects = storm\n")).weather_effects == WeatherEffects::Automatic);
    CHECK(gt3r::render::weather_effects_level(WeatherEffects::Automatic, false) == WeatherEffects::Full);
    CHECK(gt3r::render::weather_effects_level(WeatherEffects::Automatic, true) == WeatherEffects::Reduced);
    gt3r::IniDocument ini;
    Video v;
    v.weather_effects = WeatherEffects::Off;
    v.save(ini);
    CHECK(ini.get("video", "weather_effects") == std::optional<std::string>("off"));
    CHECK(Video::load(gt3r::IniDocument::parse(ini.serialize())).weather_effects == WeatherEffects::Off);
    CHECK(describe(v).find("weather_effects off") != std::string::npos);
    Video{}.save(ini);
    CHECK(ini.get("video", "weather_effects") == std::optional<std::string>("auto"));
}

// Stretch images to 16:9: Automatic unless the config says on or off.
TEST(settings_stretch_images_to_16_9) {
    CHECK(Video{}.stretch_16_9 == Stretch::Automatic);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nstretch_images_to_16_9 = on\n")).stretch_16_9 == Stretch::On);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nstretch_images_to_16_9 = off\n")).stretch_16_9 == Stretch::Off);
}

// A mod's pictures squeezed for a 16:9 TV: 4/3 wider in shape than the disc's textures their names give. Twenty or more and a
// tenth of those sized turn Stretch images to 16:9's automatic on; pictures only made larger do not.
TEST(settings_mod_squeezed_for_16_9) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-test-squeezed";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto pictures = [&](const char* tag, u32 w, u32 h, int n) {
        std::vector<std::pair<std::string, std::string>> out;
        for (int i = 0; i < n; ++i) {
            const std::string path = (dir / (std::string(tag) + std::to_string(i) + ".png")).string();
            CHECK(gt3r::write_host_file(path, gt3r::encode_png(w, h, std::vector<u32>(size_t(w) * h, 0xFF808080u))));
            out.push_back({"00000000000000" + std::to_string(10 + i) + "-r64x32-00001594", path});
        }
        return out;
    };
    const auto squeezed = pictures("s", 256, 96, 20), larger = pictures("l", 256, 128, 30);
    CHECK(settings::squeezed_for_16_9(squeezed));
    CHECK(!settings::squeezed_for_16_9(larger));
    CHECK(!settings::squeezed_for_16_9({squeezed.begin(), squeezed.begin() + 19})); // (too few)
    auto mixed = larger;
    for (int k = 0; k < 6; ++k) mixed.insert(mixed.end(), larger.begin(), larger.end());
    mixed.insert(mixed.end(), squeezed.begin(), squeezed.end());
    CHECK(!settings::squeezed_for_16_9(mixed)); // (20 of 230: under a tenth)
    // A large pack is judged from 400 of its pictures spread over the list.
    std::vector<std::pair<std::string, std::string>> big, big_mixed;
    for (int k = 0; k < 60; ++k) big.insert(big.end(), squeezed.begin(), squeezed.end());
    CHECK(settings::squeezed_for_16_9(big)); // (1200)
    for (int k = 0; k < 40; ++k) big_mixed.insert(big_mixed.end(), larger.begin(), larger.end());
    big_mixed.insert(big_mixed.end(), squeezed.begin(), squeezed.end());
    CHECK(!settings::squeezed_for_16_9(big_mixed)); // (20 of 1220)
    // A registered pack's answer is kept in its mod's folder with its list: the pictures are read again only for another list.
    gt3r::ModInfo mod;
    mod.root = (dir / "mod").string();
    std::filesystem::create_directories(dir / "mod");
    mod.pcsx2_folder = (dir / "pack").string();
    mod.pcsx2_pictures = squeezed;
    CHECK(settings::mod_squeezed_for_16_9(mod));
    CHECK(gt3r::host_path_exists(mod.root + "/" + settings::kSqueezedFile));
    for (const auto& [name, path] : squeezed) std::filesystem::remove(path);
    CHECK(settings::mod_squeezed_for_16_9(mod)); // (kept)
    mod.pcsx2_pictures = larger;
    CHECK(!settings::mod_squeezed_for_16_9(mod));
    std::filesystem::remove_all(dir);

    // Widening, a squeezed picture is drawn 4/3 wider about its middle (a text line's glyphs about the line's anchor); one a
    // third of the page wide or more, and every picture not squeezed, as it is.
    gt3r::Tex1::Image img;
    img.width = 256, img.height = 96, img.original_width = 64, img.original_height = 32;
    CHECK(std::fabs(shape::squeeze_of(img) - 4.0f / 3.0f) < 1e-6f);
    img.height = 128;
    CHECK_EQ(shape::squeeze_of(img), 1.0f);
    const float k = 4.0f / 3.0f;
    CHECK_EQ(shape::factor(nullptr, 40), 1.0f); // (not squeezed)
    CHECK_EQ(shape::factor_of(k, 40), k);
    CHECK_EQ(shape::factor_of(k, 200), 1.0f); // (a third of the page or more)
    CHECK_EQ(shape::factor_of(1.0f, 40), 1.0f);
    // An icon drawn into a high-DPI offscreen target (width >= kPageWidth/3 in target pixels) still widens when its
    // un-animated page width is small, and a wide panel shrunk during a transition stays un-widened.
    CHECK_EQ(shape::factor_for(k, 202.5f, 67.5f), k);
    CHECK_EQ(shape::factor_for(k, 100.0f, 207.75f), 1.0f);
    // Two pictures with identical pixels/size but different original disc aspect ratios must not share a texture cache entry.
    gt3r::Tex1::Image img_a, img_b;
    img_a.width = img_b.width = 256, img_a.height = img_b.height = 96;
    img_a.rgba.assign(256 * 96, 0xFF808080u), img_b.rgba = img_a.rgba;
    img_a.original_width = 64, img_a.original_height = 32;
    img_b.original_width = 128, img_b.original_height = 48;
    CHECK(image_key(img_a) != image_key(img_b));
    SDL_FRect r{100, 0, 30, 10};
    shape::widen(shape::factor_of(k, r.w), r);
    CHECK(std::fabs(r.x - 95) < 1e-4f && std::fabs(r.w - 40) < 1e-4f);
    {
        const shape::Anchor line(100);
        CHECK_EQ(shape::factor_of(k, 200), k); // (a text line widens whole)
        SDL_FRect g{130, 0, 15, 10};
        shape::widen(shape::factor_of(k, g.w), g);
        CHECK(std::fabs(g.x - 140) < 1e-4f && std::fabs(g.w - 20) < 1e-4f);
    }
}

// A pack's icon drawn narrow off its middle (the credits icon: its right edge kept beside the digits), drawn wider, lies on the
// disc's; art already in the disc's place, and art of another shape, stay.
TEST(settings_pack_icon_place) {
    const auto picture = [](u32 w, u32 h, u32 x0, u32 y0, u32 x1, u32 y1) {
        gt3r::Tex1::Image img;
        img.width = w, img.height = h, img.original_width = img.original_height = 22;
        img.rgba.assign(size_t(w) * h, 0); // (clear around the art)
        for (u32 y = y0; y < y1; ++y)
            for (u32 x = x0; x < x1; ++x) img.rgba[size_t(y) * w + x] = 0xFF00C0F0u;
        return img;
    };
    const float f = 4.0f / 3.0f;
    const gt3r::Tex1::Image disc = picture(22, 22, 0, 0, 20, 20), pack = picture(176, 132, 56, 12, 176, 132);
    CHECK_EQ(shape::squeeze_of(pack), f);
    const auto place = menu::PicturePlace::of(pack, disc);
    CHECK(place.has_value());
    const auto move = place->move(f);
    SDL_FRect r{100 + move * 22, 50, 22, 22};
    shape::widen(f, r);
    CHECK(std::fabs(r.x + r.w * (56 + 176) / 352.0f - 110) < 1e-3f); // (the art's middle on the disc's)
    const auto same = menu::PicturePlace::of(picture(176, 132, 44, 36, 132, 96), picture(22, 22, 4, 6, 18, 16))->move(f);
    CHECK_EQ(same, 0.0f);
    // Only narrow art is drawn wider: a plate that fills its box as the disc's does is not (the short event ticket, 46 x 96).
    CHECK(place->narrow);
    CHECK(!menu::PicturePlace::of(picture(176, 132, 0, 0, 160, 132), disc)->narrow);
    CHECK(!menu::PicturePlace::of(picture(176, 132, 0, 0, 176, 132), picture(22, 22, 0, 0, 22, 22))->narrow);
    // Narrow art in a picture with something faint across all of it (Arcade's Time Trial) is still told from a plate.
    const auto faint = [&](gt3r::Tex1::Image img) {
        for (u32& c : img.rgba)
            if (!c) c = 0x30FFFFFFu;
        return img;
    };
    const auto mixed = menu::PicturePlace::of(faint(picture(176, 132, 52, 0, 124, 132)), faint(picture(22, 22, 5, 0, 17, 22)));
    CHECK(mixed->pack.spread > mixed->disc.spread * 0.875f && mixed->narrow);
    const auto other = menu::PicturePlace::of(picture(176, 132, 150, 12, 176, 132), disc)->move(f);
    CHECK_EQ(other, 0.0f);
    CHECK(!menu::PicturePlace::of(gt3r::Tex1::Image{}, disc));
}

TEST(settings_video_round_trip) {
    // Nothing written: the defaults, and saving them writes nothing.
    gt3r::IniDocument ini;
    Video v = Video::load(ini);
    CHECK(v == Video{});
    CHECK(!v.msaa); // (automatic)
    CHECK(!v.car_detail);
    // The game's own draw distance unless the player asks for more.
    CHECK(v.draw_distance == DrawDistance::Original);
    v.save(ini);
    CHECK(ini.serialize().find("video") == std::string::npos);
    // Every field changed comes back, and only the changed ones are written.
    v.fullscreen = true, v.vsync = false, v.frame_rate_target = gt3r::render::FrameRateTarget::Fps60, v.show_fps = true, v.dynamic_resolution = true, v.sharp_menu_models = false, v.texture_packs = false, v.texture_compression = true, v.quick_loading = false;
    v.showroom_wheels = !v.showroom_wheels, v.stretch_16_9 = Stretch::Off;
    v.car_detail = CarDetail::High;
    v.generate_mod_lods = true;
    v.draw_distance = DrawDistance::Unlimited;
    v.msaa = 8, v.anisotropy = 16, v.render_scale = 1.25f, v.gamma = 1.15f, v.aspect = gt3r::platform::Aspect::Classic, v.gpu = Gpu::Gles;
    v.split_side_by_side = true;
    v.thermal = false;
    v.smoke_picture = SmokePicture::Smaller;
    v.car_reflections = CarReflections::PerTriangle;
    v.scenery_sort = ScenerySort::Off;
    v.menu_car_stage = MenuCarStage::Full;
    v.save(ini);
    CHECK(Video::load(ini) == v);
    CHECK(Video::load(gt3r::IniDocument::parse(ini.serialize())) == v);
    // The log's words for it: config.ini's.
    CHECK_EQ(describe(v), std::string("fullscreen on, vsync off, frame_rate_target 60, thermal off, msaa 8, anisotropy 16, texture_compression on, render_scale 1.25, smoke_picture smaller, car_reflection_method triangle, scenery_sort off, menu_car_stage full, weather_effects auto, dynamic_resolution on, "
                                      "menu_models console, texture_packs off, car_detail high, generate_mod_lods on, draw_distance unlimited, showroom_wheels " + std::string(v.showroom_wheels ? "on" : "off") +
                                      ", aspect 4:3, stretch_images_to_16_9 off, split_screen side_by_side, gamma 1.15, gpu gles"));
    // Back to the defaults: the same again (gamma's line goes).
    Video{}.save(ini);
    CHECK(Video::load(ini) == Video{});
    CHECK(!ini.get("video", "gamma"));
    // Automatic and the same value chosen by hand are told apart, both ways: the performance benchmark's counts for the first alone.
    {
        gt3r::IniDocument c;
        Video d;
        d.msaa = 4, d.car_detail = CarDetail::Original;
        d.save(c);
        CHECK(c.get("video", "msaa").value_or("") == "4" && c.get("video", "car_detail").value_or("") == "original");
        CHECK(Video::load(c) == d);
        Video{}.save(c);
        CHECK(c.get("video", "msaa").value_or("") == "auto" && c.get("video", "car_detail").value_or("") == "auto");
        CHECK(Video::load(c) == Video{});
    }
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
    // The two-player split: top and bottom unless side_by_side is written.
    CHECK(!Video{}.split_side_by_side);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nsplit_screen = side_by_side\n")).split_side_by_side);
    CHECK(!Video::load(gt3r::IniDocument::parse("[video]\nsplit_screen = wide\n")).split_side_by_side);
    CHECK(odd.gpu == Gpu::Off);
    // The thermal governor: on (auto) unless off is written.
    CHECK(Video{}.thermal && odd.thermal);
    CHECK(!Video::load(gt3r::IniDocument::parse("[video]\nthermal = off\n")).thermal);
    CHECK(Video::load(gt3r::IniDocument::parse("[video]\nthermal = auto\n")).thermal);
    {
        gt3r::IniDocument c;
        Video v;
        v.frame_rate_target = gt3r::render::FrameRateTarget::Fps60;
        v.save(c);
        CHECK(!c.get("video", "thermal"));
        v.thermal = false;
        v.save(c);
        CHECK(!Video::load(c).thermal && Video::load(c).frame_rate_target == gt3r::render::FrameRateTarget::Fps60);
        v.thermal = true;
        v.save(c);
        CHECK(Video::load(c).thermal && Video::load(c).frame_rate_target == gt3r::render::FrameRateTarget::Fps60);
    }
    CHECK(std::fabs(odd.gamma - 2.0f) < 1e-6f);
}

TEST(settings_frame_rate_target) {
    using enum gt3r::render::FrameRateTarget;
    gt3r::IniDocument c;
    CHECK(Video::load(c).frame_rate_target == Unlimited);
    c.set("video", "limit_60fps", "yes");
    CHECK(Video::load(c).frame_rate_target == Fps60);
    for (const auto target : {Fps30, Fps60, Fps90, Fps120, Unlimited}) {
        Video v = Video::load(c);
        v.frame_rate_target = target;
        v.save(c);
        CHECK(!c.get("video", "limit_60fps"));
        CHECK(Video::load(gt3r::IniDocument::parse(c.serialize())).frame_rate_target == target);
    }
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
    // Its pixels beside a size: 300% of a 3840x2160 window is 11520x6480; Automatic and an unknown window: the name alone.
    CHECK_EQ(resolution_name({3.0f, "300%"}, 3840, 2160), std::string("300% (11520x6480)"));
    CHECK_EQ(resolution_name({0.75f, "75%"}, 2400, 1080), std::string("75% (1800x810)"));
    CHECK_EQ(resolution_name({std::nullopt, "Automatic (100%)"}, 3840, 2160), std::string("Automatic (100%)"));
    CHECK_EQ(resolution_name({1.0f, "100%"}, 0, 0), std::string("100%"));
    // The race picture the percent applies to: the window's with fill, letterboxed with 16:9 or 4:3.
    using gt3r::platform::Aspect;
    CHECK(race_picture_pixels(Aspect::Fill, 2400, 1080) == std::make_pair(2400, 1080));
    CHECK(race_picture_pixels(Aspect::Wide, 2400, 1080) == std::make_pair(1920, 1080));
    CHECK(race_picture_pixels(Aspect::Classic, 3840, 2160) == std::make_pair(2880, 2160));
    CHECK(race_picture_pixels(Aspect::Fill, 0, 0) == std::make_pair(0, 0));
    const auto [wide_w, wide_h] = race_picture_pixels(Aspect::Wide, 2400, 1080);
    CHECK_EQ(resolution_name({0.75f, "75%"}, wide_w, wide_h), std::string("75% (1440x810)"));
    const auto [classic_w, classic_h] = race_picture_pixels(Aspect::Classic, 3840, 2160);
    CHECK_EQ(resolution_name({3.0f, "300%"}, classic_w, classic_h), std::string("300% (8640x6480)"));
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
    // The opening card's logo keeps its bottom right on the picture, even when touch pedals move the meters.
    const DisplayRect logo = place_rect(kCourseLogo, 128, 64, false);
    CHECK_EQ(logo.x + logo.w, 604.0f);
    CHECK_EQ(logo.y + logo.h, 441.0f);
    CHECK_EQ(place_rect(kCourseLogo, 128, 64, true).x, logo.x + 96);
    set_wide_push(anchor_push(wide));
    CHECK(std::fabs(place_x(right, true) - (600 + anchor_push(wide))) < 1e-3f);
    CHECK_EQ(place_x(right, false), 600.0f);
    take_lower_box(true);
    set_touch_shift(180, 0);
    const DisplayRect phone = place_rect(kCourseLogo, 128, 64, true);
    CHECK(std::fabs(phone.x - logo.x - anchor_push(wide)) < 1e-3f);
    CHECK_EQ(phone.y, logo.y);
    CHECK_EQ(take_lower_box(true).w, 0.0f);
    right.y = 420;
    CHECK(std::fabs(place_x(right, true) - (600 + anchor_push(wide) - 180)) < 1e-3f);
    take_lower_box(true);
    set_touch_shift(0, 0);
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
