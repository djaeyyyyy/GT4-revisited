#include "test_framework.h"

#include "gt4r/app/app_identity.h"
#include "gt4r/formats/course/course_recipe.h"
#include "gt4r/net/course_package.h"
#include "gt4r/net/gamebanana_package.h"
#include "gt4r/net/mod_car_package.h"
#include "gt4r/race/car_liveries.h"

#include "base/sha256.h"
#include "formats/model/gltf_export.h"
#include "formats/png_writer.h"
#include "game/livery_package.h"
#include "game/wheel_package.h"
#include "vfs/gamebanana_install.h"

#include <algorithm>

using namespace gt4r;

TEST(disc_gamebanana_packages) {
    auto* disc = test::reference_gt4_disc();
    if (!disc) SKIP("needs a Gran Turismo 4 disc");
    const auto root = test::fresh("gt4r_gamebanana_package");
    const auto owner = root.generic_string() + "/", guest = owner + "guest/";
    std::filesystem::create_directory(guest);
    const auto bytes = [](std::string_view s) { return Bytes(s.begin(), s.end()); };
    const auto read = test::reader(*disc);
    db::SpecDb stock(read, [&](const std::string& dir) { return disc->volume().list_dir(dir); });
    const auto textures = [&](const std::string& label, int finish) {
        return race::car_livery_textures(stock, read, label, finish);
    };
    auto body = textures("nsx_r_02", 0);
    CHECK(!body.empty());
    if (body.empty()) return;
    const auto& [key, texture] = *std::max_element(body.begin(), body.end(), [](const auto& a, const auto& b) {
        return a.second.rgba.size() < b.second.rgba.size();
    });
    std::vector<u32> picture(texture.rgba.begin(), texture.rgba.end());
    for (size_t i = 0; i < picture.size() / 4; ++i) picture[i] = 0xFFFF00FFu;
    gt3r::scene::Model model;
    auto& mesh = model.meshes.emplace_back();
    mesh.vertices.resize(3);
    mesh.vertices[1].pos[0] = 1;
    mesh.vertices[2].pos[1] = 1;
    mesh.indices = {0, 1, 2};
    mesh.primitives.emplace_back().index_count = 3;
    mesh.primitives[0].texture = 0;
    auto& image = model.textures.emplace_back();
    image.width = image.height = 2;
    image.rgba = std::vector<u32>(4, 0xFF225577);
    const auto zip = gt3r::write_zip({
        {"garage/models/body.glb", gt3r::export_glb(model)},
        {"garage/mod.ini", bytes("[mod]\nname = Cars\n")},
        {"garage/cars/gb_car.ini", bytes("[car]\nlabel = gb_car\nname = Test\ndonor = nsx_r_02\nprice = 50000\n[model]\nfile = models/body.glb\n")},
        {"garage/cars/gb_other.ini", bytes("[car]\nlabel = gb_other\nname = Other\ndonor = nsx_r_02\nprice = 55000\n")},
        {"extras/mod.ini", bytes("[mod]\nname = Extras\n")},
        {"extras/liveries/test/livery.ini", bytes("[livery]\nname = Stripe\nmodel = nsx_r_02\npaint = 0\n")},
        {"extras/liveries/test/stripe-" + gt3r::texture_pack::key_name(key) + ".png", gt3r::encode_png(texture.width, texture.height, picture)},
        {"extras/courses/gb_course.ini", bytes("[course]\nname = Rain Cup\nbase = tsukuba\n")},
        {"extras/wheels/gb_rim.ini", bytes("[wheel]\nbrand = BBS\nmodel = disc:acra0001\n")},
        {"extras/files/unrelated", bytes("never install this")}});

    namespace gb = gt3r::gb;
    gb::Job job;
    const auto profile = bytes(R"({"_idRow":42,"_sName":"Race pack","_sInitialVisibility":"show","_aGame":{"_idRow":26837},
        "_aFiles":[{"_idRow":99,"_sFile":"pack.zip","_sDownloadUrl":"https://gamebanana.com/dl/99",
        "_sAvState":"done","_sAvResult":"clean","_sAnalysisState":"done","_sAnalysisResult":"ok","_nFilesize":)" +
        std::to_string(zip.size()) + "}]}");
    int downloads = 0;
    gb::Client client(kGameBananaGame, [&](const std::string& url, const gb::Job&, const gb::Sink& sink) -> gb::Response {
        if (url.ends_with("/42/ProfilePage")) sink(profile);
        else if (url == "https://gamebanana.com/dl/99") ++downloads, sink(zip);
        else return {404, {}};
        return {200, {}};
    });
    const auto mod = client.detail(job, 42);
    auto preview = gb::prepare(job, client, owner, mod, mod.files.at(0));
    gb::commit(job, owner, *preview);
    auto& volume = disc->volume();
    gt3r::Vfs vfs(&volume);
    vfs.set_course_recipes(course::mod_course_recipes(&volume));
    vfs.set_wheel_dirs({"wheel/lod/", "wheel/menu/"});
    vfs.scan_mods(owner + "mods", nullptr);
    db::SpecDb db([&](const std::string& path) { return vfs.read(path); }, [&](const std::string& dir) { return vfs.list_dir(dir); });
    const auto car = net::build_package(db, "gb_car");
    const auto course = gt3r::game::build_course_package(vfs, net::gt4_course_format(), "gb_course");
    const auto wheel = gt3r::game::build_wheel_package(vfs, "gb_rim");
    CHECK(car && wheel);
    if (!car || !wheel) return;
    net::Member m;
    m.course = "gb_course";
    auto& choice = m.choice.emplace();
    choice.label = "gb_car", choice.package = gt3r::sha256_hex(*car), choice.package_size = u32(car->size());
    choice.wheels = {{"gb_rim", gt3r::sha256_hex(*wheel), u32(wheel->size())}};
    const auto sources = net::GameBananaSources(owner).describe(m, db, vfs, course.offer.hash);
    const gb::Source source{42, 99};
    CHECK(sources.car == source && sources.course == source && sources.wheels[0] == source && !sources.livery);

    using Kind = net::GameBananaRequest::Kind;
    std::shared_ptr<gb::Preview> archive;
    downloads = 0;
    auto verify = [&](Kind kind, const std::string& label, const Bytes& expected) {
        net::GameBananaRequest r{kind, source, true, {{label, gt3r::sha256_hex(expected), u32(expected.size())}}};
        const auto cars = kind == Kind::Livery ? vfs.read(gt3r::Vfs::kModCarsList) : std::nullopt;
        const auto got = net::download_packages(job, client, guest, volume, r, archive, cars);
        CHECK(got.size() == 1 && got.front() == expected);
        r.items[0].hash = std::string(64, '0');
        CHECK(test::throws([&] { net::download_packages(job, client, guest, volume, r, archive, cars); }));
    };
    verify(Kind::Car, choice.label, *car);
    const auto second = net::build_package(db, "gb_other");
    CHECK(second && *second != *car);
    if (second) verify(Kind::Car, "gb_other", *second);
    verify(Kind::Course, m.course, course.blob);
    verify(Kind::Wheels, choice.wheels[0].label, *wheel);
    std::optional<Bytes> livery;
    const auto paints = race::load_car_liveries(db, vfs);
    const auto& list = paints->of("nsx_r_02");
    CHECK(list.size() == 1);
    if (!list.empty()) {
        livery = gt3r::game::build_livery_package(list.front(), textures);
        CHECK(livery);
        if (livery) {
            choice.livery = gt3r::sha256_hex(*livery);
            choice.livery_size = u32(livery->size());
            gt3r::race::note_livery_hash(choice.livery, list.front().id);
            CHECK(net::GameBananaSources(owner).describe(m, db, vfs, course.offer.hash).livery == source);
            verify(Kind::Livery, "nsx_r_02", *livery);
        }
    }
    CHECK(downloads == 1 && archive);
    // Even a different variant of the same submission requires a fresh lookup.
    net::GameBananaRequest other{Kind::Car, {42, 100}, true, {{choice.label, choice.package, choice.package_size}}};
    CHECK(test::throws([&] { net::download_packages(job, client, guest, volume, other, archive); }));
    CHECK(!archive && !std::filesystem::exists(guest + "mods") && gb::sources(guest, kGameBananaGame).empty());
    // A guest installs individual packages, then hosts after a restart. No
    // browser ownership of the full ZIP should be created on this machine.
    const auto mods = guest + "mods";
    const auto car_files = net::parse_package(*car);
    const auto wheel_files = gt3r::game::parse_wheel_package(*wheel);
    const auto paint_files = livery ? gt3r::game::parse_livery_package(*livery) : std::nullopt;
    CHECK(car_files && wheel_files && paint_files);
    if (!car_files || !wheel_files || !paint_files) return;
    const auto course_files = gt3r::game::read_course_package(course.blob, vfs, net::gt4_course_format(), m.course);
    CHECK(gt3r::game::install_mod_package(*car_files, choice.package, mods, "Test", "Owner"));
    CHECK(gt3r::game::install_mod_package(*wheel_files, choice.wheels[0].hash, mods, "Rim", "Owner"));
    CHECK(gt3r::game::install_mod_package(course_files, course.offer.hash, mods, "Rain Cup", "Owner"));
    CHECK(gt3r::game::install_livery_package(*paint_files, choice.livery, mods, "Owner"));
    gt3r::Vfs copy(&volume);
    copy.set_course_recipes(course::mod_course_recipes(&volume));
    copy.set_wheel_dirs({"wheel/lod/", "wheel/menu/"});
    copy.scan_mods(mods, nullptr);
    db::SpecDb local([&](const std::string& path) { return copy.read(path); }, [&](const std::string& dir) { return copy.list_dir(dir); });
    const auto rebuilt = net::build_package(local, choice.label);
    CHECK(rebuilt && *rebuilt != *car);
    if (!rebuilt) return;
    net::GameBananaSources index(guest);
    index.installed(Kind::Car, choice.package, choice.label, source, local, copy);
    index.installed(Kind::Course, course.offer.hash, m.course, source, local, copy);
    index.installed(Kind::Wheels, choice.wheels[0].hash, "gb_rim", source, local, copy);
    index.installed(Kind::Livery, choice.livery, "nsx_r_02", source, local, copy);
    choice.package = gt3r::sha256_hex(*rebuilt);
    choice.package_size = u32(rebuilt->size());
    const auto shared = race::load_car_liveries(local, copy);
    const auto& received = shared->of("nsx_r_02");
    CHECK(received.size() == 1);
    if (received.empty()) return;
    CHECK(gt3r::game::build_livery_package(received.front(), textures) == livery);
    gt3r::race::note_livery_hash(choice.livery, received.front().id);
    CHECK(index.describe(m, local, copy, course.offer.hash).car == source);
    net::GameBananaSources restarted(guest);
    m.sources = restarted.describe(m, local, copy, course.offer.hash);
    CHECK(m.sources.car == source && m.sources.course == source && m.sources.wheels[0] == source && m.sources.livery == source);
    const auto next = net::decode_member(net::encode_member(m, true));
    CHECK(next && next->sources.car == source && next->sources.course == source &&
          next->sources.wheels[0] == source && next->sources.livery == source);
    CHECK(gb::sources(guest, kGameBananaGame).empty());
    verify(Kind::Car, choice.label, *rebuilt);
    // A further transfer rewrites embedded images once more.
    auto again = net::parse_package(*rebuilt);
    CHECK(again);
    if (again) {
        for (auto& f : again->files)
            if (f.path.ends_with(".glb")) f.data = gt3r::game::reencode_package_image(f);
        verify(Kind::Car, choice.label, gt3r::game::serialize_mod_package(std::move(*again)));
    }
    choice.package = std::string(64, 'f');
    CHECK(!restarted.describe(m, local, copy, course.offer.hash).car);
    CHECK(!restarted.describe(m, local, copy, std::string(64, 'a')).course);
    restarted.installed(Kind::Livery, choice.livery, "nsx_r_02", {}, local, copy);
    CHECK(!net::GameBananaSources(guest).describe(m, local, copy, course.offer.hash).livery);
    std::filesystem::remove_all(root);
}
