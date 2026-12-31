// A mod car online (net/mod_car_package.h, the lobby's packages): two machines on the loopback, the first with a mod car,
// the second without it; the second fetches the car's package from the first, checks it, installs it, and then builds the
// same car (the same digest).

#include "test_framework.h"
#include "gt4r/audio/render.h"

#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/db/mod_wheels.h"
#include "gt4r/net/car_choice.h"
#include "gt4r/net/lobby.h"
#include "gt4r/net/mod_car_package.h"
#include "gt4r/race/mod_car_body.h"
#include "gt4r/net/wheel_package.h"
#include "gt4r/sim/car_spec.h"
#include "gt4r/sim/program.h"

#include "base/file.h"
#include "base/sha256.h"
#include "net_ports.h"
#include "vfs/vfs.h"

#include <chrono>
#include <filesystem>
#include <thread>

using namespace gt4r;
using gt3r::net::Session;

namespace {

namespace fs = std::filesystem;

struct Machine {
    Session session;
    net::Lobby lobby{session};
    Machine() { session.set_disc({"gt4", "another game"}); }
};

bool pump(std::vector<Machine*> all, const std::function<bool()>& done, int ms = 8000) {
    for (int t = 0; t < ms; t += 2) {
        for (Machine* m : all) m->lobby.poll();
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
}

// The first machine hosting on the loopback as "One", the second joined to it as "Two", each in its lobby.
void host_and_join(Machine& a, Machine& b) {
    std::string error;
    CHECK(test::on_free_port([&](u16 port) { return a.session.host(port, "One", "", 0, &error); }));
    a.lobby.begin("One");
    CHECK(b.session.join("127.0.0.1:" + std::to_string(a.session.port()), "Two", "", 0, &error));
    b.lobby.begin("Two");
}

std::unique_ptr<db::SpecDb> open_db(Disc& disc, const std::string& list) {
    gt3r::Volume* vol = &disc.volume();
    return std::make_unique<db::SpecDb>(
        [vol, list](const std::string& path) -> std::optional<Bytes> {
            if (path == "mods/.cars") return Bytes(list.begin(), list.end());
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        },
        [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
}

void write(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    gt3r::write_host_file(p.string(), ByteSpan(reinterpret_cast<const u8*>(text.data()), text.size()));
}

} // namespace

#include "formats/model/gltf_export.h"
#include "formats/png_writer.h"

namespace {
// A picture of w x h, as PNG.
Bytes picture(u32 w, u32 h) {
    std::vector<u32> rgba(size_t(w) * h, 0xFF2040C0u);
    return gt3r::encode_png(w, h, rgba);
}
} // namespace

// File counts differ from the engine's car reader. Its layout, path rules and byte limits still apply.
TEST(mod_car_package_format) {
    using gt3r::game::ModPackage;
    using gt3r::game::serialize_mod_package;
    ModPackage p{"coupe", {{"cars/coupe.ini", {1}}, {"models/tire.png", {2}}}};
    const Bytes small = serialize_mod_package(p);
    CHECK(gt3r::game::parse_mod_package(small) && net::parse_package(small));
    auto refused = [&](const std::string& path, size_t bytes) {
        ModPackage q = p;
        q.files.push_back({path, Bytes(bytes)});
        CHECK(!net::parse_package(serialize_mod_package(q)));
    };
    refused("models/TIRE.png", 1);
    refused("models/../tire.png", 1);
    refused("cars/extra.ini", 1);
    refused("models/tire.jpg", 1);
    refused("models/turning.png", (4u << 20) + 1);
    ModPackage big = p;
    big.files.push_back({"models/car.glb", Bytes(gt3r::net::kMaxRelayPackage + 1)});
    CHECK(net::parse_package(serialize_mod_package(std::move(big))));
    p.files[0].data.resize((64u << 10) + 1);
    CHECK(!net::parse_package(serialize_mod_package(p)));
    p.files[0].data.resize(1);
    for (const char* name : {"file.glb", "menu.glb", "race.glb", "day.glb", "eve.glb", "night.glb", "thumb.png", "picture.png", "logo.png", "turning.png",
                             "front.png", "rear.png", "front_turning.png", "rear_turning.png"})
        p.files.push_back({name, {3}});
    Bytes all = serialize_mod_package(p);
    const auto parsed = net::parse_package(all);
    CHECK(parsed && parsed->files.size() == 16 && serialize_mod_package(*parsed) == all); // (six tire pictures: both axles', each axle's own)
    refused("extra.png", 1);
    all.push_back(0);
    CHECK(!net::parse_package(all));
    all.resize(all.size() - 2);
    CHECK(!net::parse_package(all));
}

// A garage car with a mod wheel, on a machine that has only the stock one. Both choices must race with
// identical parameters. Only the wheel named by the offer can be absent.
TEST(disc_online_wheel_package) {
    Disc* disc = test::reference_gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    const fs::path root = fs::temp_directory_path() / "gt4r_test_online_wheel_package", mods = root / "other";
    fs::remove_all(root);
    write(root / "owner/rims/wheels/mesh_racer.ini", "[wheel]\nbrand = BBS\nmodel = disc:acra0001\n");
    gt3r::Vfs source(&disc->volume()), dest(&disc->volume());
    for (auto* v : {&source, &dest}) v->set_wheel_dirs({"wheel/lod/", "wheel/menu/"});
    source.scan_mods((root / "owner").string(), nullptr);
    dest.scan_mods(mods.string(), nullptr);
    const auto open = [](gt3r::Vfs& v) {
        return std::make_unique<db::SpecDb>([&v](const std::string& p) { return v.read(p); },
                                            [&v](const std::string& d) { return v.list_dir(d); }, "american");
    };
    auto owner = open(source), other = open(dest);
    const sim::Program program = sim::Program::load(*disc);
    const auto* rim = owner->mod_wheels().find("mesh_racer");
    CHECK(rim && !other->mod_wheels().find("mesh_racer"));
    if (!rim) return;
    net::CarBuilder cars(*owner, program, [&](const std::string& p) { return source.read(p); });
    net::CarChoice car;
    car.garage = true, car.label = "nsx_r_02", car.condition = net::new_condition();
    CHECK(sim::stock_car(*owner, program, car.label, car.equipment));
    const auto stock = car.equipment.part(sim::Equipment::Wheel), fitted = db::part_id(u32(db::PartTable::Wheel), rim->row);
    car.equipment.set_part(sim::Equipment::Wheel, fitted);
    car.digest = cars.digest(car);
    CHECK(car.digest && cars.problem(car).empty());

    Session::set_advertise_lan(false);
    Machine a, b;
    gt3r::game::WheelCache cache;
    host_and_join(a, b);
    a.lobby.describe_wheels = [&](net::CarChoice& c) { net::describe_wheels(a.session, cache, *owner, source, c); };
    b.lobby.ask_downloads = true;
    b.lobby.wants_wheel = [&](const std::string& label) { return net::wants_wheel(*other, label); };
    b.lobby.on_wheel = [&](const gt3r::game::WheelOffer& w, const Bytes& blob, const std::string& from) {
        const auto folder = mods / ("dl-" + w.hash.substr(0, 12));
        // A wheel this game cannot mount must leave no download behind.
        CHECK(!net::install_wheel(dest, mods.string(), w, from, blob, [] { return false; }).empty());
        CHECK(!fs::exists(folder));
        const auto reload = [&] {
            dest.scan_mods(mods.string(), nullptr);
            other = open(dest);
            return other->mod_wheels().find(w.label) != nullptr;
        };
        const auto why = net::install_wheel(dest, mods.string(), w, from, blob, reload);
        // Even a repeat of the same offer cannot replace an existing folder.
        CHECK(!net::install_wheel(dest, mods.string(), w, from, blob, reload).empty() && fs::exists(folder));
        return why;
    };
    CHECK(pump({&a, &b}, [&] { return b.lobby.active() && a.lobby.count() == 2 && b.lobby.heard(0); }));
    a.lobby.change([&](net::Member& m) { m.choice = car, m.limits.mods = false; });
    CHECK(pump({&a, &b}, [&] { return b.lobby.member(0).choice && !b.lobby.member(0).limits.mods; }));
    CHECK(b.lobby.offers().empty() && b.lobby.fetching().empty());
    a.lobby.change([](net::Member& m) { m.limits.mods = true; });
    std::vector<net::Lobby::Offer> offers;
    CHECK(pump({&a, &b}, [&] { return !(offers = b.lobby.offers()).empty(); }));
    CHECK(offers.size() == 1 && offers[0].wheels.size() == 1);
    if (offers.empty() || offers[0].wheels.empty()) return;
    const auto& offer = offers[0].wheels.front();
    const auto& seen = offers[0].car;
    CHECK(seen.wheel == "mesh_racer" && seen.wheel == offer.label && offer.size);
    b.lobby.decline(offer.hash);
    CHECK(b.lobby.fetching().empty() && b.lobby.offers().empty() && !b.lobby.stand_in(0, seen));
    const auto read = [&](const std::string& p) { return dest.read(p); };
    {
        net::CarBuilder guest(*other, program, read);
        const auto eq = guest.raced(seen, 0);
        CHECK(eq && eq->part(sim::Equipment::Wheel) == stock);
        CHECK(guest.problem(seen).empty() && guest.digest(seen) == car.digest);
        net::CarChoice bad = seen;
        bad.wheel.clear();
        CHECK(!guest.problem(bad).empty());
        bad = seen;
        bad.equipment.set_part(sim::Equipment::Engine, fitted);
        CHECK(!guest.problem(bad).empty());
    }
    b.lobby.accept(offer.hash);
    std::vector<net::Lobby::Fetched> done;
    CHECK(pump({&a, &b}, [&] { return !(done = b.lobby.take_fetched()).empty(); }));
    CHECK(done.size() == 1 && done[0].why.empty() && done[0].wheel && done[0].label == "wheel " + seen.wheel);
    CHECK(other->mod_wheels().find(seen.wheel) && !net::wants_wheel(*other, seen.wheel));
    net::CarBuilder installed(*other, program, read);
    const auto eq = installed.raced(seen, 0);
    CHECK(eq && eq->part(sim::Equipment::Wheel) == fitted);
    CHECK(installed.problem(seen).empty() && installed.digest(seen) == car.digest);
    a.lobby.end(), b.lobby.end();
    fs::remove_all(root);
}

TEST(mod_car_package) {
    Disc* disc = test::reference_gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    const fs::path root = fs::temp_directory_path() / "gt4r_test_mod_car_package";
    fs::remove_all(root);
    const fs::path mod = root / "owner" / "mods" / "fast";
    const std::string ini = "[car]\nlabel = gt4r_net_coupe_26\nname = Net Coupe\ndonor = nsx_r_02\nprice = 50000\n"
                            "[powertrain]\npower_kw = 240\n[dealer]\nthumb = images/thumb.png\n"
                            "[model]\ntire = images/tire.png\ntire_blur = images/turning.png\ndriver = no\n"
                            "[sounds]\nengine = sounds/custom.engn\nexhaust_3 = sounds/custom.engn\nturbo = sounds/a.wav\ngear_whine = sounds/a.wav\n"
                            "[parts]\nstock = muf_racing\n[parts.prices]\nmuf_racing = 1234\n[body]\nweight_kg = 700\n";
    write(mod / "cars" / "gt4r_net_coupe_26.ini", ini + "yaw_inertia = estimated\n");
    fs::create_directories(mod / "sounds");
    Bytes bank(0x50, 0);
    std::memcpy(bank.data(), "ENGN", 4);
    bank[0x10] = 16, bank[0x14] = 0x40, bank[0x18] = 1, bank[0x1c] = 0x30, bank[0x31] = 4;
    CHECK(gt3r::write_host_file((mod / "sounds/custom.engn").string(), bank));
    CHECK(gt3r::write_host_file((mod / "sounds/a.wav").string(), audio::wav_file(std::vector<s16>(1000, 1500))));
    const Bytes thumb = picture(102, 54);
    fs::create_directories(mod / "images");
    gt3r::write_host_file((mod / "images" / "thumb.png").string(), thumb);
    gt3r::write_host_file((mod / "images" / "tire.png").string(), picture(128, 64));
    gt3r::write_host_file((mod / "images" / "turning.png").string(), picture(64, 32));
    const std::string list = "fast\t" + (mod / "cars" / "gt4r_net_coupe_26.ini").string() + "\n";
    std::unique_ptr<db::SpecDb> owner = open_db(*disc, list), other = open_db(*disc, "");
    CHECK(owner->mod_cars().def("gt4r_net_coupe_26"));

    // The package: the car file, its thumbnail, both tire pictures and each shared sound once.
    std::string why;
    const std::optional<Bytes> blob = net::build_package(*owner, "gt4r_net_coupe_26", &why);
    CHECK(blob);
    if (!blob) return std::printf("  %s\n", why.c_str()), void();
    const std::optional<gt3r::game::ModPackage> p = net::parse_package(*blob, &why);
    CHECK(p && p->files.size() == 6 && net::package_donor(*p) == "nsx_r_02");
    CHECK(p && net::validate_package(*p, *other, "gt4r_net_coupe_26", &why));
    if (!p) return;
    auto damaged = *p;
    auto& clip = damaged.files.at(4);
    CHECK(clip.path == "sounds/a.wav");
    clip.path = "sounds/extra.wav";
    CHECK(!net::validate_package(damaged, *other, "gt4r_net_coupe_26", &why));
    clip.path = "sounds/a.wav";
    clip.data.clear();
    CHECK(!net::validate_package(damaged, *other, "gt4r_net_coupe_26", &why));
    damaged = *p;
    CHECK(damaged.files.back().path == "sounds/custom.engn");
    damaged.files.back().data.clear();
    CHECK(!net::validate_package(damaged, *other, "gt4r_net_coupe_26", &why));
    damaged.files.pop_back();
    CHECK(net::validate_package(damaged, *other, "gt4r_net_coupe_26", &why));
    for (const char* path : {"images/tire.png", "images/turning.png"}) {
        auto bad = *p;
        std::erase_if(bad.files, [&](const auto& f) { return f.path == path; });
        CHECK(!net::validate_package(bad, *other, "gt4r_net_coupe_26", &why));
        bad.files.push_back({path, {1, 2, 3}});
        CHECK(!net::validate_package(bad, *other, "gt4r_net_coupe_26", &why));
        bad.files.back().data = picture(2049, 1);
        CHECK(!net::validate_package(bad, *other, "gt4r_net_coupe_26", &why));
    }
    // A shared tire file travels once. A bad replacement must not be offered for download.
    const auto shared_ini = mod / "cars" / "shared.ini";
    write(shared_ini, "[car]\nlabel = shared\nname = Shared\ndonor = nsx_r_02\n[model]\ntire = images/shared.png\ntire_blur = images/shared.png\n");
    const auto shared = open_db(*disc, "fast\t" + shared_ini.string() + "\n");
    gt3r::write_host_file((mod / "images" / "shared.png").string(), thumb);
    const auto shared_blob = net::build_package(*shared, "shared", &why);
    const auto once = shared_blob ? net::parse_package(*shared_blob, &why) : std::nullopt;
    CHECK(once && once->files.size() == 2 && net::validate_package(*once, *other, "shared", &why));
    write(mod / "images" / "shared.png", "not a PNG");
    CHECK(!net::build_package(*shared, "shared", &why));
    // Each axle's own tire pictures go too, each file once however many keys name it; a bad one is not offered.
    const auto axles_ini = mod / "cars" / "axles.ini";
    write(axles_ini, "[car]\nlabel = axles\nname = Axles\ndonor = nsx_r_02\n[model]\ntire = images/tire.png\ntire_front = images/front.png\n"
                     "tire_rear = images/rear.png\ntire_blur = images/turning.png\ntire_blur_front = images/front_turning.png\n"
                     "tire_blur_rear = images/turning.png\n");
    for (const char* name : {"front.png", "rear.png", "front_turning.png"}) gt3r::write_host_file((mod / "images" / name).string(), picture(128, 64));
    const auto axles = open_db(*disc, "fast\t" + axles_ini.string() + "\n");
    const auto axles_blob = net::build_package(*axles, "axles", &why);
    const auto axles_p = axles_blob ? net::parse_package(*axles_blob, &why) : std::nullopt;
    CHECK(axles_p && axles_p->files.size() == 6 && net::validate_package(*axles_p, *other, "axles", &why));
    if (axles_p) {
        auto missing = *axles_p;
        std::erase_if(missing.files, [](const auto& f) { return f.path == "images/rear.png"; });
        CHECK(!net::validate_package(missing, *other, "axles", &why));
    }
    write(mod / "images" / "front_turning.png", "not a PNG");
    CHECK(!net::build_package(*axles, "axles", &why) && why.find("front_turning.png") != std::string::npos);
    const auto clash_ini = mod / "cars" / "clash.ini";
    write(clash_ini, "[car]\nlabel = clash\nname = Clash\ndonor = nsx_r_02\n[model]\ntire_front = images/front.png\ntire_rear = images/Front.png\n");
    const auto clash = open_db(*disc, "fast\t" + clash_ini.string() + "\n");
    CHECK(!net::build_package(*clash, "clash", &why) && why.find("differ only in case") != std::string::npos);
    const auto jpeg_ini = mod / "cars" / "jpeg.ini";
    write(jpeg_ini, "[car]\nlabel = jpeg\nname = Jpeg\ndonor = nsx_r_02\n[model]\ntire_blur_rear = images/rear.jpg\ntire = images/tire.png\n");
    const auto jpeg = open_db(*disc, "fast\t" + jpeg_ini.string() + "\n");
    CHECK(!net::build_package(*jpeg, "jpeg", &why) && why.find("must be a .png") != std::string::npos);
    // Two names of one file that differ only in case: refused on both ends (a package holds each path once, ignoring case).
    const auto cased_ini = mod / "cars" / "cased.ini";
    write(cased_ini, "[car]\nlabel = cased\nname = Cased\ndonor = nsx_r_02\n[dealer]\nthumb = images/thumb.png\n[model]\ntire = images/Thumb.png\n");
    const auto cased = open_db(*disc, "fast\t" + cased_ini.string() + "\n");
    CHECK(!net::build_package(*cased, "cased", &why) && why.find("differ only in case") != std::string::npos);
    {
        gt3r::game::ModPackage c{"cased", {{"cars/cased.ini", {}}, {"images/thumb.png", thumb}}};
        const std::string text = "[car]\nlabel = cased\nname = Cased\ndonor = nsx_r_02\n[dealer]\nthumb = images/thumb.png\n[model]\ntire = images/Thumb.png\n";
        c.files[0].data.assign(text.begin(), text.end());
        CHECK(net::parse_package(gt3r::game::serialize_mod_package(c)));
        CHECK(!net::validate_package(c, *other, "cased", &why) && why.find("differ only in case") != std::string::npos);
    }
    // What is refused: another label, a file it does not name, a donor this disc lacks, values no car has.
    CHECK(!net::validate_package(*p, *other, "gt4r_other", &why));
    gt3r::game::ModPackage q = *p;
    q.files.push_back({"images/extra.png", thumb});
    CHECK(!net::validate_package(q, *other, "gt4r_net_coupe_26", &why) && why.find("extra") != std::string::npos);
    auto with_ini = [&](const std::string& text) {
        gt3r::game::ModPackage r = *p;
        for (auto& f : r.files)
            if (f.path.find(".ini") != std::string::npos) f.data.assign(text.begin(), text.end());
        r.files.resize(1); // (no picture named)
        return r;
    };
    CHECK(!net::validate_package(with_ini("[car]\nlabel = gt4r_net_coupe_26\nname = N\ndonor = no_car\n"), *other, "gt4r_net_coupe_26", &why));
    CHECK(!net::validate_package(with_ini("[car]\nlabel = gt4r_net_coupe_26\nname = N\ndonor = nsx_r_02\n[body]\nweight_kg = 99999\n"), *other, "gt4r_net_coupe_26", &why));
    CHECK(net::validate_package(with_ini("[car]\nlabel = gt4r_net_coupe_26\nname = N\ndonor = nsx_r_02\n"), *other, "gt4r_net_coupe_26", &why));
    for (const char* bad : {"engine_fits_donor = no_car\n", "[model]\nwing = 0 1 -2 900\n", "[model]\nwing = 0 1 -200 1.5\n", "[model]\nexhaust = 0 0.3 -200\n", "[model]\ncamera_interior = 0.3 1 -200\n"})
        CHECK(!net::validate_package(with_ini(std::string("[car]\nlabel = gt4r_net_coupe_26\nname = N\ndonor = nsx_r_02\n") + bad), *other, "gt4r_net_coupe_26", &why));
    CHECK(net::validate_package(with_ini("[car]\nlabel = gt4r_net_coupe_26\nname = N\ndonor = nsx_r_02\nengine_fits_donor = rx8_03\n[powertrain]\naspiration = turbo\nboost_bar = 1\n[model]\nwing = 0 1.1 -2 1.5\nexhaust = 0.4 0.3 -2.1\n"), *other, "gt4r_net_coupe_26", &why));
    // A body of its own: carried when its file is one the loader reads.
    {
        gt3r::scene::Model tri;
        gt3r::scene::Mesh mesh;
        for (int i = 0; i < 3; ++i) {
            gt3r::scene::Vertex v;
            v.pos[0] = float(i == 1), v.pos[1] = float(i == 2), v.normal[2] = 1;
            mesh.vertices.push_back(v), mesh.indices.push_back(u32(i));
        }
        gt3r::scene::Primitive prim;
        prim.index_count = 3;
        mesh.primitives.push_back(prim);
        tri.meshes.push_back(mesh);
        gt3r::game::ModPackage r = with_ini("[car]\nlabel = gt4r_net_coupe_26\nname = N\ndonor = nsx_r_02\n[model]\nfile = models/body.glb\n");
        r.files.push_back({"models/body.glb", gt3r::export_glb(tri)});
        CHECK(net::validate_package(r, *other, "gt4r_net_coupe_26", &why));
        auto wrong_type = with_ini("[car]\nlabel = gt4r_net_coupe_26\nname = N\ndonor = nsx_r_02\n[model]\ntire = models/body.glb\n");
        wrong_type.files.push_back(r.files.back());
        CHECK(!net::validate_package(wrong_type, *other, "gt4r_net_coupe_26", &why));
        r.files.back().data.resize(40); // (not a whole file)
        CHECK(!net::validate_package(r, *other, "gt4r_net_coupe_26", &why) && why.find("body.glb") != std::string::npos);
    }

    // Through the lobby: the second machine fetches, checks and installs it; its database read again builds the same car.
    const sim::Program program = sim::Program::load(*disc);
    const sim::FileReader read = test::reader(*disc);
    net::CarBuilder owner_cars(*owner, program, read);
    Session::set_advertise_lan(false);
    Machine a, b;
    host_and_join(a, b);
    CHECK(pump({&a, &b}, [&] { return b.lobby.active() && a.lobby.count() == 2 && b.lobby.heard(0); }));
    a.lobby.describe_car = [&](net::CarChoice& c) {
        const std::string hash = gt3r::sha256_hex(*blob);
        a.session.offer_package(hash, *blob);
        c.package = hash, c.package_size = u32(blob->size()), c.donor = "nsx_r_02";
    };
    std::string installed;
    const fs::path mods = root / "other" / "mods";
    fs::create_directories(mods);
    b.lobby.wants_package = [&](const net::CarChoice& c) { return !other->labels("GENERIC_CAR")->id(c.label) && other->labels("GENERIC_CAR")->id(c.donor); };
    b.lobby.on_package = [&](const std::string& hash, const Bytes& got, const net::CarChoice& c, const std::string& from) -> std::string {
        std::string w;
        const std::optional<gt3r::game::ModPackage> pk = net::parse_package(got, &w);
        if (!pk || !net::validate_package(*pk, *other, c.label, &w)) return "refused: " + w;
        const std::optional<std::string> dir = gt3r::game::install_mod_package(*pk, hash, mods.string(), "Net Coupe", from, &w);
        if (!dir) return "not written: " + w;
        installed = *dir;
        return {};
    };
    net::CarChoice choice;
    choice.label = "gt4r_net_coupe_26", choice.paint = 0;
    choice.digest = owner_cars.digest(choice);
    CHECK(choice.digest != 0);
    // Simulate a peer that ignored the new option. Same label, same disc, different physics.
    {
        const auto old_ini = mod / "cars" / "legacy.ini";
        write(old_ini, ini);
        auto legacy = open_db(*disc, "fast\t" + old_ini.string() + "\n");
        net::CarBuilder old_cars(*legacy, program, read);
        CHECK(old_cars.digest(choice) != 0);
        CHECK(old_cars.problem(choice) == "the car is different on this disc");
    }
    b.lobby.ask_downloads = true; // (as the app's lobby: nothing comes before the player says so)
    a.lobby.change([&](net::Member& m) { m.choice = choice, m.car = choice.label; });
    std::vector<net::Lobby::Offer> offers;
    CHECK(pump({&a, &b}, [&] { return !(offers = b.lobby.offers()).empty(); }));
    CHECK(offers.size() == 1 && offers[0].from == "One" && offers[0].car.label == choice.label && offers[0].car.package_size == blob->size());
    if (offers.empty()) return;
    pump({&a, &b}, [] { return false; }, 100);
    CHECK(installed.empty() && b.lobby.fetching().empty() && b.lobby.offers().empty()); // (asked once)
    // Declined, its donor stands in for it; then taken after all.
    b.lobby.decline(offers.front().hash);
    CHECK(b.lobby.member(0).choice && b.lobby.stand_in(0, *b.lobby.member(0).choice));
    pump({&a, &b}, [] { return false; }, 100);
    CHECK(installed.empty());
    b.lobby.accept(offers.front().hash);
    CHECK(pump({&a, &b}, [&] { return !installed.empty(); }, 15000));
    std::vector<net::Lobby::Fetched> done = b.lobby.take_fetched();
    CHECK(done.size() == 1 && done[0].why.empty() && done[0].from == "One" && done[0].label == choice.label);
    CHECK(!installed.empty() && fs::exists(fs::path(installed) / "cars" / "gt4r_net_coupe_26.ini") && fs::exists(fs::path(installed) / "images" / "thumb.png"));
    const net::Member& seen = b.lobby.member(0);
    CHECK(seen.choice && seen.choice->package == gt3r::sha256_hex(*blob) && seen.choice->donor == "nsx_r_02");
    if (!installed.empty() && seen.choice) {
        std::unique_ptr<db::SpecDb> again = open_db(*disc, "dl\t" + (fs::path(installed) / "cars" / "gt4r_net_coupe_26.ini").string() + "\n");
        net::CarBuilder cars(*again, program, read);
        CHECK(cars.problem(*seen.choice).empty());
        CHECK(cars.digest(*seen.choice) == choice.digest);
        const auto* downloaded = again->mod_cars().def(choice.label);
        CHECK(downloaded && downloaded->yaw_inertia == db::ModCarDef::YawInertia::Estimated);
        CHECK(downloaded && downloaded->engine_bank == "sounds/custom.engn" && downloaded->effects[0] == "sounds/a.wav" && downloaded->skipped_settings.empty());
        const auto sent = race::mod_car_body(*owner, choice.label, false, 0, 0);
        const auto got = race::mod_car_body(*again, choice.label, false, 0, 0);
        CHECK(sent && got && !sent->show_driver && !got->show_driver);
        const auto sent_tire = sent ? sent->tire_pictures() : decltype(sent->tire_pictures()){};
        const auto got_tire = got ? got->tire_pictures() : decltype(got->tire_pictures()){};
        for (size_t i = 0; i < 2; ++i)
            CHECK(sent_tire[i] && got_tire[i] && sent_tire[i] != sent_tire[1 - i] && sent_tire[i]->rgba == got_tire[i]->rgba);
    }
    a.lobby.end(), b.lobby.end();
    fs::remove_all(root);
}
