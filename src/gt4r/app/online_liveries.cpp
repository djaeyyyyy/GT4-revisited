// The lobby's part for liveries (docs/specs/net.md "Liveries"): our car's livery travels as its package's hash and size, the
// package offered to the session (only what was painted: the engine's game/livery_package.h, against this disc's textures of
// the car, race/car_liveries.h); another player's livery this machine lacks is fetched as Settings' "Other players'
// liveries" says ([online] liveries = show | ask | off), checked against the car here (a mod car's once the car is installed)
// and installed with the mods' liveries (mods/downloaded_liveries/liveries/dl-<hash>/). Until then, or when refused, the car
// shows the livery's paint. A colour of a mod's (one alone, or under a livery's pictures) travels as its bytes R, G, B on its
// finish, and each machine draws it from the car's own paints (race::received_colour): no file.

#include "gt4r/app/online.h"
#include "gt4r/race/car_liveries.h"
#include "gt4r/race/car_spec.h"

#include "base/config.h"
#include "base/log.h"
#include "base/sha256.h"
#include "game/livery_package.h"
#include "vfs/vfs.h"

#include <map>
#include <memory>

namespace gt4r {

namespace {

// Our liveries' packages, by livery id: built once.
struct OwnLivery {
    std::string hash, why; // `why`: it cannot be shared
    std::shared_ptr<const Bytes> blob;
    u32 offered = 0; // the lobby's session it was offered to (Lobby::sessions)
};
std::map<std::string, OwnLivery>& own_liveries() {
    static std::map<std::string, OwnLivery> m;
    return m;
}

gt3r::game::LiveryTexturesOf textures_of(App& app) {
    db::SpecDb* db = app.db();
    gt3r::Vfs* vfs = app.vfs();
    return [db, vfs](const std::string& label, int paint) {
        if (!db || !vfs) return std::map<u64, gt3r::scene::Texture>{};
        return race::car_livery_textures(*db, [vfs](const std::string& path) { return vfs->read(path); }, label, paint);
    };
}

// The place of a received livery in its car's paints here (-1: none).
int livery_here(const net::CarChoice& c) {
    std::string id = gt3r::race::livery_id_for_hash(c.livery);
    if (id.empty()) id = gt3r::game::downloaded_livery_id(c.livery);
    return gt3r::race::custom_paints()->index_of_livery(gt3r::to_lower(c.label), id);
}

} // namespace

std::string online_livery_setting(const gt3r::IniDocument& cfg) {
    const std::string v = gt3r::to_lower(cfg.get("online", "liveries").value_or("ask"));
    return v == "show" || v == "off" ? v : "ask";
}

std::string online_livery(App& app, net::CarChoice& c) {
    c.livery.clear(), c.livery_size = 0, c.colour.reset();
    db::SpecDb* db = app.db();
    if (!db || c.from_garage()) return {}; // (a garage car wears its own paint)
    const std::vector<u32> paints = race::car_paints(*db, c.label);
    if (paints.empty() || c.paint < paints.size()) return {};
    const race::CarPaint cp = race::car_paint(*db, c.label, c.paint);
    const gt3r::race::CustomPaint* lp = cp.livery || cp.computed ? gt3r::race::custom_paints()->at(gt3r::to_lower(c.label), c.paint) : nullptr;
    c.paint = u8(cp.index); // (what a machine without the livery or the colour shows)
    if (lp && lp->colour) c.colour = lp->rgb & 0xFFFFFFu; // (each machine computes it: no file)
    if (!lp || !lp->pictures) return {};
    auto it = own_liveries().find(lp->id);
    if (it == own_liveries().end()) {
        OwnLivery o;
        const gt3r::game::LiveryTexturesOf textures = textures_of(app);
        std::optional<Bytes> blob = gt3r::game::build_livery_package(*lp, textures, &o.why);
        std::optional<gt3r::game::LiveryPackage> pkg = blob ? gt3r::game::parse_livery_package(*blob, &o.why) : std::nullopt;
        if (pkg && gt3r::game::validate_livery_package(*pkg, textures, lp->model, &o.why)) { // (others would refuse it too)
            o.why.clear();
            o.hash = gt3r::sha256_hex(*blob);
            o.blob = std::make_shared<const Bytes>(std::move(*blob));
            gt3r::race::note_livery_hash(o.hash, lp->id);
            LOG_INFO("Online: livery %s shared (%zu bytes)", lp->id.c_str(), o.blob->size());
        } else {
            if (o.why.empty()) o.why = "no package";
            LOG_WARN("Online: livery %s cannot be shared: %s", lp->id.c_str(), o.why.c_str());
        }
        it = own_liveries().emplace(lp->id, std::move(o)).first;
    }
    if (!it->second.blob) return (lp->name.empty() ? std::string("The livery") : lp->name) + " cannot be shared (" + it->second.why + ")";
    c.livery = it->second.hash, c.livery_size = u32(it->second.blob->size());
    return {};
}

void online_offer_livery(net::Lobby& l, const net::CarChoice& c) {
    if (c.livery.empty()) return;
    for (auto& [id, o] : own_liveries())
        if (o.hash == c.livery && o.blob && o.offered != l.sessions()) // (each session: one closed forgets its offers)
            l.session().offer_package(o.hash, o.blob), o.offered = l.sessions();
}

void online_liveries(App& app, net::Lobby& l) {
    App* a = &app;
    // (set once: they read the database and the liveries each time, which a livery installed replaces)
    if (!l.local_paint)
        l.local_paint = [a](const net::CarChoice& c) -> u8 {
            if (!c.livery.empty())
                if (const int k = livery_here(c); k >= 0 && k < 256) return u8(k);
            if (!c.colour || c.from_garage()) return c.paint;
            // (the colour on its finish, one of ours or added for the session)
            db::SpecDb* db = a->db();
            const int k = db ? race::received_colour(*db, c.label, *c.colour, c.paint) : -1;
            return k >= 0 && k < 256 ? u8(k) : c.paint;
        };
    if (!l.wants_livery)
        l.wants_livery = [a](const net::CarChoice& c) {
            db::SpecDb* db = a->db();
            if (!db || online_livery_setting(a->config()) == "off" || c.from_garage()) return false;
            if (race::car_paints(*db, c.label).empty()) return false; // (a car here: a mod car once it is installed)
            return livery_here(c) < 0;
        };
    if (!l.on_livery)
        l.on_livery = [a](const std::string& hash, const Bytes& blob, const net::CarChoice& c, const std::string& from) -> std::string {
            std::string why;
            const std::optional<gt3r::game::LiveryPackage> p = gt3r::game::parse_livery_package(blob, &why);
            if (!p || !gt3r::game::validate_livery_package(*p, textures_of(*a), gt3r::to_lower(c.label), &why)) {
                LOG_WARN("Online: %s's livery for %s refused: %s", from.c_str(), c.label.c_str(), why.c_str());
                return "livery rejected (" + why + ")";
            }
            const std::optional<std::string> dir = gt3r::game::install_livery_package(*p, hash, a->mods_dir(), from, &why);
            if (!dir) return "could not save the livery (" + why + ")";
            LOG_INFO("Online: %s's livery for %s installed in %s", from.c_str(), c.label.c_str(), dir->c_str());
            a->rescan_mods();
            online_setup(*a); // (the database and its liveries read again)
            return {};
        };
}

} // namespace gt4r
