#include "gt4r/app/race_parts.h"

#include "gt4r/app/app.h"
#include "gt4r/app/race_world.h"
#include "gt4r/settings/wheel_choice.h"

namespace gt4r {

RaceParts::Source RaceParts::Source::of(App& app, const WorldSetup& setup) {
    Source s;
    Look& l = s.look;
    l.course = setup.course, l.section = setup.section;
    for (const WorldEntry& e : setup.entries) {
        Car& c = l.cars.emplace_back(Car{e.label, e.paint, e.wing, e.wheel});
        if (e.equipment) c.wing_part = e.equipment->part(0x100), c.wheel_part = e.equipment->part(0xF0);
    }
    l.drivers = setup.drivers, l.split_screen = setup.split_screen;
    l.mods = app.mods_generation();
    l.format = app.gpu()->compressed_format();
    l.ray_tracing = app.gpu()->ray_tracing();
    l.per_pixel_reflections = app.per_pixel_reflections();
    l.mod_lods = app.video().generate_mod_lods && app.car_detail() != settings::CarDetail::Full;
    l.showroom_wheels = app.video().showroom_wheels || setup.showroom_wheels;
    if (l.showroom_wheels) l.own_rims = settings::load_wheel_choice(app.save_dir());
    s.pictures = gt3r::texture_pack::current_pack();
    return s;
}

bool RaceParts::Source::operator==(const Source& other) const {
    // (the packs by their owner: a new one can have the address of one already let go)
    return look == other.look && !pictures.owner_before(other.pictures) && !other.pictures.owner_before(pictures);
}

} // namespace gt4r
