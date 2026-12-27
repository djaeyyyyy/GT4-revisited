#pragma once

// A best lap's replay on the memory card, as the game writes one (GT4MC::FileGT4ReplayBest, "GhostData"): a folder
// <product>B and seven letters holding the data file named like the folder (the race's GhostData: race/race_recording.h
// ghost_recording, scrambled as a replay), its particulars (`thumbnail`: save/replay_particulars.h), icon0.ico (the disc's
// best lap icon with the run's picture in it) and icon.sys.
// docs/formats/save.md "The game's other saves".

#include "gt4r/save/memory_card.h"
#include "gt4r/save/replay_particulars.h"

#include <string>
#include <vector>

namespace gt4r::save {

// Whether a card's folder name is a best lap's (the letter after the product: 'B').
bool is_best_lap_folder(const std::string& folder);

// The disc's icon of a best lap (FileGT4ReplayBest::vf17 0x1D03C0): a license test's, else the best laps' own. A full replay's
// (0x1D0338) is the license test's too, else icon/GT4_Rep_to_race.ico.
const char* best_lap_icon(bool license);

// Writes the folder into `card` (the card's folder); `data`: the GhostData file as the race writes it (not scrambled yet);
// `course_row` is the course's index in COURSE, `picture` the run's 64 x 64 RGBA8 image for the icon (empty keeps the disc's),
// `title` the second line in icon.sys. Replace `over` only after the new folder is complete. `folder` gets its name.
Result write_best_lap(const std::string& card, const std::string& product, const GameSave::Reader& disc, ByteSpan data, const ReplayParticulars& p, size_t course_row,
                      const std::vector<u32>& picture, const std::string& title, const std::string& over, std::string* folder = nullptr);

} // namespace gt4r::save
