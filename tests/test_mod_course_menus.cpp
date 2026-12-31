// Mods' courses in the menus (formats/db/mod_course_menu.h, menu/mod_course_lists.cpp): the [menu] section of a course's INI,
// its pictures, its place on Arcade's and Gran Turismo mode's lists, the week that opens it and its records in the save.

#include "menu_run_flow.h"

#include "base/config.h"
#include "base/file.h"
#include "formats/png_writer.h"
#include "gt4r/formats/course/course_recipe.h"
#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/db/mod_course_menu.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/no_card.h"
#include "vfs/vfs.h"

#include <cstdio>
#include <filesystem>
#include <set>

using script::Value;
using Kind = db::CoursePicture::Kind;

namespace {

std::filesystem::path fresh_folder(const char* name) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

void write(const std::filesystem::path& file, std::string_view text) {
    std::filesystem::create_directories(file.parent_path());
    CHECK(gt3r::write_host_file(file.generic_string(), Bytes(text.begin(), text.end())));
}

// The labels of a course list: ArcadeCourse objects (`label`) or the pages' pairs [course, reverse].
std::vector<std::string> pairs_of(Flow& f, const std::string& list) {
    std::vector<std::string> out;
    const Value v = f.rt->vm().lookup("GTmodeProject::EventData::" + list);
    if (v.items())
        for (const Value& e : *v.items())
            if (e.items() && !e.items()->empty()) out.push_back((*e.items())[0].to_string() + (e.items()->size() > 1 && !(*e.items())[1].is_nil() ? "+" + (*e.items())[1].to_string() : ""));
    return out;
}

bool has(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }

} // namespace

TEST(mod_course_menu_section) {
    const std::string file = "/mods/one/courses/ring.ini";
    const db::ModCourseMenu m = db::read_mod_course_menu(
        gt3r::IniDocument::parse("[course]\nname = Ring\n[menu]\ncategory = World\ndescription = A ring.\ndescription.ES = Un anillo.\ndescription.XX = ?\n"
                                 "photo = images/ring.png\nlogo = ../secret.png\nmap = /etc/map.png\nlength = 4011.5\nheight = tall\nweek = 12\n"),
        file);
    CHECK(m.category == db::ModCourseMenu::Category::World && m.description == "A ring.");
    CHECK(m.descriptions.size() == 1 && m.descriptions.begin()->second == "Un anillo.");
    CHECK(m.photo == "/mods/one/images/ring.png" && m.logo.empty() && m.map.empty()); // (nothing outside the mod's folder)
    CHECK(m.length == 4011.5f && m.height == 0 && m.week == 12);
    const db::ModCourseMenu none = db::read_mod_course_menu(gt3r::IniDocument::parse("[course]\nname = Ring\n[menu]\ncategory = moon\nweek = -1\n"), file);
    CHECK(!none.category && none.week == 0 && none.photo.empty() && none.description.empty());
    const std::string alt = "[course]\ncategory = circuit\nshort_name = Ring\ndescription = A ring.\nheight = 24\n"
                            "[pictures]\nphoto = ring.png\nlogo = ../outside.png\nmap = track.png\nthumb = small.png\n";
    const auto ring = db::read_mod_course_menu(gt3r::IniDocument::parse(alt), file);
    CHECK(ring.category == db::ModCourseMenu::Category::World && ring.short_name == "Ring" && ring.description == "A ring." && ring.height == 24);
    CHECK(ring.photo == "/mods/one/ring.png" && ring.logo.empty() && ring.map == "/mods/one/track.png" && ring.thumb == "/mods/one/small.png");
    const auto mixed = db::read_mod_course_menu(gt3r::IniDocument::parse(alt + "[menu]\ncategory = city\nphoto = town.png\nheight = 10\n"), file);
    CHECK(mixed.category == db::ModCourseMenu::Category::City && mixed.photo == "/mods/one/town.png" && mixed.height == 10 && mixed.map == ring.map);
    CHECK(db::read_mod_course_menu(gt3r::IniDocument::parse("[course]\ncategory = road\n"), file).category == db::ModCourseMenu::Category::Original);
}

TEST(mod_course_picture_paths) {
    const auto is = [](const char* path, Kind kind, const char* label) {
        const std::optional<db::CoursePicture> p = db::course_picture_of(path);
        return p && p->kind == kind && p->label == label;
    };
    CHECK(is("image/piece/crs_logo/ring.png", Kind::Logo, "ring") && is("piece/crs_pict/ring.img", Kind::Card, "ring"));
    CHECK(is("/piece/crs_map/ring.img", Kind::Map, "ring") && is("piece/crs_map_l/ring.img", Kind::LargeMap, "ring"));
    CHECK(is("piece/crs_mini/ring.img", Kind::Mini, "ring") && is("image/gtmode/course/img_ring.png", Kind::Photo, "ring"));
    CHECK(!db::course_picture_of("piece/car_logo/ring.img") && !db::course_picture_of("piece/crs_logo/ring.txt") && !db::course_picture_of(""));
}

// A PNG of any size is made the size the page has: the logo whole, clear around it; the photo filling its place.
TEST(mod_course_pictures_fitted) {
    const std::filesystem::path dir = fresh_folder("gt4r_test_mod_course_pictures");
    const std::string png = (dir / "wide.png").generic_string();
    const std::vector<u32> red(400 * 100, 0xFF0000FFu);
    CHECK(gt3r::write_host_file(png, gt3r::encode_png(400, 100, red)));
    db::ModCourseMenu m;
    m.photo = m.logo = png;
    const db::CourseFileReader nothing = [](const std::string&) { return std::optional<Bytes>(); };
    const auto logo = db::mod_course_picture(m, false, {Kind::Logo, "ring"}, nothing);
    CHECK(logo && logo->width == 144 && logo->height == 72);
    if (logo) CHECK(logo->rgba[36 * 144 + 72] == 0xFF0000FFu && logo->rgba[2 * 144 + 72] >> 24 == 0);
    const auto photo = db::mod_course_picture(m, false, {Kind::Photo, "ring"}, nothing);
    CHECK(photo && photo->width == 580 && photo->height == 180);
    if (photo) CHECK(photo->rgba.front() == 0xFF0000FFu && photo->rgba.back() == 0xFF0000FFu);
    CHECK(!db::mod_course_picture(m, false, {Kind::Map, "ring"}, nothing)); // (no line to draw it from)
    CHECK(!db::mod_course_picture({}, false, {Kind::Photo, "ring"}, nothing));
    std::filesystem::remove_all(dir);
}

// The records of the mods' courses: past the save's 128 units, so a full table of the disc's stays as it is.
TEST(mod_course_records_beside_the_disc_s) {
    menu::GameState s;
    const Bytes before = s.course_record;
    const u64 mod = db::mod_row_id("ring", "COURSE", 0), other = db::mod_row_id("lane", "COURSE", 0);
    CHECK(s.course_unit(mod, false) == -1 && s.course_record == before);
    const int unit = s.course_unit(mod, true);
    CHECK(unit == int(menu::kCourseUnits) && s.course_unit(mod, true) == unit && s.course_unit(other, true) == unit + 1);
    CHECK(s.course_unit(mod, false) == unit);
    CHECK(std::equal(before.begin(), before.end(), s.course_record.begin())); // (the game's own part untouched)
    const int own = s.course_unit(7, true);
    CHECK(own >= 0 && own < int(menu::kCourseUnits) && s.course_unit(mod, false) == unit);
}

TEST(disc_mod_course_lists) {
    Disc* disc = gt4_disc();
    if (!disc || !disc->volume().find("crs/tsukuba")) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const std::filesystem::path dir = fresh_folder("gt4r_test_mod_course_menus"), mod = dir / "mods" / "m";
    write(mod / "mod.ini", "[mod]\nname = M\n");
    write(mod / "courses/x_world.ini", "[course]\nname = Ring One\nbase = tsukuba\n[menu]\ncategory = world\nshort_name = Ring\ndescription = A ring.\nlength = 2000\nheight = 9\n");
    write(mod / "courses/r_x_world.ini", "[course]\nname = Ring One Reverse\nbase = tsukuba\n");
    write(mod / "courses/x_city.ini", "[course]\nname = Town\nbase = tsukuba\n[menu]\ncategory = city\nweek = 3\n");
    write(mod / "courses/x_plain.ini", "[course]\nname = Plain\nbase = tsukuba\n");
    write(mod / "courses/x_snow.ini", "[course]\nname = Snow\nsurface = snow\nbase = tsukuba\n");
    auto vfs = std::make_shared<gt3r::Vfs>(&disc->volume());
    vfs->set_course_recipes(course::mod_course_recipes(&disc->volume()));
    vfs->scan_mods((dir / "mods").generic_string(), nullptr);
    Flow f(*disc, "US", (dir / "data").string(), true, {}, {}, [vfs](const std::string& p) { return vfs->read(p); });
    CHECK(f.gt_mode_with_a_car());

    CHECK(has(pairs_of(f, "RealCircuitList"), "x_world+r_x_world") && !has(pairs_of(f, "RealCircuitList"), "r_x_world"));
    CHECK(has(pairs_of(f, "CityCourseList"), "x_city") && has(pairs_of(f, "RoadTrackList"), "x_plain") && has(pairs_of(f, "DirtAndSnowList"), "x_snow"));
    const std::vector<std::string> doings = pairs_of(f, "CourseEvents");
    for (const char* label : {"x_world", "r_x_world", "x_city", "x_plain", "x_snow"}) {
        const bool found = std::any_of(doings.begin(), doings.end(), [&](const std::string& d) { return d == label || d.starts_with(std::string(label) + "+"); });
        if (!found) std::printf("  %s has no buttons\n", label);
        CHECK(found);
    }
    // Not on the list the game's completion counts over, and a course only once however often the lists are read.
    script::Vm& vm = f.rt->vm();
    const Value all = vm.lookup("GTmodeProject::CourseData::all_crslist"), world = vm.lookup("GTmodeProject::CourseData::x_world");
    CHECK(all.items() && !world.is_nil());
    if (all.items())
        for (const Value& c : *all.items()) CHECK(vm.attribute(c, "label").to_string() != "x_world");
    CHECK(vm.attribute(world, "length").to_string().starts_with("2000"));
    menu::add_mod_courses_to_lists(*menu::natives_of(*f.rt));
    const std::vector<std::string> again = pairs_of(f, "RealCircuitList");
    CHECK(std::count(again.begin(), again.end(), "x_world+r_x_world") == 1);
    CHECK(f.rt->translate(vm.lookup("GTmodeProject::CourseEntryRoot"), "CourseName", "x_world") == "Ring One");
    CHECK(f.rt->translate(vm.lookup("GTmodeProject::CourseEntryRoot"), "CourseNameShort", "x_world") == "Ring");
    CHECK(f.rt->translate(vm.lookup("GTmodeProject::CourseEntryRoot"), "CourseNameShort", "x_plain") == "Plain"); // (its name)

    // A week closes its course until it is marked; the others are open.
    menu::Database& d = menu::natives_of(*f.rt)->db();
    menu::GameState& g = f.rt->game();
    CHECK(menu::mod_course_open(d, g, "x_world") && menu::mod_course_open(d, g, "x_plain") && !menu::mod_course_open(d, g, "x_city"));
    CHECK(!menu::mod_course_open(d, g, "tsukuba")); // (not a mod's)
    g.mod_race_units[menu::mod_course_mark("x_city")] = 1;
    CHECK(menu::mod_course_open(d, g, "x_city"));
    // A record of a mod course (kept beside the save) is a change to save.
    const u32 before = menu::game_print(*menu::natives_of(*f.rt));
    const int unit = g.course_unit(d.code(menu::kCourseTable, "x_world"), true);
    CHECK(unit >= int(menu::kCourseUnits));
    if (unit >= 0) g.course_record[size_t(unit) * menu::kCourseUnit + 0x20] ^= 0x5A;
    CHECK(menu::game_print(*menu::natives_of(*f.rt)) != before);
    CHECK(f.clean());
    f.rt.reset();
    std::filesystem::remove_all(dir);
}
