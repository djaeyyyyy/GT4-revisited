#pragma once

#include "overlay/overlay.h"

#include <functional>

namespace gt4r::mods {
using gt3r::s64;

// A button an approved script puts on GT Auto's page.
struct GtAutoItem {
    std::string mod, id, label, tooltip;
    std::string icon; // one of the mod's images
};

// What a script answers to its button: a message, or a car to replace the current one with. The game asks the player in its
// own words (both cars, the price, what becomes of the old car).
struct GtAutoRequest {
    std::string message;
    std::string replace_car;
    std::string title; // one of the mod's images: the scene's title
    std::string working_message, done_message;
    s64 cost = 0;
    int paint = 0;
};

class Host final : public gt3r::overlay::Host {
public:
    Host();
    // Offline only. GT Auto's added buttons, in the mods' order, and what the script answers to one of them. A script that fails
    // adds none and asks for nothing.
    bool gtauto_active() const;
    std::vector<GtAutoItem> collect_gtauto_items();
    GtAutoRequest select_gtauto_item(std::string_view mod, std::string_view item, std::string_view car, std::string_view car_name,
                                     s64 credits, const std::function<bool(std::string_view)>& has_car);
};

} // namespace gt4r::mods
