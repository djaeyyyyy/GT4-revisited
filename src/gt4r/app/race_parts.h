#pragma once

// The parts of a race that take long to load and stay as they are while it runs: the course and the cars' models. The same race
// built again at once (Free Qualify's and the race after it, a resumed race's next run) takes them from the one it replaces,
// when it would load the very same ones; everything else of a race is made new.

#include "formats/texture_pack.h"
#include "gt4r/formats/db/car_parts.h"
#include "gt4r/race/car_visual.h"
#include "gt4r/race/course_scene.h"
#include "gt4r/race/pit_scene.h"
#include "render/gpu_context.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace gt4r {

class App;
struct WorldSetup;

struct RaceParts {
    // Everything the course and the cars are made from: what the race asks for and the app's own state.
    struct Source {
        struct Car {
            std::string label;
            u32 paint = 0;
            std::string wing, wheel;
            db::PartId wing_part = db::kNoPart, wheel_part = db::kNoPart; // the equipment's
            bool operator==(const Car&) const = default;
        };
        struct Look {
            std::string course;
            int section = -1;
            std::vector<Car> cars; // in entry order
            bool drivers = true, split_screen = false;
            u32 mods = 0; // App::mods_generation
            gt3r::render::BlockFormat format{};
            bool ray_tracing = false, per_pixel_reflections = false, mod_lods = false, showroom_wheels = false;
            std::vector<std::string> own_rims; // (settings::load_wheel_choice)
            bool operator==(const Look&) const = default;
        } look;
        std::weak_ptr<const gt3r::texture_pack::Pack> pictures;

        // For a race about to load (its ray tracing set on the GPU context already).
        static Source of(App& app, const WorldSetup& setup);
        bool operator==(const Source& other) const;
    } source;
    std::unique_ptr<race::CourseScene> course;
    std::map<std::string, std::unique_ptr<race::CarVisual>> cars; // by the world's key (after the course, whose road they are on)
    std::vector<race::PitScene::CarSizes> pit_sizes;              // by entry
};

} // namespace gt4r
