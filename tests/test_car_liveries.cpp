// Liveries on the discs' cars (race/car_liveries.h): a mod's livery folder names a car by its label and one of its
// paints; its pictures, keyed by the car's textures in that paint, go over the body when the car wears it.

#include "test_framework.h"

#include "base/file.h"
#include "base/sha256.h"
#include "formats/model/gltf.h"
#include "formats/model/gtm1.h"
#include "formats/png_writer.h"
#include "formats/texture_pack.h"
#include "game/livery_package.h"
#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/formats/model/mdls.h"
#include "gt4r/race/car_liveries.h"
#include "gt4r/race/car_spec.h"
#include "gt4r/settings/texture_files.h"
#include "gt4r/sim/ai/entrant.h"
#include "race/custom_paints.h"
#include "base/config.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <filesystem>
#include <map>
#include <string>

using namespace gt4r;

namespace {

// The first Gran Turismo 4 disc with showroom models; the test skipped without one.
Disc* livery_disc() {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& d : test::discs())
        if (d->info().game == Game::GT4 && !d->volume().list_dir("car/menu").empty()) return d.get();
    SKIP("no Gran Turismo 4 disc");
}

// The disc's files and its American car database.
struct DiscCars {
    settings::FileReader read;
    db::SpecDb db;
};
DiscCars disc_cars(Disc& disc) {
    gt3r::Volume* vol = &disc.volume();
    const settings::FileReader read = [vol](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = vol->find(path);
        return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
    };
    db::SpecDb db(read, [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    if (db.prologue()) SKIP("no Gran Turismo 4 disc"); // (Prologue's cars: Gran Turismo 3's layout)
    return {read, std::move(db)};
}

} // namespace

TEST(car_livery_on_disc_car) {
    Disc* disc = livery_disc();
    auto [read, db] = disc_cars(*disc);

    // A car with a race model, a showroom model and two paints or more.
    std::string label, model;
    std::vector<u32> paints;
    for (const db::CarEntry& c : db.cars()) {
        paints = race::car_paints(db, c.label);
        if (paints.size() < 2) continue;
        const std::optional<Bytes> lod = read("car/lod/" + c.model), menu = read("car/menu/" + c.model);
        if (!lod || !menu || !car::CarFile::is_car(*lod) || !car::CarFile::is_car(*menu)) continue;
        label = c.label, model = c.model;
        break;
    }
    CHECK(!label.empty());
    if (label.empty()) return;

    // The key of each model's largest body texture in the car's first paint, as the texture dump names it: the race
    // model and the showroom model have textures of their own, so a livery has pictures for both.
    const std::vector<std::string> files = {"car/lod/" + model, "car/menu/" + model};
    char part[16];
    std::snprintf(part, sizeof part, "/paint%02u", paints[0]);
    std::vector<u64> keys;
    for (const std::string& path : files) {
        const std::optional<Bytes> file = read(path);
        u64 key = 0;
        size_t biggest = 0;
        settings::for_each_texture(path, *file, read, [&](const std::string& name, const gt3r::texture_pack::FileTexture& t) {
            if (name != path + part || !t.texture) return;
            const size_t size = size_t(t.texture->width) * t.texture->height;
            if (size > biggest) biggest = size, key = t.key;
        });
        CHECK(key != 0);
        keys.push_back(key);
        std::printf("  %s (%s, %zu paints), paint %u: body texture %s\n", label.c_str(), path.c_str(), paints.size(), paints[0],
                    gt3r::texture_pack::key_name(key).c_str());
    }

    const std::filesystem::path mods = std::filesystem::temp_directory_path() / "gt4r_test_car_liveries" / "mods";
    std::filesystem::remove_all(mods);
    const std::filesystem::path folder = mods / "team" / "liveries" / "stripes";
    std::filesystem::create_directories(folder);
    const std::string ini = "[livery]\nname = Stripes\nmodel = " + label + "\npaint = 0\n";
    CHECK(gt3r::write_host_file((folder / "livery.ini").string(), Bytes(ini.begin(), ini.end())));
    for (u64 key : keys)
        CHECK(gt3r::write_host_file((folder / ("body-" + gt3r::texture_pack::key_name(key) + ".png")).string(),
                                    gt3r::encode_png(8, 8, std::vector<u32>(64, 0xFFFF00FFu))));
    const std::string alone = "[livery]\nmodel = " + label + "\ncolor = #102030\n"; // (a colour: after the livery, by name)
    CHECK(gt3r::write_host_file((mods / "team" / "liveries" / "x_colour.ini").string(), Bytes(alone.begin(), alone.end())));

    gt3r::Vfs vfs(&disc->volume());
    vfs.scan_mods(mods.string(), nullptr);
    std::shared_ptr<gt3r::race::CustomPaints> liveries = race::load_car_liveries(db, vfs);
    CHECK(liveries->size() == 2 && liveries->errors().empty());
    CHECK(liveries->disc_count(label) == int(paints.size()));
    gt3r::race::set_custom_paints(liveries);

    // The choice past the car's paints is the livery, on its paint, then the colour; past those, the car's paints again.
    const race::CarPaint worn = race::car_paint(db, label, u32(paints.size()));
    CHECK(worn.livery && !worn.computed && worn.paint == paints[0] && worn.index == 0);
    const race::CarPaint plain = race::car_paint(db, label, 1);
    CHECK(!plain.livery && !plain.computed && plain.paint == paints[1] && plain.index == 1);
    const race::CarPaint colour = race::car_paint(db, label, u32(paints.size() + 1));
    CHECK(!colour.livery && colour.computed && colour.computed->rgb == 0x302010u && colour.computed->finish == colour.index);
    const race::CarPaint past = race::car_paint(db, label, u32(paints.size() + 2));
    CHECK(!past.livery && !past.computed && past.index == int((paints.size() + 2) % paints.size()));

    // By name: a paint, a livery by its name or folder; and the name a file keeps a livery's choice by.
    {
        std::vector<std::string> own;
        for (size_t i = 0; i < paints.size(); ++i) own.push_back("Paint " + std::to_string(i));
        const int first = int(own.size());
        CHECK(race::pick_named(label, own, "paint 1") == 1 && race::pick_named(label, own, "STRIPES") == first);
        CHECK(race::pick_named(label, own, "no such") == -1 && race::pick_named(label, own, "") == -1);
        CHECK(race::livery_pick_name(label, own, first) == "Stripes" && race::livery_pick_name(label, own, 1).empty());
        CHECK(race::livery_pick_name(label, own, first + 2).empty());
    }

    // A grid of the same car, its paints left to the race: each wears another of its paints and liveries, and the car over
    // them all any of those.
    {
        const sim::Program program = sim::Program::load(*disc);
        sim::Equipment stock;
        CHECK(sim::stock_car(db, program, label, stock));
        stock.set_b(0x18, 0xFF);
        const int own = sim::ai::paint_count(db, stock), all = sim::ai::choice_count(db, stock) + int(race::listed_liveries(db, label).size());
        std::vector<sim::Equipment> grid(size_t(all) + 1, stock);
        float turn = 0;
        sim::ai::choose_paints(db, grid, [&turn]() { return turn = std::fmod(turn + 0.37f, 1.0f); });
        std::set<int> wears;
        for (size_t i = 0; i < size_t(all); ++i) wears.insert(grid[i].b(0x18));
        CHECK(int(wears.size()) == all && wears.count(own) && wears.count(own + 1) && !wears.count(0xFF));
        CHECK(wears.count(grid.back().b(0x18)));
    }

    // Each body decoded in that paint with the livery: the picture covers the texture it is keyed by.
    for (const std::string& path : files) {
        if (!worn.livery) break;
        const std::optional<Bytes> file = read(path);
        const car::CarFile c = car::CarFile::parse(*file);
        std::optional<Bytes> beside;
        ByteSpan pat = c.body_paint && c.body_paint < file->size() ? ByteSpan(*file).subspan(c.body_paint)
                                                                    : ((beside = read(path + ".pat")) ? ByteSpan(*beside) : ByteSpan{});
        const Bytes painted = car::painted_file(*file, pat, worn.paint);
        const ByteSpan body = ByteSpan(painted).subspan(c.body);
        mdls::Scene sc;
        sc.resolve_callbacks = true;
        mdls::Converted converted(body, sc);
        gt3r::gtm1::Options o;
        o.livery = worn.livery.get();
        const gt3r::scene::Model m = converted.build(o, label);
        size_t covered = 0;
        for (const gt3r::scene::Texture& t : m.textures)
            if (t.livery_cover) ++covered;
        CHECK(covered >= 1);
    }
    gt3r::race::set_custom_paints(nullptr);
    std::filesystem::remove_all(mods.parent_path());
}

// A livery travels online as a package of what was painted (the engine's game/livery_package.h), built and checked against this
// disc's textures of the car, and installed with the mods' liveries, where its hash finds it.
TEST(car_livery_package_disc) {
    Disc* disc = livery_disc();
    auto [read, db] = disc_cars(*disc);
    std::string label;
    std::vector<u32> paints;
    for (const db::CarEntry& c : db.cars()) {
        paints = race::car_paints(db, c.label);
        if (paints.size() >= 2 && read("car/lod/" + c.model) && read("car/menu/" + c.model)) {
            label = c.label;
            break;
        }
    }
    CHECK(!label.empty());
    if (label.empty()) return;
    const gt3r::game::LiveryTexturesOf textures = [&](const std::string& model, int paint) {
        return race::car_livery_textures(db, read, model, paint);
    };
    const std::map<u64, gt3r::scene::Texture> body = textures(label, 0);
    CHECK(!body.empty() && textures(label, int(paints.size())).empty() && textures("no_such_car", 0).empty());
    if (body.empty()) return;
    std::string upper = label;
    for (char& c : upper) c = char(std::toupper(static_cast<unsigned char>(c)));
    CHECK(textures(upper, 0).size() == body.size());
    auto biggest = body.begin();
    for (auto it = body.begin(); it != body.end(); ++it)
        if (size_t(it->second.width) * it->second.height > size_t(biggest->second.width) * biggest->second.height) biggest = it;

    // The texture with a painted block in a corner: only that block travels.
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "gt4r_test_car_livery_package";
    std::filesystem::remove_all(root);
    const std::filesystem::path folder = root / "mods" / "team" / "liveries" / "block";
    std::filesystem::create_directories(folder);
    const std::string ini = "[livery]\nname = Block\nmodel = " + label + "\npaint = 0\n";
    CHECK(gt3r::write_host_file((folder / "livery.ini").string(), Bytes(ini.begin(), ini.end())));
    const gt3r::scene::Texture& t = biggest->second;
    std::vector<u32> pic(t.rgba.begin(), t.rgba.end());
    for (u32 y = 0; y < t.height / 4; ++y)
        for (u32 x = 0; x < t.width / 4; ++x) pic[size_t(y) * t.width + x] = 0xFFFF00FFu;
    CHECK(gt3r::write_host_file((folder / ("side-" + gt3r::texture_pack::key_name(biggest->first) + ".png")).string(),
                                gt3r::encode_png(t.width, t.height, pic)));
    gt3r::Vfs vfs(&disc->volume());
    vfs.scan_mods((root / "mods").string(), nullptr);
    gt3r::race::set_custom_paints(race::load_car_liveries(db, vfs));
    const gt3r::race::CustomPaint* lp = gt3r::race::custom_paints()->at(gt3r::to_lower(label), int(paints.size()));
    CHECK(lp && lp->pictures);
    if (!lp) return;
    std::string err;
    const std::optional<Bytes> blob = gt3r::game::build_livery_package(*lp, textures, &err);
    CHECK(blob.has_value());
    if (!blob) return;
    const std::optional<gt3r::game::LiveryPackage> pkg = gt3r::game::parse_livery_package(*blob, &err);
    CHECK(pkg && pkg->files.size() == 2);
    if (!pkg) return;
    CHECK(gt3r::game::validate_livery_package(*pkg, textures, gt3r::to_lower(label), &err));
    CHECK(!gt3r::game::validate_livery_package(*pkg, textures, "no_such_car", &err));
    std::printf("  %s: %zu bytes (%ux%u texture)\n", label.c_str(), blob->size(), t.width, t.height);

    // Installed beside the mods' liveries: found by the hash's id, after the car's paints.
    const std::string hash = gt3r::sha256_hex(*blob);
    const std::filesystem::path mods = root / "received";
    CHECK(gt3r::game::install_livery_package(*pkg, hash, mods.string(), "Pat", &err).has_value());
    gt3r::Vfs there(&disc->volume());
    there.scan_mods(mods.string(), nullptr);
    gt3r::race::set_custom_paints(race::load_car_liveries(db, there));
    const int k = gt3r::race::custom_paints()->index_of_livery(gt3r::to_lower(label), gt3r::game::downloaded_livery_id(hash));
    CHECK(k == int(paints.size()));
    CHECK(k >= 0 && race::car_paint(db, label, u32(k)).livery && race::car_paint(db, label, u32(k)).index == 0);
    gt3r::race::set_custom_paints(nullptr);
    std::filesystem::remove_all(root);
}

// A colour of a mod's: the paint it takes the finish of, its majority colour made the new one in the paint file.
TEST(car_colour_computed_disc) {
    Disc* disc = livery_disc();
    auto [read, db] = disc_cars(*disc);
    const auto pat_of = [&](const std::string& path, std::optional<Bytes>& file, std::optional<Bytes>& side) -> ByteSpan {
        file = read(path);
        if (!file || !car::CarFile::is_car(*file)) return {};
        const car::CarFile c = car::CarFile::parse(*file);
        if (c.body_paint && c.body_paint < file->size()) return ByteSpan(*file).subspan(c.body_paint);
        side = read(path + ".pat");
        return side ? ByteSpan(*side) : ByteSpan{};
    };
    // A car whose first paint is one colour, and one with a paint of two (its chip's second colour has a kind).
    std::string single, multi;
    u32 multi_paint = 0;
    for (const db::CarEntry& c : db.cars()) {
        const std::vector<u32> paints = race::car_paints(db, c.label);
        if (paints.size() < 3) continue;
        std::optional<Bytes> f, side;
        if (car::paint_count(pat_of("car/lod/" + c.model, f, side)) < paints.size()) continue;
        if (single.empty() && (race::paint_chip(db, c.label, paints[0])[1] >> 24) == 0) single = c.label;
        for (size_t i = 0; i < paints.size() && multi.empty(); ++i)
            if ((race::paint_chip(db, c.label, paints[i])[1] >> 24) != 0) multi = c.label, multi_paint = u32(i);
        if (!single.empty() && !multi.empty()) break;
    }
    CHECK(!single.empty() && !multi.empty());
    if (single.empty() || multi.empty()) return;

    const std::filesystem::path mods = std::filesystem::temp_directory_path() / "gt4r_test_car_colours" / "mods";
    std::filesystem::remove_all(mods);
    std::filesystem::create_directories(mods / "team" / "liveries");
    const std::string green = "[livery]\nname = Green\nmodel = " + single + "\ncolor = #10C020\nfinish = 0\n";
    const std::string two = "[livery]\nname = Green top\nmodel = " + multi + "\ncolor = #10C020\nfinish = " + std::to_string(multi_paint) + "\n";
    CHECK(gt3r::write_host_file((mods / "team" / "liveries" / "green.ini").string(), Bytes(green.begin(), green.end())));
    CHECK(gt3r::write_host_file((mods / "team" / "liveries" / "two.ini").string(), Bytes(two.begin(), two.end())));
    gt3r::Vfs vfs(&disc->volume());
    vfs.scan_mods(mods.string(), nullptr);
    gt3r::race::set_custom_paints(race::load_car_liveries(db, vfs));

    // The palette colours a paint file's paint `paint` writes, by their place in the file.
    const auto words = [](ByteSpan pat, u32 paint) {
        std::map<size_t, u32> out;
        const u32 patches = u32(pat[0x12]) | u32(pat[0x13]) << 8;
        const auto rd = [&](size_t o) { return u32(pat[o]) | u32(pat[o + 1]) << 8 | u32(pat[o + 2]) << 16 | u32(pat[o + 3]) << 24; };
        for (u32 k = 0; k < patches; ++k) {
            const size_t at = rd(0x20 + 4 * (size_t(paint) * patches + k));
            const u32 target = rd(at), bytes = rd(at + 4);
            for (u32 j = (4 - target % 4) % 4; j + 4 <= bytes; j += 4) out[at + 8 + j] = rd(at + 8 + j);
        }
        return out;
    };
    for (const std::string& label : {single, multi}) {
        const std::vector<u32> paints = race::car_paints(db, label);
        const race::CarPaint cp = race::car_paint(db, label, u32(paints.size()));
        CHECK(cp.computed && !cp.livery);
        if (!cp.computed) continue;
        CHECK(cp.computed->finish == (label == single ? 0 : int(multi_paint)) && cp.paint == paints[size_t(cp.computed->finish)]);
        CHECK(cp.computed->finish_colours.size() == (label == single ? 1u : 2u) || (label == multi && cp.computed->finish_colours.size() > 2));
        const db::CarEntry* e = nullptr;
        const std::vector<db::CarEntry> cars = db.cars();
        for (const db::CarEntry& c : cars)
            if (c.label == label) e = &c;
        std::optional<Bytes> f, side;
        const ByteSpan pat = pat_of("car/lod/" + e->model, f, side);
        const Bytes recoloured = race::computed_pat(pat, *cp.computed);
        CHECK(recoloured.size() == pat.size());
        // Only the finish paint's colours change; the changed ones lean to green, the rest of a two-colour paint stays.
        const std::map<size_t, u32> before = words(pat, cp.paint), after = words(recoloured, cp.paint);
        size_t changed = 0, kept = 0, outside = 0;
        double sum[3] = {0, 0, 0};
        std::set<size_t> mine; // the bytes of the finish paint's patches
        {
            const u32 patches = u32(pat[0x12]) | u32(pat[0x13]) << 8;
            const auto rd = [&](size_t o) { return u32(pat[o]) | u32(pat[o + 1]) << 8 | u32(pat[o + 2]) << 16 | u32(pat[o + 3]) << 24; };
            for (u32 k = 0; k < patches; ++k) {
                const size_t at = rd(0x20 + 4 * (size_t(cp.paint) * patches + k));
                for (u32 j = 0; j < rd(at + 4); ++j) mine.insert(at + 8 + j);
            }
        }
        for (size_t i = 0; i < pat.size(); ++i)
            if (pat[i] != recoloured[i] && !mine.count(i)) ++outside;
        for (const auto& [at, w] : before) {
            const u32 n = after.at(at);
            if ((n & 0xFFFFFFu) == (w & 0xFFFFFFu)) {
                ++kept;
                continue;
            }
            CHECK((n >> 24) == (w >> 24));
            ++changed;
            for (int k = 0; k < 3; ++k) sum[k] += double((n >> (8 * k)) & 0xFF);
        }
        std::printf("  %s (%zu paints) paint %u: %zu colours changed, %zu kept (green %.0f, red %.0f, blue %.0f)\n", label.c_str(), paints.size(), cp.paint, changed, kept,
                    changed ? sum[1] / double(changed) : 0.0, changed ? sum[0] / double(changed) : 0.0, changed ? sum[2] / double(changed) : 0.0);
        CHECK(changed > 0 && outside == 0);
        CHECK(sum[1] > sum[0] && sum[1] > sum[2]);
        if (label == multi) CHECK(kept > 0);
        // The body built in it.
        const car::CarFile c = car::CarFile::parse(*f);
        const Bytes painted = c.painted(*f, recoloured, cp.paint);
        CHECK(painted != car::painted_file(*f, pat, cp.paint));
    }
    // Another player's colour on a car no mod here names: added for the session, once.
    std::string other;
    for (const db::CarEntry& c : db.cars())
        if (c.label != single && c.label != multi && race::car_paints(db, c.label).size() >= 2) {
            other = c.label;
            break;
        }
    const size_t count = race::car_paints(db, other).size();
    const int k = race::received_colour(db, other, 0x2040F0u, 1);
    CHECK(k == int(count) && race::received_colour(db, other, 0x2040F0u, 1) == k && race::received_colour(db, other, 0x2040F0u, int(count)) < 0);
    const race::CarPaint got = race::car_paint(db, other, u32(std::max(k, 0)));
    CHECK(got.computed && got.computed->rgb == 0x2040F0u && got.index == 1 && race::listed_liveries(db, other).empty());
    gt3r::race::set_custom_paints(nullptr);
    std::filesystem::remove_all(mods.parent_path());
}

namespace {

// A .glb of one textured triangle in a paint material: a body of a mod car's own.
Bytes textured_glb(const std::vector<u32>& px) {
    const float pos[9] = {0.5f, 0.2f, 1, 1, 0.2f, 1, 0.5f, 1, 1}, uv[6] = {0.1f, 0.1f, 0.9f, 0.1f, 0.1f, 0.9f};
    const u16 idx[4] = {0, 1, 2, 0};
    const Bytes png = gt3r::encode_png(4, 4, px);
    Bytes bin(68 + png.size());
    std::memcpy(bin.data(), pos, 36), std::memcpy(bin.data() + 36, uv, 24), std::memcpy(bin.data() + 60, idx, 8);
    std::memcpy(bin.data() + 68, png.data(), png.size());
    while (bin.size() % 4) bin.push_back(0);
    std::string js = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],"meshes":[{"primitives":[)"
                     R"({"attributes":{"POSITION":0,"TEXCOORD_0":1},"indices":2,"material":0}]}],)"
                     R"("materials":[{"name":"car_paint","pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}],)"
                     R"("textures":[{"source":0}],"images":[{"name":"skin","mimeType":"image/png","bufferView":3}],"buffers":[{"byteLength":)" +
                     std::to_string(bin.size()) + R"(}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},)"
                     R"({"buffer":0,"byteOffset":36,"byteLength":24},{"buffer":0,"byteOffset":60,"byteLength":6},)"
                     R"({"buffer":0,"byteOffset":68,"byteLength":)" + std::to_string(png.size()) +
                     R"(}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},)"
                     R"({"bufferView":1,"componentType":5126,"count":3,"type":"VEC2"},)"
                     R"({"bufferView":2,"componentType":5123,"count":3,"type":"SCALAR"}]})";
    while (js.size() % 4) js += ' ';
    Bytes out;
    auto put32 = [&](u32 v) {
        for (int k = 0; k < 4; ++k) out.push_back(u8(v >> (8 * k)));
    };
    out.insert(out.end(), {'g', 'l', 'T', 'F'});
    put32(2), put32(u32(28 + js.size() + bin.size())), put32(u32(js.size())), put32(0x4E4F534A);
    out.insert(out.end(), js.begin(), js.end());
    put32(u32(bin.size())), put32(0x004E4942);
    out.insert(out.end(), bin.begin(), bin.end());
    return out;
}

bool write_text(const std::filesystem::path& p, const std::string& t) {
    std::filesystem::create_directories(p.parent_path());
    return gt3r::write_host_file(p.string(), Bytes(t.begin(), t.end()));
}

} // namespace

// Mod cars' liveries: one with a body of its own is keyed by its .glb's images, in its [paints]; one on its body car's model
// by that model's textures. Both build packages others can check.
TEST(car_livery_mod_cars_disc) {
    Disc* disc = livery_disc();
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "gt4r_test_car_livery_mod_cars";
    std::filesystem::remove_all(root);
    const std::filesystem::path mods = root / "mods";
    const std::string donor = "impreza_wrx_sti_00";
    CHECK(write_text(mods / "cars_mod" / "cars" / "gt4r_livery_own_26.ini",
                     "[car]\nlabel = gt4r_livery_own_26\nname = Own `26\ndonor = " + donor +
                         "\n[model]\nfile = models/body.glb\n[paints]\nWhite = #FFFFFF\nBlue = #0080FF\n"));
    CHECK(write_text(mods / "cars_mod" / "cars" / "gt4r_livery_shell_26.ini",
                     "[car]\nlabel = gt4r_livery_shell_26\nname = Shell `26\ndonor = " + donor + "\n[body]\nlength_mm = 4800\n"));
    const std::vector<u32> grey(16, 0xFF808080u);
    std::filesystem::create_directories(mods / "cars_mod" / "models");
    CHECK(gt3r::write_host_file((mods / "cars_mod" / "models" / "body.glb").string(), textured_glb(grey)));
    gt3r::Vfs vfs(&disc->volume());
    vfs.scan_mods(mods.string(), nullptr);
    const settings::FileReader read = [&vfs](const std::string& path) { return vfs.read(path); };
    db::SpecDb db(read, [&disc](const std::string& dir) { return disc->volume().list_dir(dir); }, "american");
    if (db.prologue()) SKIP("no Gran Turismo 4 disc");
    CHECK(db.mod_cars().def("gt4r_livery_own_26") && db.mod_cars().def("gt4r_livery_shell_26"));
    const gt3r::game::LiveryTexturesOf textures = [&](const std::string& model, int paint) {
        return race::car_livery_textures(db, read, model, paint);
    };

    // The body of its own: its one image, in either of its paints; none past them.
    CHECK(race::car_paints(db, "gt4r_livery_own_26").size() == 2);
    const std::map<u64, gt3r::scene::Texture> own = textures("gt4r_livery_own_26", 1);
    CHECK(own.size() == 1 && own.begin()->second.width == 4 && textures("gt4r_livery_own_26", 0).size() == 1);
    CHECK(textures("gt4r_livery_own_26", 2).empty());
    // The borrowed body: its body car's textures.
    std::set<u64> shell, body;
    for (const auto& [k, t] : textures("gt4r_livery_shell_26", 0)) shell.insert(k);
    for (const auto& [k, t] : textures(donor, 0)) body.insert(k);
    CHECK(!shell.empty() && shell == body);
    if (own.empty()) return;

    // A livery on the body of its own, in its second paint: half its picture painted.
    std::vector<u32> painted = grey;
    for (size_t i = 0; i < 8; ++i) painted[i] = 0xFF0000FFu;
    const std::filesystem::path folder = mods / "team" / "liveries" / "red_top";
    CHECK(write_text(folder / "livery.ini", "[livery]\nname = Red top\nmodel = gt4r_livery_own_26\npaint = 1\nchip = #C00102, #FFFFFF\n"));
    CHECK(gt3r::write_host_file((folder / ("skin-" + gt3r::texture_pack::key_name(own.begin()->first) + ".png")).string(),
                                gt3r::encode_png(4, 4, painted)));
    vfs.scan_mods(mods.string(), nullptr);
    gt3r::race::set_custom_paints(race::load_car_liveries(db, vfs));
    const race::CarPaint worn = race::car_paint(db, "gt4r_livery_own_26", 2);
    CHECK(worn.livery && worn.index == 1);
    const gt3r::race::CustomPaint* lp = gt3r::race::custom_paints()->at("gt4r_livery_own_26", 2);
    CHECK(lp && lp->pictures);
    CHECK(lp && race::livery_chip(*lp) == (std::array<u32, 4>{0x010201C0, 0x01FFFFFF, 0, 0}));
    if (lp) {
        std::string err;
        const std::optional<Bytes> blob = gt3r::game::build_livery_package(*lp, textures, &err);
        const std::optional<gt3r::game::LiveryPackage> pkg = blob ? gt3r::game::parse_livery_package(*blob, &err) : std::nullopt;
        CHECK(pkg && pkg->files.size() == 2 && gt3r::game::validate_livery_package(*pkg, textures, "gt4r_livery_own_26", &err));
        if (!pkg) std::printf("  %s\n", err.c_str());
    }
    // Drawn: the body's texture covered.
    if (worn.livery) {
        gt3r::GlbOptions go;
        go.livery = worn.livery.get();
        const gt3r::scene::Model m = gt3r::load_glb(textured_glb(grey), go);
        CHECK(std::any_of(m.textures.begin(), m.textures.end(), [](const gt3r::scene::Texture& t) { return t.livery_cover; }));
    }
    gt3r::race::set_custom_paints(nullptr);
    std::filesystem::remove_all(root);
}

// Arcade's color page lists a car's liveries after the paints it shows; a car whose last paint the car table hides
// (GENERIC_CAR +0x12 bit 2) has its liveries one place sooner there than in its paint choices.
TEST(car_livery_arcade_places_disc) {
    Disc* disc = livery_disc();
    auto [read, db] = disc_cars(*disc);

    // A car that hides a paint, with a race model in its first paint.
    std::string label, path;
    std::vector<u32> paints;
    for (const db::CarEntry& c : db.cars()) {
        paints = race::car_paints(db, c.label);
        if (paints.size() < 2 || race::paints_shown(db, c.label) != int(paints.size()) - 1) continue;
        const std::optional<Bytes> lod = read("car/lod/" + c.model);
        if (!lod || !car::CarFile::is_car(*lod)) continue;
        label = c.label, path = "car/lod/" + c.model;
        break;
    }
    CHECK(!label.empty());
    if (label.empty()) return;
    char part[16];
    std::snprintf(part, sizeof part, "/paint%02u", paints[0]);
    u64 key = 0;
    settings::for_each_texture(path, *read(path), read, [&](const std::string& name, const gt3r::texture_pack::FileTexture& t) {
        if (name == path + part && t.texture && !key) key = t.key;
    });
    CHECK(key != 0);
    std::printf("  %s: %zu paints, %d shown\n", label.c_str(), paints.size(), race::paints_shown(db, label));

    const std::filesystem::path mods = std::filesystem::temp_directory_path() / "gt4r_test_car_livery_places" / "mods";
    std::filesystem::remove_all(mods);
    const std::filesystem::path folder = mods / "team" / "liveries" / "stripes";
    std::filesystem::create_directories(folder);
    const std::string ini = "[livery]\nname = Stripes\nmodel = " + label + "\npaint = 0\n";
    CHECK(gt3r::write_host_file((folder / "livery.ini").string(), Bytes(ini.begin(), ini.end())));
    CHECK(gt3r::write_host_file((folder / ("body-" + gt3r::texture_pack::key_name(key) + ".png")).string(),
                                gt3r::encode_png(8, 8, std::vector<u32>(64, 0xFFFF00FFu))));
    gt3r::Vfs vfs(&disc->volume());
    vfs.scan_mods(mods.string(), nullptr);
    gt3r::race::set_custom_paints(race::load_car_liveries(db, vfs));

    const int n = int(paints.size()), shown = n - 1;
    CHECK(race::listed_liveries(db, label).size() == 1);
    CHECK(race::pick_of_place(db, label, 0) == 0 && race::place_of_pick(db, label, 0) == 0);
    CHECK(race::pick_of_place(db, label, shown) == n); // the livery
    CHECK(race::place_of_pick(db, label, n) == shown);
    CHECK(race::car_paint(db, label, u32(race::pick_of_place(db, label, shown))).livery != nullptr);
    gt3r::race::set_custom_paints(nullptr);
    CHECK(race::listed_liveries(db, label).empty() && race::pick_of_place(db, label, shown) == shown);
    std::filesystem::remove_all(mods.parent_path());
}
