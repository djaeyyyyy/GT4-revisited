// gt4tool car-lamps <disc> <car label>: the car's lamps as a mod car's [lamps] section (the engine's race/car_lamp_list.h,
// docs/PLAYING.md "Mod cars"), every field written, in the frame of a glTF body standing where the car does.

#include "gt4r/disc/disc.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/race/car_lamps.h"
#include "gt4r/race/car_spec.h"

#include <cstdio>
#include <string>
#include <vector>

namespace gt4r::tool {

int cmd_carlamps(Disc& disc, const std::vector<std::string>& args) {
    gt3r::Volume* vol = &disc.volume();
    db::SpecDb sdb(
        [vol](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        },
        [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    std::string model;
    for (const db::CarEntry& c : sdb.cars())
        if (c.label == args[0]) model = c.model;
    const gt3r::Volume::Entry* e = model.empty() ? nullptr : vol->find("car/lod/" + model);
    if (!e) return std::fprintf(stderr, "%s: no such car, or no car/lod/%s\n", args[0].c_str(), model.c_str()), 1;
    const Bytes file = vol->read(*e);
    if (!car::CarFile::is_car(file)) return std::fprintf(stderr, "car/lod/%s: not a CAR4 file\n", model.c_str()), 1;
    // (the body frame's height: the drop own_body moves a glTF body down by, without lower_mm)
    const race::CarSpec spec = race::read_car_spec(sdb, args[0]);
    const float ground = 0.5f * (spec.ride_height[0] + spec.ride_height[1]);
    std::printf("; %s (car/lod/%s): its lamps for a glTF body standing where it does\n%s", args[0].c_str(), model.c_str(),
                gt3r::race::format_lamps(race::read_car_lamps(file, car::CarFile::parse(file).info), ground).c_str());
    return 0;
}

} // namespace gt4r::tool
