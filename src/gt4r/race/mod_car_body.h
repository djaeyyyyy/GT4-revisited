#pragma once

// How a mod car's body differs from its body car's model (formats/db/mod_cars.h): the borrowed model stretched to the car's
// dimensions ([car] fit_body), or a body of the mod's own (binary glTF, [model]) drawn in its place in that model, with the
// body car's wheels, lamps, shadows, driver and camera places (CarVisual::Options::mod_body).

#include "gt4r/base/types.h"
#include "gt4r/formats/db/mod_car_cameras.h"
#include "formats/model/car_model.h"
#include "formats/model/gltf.h"
#include "scene/model.h"

#include <array>
#include "race/car_lamp_list.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gt4r::db {
class SpecDb;
}

namespace gt4r::race {

struct ModCarBody {
    struct ExhaustSpec {
        std::array<float, 3> pos{0, 0, 0};  // glTF frame (m, origin on ground, front +z)
        std::array<float, 3> dir{0, 0, -1}; // glTF frame
    };
    struct WingSpec {
        std::array<float, 3> pos{0, 0, 0}; // glTF frame (m, origin on ground, front +z)
        float width = 1.4f;                // m
    };
    std::optional<gt3r::BodyFit> fit;             // the borrowed body (and its shadow, lamps, camera places) stretched
    std::optional<gt3r::BodyFit> donor_fit;       // donor-to-mod dimension fit for camera mounts, sparks, fallback exhaust/wing on own GLB
    std::shared_ptr<const Bytes> glb;             // a body of its own: the model's body at every level of detail
    std::string glb_path;
    std::optional<std::array<float, 3>> paint;    // its paint materials' color (0..1): the paint chosen of [paints]
    float lower = 0;                              // m: [model] lower_mm
    bool show_driver = true;
    std::optional<bool> driver_left;              // ModCarDef::driver_left: its driver's side, true left (unset: the body car's)
    std::string cockpit;                          // [model] cockpit: that car's model (its driver sits here), "" the body car's
    std::optional<std::array<float, 3>> driver_seat, steering_wheel; // where, in glTF frame
    std::optional<float> steering_wheel_radius, steering_wheel_tilt; // m; degrees from upright
    gt3r::race::ModLamps lamps; // [lamps]: the body of its own's lamp glows (race/car_lamp_list.h)
    std::vector<ExhaustSpec> exhausts;            // [model] exhaust: exhaust ends in glTF frame
    std::optional<WingSpec> wing;                 // [model] wing: fitted wing mount and width in glTF frame
    db::ModCarCameras cameras;                    // [model] camera_<name>: the body's own camera places in glTF frame
    std::vector<gt3r::GlbMaterialSettings> materials; // [material.<name>]: its materials' lighting and reflections
    // [model] tire / tire_blur and each axle's own (tire_front, tire_rear, tire_blur_front, tire_blur_rear): the host files of
    // the tires' pictures ("" for a key left out), read with tire_reader (db::ModCars::tire_picture) when the model is built.
    struct TirePaths {
        std::string still, turning;                   // tire, tire_blur
        std::array<std::string, 2> axle, axle_turning; // front [0] and rear [1]: tire_front / tire_rear, tire_blur_front / _rear
        bool any() const { return !still.empty() || !axle[0].empty() || !axle[1].empty(); }
    } tire_path;
    std::function<std::shared_ptr<const gt3r::scene::Texture>(const std::string&)> tire_reader;
    // An axle's pictures (0 front, 1 rear) in place of the body car's, still [0] and turning [1]. The still one: the axle's own
    // (tire_front, tire_rear), else `tire`'s; both null when neither is read (the body car's tires). The turning one: the axle's
    // own (tire_blur_front, tire_blur_rear), else on an axle wearing `tire`'s picture tire_blur, else the still one.
    // Decodes on first use (any thread); each picture once, whichever axles wear it.
    std::array<std::shared_ptr<const gt3r::scene::Texture>, 2> tire_pictures(int axle = 0) const;
    // Placement of the body car's parts, including the ones kept with a replacement GLB.
    const gt3r::BodyFit* point_fit() const { return fit ? &*fit : donor_fit ? &*donor_fit : nullptr; }
    void fit_shadows(std::array<gt3r::scene::Model, 3>& models) const;
    // What tells two bodies apart (the race keeps one model of each).
    std::string key() const;
};

// A mod car's default rim ([model] wheel_front, else wheel: the front's), unless a menu, entry or saved equipment fits another.
// Empty for a disc car or a mod with no default: the body car's own rims.
std::string mod_car_wheel(db::SpecDb& db, const std::string& label, const std::string& fitted = {});
// Each axle's rim: a fitted one (`fitted`: a menu's, entry's or saved equipment's) on all four wheels; else the mod car's
// own, the front's [model] wheel_front, the rear's wheel_rear, each else [model] wheel; "" the body car's rim on that axle.
struct AxleWheels {
    std::string front, rear;
    bool own_rear() const { return rear != front; } // the rear wheels wear a rim of their own (race/car_visual.h Options)
};
AxleWheels mod_car_wheels(db::SpecDb& db, const std::string& label, const std::string& fitted = {});

// A mod car's body for the menus' model (`menu`) or a race's at a time of day (0 day, 1 evening, 2 night), in paint `paint`
// (the menus' number); none for a disc car or a mod car drawn as its body car is. Reads the .glb.
std::optional<ModCarBody> mod_car_body(db::SpecDb& db, const std::string& label, bool menu, int time_of_day, int paint);

} // namespace gt4r::race
