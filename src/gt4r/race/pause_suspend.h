#pragma once

// Ours: SUSPEND in the game's own pause menu (menu/common/pause.strb): a row above EXIT made from EXIT's own button, and
// its question, a page made from the movie's "Exit Sure?". docs/formats/strobe.md "Ours: SUSPEND".

#include "gt4r/race/strobe.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace gt4r::race {

// The disc's own words for the page, in the menus' language (Spanish, French, German and Italian); empty: it has none.
struct DiscWords {
    std::string cancel;  // the menus' CANCEL (projects/cursor)
    std::string replace; // "Overwrite save", asked (projects/memcard)
};
DiscWords read_disc_words(const std::function<std::optional<Bytes>(const std::string&)>& read, const std::string& language);

// The pause movie with the row and its page, whose OK calls EXIT_MENU("suspend") and whose CANCEL goes back to the menu.
// `question` is the page's text. Nothing when the movie is not laid out as the discs' are.
std::optional<StrobeMovie> with_suspend_row(const StrobeMovie& pause, const std::string& question, std::string_view language = {}, const DiscWords& disc = {});

// The page's questions: an empty place, and another race's suspension in it.
inline constexpr const char* kSuspendQuestion = "Suspend and Exit?";
inline constexpr const char* kReplaceQuestion = "Replace saved race?";
// The row's and the page's words in a disc's language ("JP") that are ours: no game of the series suspends a race, so no
// table of the disc has a word for it;
// null: as they are.
const char* suspend_word(std::string_view language, std::string_view key);

// The page's label in the movie.
inline constexpr const char* kSuspendPage = "SUSPEND_CONFIRM";

} // namespace gt4r::race
