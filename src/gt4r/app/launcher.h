#pragma once

// A launcher that installs and updates the game from its releases (docs/BUILDING.md "Launchers"): it starts the game with
// RECOMPLAUNCHER=1 and names the folder it keeps for the game in RECOMPLAUNCHER_DATA.

#include <string>
#include <string_view>

namespace gt4r {

// RECOMPLAUNCHER's value says a launcher started the game.
inline bool launcher_flag(const char* value) { return value && std::string_view(value) == "1"; }

// The data folder named by the environment, without its separator added: GT4R_DATA_DIR, else RECOMPLAUNCHER_DATA ("": none,
// the program's folder or the system's per-user one then).
inline std::string named_data_dir(const char* gt4r_data_dir, const char* launcher_data) {
    if (gt4r_data_dir && *gt4r_data_dir) return gt4r_data_dir;
    if (launcher_data && *launcher_data) return launcher_data;
    return {};
}

} // namespace gt4r
