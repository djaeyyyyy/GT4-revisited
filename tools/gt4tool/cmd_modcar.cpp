// gt4tool modcar <disc> <folder> [disc:<label> ...]: the mod cars of a mods folder (or of one mod) as the game loads them,
// each with what is wrong in its file, and the figures the race builds of it next to the disc cars named.

#include "gt4r/disc/disc.h"
#include "gt4r/formats/db/mod_equipment.h"
#include "gt4r/formats/db/shop_parts.h"
#include "gt4r/sim/car_spec.h"

#include "base/file.h"
#include "vfs/vfs.h"

#include <cstdio>
#include <string>
#include <vector>

namespace gt4r::tool {

namespace {

// Show what the garage and shop will actually read after donor selection,
// omissions and price overrides. A tire pair has one name and one price.
const char* part_name(int type, int category) {
    const char* name = nullptr;
    for (const auto& part : db::kTuneParts)
        if (part.type == type && part.category == category) name = part.item; // GT4 names follow the aliases
    for (const auto& part : db::kShopExtras)
        if (part.type == type && part.category == category) name = part.item;
    return name;
}

void equipment(db::SpecDb& sdb, const std::string& label) {
    const auto car = db::car_parts(sdb, label);
    if (!car) return;
    std::string stock, shop;
    for (int type = 1; type <= 25; ++type) {
        const int at = db::kTypes[type].category_at;
        const auto row = db::part_row(sdb, car->parts[size_t(type - 1)]);
        if (at < 0 || size_t(at) >= row.size()) continue;
        if (const auto* item = part_name(type, row[size_t(at)])) {
            if (!stock.empty()) stock += ", ";
            stock += item;
        }
    }
    for (const auto& fit : db::car_fits(sdb, car->car_id)) {
        const auto* item = part_name(fit.type(), fit.rest[0]);
        if (!item) continue;
        const auto& field = db::kTypes[fit.type()];
        const auto row = db::part_row(sdb, db::PartId(fit.code));
        if (!shop.empty()) shop += ", ";
        shop += item;
        if (field.price_at < 0 || row.size() < size_t(field.price_at + field.price_bytes)) continue;
        const auto offset = size_t(field.price_at);
        shop += " (" + std::to_string(field.price_bytes == 4 ? rd32(row, offset) : rd16(row, offset)) + ")";
    }
    std::printf("  stock upgrades = %s\n  shop (credits) = %s\n", stock.empty() ? "none" : stock.c_str(), shop.empty() ? "none" : shop.c_str());
}

void figures(db::SpecDb& sdb, const sim::Program& program, const std::string& label, const std::string& name) {
    sim::Equipment eq;
    if (!sim::stock_car(sdb, program, label, eq)) return void(std::printf("  %-32s not built\n", label.c_str()));
    sim::Spec s;
    sim::build_spec(sdb, program, eq, 0, s);
    const sim::SpecFigures f = sim::spec_figures(s);
    std::printf("  %-32s %-28s %5d kg %6.1f PS @ %5d  %5.1f kgfm @ %5d  limit %5d  %d gears  tires %.3f / %.3f m\n", label.c_str(), name.c_str(), s.weight_kg(),
                double(f.ps), f.power_rpm, double(f.kgfm), f.torque_rpm, f.rev_limit_rpm, s.gears(), double(f.tire_radius[0]), double(f.tire_radius[1]));
    // How it breathes as sold (the menus' getAspiration): its turbine row's boost, else the car's supercharger flag.
    const std::optional<db::CarParts> p = db::car_parts(sdb, label);
    const ByteSpan t = p ? db::part_row(sdb, p->part(db::PartTable::TurbineKit)) : ByteSpan();
    if (t.size() > 0x0B && t[9]) std::printf("  %-32s turbo, %.1f bar, first stage at %d rpm\n", "", t[9] * 0.1, t[0x0B] * 100);
    else std::printf("  %-32s %s\n", "", p && p->car_row.size() > 0x17 && p->car_row[0x17] ? "supercharger" : "naturally aspirated");
}

} // namespace

int cmd_modcar(Disc& disc, const std::vector<std::string>& args) {
    // The car files: <folder>/cars/*.ini, else <folder>/<mod>/cars/*.ini.
    std::string list;
    std::string root = args[0];
    while (root.size() > 1 && (root.back() == '/' || root.back() == '\\')) root.pop_back();
    auto add_mod = [&](const std::string& dir, const std::string& id) {
        for (const std::string& f : gt3r::list_host_dir(dir + "/cars"))
            if (f.size() > 4 && f.compare(f.size() - 4, 4, ".ini") == 0) list += id + "\t" + dir + "/cars/" + f + "\n";
    };
    add_mod(root, root.substr(root.find_last_of("/\\") + 1));
    if (list.empty())
        for (const std::string& m : gt3r::list_host_dir(root)) add_mod(root + "/" + m, m);
    gt3r::Volume* vol = &disc.volume();
    db::SpecDb sdb(
        [vol, list](const std::string& path) -> std::optional<Bytes> {
            if (path == "mods/.cars") return Bytes(list.begin(), list.end());
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        },
        [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    const db::ModCars& mods = sdb.mod_cars();
    if (mods.empty()) std::printf("no car files under %s\n", root.c_str());
    const sim::Program program = sim::Program::load(disc);
    int bad = 0;
    for (const db::ModCarStatus& s : mods.statuses()) {
        std::printf("%s (%s, %s)\n", s.label.c_str(), s.mod.c_str(), s.file.c_str());
        for (const std::string& w : s.warnings) std::printf("  warning: %s\n", w.c_str());
        if (!s.loaded()) {
            std::printf("  not loaded: %s\n", s.error.c_str());
            ++bad;
            continue;
        }
        std::printf("  donor %s\n", s.donor.c_str());
        figures(sdb, program, s.label, s.name);
        figures(sdb, program, s.donor, "(its donor)");
        equipment(sdb, s.label);
    }
    for (size_t i = 1; i < args.size(); ++i)
        if (args[i].rfind("disc:", 0) == 0) figures(sdb, program, args[i].substr(5), "");
    return bad ? 1 : 0;
}

} // namespace gt4r::tool
