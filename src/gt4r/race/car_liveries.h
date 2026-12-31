#pragma once

// Liveries on GT4's cars (the engine's race/custom_paints.h): a mod's livery folder names a car by its label
// (`model = <car label>`) and one of the car's paints (`paint = N`, its place in the car's list of paints), and
// holds pictures keyed by the car's textures in that paint (the texture dump's car/.../paintNN). A car's paint
// choice past its own paints is one of its liveries: the paint the livery names, with the pictures over it on
// every level of detail. A colour (`color = #RRGGBB` without pictures, or under a livery's pictures) is the paint
// it names, or the car's nearest in colour, with that paint's majority colour made the new one (computed_pat).

#include "gt4r/formats/db/specdb.h"
#include "gt4r/race/mod_car_body.h"

#include "formats/texture_pack.h"
#include "race/custom_paints.h"
#include "scene/model.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gt3r {
class Vfs;
}

namespace gt4r::race {

// The enabled mods' liveries, each car's paints listed from the database (their chips' colours).
std::shared_ptr<gt3r::race::CustomPaints> load_car_liveries(db::SpecDb& db, const gt3r::Vfs& vfs);

// A colour of a mod's for a car: drawn as the paint `finish` (its finish, and its other colours of a paint of two
// or more) with the paint's majority colour made `rgb`.
struct ComputedColour {
    u32 rgb = 0;                     // bytes R, G, B
    int finish = 0;                  // its place in the car's list of paints
    std::vector<u32> paints;         // the car's paints' Pat0 numbers (car_paints)
    std::vector<u32> paint_rgb;      // their colours (their chips' first, bytes R, G, B)
    std::vector<u32> finish_colours; // the colours of paint `finish`'s chip, the majority one among them recoloured
    bool operator==(const ComputedColour&) const = default;
};
// A car's paint file (Pat0) with paint `paints[finish]`'s patches recoloured. A paint's patches rewrite the model
// set's palette colours (bytes R, G, B and an alpha of at most 0x80); those that differ between the car's paints are
// the paint's. Each is taken to the paint colour of the finish paint it is nearest (`finish_colours`); those of the
// colour most of them are nearest take the new colour, from a fit of each over the car's paints (each palette colour
// as a shade of its paint's colour plus a grey highlight, the engine's gtm1::computed_paint_texels). The rest, the
// alpha bytes and the patches that are not colours stay the finish paint's.
Bytes computed_pat(ByteSpan pat, const ComputedColour& c);

// What a car's paint choice `pick` draws: its Pat0 paint number, and a livery's pictures or a colour when `pick` is
// past the car's own paints (null: none). A choice past both wraps around the car's own paints.
struct CarPaint {
    u32 paint = 0;
    int index = 0; // the place of `paint` in the car's list (a mod car's own body takes this)
    std::shared_ptr<const gt3r::texture_pack::Pack> livery;
    std::shared_ptr<const ComputedColour> computed; // paint `paint` recoloured (computed_pat)
};
CarPaint car_paint(db::SpecDb& db, const std::string& label, u32 pick);
// The paint index here of a colour another player's car wears (bytes R, G, B on its paint `finish`, its place in the car's
// list): an installed colour's, or one added for the session (the engine's received_paint, the car's paints made known
// first). -1 when the car has no paints here or `finish` is not one of them.
int received_colour(db::SpecDb& db, const std::string& label, u32 rgb, int finish);

// A mod car's body of its own (mod_car_body.h) in the choice's colour: its paint materials take it.
void colour_mod_body(std::optional<ModCarBody>& body, const CarPaint& paint);

// Explicit swatch on a livery, independent of the underlying paint and any body recoloring.
std::optional<std::array<u32, 4>> livery_chip(const gt3r::race::CustomPaint& paint);

// A car's installed liveries, in the order its color lists show them after its own paints (paint choice own count + k).
std::vector<const gt3r::race::CustomPaint*> listed_liveries(db::SpecDb& db, const std::string& label);

// The livery of a paint choice (null: one of the car's own paints, or past the liveries).
const gt3r::race::CustomPaint* livery_of_pick(db::SpecDb& db, const std::string& label, int pick);
// A paint choice by name, in any case: one of the car's own paints (`own`, their names in order), an installed livery's name,
// or its folder's; -1 without one. And the name an event's file keeps a livery's choice by, which stays its own when other
// liveries come and go ("": no livery, or none that a list of `car:paint` can hold).
int pick_named(const std::string& label, const std::vector<std::string>& own, const std::string& name);
std::string livery_pick_name(const std::string& label, const std::vector<std::string>& own, int pick);

// Arcade's color page leaves a car's last paint out when the car table says so (GENERIC_CAR +0x12 bit 2) and lists the car's
// liveries right after the paints it shows. The paint choice of a place on that page, and the place of a paint choice (both
// unchanged for the paints themselves).
int paints_shown(db::SpecDb& db, const std::string& label);
int pick_of_place(db::SpecDb& db, const std::string& label, int place);
int place_of_pick(db::SpecDb& db, const std::string& label, int pick);

// The textures a livery for a car (its label, any case) can cover in paint `index` (its place in the car's list), by key, as
// the texture dump keys them: those of its race and showroom models in that paint, and their textures no paint changes. A
// mod car with a body of its own: its .glb files' images as they decode (the engine's glb_livery_textures), in its [paints]
// color; one on its body car's model: that model's. Empty when the car, a model of it or the paint is not here. `read`: a
// file of the disc by its path.
std::map<u64, gt3r::scene::Texture> car_livery_textures(db::SpecDb& db, const std::function<std::optional<Bytes>(const std::string&)>& read,
                                                        const std::string& label, int index);

} // namespace gt4r::race
