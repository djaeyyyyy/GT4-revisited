#pragma once

// A car file (car/lod/<model>, car/menu/<model>): "CAR4", a header of offsets to the car's
// parts; docs/formats/model.md "Cars".

#include "gt4r/base/types.h"
#include "gt4r/formats/model/mdls.h"

#include <string>
#include <vector>

namespace gt4r::car {

struct CarFile {
    u32 info = 0;        // +0x10: lamps, camera mounts, the driver's place
    u32 collision = 0;   // +0x14
    u32 body = 0;        // +0x18: MDLS
    u32 body_paint = 0;  // +0x1C: Pat0 (0: in the file next to this one, <model>.pat)
    u32 wheel = 0;       // +0x20: MDLS, four models (front left, front right, rear left, rear right)
    u32 wheel_paint = 0; // +0x24
    u32 wing = 0;        // +0x28: MDLS
    u32 tire[2] = {};    // +0x2C, +0x30: MDLS, front and rear
    u32 driver = 0;      // +0x34

    static bool is_car(ByteSpan d) { return d.size() >= 0x40 && gt3r::has_magic(d, "CAR4"); }
    // Throws FormatError.
    static CarFile parse(ByteSpan file);
    ByteSpan body_table(ByteSpan file, ByteSpan beside) const {
        return body_paint && body_paint < file.size() ? file.subspan(body_paint) : beside;
    }
    // Apply a resolved (possibly recolored) body table and the car's own wheel table.
    Bytes painted(ByteSpan file, ByteSpan body_table, u32 paint) const;
};

// A suspension link (info +0x48: count, offset; 0x38 bytes each): a part of the body drawn in
// a frame built each frame from three points (docs/formats/model.md "Suspension link").
struct SuspensionLink {
    struct Point {
        float pos[3] = {};
        s16 kind = 0;  // 0 a point of the body, 1 of wheel `index`'s frame, 2 of link `index`'s frame
        s16 index = 0;
    };
    Point points[3]; // the origin, a point along x, a point fixing the roll
};
constexpr size_t kMaxSuspensionLinks = 16; // the game builds at most 16 (callbacks 20-35)
// The car's links, at most kMaxSuspensionLinks (none for a file without them).
std::vector<SuspensionLink> suspension_links(ByteSpan file, const CarFile& c);

// The height the top of each axle's tire may reach in the model's frame (info +0x58 front, +0x5C
// rear, metres; docs/formats/model.md "Car info"): 0 for no limit, and for a file without them.
struct TireTops {
    float top[2] = {};
};
TireTops tire_tops(ByteSpan file, const CarFile& c);

// "Pat0": a car's paints as patches of its model set. Header: +0x10 s16 paints, +0x12 s16
// patches per paint; +0x20 u32 offsets[paints x patches], each -> u32 target (from the model
// set's start), u32 bytes, the bytes. A paint is put on by copying its patches over the set.
u32 paint_count(ByteSpan pat);
// The whole car file with a paint put on, as the game does it in the file it loaded (0x2F35B0 in SCUS-97436): the body's
// patches (`pat`, or the file's own table), then the wheels' own table's at the same paint. A patch is not held to its model
// set: past the body's end it lands in the part after it. A table without that many paints changes nothing (0x2F9978): its
// part stays as stored (a paint the wheels' table lacks; the RX-8 `mazd0036`'s ninth).
Bytes painted_file(ByteSpan file, ByteSpan pat, u32 paint);

// Where a car's wheels go, from the database (specdb.h car_wheels()). Index 0 front, 1 rear.
struct Wheels {
    float wheelbase = 0;      // m
    float outer_width[2] = {}; // m: across the tires' outer faces
    float tire_diameter[2] = {};
    float tire_width[2] = {};
    bool valid() const { return wheelbase > 0 && tire_diameter[0] > 0 && tire_width[0] > 0; }
};

struct Options {
    u32 paint = 0;
    bool wheels = true;
    bool textures = true;
    int lod = 0;
};
// The whole car as a still model: the painted body, and with `wheels` its four wheels and
// tires. `pat`: the paint file's bytes when the car file has none inside (empty: unpainted).
gt3r::scene::Model build_car(ByteSpan file, ByteSpan pat, const Wheels* wheels, const Options& opt = {}, const std::string& name = {});

} // namespace gt4r::car
