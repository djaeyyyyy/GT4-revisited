#pragma once

// A course's layout as the layer "layout" of its .glb (docs/formats/course.md "The layout"): the road's walls, start
// places, pit stops, the sections' places and the checkpoints (RNW4, slot 55), and the drivers' lines of its drivers'
// file (crs/<name>.ad), as objects a 3D program edits, in the shared engine's form (its formats/course/layout_glb.h). An
// object the file holds as it was exported gives its bytes back unchanged; one changed, added or removed is made again by
// the rules of docs/formats/course.md ("Layout rules"):
//
// - "wall <n>": a closed loop of lines through a wall's vertices, the road on the left of its direction; each point's
//   `_GT3R_WALL_POINT` (its index in the road's wall vertices) and `_GT3R_WALL_FLAGS` (the tag's upper 16 bits).
// - "grid <n>" / "pit <n>": an empty per start place / pit stop (1 the first), the car's place and heading; extras x, y,
//   z, yaw (the exact values). "section <s> grid <n>" / "section <s> staff <n>": a section's own places (s from 0).
// - "checkpoints": a line per checkpoint from its left end to its right end as a driver sees them, `_GT3R_CHECKPOINT`
//   (its index), `_GT3R_END` (0 left, 1 right) and `_GT3R_DISTANCE` (its distance along the lap) on each end.
// - "ai line <n>" (n = the race's line number, 0 to 7): the line's points joined in order at the road's height,
//   `_GT3R_AI_POINT` (its index) and `_GT3R_AI_RADIUS` (the arc from it: its signed radius in metres, > 0 turning left; 0 a
//   straight) on each.

#include "gt4r/base/types.h"

#include "formats/model/gltf_export.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace gt3r {
class GlbDocument;
}

namespace gt4r::course {

// The layout layer of an RNW4 road and its drivers' file (empty `ad`, or lines in the older fixed-point layout: no AI
// lines).
gt3r::GlbPlainLayer rnw4_layout_layer(ByteSpan rnw4, ByteSpan ad, const std::string& name = "layout");

struct Rnw4LayoutOptions {
    // Every object read as made anew in a 3D program (the `_GT3R_*` numbers and the places' extras ignored), so each
    // part is made by the rules alone.
    bool always_rebuilt = false;
};
struct Rnw4LayoutFromGlb {
    Bytes rnw4, ad;
    bool walls = false, grid = false, pit_stops = false, sections = false, checkpoints = false; // made again
    std::array<bool, 8> ai_lines{};
};
// The road `rnw4` (its triangles as the .glb's road layer left them) and drivers' file `ad` with what the .glb's layout
// layer holds; as they are when it has none. Throws FormatError on malformed data and on objects the rules cannot make.
Rnw4LayoutFromGlb rnw4_layout_from_glb(ByteSpan glb, ByteSpan rnw4, ByteSpan ad, const Rnw4LayoutOptions& options = {});
Rnw4LayoutFromGlb rnw4_layout_from_glb(const gt3r::GlbDocument& glb, ByteSpan rnw4, ByteSpan ad,
                                       const Rnw4LayoutOptions& options = {});

// The rules on their own.
// A heading (radians; the direction (-sin h, cos h) in the drivers' file's frame, -x and z of the course) of the
// course's direction (dx, dz).
float ai_heading_of(double dx, double dz);
// The drivers' file's lines ("ADLN"): each present line's points as their 0x40-byte records.
struct AdLines {
    std::array<bool, 8> present{};
    std::array<std::vector<std::array<u8, 0x40>>, 8> lines;
};
// nullopt when the file's lines are not "ADLN" (the older layout). Throws FormatError when the file does not read.
std::optional<AdLines> ad_lines(ByteSpan ad);
// The drivers' file with these lines: the line section ("ADLN": the 0x30-byte header, the table of 8 line offsets, the
// lines one after the other, each a 0x40-byte header holding its count and its points; +0x0C where they end) and every
// other section as it was, each section starting at a multiple of 0x80 bytes.
Bytes ad_with_lines(ByteSpan ad, const AdLines& lines);

} // namespace gt4r::course
