#include "gt4r/formats/db/mod_course_menu.h"

#include "gt4r/formats/course/ai_line.h"
#include "gt4r/formats/db/mod_cars.h"

#include "base/file.h"
#include "base/log.h"
#include "base/config.h"
#include "formats/png_reader.h"
#include "game/data/mod_events.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>

namespace gt4r::db {

namespace {

using Image = gt3r::Tex1::Image;
using Kind = CoursePicture::Kind;

struct Size {
    u32 w, h;
};
// The disc's pictures' sizes (Screen: ours, behind Arcade's course page where the disc has a film).
Size size_of(Kind k) {
    switch (k) {
    case Kind::Logo: return {144, 72};
    case Kind::Mini: return {88, 44};
    case Kind::Map: return {180, 180};
    case Kind::LargeMap: return {380, 224};
    case Kind::Photo: return {580, 180};
    case Kind::Card: return {453, 235};
    case Kind::Screen: return {640, 448};
    }
    return {0, 0};
}

Image blank(Size s) {
    Image out;
    out.width = s.w, out.height = s.h;
    out.rgba.assign(size_t(s.w) * s.h, 0);
    return out;
}

// `from` made w x h: whole inside it (`cover` false) or filling it, cut at the edges. The mean of the pixels under each,
// their colors weighed by their alpha.
Image fitted(const std::vector<u32>& px, u32 fw, u32 fh, Size to, bool cover) {
    Image out = blank(to);
    if (!fw || !fh || px.size() < size_t(fw) * fh) return out;
    const double sx = double(fw) / to.w, sy = double(fh) / to.h, step = cover ? std::min(sx, sy) : std::max(sx, sy);
    const double ox = (fw - to.w * step) / 2, oy = (fh - to.h * step) / 2;
    for (u32 y = 0; y < to.h; ++y)
        for (u32 x = 0; x < to.w; ++x) {
            const double cx = ox + (x + 0.5) * step, cy = oy + (y + 0.5) * step;
            if (cx < 0 || cy < 0 || cx >= fw || cy >= fh) continue;
            const double r = std::max(step, 1.0) / 2;
            const int x0 = std::max(0, int(cx - r + 0.5)), x1 = std::min(int(fw), std::max(x0 + 1, int(cx + r + 0.5)));
            const int y0 = std::max(0, int(cy - r + 0.5)), y1 = std::min(int(fh), std::max(y0 + 1, int(cy + r + 0.5)));
            u64 c[3] = {}, a = 0, n = 0;
            for (int j = y0; j < y1; ++j)
                for (int i = x0; i < x1; ++i, ++n) {
                    const u32 p = px[size_t(j) * fw + size_t(i)];
                    const u32 pa = p >> 24;
                    for (int k = 0; k < 3; ++k) c[k] += u64((p >> (8 * k)) & 0xFF) * pa;
                    a += pa;
                }
            if (!a || !n) continue;
            out.rgba[size_t(y) * to.w + x] = u32(c[0] / a) | u32(c[1] / a) << 8 | u32(c[2] / a) << 16 | u32(a / n) << 24;
        }
    return out;
}

std::optional<Image> png_picture(const std::string& file, Size to, bool cover) {
    if (file.empty()) return std::nullopt;
    try {
        const std::optional<Bytes> data = gt3r::read_host_file(file);
        if (!data) throw FormatError("not read");
        const gt3r::PngImage png = gt3r::decode_png(*data, 4096);
        return fitted(png.rgba, png.width, png.height, to, cover);
    } catch (const std::exception& e) {
        LOG_WARN("Mod course picture %s: %s", file.c_str(), e.what());
        return std::nullopt;
    }
}

std::optional<Image> piece(const char* folder, const std::string& label, const CourseFileReader& read) {
    try {
        const std::optional<Bytes> data = read(std::string("piece/") + folder + "/" + label + ".img");
        if (!data || !gt3r::Tex1::is_tex1(*data)) return std::nullopt;
        const gt3r::Tex1 set = gt3r::Tex1::parse(*data);
        if (set.textures.empty()) return std::nullopt;
        gt3r::GsMemory gs;
        set.upload(*data, gs);
        return set.decode(gs, 0);
    } catch (const std::exception& e) {
        LOG_WARN("Mod course picture %s of %s: %s", folder, label.c_str(), e.what());
        return std::nullopt;
    }
}

struct Point {
    double x, y;
};

// The racing line from above, north up, its arcs' points joined by a smooth curve.
std::vector<Point> line_of(const std::string& label, bool open, const CourseFileReader& read) {
    std::vector<Point> out;
    try {
        const std::optional<Bytes> file = read("crs/" + label + ".ad");
        if (!file || !course::AiData::looks_like(*file)) return out;
        const course::AiData ad = course::AiData::parse(*file);
        const std::vector<course::AiLinePoint>* line = &ad.lines[6];
        for (size_t i = 1; i < ad.lines.size() && line->size() < 3; ++i) line = &ad.lines[i];
        const size_t n = line->size();
        if (n < 3) return out;
        const auto at = [&](long i) {
            const long k = open ? std::clamp(i, 0L, long(n) - 1) : (i % long(n) + long(n)) % long(n);
            return Point{(*line)[size_t(k)].x, -(*line)[size_t(k)].y};
        };
        for (long i = 0; i < long(n); ++i) {
            if (!(*line)[size_t(i)].kind || (open && i + 1 == long(n))) {
                out.push_back(at(i));
                continue;
            }
            const Point a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
            for (int s = 0; s < 8; ++s) {
                const double t = s / 8.0;
                const auto f = [t](double p, double q, double r, double u) {
                    return 0.5 * (2 * q + (r - p) * t + (2 * p - 5 * q + 4 * r - u) * t * t + (3 * q - p - 3 * r + u) * t * t * t);
                };
                out.push_back({f(a.x, b.x, c.x, d.x), f(a.y, b.y, c.y, d.y)});
            }
        }
        if (!open) out.push_back(out.front());
    } catch (const std::exception& e) {
        LOG_WARN("Mod course %s: no line for its map: %s", label.c_str(), e.what());
        out.clear();
    }
    return out;
}

// The course's shape as the disc's maps have it: a light line with a dark edge, the start marked red.
std::optional<Image> drawn_map(const std::string& label, bool open, Size size, const CourseFileReader& read) {
    std::vector<Point> p = line_of(label, open, read);
    if (p.size() < 2) return std::nullopt;
    double x0 = p[0].x, x1 = x0, y0 = p[0].y, y1 = y0;
    for (const Point& q : p) x0 = std::min(x0, q.x), x1 = std::max(x1, q.x), y0 = std::min(y0, q.y), y1 = std::max(y1, q.y);
    const double shorter = std::min(size.w, size.h), width = std::max(1.5, shorter / 55), margin = width * 2.5 + 2;
    const double scale = std::min((size.w - 2 * margin) / std::max(x1 - x0, 1.0), (size.h - 2 * margin) / std::max(y1 - y0, 1.0));
    for (Point& q : p) q = {size.w / 2.0 + (q.x - (x0 + x1) / 2) * scale, size.h / 2.0 + (q.y - (y0 + y1) / 2) * scale};
    std::vector<float> away(size_t(size.w) * size.h, 1e9f); // each pixel's distance to the line
    const double reach = width * 2 + 2;
    for (size_t i = 0; i + 1 < p.size(); ++i) {
        const Point a = p[i], b = p[i + 1];
        const double dx = b.x - a.x, dy = b.y - a.y, len = dx * dx + dy * dy;
        const int left = std::max(0, int(std::min(a.x, b.x) - reach)), right = std::min(int(size.w) - 1, int(std::max(a.x, b.x) + reach));
        const int top = std::max(0, int(std::min(a.y, b.y) - reach)), bottom = std::min(int(size.h) - 1, int(std::max(a.y, b.y) + reach));
        for (int y = top; y <= bottom; ++y)
            for (int x = left; x <= right; ++x) {
                const double px = x + 0.5 - a.x, py = y + 0.5 - a.y, t = len > 0 ? std::clamp((px * dx + py * dy) / len, 0.0, 1.0) : 0;
                float& d = away[size_t(y) * size.w + size_t(x)];
                d = std::min(d, float(std::hypot(px - t * dx, py - t * dy)));
            }
    }
    Image out = blank(size);
    for (u32 y = 0; y < size.h; ++y)
        for (u32 x = 0; x < size.w; ++x) {
            const double d = away[size_t(y) * size.w + x];
            const double line = std::clamp(width - d + 0.5, 0.0, 1.0), edge = std::clamp((width * 2 - d) / width, 0.0, 1.0) * 0.5;
            const double start = std::clamp(width * 1.6 - std::hypot(x + 0.5 - p[0].x, y + 0.5 - p[0].y) + 0.5, 0.0, 1.0);
            const double alpha = std::max({line * 0.85, edge, start});
            if (alpha <= 0) continue;
            const double white = line * 235;
            const u32 r = u32(white + (215 - white) * start), g = u32(white + (30 - white) * start), b = u32(white + (10 - white) * start);
            out.rgba[size_t(y) * size.w + x] = r | g << 8 | b << 16 | u32(alpha * 255) << 24;
        }
    return out;
}

// The photo in a card of the disc's kind (its window; piece/crs_pict).
std::optional<Image> card_photo(const std::string& label, Size to, const CourseFileReader& read) {
    const std::optional<Image> card = piece("crs_pict", label, read);
    if (!card || card->width < 429 || card->height < 179) return std::nullopt;
    std::vector<u32> px;
    for (u32 y = 57; y < 179; ++y) px.insert(px.end(), card->rgba.begin() + long(y * card->width + 21), card->rgba.begin() + long(y * card->width + 429));
    return fitted(px, 408, 122, to, true);
}

// Some courses keep their menu text in [course] and the images in [pictures]. An explicit [menu] value wins.
std::pair<const char*, std::string> menu_value(const gt3r::IniDocument& ini, const char* key, const char* fallback) {
    if (auto v = ini.get("menu", key)) return {"menu", std::move(*v)};
    return {fallback, ini.get(fallback, key).value_or("")};
}

float meters(const gt3r::IniDocument& ini, const char* key, const std::string& file, const char* fallback = "menu") {
    const auto [section, v] = menu_value(ini, key, fallback);
    if (v.empty()) return 0;
    // (strtod: Android's C++ library has no floating-point from_chars)
    char* end = nullptr;
    const double f = std::strtod(v.c_str(), &end);
    if (end == v.c_str() + v.size() && f >= 0 && f < 1e6) return float(f);
    LOG_WARN("Mod course %s: [%s] %s is a number of meters, not '%s'", file.c_str(), section, key, v.c_str());
    return 0;
}

} // namespace

ModCourseMenu read_mod_course_menu(const gt3r::IniDocument& ini, const std::string& file) {
    ModCourseMenu m;
    const auto [section, category] = menu_value(ini, "category", "course");
    if (!category.empty()) {
        const std::string v = gt3r::to_lower(category);
        if (v == "world" || v == "circuit") m.category = ModCourseMenu::Category::World;
        else if (v == "original" || v == "road") m.category = ModCourseMenu::Category::Original;
        else if (v == "city") m.category = ModCourseMenu::Category::City;
        else if (v == "dirt") m.category = ModCourseMenu::Category::Dirt;
        else LOG_WARN("Mod course %s: [%s] category is world, original, city or dirt, not '%s'", file.c_str(), section, category.c_str());
    }
    m.short_name = menu_value(ini, "short_name", "course").second;
    m.description = menu_value(ini, "description", "course").second;
    if (const gt3r::IniDocument::Section* s = ini.find("menu"))
        for (const auto& [key, value] : s->entries)
            if (gt3r::to_lower(key).starts_with("description.") && !value.empty()) {
                if (const std::string lang = gt3r::data::mod_event_language(key.substr(12)); !lang.empty()) m.descriptions[lang] = value;
                else LOG_WARN("Mod course %s: [menu] %s: no such language", file.c_str(), key.c_str());
            }
    const auto picture = [&](const char* key) {
        const auto [source, v] = menu_value(ini, key, "pictures");
        if (v.empty()) return v;
        if (v.front() == '/' || v.front() == '\\' || v.find(':') != std::string::npos || v.find("..") != std::string::npos) {
            LOG_WARN("Mod course %s: [%s] %s is a file of the mod's folder, not '%s'", file.c_str(), source, key, v.c_str());
            return std::string();
        }
        return mod_folder_of(file, "courses") + v;
    };
    m.photo = picture("photo"), m.map = picture("map"), m.logo = picture("logo"), m.thumb = picture("thumb");
    m.length = meters(ini, "length", file), m.height = meters(ini, "height", file, "course");
    if (const std::optional<std::string> w = ini.get("menu", "week"); w && !w->empty()) {
        int n = 0;
        const auto [end, ec] = std::from_chars(w->data(), w->data() + w->size(), n);
        if (ec == std::errc() && end == w->data() + w->size() && n >= 0 && n <= 1000) m.week = n;
        else LOG_WARN("Mod course %s: [menu] week is 0 to 1000, not '%s'", file.c_str(), w->c_str());
    }
    return m;
}

std::optional<CoursePicture> course_picture_of(std::string path) {
    while (!path.empty() && path[0] == '/') path.erase(0, 1);
    if (path.starts_with("image/")) path.erase(0, 6);
    if (path.size() < 5 || (!path.ends_with(".png") && !path.ends_with(".img"))) return std::nullopt;
    path.resize(path.size() - 4);
    static const std::pair<std::string_view, Kind> folders[] = {
        {"piece/crs_logo/", Kind::Logo}, {"piece/crs_mini/", Kind::Mini},        {"piece/crs_map/", Kind::Map},
        {"piece/crs_map_l/", Kind::LargeMap}, {"piece/crs_pict/", Kind::Card}, {"gtmode/course/img_", Kind::Photo},
    };
    for (const auto& [folder, kind] : folders)
        if (path.starts_with(folder)) return CoursePicture{kind, path.substr(folder.size())};
    return std::nullopt;
}

std::optional<gt3r::Tex1::Image> mod_course_picture(const ModCourseMenu& menu, bool open, const CoursePicture& what, const CourseFileReader& read) {
    const Size size = size_of(what.kind);
    std::optional<Image> out;
    switch (what.kind) {
    case Kind::Logo:
        if ((out = png_picture(menu.logo, size, false)) || (out = piece("crs_logo", what.label, read))) return out;
        return drawn_map(what.label, open, size, read);
    case Kind::Mini:
        if ((out = png_picture(menu.thumb, size, true)) || (out = piece("crs_mini", what.label, read)) || (out = png_picture(menu.photo, size, true))) return out;
        return card_photo(what.label, size, read);
    case Kind::Map:
    case Kind::LargeMap:
        if ((out = png_picture(menu.map, size, false))) return out;
        if (what.kind == Kind::Map && (out = piece("crs_map", what.label, read))) return out;
        if ((out = drawn_map(what.label, open, size, read))) return out;
        return piece("crs_map", what.label, read);
    case Kind::Card:
        if ((out = piece("crs_pict", what.label, read))) return out;
        return png_picture(menu.photo, size, true);
    case Kind::Photo:
    case Kind::Screen:
        if ((out = png_picture(menu.photo, size, true))) return out;
        return card_photo(what.label, size, read);
    }
    return std::nullopt;
}

float mod_course_line_length(const std::string& label, bool open, const CourseFileReader& read) {
    const std::vector<Point> p = line_of(label, open, read);
    double sum = 0;
    for (size_t i = 0; i + 1 < p.size(); ++i) sum += std::hypot(p[i + 1].x - p[i].x, p[i + 1].y - p[i].y);
    return float(sum);
}

} // namespace gt4r::db
