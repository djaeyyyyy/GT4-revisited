#pragma once

// A run of bytes looked for in a large image, such as the disc's program.

#include "gt4r/base/types.h"

#include <string_view>

namespace gt4r {

// The first place at or after `from` where `what` is in `d`; std::string_view::npos when there is none. It goes from one of
// `what`'s first byte to the next with the C library's memchr, many bytes at a time. A program is full of zeros: look for a
// name from its first letter and check the zero before it at the place found.
inline size_t find_bytes(ByteSpan d, std::string_view what, size_t from = 0) {
    return std::string_view(reinterpret_cast<const char*>(d.data()), d.size()).find(what, from);
}

} // namespace gt4r
