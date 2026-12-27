#pragma once

#include "gt4r/disc/archive_image.h"

#include <vector>

namespace gt4r {

// The online public test (SCUS-97436) keeps the retail release's sound files in other folders (docs/FORMATS.md "The
// online public test"). Its files are presented at the retail paths, so the readers and mods find them where they find
// the retail disc's:
//
//   sound_gt/sound/se.inf   sound/gt4se.inf
//   sound_gt/sound/...      sound/...         the banks, the volume table, the wind
//   carsound/...            sound/...         engine/, normal0..3/, turbo0..3/
//   sound_gt/ads/...        bgm/...           the streamed music
//   sound_gt/spu/...        music/...         the sequenced music (mid.inf as the retail Japanese disc names it)
//
// A disc that has a `sound/` folder is left as it is. Returns how many files moved.
size_t present_retail_paths(std::vector<ImageFile>& files);

} // namespace gt4r
