#pragma once

// The approved Lua mods' options on GT Auto's page (RuntimeConfig::overlays): their buttons, the game's own question before a car
// is replaced, and the workshop scene that replaces it.

#include "formats/tex1.h"

#include <optional>
#include <string>
#include <string_view>

namespace gt4r::mods { class Host; struct GtAutoRequest; }

namespace gt4r::menu {
class Runtime;
struct LiveWidget;
enum class Key;

void gtauto_page(Runtime& rt);
// The scene, a picture at a time, and its keys (true: taken).
void gtauto_tick(Runtime& rt);
bool gtauto_key(Runtime& rt, Key key);
bool gtauto_activate(Runtime& rt, LiveWidget& page, LiveWidget& focus);
// The question for the car driven: both cars, the price and what is not kept.
std::string gtauto_question(Runtime& rt, const gt4r::mods::GtAutoRequest& request);

// A mod's image by its path on the page: this, the mod, a slash and the image's name.
constexpr std::string_view kGtAutoImages = "lua_gtauto/";
std::optional<gt3r::Tex1::Image> gtauto_image(const gt4r::mods::Host* host, std::string_view path);

} // namespace gt4r::menu
