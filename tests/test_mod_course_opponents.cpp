// Arcade's draw of the opponents on a mod's course (menu::draw_arcade_opponents): the disc's script asks its own list of the
// courses for the length of one with a rolling start, which a mod's course (Tsukuba's row, "1ff0", without a base) is not in.

#include "test_framework.h"

#include "menu_run_flow.h"

#include "gt4r/formats/course/course_recipe.h"
#include "gt4r/menu/race_natives.h"

#include "base/file.h"
#include "vfs/vfs.h"

#include <cmath>
#include <filesystem>

using namespace gt4r;

TEST(disc_mod_course_arcade_opponents) {
    bool any = false;
    for (const auto& d : test::discs()) {
        const gt3r::Volume::Entry* autumn = d->volume().find("crs/autumn");
        if (d->info().game != Game::GT4 || !autumn) continue;
        any = true;
        const std::filesystem::path mods = std::filesystem::temp_directory_path() / "gt4r_test_mod_course_opponents", mod = mods / "own";
        std::filesystem::remove_all(mods);
        std::filesystem::create_directories(mod / "courses");
        std::filesystem::create_directories(mod / "files/crs");
        const auto write = [&](const char* name, std::string_view text) {
            CHECK(gt3r::write_host_file((mod / name).generic_string(), ByteSpan(reinterpret_cast<const u8*>(text.data()), text.size())));
        };
        write("mod.ini", "[mod]\nname = Own\n");
        write("courses/own_ring.ini", "[course]\nname = Own ring\n"); // (its own file: no base)
        write("courses/r_own_ring.ini", "[course]\nname = Own ring, the other way\n");
        write("courses/autumn_too.ini", "[course]\nbase = autumn\n");
        for (const char* file : {"files/crs/own_ring", "files/crs/r_own_ring"}) CHECK(gt3r::write_host_file((mod / file).generic_string(), d->volume().read(*autumn)));
        gt3r::Vfs vfs(&d->volume());
        vfs.set_course_recipes(course::mod_course_recipes(&d->volume()));
        vfs.scan_mods(mods.generic_string(), nullptr);

        // What Arcade draws on a course, from the same generator each time.
        const auto draw = [&](const char* label, bool ours) {
            Flow f(*d, "US", {}, true, {}, {}, [&vfs](const std::string& path) { return vfs.read(path); });
            f.rt->start_project("arcade");
            script::Vm& vm = f.rt->vm();
            const auto set = [&](const char* module, const char* name, const script::Value& v) {
                if (const std::shared_ptr<script::Reference> m = vm.member(vm.lookup(module), name)) m->set(vm, v);
            };
            set("ArcadeProject::CourseRoot", "current_crs", script::Value::string(label));
            set("ArcadeProject::CarRoot", "current_car", script::Value::string("civic_sir2_92"));
            set("ArcadeProject::GameRoot", "current_game", script::Value::string("SingleRace"));
            menu::RaceRequest& q = f.rt->game().race;
            q.course = label, q.car = "civic_sir2_92", q.difficulty = "NORMAL", q.max_entry = 6;
            const script::Value course = script::Value::string(label);
            if (ours) menu::draw_arcade_opponents(*f.rt, label);
            else vm.call(vm.lookup("ArcadeProject::GameRoot::set_enemy_cars"), {&course, 1});
            CHECK(q.overwrite_enemy_num > 0);
            const script::Value length = vm.attribute(vm.lookup(std::string("ArcadeProject::CourseData::") + label), "length");
            return std::pair{q.entries, length.as_float()};
        };
        bool failed = false;
        try {
            draw("own_ring", false);
        } catch (const script::ScriptError&) {
            failed = true;
        }
        CHECK(failed); // (what the script alone does)
        const auto disc_draw = draw("autumn", true), own = draw("own_ring", true);
        CHECK(std::abs(own.second - disc_draw.second) < 0.05f * disc_draw.second); // (the road's length, near the list's: 3036 m, 2950 m)
        CHECK(own.first == disc_draw.first);
        CHECK(draw("autumn_too", true).first == disc_draw.first && draw("r_own_ring", true).first == disc_draw.first);
        std::filesystem::remove_all(mods);
    }
    if (!any) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
}
