#include "gt4r/net/mod_car_package.h"

#include "gt4r/formats/db/mod_cars.h"

#include "base/config.h"
#include "formats/model/gltf.h"
#include "formats/png_reader.h"
#include "net/protocol.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <set>

namespace gt4r::net {

namespace {

bool fail(std::string* error, const std::string& m) {
    if (error) *error = m;
    return false;
}

std::string lower_ext(const std::string& p) {
    const size_t dot = p.rfind('.');
    std::string e = dot == std::string::npos ? std::string() : p.substr(dot + 1);
    for (char& c : e) c = char(std::tolower(static_cast<unsigned char>(c)));
    return e;
}

// The files of a car file a package carries, as written (paths from the mod's folder): its pictures and its bodies of its own.
std::vector<std::string> named_files(const db::ModCarDef& d) {
    std::vector<std::string> out;
    for (const std::string* s : {&d.thumb, &d.picture, &d.logo, &d.tire, &d.tire_blur, &d.tire_front, &d.tire_rear, &d.tire_blur_front,
                                 &d.tire_blur_rear, &d.model_file, &d.model_menu, &d.model_race, &d.model_time[0], &d.model_time[1], &d.model_time[2]})
        if (!s->empty() && std::find(out.begin(), out.end(), *s) == out.end()) out.push_back(*s);
    return out;
}

// A car file's tire pictures, both axles' and each axle's own, still and turning.
std::array<const std::string*, 6> tire_files(const db::ModCarDef& d) {
    return {&d.tire, &d.tire_blur, &d.tire_front, &d.tire_rear, &d.tire_blur_front, &d.tire_blur_rear};
}

// The files a car file names, as a package can carry them: the tire pictures PNG, and no two names that differ only in
// case (a package holds each path once, ignoring case; on a disk that ignores case they are one file, on another two).
bool named_paths(const db::ModCarDef& d, std::string* error) {
    for (const std::string* file : tire_files(d))
        if (!file->empty() && lower_ext(*file) != "png") return fail(error, "the tire picture '" + *file + "' must be a .png file");
    std::map<std::string, std::string> by_lower;
    for (const std::string& f : named_files(d))
        if (const auto [it, fresh] = by_lower.try_emplace(gt3r::to_lower(f), f); !fresh)
            return fail(error, "it names '" + it->second + "' and '" + f + "', which differ only in case");
    return true;
}

// The same limits on either end of a transfer, including the engine's per-file byte limits.
bool package_file(const std::string& path, size_t size, const std::string& label, std::string* error) {
    if (!gt3r::game::safe_package_path(path)) return fail(error, "unsafe path '" + path + "'");
    const std::string ext = lower_ext(path);
    if (ext == "ini") {
        if (path != "cars/" + label + ".ini") return fail(error, "unexpected car file '" + path + "'");
        if (size > (64u << 10)) return fail(error, "definition too large");
    } else if (ext == "png") {
        if (size > (4u << 20)) return fail(error, path + " is larger than 4 MB");
    } else if (ext != "glb") return fail(error, "file type not allowed: " + path);
    return true;
}

template <class T> bool in_range(const std::optional<T>& v, double lo, double hi) { return !v || (double(*v) >= lo && double(*v) <= hi); }

std::optional<db::ModCarDef> definition(const gt3r::game::ModPackage& p, std::string* error) {
    const gt3r::game::ModPackage::File* ini = nullptr;
    for (const gt3r::game::ModPackage::File& f : p.files)
        if (lower_ext(f.path) == "ini") {
            if (ini) {
                fail(error, "two car files");
                return std::nullopt;
            }
            ini = &f;
        }
    if (!ini) {
        fail(error, "no car file");
        return std::nullopt;
    }
    std::string why;
    std::optional<db::ModCarDef> d = db::parse_mod_car(std::string_view(reinterpret_cast<const char*>(ini->data.data()), ini->data.size()), &why);
    if (!d) fail(error, "its car file: " + why);
    else if (ini->path != "cars/" + d->label + ".ini") {
        fail(error, "its car file is not cars/" + d->label + ".ini");
        return std::nullopt;
    }
    return d;
}

} // namespace

std::optional<Bytes> build_package(db::SpecDb& db, const std::string& label, std::string* error) {
    const db::ModCarDef* d = db.mod_cars().def(label);
    if (!d) {
        fail(error, label + " is not a mod car");
        return std::nullopt;
    }
    if (!d->records.empty()) { // (its rows and models are a disc's: they stay with the player who owns it)
        fail(error, label + " is a car exported from a disc: it is not sent");
        return std::nullopt;
    }
    if (!named_paths(*d, error)) return std::nullopt;
    const std::string root = d->folder();
    gt3r::game::ModPackage p;
    p.label = label;
    const std::string car = "cars/" + label + ".ini";
    if (!p.add_file(car, d->file, error) || !package_file(car, p.files.back().data.size(), label, error)) return std::nullopt;
    for (const std::string& f : named_files(*d)) {
        if (!gt3r::game::safe_package_path(f)) {
            fail(error, "the file '" + f + "' is not one a package can hold");
            return std::nullopt;
        }
        if (!p.add_file(f, root + f, error) || !package_file(f, p.files.back().data.size(), label, error)) return std::nullopt;
        const std::array<const std::string*, 6> tires = tire_files(*d);
        if (std::any_of(tires.begin(), tires.end(), [&](const std::string* t) { return *t == f; })) {
            try {
                db::decode_tire_picture(p.files.back().data);
            } catch (const std::exception& e) {
                fail(error, f + ": " + e.what());
                return std::nullopt;
            }
        }
    }
    return gt3r::game::serialize_mod_package(std::move(p));
}

std::optional<gt3r::game::ModPackage> parse_package(ByteSpan blob, std::string* error) {
    // GT3PKG1. GT4's six body keys, three dealer pictures, six tire pictures (both axles' and each axle's own, still and
    // turning) and car file can exceed the shared engine reader's limit. The wire format and byte limits are the same.
    constexpr size_t kMaxFiles = 1 + 6 + 3 + 6;
    auto bad = [&](const std::string& why) -> std::optional<gt3r::game::ModPackage> {
        fail(error, "package: " + why);
        return std::nullopt;
    };
    if (blob.size() > gt3r::game::kMaxPackageBytes) return bad("too large");
    if (blob.size() < 10 || std::memcmp(blob.data(), "GT3PKG1", 8) != 0) return bad("not a car package");
    gt3r::net::Reader r(blob.subspan(8));
    gt3r::game::ModPackage p;
    p.label = r.str();
    const size_t count = r.u8_();
    if (!r.ok() || !count || count > kMaxFiles) return bad("bad file count");
    std::set<std::string> paths;
    bool car = false;
    for (size_t i = 0; i < count; ++i) {
        const std::string path = r.str();
        const u32 size = r.u32_();
        if (!r.ok() || size > r.remaining()) return bad("truncated");
        if (!package_file(path, size, p.label, error)) return std::nullopt;
        if (!paths.insert(gt3r::to_lower(path)).second) return bad("duplicate path '" + path + "'");
        if (lower_ext(path) == "ini") car = true;
        const ByteSpan data = r.bytes(size);
        p.files.push_back({path, Bytes(data.begin(), data.end())});
    }
    if (!r.at_end()) return bad("trailing data");
    if (!car) return bad("no car file");
    return p;
}

std::string package_donor(const gt3r::game::ModPackage& p) {
    const std::optional<db::ModCarDef> d = definition(p, nullptr);
    return d ? d->donor : std::string();
}

bool validate_package(const gt3r::game::ModPackage& p, db::SpecDb& db, const std::string& expected_label, std::string* error) {
    if (p.label != expected_label) return fail(error, "the package is " + p.label + "'s, not " + expected_label + "'s");
    const std::optional<db::ModCarDef> d = definition(p, error);
    if (!d) return false;
    if (d->label != p.label) return fail(error, "its car file names " + d->label);
    if (!named_paths(*d, error)) return false;
    if (!d->records.empty()) return fail(error, "it is a car exported from a disc");
    const db::Labels* cars = db.labels("GENERIC_CAR");
    if (!cars || !cars->id(d->donor) || db.mod_cars().def(d->donor)) return fail(error, "its donor " + d->donor + " is not a car of this disc");
    if (!d->engine_fits_donor.empty() && (!cars->id(d->engine_fits_donor) || db.mod_cars().def(d->engine_fits_donor)))
        return fail(error, "its engine_fits_donor " + d->engine_fits_donor + " is not a car of this disc");
    auto near_car = [](const std::array<float, 3>& p) { return std::all_of(p.begin(), p.end(), [](float v) { return std::fabs(v) <= 10; }); };
    // Values a car can have (a file is written by hand; these bound what the race is given).
    const std::pair<bool, const char*> ranges[] = {
        {in_range(d->weight_kg, 300, 5000), "weight"},
        {in_range(d->length_mm, 2000, 7000) && in_range(d->width_mm, 1200, 2700) && in_range(d->height_mm, 800, 2600), "dimensions"},
        {in_range(d->wheelbase_mm, 1500, 4500) && in_range(d->front_track_mm, 1000, 2400) && in_range(d->rear_track_mm, 1000, 2400), "wheelbase or track"},
        {in_range(d->front_weight_pct, 20, 80), "weight distribution"},
        {in_range(d->cd, 0.1, 1.5) && in_range(d->frontal_area_m2, 0.8, 6.0), "aerodynamics"},
        {in_range(d->ride_height_mm, 30, 400), "ride height"},
        {in_range(d->power_kw, 1, 1500) && in_range(d->torque_nm, 1, 3000) && in_range(d->rated_kw, 1, 1500), "power or torque"},
        {in_range(d->max_rpm, 1000, 25000) && in_range(d->idle_rpm, 0, 3000), "engine speed"},
        {in_range(d->output_pct, 50, 200), "output factor"},
        {in_range(d->front_torque_pct, 0, 100), "torque split"},
        {in_range(d->final_drive, 1, 15) && in_range(d->reverse, 0.5, 8), "final drive"},
        {in_range(d->grip_pct, 50, 150), "tire grip"},
        {d->pokes.size() <= 64, "raw values"},
        {std::fabs(d->model_lower_mm) <= 500, "body offset"},
        {d->materials.size() <= 64, "material settings"},
        {!d->wing || (near_car(d->wing->pos) && d->wing->width <= 5), "wing mount"},
        {std::all_of(d->exhausts.begin(), d->exhausts.end(), [&](const auto& e) { return near_car(e.pos); }), "exhaust"},
    };
    for (const auto& [ok, what] : ranges)
        if (!ok) return fail(error, std::string("its ") + what + " is not a car's");
    for (float g : d->gears)
        if (!(g >= 0.2f && g <= 20.0f)) return fail(error, "its gears are not a car's");
    for (const auto& [rpm, nm] : d->curve)
        if (!(rpm >= 0 && rpm <= 25000 && nm >= 0 && nm <= 3000)) return fail(error, "its torque curve is not a car's");
    // Its other files: exactly the ones it names.
    std::set<std::string> named;
    for (const std::string& f : named_files(*d)) {
        if (!gt3r::game::safe_package_path(f)) return fail(error, "it names the file '" + f + "'");
        named.insert(f);
    }
    std::set<std::string> held;
    for (const gt3r::game::ModPackage::File& f : p.files) {
        const std::string e = lower_ext(f.path);
        if (e == "ini") continue;
        if (!named.count(f.path)) return fail(error, "it holds the file '" + f.path + "' it does not name");
        if (e == "png") {
            const std::optional<std::pair<u32, u32>> size = gt3r::png_size(f.data);
            if (!size || size->first == 0 || size->second == 0 || size->first > 2048 || size->second > 2048) return fail(error, f.path + " is not a picture of at most 2048 a side");
            try {
                gt3r::decode_png(f.data, 2048);
            } catch (const std::exception& ex) {
                return fail(error, f.path + ": " + ex.what());
            }
        } else if (e == "glb") {
            // A body: one the loader reads whole, its pictures at most 2048 a side.
            try {
                gt3r::GlbOptions o;
                o.max_texture_dim = 2048;
                if (gt3r::load_glb(f.data, o).meshes.empty()) return fail(error, f.path + " has nothing to draw");
                const std::vector<std::string> layers = gt3r::glb_layers(f.data);
                if (std::find(layers.begin(), layers.end(), "wing_body") != layers.end()) { // (the body with a wing fitted)
                    o.layer = "wing_body";
                    if (gt3r::load_glb(f.data, o).meshes.empty()) return fail(error, f.path + "'s wing_body has nothing to draw");
                }
            } catch (const std::exception& ex) {
                return fail(error, f.path + ": " + ex.what());
            }
        } else {
            return fail(error, "it holds the file '" + f.path + "'");
        }
        held.insert(f.path);
    }
    if (held != named) return fail(error, "files it names are missing");
    return true;
}

} // namespace gt4r::net
