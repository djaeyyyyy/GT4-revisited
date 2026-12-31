#pragma once

// The graph faces (mGraphFace: the settings pages' power and torque curves, the gear chart):
// their settings and the segments they draw.
// docs/formats/menu.md "Graphs".

#include "gt4r/menu/layout.h"

#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace gt4r::menu {

struct GraphPoint {
    float x = 0, y = 0;
};

struct GraphFaceSettings {
    bool strip = false;     // `type` "line": one segment from each point to the next; "break_line"
                            // (the default): separate pairs
    float line_width = 2.0f; // in the page's units after the face's transforms
    std::vector<GraphPoint> points; // fractions of the face's rectangle (y up with the layouts' scale {1 -1})
    Rgba color{255, 255, 255, 255};
};
// Throws nothing: a face without points has none.
GraphFaceSettings graph_face_settings(const Widget& face);

// The segments a graph draws, as pairs of points (0x218548 / 0x218740).
std::vector<std::pair<GraphPoint, GraphPoint>> graph_segments(const GraphFaceSettings& s);

// Only use fully numeric labels from the engine graph's live RPM axis.
std::optional<std::pair<int, int>> graph_rpm_range(std::string_view low, std::string_view high);

} // namespace gt4r::menu
