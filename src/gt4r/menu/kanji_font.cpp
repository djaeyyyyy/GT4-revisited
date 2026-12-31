#include "gt4r/menu/kanji_font.h"

#include "formats/text/charset.h"

#include <algorithm>
#include <cstdlib>

namespace gt4r::menu {

namespace {

std::string text_at(ByteSpan d, size_t o) {
    size_t end = o;
    while (end < d.size() && d[end]) ++end;
    return o < d.size() ? std::string(reinterpret_cast<const char*>(d.data()) + o, end - o) : std::string();
}

} // namespace

size_t KanjiFace::total_cells() const {
    size_t n = cells;
    for (const Fallback& fb : fallbacks) n += fb.face ? fb.face->cells : 0;
    return n;
}

int KanjiFace::cell(u32 code) const {
    if (code >= first && code <= last) {
        const u16 c = index[code - first];
        if (c != none && c < cells) return int(c);
    }
    for (const Fallback& fb : fallbacks) {
        if (!fb.face) continue;
        if (code >= fb.face->first && code <= fb.face->last) {
            const u16 c = fb.face->index[code - fb.face->first];
            if (c != fb.face->none && c < fb.face->cells) return fb.cell_base + int(c);
        }
    }
    return -1;
}

namespace {

// Resolve a merged cell once per glyph. Only a differently sized fallback needs resampling.
struct Cell {
    const u8* pixels = nullptr;
    int width = 0, height = 0;
    const KanjiFace::Fallback* fallback = nullptr;

    static int scale(int pos, int from, int to) { return from == to ? pos : int(u32(pos) * to / from); }
    const u8* row(int y) const { return pixels + size_t(y) * size_t((width + 1) / 2); }
    static u8 at(const u8* line, int x) { return x & 1 ? line[x / 2] >> 4 : line[x / 2] & 15; }

    const std::array<u32, 16>* colors(const KanjiFont& font, size_t palette) const {
        if (fallback && !fallback->palettes.empty()) {
            const size_t variant = palette % 2;
            return &fallback->palettes[variant < fallback->palettes.size() ? variant : 0];
        }
        return palette < font.palettes.size() ? &font.palettes[palette] : nullptr;
    }

    template <class Put>
    void draw(const KanjiFace& dst, Put put) const {
        if (!pixels) return;
        for (int y = 0; y < dst.cell_height; ++y) {
            const u8* line = row(scale(y, dst.cell_height, height));
            if (width == dst.cell_width) {
                int x = 0;
                for (; x + 1 < width; x += 2) {
                    const u8 b = line[x / 2];
                    put(x, y, b & 15);
                    put(x + 1, y, b >> 4);
                }
                if (x < width) put(x, y, line[x / 2] & 15);
            } else {
                for (int x = 0; x < dst.cell_width; ++x) put(x, y, at(line, scale(x, dst.cell_width, width)));
            }
        }
    }
};

Cell resolve_cell(const KanjiFace& face, int cell) {
    if (cell < 0) return {};
    auto source = [](const KanjiFace& f, int index, const KanjiFace::Fallback* fb) -> Cell {
        return {f.data->data() + f.cells_offset + size_t(index) * f.stride, f.cell_width, f.cell_height, fb};
    };
    if (size_t(cell) < face.cells) return source(face, cell, nullptr);
    for (const auto& fb : face.fallbacks)
        if (fb.face && cell >= fb.cell_base && size_t(cell - fb.cell_base) < fb.face->cells)
            return source(*fb.face, cell - fb.cell_base, &fb);
    return {};
}

} // namespace

u8 KanjiFace::pixel(int cell, int x, int y) const {
    if (x < 0 || y < 0 || x >= cell_width || y >= cell_height) return 0;
    const Cell src = resolve_cell(*this, cell);
    if (!src.pixels) return 0;
    return Cell::at(src.row(Cell::scale(y, cell_height, src.height)), Cell::scale(x, cell_width, src.width));
}

KanjiFont KanjiFont::parse(ByteSpan d) {
    if (!is_font(d)) throw FormatError("KNJI: wrong magic");
    const u16 faces = rd16(d, 0x10), palettes = rd16(d, 0x12);
    const u32 face_table = rd32(d, 0x14), palette_offset = rd32(d, 0x18);
    if (faces > 16 || face_table > d.size() || d.size() - face_table < size_t(faces) * 4) throw FormatError("KNJI: bad face table");
    if (palettes > 16 || palette_offset > d.size() || d.size() - palette_offset < size_t(palettes) * 64) throw FormatError("KNJI: bad palettes");
    KanjiFont font;
    const auto data = std::make_shared<const Bytes>(d.begin(), d.end());
    // The files with two faces mark a code point without a cell with cell 0 (a blank), the
    // others with 0xFFFF: the header's word at 0x0C tells them apart.
    const bool blank_is_none = rd32(d, 0x0C) != 0;
    for (u16 i = 0; i < faces; ++i) {
        const u32 o = rd32(d, face_table + i * 4);
        if (o > d.size() || d.size() - o < 0x18) throw FormatError("KNJI: a face starts past the end");
        KanjiFace f;
        f.first = rd16(d, o);
        f.last = rd16(d, o + 2);
        f.cells_offset = rd32(d, o + 4);
        f.stride = rd32(d, o + 8);
        f.cell_width = rd16(d, o + 12);
        f.cell_height = rd16(d, o + 14);
        const u32 index = rd32(d, o + 16);
        f.name = text_at(d, rd32(d, o + 20));
        f.none = blank_is_none ? 0 : 0xFFFF;
        f.data = data;
        if (f.last < f.first) throw FormatError("KNJI: a face's codes run backwards");
        const size_t codes = size_t(f.last - f.first) + 1;
        if (index > d.size() || d.size() - index < codes * 2) throw FormatError("KNJI: an index runs past the end");
        const size_t row = size_t(f.cell_width + 1) / 2;
        if (!f.cell_width || !f.cell_height || f.stride < row * size_t(f.cell_height)) throw FormatError("KNJI: bad cell size");
        f.index.resize(codes);
        u16 top = 0;
        bool any = false;
        for (size_t c = 0; c < codes; ++c) {
            f.index[c] = rd16(d, index + c * 2);
            if (f.index[c] != 0xFFFF) {
                top = std::max(top, f.index[c]);
                any = true;
            }
        }
        f.cells = any ? size_t(top) + 1 : 0;
        if (f.cells_offset > d.size() || (d.size() - f.cells_offset) / f.stride < f.cells) throw FormatError("KNJI: the cells run past the end");
        font.faces.push_back(std::move(f));
    }
    for (u16 p = 0; p < palettes; ++p) {
        std::array<u32, 16> colors{};
        for (size_t i = 0; i < 16; ++i) {
            const size_t o = palette_offset + p * 64 + i * 4;
            const u32 alpha = std::min<u32>(u32(d[o + 3]) * 255 / 0x80, 255); // the GS's 0x80 is opaque
            colors[i] = u32(d[o]) | u32(d[o + 1]) << 8 | u32(d[o + 2]) << 16 | alpha << 24;
        }
        font.palettes.push_back(colors);
    }
    return font;
}

void KanjiFont::merge_fallback(const KanjiFont& fallback) {
    for (KanjiFace& dst : faces) {
        const KanjiFace* src = fallback.face_for_height(dst.cell_height);
        if (!src || src->cells == 0) continue;
        auto copy = std::make_shared<KanjiFace>(*src);
        copy->fallbacks.clear();
        // The matching face can be at a different index in the other file.
        const size_t first = size_t(src - fallback.faces.data()) * 2;
        KanjiFace::Fallback fb{std::move(copy), {}, int(dst.total_cells())};
        if (first < fallback.palettes.size()) {
            const size_t end = std::min(first + 2, fallback.palettes.size());
            fb.palettes.assign(fallback.palettes.begin() + first, fallback.palettes.begin() + end);
        }
        dst.fallbacks.push_back(std::move(fb));
    }
}

const KanjiFace* KanjiFont::face(std::string_view name) const {
    for (const KanjiFace& f : faces)
        if (f.name == name) return &f;
    return nullptr;
}

const KanjiFace* KanjiFont::face_for_height(int height) const {
    const KanjiFace* best = nullptr;
    for (const KanjiFace& f : faces)
        if (!best || std::abs(f.cell_height - height) < std::abs(best->cell_height - height)) best = &f;
    return best;
}

std::vector<std::string> kanji_font_paths(std::string_view language, bool online_test) {
    // Ordered primary + per-glyph fallback fonts:
    // Retail GT4 CN (SCCS-60002) cn_menu.kf holds only 1,942 glyphs and misses characters used in
    // rtext/CN.rt2; chaining cn_race.kf, tw_menu.kf, tw_race.kf, unicode.kf and big5.kf preserves
    // cn_menu.kf's exact look for primary glyphs while filling missing code points.
    if (language == "JP") return {"font/jp_menu.kf", "font/unicode.kf"};
    if (language == "TW") return {"font/tw_menu.kf", "font/tw_race.kf", "font/cn_menu.kf", "font/cn_race.kf", "font/unicode.kf", "font/big5.kf"};
    if (language == "KR") return {"font/kr_menu.kf", "font/hangul.kf", "font/unicode.kf"};
    if (language == "CN") return {"font/cn_menu.kf", "font/cn_race.kf", "font/tw_menu.kf", "font/tw_race.kf", "font/unicode.kf", "font/big5.kf"};
    if (online_test) return {"font/jp_menu.kf"};
    return {};
}

std::string race_kanji_font_path(std::string_view region, bool online_test) {
    if (region == "jp" || region == "kr" || region == "tw" || region == "cn") return "font/" + std::string(region) + "_race.kf";
    if (online_test) return "font/jp_race.kf";
    return {};
}

std::string system_font_path(std::string_view region, bool prologue) {
    if (prologue) return "font/system.fnt";
    if (region == "kr" || region == "tw" || region == "cn") return "font/" + std::string(region) + "_system.fnt";
    return "font/system.fnt";
}

std::vector<u32> cell_rgba(const KanjiFont& font, const KanjiFace& face, int cell, size_t palette) {
    std::vector<u32> out(size_t(face.cell_width) * size_t(face.cell_height), 0);
    const Cell src = resolve_cell(face, cell);
    if (const auto* colors = src.colors(font, palette))
        src.draw(face, [&](int x, int y, u8 v) { out[size_t(y) * face.cell_width + x] = (*colors)[v]; });
    return out;
}

std::optional<std::vector<u8>> letter_coverage(const KanjiFace& face, u32 code) {
    int cell = face.cell(code);
    if (cell < 0 && code == 0xFF65) cell = face.cell(0x30FB);
    if (cell < 0 && code != 0x3000) return std::nullopt;
    std::vector<u8> out(size_t(face.cell_width) * size_t(face.cell_height), 0);
    resolve_cell(face, cell).draw(face, [&](int x, int y, u8 v) {
        out[size_t(y) * face.cell_width + x] = v < 15 ? u8(v * 255 / 14) : u8(0);
    });
    return out;
}

std::u32string decode_utf8(std::string_view s) { return gt3r::text::utf8_decode(s); }

KanjiPicture draw_text(const KanjiFont& font, const KanjiFace& face, std::string_view utf8, size_t palette, u32 background) {
    const std::u32string text = decode_utf8(utf8);
    // Measure: the widest line, the lines.
    int width = 0, lines = 1, x = 0;
    for (char32_t c : text) {
        if (c == U'\n') {
            ++lines;
            x = 0;
            continue;
        }
        x += face.cell(c) >= 0 ? face.cell_width : face.cell_width / 2;
        width = std::max(width, x);
    }
    KanjiPicture pic;
    pic.width = std::max(width, 1);
    pic.height = lines * face.cell_height;
    pic.rgba.assign(size_t(pic.width) * size_t(pic.height), background);
    static const std::array<u32, 16> kGray = [] {
        std::array<u32, 16> g{};
        for (u32 i = 0; i < 16; ++i) g[i] = (i ? 0xFF000000u : 0u) | (i * 17) * 0x010101u;
        return g;
    }();
    int px = 0, py = 0;
    for (char32_t c : text) {
        if (c == U'\n') {
            px = 0;
            py += face.cell_height;
            continue;
        }
        const int cell = face.cell(c);
        if (cell < 0) {
            px += face.cell_width / 2;
            continue;
        }
        const Cell src = resolve_cell(face, cell);
        const auto* colors = src.colors(font, palette);
        if (!colors) colors = &kGray;
        src.draw(face, [&](int x, int y, u8 v) {
            const u32 color = (*colors)[v];
            const u32 a = color >> 24;
            if (!a) return;
            u32& dst = pic.rgba[size_t(py + y) * pic.width + px + x];
            if (a == 255) {
                dst = color;
                return;
            }
            u32 out = 0xFF000000;
            for (int ch = 0; ch < 3; ++ch) {
                const u32 s = color >> (ch * 8) & 0xFF, d0 = dst >> (ch * 8) & 0xFF;
                out |= ((s * a + d0 * (255 - a)) / 255) << (ch * 8);
            }
            dst = out;
        });
        px += face.cell_width;
    }
    return pic;
}

} // namespace gt4r::menu
