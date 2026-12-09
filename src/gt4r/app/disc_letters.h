#pragma once

// The disc's own letters for the app's pages: the kana, kanji and hangul their font lacks, from the double-byte font the disc's
// menus use (menu/kanji_font.h). Discs of other languages have none.
//
//   gt3r::ui_font::set_borrowed_font(disc_letters(vfs, "JP")); // until `vfs` goes: set_borrowed_font({})

#include "app/ui_font.h"
#include "vfs/vfs.h"

#include <string>

namespace gt4r {

// `language`: the disc's (DiscInfo::language). The font is read when a letter is first asked for. Null without one.
gt3r::ui_font::BorrowedFont disc_letters(gt3r::Vfs& vfs, const std::string& language);

} // namespace gt4r
