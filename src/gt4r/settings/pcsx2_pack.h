#pragma once

// PCSX2 texture packs made into a mod (formats/pcsx2_textures.h in the shared engine): each picture of the pack's replacements/ is
// recognized as one of the textures a pack replaces (settings/texture_files.h) by its name, the name PCSX2 gives that texture,
// or else by PCSX2's dump of the same name, and saved in the mod's textures/ under that texture's key.

#include "gt4r/settings/texture_files.h"

#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace gt3r {
struct ModInfo;
} // namespace gt3r

namespace gt3r::texture_pack {
class Pcsx2Index;
} // namespace gt3r::texture_pack

namespace gt4r::settings {

// The textures of one file into the index, each under the name for_each_texture gives it ("<path>" or "<path>/paint03").
void add_to_pcsx2_index(gt3r::texture_pack::Pcsx2Index& index, const std::string& path, ByteSpan data, const FileReader& read);
// Calls `each` for every texture of such a name (the whole textures behind a picture of part of one).
void textures_named(const std::string& name, const FileReader& read, const std::function<void(const gt3r::texture_pack::FileTexture&)>& each);

// The pack folder a picked folder names: itself (it has replacements/), or the disc's folder in it ("<picked>/SCUS-97328", or
// "<picked>/textures/SCUS-97328": PCSX2's own folder). Empty when none.
std::string pcsx2_pack_folder(const std::string& picked, const std::string& serial);
// The mod's folder name for a pack folder: "pcsx2_" and the folder's name in lower case ("pcsx2_scus_97328").
std::string pcsx2_mod_id(const std::string& pack);

// Whether a PCSX2 pack's pictures (their PCSX2 names and files) are drawn narrow for a TV that stretches the console's picture to
// 16:9: at least 20, and a tenth of those whose disc size the name gives, 4/3 wider in shape than the disc's picture (PNG sizes
// read from the files' headers; of a pack with more than 400 such pictures, 400 spread over the list).
bool squeezed_for_16_9(const std::vector<std::pair<std::string, std::string>>& pictures);
// squeezed_for_16_9 of a mod's PCSX2 pictures. A registered pack's answer is kept in its mod's folder (kSqueezedFile) with
// the list it was found for, so the check reads no picture again until the list changes: on Android each is opened through
// the picked folder's documents provider.
inline constexpr const char* kSqueezedFile = "pcsx2-16x9.txt";
bool mod_squeezed_for_16_9(const gt3r::ModInfo& mod);

struct Pcsx2Conversion {
    bool ok = false;      // a picture converted
    std::string message;  // for the player
};

// Converts the pack folder `pack` into the mod folder `mod_dir` (mod.ini written when it has none, the pictures into textures/,
// pcsx2-import.txt listing the pictures left out and why). `paths`: the files to read (the disc's whose textures a pack replaces).
// `progress` gets 0..1; `cancel` stops it.
Pcsx2Conversion convert_pcsx2_pack(const std::vector<std::string>& paths, const FileReader& read, const std::string& pack, const std::string& mod_dir, const std::string& mod_name,
                                   const std::atomic<bool>* cancel = nullptr, const std::function<void(float)>& progress = {});

} // namespace gt4r::settings
