#pragma once

// The stand-ins (script::Stub) the menus are known to reach: names of the program's that nothing here provides yet, each
// with why it may stay one. Under script::StubMode::Fail (GT4R_STUBS=fail, the checks) any other stand-in reached stops
// the script, so a flow that runs clean took no step the program's own classes did not answer
// (docs/formats/script.md, "Stand-ins").

#include <span>
#include <string>

namespace gt4r::menu {

struct KnownStandIn {
    const char* name; // as script::Vm::stub_uses counts it; a name ending in '*' covers every name it begins
    const char* why;
};

std::span<const KnownStandIn> known_stand_ins();
// The entry that covers `what` (a stand-in's name, its member's, its call's: "X", "X.y", "X()"); null when none does.
const KnownStandIn* known_stand_in(const std::string& what);

} // namespace gt4r::menu
