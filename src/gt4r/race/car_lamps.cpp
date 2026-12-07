#include "gt4r/race/car_lamps.h"

#include <algorithm>
#include <cstring>

namespace gt4r::race {

gt3r::race::LampDefs read_car_lamps(gt3r::ByteSpan file, size_t info) {
    gt3r::race::LampDefs out;
    if (!info || info + 0x30 > file.size()) return out;
    auto f = [&](size_t o) {
        float v;
        std::memcpy(&v, file.data() + o, 4);
        return v;
    };
    // 0x70 bytes each: a matrix whose rows are the lamp's axes and place (the third axis points into the
    // car, against the light), its sizes against the course's lamp, the point tested for being in sight,
    // its color, power and flags.
    for (size_t l = 0; l < 3; ++l) {
        const gt3r::u32 n = gt3r::rd32(file, info + 0x18 + 8 * l), at = gt3r::rd32(file, info + 0x1C + 8 * l);
        for (gt3r::u32 i = 0; i < n && i < 32 && at + 0x70 * size_t(i) + 0x70 <= file.size(); ++i) {
            const size_t o = at + 0x70 * size_t(i);
            gt3r::race::LampDef d;
            gt3r::race::CarLampRecord& r = d.rec;
            r.xaxis = {f(o), f(o + 4), f(o + 8)};
            r.view_axis = {f(o + 0x20), f(o + 0x24), f(o + 0x28)};
            r.pos = {f(o + 0x30), f(o + 0x34), f(o + 0x38)};
            r.a = f(o + 0x40), r.b = f(o + 0x44);
            r.test = {f(o + 0x48), f(o + 0x4C), f(o + 0x50)};
            // The lamp's own color (+0x54: white ahead, red behind), which the course's lamp color and the list's strength
            // multiply (0x3B8A7C); the power of its directional factor (+0x60, by the course's factor: set_lamp_type_factor).
            r.rgb = {f(o + 0x54), f(o + 0x58), f(o + 0x5C)};
            r.exponent = int(std::min(gt3r::rd32(file, o + 0x60), 1u << 20));
            r.fade = (gt3r::rd16(file, o + 0x64) & 1) != 0;
            d.spoiler = (gt3r::rd16(file, o + 0x64) & 2) != 0; // a lamp of the stock spoiler, which a wing replaces
            // A lamp that flashes (+0x66: its pattern 1 or 2, +0x68: its phase in seconds; the lit list's, RaceCarModel::vf36).
            d.flash = int(gt3r::rd16(file, o + 0x66)), d.flash_phase = f(o + 0x68);
            out[l].push_back(d);
        }
    }
    return out;
}

} // namespace gt4r::race
