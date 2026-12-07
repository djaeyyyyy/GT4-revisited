// Mod wheels (formats/db/mod_wheels.*, menu/mod_wheel_lists.cpp): a car's stock wheels written by the Car database's button
// (the engine's game/data/wheel_export.h) are served where the disc keeps its rims, get a WHEEL row, and join the wheel shop's
// page of their maker (Acura: a maker of their own on the wheel makers' page, as GT3 Revisited's shop has it); a wheel this game
// cannot draw, or with a disc wheel's label, does not load.

#include "test_framework.h"
#include "menu_run_flow.h"

#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/db/mod_wheels.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/runtime.h"

#include "base/file.h"
#include "game/data/wheel_export.h"
#include "vfs/vfs.h"

#include <filesystem>

using namespace gt4r;

namespace {

std::string fresh_dir(const std::string& name) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r_test_mod_wheels" / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir.string();
}

void write_text(const std::string& path, const std::string& text) {
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    gt3r::write_host_file(path, ByteSpan(reinterpret_cast<const u8*>(text.data()), text.size()));
}

// The disc with the mods of `mods` (all on), its wheel folders this game's.
std::unique_ptr<gt3r::Vfs> vfs_with(Disc& d, const std::string& mods) {
    auto vfs = std::make_unique<gt3r::Vfs>(&d.volume());
    vfs->set_wheel_dirs({"wheel/lod/", "wheel/menu/"});
    vfs->scan_mods(mods, nullptr);
    return vfs;
}

menu::Runtime::Config menus_config(Disc& d) {
    menu::Runtime::Config config;
    config.language = "US";
    config.list = [&d](const std::string& folder) {
        std::vector<std::string> out;
        for (const gt3r::Volume::Entry& e : d.volume().entries()) {
            if (e.path.compare(0, folder.size(), folder) != 0) continue;
            const size_t slash = e.path.find('/', folder.size());
            std::string name = e.path.substr(folder.size(), slash == std::string::npos ? slash : slash + 1 - folder.size());
            if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(std::move(name));
        }
        return out;
    };
    config.program = [&d] { return d.read_program(); };
    config.region = d.info().region, config.product = d.info().product;
    return config;
}

} // namespace

TEST(disc_mod_wheels_stock) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    const std::string mods = fresh_dir("mods");
    // A car's stock rim (the Acura CL's, acra0001) as the Car database's button writes it.
    const std::string key = disc->volume().disc_key(), mod = gt3r::data::stock_wheels_mod_id(key);
    {
        const std::unique_ptr<gt3r::Vfs> plain = vfs_with(*disc, mods);
        std::string why;
        CHECK(gt3r::data::can_export_stock_wheel(*plain, "acra0001", &why));
        CHECK(!gt3r::data::can_export_stock_wheel(*plain, "no_such_rim", &why));
    }
    std::string error;
    CHECK(gt3r::data::export_stock_wheel(mods + "/" + mod, key, "test disc", "acra0001", "Acura", "Acura CL 3.2 Type-S '01", &error));
    // Two wheels this game cannot load: a glTF rim, and one with a disc wheel's label.
    write_text(mods + "/other/wheels/gltf_rim.ini", "[wheel]\nbrand = BBS\nmodel = rim.glb\n");
    write_text(mods + "/other/rim.glb", "glTF....");
    write_text(mods + "/other/wheels/taken.ini", "[wheel]\nlabel = bbs_001w\nbrand = BBS\nmodel = disc:acra0002\n");
    const std::unique_ptr<gt3r::Vfs> vfs = vfs_with(*disc, mods);

    // The rims, served under the label where the disc keeps its own.
    const std::optional<Bytes> race = vfs->read("wheel/lod/acra0001_stock"), menu_rim = vfs->read("wheel/menu/acra0001_stock");
    CHECK(race && race == vfs->read("wheel/lod/acra0001") && menu_rim && menu_rim == vfs->read("wheel/menu/acra0001"));

    // The menus: its WHEEL row (the id from its label), its name, its tile, on every list of car makers' wheels.
    menu::Runtime rt([v = vfs.get()](const std::string& path) { return v->read(path); }, menus_config(*disc));
    menu::GameState& game = rt.game();
    game.card.has_game_data = true, game.username = "Player", game.money = 500000;
    rt.boot();
    rt.start_project(rt.first_project());
    rt.settle();
    if (rt.current_page() && rt.current_page()->name == "MovieRoot") rt.key(menu::Key::Start), rt.settle();
    CHECK(rt.finished() && rt.advance());
    rt.settle();
    rt.key(menu::Key::Down), rt.settle(), rt.key(menu::Key::Accept), rt.settle();
    CHECK(rt.finished() && rt.wanted_project() == "gtmode" && rt.advance());
    rt.settle();
    menu::Database& d = menu::natives_of(rt)->db();
    CHECK(d.db != nullptr);
    if (!d.db) return;
    const db::ModWheels& wheels = d.db->mod_wheels();
    CHECK(wheels.wheels().size() == 1 && wheels.statuses().size() == 3);
    for (const db::ModWheelStatus& s : wheels.statuses()) std::printf("  %s: %s\n", s.label.c_str(), s.loaded() ? "loaded" : s.error.c_str());
    const db::Labels* labels = d.db->labels("WHEEL");
    const db::Table* table = d.db->table("WHEEL");
    const u32 row = db::mod_row_id("acra0001_stock", "WHEEL", 0);
    CHECK(labels && labels->id("acra0001_stock") == row && table && table->row(row).size() == table->row_size());
    const std::optional<db::ModPicture> tile = d.db->mod_picture("image/piece/wheel_mini/acra0001_stock.png");
    CHECK(tile && tile->disc == "image/piece/wheel_mini/acra0001.png");
    // Its maker's list, its name (the car's), and the maker's button after the disc's in the makers' page, now a scroll window.
    const script::Value list = rt.vm().lookup("GTmodeProject::WheelData::acura_carlist");
    CHECK(list.items() && list.items()->size() == 1 && (*list.items())[0].as_string() == "acra0001_stock");
    CHECK(rt.vm().lookup("GTmodeProject::WheelData::acura_carnum").i == 1);
    const script::Value used = rt.vm().lookup("GTmodeProject::WheelData::used00_carlist");
    CHECK(used.items() && std::none_of(used.items()->begin(), used.items()->end(), [](const script::Value& v) { return v.as_string() == "acra0001_stock"; }));
    const std::string named = rt.translate(rt.vm().lookup("GTmodeProject::WheelShopRoot"), "WheelName", "acra0001_stock");
    CHECK(named == "Acura CL 3.2 Type-S `01");
    const std::shared_ptr<menu::LiveWidget> page = rt.vm().lookup("GTmodeProject::WheelMakerRoot").as<menu::LiveWidget>();
    const std::shared_ptr<menu::LiveWidget> pane = page ? page->child("Pane") : nullptr;
    const std::shared_ptr<menu::LiveWidget> space = pane && pane->child("clip") ? pane->child("clip")->child("space") : nullptr;
    CHECK(pane && pane->is("ScrollWindow") && space && space->child("acura") && space->child("yokohama") && space->child("used"));
    if (space && space->child("acura") && space->child("used")) {
        const std::optional<menu::Rect> a = space->child("acura")->data.rect("geometry"), u = space->child("used")->data.rect("geometry");
        CHECK(a && a->x == 0 && a->y == 198 && u && u->y == 264); // (the fourth row; the bar under it)
    }

    // Taken out again: the definition and the mod folder go.
    CHECK(gt3r::data::remove_stock_wheel(mods + "/" + mod, "acra0001", &error));
    CHECK(!std::filesystem::exists(mods + "/" + mod));
}

// At the wheel shop: the stock wheels' maker on the makers' page, its list the stock wheels; bought, the car driven wears them.
TEST(disc_mod_wheels_shop) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    const std::string mods = fresh_dir("shop");
    const std::string key = disc->volume().disc_key(), mod = gt3r::data::stock_wheels_mod_id(key);
    std::string error;
    CHECK(gt3r::data::export_stock_wheel(mods + "/" + mod, key, "test disc", "acra0001", "Acura", "Acura CL 3.2 Type-S '01", &error));
    const std::unique_ptr<gt3r::Vfs> vfs = vfs_with(*disc, mods);
    Flow f(*disc, "US", {}, true, {}, {}, [v = vfs.get()](const std::string& path) { return v->read(path); });
    CHECK(f.gt_mode_with_a_car());
    f.map_focus("GTAuto");
    f.press({menu::Key::Accept});
    CHECK(f.page() == "GTAutoRoot" && f.focus_on("Wheel"));
    f.press({menu::Key::Accept, menu::Key::Accept});
    CHECK(f.page() == "WheelMakerRoot");
    // Down from the disc's last row of makers (its left button): Acura's button (the page scrolls to it).
    CHECK(f.focus_on("rays"));
    f.press({menu::Key::Down});
    std::printf("  below rays: %s\n", f.focus().c_str());
    CHECK(f.focus() == "acura");
    f.press({menu::Key::Accept});
    CHECK(f.page() == "WheelShopRoot");
    std::printf("  acura's first wheel: %s %s\n", f.focus().c_str(), f.text_of("Name").c_str());
    CHECK(f.text_of("Name") == "Acura CL 3.2 Type-S `01");
    const s64 money = f.rt->game().money;
    f.press({menu::Key::Accept, menu::Key::Accept, menu::Key::Accept});
    menu::Database& d = menu::natives_of(*f.rt)->db();
    const s64 fitted = f.rt->game().garage[0].record->wheel(0);
    CHECK(f.rt->game().money == money - 500 && fitted != -1 && d.label(u64(fitted)) == "acra0001_stock");
    CHECK(f.clean());
}
