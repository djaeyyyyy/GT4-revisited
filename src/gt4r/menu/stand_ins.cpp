#include "gt4r/menu/stand_ins.h"

#include <array>

namespace gt4r::menu {

namespace {

// What the checks' flows and the tests reach (docs/formats/script.md, "Stand-ins"). One that is reached and stays one is
// added here with why.
constexpr std::array kKnown{
    KnownStandIn{"MGame::setLoadingMode",
                 "Prologue's projects (prologue, quick, prologue_opening) set the program's loading pictures' mode (\"capture\", "
                 "\"default\"); the app shows its own loading, and the call's value is not used"},
    KnownStandIn{"menu::MMemorycardProgress",
                 "Prologue's memcard project's progress bar (setProgress) while a card is written: not written (docs/RULES_AUDIT.md)"},
    KnownStandIn{"MOption.language_for_unit",
                 "arcade's options read the units' language item; ours has the attribute for Japan's program (0x17E6F0) only, and "
                 "whether the other programs' MOption has it is not read"},
    KnownStandIn{"MActivateEvent.can_focus",
                 "a script asks can_focus of an activate event the menus pushed; which script is not traced"},
};

} // namespace

std::span<const KnownStandIn> known_stand_ins() { return {kKnown.data(), kKnown.size()}; }

const KnownStandIn* known_stand_in(const std::string& what) {
    for (const KnownStandIn& k : kKnown) {
        const std::string name = k.name;
        if (name.back() == '*') {
            if (what.compare(0, name.size() - 1, name, 0, name.size() - 1) == 0) return &k;
            continue;
        }
        // The stand-in itself, a member of it or a call of it.
        if (what == name || (what.size() > name.size() && what.compare(0, name.size(), name) == 0 &&
                             (what[name.size()] == '.' || what[name.size()] == '(')))
            return &k;
    }
    return nullptr;
}

} // namespace gt4r::menu
