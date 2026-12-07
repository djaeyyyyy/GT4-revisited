#pragma once

// Developer tools' Car wheel texture choice, kept in the save folder so it can be shared: the cars whose showroom wheels keep
// their own texture in races (race::CarVisual::Options::showroom_rim_own_colors); every other car's showroom wheel takes its race
// wheel's colors (race/rim_texture_transfer.h).
//
//   <save folder>/car wheel texture choice.txt
//   # comment lines and anything after a '#'
//   ka_01    # the car's name (written for the reader, not read)
//
// One database label a line, any case; read as each race loads.

#include <functional>

#include <string>
#include <vector>

namespace gt4r::settings {

inline constexpr const char* kWheelChoiceFile = "car wheel texture choice.txt";

// The labels a file's text names: lowercase, sorted, each once.
std::vector<std::string> parse_wheel_choice(const std::string& text);
// The file's text for `labels` (sorted), each with `name(label)` after it when that is not empty.
std::string wheel_choice_text(const std::vector<std::string>& labels, const std::function<std::string(const std::string&)>& name);

// The list in the folder `save_dir` (ends with a separator); empty when there is no file.
std::vector<std::string> load_wheel_choice(const std::string& save_dir);
// Writes it there (the file goes when the list is empty); false when it could not be written.
bool save_wheel_choice(const std::string& save_dir, const std::vector<std::string>& labels,
                       const std::function<std::string(const std::string&)>& name);


} // namespace gt4r::settings
