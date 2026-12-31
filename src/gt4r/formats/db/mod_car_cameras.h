#pragma once

// A mod car's own camera places ([model] camera_<name>, docs/PLAYING.md): the places of a car file's camera table by what they
// show (docs/formats/camera.md "Camera mounts of a car"), as Spec II gives numbers 6, 7 and 18 to other views than the game.

#include <array>
#include <cstddef>
#include <iterator>
#include <optional>

namespace gt4r::db {

struct ModCarCamera {
    std::array<float, 3> pos{0, 0, 0};    // glTF frame (m, origin on ground, front +z)
    std::optional<float> pitch, fov, yaw; // degrees: up, the lens's angle (CameraMount::zoom's), to the right; unset: the body car's
};

struct ModCarCameraPlace {
    const char* name;     // the key after "camera_"
    int place, spec_ii;   // its number in the car's table, on the game's discs and on Spec II's; -1: no such view there
    float pitch, yaw, fov; // for a body car without the place (the discs' usual ones)
    unsigned flags;
    bool steady_view; // Spec II's own three: the car drawn, straight ahead unless the file turns it
};

inline constexpr ModCarCameraPlace kModCarCameras[] = {
    {"driver", 0, 0, 0, 0, 52, 0x5, false},
    {"chase", 1, 1, -8, 0, 40.7f, 0x2, false},
    {"side_left", 3, 3, 6, -165, 52, 0x7, false},
    {"side_right", 4, 4, 6, 164, 52, 0x7, false},
    {"front_bumper", 5, 5, 0, 0, 45, 0x5, false},
    {"bonnet", -1, 6, 1, 0, 60, 0xF, true},
    {"roof", 6, 7, 0, 0, 52, 0xF, true},
    {"roof_ahead", 7, -1, -10, 0, 60, 0x7, false},
    {"roof_back", 8, 8, -8, 180, 60, 0x7, false},
    {"rear_bumper", 9, 9, 0, 180, 45, 0x5, false},
    {"driver_left", 10, 10, -3, -90, 60, 0x5, false},
    {"driver_right", 11, 11, -3, 90, 60, 0x5, false},
    {"wheel_left_ahead", 14, 14, 2, 15, 45, 0x3, false},
    {"wheel_right_ahead", 15, 15, 2, -15, 45, 0x3, false},
    {"wheel_left_back", 16, 16, 2, 165, 45, 0x3, false},
    {"wheel_right_back", 17, 17, 2, -165, 45, 0x3, false},
    {"behind", 18, -1, -13, 25, 60, 0x3, false},
    {"interior", -1, 18, 2, 0, 58, 0xF, true},
    {"ahead", 19, 19, -25, 160, 60, 0x3, false},
};
inline constexpr size_t kModCarCameraCount = std::size(kModCarCameras);
using ModCarCameras = std::array<std::optional<ModCarCamera>, kModCarCameraCount>; // in kModCarCameras' order

} // namespace gt4r::db
