#pragma once

// Mod wheels: rims the mods sell at Gran Turismo mode's wheel shop, mods/<id>/wheels/*.ini in GT3 Revisited's format
// (vfs/mod_wheels.h; docs/PLAYING.md "Mod wheels"). The file layer (gt3r::Vfs, its wheel folders set to this game's:
// wheel/lod/<label> the races' rim, wheel/menu/<label> the showroom's) serves each loaded wheel's rims under its label, so
// everything that fits a wheel by its WHEEL row's label (the shop's try-on, the garage, races, replays) draws it.
//
// What the database adds: a WHEEL row for each wheel (the disc's rows are three zero bytes; every wheel costs what the shop's
// script says, Cr. 500), its id from the label (mod_row_id: a save keeps a fitted wheel by its code), and the wheel's tile,
// image/piece/wheel_mini/<label>.png: the mod's picture, else the disc rim's own tile (else the menus draw one from the rim's
// face, app/wheel_icon.h), and a new brand's logo, image/gtmode/gtauto/logo/<brand key>.png. The menus put the wheels for sale
// on their brand's list of the wheel shop (menu/mod_wheel_lists.cpp): a wheel maker's of the disc, else a maker of their own
// added to the makers' page, as GT3 Revisited's shop does.
//
// A rim is a rim of the disc ("disc:<rim>"), a wheel model set of this game's (MDLS) or a binary glTF rim (race/car_visual.cpp
// draws it as the engine loads it); only a glTF rim can be reshaped ([shape]).

#include "gt4r/formats/db/specdb.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gt4r::db {

struct ModWheel {
    std::string label, mod, brand;
    std::string picture;  // host path of the mod's tile (empty: none)
    std::string brand_logo; // host path of the brand's logo ([brand] logo; empty: none)
    std::string disc_rim; // the disc rim it is drawn from ("disc:<rim>"), else empty
    bool for_sale = true;
    bool race_texture = false; // [wheel] race_texture: its .glb showroom rim, up close in races, with the race rim's colors
    std::string race_blur;     // [wheel] race_blur: host path of the .glb race rim drawn while the wheel turns (empty: none)
    u32 row = 0; // its WHEEL row id
};

struct ModWheelStatus {
    std::string mod, file, label;
    std::string error; // empty: loaded
    bool loaded() const { return error.empty(); }
};

class ModWheels {
public:
    // The wheels of the reader's list (gt3r::Vfs::kModWheelsList). `disc_labels`: the disc's WHEEL labels, which a mod's
    // cannot take; `row_size` the table's.
    static ModWheels build(const SpecDb::Reader& read, const Labels* disc_labels, size_t row_size);

    const std::vector<ModWheel>& wheels() const { return wheels_; } // the loaded ones, by label
    const ModWheel* find(std::string_view label) const;
    const std::vector<ModWheelStatus>& statuses() const { return statuses_; } // every file's
    bool empty() const { return wheels_.empty(); }

    // Their rows and labels in the disc's WHEEL table (any other table: unchanged).
    void extend(const std::string& table, Table& t) const;
    void extend(const std::string& table, Labels& l) const;
    // A wheel's tile the menus ask for, "image/piece/wheel_mini/<label>.png": the mod's PNG and the disc's tile of its rim; a
    // brand's logo, "image/gtmode/gtauto/logo/<brand key>.png" (gt3r::wheel_brand_key): the first [brand] logo of its wheels.
    std::optional<ModPicture> picture(std::string_view path) const;

private:
    std::vector<ModWheel> wheels_;
    std::vector<ModWheelStatus> statuses_;
    size_t row_size_ = 0;
};

} // namespace gt4r::db
