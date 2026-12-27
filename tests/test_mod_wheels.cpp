// Mod wheels (formats/db/mod_wheels.*, menu/mod_wheel_lists.cpp): a car's stock wheels written by the Car database's button
// (the engine's game/data/wheel_export.h) are served where the disc keeps its rims, get a WHEEL row, and join the wheel shop's
// page of their maker (Acura: a maker of their own on the wheel makers' page, as GT3 Revisited's shop has it); a wheel this game
// cannot draw, or with a disc wheel's label, does not load.

#include "test_framework.h"
#include "title_page.h"
#include "menu_run_flow.h"

#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/db/mod_wheels.h"
#include "gt4r/race/car_visual.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/game_network.h"
#include "gt4r/menu/runtime.h"

#include "base/file.h"
#include "base/sha256.h"
#include "game/data/wheel_export.h"
#include "game/wheel_package.h"
#include "vfs/vfs.h"

#include <array>
#include <cmath>
#include <filesystem>
#include <set>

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

TEST(disc_mod_wheels_online) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    const std::string src = fresh_dir("online_src"), dst = fresh_dir("online_dst");
    write_text(src + "/pack/wheels/wide.ini", "[wheel]\nmodel = disc:acra0001\nfor_sale = no\nrace_texture = yes\n");
    const auto owner = vfs_with(*disc, src);
    const auto guest = vfs_with(*disc, dst);
    const auto blob = gt3r::game::build_wheel_package(*owner, "wide");
    CHECK(blob && !guest->exists("wheel/lod/wide"));
    if (!blob) return;
    gt3r::game::WheelOffer offer{"wide", gt3r::sha256_hex(*blob), u32(blob->size())};
    std::string why;
    ++offer.size;
    CHECK(!gt3r::game::install_wheel_package(offer, *blob, *guest, dst, "One", &why));
    --offer.size;
    CHECK(gt3r::game::install_wheel_package(offer, *blob, *guest, dst, "One", &why));
    const auto installed = vfs_with(*disc, dst);
    const auto wheels = db::ModWheels::build([&](const std::string& path) { return installed->read(path); }, nullptr, 1);
    CHECK(wheels.find("wide") && wheels.find("wide")->race_texture);
    CHECK(installed->exists("wheel/lod/wide") && installed->read("wheel/lod/wide") == installed->read("wheel/lod/acra0001"));
    CHECK(installed->exists("wheel/menu/wide") && installed->read("wheel/menu/wide") == installed->read("wheel/menu/acra0001"));
}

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
    CHECK(test::title_item(rt, "GTmode"));
    rt.key(menu::Key::Accept), rt.settle();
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
    CHECK(named == (test::spec_ii(*disc) ? "Acura CL 3.2 Type-S '01" : "Acura CL 3.2 Type-S `01"));
    const std::shared_ptr<menu::LiveWidget> page = rt.vm().lookup("GTmodeProject::WheelMakerRoot").as<menu::LiveWidget>();
    const std::shared_ptr<menu::LiveWidget> pane = page ? page->child("Pane") : nullptr;
    const std::shared_ptr<menu::LiveWidget> space = pane && pane->child("clip") ? pane->child("clip")->child("space") : nullptr;
    CHECK(pane && pane->is("ScrollWindow") && space && space->child("acura") && space->child("yokohama") && space->child("used"));
    if (space && space->child("acura") && space->child("used")) {
        const std::optional<menu::Rect> a = space->child("acura")->data.rect("geometry"), u = space->child("used")->data.rect("geometry");
        // (the fourth row; the bar under it, in Spec II the second of two, 33 below the driven car's maker's)
        CHECK(a && a->x == 0 && a->y == 198 && u && u->y == (test::spec_ii(*disc) ? 297 : 264));
        if (const std::shared_ptr<menu::LiveWidget> maker = space->child("maker")) {
            const std::optional<menu::Rect> m = maker->data.rect("geometry");
            CHECK(test::spec_ii(*disc) && m && m->y == 264);
        } else CHECK(!test::spec_ii(*disc));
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
    // A scroll window puts the makers below clip/space. The page still addresses its buttons directly through Pane.
    const auto pane_button = [&](const std::string& key) {
        return f.rt->vm().lookup("GTmodeProject::WheelMakerRoot::Pane::" + key).as<menu::LiveWidget>();
    };
    CHECK(pane_button("bridgestone") != nullptr);
    if (test::spec_ii(*disc)) {
        const auto maker = pane_button("maker");
        const auto label = maker ? maker->child("label") : nullptr;
        const std::string text = label ? label->data.text("text") : std::string();
        CHECK(!text.empty() && text.find("%s") == std::string::npos);
    }
    // Down from the disc's last row of makers (its left button): Acura's button (the page scrolls to it).
    CHECK(f.focus_on("rays"));
    f.press({menu::Key::Down});
    std::printf("  below rays: %s\n", f.focus().c_str());
    CHECK(f.focus() == "acura");
    // The new maker's name stays on its button after layout. Its hint belongs to the new maker too.
    const auto button = f.rt->focused();
    if (button) {
        const auto label = button->child("label");
        const auto rect = label ? label->data.rect("geometry") : std::nullopt;
        CHECK(rect && rect->x == 12 && rect->y == 17 && rect->w == 154 && rect->h == 24);
        CHECK(label && label->data.text("text") == "Acura");
        CHECK(button->data.text("tooltip_text") == "Acura" && button->data.text("tooltip_key").empty());
    }
    f.press({menu::Key::Accept});
    CHECK(f.page() == "WheelShopRoot");
    std::printf("  acura's first wheel: %s %s\n", f.focus().c_str(), f.text_of("Name").c_str());
    CHECK(f.text_of("Name") == (test::spec_ii(*disc) ? "Acura CL 3.2 Type-S '01" : "Acura CL 3.2 Type-S `01"));
    const s64 money = f.rt->game().money;
    f.press({menu::Key::Accept, menu::Key::Accept, menu::Key::Accept});
    menu::Database& d = menu::natives_of(*f.rt)->db();
    const s64 fitted = f.rt->game().garage[0].record->wheel(0);
    CHECK(f.rt->game().money == money - 500 && fitted != -1 && d.label(u64(fitted)) == "acra0001_stock");
    // The lobby's picker and card must preview the same rim as the shop.
    const auto garage = menu::garage_choices(*f.rt);
    CHECK(!garage.empty() && garage[0].slot == 0 && garage[0].wheel == "acra0001_stock");
    CHECK(f.clean());
}

namespace {

// A .glb of a triangle a name, the k-th's at height k + 1 (`under`: the names' nodes are empty, the triangles on a child each).
Bytes named_glb(const std::vector<std::string>& names, bool under = false) {
    std::string nodes, meshes, accessors, roots;
    std::vector<float> points;
    for (size_t k = 0; k < names.size(); ++k) {
        const std::string n = std::to_string(k), comma = k ? "," : "";
        const float y = float(k + 1);
        points.insert(points.end(), {0, y, 0, 0, y, 1, 1, y, 0});
        meshes += comma + "{\"primitives\":[{\"attributes\":{\"POSITION\":" + n + "}}]}";
        accessors += comma + "{\"bufferView\":0,\"byteOffset\":" + std::to_string(k * 36) + ",\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"}";
        nodes += comma + "{\"name\":\"" + names[k] + "\"," + (under ? "\"children\":[" + std::to_string(names.size() + k) + "]}" : "\"mesh\":" + n + "}");
        roots += comma + n;
    }
    if (under)
        for (size_t k = 0; k < names.size(); ++k) nodes += ",{\"name\":\"part\",\"mesh\":" + std::to_string(k) + "}";
    const std::string size = std::to_string(points.size() * 4);
    std::string json = "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[" + roots + "]}],\"nodes\":[" + nodes + "],\"meshes\":[" + meshes +
                       "],\"accessors\":[" + accessors + "],\"bufferViews\":[{\"buffer\":0,\"byteLength\":" + size + "}],\"buffers\":[{\"byteLength\":" + size + "}]}";
    json.resize((json.size() + 3) & ~size_t(3), ' ');
    Bytes out;
    const auto word = [&](u32 v) { for (int i = 0; i < 4; ++i) out.push_back(u8(v >> (8 * i))); };
    word(0x46546C67), word(2), word(u32(28 + json.size() + points.size() * 4));
    word(u32(json.size())), word(0x4E4F534A), out.insert(out.end(), json.begin(), json.end());
    word(u32(points.size() * 4)), word(0x004E4942);
    const u8* p = reinterpret_cast<const u8*>(points.data());
    out.insert(out.end(), p, p + points.size() * 4);
    return out;
}

// The triangles each wheel shows by their heights ("1", "23"), a mirrored wheel's after a "-".
std::array<std::string, 4> wheels_of(const std::vector<std::string>& names, bool under = false) {
    const race::GlbWheelSet w = race::load_glb_wheels(named_glb(names, under), {}, {});
    std::array<std::string, 4> out;
    for (size_t i = 0; i < 4; ++i) {
        std::set<int> heights;
        for (const gt3r::scene::Mesh& m : w.rim[i].meshes)
            for (const gt3r::scene::Vertex& v : m.vertices) heights.insert(int(std::lround(v.pos[1])));
        if (w.mirror[i]) out[i] = "-";
        for (int h : heights) out[i] += std::to_string(h);
    }
    return out;
}

} // namespace

// A rim's file read as the game reads it: load_glb makes one mesh of all it loads, so the wheels are told apart before.
TEST(glb_wheel_split_modes) {
    using Set = std::array<std::string, 4>; // FL, FR, RL, RR
    CHECK((wheels_of({"rim_chrome", "bolts"}) == Set{"12", "-12", "12", "-12"}));                          // no wheel's name: one rim
    CHECK((wheels_of({"wheel_front", "wheel_rear"}) == Set{"1", "-1", "2", "-2"}));                        // an axle's pair
    CHECK((wheels_of({"wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr"}) == Set{"1", "2", "3", "4"}));       // four, as made
    CHECK((wheels_of({"wheel_fl_spokes", "wheel_fl_lip", "wheel_rl"}) == Set{"12", "-12", "3", "-3"}));    // the left ones alone
    CHECK((wheels_of({"wheel_fr", "wheel_rr"}) == Set{"-1", "1", "-2", "2"}));                             // the right ones alone
    CHECK((wheels_of({"default_rim", "wheel_rear"}) == Set{"1", "-1", "2", "-2"}));                        // an axle left to the unnamed
    CHECK((wheels_of({"wheel_fl", "wheel_fr"}) == Set{"1", "2", "1", "2"}));                               // ... or to the other axle
    CHECK((wheels_of({"front_left", "Wheel Front Right", "rear-l", "wheel.rear.right.lip"}) == Set{"1", "2", "3", "4"}));
    CHECK((wheels_of({"wheel_front", "wheel_rear"}, true) == Set{"1", "-1", "2", "-2"}));                  // the meshes on nodes under them
    // A place's letters further in a name are no place: one rim, whole.
    CHECK((wheels_of({"WHEEL_LF_A_STYLE1_s0_TY", "WHEEL_LF_A_STYLE1_s1_FL", "rim_front", "r_1"}) == Set{"1234", "-1234", "1234", "-1234"}));
    // A single rim's front and rear parts are no axles: an axle alone is the whole name or follows `wheel`.
    CHECK((wheels_of({"front_face", "rear_barrel"}) == Set{"12", "-12", "12", "-12"}));
    CHECK((wheels_of({"Front", "rear"}) == Set{"1", "-1", "2", "-2"}));
    CHECK((wheels_of({"wheel_front_face", "wheel_rear_barrel"}) == Set{"1", "-1", "2", "-2"}));
    CHECK((wheels_of({"front_left_face", "rear_r_barrel"}) == Set{"1", "-1", "-2", "2"}));
}
