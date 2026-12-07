#pragma once

// The game's fonts (font/*.fnt, "FT01"): Gran Turismo 3's font file with wider glyph records
// and one glyph picture shared by a file's fonts; docs/formats/menu.md. They are given as the
// shared engine's font structures, so its text layout lays them out.

#include "formats/text/fnt.h"
#include "gt4r/base/types.h"

#include <array>

namespace gt4r::menu {

// Throws FormatError. Fonts: "hm_16", "hb_24", "hc_20", "hn_14", "tr_30", ...
gt3r::text::FontFile read_fonts(ByteSpan file);

// The picture a font's glyphs are drawn from in palette `variant` (0 outlined, 1 plain): a texture
// pack's picture of the glyph picture where the pack has one, else the disc's.
const gt3r::Tex1::Image& shown_atlas(const gt3r::text::LatinFont& font, int variant);
// Texels of that picture per texel of the disc's (x, y): a glyph's place in the disc's picture times
// these is its place in the one shown.
std::array<float, 2> atlas_scale(const gt3r::text::LatinFont& font, int variant);

} // namespace gt4r::menu
