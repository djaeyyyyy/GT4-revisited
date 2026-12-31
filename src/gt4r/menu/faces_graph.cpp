#include "gt4r/menu/faces_graph.h"

#include "base/config.h"

#include <charconv>
#include <cstdlib>

namespace gt4r::menu {

GraphFaceSettings graph_face_settings(const Widget& w) {
    GraphFaceSettings s;
    // `type` as the scripts name it ("line", "break_line"); the layout's `graph_type` 0 / 1.
    if (w.has("type")) s.strip = w.text("type") == "line" || w.text("type") == "0";
    else if (w.has("graph_type")) s.strip = w.number("graph_type") == 0;
    if (w.has("line_width")) s.line_width = w.number("line_width");
    const std::vector<Rgba> colors = w.colors("color");
    if (!colors.empty()) s.color = colors[0];
    if (const Property* p = w.find("points"))
        for (size_t i = 0; i + 1 < p->values.size() && s.points.size() < 256; i += 2)
            s.points.push_back({std::strtof(p->values[i].c_str(), nullptr), std::strtof(p->values[i + 1].c_str(), nullptr)});
    return s;
}

std::vector<std::pair<GraphPoint, GraphPoint>> graph_segments(const GraphFaceSettings& s) {
    std::vector<std::pair<GraphPoint, GraphPoint>> out;
    const size_t n = s.points.size();
    if (s.strip)
        for (size_t i = 0; i + 1 < n; ++i) out.push_back({s.points[i], s.points[i + 1]});
    else
        for (size_t i = 0; i + 1 < n; i += 2) out.push_back({s.points[i], s.points[i + 1]});
    return out;
}

std::optional<std::pair<int, int>> graph_rpm_range(std::string_view low, std::string_view high) {
    auto rpm = [](std::string_view label) {
        label = gt3r::trim(label);
        if (label.empty()) return -1;
        const auto end = label.data() + label.size();
        int n;
        const auto [p, ec] = std::from_chars(label.data(), end, n);
        return ec == std::errc{} && p == end ? n : -1;
    };
    const int a = rpm(low), b = rpm(high);
    if (a < 0 || b <= a) return std::nullopt;
    return std::pair{a, b};
}

} // namespace gt4r::menu
