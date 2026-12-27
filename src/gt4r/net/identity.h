#pragma once

// The disc a session is played with, as the other machines see it (docs/specs/net.md "The session's identity").

#include "gt4r/disc/disc.h"
#include "net/protocol.h"

#include <optional>
#include <string>

namespace gt4r::net {

// A release as it shipped by its region's group: "gt4" for the US and Korean releases, "gt4-eu", "gt4-jp", "gt4-cn" and
// "gt4-tw" for the others, "gt4-test" for the online public test, "gt4-spec-ii-1.10" for Gran Turismo 4 Spec II (two groups' releases build the cars
// they share differently). "gt4:<the files' digest>" for any
// other Gran Turismo 4 disc (a modified copy, an unknown release: only the same files meet). Nothing for Prologue: it has
// no online races here. The name is what the refusal messages of both sides call it.
std::optional<gt3r::net::OnlineDisc> online_disc(const DiscInfo& info);

// What the player reads of a session's refusal: the engine's text, but for a copy the relay server calls too old (which
// names no download), texts that name another game, and two of our discs that do not meet (both named).
std::string refusal_text(const std::string& text, bool update_required);

// The name the others see: the player's own, `config.ini` [online] name (its spaces trimmed, at most 16 bytes), never the
// Gran Turismo mode player's. None chosen: a new game's LAN machine name, "Player1".
inline constexpr const char* kDefaultOnlineName = "Player1";
inline constexpr size_t kOnlineNameBytes = 16;
std::string online_name(const std::optional<std::string>& configured);

} // namespace gt4r::net
