#pragma once

// Finding a lobby on the local network (docs/specs/net.md "Finding a lobby"): the shared engine's (its net/discovery.h), with this
// game's own questions and ports.

#include "net/discovery.h"

namespace gt4r::net {

constexpr u16 kLanPort = 47634; // the session's (the shared engine's games use 47630)
inline constexpr gt3r::net::DiscoveryWire kLanWire{{'G', 'T', '4', 'L'}, 47640};

} // namespace gt4r::net
