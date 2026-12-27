// The lobby's part for mod cars (docs/specs/net.md "Mod cars"): our mod car travels with its package's hash, size and donor,
// and the package is offered to the session; another player's mod car this disc lacks (its donor a car of this disc) is
// fetched from its owner, checked (net/mod_car_package.h) and installed as a mod of its own, mods/dl-<hash>/; the database is
// read again with it and the car checked as any other.

#include "gt4r/app/online.h"
#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/net/wheel_package.h"
#include "gt4r/net/mod_car_package.h"

#include "base/log.h"
#include "base/sha256.h"
#include "vfs/vfs.h"

#include <map>
#include <memory>

namespace gt4r {

namespace {
struct Made {
    std::string hash;
    std::shared_ptr<const Bytes> blob;
    u32 offered = 0; // the lobby's session it was offered to (Lobby::sessions)
};

std::map<std::string, std::string>& unshared() {
    static std::map<std::string, std::string> m; // by label: why
    return m;
}
} // namespace

std::string online_unshared(const std::string& label) {
    const auto it = unshared().find(label);
    return it == unshared().end() ? std::string() : it->second;
}

void online_mod_cars(App& app, net::Lobby& l) {
    App* a = &app;
    // (set once: they read the database each time, which a package installed replaces)
    if (!l.describe_car)
        l.describe_car = [a, &l, generation = a->mods_generation(), made = std::map<std::string, Made>{}](net::CarChoice& c) mutable {
            if (generation != a->mods_generation()) {
                // The same paths can now hold different pictures, or a missing file may have been repaired.
                made.clear();
                unshared().clear();
                generation = a->mods_generation();
            }
            db::SpecDb* sdb = a->db();
            const db::ModCarDef* def = sdb ? sdb->mod_cars().def(c.label) : nullptr;
            if (!def) {
                c.package.clear(), c.package_size = 0, c.donor.clear();
                return;
            }
            auto it = made.find(def->file);
            if (it == made.end()) {
                std::string why;
                std::optional<Bytes> blob = net::build_package(*sdb, c.label, &why);
                if (!blob) LOG_WARN("Online: mod car %s: no package: %s", c.label.c_str(), why.c_str());
                unshared()[c.label] = blob ? std::string() : why.empty() ? std::string("no package") : why;
                Made m;
                if (blob) m.hash = gt3r::sha256_hex(*blob), m.blob = std::make_shared<const Bytes>(std::move(*blob));
                it = made.emplace(def->file, std::move(m)).first;
            }
            if (Made& m = it->second; m.blob && m.offered != l.sessions()) // (each session: one closed forgets its offers)
                l.session().offer_package(m.hash, m.blob), m.offered = l.sessions();
            c.package = it->second.hash, c.package_size = it->second.blob ? u32(it->second.blob->size()) : 0, c.donor = def->donor; // (no package: its donor alone)
        };
    if (!l.describe_wheels)
        l.describe_wheels = [a, &l, generation = a->mods_generation(), session = l.sessions(), cache = gt3r::game::WheelCache{}]
                            (net::CarChoice& c) mutable {
            if (session != l.sessions() || generation != a->mods_generation()) {
                cache.clear();
                session = l.sessions();
                generation = a->mods_generation();
            }
            if (a->db() && a->vfs()) net::describe_wheels(l.session(), cache, *a->db(), *a->vfs(), c);
        };
    if (!l.wants_wheel)
        l.wants_wheel = [a](const std::string& label) { return a->db() && net::wants_wheel(*a->db(), label); };
    if (!l.on_wheel)
        l.on_wheel = [a](const gt3r::game::WheelOffer& w, const Bytes& blob, const std::string& from) -> std::string {
            if (!a->vfs()) return "no wheel database";
            return net::install_wheel(*a->vfs(), a->mods_dir(), w, from, blob, [&] {
                a->rescan_mods();
                online_setup(*a);
                return a->db() && !net::wants_wheel(*a->db(), w.label);
            });
        };
    if (!l.wants_package)
        l.wants_package = [a](const net::CarChoice& c) {
            db::SpecDb* sdb = a->db();
            const db::Labels* cars = sdb ? sdb->labels("GENERIC_CAR") : nullptr;
            return cars && !cars->id(c.label) && cars->id(c.donor) && !sdb->mod_cars().def(c.donor);
        };
    if (!l.on_package)
        l.on_package = [a](const std::string& hash, const Bytes& blob, const net::CarChoice& c, const std::string& from) -> std::string {
            db::SpecDb* sdb = a->db();
            if (!sdb) return "no car database";
            std::string why;
            const std::optional<gt3r::game::ModPackage> p = net::parse_package(blob, &why);
            if (!p || !net::validate_package(*p, *sdb, c.label, &why)) {
                LOG_WARN("Online: %s's package for %s refused: %s", from.c_str(), c.label.c_str(), why.c_str());
                return "car mod rejected (" + why + ")";
            }
            std::string name = c.label;
            if (const std::optional<db::ModCarDef> d = [&]() -> std::optional<db::ModCarDef> {
                    for (const auto& f : p->files)
                        if (f.path.size() > 4 && f.path.compare(f.path.size() - 4, 4, ".ini") == 0)
                            return db::parse_mod_car(std::string_view(reinterpret_cast<const char*>(f.data.data()), f.data.size()), nullptr);
                    return std::nullopt;
                }())
                name = d->name;
            const std::optional<std::string> dir = gt3r::game::install_mod_package(*p, hash, a->mods_dir(), name, from, &why);
            if (!dir) return "could not save the car mod (" + why + ")";
            LOG_INFO("Online: %s's car %s installed in %s", from.c_str(), c.label.c_str(), dir->c_str());
            a->rescan_mods();
            online_setup(*a); // (the builder of the database read again)
            return {};
        };
}

} // namespace gt4r
