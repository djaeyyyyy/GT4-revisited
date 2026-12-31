// Course recipes (formats/course/course_recipe.*, docs/formats/course.md "Course recipes"): a recipe that names only its
// base gives that course's files byte for byte on every disc; parts replace their slots; a wet road changes only the
// road's wet flags and Env0's wet settings, and the road query then reports the wet surfaces; a mod of INI files alone
// lists its course, serves its files and gives it a COURSE row with its surface.

#include "test_framework.h"

#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/course_glb.h"
#include "gt4r/formats/course/course_recipe.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/db/mod_events.h"
#include "game/data/mod_events.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/sim/ground.h"
#include "gt4r/net/course_package.h"

#include "base/config.h"
#include "base/file.h"
#include "formats/png_writer.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>

using namespace gt4r;

namespace {

Bytes bytes_of(std::string_view s) { return Bytes(s.begin(), s.end()); }

// A small course file: slot 1 "MDLS" and the given slots holding their own text, in that order.
Bytes small_course(const std::string& name, std::initializer_list<int> slots) {
    std::vector<std::pair<int, Bytes>> s;
    s.emplace_back(course::kSlotWorld, bytes_of("MDLS " + name + " scenery"));
    for (int slot : slots) s.emplace_back(slot, bytes_of(name + " " + std::to_string(slot)));
    return course::write_course_file(s);
}

std::string section_text(const Bytes& file, int slot) {
    const ByteSpan b = course::CourseFile::parse(file).section(file, slot);
    return std::string(b.begin(), b.end());
}

using test::throws;

std::optional<Bytes> read_of(Disc& disc, const std::string& path) {
    const gt3r::Volume::Entry* e = disc.volume().find(path);
    return e ? std::optional<Bytes>(disc.volume().read(*e)) : std::nullopt;
}

course::RecipeSources disc_sources(Disc& disc) {
    course::RecipeSources s;
    s.course = [&disc](const std::string& l) { return read_of(disc, "crs/" + l); };
    s.drivers = [&disc](const std::string& l) { return read_of(disc, "crs/" + l + ".ad"); };
    s.file = [](const std::string&) { return std::optional<Bytes>(); };
    return s;
}

} // namespace

TEST(course_recipe_parts_table) {
    // Every slot in one part at most; slot 1 (the scenery) and 55 (the road) in theirs.
    std::set<int> seen;
    for (const gt3r::course::CoursePartRole& r : course::gt4_course_part_roles())
        for (int slot : r.slots) {
            CHECK(slot > 0 && slot < course::kSlotCount);
            CHECK(seen.insert(slot).second);
        }
    CHECK(course::gt4_course_part_role("scenery") && course::gt4_course_part_role("road") && !course::gt4_course_part_role("driver_params"));
    const auto has = [](const char* part, int slot) {
        const gt3r::course::CoursePartRole* r = course::gt4_course_part_role(part);
        return r && std::find(r->slots.begin(), r->slots.end(), slot) != r->slots.end();
    };
    CHECK(has("scenery", 1) && has("scenery", 29) && has("scenery", 37) && has("scenery", 8) && has("road", 55) && has("road", 47) &&
          has("road", 51) && has("road", 52) && has("road_reflection", 50) && has("environment", 32) && has("sky", 23));
    // The surface keys.
    const auto surface = [](const char* text) { return course::mod_course_surface(gt3r::IniDocument::parse(text)); };
    CHECK(!surface("[course]\nname = x\n"));
    CHECK(surface("[course]\nsurface = tarmac\n") == u8(0) && surface("[course]\nsurface = Dirt\n") == u8(2) &&
          surface("[course]\nsurface = snow\n") == u8(3));
    CHECK(surface("[conditions]\nroad = wet\n") == u8(1) && surface("[course]\nsurface = tarmac\n[conditions]\nroad = wet\n") == u8(1));
    CHECK(surface("[conditions]\nroad = dry\n") == u8(0) && surface("[course]\nsurface = snow\n[conditions]\nroad = dry\n") == u8(3));
    CHECK(throws([&] { surface("[course]\nsurface = ice\n"); }));
    CHECK(throws([&] { surface("[course]\nsurface = snow\n[conditions]\nroad = wet\n"); }));
    CHECK(throws([&] { surface("[conditions]\nroad = damp\n"); }));
}

TEST(course_recipe_small) {
    // Two made-up courses and a mod's files.
    std::map<std::string, Bytes> courses = {{"one", small_course("one", {2, 21, 23, 33, 55, 30})},
                                            {"two", small_course("two", {24, 21, 2, 50, 26})}};
    std::map<std::string, Bytes> files = {{"parts/sky.bin", small_course("file", {21, 23, 24})}};
    course::RecipeSources s;
    s.course = [&](const std::string& l) { return courses.count(l) ? std::optional<Bytes>(courses[l]) : std::nullopt; };
    s.drivers = [&](const std::string& l) { return l == "one" ? std::optional<Bytes>(bytes_of("one.ad")) : std::nullopt; };
    s.file = [&](const std::string& p) { return files.count(p) ? std::optional<Bytes>(files[p]) : std::nullopt; };
    const auto build = [&](const std::string& text) { return course::build_course_recipe(gt3r::IniDocument::parse(text), "mine", s); };
    const auto drivers = [&](const std::string& text) { return course::build_course_recipe_drivers(gt3r::IniDocument::parse(text), "mine", s); };

    CHECK(build("[course]\nbase = one\n") == courses["one"]);
    CHECK(drivers("[course]\nbase = one\n") == bytes_of("one.ad") && !drivers("[course]\nbase = two\n"));
    // The sky from "two": its slots 21 and 24, slot 23 taken out (two has none); the rest one's, in one's order.
    const Bytes sky = build("[course]\nbase = one\n[parts]\nsky = two\n");
    CHECK(section_text(sky, 21) == "two 21" && section_text(sky, 24) == "two 24" && section_text(sky, 23).empty());
    for (int slot : {1, 2, 30, 33, 55}) CHECK(section_text(sky, slot) == section_text(courses["one"], slot));
    // The road from "two": its drivers' file goes with it; a file's sky.
    CHECK(!drivers("[course]\nbase = one\n[parts]\nroad = two\n") && drivers("[course]\nbase = two\n[parts]\nroad = one\n") == bytes_of("one.ad"));
    const Bytes from_file = build("[course]\nbase = two\n[parts]\nsky = parts/sky.bin\nbillboards = one\n");
    CHECK(section_text(from_file, 21) == "file 21" && section_text(from_file, 23) == "file 23" && section_text(from_file, 30) == "one 30");
    // The mod's own file as the start.
    const Bytes two_with_billboards = build("[course]\nbase = two\n[parts]\nbillboards = one\n");
    // [weather] is kept beside the course file, not in it: the same bytes with or without it.
    CHECK(build("[course]\nbase = two\n[parts]\nbillboards = one\n[weather]\nrain = heavy\nlightning = on\ndarkness = 0.3\n") ==
          two_with_billboards);
    files["files/crs/mine"] = courses["two"];
    files["files/crs/mine.ad"] = bytes_of("mine.ad");
    CHECK(build("[parts]\nbillboards = one\n") == two_with_billboards);
    CHECK(drivers("[parts]\nbillboards = one\n") == bytes_of("mine.ad"));
    // Refusals.
    CHECK(throws([&] { build("[course]\nbase = one\n"); }));     // a base and a file of its own
    files.erase("files/crs/mine");
    CHECK(throws([&] { build("[parts]\nsky = one\n"); }));        // neither
    CHECK(throws([&] { build("[course]\nbase = three\n"); }));   // no such course
    CHECK(throws([&] { build("[course]\nbase = one\n[parts]\nweather = two\n"); }));
    CHECK(throws([&] { build("[course]\nbase = one\n[parts]\nsky = parts/none.glb\n"); }));
    CHECK(throws([&] { build("[course]\nbase = one\n[conditions]\nroad = wet\n"); })); // "one 55" is no RNW4
    CHECK(throws([&] { build("[course]\nbase = one\n[conditions]\nlike = two\n"); })); // no Env0
    CHECK(throws([&] { build("[course]\nbase = one\n[parts]\nscenery = two\nsky = \n"); }));
    files["parts/no.bin"] = bytes_of("not a course");
    CHECK(throws([&] { build("[course]\nbase = one\n[parts]\nsky = parts/no.bin\n"); }));
}

// base = X gives X's files byte for byte, every course of every disc given.
TEST(disc_course_recipe_identical) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        const auto start = std::chrono::steady_clock::now();
        const course::RecipeSources s = disc_sources(*disc);
        size_t courses = 0, failed = 0, with_drivers = 0;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 4, "crs/") != 0 || e.path.find('/', 4) != std::string::npos || e.path.find('.') != std::string::npos) continue;
            const Bytes data = disc->volume().read(e);
            if (!course::CourseFile::looks_like_course(data)) continue;
            const std::string label = e.path.substr(4);
            const gt3r::IniDocument ini = gt3r::IniDocument::parse("[course]\nbase = " + label + "\n");
            ++courses;
            const std::optional<Bytes> ad = course::build_course_recipe_drivers(ini, "mine", s);
            if (course::build_course_recipe(ini, "mine", s) != data || ad != read_of(*disc, e.path + ".ad"))
                std::printf("  %s differs\n", label.c_str()), ++failed;
            with_drivers += ad.has_value();
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::printf("  %s: %zu courses (%zu with a drivers' file), %.1f s\n", disc->info().key.c_str(), courses, with_drivers, seconds);
        CHECK(courses >= 60);
        CHECK(failed == 0);
    }
}

// Autumn Ring with Tsukuba's road and the wet Tsukuba's sky; then Autumn Ring made wet like the wet Tsukuba.
TEST(disc_course_recipe_parts_and_wet) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t checked = 0;
    for (const auto& disc : test::discs()) {
        const std::optional<Bytes> autumn = read_of(*disc, "crs/autumn"), tsukuba = read_of(*disc, "crs/tsukuba"),
                                   wet = read_of(*disc, "crs/tsukuba_wet");
        if (disc->info().game != Game::GT4 || !autumn || !tsukuba || !wet) continue;
        ++checked;
        const course::RecipeSources s = disc_sources(*disc);
        const course::CourseFile fa = course::CourseFile::parse(*autumn), ft = course::CourseFile::parse(*tsukuba),
                                 fw = course::CourseFile::parse(*wet);

        // The parts.
        const gt3r::IniDocument parts = gt3r::IniDocument::parse("[course]\nbase = autumn\n[parts]\nroad = tsukuba\nsky = tsukuba_wet\n");
        const Bytes mixed = course::build_course_recipe(parts, "mine", s);
        const course::CourseFile fm = course::CourseFile::parse(mixed);
        const auto in = [](const char* part, int slot) {
            const gt3r::course::CoursePartRole* r = course::gt4_course_part_role(part);
            return std::find(r->slots.begin(), r->slots.end(), slot) != r->slots.end();
        };
        for (int slot = 1; slot < course::kSlotCount; ++slot) {
            const ByteSpan want = in("road", slot) ? ft.section(*tsukuba, slot) : in("sky", slot) ? fw.section(*wet, slot) : fa.section(*autumn, slot);
            const ByteSpan got = fm.section(mixed, slot);
            CHECK(got.size() == want.size() && std::equal(got.begin(), got.end(), want.begin()));
        }
        CHECK(course::build_course_recipe_drivers(parts, "mine", s) == read_of(*disc, "crs/tsukuba.ad"));

        // Wet.
        const gt3r::IniDocument wet_ini = gt3r::IniDocument::parse("[course]\nbase = autumn\n[conditions]\nroad = wet\nlike = tsukuba_wet\n");
        const Bytes made = course::build_course_recipe(wet_ini, "mine", s);
        CHECK(made.size() == autumn->size());
        CHECK(course::build_course_recipe_drivers(wet_ini, "mine", s) == read_of(*disc, "crs/autumn.ad"));
        const course::CourseFile f = course::CourseFile::parse(made);
        for (int slot = 1; slot < course::kSlotCount; ++slot) {
            if (slot == course::kSlotRunway || slot == course::kSlotEnv) continue;
            const ByteSpan a = fa.section(*autumn, slot), b = f.section(made, slot);
            CHECK(a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin()));
        }
        // The road: every triangle's +0x07 with bit 1 set, no other byte changed.
        const ByteSpan road0 = fa.section(*autumn, course::kSlotRunway), road1 = f.section(made, course::kSlotRunway);
        CHECK(road0.size() == road1.size());
        const u32 tri_at = rd32(road0, 0x78), tris = rd16(road0, 0x48);
        size_t changed = 0;
        for (size_t o = 0; o < road0.size(); ++o) {
            const bool flag_byte = o >= tri_at && o < tri_at + 0x0C * size_t(tris) && (o - tri_at) % 0x0C == 7;
            if (flag_byte) CHECK(road1[o] == (road0[o] | 0x02));
            else CHECK(road1[o] == road0[o]);
            changed += road1[o] != road0[o];
        }
        CHECK(changed > 0);
        // Env0: the wet settings are the wet Tsukuba's, every other byte Autumn Ring's.
        const ByteSpan env0 = fa.section(*autumn, course::kSlotEnv), env1 = f.section(made, course::kSlotEnv), envw = fw.section(*wet, course::kSlotEnv);
        const std::pair<size_t, size_t> ranges[] = {{0x624, 0x668}, {0x914, 0x920}, {0xC10, 0xC58}, {0xE60, 0xE80}};
        for (size_t o = 0; o < env0.size(); ++o) {
            bool wet_field = false;
            for (auto [from, to] : ranges) wet_field |= o >= from && o < to;
            if (o >= 0x10 && o < 0x14) continue;
            CHECK(env1[o] == (wet_field ? envw[o] : env0[o]));
        }
        CHECK(rd32(env1, 0x10) == ((rd32(env0, 0x10) & ~0x30000u) | (rd32(envw, 0x10) & 0x30000u)));
        CHECK((rd32(env1, 0x10) & 0x30000u) == 0x30000u && rd32(env1, 0x918) == 0x48);
        // The road query on the start places: the wet surfaces.
        const course::Runway runway = course::Runway::parse(road1);
        const sim::RoadGround ground(runway);
        size_t places = 0;
        for (const course::Runway::Place& p : runway.grid) {
            sim::GroundHit hit;
            if (!ground.at_place(p.pos, hit)) continue;
            ++places;
            CHECK(hit.flags & 0x02);
            CHECK(sim::surface_index(hit.material, hit.flags) >= 20);
        }
        CHECK(places > 0);
        // road = dry gives the disc's road back.
        const Bytes dry = course::build_course_recipe(gt3r::IniDocument::parse("[course]\nbase = autumn\n[conditions]\nroad = dry\n"), "mine", s);
        CHECK(dry == *autumn);
    }
    if (!checked) SKIP("needs a Gran Turismo 4 disc");
}

// Both the menu overrides and the original fallback fields survive a download.
TEST(course_package_menu_metadata) {
    const auto root = test::fresh("gt4r_course_package_metadata");
    const auto mod = root / "host/mine", mods = root / "guest";
    std::filesystem::create_directories(mod / "courses");
    CHECK(gt3r::write_host_file((mod / "ring.crs").generic_string(), small_course("Ring", {})));
    const std::vector<u32> photo_pixels(4, 0xff336699u), other_pixels(4, 0xffbb7711u);
    const auto photo = gt3r::encode_course_png(2, 2, photo_pixels);
    const auto other = gt3r::encode_course_png(2, 2, other_pixels);
    CHECK(gt3r::write_host_file((mod / "photo.png").generic_string(), gt3r::encode_png_rgb(2, 2, photo_pixels)));
    CHECK(gt3r::write_host_file((mod / "other.png").generic_string(), gt3r::encode_png(2, 2, other_pixels)));
    gt3r::Vfs host(nullptr), guest(nullptr);
    for (auto* vfs : {&host, &guest}) vfs->set_course_recipes(course::mod_course_recipes(nullptr));
    auto format = net::gt4_course_format();
    // The small file exercises native packaging. The disc test below checks a real road.
    format.check = [](const gt3r::Vfs&, const std::string&, const gt3r::IniDocument&, const gt3r::game::CourseFileReader&) {
        return std::string("road");
    };
    const std::string recipe = "[course]\nname = Ring\nbase = ring.crs\ncars = 4\n";
    auto package = [&](const std::string& extra) {
        CHECK(gt3r::write_host_file((mod / "courses/ring.ini").generic_string(), bytes_of(recipe + extra)));
        host.scan_mods((root / "host").generic_string(), nullptr);
        return gt3r::game::build_course_package(host, format, "ring");
    };
    const std::string description(300, 'a');
    const auto pkg = package("category = circuit\nshort_name = R\nheight = 24\ndescription = " + description +
                             "\n[pictures]\nphoto = photo.png\nlogo = photo.png\nthumb = other.png\nmap = other.png\n"
                             "[menu]\nphoto = other.png\ndescription.ES = Un anillo.\nlength = 4100\nweek = 12\n");
    const auto unpacked = gt3r::game::read_course_package(pkg.blob, guest, format, "ring", "Ring");
    const auto dir = gt3r::game::install_mod_package(unpacked, pkg.offer.hash, mods.generic_string(), "Ring", "Host");
    CHECK(dir);
    if (!dir) return;
    const std::string path = *dir + "/courses/ring.ini";
    const auto ini = gt3r::IniDocument::load(path);
    CHECK(ini);
    if (!ini) return;
    const auto menu = db::read_mod_course_menu(*ini, path);
    CHECK(menu.category == db::ModCourseMenu::Category::World && menu.short_name == "R" && menu.height == 24);
    CHECK(menu.description == description && menu.descriptions.at("ES") == "Un anillo.");
    CHECK(menu.length == 4100 && menu.week == 12);
    CHECK(gt3r::read_host_file(menu.photo) == other && gt3r::read_host_file(menu.logo) == photo);
    CHECK(gt3r::read_host_file(menu.thumb) == other && gt3r::read_host_file(menu.map) == other);
    CHECK(gt3r::read_host_file(*dir + "/" + ini->get("pictures", "photo").value()) == photo);
    guest.scan_mods(mods.generic_string(), nullptr);
    CHECK(gt3r::game::build_course_package(guest, format, "ring").blob == pkg.blob);

    // A sender cannot choose a different installation path, even for another valid picture.
    auto bad = pkg.blob;
    const std::string ref = "inputs/menu_photo.png";
    auto pos = std::search(bad.begin(), bad.end(), ref.begin(), ref.end());
    CHECK(pos != bad.end());
    if (pos != bad.end()) *pos = 'x';
    CHECK(throws([&] { gt3r::game::read_course_package(bad, guest, format, "ring"); }));
    CHECK(throws([&] { package("cars = 5\n"); }));
    CHECK(throws([&] { package("unrecognized = value\n"); }));
    CHECK(throws([&] { package("[mod]\npriority = 5\n"); }));
    CHECK(throws([&] { package("[weather]\nrain = buckets\n"); }));
    CHECK(throws([&] { package("[pictures]\nphoto = ../other.png\n"); }));
    CHECK(throws([&] { package("[pictures]\nlogo = ring.crs\n"); }));
    CHECK(throws([&] { package("[menu]\nextra = photo.png\n"); }));
    CHECK(throws([&] { package("[menu]\nphoto = photo.png\nphoto = other.png\n"); }));
    std::filesystem::remove_all(root);
}

// A recipe of disc labels includes none of their bytes. A separate road contribution
// includes its drivers, and a stand-alone course gets portable paths in the download.
TEST(disc_course_package) {
    Disc* disc = nullptr;
    for (const auto& d : test::discs())
        if (d->info().game == Game::GT4 && d->volume().find("crs/tsukuba.ad") && d->volume().find("crs/autumn")) disc = d.get();
    if (!disc) SKIP("needs a Gran Turismo 4 disc");
    const auto root = std::filesystem::temp_directory_path() / "gt4r_test_course_package";
    const auto mod = root / "host/mine", mods = root / "guest";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(mod / "courses");
    std::filesystem::create_directories(mod / "files/crs");
    auto write = [&](const char* name, const Bytes& bytes) { CHECK(gt3r::write_host_file((mod / name).generic_string(), bytes)); };
    write("courses/rain_cup.ini", bytes_of("[course]\nname = Rain Cup\nbase = tsukuba\ncars = 4\n[conditions]\nroad = wet\n[weather]\nrain = heavy\n"));
    write("courses/new_ring.ini", bytes_of("[course]\nname = Ring\nshort_name = R\ncategory = circuit\ndescription = A ring.\n"
                                          "height = 24\n"));
    write("courses/parts.ini", bytes_of("[course]\nbase = autumn\n[parts]\nroad = files/crs/new_ring\n"));
    write("courses/no_drivers.ini", bytes_of("[course]\nbase = own.crs\n"));
    const auto course = read_of(*disc, "crs/tsukuba"), drivers = read_of(*disc, "crs/tsukuba.ad");
    CHECK(course && drivers);
    if (!course || !drivers) return;
    write("files/crs/new_ring", *course);
    write("own.crs", *course);
    write("files/crs/new_ring.ad", *drivers);
    write("layout.glb", course::export_course_glb(*course, "tsukuba", {false, false, *drivers}));
    write("courses/layout.ini", bytes_of("[course]\nbase = tsukuba\n[parts]\nroad = layout.glb\n"));
    gt3r::Vfs host(&disc->volume()), guest(&disc->volume());
    for (auto* vfs : {&host, &guest}) vfs->set_course_recipes(course::mod_course_recipes(&disc->volume()));
    host.scan_mods((root / "host").generic_string(), nullptr);
    const auto& format = net::gt4_course_format();
    for (const std::string label : {"rain_cup", "new_ring", "parts", "layout", "no_drivers"}) {
        const auto pkg = gt3r::game::build_course_package(host, format, label);
        const auto p = gt3r::game::read_course_package(pkg.blob, guest, format, label);
        if (label == "rain_cup") CHECK(pkg.blob.size() < 1024 && p.files.size() == 1);
        else if (label == "no_drivers") CHECK(p.files.size() == 2 && p.files[0].path == "inputs/base.crs");
        else {
            CHECK(p.files.size() == 3 && p.files[1].data == host.read("crs/" + label + ".ad"));
            CHECK(p.files[1].path == (label == "new_ring" ? "inputs/base.crs.ad" : "inputs/road.crs.ad"));
            if (label != "new_ring") CHECK(pkg.blob.size() < course->size());
        }
        CHECK(gt3r::game::install_mod_package(p, pkg.offer.hash, mods.generic_string(), pkg.offer.name, "One"));
        guest.scan_mods(mods.generic_string(), nullptr);
        CHECK(gt3r::game::build_course_package(guest, format, label).blob == pkg.blob);
        CHECK(guest.read("crs/" + label) == host.read("crs/" + label));
        CHECK(guest.read("crs/" + label + ".ad") == host.read("crs/" + label + ".ad"));
    }
    db::SpecDb db([&](const std::string& p) { return guest.read(p); }, [&](const std::string& dir) { return guest.list_dir(dir); }, "american");
    CHECK(db.mod_courses().size() == 5);
    for (const auto& c : db.mod_courses()) {
        CHECK(c.id && c.error.empty());
        if (c.label == "new_ring") CHECK(c.menu.short_name == "R" && c.menu.description == "A ring." && c.menu.height == 24);
    }
    std::filesystem::remove_all(root);
}

// A mod of INI files alone: the Vfs serves its course's files, the database lists it with its surface.
TEST(disc_course_recipe_mod) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    Disc* disc = nullptr;
    for (const auto& d : test::discs())
        if (d->info().game == Game::GT4 && d->volume().find("crs/autumn") && d->volume().find("crs/tsukuba_wet")) disc = d.get();
    if (!disc) SKIP("needs a Gran Turismo 4 disc");
    const std::filesystem::path mods = std::filesystem::temp_directory_path() / "gt4r_test_course_recipe" / "mods", mod = mods / "wet";
    std::filesystem::remove_all(mods);
    std::filesystem::create_directories(mod / "courses");
    const auto write = [&](const char* name, std::string_view text) { CHECK(gt3r::write_host_file((mod / name).generic_string(), bytes_of(text))); };
    write("mod.ini", "[mod]\nname = Wet\n");
    write("courses/autumn_wet.ini", "[course]\nname = Autumn Ring Wet\nbase = autumn\n[conditions]\nroad = wet\nlike = tsukuba_wet\n");
    write("courses/tsukuba_snow.ini", "[course]\nname = Snowy\nsurface = snow\nbase = tsukuba\n");
    write("courses/tsukuba_wet_too.ini", "[course]\nbase = tsukuba_wet\n");
    write("courses/tsukuba.ini", "[course]\nbase = autumn\n");      // the disc's label
    write("courses/nowhere.ini", "[course]\nbase = nowhere\n");     // no such course
    write("courses/muddy.ini", "[course]\nsurface = dirt\nbase = autumn\n[conditions]\nroad = wet\n");
    write("courses/storm.ini", "[course]\nbase = tsukuba\n[conditions]\nroad = wet\nlike = tsukuba_wet\n[weather]\nrain = heavy\nlightning = on\ndarkness = 0.25\n");
    write("courses/bad_storm.ini", "[course]\nbase = tsukuba\n[weather]\nrain = buckets\n");
    write("courses/duel.ini", "[course]\nbase = tsukuba\ncars = 2\n");
    write("courses/crowd.ini", "[course]\nbase = tsukuba\ncars = 7\n"); // more than a race holds
    write("courses/own_file.ini", "[course]\nname = Own file\n");        // (no base: files/crs/own_file)
    write("courses/canyon_dry.ini", "[course]\nbase = grandcanyon  ; a dirt course\n[conditions]\nroad = dry ; no tarmac for it\n");
    write("courses/canyon_wet.ini", "[course]\nbase = grandcanyon\n[conditions]\nroad = wet\n");
    write("courses/wet_dried.ini", "[course]\nbase = tsukuba_wet\n[conditions]\nroad = dry\n");
    write("courses/CAPITALS.INI", "[course]\nbase = tsukuba\n");
    // Another mod's course of the same label, of a lower priority (first by name): the other's wins, as its file does.
    std::filesystem::create_directories(mods / "a_first" / "courses");
    CHECK(gt3r::write_host_file((mods / "a_first" / "courses/autumn_wet.ini").generic_string(), bytes_of("[course]\nname = Not this\nbase = tsukuba\ncars = 1\n")));
    // An event on a mod's course.
    {
        gt3r::data::ModEventDef d;
        d.id = "wetcup", d.title = "Wet Cup", d.league = db::mod_event_league(db::ModEventHall::Beginner);
        d.prizes = {5000, 3000, 2000, 1000, 500, 250};
        d.field = {{"civic_sir2_92", 1}};
        gt3r::data::ModEventRace r;
        r.course = "autumn_wet", r.laps = 2, r.cars = 3;
        d.races = {r};
        std::filesystem::create_directories(mod / "events");
        write("events/wetcup.ini", gt3r::data::format_mod_event(d));
    }
    auto vfs = std::make_shared<gt3r::Vfs>(&disc->volume());
    vfs->set_course_recipes(course::mod_course_recipes(&disc->volume()));
    vfs->scan_mods(mods.generic_string(), nullptr);
    CHECK(vfs->exists("crs/autumn_wet") && vfs->exists("crs/autumn_wet.ad") && vfs->source_of("crs/autumn_wet") == "wet");
    const course::RecipeSources s = disc_sources(*disc);
    const std::optional<gt3r::IniDocument> ini = gt3r::IniDocument::load((mod / "courses/autumn_wet.ini").generic_string());
    CHECK(ini && vfs->read("crs/autumn_wet") == course::build_course_recipe(*ini, "autumn_wet", s));
    CHECK(vfs->read("crs/autumn_wet.ad") == read_of(*disc, "crs/autumn.ad"));
    CHECK(!vfs->read("crs/nowhere")); // (built when read: the error is logged)
    CHECK(vfs->read("crs/tsukuba") == read_of(*disc, "crs/tsukuba")); // (a recipe is not served over the disc's course)

    db::SpecDb sdb(
        [vfs](const std::string& p) { return vfs->read(p); }, [vfs](const std::string& dir) { return vfs->list_dir(dir); }, "american");
    std::map<std::string, const db::SpecDb::ModCourse*> listed;
    size_t second = 0;
    for (const db::SpecDb::ModCourse& c : sdb.mod_courses())
        if (c.mod == "a_first") second += !c.id && !c.error.empty();
        else listed[c.label] = &c;
    CHECK(second == 1 && listed.size() == 15 && listed["CAPITALS"]->id);
    CHECK(!listed["canyon_wet"]->id);
    size_t events = 0;
    for (const db::ModEventStatus& e : sdb.mod_events().statuses()) {
        if (!e.loaded()) std::printf("  event %s: %s\n", e.series.c_str(), e.error.c_str());
        events += e.loaded();
    }
    CHECK(events == 1);
    // Its number comes from its label, not from the mods beside it.
    CHECK(listed["autumn_wet"]->id == db::mod_row_id("autumn_wet", "COURSE", 0));
    // A course's [weather] (the shared engine's course_weather.h) is kept by the database, not in the course file.
    CHECK(listed["storm"]->id && listed["storm"]->weather.rain == 1.0f && listed["storm"]->weather.lightning && listed["storm"]->weather.darkness == 0.25f);
    CHECK(!listed["bad_storm"]->id && !listed["bad_storm"]->error.empty());
    CHECK(sdb.course_weather("storm") == listed["storm"]->weather && !sdb.course_weather("autumn_wet").any() && !sdb.course_weather("tsukuba").any());
    const std::optional<gt3r::IniDocument> storm = gt3r::IniDocument::load((mod / "courses/storm.ini").generic_string());
    CHECK(storm && vfs->read("crs/storm") == course::build_course_recipe(gt3r::IniDocument::parse("[course]\nbase = tsukuba\n[conditions]\nroad = wet\nlike = tsukuba_wet\n"), "storm", s));
    CHECK(listed["autumn_wet"]->id && listed["autumn_wet"]->name == "Autumn Ring Wet" && listed["autumn_wet"]->mod == "wet");
    CHECK(listed["tsukuba_snow"]->id && listed["tsukuba_wet_too"]->id);
    CHECK(!listed["tsukuba"]->id && !listed["nowhere"]->id && !listed["muddy"]->id);
    const db::Table* t = sdb.table("COURSE");
    const db::Labels* l = sdb.labels("COURSE");
    CHECK(t && l);
    const auto row = [&](const std::string& label) {
        const std::optional<u32> id = l->id(label);
        return id ? t->row(*id) : ByteSpan{};
    };
    CHECK(row("autumn_wet").size() > 0x10 && row("autumn_wet")[0x10] == 1);
    CHECK(row("tsukuba_snow")[0x10] == 3);
    CHECK(row("tsukuba_wet_too")[0x10] == row("tsukuba_wet")[0x10] && row("tsukuba_wet")[0x10] == 1 && row("tsukuba")[0x10] == 0);
    CHECK(row("grandcanyon")[0x10] == 2 && row("canyon_dry")[0x10] == 2 && row("wet_dried")[0x10] == 0);
    // The most cars on it: its own, its base's, 6 without a base.
    CHECK(row("duel").size() > 0x11 && row("duel")[0x11] == 2 && row("tsukuba_snow")[0x11] == row("tsukuba")[0x11]);
    CHECK(!listed["crowd"]->id && !listed["crowd"]->error.empty() && row("own_file")[0x11] == 6);
    // Without a base the rest is Tsukuba's: the start, fuel and B-spec of a paved circuit.
    const ByteSpan own = row("own_file"), circuit = row("tsukuba");
    CHECK(own.size() == circuit.size() && std::equal(own.begin(), own.end(), circuit.begin()) && own[0x14] != 0);
    // The rest of the row is the base's.
    const ByteSpan a = row("autumn"), aw = row("autumn_wet");
    for (size_t o = 0; o < a.size(); ++o)
        if (o != 0x10) CHECK(a[o] == aw[o]);
    bool named = false;
    for (const db::CourseEntry& c : sdb.courses()) named |= c.label == "autumn_wet" && c.name == "Autumn Ring Wet";
    CHECK(named);
    std::filesystem::remove_all(mods.parent_path());
}
