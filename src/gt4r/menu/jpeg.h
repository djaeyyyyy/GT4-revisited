#pragma once

// Baseline JPEG pictures (the disc's slide show, photo/NNN.JPG, and the photo mode's): 8 bits,
// Huffman coded, gray or YCbCr with any sampling up to 4 x 4, restart intervals. Progressive files
// are not read.

#include "gt4r/base/types.h"

#include <optional>
#include <vector>

namespace gt4r::menu {

// A block's coefficients in their coded (zigzag) order: the i-th is at kZigzag[i] in rows of 8.
inline constexpr u8 kZigzag[64] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48,
                                   41, 34, 27, 20, 13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23,
                                   30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

struct JpegPicture {
    int width = 0, height = 0;
    std::vector<u32> rgba; // R, G, B, A bytes in memory order
    // The photo's focus record (an APP8 "G4PI PDI" segment of type 3): the point looked at and a
    // rectangle round it, in -1 .. 1 across and up the picture.
    struct Focus {
        float x = 0, y = 0, x0 = -1, y0 = -1, x1 = 1, y1 = 1;
    };
    std::optional<Focus> focus;
};
// Throws FormatError.
JpegPicture decode_jpeg(ByteSpan file);

} // namespace gt4r::menu
