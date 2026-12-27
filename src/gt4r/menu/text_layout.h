#pragma once

// Gran Turismo 4's layout of a menu text (the program's 0x491028 a line at a time, 0x4940E8 the
// marks, 0x492978 a character; docs/formats/menu.md "Text"): its fonts' glyphs placed as the
// program places them, which differs from Gran Turismo 3's in the spacing of a pair, the space
// and the lines' alignment.

#include "formats/text/fnt.h"
#include "formats/text/text_layout.h"
#include "gt4r/base/types.h"
#include "gt4r/menu/kanji_font.h"

#include <array>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gt4r::menu {

// What a font record of the game's FT01 files has past Gran Turismo 3's (+0x14, +0x15).
struct FontSpacing {
    int wide_advance = 0; // the pen's step after a double-byte character
    int pair = 0;         // added between two kerned glyphs
    // Prologue's files (layout 0): its glyphs are placed by Gran Turismo 3's rule, every glyph
    // by its left offset less the pair's kerning, digits too, and a double-byte cell at the pen.
    bool gt3 = false;
};
// By font name; empty when the file does not read.
std::map<std::string, FontSpacing> read_font_spacing(ByteSpan fnt_file);

struct TextColor {
    u8 r = 255, g = 255, b = 255, a = 255;
};

struct TextStyle {
    const gt3r::text::LatinFont* font = nullptr;
    FontSpacing spacing;
    const gt3r::text::LatinFont* gaiji = nullptr; // the pad's buttons ("%Bb")
    const KanjiFace* kanji = nullptr;             // characters from U+0300 on
    float scale_x = 1, scale_y = 1;
    gt3r::text::HAlign align = gt3r::text::HAlign::Left;
    gt3r::text::VAlign valign = gt3r::text::VAlign::Top;
    TextColor color;
    // `equalized`: each line broken at a soft break ('\v'; '\x0e' at a hyphen in a word) is spread to this width at its spaces.
    float justify_width = 0;
    // A text face that is not `multiline` draws its text on one line: a '\n' in it does nothing
    // (0x490760; the Nissan hub's "One-make\r\nRaces", whose "\r" is a space wide).
    bool one_line = false;
    // The text's last letter steps the pen by its own width, not its advance (0x492DF8: the renderer looks one letter ahead,
    // 0x4940E8). So in the menus; a race's texts step it whole (0x493C70 does not look ahead).
    bool last_by_width = false;
    // "%Bc" to "%Bf" (the four shape buttons) are drawn in these; other buttons in gray.
    std::array<TextColor, 4> button_colors{};
};

struct PlacedGlyph {
    const gt3r::text::LatinFont* font = nullptr; // null: a double-byte cell of the style's kanji face
    u32 code = 0;                                // the font's code, or the code point of a cell
    float x = 0, y = 0, w = 0, h = 0;            // on the page
    u16 sx = 0, sy = 0, sw = 0, sh = 0;          // in the font's picture
    TextColor color;
};

struct TextLayout {
    std::vector<PlacedGlyph> glyphs;
    float x = 0, y = 0, width = 0, height = 0; // the block (top = first baseline - ascent)
    int lines = 1;
};

// The colours of the shape buttons in a text ("%Bc" triangle to "%Bf" square), found in the
// unpacked program (the four words before the name "Gaiji" the text code switches to); none when
// the program has no such table.
std::optional<std::array<TextColor, 4>> find_button_colors(ByteSpan program_image);

// Where the letter before `at` starts in UTF-8 text (0 at its start).
inline size_t utf8_before(std::string_view s, size_t at) {
    if (at > s.size()) at = s.size();
    while (at > 0 && (static_cast<unsigned char>(s[--at]) & 0xC0) == 0x80) {}
    return at;
}

// Lays out UTF-8 text from (x, y) as the alignment says: each line on its own. The text's marks:
// "%%" a percent sign, "%Crgb" a colour (hex digits), "%Bx" the button x of the Gaiji font,
// "%F<name> " (a font) is skipped; "\r" is a space wide; "\v" is a line broken to fit (justified with
// `justify_width`).
TextLayout layout_menu_text(std::string_view utf8, const TextStyle& style, float x, float y);
// The widths of the text's beginnings in one walk: (end, width) for each place the layout's walk
// steps from, in order, `width` being layout_menu_text(utf8.substr(0, end), style, ...).width (with
// `last_by_width` off). A place inside a mark ("%Crgb", "%Bx", "%F<name> ") is not among them.
std::vector<std::pair<size_t, float>> menu_text_widths(std::string_view utf8, const TextStyle& style);
// The same in a box (x, y, w, h) by a face's `align` 0..8 (rows from the top, columns from the
// left; 4 the middle): the style's alignment is set from it.
TextLayout layout_menu_text_in(std::string_view utf8, TextStyle style, float x, float y, float w, float h, int align = 4);

} // namespace gt4r::menu
