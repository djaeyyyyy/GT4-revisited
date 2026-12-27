#pragma once

#include "gt4r/net/car_choice.h"

#include "game/wheel_package.h"

#include <functional>

namespace gt4r::net {

// A label without an offer still lets a guest use stock wheels for an unshareable fitted rim.
void describe_wheels(gt3r::net::Session& session, gt3r::game::WheelCache& cache, db::SpecDb& db, const gt3r::Vfs& vfs,
                     CarChoice& car);

bool wants_wheel(db::SpecDb& db, const std::string& label);
// Rescan the mods and confirm that the new wheel really loaded. Roll back a failed installation.
std::string install_wheel(const gt3r::Vfs& vfs, const std::string& mods, const gt3r::game::WheelOffer& wheel, const std::string& from,
                          ByteSpan blob, const std::function<bool()>& rescan);

} // namespace gt4r::net
