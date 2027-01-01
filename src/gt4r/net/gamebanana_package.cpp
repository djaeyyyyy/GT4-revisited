#include "gt4r/net/gamebanana_package.h"

#include "gt4r/app/app_identity.h"
#include "gt4r/formats/course/course_recipe.h"
#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/net/course_package.h"
#include "gt4r/net/mod_car_package.h"
#include "gt4r/race/car_liveries.h"

#include "base/file.h"
#include "base/log.h"
#include "base/sha256.h"
#include "formats/json.h"
#include "game/livery_package.h"
#include "game/wheel_package.h"
#include "vfs/gamebanana_install.h"

namespace gt4r::net {

namespace {
bool digest(const std::string& s) {
    return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == s.npos;
}

// Cover both mods/dl-... and individual downloaded_liveries/liveries/dl-... folders.
std::string receipt_id(const std::string& folder, bool livery) {
    return livery ? "livery-" + folder : folder;
}

// Reproduce the installer's image rewrite when a previous guest offers a
// package. Each re-encoded GLB can gain another set of embedded image views.
// Stop at the requested size and bound work on an unrelated or stale ZIP.
std::optional<Bytes> installed_copy(gt3r::gb::Job& job, Bytes blob, bool wheel, u32 size) {
    auto package = wheel ? gt3r::game::parse_wheel_package(blob) : parse_package(blob);
    if (!package) return {};
    blob = {};
    for (int pass = 0; pass < 8; ++pass) {
        const auto before = package->serialized_size();
        for (auto& file : package->files) {
            job.check();
            auto image = gt3r::game::reencode_package_image(file);
            if (!image.empty()) file.data = std::move(image);
        }
        const auto after = package->serialized_size();
        if (after == size)
            return wheel ? gt3r::game::serialize_wheel_package(std::move(*package))
                         : gt3r::game::serialize_mod_package(std::move(*package));
        if (after > size || (pass && after <= before)) break;
    }
    return {};
}
} // namespace

GameBananaSources::GameBananaSources(const std::string& data)
    : directory_(data + "gamebanana/" + std::to_string(kGameBananaGame) + "/multiplayer/"),
      browser_(gt3r::gb::sources(data, kGameBananaGame)) {
    for (const auto& file : gt3r::host_dir_entries(directory_)) {
        if (file.dir || file.size > 1024 || !file.name.ends_with(".json")) continue;
        try {
            const auto bytes = gt3r::read_host_file(directory_ + file.name);
            if (!bytes) continue;
            const auto v = gt3r::json::Value::parse(std::string(bytes->begin(), bytes->end()));
            const auto original = v["package"].string(), local = v["installed"].string();
            const gt3r::gb::Source source{v["submission"].integer(), v["file"].integer()};
            if (!source || !digest(original) || !digest(local)) continue;
            const auto id = receipt_id("dl-" + original.substr(0, 12), v["livery"].integer() == 1);
            if (file.name == id + ".json") downloads_[id] = {local, source};
        } catch (const std::exception&) {
            // An unreadable hint cannot prevent joining or using player transfers.
        }
    }
}

void GameBananaSources::installed(PackageKind kind, const std::string& hash, const std::string& label,
                                  gt3r::gb::Source source, db::SpecDb& db, const gt3r::Vfs& vfs) {
    if (!digest(hash)) return;
    const bool livery = kind == PackageKind::Livery;
    const auto id = receipt_id("dl-" + hash.substr(0, 12), livery);
    const auto path = directory_ + id + ".json";
    try {
        if (downloads_.erase(id)) gt3r::host_remove(path);
        if (!source) return;
        // Models and PNGs can change encoding during installation. Bind the
        // receipt to the package this player will actually offer after a rescan.
        std::string local = hash;
        if (kind == PackageKind::Car || kind == PackageKind::Wheels) {
            const auto blob = kind == PackageKind::Car ? build_package(db, label) : gt3r::game::build_wheel_package(vfs, label);
            if (!blob) return;
            local = gt3r::sha256_hex(*blob);
        }
        downloads_[id] = {local, source};
        using gt3r::json::Value;
        auto v = Value::empty_object();
        v.set("package", Value::of_string(hash));
        v.set("installed", Value::of_string(local));
        v.set("livery", Value::of_number(livery));
        v.set("submission", Value::of_number(source.submission));
        v.set("file", Value::of_number(source.file));
        const auto text = v.dump();
        if (!gt3r::host_make_dir(directory_) || !gt3r::write_host_file(path, Bytes(text.begin(), text.end())))
            LOG_WARN("Online: could not save GameBanana source for %s", id.c_str());
    } catch (const std::exception& e) {
        LOG_WARN("Online: could not record GameBanana source for %s: %s", id.c_str(), e.what());
    }
}

ModSources GameBananaSources::describe(const Member& m, db::SpecDb& db, const gt3r::Vfs& vfs,
                                       const std::string& course_hash) const {
    ModSources result;
    if (browser_.empty() && downloads_.empty()) return result;
    auto find = [&](const std::string& id, const std::string& hash, const std::string& paint = {}) {
        const auto it = browser_.find(id);
        if (it != browser_.end()) return it->second;
        const auto& folder = paint.empty() ? id : paint;
        if (!folder.starts_with("dl-")) return gt3r::gb::Source{};
        const auto dl = downloads_.find(receipt_id(folder, !paint.empty()));
        return dl != downloads_.end() && dl->second.hash == hash ? dl->second.source : gt3r::gb::Source{};
    };
    if (!m.course.empty()) result.course = find(vfs.source_of("crs/" + m.course), course_hash);
    if (!m.choice) return result;
    const auto& car = *m.choice;
    if (!car.package.empty())
        if (const auto* def = db.mod_cars().def(car.label)) result.car = find(def->mod, car.package);
    if (!car.livery.empty()) {
        const auto id = gt3r::race::livery_id_for_hash(car.livery);
        if (const auto slash = id.find('/'); slash != id.npos) {
            const auto mod = id.substr(0, slash);
            result.livery = find(mod, car.livery, mod == gt3r::game::kDownloadedLiveriesMod ? id.substr(slash + 1) : "");
        }
    }
    for (size_t i = 0; i < car.wheels.size() && i < result.wheels.size(); ++i)
        for (const auto& w : vfs.mod_wheels())
            if (w.error.empty() && w.label == car.wheels[i].label) result.wheels[i] = find(w.mod_id, car.wheels[i].hash);
    return result;
}

GameBananaRequest gamebanana_request(const Lobby::Offer& o) {
    using Kind = GameBananaRequest::Kind;
    GameBananaRequest r{o.livery ? Kind::Livery : o.wheels.empty() ? Kind::Car : Kind::Wheels, o.source, o.peer, {}};
    if (o.wheels.empty()) r.items.push_back({o.car.label, o.hash, o.livery ? o.car.livery_size : o.car.package_size});
    for (const auto& w : o.wheels) r.items.push_back({w.label, w.hash, w.size});
    return r;
}

GameBananaRequest gamebanana_course(const gt3r::net::Session& session, const Member& host) {
    const auto& mod = *session.settings().course_mod;
    const auto source = host.course == session.course() ? host.sources.course : gt3r::gb::Source{};
    return {GameBananaRequest::Kind::Course, source, mod.size <= session.package_limit(0), {{session.course(), mod.hash, mod.size}}};
}

std::vector<Bytes> download_packages(gt3r::gb::Job& job, gt3r::gb::Client& client, const std::string& data,
                                     gt3r::Volume& disc, const GameBananaRequest& request, std::shared_ptr<gt3r::gb::Preview>& archive,
                                     const std::optional<Bytes>& local_cars) {
    using Kind = GameBananaRequest::Kind;
    if (request.items.empty()) throw FormatError("Missing package offer.");
    job.check();
    if (!archive || archive->mod.game != kGameBananaGame || archive->mod.id != request.source.submission ||
        archive->file.id != request.source.file) {
        archive.reset();
        archive = gt3r::gb::stage_package(job, client, data, kGameBananaGame, request.source);
    }
    const auto root = archive->staging + "/unpacked";
    gt3r::Vfs vfs(&disc);
    vfs.set_wheel_dirs({"wheel/lod/", "wheel/menu/"});
    vfs.set_course_recipes(course::mod_course_recipes(&disc));
    auto mods = gt3r::Vfs::discover_mods(root, nullptr, disc.disc_key(), disc.serial(), false);
    // Do not let a pack replace disc data (especially the car database) while rebuilding.
    for (auto& mod : mods) {
        if (request.kind != Kind::Wheels) mod.wheels.clear();
        if (request.kind != Kind::Course) mod.courses.clear();
        mod.events.clear();
        std::erase_if(mod.files, [&](const auto& path) {
            return request.kind != Kind::Course ||
                   (path != "crs/" + request.items.front().label && path != "crs/" + request.items.front().label + ".ad");
        });
    }
    vfs.apply_mods(std::move(mods));
    const auto read = [&](const std::string& path) {
        if (request.kind == Kind::Livery && local_cars && path == gt3r::Vfs::kModCarsList) return local_cars;
        return vfs.read(path);
    };
    std::vector<Bytes> packages;
    for (const auto& item : request.items) {
        job.check();
        const auto matches = [&](const Bytes& bytes) {
            return bytes.size() == item.size && gt3r::sha256_hex(bytes) == item.hash;
        };
        std::optional<Bytes> blob;
        if (request.kind == Kind::Course) {
            blob = gt3r::game::build_course_package(vfs, gt4_course_format(), item.label).blob;
        } else if (request.kind == Kind::Wheels) {
            blob = gt3r::game::build_wheel_package(vfs, item.label);
        } else {
            db::SpecDb db(read, [&](const std::string& dir) { return vfs.list_dir(dir); });
            if (request.kind == Kind::Car) {
                blob = build_package(db, item.label);
            } else {
                const auto paints = race::load_car_liveries(db, vfs);
                for (const auto& paint : paints->of(gt3r::to_lower(item.label))) {
                    job.check();
                    if (!paint.pictures) continue;
                    blob = gt3r::game::build_livery_package(paint, [&](const std::string& label, int finish) {
                        return race::car_livery_textures(db, read, label, finish);
                    });
                    if (blob && matches(*blob)) break;
                    blob.reset();
                }
            }
        }
        if (blob && request.kind != Kind::Livery && !matches(*blob)) {
            if (request.kind == Kind::Car || request.kind == Kind::Wheels)
                blob = installed_copy(job, std::move(*blob), request.kind == Kind::Wheels, item.size);
            else blob.reset();
            if (blob && !matches(*blob)) blob.reset();
        }
        if (!blob) throw FormatError("GameBanana file differs from the lobby offer.");
        packages.push_back(std::move(*blob));
    }
    return packages;
}

} // namespace gt4r::net
