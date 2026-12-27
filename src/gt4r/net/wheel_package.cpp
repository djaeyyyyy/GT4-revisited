#include "gt4r/net/wheel_package.h"

#include "gt4r/formats/db/car_parts.h"
#include "gt4r/formats/db/mod_wheels.h"
#include "gt4r/race/mod_car_body.h"

#include "base/file.h"
#include "base/log.h"
#include "base/sha256.h"
#include "vfs/mod_archive.h"
#include "vfs/vfs.h"

#include <filesystem>

namespace gt4r::net {

void describe_wheels(gt3r::net::Session& session, gt3r::game::WheelCache& cache, db::SpecDb& db, const gt3r::Vfs& vfs,
                     CarChoice& car) {
    car.wheel.clear();
    car.wheels.clear();
    const auto fitted = car.garage ? car.equipment.part(sim::Equipment::Wheel) : db::kNoPart;
    if (fitted != db::kNoPart) {
        for (const auto& w : db.mod_wheels().wheels())
            if (fitted == db::part_id(u32(db::PartTable::Wheel), w.row)) car.wheel = w.label;
        if (car.wheel.empty()) return; // a fitted disc wheel overrides both axles
    }
    const auto rims = race::mod_car_wheels(db, car.label, car.wheel);
    const auto labels = gt3r::game::wheels_to_share(vfs, car.wheel, rims.front, rims.rear);
    car.wheels = gt3r::game::offer_wheels(session, cache, vfs, labels);
}

bool wants_wheel(db::SpecDb& db, const std::string& label) {
    if (db.mod_wheels().find(label)) return false;
    const auto* labels = db.labels("WHEEL");
    return !labels || !labels->id(label);
}

std::string install_wheel(const gt3r::Vfs& vfs, const std::string& mods, const gt3r::game::WheelOffer& wheel, const std::string& from,
                          ByteSpan blob, const std::function<bool()>& rescan) {
    if (blob.size() != wheel.size || gt3r::sha256_hex(blob) != wheel.hash) return "the wheel differs from its offer";
    std::string why;
    const auto p = gt3r::game::parse_wheel_package(blob, &why);
    if (!p || !gt3r::game::validate_wheel_package(*p, vfs, wheel.label, &why)) return "wheel mod rejected (" + why + ")";
    // Never replace a disabled download or a folder which the player has edited.
    const std::string id = "dl-" + wheel.hash.substr(0, 12);
    std::error_code ec;
    const std::filesystem::path root(std::u8string(mods.begin(), mods.end()));
    if (!gt3r::host_make_dir(mods) || !std::filesystem::create_directory(root / id, ec))
        return "could not create the wheel folder";
    if (!gt3r::game::install_mod_package(*p, wheel.hash, mods, "Wheel " + wheel.label, from, &why)) {
        gt3r::remove_mod_folder(mods, id);
        return "could not save the wheel (" + why + ")";
    }
    if (!rescan()) {
        if (gt3r::remove_mod_folder(mods, id)) rescan();
        return "the wheel did not load";
    }
    LOG_INFO("Online: installed %s's wheel %s in %s", from.c_str(), wheel.label.c_str(), id.c_str());
    return {};
}

} // namespace gt4r::net
