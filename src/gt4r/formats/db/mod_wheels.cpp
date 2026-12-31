#include "gt4r/formats/db/mod_wheels.h"

#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/model/mdls.h"

#include "base/file.h"
#include "formats/model/wheel_model.h"
#include "vfs/mod_wheels.h"

#include <algorithm>

namespace gt4r::db {

namespace {

constexpr std::string_view kTiles = "image/piece/wheel_mini/", kLogos = "image/gtmode/gtauto/logo/";

constexpr size_t kRimHead = 0x80; // what is_glb_rim (12) and is_mdls (0x80) look at, sizes included

// The first bytes of a rim's file, all its format is told by: a pack can hold hundreds of megabytes of rims, and a rim is
// read when a car wears it. A file that does not open for reading in parts (one of no known size) is read whole; null when
// it cannot be read at all.
std::optional<Bytes> rim_head(const std::string& path) {
    try {
        if (const std::unique_ptr<gt3r::File> file = gt3r::File::open(path))
            return file->read_at(0, size_t(std::min<u64>(file->size(), kRimHead)));
    } catch (const std::exception&) {
    }
    return gt3r::read_host_file(path);
}

// Why a rim cannot be drawn by this game, else empty: a disc rim (the file layer checked it is there), a wheel model set
// (MDLS), or a binary glTF rim (race/car_visual.cpp draws it as the engine loads it). Only a glTF rim can be reshaped.
std::string rim_problem(const std::string& rim, bool shaped) {
    if (rim.empty()) return {};
    if (!gt3r::disc_rim(rim).empty()) return shaped ? "a disc rim cannot be reshaped ([shape]) here; only a glTF rim" : std::string();
    const std::optional<Bytes> head = rim_head(rim);
    if (!head) return "cannot read " + rim;
    if (gt3r::is_glb_rim(*head)) return {};
    if (mdls::is_mdls(*head)) return shaped ? "an MDLS rim cannot be reshaped ([shape]); only a glTF rim" : std::string();
    return rim + " is neither a binary glTF rim nor a Gran Turismo 4 wheel model (MDLS)";
}

} // namespace

ModWheels ModWheels::build(const SpecDb::Reader& read, const Labels* disc_labels, size_t row_size) {
    ModWheels out;
    out.row_size_ = row_size;
    if (row_size == 0) return out;
    for (const gt3r::ModWheelDef& d : gt3r::mod_wheels(read)) {
        ModWheelStatus s{d.mod_id, d.file, d.label, d.error};
        if (s.error.empty() && disc_labels && disc_labels->id(d.label)) s.error = "label " + d.label + " is a wheel of the disc";
        for (const std::string* rim : {&d.model, &d.menu, &d.race})
            if (s.error.empty()) s.error = rim_problem(*rim, d.shape.any());
        if (s.error.empty()) {
            ModWheel w;
            w.label = d.label, w.mod = d.mod_id, w.brand = d.brand, w.picture = d.picture, w.brand_logo = d.brand_logo, w.for_sale = d.for_sale;
            w.race_texture = d.race_texture;
            w.race_blur = d.race_blur;
            w.disc_rim = gt3r::disc_rim(d.menu_file());
            w.row = mod_row_id(d.label, "WHEEL", 0);
            if (std::any_of(out.wheels_.begin(), out.wheels_.end(), [&](const ModWheel& o) { return o.row == w.row; }))
                s.error = "its row id is another mod wheel's: rename it";
            else out.wheels_.push_back(std::move(w));
        }
        out.statuses_.push_back(std::move(s));
    }
    std::sort(out.wheels_.begin(), out.wheels_.end(), [](const ModWheel& a, const ModWheel& b) { return a.label < b.label; });
    return out;
}

const ModWheel* ModWheels::find(std::string_view label) const {
    for (const ModWheel& w : wheels_)
        if (w.label == label) return &w;
    return nullptr;
}

void ModWheels::extend(const std::string& table, Table& t) const {
    if (table != "WHEEL" || wheels_.empty() || t.row_size() != row_size_) return;
    std::vector<std::pair<u32, Bytes>> rows;
    for (const ModWheel& w : wheels_)
        if (t.row(w.row).empty()) rows.emplace_back(w.row, Bytes(row_size_, 0));
    if (!rows.empty()) t.add_rows(std::move(rows));
}

void ModWheels::extend(const std::string& table, Labels& l) const {
    if (table != "WHEEL") return;
    for (const ModWheel& w : wheels_)
        if (!l.id(w.label) && !l.label(w.row)) l.entries.emplace_back(w.label, w.row);
}

std::optional<ModPicture> ModWheels::picture(std::string_view path) const {
    while (!path.empty() && path[0] == '/') path.remove_prefix(1);
    if (path.substr(0, kLogos.size()) == kLogos && path.size() > kLogos.size() + 4 && path.substr(path.size() - 4) == ".png") {
        const std::string key(path.substr(kLogos.size(), path.size() - kLogos.size() - 4));
        for (const ModWheel& w : wheels_)
            if (!w.brand_logo.empty() && gt3r::wheel_brand_key(w.brand) == key) return ModPicture{std::string(), w.brand_logo};
        return std::nullopt;
    }
    if (path.substr(0, kTiles.size()) != kTiles || path.size() < kTiles.size() + 5 || path.substr(path.size() - 4) != ".png") return std::nullopt;
    const ModWheel* w = find(path.substr(kTiles.size(), path.size() - kTiles.size() - 4));
    if (!w || (w->picture.empty() && w->disc_rim.empty())) return std::nullopt;
    return ModPicture{w->disc_rim.empty() ? std::string() : std::string(kTiles) + w->disc_rim + ".png", w->picture};
}

} // namespace gt4r::db
