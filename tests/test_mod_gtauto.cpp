// The Lua mods' conversions in GT Auto (menu/mod_gtauto.cpp): the game's question, the change paid and saved at once, a model that
// never appears, and a reserved place when the new car's mod is gone.

#include "menu_run_flow.h"

#include "base/config.h"
#include "gt4r/campaign/authoring.h"
#include "gt4r/campaign/library.h"
#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/menu/faces_car.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/mod_gtauto.h"
#include "gt4r/menu/no_card.h"
#include "gt4r/mods/lua.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <fstream>

using script::Value;

namespace {

constexpr const char* kLongName = "Garapas Competizione Super Turismo Evoluzione Race Car `26";

// A Lua mod offering the mod car "ga_race", and the file that car comes from.
struct Shop {
    std::filesystem::path root, data;
    gt3r::IniDocument config;
    gt3r::Vfs fs{nullptr};
    gt4r::mods::Host host;
    std::shared_ptr<const campaign::Resolved> career;
    std::shared_ptr<std::string> cars = std::make_shared<std::string>();
    std::string list;

    explicit Shop(const std::string& name) : root(std::filesystem::temp_directory_path() / ("gt4r_test_gtauto_" + name)), data(root / "data") {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root / "mods" / "shop");
        std::filesystem::create_directories(data), std::filesystem::create_directories(root / "cars");
        std::ofstream(root / "mods/shop/mod.ini") << "[extension]\napi = 2\ntype = hud\ngtauto = on\n";
        std::ofstream(root / "mods/shop/main.lua") << "function on_gtauto_items() return {{id='work', label='Work'}} end\n"
                                                      "function on_gtauto_select(id, g)\n"
                                                      "    local to = g.car == 'ga_race' and 'ga_race_2' or 'ga_race'\n"
                                                      "    if not g.has_car(to) then return {message='None'} end\n"
                                                      "    return {replace_car=to, cost=250000, done_message='Ready'}\n"
                                                      "end\n";
        for (const char* label : {"ga_race", "ga_race_2"}) {
            const auto ini = root / "cars" / (std::string(label) + ".ini");
            std::ofstream(ini) << "[car]\nlabel = " << label << "\nname = " << kLongName << "\ndonor = civic_sir2_92\n";
            list += std::string("cars") + "\t" + ini.string() + "\n";
        }
        *cars = list;
        fs.scan_mods((root / "mods").string(), &config);
        host.reload(&fs, config);
        const auto* e = host.find("shop");
        CHECK(e && e->available());
        if (e) e->allow(config, true);
        host.reload(&fs, config);
    }
    ~Shop() {
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }
    // The game on its own saves (no console's card), as the app plays it.
    std::unique_ptr<Flow> flow(Disc& disc, const std::string& language = "US") {
        Disc* d = &disc;
        auto list_now = cars;
        return std::make_unique<Flow>(disc, language, data.string(), false, std::string(), std::string(),
                                      [d, list_now](const std::string& path) -> std::optional<Bytes> {
                                          if (path == "mods/.cars") return Bytes(list_now->begin(), list_now->end());
                                          const gt3r::Volume::Entry* e = d->volume().find(path);
                                          return e ? std::optional<Bytes>(d->volume().read(*e)) : std::nullopt;
                                      },
                                      career, &host);
    }
};

menu::GarageEntry& driven(Flow& f) { return f.rt->game().garage[size_t(f.rt->game().riding_car)]; }

// A first boot without a card: a name entered, the game made and saved, Gran Turismo mode's map.
bool new_game_to_gt_mode(Flow& f) {
    f.boot_to_name_entry();
    if (f.page() != "EntryRoot" || !f.type_p()) return false;
    f.press({menu::Key::Accept, menu::Key::Accept});
    for (int i = 0; i < 40 && !f.rt->finished() && f.page() != "MovieRoot"; ++i) f.press({menu::Key::Accept});
    if (f.page() == "MovieRoot") f.press({menu::Key::Start});
    if (!f.rt->finished() || !f.rt->advance()) return false;
    f.rt->settle();
    if (!test::title_item(*f.rt, "GTmode")) return false;
    f.press({menu::Key::Accept});
    if (!f.rt->finished() || !f.rt->advance()) return false;
    f.rt->settle();
    f.past_messages();
    return f.page() == "TopRoot" && f.rt->game().valid_game_data;
}

// Gran Turismo mode with a car that has seen some use, saved.
std::unique_ptr<Flow> with_a_used_car(Shop& shop, Disc& disc, const std::string& language = "US") {
    auto f = shop.flow(disc, language);
    CHECK(new_game_to_gt_mode(*f));
    menu::GameState& g = f->rt->game();
    g.money = 1'000'000;
    script::Vm& vm = f->rt->vm();
    const Value garage = vm.attribute(vm.lookup("main::game"), "garage");
    const Value add[2] = {Value::string("civic_sir2_92"), Value::integer(1)};
    const Value ride[1] = {vm.call(vm.attribute(garage, "addNewCar"), add)};
    CHECK(vm.call(vm.attribute(garage, "changeRidingCar"), ride).as_string() == "OK" && g.garage_count() == 1 && g.riding_car == 0);
    menu::GarageEntry& e = driven(*f);
    if (!e.record) e.record = menu::car_from_entry(menu::natives_of(*f->rt)->db(), g, g.riding_car, false)->own;
    e.record->set_odometer(12'345'678), e.record->set_condition(1, 4321), e.record->set_condition(2, 98765), e.record->set_condition(3, 0.25f);
    for (int part : {3, 17, 40, 88}) e.record->set_owned(part, true);
    e.record->set_active_sheet(1), e.record->sheet(1)[0x12F] = 7;
    CHECK(menu::save_game_now(*f->rt).empty());
    return f;
}

// The game as saved, started again.
std::unique_ptr<Flow> started_again(Shop& shop, Disc& disc) {
    auto f = shop.flow(disc);
    f->rt->boot();
    CHECK(menu::load_saved_game(*f->rt));
    return f;
}

bool to_gt_auto(Flow& f) {
    f.map_focus("GTAuto");
    f.press({menu::Key::Accept});
    f.frames(200);
    f.rt->settle();
    return f.page() == "GTAutoRoot" && f.focus_on("lua_gtauto_0_");
}

std::shared_ptr<menu::CarModelObject> scene_car(Flow& f, std::string* shown = nullptr) {
    for (const auto& p : f.rt->open_pages())
        if (p->name == "OilChangeRoot")
            if (const auto face = p->child("CarFace")) {
                if (shown) *shown = face->data.text("car_code");
                return f.rt->vm().attribute(menu::widget_value(face), "car_model").as<menu::CarModelObject>();
            }
    return nullptr;
}

// The pictures of the scene, the screen drawing every car but `never`.
void play(Flow& f, const std::string& never, const std::function<bool()>& until, int most = 6000) {
    for (int i = 0; i < most && !until(); ++i) {
        std::string shown;
        if (const auto car = scene_car(f, &shown); car && shown != never) car->m.drawn_car = shown, car->m.step();
        f.rt->update();
    }
}

std::string dialog(Flow& f) {
    std::string text;
    if (f.page() != "ConfirmDialog") return text;
    std::function<void(const menu::LiveWidget&)> all = [&](const menu::LiveWidget& w) {
        if (w.data.type == "TextFace" || w.data.type == "MTextFace") text += w.data.text("text") + "|";
        for (const auto& c : w.children) all(*c);
    };
    all(*f.rt->current_page());
    size_t line = 0; // (the disc's dialog cuts a line wider than the screen)
    for (char& c : text) {
        line = c == '\n' || c == '|' ? 0 : line + 1;
        CHECK(line <= 60);
        if (c == '\n') c = ' ';
    }
    return text;
}

// The button pressed and the question answered Yes: the scene is on.
std::string accept_work(Flow& f) {
    f.press({menu::Key::Accept});
    f.frames(60);
    const std::string asked = dialog(f);
    CHECK(!asked.empty());
    CHECK(f.focus_on("Yes") || f.focus_on("yes") || f.focus_on("OK"));
    f.rt->key(menu::Key::Accept);
    return asked;
}

void convert(Flow& f, const std::string& to) {
    CHECK(to_gt_auto(f));
    accept_work(f);
    play(f, "", [&] { return driven(f).car == to; });
    CHECK(driven(f).car == to);
    play(f, "", [&] { return f.page() == "ConfirmDialog"; });
    f.frames(60);
    CHECK(dialog(f).find("Ready") != std::string::npos);
    f.press({menu::Key::Accept});
    f.frames(300);
    f.rt->settle();
    CHECK(f.page() == "GTAutoRoot" && f.clean());
}

bool same(const menu::GarageEntry& a, const menu::GarageEntry& b) {
    return a.car == b.car && a.used == b.used && a.paint == b.paint && a.day == b.day && a.odometer == b.odometer && a.power == b.power &&
           a.weight == b.weight && a.record.has_value() == b.record.has_value() && (!a.record || a.record->bytes == b.record->bytes);
}

} // namespace

TEST(garage_exchange_validates_before_debit) {
    menu::GameState game;
    menu::GarageEntry car;
    car.car = "original";
    game.riding_car = game.add_car(car);
    game.money = 75;
    car.car = "replacement";
    CHECK(!game.exchange_car(0, "original", car, 75)); // No car record
    car.record.emplace();
    CHECK(!game.exchange_car(0, "original", car, -1));
    CHECK(!game.exchange_car(0, "original", car, 76));
    CHECK(!game.exchange_car(1, "original", car, 75));
    CHECK(!game.exchange_car(0, "stale", car, 75));
    game.series.label = "cup";
    CHECK(!game.exchange_car(0, "original", car, 75));
    game.suspend_series(true);
    CHECK(!game.exchange_car(0, "original", car, 75));
    game.suspend_series(false);
    CHECK(game.money == 75 && game.garage[0].car == "original");
    CHECK(game.exchange_car(0, "original", car, 75));
    CHECK(game.money == 0 && game.garage[0].car == "replacement" && game.garage_count() == 1 && game.need_save);
    CHECK(!game.exchange_car(0, "original", car, 0));
}

TEST(garage_reserved_slots_count_toward_capacity) {
    menu::GameState game;
    game.garage.resize(menu::GameState::kGarageSize);
    for (auto& slot : game.garage) slot.used = true;
    auto& missing = game.garage.front();
    missing.used = false;
    missing.missing_code = 123;
    CHECK(game.garage_count() == int(menu::GameState::kGarageSize) - 1);
    CHECK(game.garage_full() && game.add_car({}) == -1);
    game.garage[1] = {};
    CHECK(!game.garage_full() && game.add_car({}) == 1);
    CHECK(missing.missing() && game.garage_full());
}

TEST(disc_lua_gtauto_championship) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Shop shop("championship");
    auto f = with_a_used_car(shop, *disc);
    auto& game = f->rt->game();
    game.series.label = "jp_mazda_roadster_0500";
    game.series.races_run = 1;
    game.suspend_series(true);
    CHECK(!to_gt_auto(*f));
    CHECK(f->page() == "GTAutoRoot" && game.suspended);
    f->press({menu::Key::Cancel});
    game.suspend_series(false);
    CHECK(to_gt_auto(*f));
}

TEST(disc_lua_gtauto_campaign) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Shop shop("campaign");
    const campaign::Libraries saves(shop.data.string(), disc->info());
    shop.data = saves.folder("");
    with_a_used_car(shop, *disc);
    const auto catalog = campaign::Catalog::read(*disc);
    std::string error;
    const auto manifest = campaign::create((shop.root / "mods").string(), "cup", "Cup", *catalog, campaign::Template::Disc, nullptr, error);
    CHECK(manifest);
    if (!manifest) return;
    gt3r::Vfs vfs(&disc->volume());
    vfs.scan_mods((shop.root / "mods").string(), nullptr);
    db::SpecDb db([&](const auto& path) { return vfs.read(path); }, [&](const auto& dir) { return vfs.list_dir(dir); });
    shop.career = campaign::resolve(*manifest, catalog, vfs.mods(), db);
    CHECK(shop.career->playable());
    shop.data = saves.folder(manifest->id);
    {
        auto f = with_a_used_car(shop, *disc);
        convert(*f, "ga_race");
    }
    const auto saved = started_again(shop, *disc);
    CHECK(saved->rt->game().riding_car == 0 && driven(*saved).car == "ga_race" && saved->rt->game().money == 750'000);
    shop.career.reset();
    shop.data = saves.folder("");
    const auto untouched = started_again(shop, *disc);
    CHECK(untouched->rt->game().riding_car == 0 && driven(*untouched).car == "civic_sir2_92" && untouched->rt->game().money == 1'000'000);
}

// Multiple scripts may use the same item id. Every entry must still reach its owner.
TEST(disc_lua_gtauto_services) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    using menu::Key;
    for (int count : {2, 3, 8}) {
        Shop shop("services_" + std::to_string(count));
        const auto extra = shop.root / "mods" / "zz_shop";
        std::filesystem::create_directories(extra);
        std::ofstream(extra / "mod.ini") << "[extension]\napi=2\ntype=hud\ngtauto=on\n";
        std::ofstream(extra / "main.lua") << "function on_gtauto_items() local t={{id='work',label='Other'}} "
            "for i=3," << count << " do t[#t+1]={id='x'..i,label='Option '..i} end return t end\n"
            "function on_gtauto_select(id,g) return {message='Selected '..id} end";
        shop.fs.scan_mods((shop.root / "mods").string(), &shop.config);
        shop.host.reload(&shop.fs, shop.config);
        const auto* extra_mod = shop.host.find("zz_shop");
        CHECK(extra_mod && extra_mod->available());
        if (!extra_mod) return;
        extra_mod->allow(shop.config, true);
        shop.host.reload(&shop.fs, shop.config);
        const auto f = with_a_used_car(shop, *disc);
        CHECK(to_gt_auto(*f));
        if (count == 2) {
            CHECK(f->focus_on("lua_gtauto_1_"));
        } else {
            f->press({Key::Accept});
            CHECK(f->page() == "GTAutoServices");
            if (f->page() != "GTAutoServices") return;
            f->press({Key::Down, Key::Cancel});
            CHECK(f->page() == "GTAutoRoot" && f->focus() == "lua_gtauto_0_");
            f->press({Key::Accept});
            auto list = f->rt->current_page()->child("list");
            CHECK(list && list->children.size() == size_t(count));
            if (!list) return;
            for (int i = 1; i < count; ++i) f->press({Key::Down});
            f->frames(60);
            CHECK(list->index() == count - 1);
            if (count > 6) CHECK(list->scroll < 0);
        }
        f->press({Key::Accept});
        f->frames(60);
        const std::string expected = count == 2 ? "work" : "x" + std::to_string(count);
        CHECK(dialog(*f).find("Selected " + expected) != std::string::npos);
        CHECK(f->rt->game().money == 1'000'000 && driven(*f).car == "civic_sir2_92" && f->clean());
    }
}

// Both cars, the price and what is lost are always there, whatever the script says.
TEST(disc_lua_gtauto_question) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Shop shop("question");
    const auto f = with_a_used_car(shop, *disc);
    menu::Database& d = menu::natives_of(*f->rt)->db();
    const std::string original = d.car(driven(*f).car)->name;
    CHECK(to_gt_auto(*f));
    f->press({menu::Key::Accept});
    f->frames(60);
    const std::string asked = dialog(*f);
    CHECK(asked.find("Permanently") != std::string::npos);
    size_t at = 0;
    for (const std::string& part : {original, std::string(kLongName), std::string("250"), std::string("mileage")}) {
        const size_t found = asked.find(part, at);
        CHECK(found != std::string::npos);
        if (found != std::string::npos) at = found;
    }
    // Refused, nothing is touched.
    const menu::GarageEntry before = driven(*f);
    f->press({menu::Key::Cancel});
    f->frames(60);
    CHECK(f->page() == "GTAutoRoot" && same(driven(*f), before) && f->rt->game().money == 1'000'000);
    // Not enough credits: no question at all.
    f->rt->game().money = 249'999;
    CHECK(f->focus_on("lua_gtauto_0_"));
    f->press({menu::Key::Accept});
    f->frames(60);
    CHECK(dialog(*f).find(kLongName) == std::string::npos && dialog(*f).find("credits") != std::string::npos);
    CHECK(f->clean());
}

// The credits, the car and the save change together, once the new car is on the screen.
TEST(disc_lua_gtauto_converts_at_once) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Shop shop("once");
    const auto f = with_a_used_car(shop, *disc);
    const menu::GarageEntry before = driven(*f);
    CHECK(to_gt_auto(*f));
    accept_work(*f);
    bool split = false;
    play(*f, "", [&] {
        const bool paid = f->rt->game().money != 1'000'000, changed = driven(*f).car != before.car;
        split = split || paid != changed;
        return changed;
    });
    CHECK(!split && driven(*f).car == "ga_race" && f->rt->game().money == 750'000 && f->rt->game().garage_count() == 1);
    CHECK(driven(*f).record && driven(*f).record->odometer() == 0);
    {
        // The game on the card is already the new one: the app closed here loses nothing.
        const auto again = started_again(shop, *disc);
        CHECK(driven(*again).car == "ga_race" && again->rt->game().money == 750'000);
        CHECK(again->rt->game().garage_count() == 1);
    }
    play(*f, "", [&] { return f->page() == "ConfirmDialog"; });
    f->frames(60);
    f->press({menu::Key::Accept});
    f->frames(300);
    f->rt->settle();
    CHECK(f->page() == "GTAutoRoot" && f->clean());
}

// Either model never on the screen: GT Auto again with a notice, nothing charged, changed or written.
TEST(disc_lua_gtauto_model_never_appears) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    for (const bool old_one : {true, false}) {
        Shop shop(old_one ? "never_old" : "never_new");
        const auto f = with_a_used_car(shop, *disc);
        const menu::GarageEntry before = driven(*f);
        const auto file = menu::natives_of(*f->rt)->card().folder();
        const auto written = std::filesystem::last_write_time(file + "garage");
        CHECK(to_gt_auto(*f));
        accept_work(*f);
        int pictures = 0;
        play(*f, old_one ? before.car : "ga_race", [&] { return ++pictures, f->page() == "ConfirmDialog" && pictures > 60; });
        f->frames(60);
        std::printf("  %s: given up after %d pictures\n", old_one ? "the original" : "the new car", pictures);
        CHECK(dialog(*f).find("Nothing was charged") != std::string::npos);
        CHECK(same(driven(*f), before) && f->rt->game().money == 1'000'000);
        CHECK(std::filesystem::last_write_time(file + "garage") == written);
        f->press({menu::Key::Accept});
        f->frames(300);
        f->rt->settle();
        CHECK(f->page() == "GTAutoRoot");
        f->press({menu::Key::Cancel}); // (the player has the menus back)
        f->frames(200);
        f->rt->settle();
        CHECK(f->page() == "TopRoot" && f->clean());
    }
}

// A save that fails takes the whole change back.
TEST(disc_lua_gtauto_save_fails) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Shop shop("nosave");
    const auto f = with_a_used_car(shop, *disc);
    const menu::GarageEntry before = driven(*f);
    CHECK(to_gt_auto(*f));
    accept_work(*f);
    // Keep the live save readable. An unreadable garage triggers recovery to a new card.
    const auto folder = std::filesystem::path(menu::natives_of(*f->rt)->card().folder());
    std::filesystem::create_directories(folder / "garage.new" / "blocked");
    play(*f, "", [&] { return scene_car(*f) == nullptr ? false : f->page() == "ConfirmDialog"; });
    CHECK(dialog(*f).find("could not be saved") != std::string::npos);
    CHECK(same(driven(*f), before) && f->rt->game().money == 1'000'000);
}

// The replacement remains the only saved car even while unavailable.
TEST(disc_lua_gtauto_missing_replacement) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Shop shop("back");
    {
        const auto f = with_a_used_car(shop, *disc);
        menu::GarageEntry other;
        other.car = driven(*f).car, other.day = f->rt->game().today;
        while (f->rt->game().add_car(other) >= 0) {}
        convert(*f, "ga_race");
        CHECK(f->rt->game().garage_count() == int(menu::GameState::kGarageSize));
        using enum menu::Key;
        f->press({Cancel});
        CHECK(f->page() == "TopRoot");
        // With the game running.
        shop.cars->clear();
        menu::refresh_mod_cars(*f->rt);
        CHECK(f->rt->game().riding_car == -1 && f->rt->game().garage[0].missing());
        CHECK(f->rt->game().add_car(other) == -1);
        // The dealer must refuse the sale before offering to charge for an undeliverable car.
        f->map_focus("DealerItaly");
        f->press({Accept});
        CHECK(f->page() == "NationRoot" && f->focus() == "alfaromeo");
        f->press({Accept});
        CHECK(f->page() == "DealerRoot" && f->focus() == "New");
        f->press({Accept, Accept, Accept, Accept});
        CHECK(f->page() == "ConfirmDialog" && f->focus() == "OK");
        f->press({Accept});
        CHECK(f->page() == "BuyCarRoot" && f->rt->game().money == 750'000);
        f->press({Cancel, Cancel, Cancel});
        *shop.cars = shop.list;
        menu::refresh_mod_cars(*f->rt);
        CHECK(driven(*f).car == "ga_race" && f->rt->game().garage_count() == int(menu::GameState::kGarageSize));
        driven(*f).record->set_odometer(5'000);
        CHECK(menu::save_game_now(*f->rt).empty());
    }
    shop.cars->clear();
    for (int i = 0; i < 2; ++i) { // (and again after a save without the mod)
        const auto f = started_again(shop, *disc);
        CHECK(f->rt->game().riding_car == -1 && f->rt->game().garage[0].missing());
        CHECK(menu::save_game_now(*f->rt).empty());
    }
    *shop.cars = shop.list;
    const auto f = started_again(shop, *disc);
    CHECK(driven(*f).car == "ga_race" && driven(*f).record && driven(*f).record->odometer() == 5'000);
    CHECK(f->rt->game().money == 750'000);
    CHECK(f->rt->game().garage_count() == int(menu::GameState::kGarageSize));
}

// A second swap does not retain either previous car.
TEST(disc_lua_gtauto_twice) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Shop shop("twice");
    {
        const auto f = with_a_used_car(shop, *disc);
        convert(*f, "ga_race");
        CHECK(f->focus_on("lua_gtauto_0_"));
        accept_work(*f);
        play(*f, "", [&] { return driven(*f).car == "ga_race_2"; });
        CHECK(driven(*f).car == "ga_race_2" && f->rt->game().money == 500'000);
    }
    *shop.cars = shop.list.substr(0, shop.list.find('\n') + 1);
    CHECK(started_again(shop, *disc)->rt->game().garage[0].missing());
    *shop.cars = shop.list;
    CHECK(driven(*started_again(shop, *disc)).car == "ga_race_2");
}
