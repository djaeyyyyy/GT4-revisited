#pragma once

// The display's settings ([video] in config.ini): what is read at the start and what the Settings page changes. Pure (no window):
// the app applies them (app/app.cpp).
//
//   [video]
//   fullscreen = off         ; on | off (F11 changes it too)
//   aspect = fill            ; fill | 16:9 | 4:3 (a config without it, or with another word: fill)
//   stretch_images_to_16_9 = auto ; auto (on while an enabled mod has pictures squeezed for it) | on | off: a mod's pictures
//                            ; drawn narrow for a TV that stretches the console's picture to 16:9, each drawn 4/3 wider
//   split_screen = stacked   ; stacked | side_by_side: a two-player race's halves (side by side needs a picture of 16:9 or wider)
//   vsync = on               ; on | off
//   frame_rate_target = unlimited ; 30, 60, 90, 120 or unlimited
//   thermal = auto           ; auto | off: phones and tablets, the frame rate stepped down as the device warms and back up as
//                            ; it cools (Android's thermal headroom; app/app_thermal.cpp), never over what the line above gives
//   show_fps = off           ; on: the frames drawn a second in the top left corner
//   fps_resolution = off     ; on: with show_fps, the 3D resolution now beside them (Developer tools)
//   msaa = auto              ; auto (the performance benchmark's, else 4; phones and tablets: 2) | 1 | 2 | 4 | 8
//   anisotropy = 4           ; 1 | 2 | 4 | 8 | 16
//   texture_compression = off ; on: GPU block-compress large (>= 512x512) static model textures (BC7 / ASTC 4x4 / BC3)
//   render_scale = auto      ; auto | 0.5 .. 4.0, the 3D views' size beside the screen's
//   dynamic_resolution = off ; on: lowered to keep the frame rate (phones and tablets: on)
//   smoke_picture = auto     ; auto (phones and tablets: smaller) | full | smaller (Tire smoke quality): the tire smoke on the
//                            ; courses whose data divides its picture (course::smoke_picture_division), at the view's size or a
//                            ; quarter of its width and height
//   menu_car_stage = auto    ; auto (phones and tablets: smaller) | full | smaller (Menu car reflections): the car pages' floor
//                            ; reflection, stage shadow and Arcade backdrop at the page's size with MSAA, or at most 640x480, one sample
//   car_reflection_method = auto ; auto (phones and tablets: triangle) | pixel | triangle: the cars' reflections weighted by
//                            ; the frame alpha per pixel (a stencil) or per triangle (render/car_reflections.h)
//   scenery_sort = auto      ; auto (phones and tablets: on) | on | off (Scenery draw order): the color pass draws runs of solid
//                            ; scenery grouped (surfaces without cutouts first, then by model, pipeline and texture) or in the
//                            ; model's order (render/video_settings.h)
//   weather_effects = auto   ; auto (phones and tablets: reduced) | full | reduced | off (Weather effects): a mod course's
//                            ; rain, lightning and storm light (the shared engine's race/weather.h); from the next race
//   gamma = 1.00             ; 0.50 .. 2.00, above 1 lighter
//   menu_models = screen     ; screen (the 3D resolution, render_scale) | console (640x448): the cars and prizes in the menus
//   gpu = auto               ; auto | gles | gles_driver | off (the 2D pages only); taken at the start
//   loading_page = quick     ; quick | original: the pages between menu projects and before a race
//   texture_packs = on       ; off: the game's own textures
//   car_detail = auto        ; auto (the performance benchmark's, else original) | original: the game's | high: more than that while the frame rate holds | full: every car's nearest model
//   generate_mod_lods = off  ; on: auto-generate LOD 1/2 for single-LOD high-poly .glb mod cars when car_detail is original or high
//   draw_distance = original ; original: the game's visibility lists and far plane | unlimited: full course scenery (proxies filtered)
//   showroom_wheels = on     ; on: cars up close in races get the car menus' rims and tires (phones and tablets: off)

#include "platform/aspect.h"
#include "render/car_reflections.h"
#include "render/detail_budget.h"
#include "render/video_settings.h"
#include "platform/render_scale.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gt3r {
class IniDocument;
}

namespace gt4r::settings {

enum class Gpu { Automatic, Gles, GlesDriver, Off };
// Stretch images to 16:9: Automatic while an enabled mod has pictures squeezed for a 16:9 TV (squeezed_for_16_9).
enum class Stretch { Automatic, On, Off };
// The race cars' models: the game's choice by their size on screen, more than that while the frame rate holds, or every car's
// nearest model in every view (the shared engine's render::CarDetail, render/detail_budget.h).
using CarDetail = gt3r::render::CarDetail;
// The tire smoke's picture on the courses whose data divides it (Env0 +0x914 / +0x91C over 1, course::smoke_picture_division), shown
// as Tire smoke quality: drawn straight into the view (Full), or off screen at a quarter of the view's width and height (Smaller,
// shown as Reduced: less work for the GPU where the smoke covers the picture). Automatic: Smaller on phones and tablets, Full
// elsewhere (smaller_smoke).
enum class SmokePicture { Automatic, Full, Smaller };
bool smaller_smoke(SmokePicture s, bool mobile);
// The car pages' stage pictures (the floor's reflection of the car, the stage's shadow, the Arcade stage's backdrop before its
// soft focus), shown as Menu car reflections: at the page's size with MSAA, the shadow drawn with the car (Full, shown as
// Enhanced), or each at most 640 x 480, one sample, the shadow in a picture of its own (Smaller, shown as Original: the console's
// frame is 640 x 448 without anti-aliasing; less work for the GPU). Automatic: Smaller on phones and tablets, Full elsewhere
// (smaller_menu_car_stage).
enum class MenuCarStage { Automatic, Full, Smaller };
bool smaller_menu_car_stage(MenuCarStage s, bool mobile);

// The cars' reflections weighted by the frame alpha per pixel or per triangle (the shared engine's render::CarReflections,
// render/car_reflections.h). Automatic: per pixel on computers, per triangle on phones and tablets; without a stencil
// (OpenGL ES) per triangle.
using CarReflections = gt3r::render::CarReflections;
// The solid scenery drawn grouped or in the model's order (the shared engine's render::ScenerySort, GpuContext::scenery_sort).
// Automatic: grouped on phones and tablets.
using ScenerySort = gt3r::render::ScenerySort;
// A mod course's weather drawn and played: all of it, fewer raindrops, or none (no rain, flashes, thunder or darkening).
// Automatic: Full on computers, Reduced on phones and tablets (the shared engine's render::WeatherEffects, weather_effects_level).
using WeatherEffects = gt3r::render::WeatherEffects;
// Course draw distance in races: Original follows the disc's Vls0 visibility lists and far plane;
// Unlimited draws all active-course static scenery nodes (with mutually exclusive LOD proxies
// suppressed) and raises the far plane and gadget cull distance.
enum class DrawDistance { Original, Unlimited };

struct Video {
    bool fullscreen = false, vsync = true, show_fps = false;
    gt3r::render::FrameRateTarget frame_rate_target = gt3r::render::FrameRateTarget::Unlimited;
    bool fps_resolution = false; // the frame rate counter shows the 3D resolution too (Developer tools)
    bool thermal = true; // [video] thermal = auto (phones and tablets: the thermal governor) | off
    bool dynamic_resolution = gt3r::platform::is_mobile(), sharp_menu_models = true, texture_packs = true, texture_compression = false;
    // Stretch images to 16:9: a mod's pictures drawn narrow for a TV that stretches the console's picture to 16:9 (4/3 wider in shape
    // than the disc's) drawn 4/3 wider about their middles, in their shape (app/picture_shape.h); the pages and everything else as they are.
    Stretch stretch_16_9 = Stretch::Automatic;
    bool quick_loading = true; // the loading pages: quick (a short dip to black) or the original's
    // Race cars' nearest wheels and tires are their showroom models' (race::CarVisual::Options::showroom_car), read as a race
    // loads; off: the race models' (a picture on a disc for the rim).
    bool showroom_wheels = !gt3r::platform::is_mobile();
    std::optional<CarDetail> car_detail; // none: automatic (App::car_detail; taken at each picture)
    bool generate_mod_lods = false; // (auto-generate LOD 1/2 for single-LOD high-poly .glb mod cars; taken as a race loads)
    DrawDistance draw_distance = DrawDistance::Original; // (taken at each picture)
    std::optional<int> msaa; // none: automatic (App::msaa)
    int anisotropy = 4;
    std::optional<float> render_scale; // none: automatic
    SmokePicture smoke_picture = SmokePicture::Automatic; // (taken at each picture)
    // (taken as cars load; the GPU context's stencil at the start: App::per_pixel_reflections)
    CarReflections car_reflections = CarReflections::Automatic;
    ScenerySort scenery_sort = ScenerySort::Automatic; // (taken at the next frame)
    MenuCarStage menu_car_stage = MenuCarStage::Automatic; // (taken at each picture)
    WeatherEffects weather_effects = WeatherEffects::Automatic; // (taken as a race loads)
    float gamma = 1.0f;
    gt3r::platform::Aspect aspect = gt3r::platform::Aspect::Fill; // (16:9 and 4:3 are the player's choices)
    // A two-player race's halves: one above the other, or side by side (a picture narrower than 16:9: above each other all the same).
    bool split_side_by_side = false;
    Gpu gpu = Gpu::Automatic;

    bool operator==(const Video&) const = default;
    static Video load(const gt3r::IniDocument& config);
    // Writes what differs from what the document holds (the rest stays as it is, also where it is not written).
    void save(gt3r::IniDocument& config) const;
};

// The settings as config.ini's [video] words, for the log: "fullscreen off, vsync on, msaa 4, ... gpu auto" (show_fps and
// loading_page left out: they do not change the 3D picture or its cost).
std::string describe(const Video& v);

// The game's picture in a window of pw x ph pixels: its width in UI units (360 tall, even). 640 at 16:9 and 480 at 4:3, letterboxed;
// with fill the window's shape up to 4:1. `view`: a race's or replay's picture, which fill takes down to 1:1 (the 3D view and the
// display fill a screen squarer than 4:3); else (the menus' pages) never narrower than 4:3, with bars above and below.
int picture_width(gt3r::platform::Aspect a, int pw, int ph, bool view);
constexpr int kNarrowestView = 360; // 1:1

// The 3D resolution's choices on a screen: 50% to what it allows (`limit`, platform::supersample_limit), the automatic one at its
// own place among them. `auto_top`: how far up dynamic resolution may take the automatic one.
struct Resolution {
    std::optional<float> scale; // none: automatic
    std::string name;           // "75%", "Automatic (100%)"
};
std::vector<Resolution> resolutions(float auto_scale, float auto_top, float limit);
// A race's picture in pixels on a window of pw x ph: picture_width's (view) x 360 units, as large as the window holds. A split
// screen's views share it.
std::pair<int, int> race_picture_pixels(gt3r::platform::Aspect a, int pw, int ph);
// A size's name with the 3D picture's pixels for a race picture of width x height (race_picture_pixels; "300% (11520x6480)"):
// a percent alone does not say how large the picture gets (300% of a 4K picture is nine times its pixels). Automatic, or an
// unknown picture: the name.
std::string resolution_name(const Resolution& r, int width, int height);
// The choice nearest a configured scale.
size_t resolution_index(const std::vector<Resolution>& list, std::optional<float> scale);

std::string percent(float v);

} // namespace gt4r::settings
