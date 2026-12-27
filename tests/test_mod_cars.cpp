// Mod cars (formats/db/mod_cars.*): the car file, then a car made of a disc car's rows on the discs of GT4R_DISC.

#include "test_framework.h"
#include "title_page.h"
#include "menu_run_flow.h"

#include "game/data/mod_car_dealer.h"
#include "gt4r/audio/car_sound.h"
#include "gt4r/formats/db/car_export.h"
#include "gt4r/formats/db/car_parts.h"
#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/menu/game.h"
#include "gt4r/menu/program_tables.h"
#include "gt4r/script/adc.h"
#include "gt4r/save/game_data.h"
#include "gt4r/race/mod_car_body.h"
#include "gt4r/sim/car_spec.h"
#include "gt4r/sim/equipment.h"

#include "base/file.h"
#include "formats/png_writer.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <filesystem>
#include <tuple>

using namespace gt4r;

namespace {

const char* const kCar = R"(
[car]
label = gt4r_test_coupe_26   ; a comment
name = Test Coupe `26
maker = Mazda
year = 2026
price = 31500
donor = impreza_wrx_sti_00
category = tuning

[body]
weight_kg = 1180
front_weight_pct = 52
length_mm = 4300
wheelbase_mm = 2500
front_track_mm = 1500
cd = 0.31

[powertrain]
power_kw = 220
max_rpm = 8000
layout = Inline4

[drivetrain]
drive = FR
gears = 3.2, 2.1, 1.5, 1.15, 0.92, 0.78
final_drive = 4.1

[tires]
front = 225/40R18
rear = 255/35R18
grip_pct = 105

[wobble]
x = 1

[raw.STEER]
0x25 = 33

[raw.LSD]
0x1A = 20
)";

// `list` may change after (a mod installed while the game runs).
db::SpecDb open_db(Disc& disc, std::shared_ptr<const std::string> list) {
    gt3r::Volume* vol = &disc.volume();
    return db::SpecDb(
        [vol, list](const std::string& path) -> std::optional<Bytes> {
            if (path == "mods/.cars") return Bytes(list->begin(), list->end());
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        },
        [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
}
db::SpecDb open_db(Disc& disc, std::string list) { return open_db(disc, std::make_shared<const std::string>(std::move(list))); }


// The file written in a folder of its own, "<mod>\t<path>" as the file layer lists it.
std::string write_car(const std::string& name, const std::string& text) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r_test_mod_cars" / "cars";
    std::filesystem::create_directories(dir);
    const std::string path = (dir / name).string();
    gt3r::write_host_file(path, ByteSpan(reinterpret_cast<const u8*>(text.data()), text.size()));
    return "test_mod\t" + path + "\n";
}

} // namespace

TEST(mod_car_file) {
    CHECK(db::parse_tire_size("225/40R18") && db::parse_tire_size("225/40R18")->width_5 == 45 && db::parse_tire_size("225/40R18")->rim_10 == 180);
    CHECK(db::parse_tire_size("165/70 ZR 14.5") && db::parse_tire_size("165/70 ZR 14.5")->rim_10 == 145);
    CHECK(!db::parse_tire_size("223/40R18"));
    CHECK(!db::parse_tire_size("225-40-18"));
    std::string error;
    std::vector<std::string> warnings;
    const std::optional<db::ModCarDef> d = db::parse_mod_car(kCar, &error, &warnings);
    CHECK(d);
    if (!d) return;
    CHECK(d->label == "gt4r_test_coupe_26" && d->name == "Test Coupe `26" && d->donor == "impreza_wrx_sti_00");
    CHECK(d->price && *d->price == 31500 && d->category && *d->category == 2);
    CHECK(d->gears.size() == 6 && std::fabs(d->gears[5] - 0.78f) < 1e-6f);
    CHECK(d->drive && *d->drive == 0);
    CHECK(d->front_tire && d->rear_tire && d->rear_tire->width_5 == 51);
    CHECK(warnings.size() == 1); // [wobble] x
    // What a car cannot be.
    CHECK(!db::parse_mod_car("[car]\nlabel = Bad Label\nname = x\ndonor = y\n", &error));
    CHECK(!db::parse_mod_car("[car]\nlabel = ok\nname = x\n", &error) && error.find("donor") != std::string::npos);
    CHECK(!db::parse_mod_car("[car]\nlabel = ok\nname = x\ndonor = y\n[raw.TIRESIZE]\n0 = 1\n", &error));
    CHECK(db::parse_mod_car("[car]\nlabel = ok\nname = x\ndonor = y\n[raw.chassis]\n0x1D = 120\n0x00:u16 = 4000\n", &error));
    CHECK(db::parse_mod_car("[car]\nlabel = ok\nname = x\ndonor = y\n[raw.LSD]\n0x03 = 1\n[raw.steer]\n0x25 = 30\n[raw.BRAKECONTROLLER]\n0x06 = 5\n", &error));
    CHECK(!db::parse_mod_car("[car]\nlabel = ok\nname = x\ndonor = y\n[raw.TCSC]\n0x09 = 1\n", &error));
    // [material.<name>]: a body of its own's lighting and reflection per material (the engine's GlbMaterialSettings).
    const std::string base = "[car]\nlabel = ok\nname = x\ndonor = y\n";
    const auto m = db::parse_mod_car(base + "[material.Paint]\nspecular = 2\nshininess = 16\nreflection_c1 = 0.4 0.4 0.4\n", &error);
    CHECK(m && m->materials.size() == 1 && m->materials[0].name == "Paint" && m->materials[0].shininess == 16.0f);
    CHECK(m && m->materials[0].reflection_c1 && (*m->materials[0].reflection_c1)[2] == 0.4f);
    CHECK(!db::parse_mod_car(base + "[material.paint]\nreflection = 3\n", &error) && error.find("reflection") != std::string::npos);
    // [raw.<TABLE>.all] / [raw.<TABLE>.<n>], [car] engine_fits_donor, [model] exhaust & wing.
    const auto ext = db::parse_mod_car(
        base + "engine_fits_donor = rx8_03\n"
               "[model]\nexhaust = 0.45 0.28 -2.15, -0.45 0.28 -2.15 0.05 0.0 -1.0\nwing = 0.0 1.15 -2.02 1.55\n"
               "[raw.SUSPENSION.all]\n0x34 = 80\n[raw.SUSPENSION.1]\n0x35 = 95\n",
        &error);
    CHECK(ext && ext->engine_fits_donor == "rx8_03");
    CHECK(ext && ext->exhausts.size() == 2 && std::fabs(ext->exhausts[0].pos[0] - 0.45f) < 1e-6f && std::fabs(ext->exhausts[1].dir[0] - 0.05f) < 1e-6f);
    CHECK(ext && ext->wing && std::fabs(ext->wing->pos[1] - 1.15f) < 1e-6f && std::fabs(ext->wing->width - 1.55f) < 1e-6f);
    CHECK(ext && ext->pokes.size() == 2 && ext->pokes[0].row == -2 && ext->pokes[1].row == 1);
    CHECK(!db::parse_mod_car(base + "[raw.SUSPENSION.bad]\n0x34 = 80\n", &error));
    CHECK(!db::parse_mod_car(base + "[model]\nexhaust = 1 2\n", &error));
    CHECK(!db::parse_mod_car(base + "[model]\nwing = 0 1 -2 0\n", &error));
    // The driver's side: [model] driver, else [car] driver_side (the other game's key), any case; nothing else.
    {
        const auto side = [&](const std::string& text) {
            const auto d = db::parse_mod_car(text, &error);
            CHECK(d);
            return d ? d->driver_left() : std::nullopt;
        };
        CHECK(!side(base));
        CHECK(side(base + "[model]\ndriver = left\n") == true && side(base + "[model]\ndriver = Right\n") == false);
        CHECK(side(base + "driver_side = LEFT\n") == true && side(base + "driver_side = right\n") == false);
        CHECK(side(base + "driver_side = left\n[model]\ndriver = right\n") == false);
        CHECK(side("[model]\ndriver = left\n" + base) == true); // ([model] first in the file: it still counts)
        CHECK(!db::parse_mod_car(base + "[model]\ndriver = middle\n", &error) && error.find("driver") != std::string::npos);
        CHECK(!db::parse_mod_car(base + "driver_side = both\n", &error) && error.find("driver_side") != std::string::npos);
        std::vector<std::string> warnings;
        CHECK(db::parse_mod_car(base + "[model]\ndriver = left\n", &error, &warnings));
        CHECK(std::any_of(warnings.begin(), warnings.end(), [](const std::string& w) { return w.find("body of the mod's own") != std::string::npos; }));
        warnings.clear();
        CHECK(db::parse_mod_car(base + "[model]\nfile = a.glb\ndriver = left\n", &error, &warnings));
        CHECK(std::none_of(warnings.begin(), warnings.end(), [](const std::string& w) { return w.find("driver") != std::string::npos; }));
    }
    // A row's id is the label's, whatever else is loaded.
    CHECK(db::mod_row_id("a", "GENERIC_CAR", 0) == db::mod_row_id("a", "GENERIC_CAR", 0));
    CHECK(db::mod_row_id("a", "GENERIC_CAR", 0) != db::mod_row_id("b", "GENERIC_CAR", 0));
    CHECK(db::mod_row_id("a", "CHASSIS", 0) >= 0x40000000u && db::mod_row_id("a", "CHASSIS", 0) <= 0x7FFFFFFFu);
}

TEST(mod_car_rows) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    db::SpecDb plain = open_db(*disc, "");
    std::string list = write_car("gt4r_test_coupe_26.ini", kCar);
    list += write_car("broken.ini", "[car]\nlabel = gt4r_broken\nname = Broken\ndonor = no_such_car\n");
    db::SpecDb sdb = open_db(*disc, list);
    sdb.set_makers({{0x16, "mazda"}, {2, "toyota"}}); // (the US program's numbers: rx8_types_03's maker)
    const db::ModCars& mods = sdb.mod_cars();
    CHECK(mods.statuses().size() == 2);
    CHECK(mods.labels() == std::vector<std::string>{"gt4r_test_coupe_26"});
    for (const db::ModCarStatus& s : mods.statuses())
        if (s.label == "gt4r_broken") CHECK(s.error.find("no_such_car") != std::string::npos);

    // The car in the tables: its row, its name, its paints (the donor's body).
    const std::optional<db::CarParts> car = db::car_parts(sdb, "gt4r_test_coupe_26");
    const std::optional<db::CarParts> donor = db::car_parts(sdb, "impreza_wrx_sti_00");
    CHECK(car && donor);
    if (!car || !donor) return;
    CHECK(car->car_id == db::mod_row_id("gt4r_test_coupe_26", "GENERIC_CAR", 0));
    CHECK(rd32(ByteSpan(car->car_row), 8) == 31500 && rd16(ByteSpan(car->car_row), 0x0C) == 2026);
    CHECK(car->car_row[0x0F] == 0x16 && car->car_row[0x11] % 100 == 2);
    // Mazda's brand (the pages' maker name: rx8_types_03's +0x10) and country, not the donor's Subaru.
    const std::optional<db::CarParts> rx8 = db::car_parts(sdb, "rx8_types_03");
    CHECK(rx8 && rx8->car_row.size() > 0x10 && car->car_row[0x10] == rx8->car_row[0x10] && car->car_row[0x0E] == rx8->car_row[0x0E]);
    const std::vector<db::CarEntry> all = sdb.cars(), disc_cars = plain.cars();
    CHECK(all.size() == disc_cars.size() + 1);
    const db::CarEntry* entry = nullptr;
    const db::CarEntry* donor_entry = nullptr;
    for (const db::CarEntry& e : all) {
        if (e.label == "gt4r_test_coupe_26") entry = &e;
        if (e.label == "impreza_wrx_sti_00") donor_entry = &e;
    }
    CHECK(entry && donor_entry);
    if (entry && donor_entry) {
        CHECK(entry->name == "Test Coupe `26");
        CHECK(entry->model == donor_entry->model && entry->paints == donor_entry->paints && entry->paints > 0);
    }
    // The donor is as it was.
    const std::optional<db::CarParts> plain_donor = db::car_parts(plain, "impreza_wrx_sti_00");
    CHECK(plain_donor && plain_donor->parts == donor->parts && plain_donor->car_row == donor->car_row);

    // Its own rows where the file changes them, the donor's where it does not.
    CHECK(car->part(db::PartTable::Chassis) != donor->part(db::PartTable::Chassis));
    CHECK(car->part(db::PartTable::Brake) != donor->part(db::PartTable::Brake));
    // STEER and LSD: the stock rows its own, with the file's bytes; the rest of the row the donor's.
    for (const db::PartTable t : {db::PartTable::Steer, db::PartTable::Lsd}) {
        const ByteSpan own = db::part_row(sdb, car->part(t)), was = db::part_row(sdb, donor->part(t));
        CHECK(car->part(t) != donor->part(t) && !own.empty() && own.size() == was.size());
    }
    const ByteSpan st = db::part_row(sdb, car->part(db::PartTable::Steer)), lsd = db::part_row(sdb, car->part(db::PartTable::Lsd));
    CHECK(st.size() > 0x25 && st[0x25] == 33);
    CHECK(lsd.size() > 0x1A && lsd[0x1A] == 20);
    const ByteSpan dlsd = db::part_row(sdb, donor->part(db::PartTable::Lsd));
    CHECK(lsd.size() > 0x1A && lsd.size() == dlsd.size() && std::equal(lsd.begin(), lsd.begin() + 0x1A, dlsd.begin()));
    const std::optional<db::Chassis> ch = db::Chassis::read(db::part_row(sdb, car->part(db::PartTable::Chassis)));
    CHECK(ch && ch->weight_kg == 1180 && ch->length_mm == 4300 && ch->wheelbase_mm == 2500 && ch->front_weight_pct == 52);
    const std::optional<db::Engine> en = db::Engine::read(db::part_row(sdb, car->part(db::PartTable::Engine)));
    CHECK(en && en->rev_limit == 80);
    if (en) CHECK(std::fabs(en->peak().ps - 220 / 0.73549875f) < 3);
    const std::optional<db::Drivetrain> dt = db::Drivetrain::read(db::part_row(sdb, car->part(db::PartTable::Drivetrain)));
    CHECK(dt && dt->drive == 0 && dt->awd_system == 0xFE);
    const std::optional<db::Gear> ge = db::Gear::read(db::part_row(sdb, car->part(db::PartTable::Gear)));
    CHECK(ge && ge->gears == 6 && ge->ratio[0] == 3200 && ge->ratio[5] == 780 && ge->final_drive == 4100);
    const ByteSpan ft = db::part_row(sdb, car->part(db::PartTable::FrontTire)), rt = db::part_row(sdb, car->part(db::PartTable::RearTire));
    const std::optional<db::TireSize> fs = db::TireSize::read(db::part_row(sdb, db::PartTable::TireSize, rd32(ft, 0)));
    const std::optional<db::TireSize> rs = db::TireSize::read(db::part_row(sdb, db::PartTable::TireSize, rd32(rt, 0)));
    CHECK(fs && fs->width_mm == 225 && fs->aspect == 40 && std::fabs(fs->rim_inches - 18) < 0.01f);
    CHECK(rs && rs->width_mm == 255 && rs->aspect == 35);
    // The stock tires' compounds 5 % more grip.
    const ByteSpan dft = db::part_row(sdb, donor->part(db::PartTable::FrontTire));
    const ByteSpan c = db::part_row(sdb, db::PartTable::TireCompound, rd32(ft, 8)), dc = db::part_row(sdb, db::PartTable::TireCompound, rd32(dft, 8));
    CHECK(!c.empty() && !dc.empty() && c[1] == u8(std::lround(dc[1] * 1.05)));

    // The parts that fit it: the donor's, its own tires among them.
    const std::optional<Bytes> fits = sdb.car_file(u64(car->car_id)), donor_fits = sdb.car_file(u64(donor->car_id));
    CHECK(fits && donor_fits && fits->size() == donor_fits->size() && fits->size() > 8);
    bool own_tire = false;
    if (fits)
        for (size_t o = 8; o + 16 <= fits->size(); o += 16) {
            const u64 code = rd32(ByteSpan(*fits), o) | (u64(rd32(ByteSpan(*fits), o + 4)) << 32);
            if (u32(code >> 32) == u32(db::PartTable::FrontTire) && u32(code) >= 0x40000000u) own_tire = true;
        }
    CHECK(own_tire);

    // A save keeps it by its code, and the menus' pictures stand in with the donor's.
    const save::Codes codes = save::database_codes(sdb);
    CHECK(codes.code(0, "gt4r_test_coupe_26") == u64(car->car_id) && codes.label(u64(car->car_id)) == "gt4r_test_coupe_26");
    const std::optional<db::ModCars::Picture> mini = mods.picture("/piece/car_mini/gt4r_test_coupe_26.img");
    CHECK(mini && mini->disc == "piece/car_mini/impreza_wrx_sti_00.img" && mini->png.empty());
    const std::optional<db::ModCars::Picture> logo = mods.picture("piece/car_logo2/gt4r_test_coupe_26.img");
    CHECK(logo && logo->disc.empty());
    // Arcade Mode requests the pack path ("image/piece/car_logo2/<label>.png"): resolve via the mod's own label
    // so VFS .img logos load in Arcade Mode without falling back to the donor's logo (#581).
    const std::optional<db::ModCars::Picture> logo_pack = mods.picture("image/piece/car_logo2/gt4r_test_coupe_26.png");
    CHECK(logo_pack && logo_pack->disc == "image/piece/car_logo2/gt4r_test_coupe_26.png" && logo_pack->png.empty());
    CHECK(!mods.picture("piece/car_mini/impreza_wrx_sti_00.img"));

    // Its engine sounds: the donor's.
    const audio::CarSoundFiles sound = audio::car_sound_files(sdb, "gt4r_test_coupe_26"), donor_sound = audio::car_sound_files(sdb, "impreza_wrx_sti_00");
    CHECK(!sound.engine.empty() && sound.engine == donor_sound.engine && sound.exhaust == donor_sound.exhaust);

    // The race builds it: its weight, power, gears and tires in the spec.
    const sim::Program program = sim::Program::load(*disc);
    sim::Equipment eq;
    CHECK(sim::stock_car(sdb, program, "gt4r_test_coupe_26", eq));
    sim::Spec spec;
    sim::build_spec(sdb, program, eq, 0, spec);
    CHECK(spec.weight_kg() == 1180 && spec.gears() == 6 && spec.drive() == 0);
    CHECK(spec.h(0x1C) != 0); // the tread
    CHECK(spec.b(0x42) == 31); // the drag coefficient
}

#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/runtime.h"

#include <algorithm>

namespace {

// The game's menus on the disc with the mods' cars of `list` (the file layer's mods/.cars).
std::unique_ptr<menu::Runtime> menus_with(Disc& d, std::shared_ptr<const std::string> list) {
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
    // The disc's zone, product and language (as the app's menus: EU_carlist on the European disc).
    config.region = d.info().region, config.product = d.info().product;
    if (const std::vector<std::string> langs = menu::project_languages(config.list, "boot"); !langs.empty() && std::find(langs.begin(), langs.end(), config.language) == langs.end())
        config.language = std::find(langs.begin(), langs.end(), d.info().language) != langs.end() ? d.info().language : langs[0];
    return std::make_unique<menu::Runtime>(
        [&d, list](const std::string& path) -> std::optional<Bytes> {
            if (path == "mods/.cars") return Bytes(list->begin(), list->end());
            const gt3r::Volume::Entry* e = d.volume().find(path);
            return e ? std::optional<Bytes>(d.volume().read(*e)) : std::nullopt;
        },
        config);
}
std::unique_ptr<menu::Runtime> menus_with(Disc& d, std::string list) { return menus_with(d, std::make_shared<const std::string>(std::move(list))); }

} // namespace

// A mod car of Alfa Romeo's at the end of its dealer's list, bought there into the garage.
TEST(mod_car_at_its_dealer) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    const std::string list = write_car("gt4r_test_alfa_26.ini", "[car]\nlabel = gt4r_test_alfa_26\nname = Alfa Test `26\nmaker = Alfa Romeo\nprice = 23456\ndonor = _147_20_twinspark_02\n");
    std::unique_ptr<menu::Runtime> rt = menus_with(*disc, list);
    auto press = [&](std::initializer_list<menu::Key> keys) {
        for (menu::Key k : keys) rt->key(k), rt->settle();
    };
    auto page = [&] { return rt->current_page() ? rt->current_page()->name : std::string(); };
    auto focus = [&] { return rt->focused() ? rt->focused()->name : std::string(); };
    menu::GameState& game = rt->game();
    game.card.has_game_data = true, game.username = "Player", game.money = 500000;
    rt->boot();
    rt->start_project(rt->first_project());
    rt->settle();
    if (page() == "MovieRoot") press({menu::Key::Start});
    CHECK(rt->finished() && rt->advance());
    rt->settle();
    CHECK(test::title_item(*rt, "GTmode"));
    press({menu::Key::Accept});
    CHECK(rt->finished() && rt->wanted_project() == "gtmode" && rt->advance());
    rt->settle();
    rt->set_focus(*rt->current_page(), rt->current_page()->child("ScrollWindow")->child("clip")->child("space")->child("DealerItaly"));
    press({menu::Key::Accept});
    CHECK(page() == "NationRoot" && focus() == "alfaromeo");
    // The dealer's list: the disc's five, then the mod car.
    const script::Value carlist = rt->vm().lookup("GTmodeProject::NewCarData::alfaromeo_carlist");
    const std::vector<script::Value>* items = carlist.items();
    CHECK(items && items->size() >= 2 && items->back().as_string() == "gt4r_test_alfa_26"); // (the US disc's five and the mod's)
    CHECK(items && rt->vm().lookup("GTmodeProject::NewCarData::alfaromeo_carnum").i == s32(items->size()));
    press({menu::Key::Accept, menu::Key::Accept});
    CHECK(page() == "BuyCarRoot" && focus() == "CarItem");
    for (size_t i = 0; items && i + 1 < items->size(); ++i) press({menu::Key::Right}); // (to the last: the mod car)
    press({menu::Key::Accept, menu::Key::Accept}); // the car, its paint
    CHECK(focus() == "Buy");
    press({menu::Key::Accept, menu::Key::Right, menu::Key::Accept});
    CHECK(page() == "GetCarRoot");
    CHECK(game.garage.size() == 1 && !game.garage.empty() && game.garage[0].car == "gt4r_test_alfa_26");
    press({menu::Key::Accept}); // "ride it now?" yes: paid
    CHECK(game.money == 500000 - 23456 && game.riding_car == 0);
    bool clean = true;
    for (const std::string& line : rt->log())
        if (line.find("script error") != std::string::npos) clean = false, std::printf("  %s\n", line.c_str());
    CHECK(clean);
}

// A mod's car of an always-open donor (type 2): not one of those the menus keep out of the event halls, as the donor is.
TEST(mod_car_open_top_menus) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    const std::string list = write_car("gt4r_test_open_02.ini", "[car]\nlabel = gt4r_test_open_02\nname = Open Test `02\nmaker = Caterham\nprice = 23456\ndonor = caterham_7_fb_02\n");
    std::unique_ptr<menu::Runtime> rt = menus_with(*disc, list);
    rt->boot();
    const auto type = [&](const char* car) {
        return rt->vm().call(rt->vm().lookup("main::menu::MCarData::GetOpenModelType"), std::vector<script::Value>{script::Value::string(car)}).as_float();
    };
    CHECK(type("caterham_7_fb_02") == 2 && type("gt4r_test_open_02") == 0 && type("cobra_67") == 1);
}

// A mod installed while the game runs (an online download): its car added to the database read already, the cars in before kept.
TEST(mod_car_added_later) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    auto list = std::make_shared<std::string>(write_car("gt4r_test_coupe_26.ini", kCar));
    db::SpecDb sdb = open_db(*disc, list);
    const size_t before = sdb.cars().size();
    const std::optional<db::CarParts> coupe = db::car_parts(sdb, "gt4r_test_coupe_26");
    CHECK(coupe && !db::car_parts(sdb, "gt4r_test_alfa_26"));
    const db::Table* names = sdb.table("CAR_NAME_american");
    *list += write_car("gt4r_test_alfa_26.ini", "[car]\nlabel = gt4r_test_alfa_26\nname = Alfa Test `26\nprice = 23456\ndonor = _147_20_twinspark_02\n");
    CHECK(sdb.add_mod_cars() == std::vector<std::string>{"gt4r_test_alfa_26"});
    CHECK(sdb.add_mod_cars().empty()); // (once)
    CHECK(sdb.table("CAR_NAME_american") == names); // the same table, rows added
    CHECK(sdb.cars().size() == before + 1);
    const std::optional<db::CarParts> alfa = db::car_parts(sdb, "gt4r_test_alfa_26"), coupe2 = db::car_parts(sdb, "gt4r_test_coupe_26");
    CHECK(alfa && coupe2 && coupe2->parts == coupe->parts && coupe2->car_row == coupe->car_row);
    if (alfa) CHECK(rd32(ByteSpan(alfa->car_row), 8) == 23456);
    bool named = false;
    for (const db::CarEntry& e : sdb.cars())
        if (e.label == "gt4r_test_alfa_26") named = e.name == "Alfa Test `26" && e.paints > 0;
    CHECK(named);
    // No description (the name row's +0x0C, MCarData.GetDescriptionID): a mod car is not its donor.
    for (const char* label : {"gt4r_test_alfa_26", "gt4r_test_coupe_26"}) {
        const std::optional<db::CarParts> p = db::car_parts(sdb, label);
        const ByteSpan row = p ? names->row(p->car_id) : ByteSpan{};
        CHECK(row.size() == 16 && rd32(row, 12) == 0);
    }
    // As a database made with both at once has it.
    db::SpecDb both = open_db(*disc, *list);
    const std::optional<db::CarParts> alfa2 = db::car_parts(both, "gt4r_test_alfa_26");
    CHECK(alfa && alfa2 && alfa->car_id == alfa2->car_id && alfa->car_row == alfa2->car_row && alfa->parts == alfa2->parts);
    const sim::Program program = sim::Program::load(*disc);
    sim::Equipment eq, eq2;
    CHECK(sim::stock_car(sdb, program, "gt4r_test_alfa_26", eq) && sim::stock_car(both, program, "gt4r_test_alfa_26", eq2));
    sim::Spec spec, spec2;
    sim::build_spec(sdb, program, eq, 0, spec), sim::build_spec(both, program, eq2, 0, spec2);
    CHECK(spec.weight_kg() == spec2.weight_kg() && spec.weight_kg() > 0 && spec.gears() == spec2.gears());

    // The menus: the car joins its maker's dealer list already read.
    auto menus_list = std::make_shared<std::string>();
    std::unique_ptr<menu::Runtime> rt = menus_with(*disc, menus_list);
    auto press = [&](std::initializer_list<menu::Key> keys) {
        for (menu::Key k : keys) rt->key(k), rt->settle();
    };
    menu::GameState& game = rt->game();
    game.card.has_game_data = true, game.username = "Player", game.money = 500000;
    rt->boot();
    rt->start_project(rt->first_project());
    rt->settle();
    if (rt->current_page() && rt->current_page()->name == "MovieRoot") press({menu::Key::Start});
    CHECK(rt->finished() && rt->advance());
    rt->settle();
    CHECK(test::title_item(*rt, "GTmode"));
    press({menu::Key::Accept});
    CHECK(rt->finished() && rt->wanted_project() == "gtmode" && rt->advance());
    rt->settle();
    rt->set_focus(*rt->current_page(), rt->current_page()->child("ScrollWindow")->child("clip")->child("space")->child("DealerItaly"));
    press({menu::Key::Accept});
    const std::vector<script::Value>* items = rt->vm().lookup("GTmodeProject::NewCarData::alfaromeo_carlist").items();
    const size_t disc_cars = items ? items->size() : 0; // (the US disc's five)
    CHECK(disc_cars > 0);
    *menus_list = *list;
    CHECK(menu::refresh_mod_cars(*rt).size() == 2);
    items = rt->vm().lookup("GTmodeProject::NewCarData::alfaromeo_carlist").items();
    CHECK(items && items->size() == disc_cars + 1 && items->back().as_string() == "gt4r_test_alfa_26");
    CHECK(rt->vm().lookup("GTmodeProject::NewCarData::alfaromeo_carnum").i == s32(disc_cars + 1));
    CHECK(menu::refresh_mod_cars(*rt).empty());
}

// [dealer] list (issue #468): a car for the Legendary page, one for both pages, and a New car of a maker that has only Legendary
// cars on the disc (Plymouth): its list is made so the New cars button shows; taken out again, the lists go as they were.
TEST(mod_car_dealer_pages) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    auto menus_list = std::make_shared<std::string>();
    std::unique_ptr<menu::Runtime> rt = menus_with(*disc, menus_list);
    auto press = [&](std::initializer_list<menu::Key> keys) {
        for (menu::Key k : keys) rt->key(k), rt->settle();
    };
    rt->game().card.has_game_data = true, rt->game().username = "Player";
    rt->boot();
    rt->start_project(rt->first_project());
    rt->settle();
    if (rt->current_page() && rt->current_page()->name == "MovieRoot") press({menu::Key::Start});
    CHECK(rt->finished() && rt->advance());
    rt->settle();
    CHECK(test::title_item(*rt, "GTmode"));
    press({menu::Key::Accept});
    CHECK(rt->finished() && rt->wanted_project() == "gtmode" && rt->advance());
    rt->settle();
    const auto items = [&](const char* module, const char* maker) {
        return rt->vm().lookup(std::string("GTmodeProject::") + module + "::" + maker + "_carlist").items();
    };
    const auto count = [&](const char* module, const char* maker) { return rt->vm().lookup(std::string("GTmodeProject::") + module + "::" + maker + "_carnum").i; };
    const auto has = [&](const char* module, const char* maker, const char* label) {
        const std::vector<script::Value>* v = items(module, maker);
        return v && std::any_of(v->begin(), v->end(), [&](const script::Value& x) { return x.as_string() == label; });
    };
    const size_t alfa_new = items("NewCarData", "alfaromeo") ? items("NewCarData", "alfaromeo")->size() : 0;
    const bool plymouth_new_before = items("NewCarData", "plymouth") != nullptr;
    const size_t plymouth_old = items("LegendCarData", "plymouth") ? items("LegendCarData", "plymouth")->size() : 0;
    *menus_list = write_car("gt4r_test_alfa_both_26.ini", "[car]\nlabel = gt4r_test_alfa_both_26\nname = Alfa Both `26\ndonor = _147_20_twinspark_02\n[dealer]\nlist = both\n") +
                  write_car("gt4r_test_alfa_old_26.ini", "[car]\nlabel = gt4r_test_alfa_old_26\nname = Alfa Old `26\ndonor = _147_20_twinspark_02\n[dealer]\nlist = legendary\n") +
                  write_car("gt4r_test_plym_26.ini", "[car]\nlabel = gt4r_test_plym_26\nname = Plym New `26\ndonor = cuda_440_6_71\n");
    CHECK(menu::refresh_mod_cars(*rt).size() == 3);
    CHECK(has("NewCarData", "alfaromeo", "gt4r_test_alfa_both_26") && !has("NewCarData", "alfaromeo", "gt4r_test_alfa_old_26"));
    CHECK(has("LegendCarData", "alfaromeo", "gt4r_test_alfa_both_26") && has("LegendCarData", "alfaromeo", "gt4r_test_alfa_old_26"));
    CHECK(items("NewCarData", "alfaromeo")->size() == alfa_new + 1);
    CHECK(count("LegendCarData", "alfaromeo") == s32(items("LegendCarData", "alfaromeo")->size()));
    // Plymouth: a New cars list made (the disc had none), its count above 0; its Legendary cars kept.
    CHECK(has("NewCarData", "plymouth", "gt4r_test_plym_26") && (plymouth_new_before || count("NewCarData", "plymouth") == 1));
    CHECK(items("LegendCarData", "plymouth") && items("LegendCarData", "plymouth")->size() == plymouth_old);
    // Taken out: the lists as they were.
    *menus_list = "";
    menu::refresh_mod_cars(*rt);
    CHECK(!has("NewCarData", "alfaromeo", "gt4r_test_alfa_both_26") && !has("LegendCarData", "alfaromeo", "gt4r_test_alfa_old_26"));
    CHECK(items("NewCarData", "alfaromeo")->size() == alfa_new && (plymouth_new_before || items("NewCarData", "plymouth") == nullptr));
}

// `[car] maker` naming a brand (the program's tuners' list): the car is of that brand and on its dealer's lists, as the disc's
// own cars are by their brand. A tuner (Nismo, Spoon) sells it among its complete cars; a brand with New or Legendary cars
// (Pescarolo, Alpine) on those; a brand with no dealer leaves it to its maker's dealer, with a warning. A records car whose file
// names a maker keeps its brand (a Nismo car with `maker = Nissan` stays Nismo's).
TEST(mod_car_tuner_dealer) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    auto menus_list = std::make_shared<std::string>();
    std::unique_ptr<menu::Runtime> rt = menus_with(*disc, menus_list);
    auto press = [&](std::initializer_list<menu::Key> keys) {
        for (menu::Key k : keys) rt->key(k), rt->settle();
    };
    rt->game().card.has_game_data = true, rt->game().username = "Player";
    rt->boot();
    rt->start_project(rt->first_project());
    rt->settle();
    if (rt->current_page() && rt->current_page()->name == "MovieRoot") press({menu::Key::Start});
    CHECK(rt->finished() && rt->advance());
    rt->settle();
    CHECK(test::title_item(*rt, "GTmode"));
    press({menu::Key::Accept});
    CHECK(rt->finished() && rt->wanted_project() == "gtmode" && rt->advance());
    rt->settle();
    menu::Database& d = menu::natives_of(*rt)->db();
    const auto list_of = [&](const char* module, const std::string& key) {
        return rt->vm().lookup(std::string("GTmodeProject::") + module + "::" + key + "_carlist").items();
    };
    const auto has = [&](const char* module, const std::string& key, const std::string& label) {
        const std::vector<script::Value>* v = list_of(module, key);
        return v && std::any_of(v->begin(), v->end(), [&](const script::Value& x) { return x.as_string() == label; });
    };
    const auto anywhere = [&](const std::string& label) {
        for (const char* module : {"NewCarData", "LegendCarData", "CompleteCarData"})
            if (const std::shared_ptr<script::Module> m = rt->vm().lookup(std::string("GTmodeProject::") + module).as<script::Module>())
                for (const auto& [key, v] : m->members)
                    if (key.size() > 8 && key.compare(key.size() - 8, 8, "_carlist") == 0 && has(module, key.substr(0, key.size() - 8), label))
                        return std::string(module) + "::" + key;
        return std::string();
    };
    const auto brand_of = [&](const std::string& label) {
        const ByteSpan row = d.car_row(label);
        const auto it = row.size() > 0x10 ? d.names.tuners.find(row[0x10]) : d.names.tuners.end();
        return it == d.names.tuners.end() ? std::string() : it->second;
    };
    const auto status_of = [&](const std::string& label) -> const db::ModCarStatus* {
        for (const db::ModCarStatus& st : d.db->mod_cars().statuses())
            if (st.label == label) return &st;
        return nullptr;
    };
    // A brand of the program's list that is no maker's and has no dealer's list (its cars elsewhere, or none).
    std::string no_dealer;
    for (const auto& [n, key] : d.names.tuners) {
        bool maker = false;
        for (const auto& [m, name] : d.names.makers) maker = maker || name == key;
        if (!maker && no_dealer.empty() && !list_of("NewCarData", key) && !list_of("LegendCarData", key) && !list_of("CompleteCarData", key))
            no_dealer = key;
    }
    // A Nismo car's records, made on this disc for a car file whose donor it lacks (so the car is made of them).
    std::string why;
    const std::optional<db::CarRecords> rec = db::collect_car_records(*d.db, "r34_gtr_rtune_99", &why);
    CHECK(rec.has_value());
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r_test_mod_cars" / "cars";
    std::filesystem::create_directories(dir);
    if (rec) {
        const Bytes b = rec->serialize();
        gt3r::write_host_file((dir / "gt4r_test_nismo_rec.records").string(), b);
    }
    // An Impreza's records (a car exported whole from the Car database) for a car file naming a tuner, Spoon: the car is
    // Spoon's, of the maker and country most of Spoon's cars have, as a car of a donor is.
    const std::optional<db::CarRecords> impreza = db::collect_car_records(*d.db, "impreza_wrx_sti_00", &why);
    CHECK(impreza.has_value());
    if (impreza) {
        const Bytes b = impreza->serialize();
        gt3r::write_host_file((dir / "gt4r_test_spoon_rec.records").string(), b);
    }
    std::optional<gt3r::data::MakerIds> spoon_usual;
    if (const db::Table* t = d.db->table("GENERIC_CAR"))
        for (const auto& [n, key] : d.names.tuners)
            if (key == "spoon") {
                std::vector<gt3r::data::MakerIds> of;
                for (size_t i = 0; i < t->size(); ++i)
                    if (const ByteSpan r = t->row_at(i); r.size() >= 0x18 && r[0x10] == u32(n)) of.push_back({r[0x0F], r[0x10], r[0x0E]});
                spoon_usual = gt3r::data::usual_ids(of);
            }
    CHECK(spoon_usual.has_value());
    // The Nismo records' own maker and country (a file naming the car's own maker loads them as they are).
    int rec_maker = -1, rec_country = -1;
    if (rec)
        for (const db::CarRecords::Row& r : rec->rows)
            if (r.table == "GENERIC_CAR" && r.bytes.size() >= 0x18) rec_maker = r.bytes[0x0F], rec_country = r.bytes[0x0E];
    const std::string base = "\ndonor = impreza_wrx_sti_00\n";
    std::string list = write_car("gt4r_test_nismo.ini", "[car]\nlabel = gt4r_test_nismo\nname = Test Nismo\nmaker = Nismo" + base) +
                       write_car("gt4r_test_spoon.ini", "[car]\nlabel = gt4r_test_spoon\nname = Test Spoon\nmaker = Spoon" + base) +
                       write_car("gt4r_test_pescarolo.ini", "[car]\nlabel = gt4r_test_pescarolo\nname = Test Pescarolo\nmaker = Pescarolo" + base) +
                       write_car("gt4r_test_alpine.ini", "[car]\nlabel = gt4r_test_alpine\nname = Test Alpine\nmaker = Alpine" + base +
                                                             "[dealer]\nlist = legendary\n") +
                       write_car("gt4r_test_mines.ini", "[car]\nlabel = gt4r_test_mines\nname = Test Mine's\nmaker = Mine's" + base) +
                       write_car("gt4r_test_trd.ini", "[car]\nlabel = gt4r_test_trd\nname = Test TRD\nmaker = TRD" + base) +
                       write_car("gt4r_test_plain_26.ini", "[car]\nlabel = gt4r_test_plain_26\nname = Plain\nmaker = Nissan" + base) +
                       write_car("gt4r_test_nismo_rec.ini", "[car]\nlabel = gt4r_test_nismo_rec\nname = Nismo Records\nmaker = Nissan\n"
                                                            "donor = gt4r_no_such_car\nrecords = gt4r_test_nismo_rec.records\n") +
                       write_car("gt4r_test_spoon_rec.ini", "[car]\nlabel = gt4r_test_spoon_rec\nname = Spoon Records\nmaker = Spoon\n"
                                                            "donor = gt4r_no_such_car\nrecords = gt4r_test_spoon_rec.records\n");
    if (!no_dealer.empty())
        list += write_car("gt4r_test_nodealer.ini", "[car]\nlabel = gt4r_test_nodealer\nname = No Dealer\nmaker = " + no_dealer + base);
    *menus_list = list;
    const std::vector<std::string> added = menu::refresh_mod_cars(*rt);
    std::printf("  %zu cars added; a brand with no dealer: %s\n", added.size(), no_dealer.empty() ? "none" : no_dealer.c_str());
    for (const char* l : {"gt4r_test_nismo", "gt4r_test_spoon", "gt4r_test_pescarolo", "gt4r_test_alpine", "gt4r_test_plain_26", "gt4r_test_nismo_rec", "gt4r_test_nodealer",
                          "gt4r_test_mines", "gt4r_test_trd", "gt4r_test_spoon_rec"})
        std::printf("  %s: brand %s, on %s\n", l, brand_of(l).c_str(), anywhere(l).c_str());
    // A tuner: its complete cars, no maker's New cars.
    CHECK(brand_of("gt4r_test_nismo") == "nismo" && has("CompleteCarData", "nismo", "gt4r_test_nismo") && !has("NewCarData", "nissan", "gt4r_test_nismo"));
    CHECK(brand_of("gt4r_test_spoon") == "spoon" && has("CompleteCarData", "spoon", "gt4r_test_spoon") && !has("NewCarData", "honda", "gt4r_test_spoon"));
    // A tuner whose name has an apostrophe (`maker = Mine's`, the program's key without it), and TRD: each its own brand, on a
    // dealer's list.
    CHECK(gt3r::data::maker_match_key(brand_of("gt4r_test_mines")) == "mines" && !anywhere("gt4r_test_mines").empty());
    CHECK(gt3r::data::maker_match_key(brand_of("gt4r_test_trd")) == "trd" && !anywhere("gt4r_test_trd").empty());
    // A brand with New cars (the Pescarolo C60s, Peugeot's) and one with Legendary cars (Alpine): on those.
    if (list_of("NewCarData", "pescarolo")) CHECK(brand_of("gt4r_test_pescarolo") == "pescarolo" && has("NewCarData", "pescarolo", "gt4r_test_pescarolo"));
    if (list_of("LegendCarData", "alpine"))
        CHECK(brand_of("gt4r_test_alpine") == "alpine" && has("LegendCarData", "alpine", "gt4r_test_alpine") && !list_of("NewCarData", "alpine"));
    // A maker: its own New cars.
    CHECK(brand_of("gt4r_test_plain_26") == "nissan" && has("NewCarData", "nissan", "gt4r_test_plain_26") && !has("CompleteCarData", "nismo", "gt4r_test_plain_26"));
    // A records car naming its maker keeps its brand: Nismo's.
    const db::ModCarStatus* rec_status = status_of("gt4r_test_nismo_rec");
    CHECK(rec_status && rec_status->loaded());
    if (rec_status && !rec_status->loaded()) std::printf("  %s\n", rec_status->error.c_str());
    CHECK(brand_of("gt4r_test_nismo_rec") == "nismo" && has("CompleteCarData", "nismo", "gt4r_test_nismo_rec"));
    const ByteSpan nismo_row = d.car_row("gt4r_test_nismo_rec");
    CHECK(nismo_row.size() >= 0x18 && nismo_row[0x0F] == rec_maker && nismo_row[0x0E] == rec_country);
    // A records car naming a tuner: the tuner's brand, maker and country, on the tuner's complete cars.
    const db::ModCarStatus* spoon_status = status_of("gt4r_test_spoon_rec");
    CHECK(spoon_status && spoon_status->loaded());
    const ByteSpan spoon_row = d.car_row("gt4r_test_spoon_rec");
    CHECK(brand_of("gt4r_test_spoon_rec") == "spoon" && has("CompleteCarData", "spoon", "gt4r_test_spoon_rec"));
    CHECK(spoon_usual && spoon_row.size() >= 0x18 && spoon_row[0x0F] == spoon_usual->maker && spoon_row[0x0E] == spoon_usual->country);
    if (spoon_usual && spoon_row.size() >= 0x18)
        std::printf("  gt4r_test_spoon_rec: maker %d (Spoon's usual %d), country %d (%d); the Impreza's was %d\n", spoon_row[0x0F],
                    spoon_usual->maker, spoon_row[0x0E], spoon_usual->country, d.car_row("impreza_wrx_sti_00").size() > 0x0F ? d.car_row("impreza_wrx_sti_00")[0x0F] : -1);
    // A brand with no dealer: its maker's (the donor's, Subaru) New cars, and a warning on the car's status.
    if (!no_dealer.empty()) {
        CHECK(brand_of("gt4r_test_nodealer") == no_dealer && has("NewCarData", "subaru", "gt4r_test_nodealer"));
        const db::ModCarStatus* st = status_of("gt4r_test_nodealer");
        CHECK(st && std::any_of(st->warnings.begin(), st->warnings.end(), [](const std::string& w) { return w.find("no dealer sells") != std::string::npos; }));
    }
    // The mods out: the lists as the disc has them.
    *menus_list = "";
    menu::refresh_mod_cars(*rt);
    for (const char* l : {"gt4r_test_nismo", "gt4r_test_spoon", "gt4r_test_pescarolo", "gt4r_test_alpine", "gt4r_test_plain_26", "gt4r_test_nismo_rec", "gt4r_test_nodealer",
                          "gt4r_test_mines", "gt4r_test_trd", "gt4r_test_spoon_rec"})
        CHECK(anywhere(l).empty());
    CHECK(list_of("CompleteCarData", "nismo") && !list_of("CompleteCarData", "nismo")->empty());
}

// The warning that no dealer sells a brand's cars is on the car's status as soon as the mods load (the Mods page shows it
// from launch), worked out from the dealers' lists file alone: no menu made, no list built.
TEST(mod_car_dealer_warning_at_load) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    const menu::ProgramTables names = menu::ProgramTables::of(disc->program_image());
    const std::string lists_file = menu::dealer_lists_file(disc->info().region);
    const gt3r::Volume::Entry* e = disc->volume().find(lists_file);
    CHECK(e != nullptr);
    if (!e) return;
    // Every list the file names, in any module: a brand none of them has, and that is no maker's, is sold at no dealer of its own.
    std::set<std::string> listed;
    for (const script::Instruction& in : script::Script::parse(disc->volume().read(*e)).code.instructions)
        if (in.op == script::Op::StaticDefine && in.text.size() > 8 && in.text.compare(in.text.size() - 8, 8, "_carlist") == 0)
            listed.insert(in.text.substr(0, in.text.size() - 8));
    std::string no_dealer;
    for (const auto& [n, key] : names.tuners) {
        bool maker = false;
        for (const auto& [m, name] : names.makers) maker = maker || name == key;
        if (!maker && no_dealer.empty() && !listed.count(key)) no_dealer = key;
    }
    std::printf("  %s: a brand with no dealer: %s\n", lists_file.c_str(), no_dealer.empty() ? "none" : no_dealer.c_str());
    if (no_dealer.empty()) SKIP("every brand of this disc has a dealer");
    const std::string base = "\ndonor = impreza_wrx_sti_00\n";
    const std::string list = write_car("gt4r_test_nodealer.ini", "[car]\nlabel = gt4r_test_nodealer\nname = No Dealer\nmaker = " + no_dealer + base) +
                             write_car("gt4r_test_spoon.ini", "[car]\nlabel = gt4r_test_spoon\nname = Test Spoon\nmaker = Spoon" + base);
    const auto warned = [&](db::SpecDb& sdb, const std::string& label) {
        for (const db::ModCarStatus& st : sdb.mod_cars().statuses())
            if (st.label == label)
                return std::any_of(st.warnings.begin(), st.warnings.end(), [](const std::string& w) { return w.find("no dealer sells") != std::string::npos; });
        return false;
    };
    db::SpecDb sdb = open_db(*disc, list);
    sdb.set_names(names.makers, names.tuners, names.countries);
    sdb.set_dealer_lists(lists_file);
    CHECK(warned(sdb, "gt4r_test_nodealer"));
    CHECK(!warned(sdb, "gt4r_test_spoon")); // (Spoon's complete cars sell it)
    for (const db::ModCarStatus& st : sdb.mod_cars().statuses())
        if (st.label == "gt4r_test_nodealer" && !st.warnings.empty()) std::printf("  %s: %s\n", st.label.c_str(), st.warnings.back().c_str());
    // Without the lists file the database alone has no word on the dealers.
    db::SpecDb plain = open_db(*disc, list);
    plain.set_names(names.makers, names.tuners, names.countries);
    CHECK(!warned(plain, "gt4r_test_nodealer"));
}

// A save with a mod car whose mod was removed: the place is kept as it was (vacant to the pages), the car driven too, and the
// car is back with its mod.
TEST(mod_car_save_without_its_mod) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    // (A folder for the game: Spec II's garage page reads the saved one.)
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-test-mod-car-menus";
    std::filesystem::remove_all(dir);
    Flow h(*disc, "US", test::spec_ii(*disc) ? dir.string() : std::string());
    CHECK(h.gt_mode_with_a_car());
    const std::string list = write_car("gt4r_test_alfa_26.ini", "[car]\nlabel = gt4r_test_alfa_26\nname = Alfa Test `26\nprice = 23456\ndonor = _147_20_twinspark_02\n");
    db::SpecDb with = open_db(*disc, list), without = open_db(*disc, "");
    const save::Codes mod_codes = save::database_codes(with), plain_codes = save::database_codes(without);
    menu::GameState state = h.rt->game();
    CHECK(state.garage.size() == 1 && state.garage[0].record);
    menu::GarageEntry e = state.garage[0];
    e.car = "gt4r_test_alfa_26", e.paint = 1, e.odometer = 1234;
    state.garage.push_back(e);
    state.riding_car = 1;
    const Bytes saved = save::write_game(state, mod_codes);

    // Without the mod: the place vacant to the pages, its code kept; no car driven.
    menu::GameState lacking;
    std::vector<int> wanted; // (the garage file's records, as the card has them)
    CHECK(save::read_game(saved, lacking, plain_codes, &wanted));
    for (int i : wanted) lacking.garage[size_t(i)].record = state.garage[size_t(i)].record;
    CHECK(lacking.garage.size() == 2 && lacking.garage[0].used && lacking.garage[1].missing());
    CHECK(lacking.garage[1].missing_code == mod_codes.code(0, "gt4r_test_alfa_26"));
    CHECK(lacking.riding_car == -1 && lacking.riding_missing == 1 && lacking.garage_count() == 1);
    // Saved again so: the same game.
    const Bytes again = save::write_game(lacking, plain_codes);
    CHECK(again == saved);
    // The mod back: the car and its driving.
    menu::GameState back;
    CHECK(save::read_game(again, back, mod_codes));
    CHECK(back.garage.size() == 2 && back.garage[1].used && back.garage[1].car == "gt4r_test_alfa_26" && back.garage[1].odometer == 1234);
    CHECK(back.riding_car == 1 && back.garage[1].record && back.garage[1].record->bytes == state.garage[1].record->bytes);
    // Another car driven meanwhile: that one is driven, the missing car's place still kept.
    lacking.riding_car = 0;
    menu::GameState other;
    CHECK(save::read_game(save::write_game(lacking, plain_codes), other, mod_codes));
    CHECK(other.riding_car == 0 && other.garage[1].car == "gt4r_test_alfa_26");

    // The menus with the game: the garage shows the one car; the pages run clean.
    h.rt->game() = lacking;
    h.rt->game().riding_car = -1;
    h.map_focus("Home");
    h.press({menu::Key::Accept});
    CHECK(h.page() == "HomeRoot");
    h.focus_on("Garage");
    h.press({menu::Key::Accept});
    if (test::spec_ii(*disc) && h.page() == "ConfirmDialog") h.press({menu::Key::Right, menu::Key::Accept}); // (its garage reads the card, which has no game here: no retry)
    CHECK(h.page() == "GarageRoot");
    std::printf("  garage: %s (page %s)\n", h.text_of("cars").c_str(), h.page().c_str());
    const std::string count = h.text_of("cars"); // (the US disc's "1/1 cars", Europe's "1 of 1 cars")
    CHECK(count.size() > 2 && count[0] == '1' && count.find('1', 1) != std::string::npos);
    CHECK(h.clean());
    std::filesystem::remove_all(dir);
}

#include "gt4r/formats/db/race_events.h"

// A mod car in Gran Turismo mode's pools of opponents ([opponent] races): at the end of each race's pool it names, as sold.
TEST(mod_car_opponent) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    const std::string list = write_car("gt4r_test_alfa_26.ini", "[car]\nlabel = gt4r_test_alfa_26\nname = Alfa Test `26\ndonor = _147_20_twinspark_02\n"
                                                                "[opponent]\nraces = am_sunday_*, no_such_race\n");
    db::SpecDb plain = open_db(*disc, ""), sdb = open_db(*disc, list);
    gt3r::Volume* vol = &disc->volume();
    auto read = [vol](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = vol->find(path);
        return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
    };
    const db::RaceEvents before(plain, read), after(sdb, read);
    int joined = 0;
    for (const std::string& label : after.labels()) {
        const std::optional<db::RaceEvent> e = after.event(label), e0 = before.event(label);
        if (!e || !e0) continue;
        const std::vector<db::Opponent> p = after.pool(*e), p0 = before.pool(*e0);
        const bool sunday = label.rfind("am_sunday_", 0) == 0;
        if (!sunday || p0.empty()) {
            CHECK(p.size() == p0.size());
            continue;
        }
        ++joined;
        CHECK(p.size() == p0.size() + 1);
        if (p.empty()) continue;
        const db::Opponent& o = p.back();
        // (its parts as sold: the set its car row names, the donor's df_pt_sim_ made its own)
        CHECK(o.car == "gt4r_test_alfa_26" && o.parts == "df_pt_sim_gt4r_test_alfa_26" && o.paint == -1);
    }
    CHECK(joined > 0);
    std::printf("  joined %d pools\n", joined);
    bool warned = false;
    for (const db::ModCarStatus& s : sdb.mod_cars().statuses()) warned = warned || !s.warnings.empty();
    CHECK(!warned); // (one name matched)
    // The race draws it as it draws the disc's cars.
    const std::optional<db::RaceEvent> sunday = after.event("am_sunday_0001");
    CHECK(sunday);
    if (sunday) {
        const size_t n = after.pool(*sunday).size();
        float x = 0.999f; // the last entry first
        const std::vector<db::Opponent> drawn = after.draw(*sunday, 1, [&] { return x; });
        CHECK(drawn.size() == 1 && drawn[0].car == "gt4r_test_alfa_26" && n > 1);
    }
}

// An electric drive is refused, with the reason (the game has none of its own).
TEST(mod_car_electric_refused) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    db::SpecDb sdb = open_db(*disc, write_car("gt4r_test_ev_26.ini", "[car]\nlabel = gt4r_test_ev_26\nname = EV `26\ndonor = prius_g_02\n[powertrain]\ntype = electric\n"));
    const std::vector<db::ModCarStatus>& st = sdb.mod_cars().statuses();
    CHECK(st.size() == 1 && !st[0].loaded() && st[0].error.find("no electric drive") != std::string::npos);
    CHECK(!db::car_parts(sdb, "gt4r_test_ev_26"));
}

#include "gt4r/race/mod_car_body.h"
#include "formats/model/gltf.h"
#include "formats/model/gltf_export.h"

// A mod car's body: the borrowed one stretched to its dimensions, or one of its own (a .glb) with its [paints].
TEST(mod_car_body) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    // A body of its own: a triangle as the loader reads it.
    gt3r::scene::Model tri;
    gt3r::scene::Mesh mesh;
    mesh.name = "body";
    for (int i = 0; i < 3; ++i) {
        gt3r::scene::Vertex v;
        v.pos[0] = float(i == 1), v.pos[1] = float(i == 2), v.normal[2] = 1;
        mesh.vertices.push_back(v);
        mesh.indices.push_back(u32(i));
    }
    gt3r::scene::Primitive p;
    p.index_count = 3;
    mesh.primitives.push_back(p);
    tri.meshes.push_back(mesh);
    const Bytes glb = gt3r::export_glb(tri);
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r_test_mod_cars";
    std::filesystem::create_directories(dir / "models");
    gt3r::write_host_file((dir / "models" / "own.glb").string(), ByteSpan(glb));
    CHECK(!gt3r::load_glb(glb).meshes.empty());

    std::string list = write_car("gt4r_test_own_26.ini", "[car]\nlabel = gt4r_test_own_26\nname = Own `26\ndonor = impreza_wrx_sti_00\n"
                                                          "model = rx8_03\n[body]\nlength_mm = 4800\nwheelbase_mm = 2850\n"
                                                          "driver_side = right\n[model]\nfile = models/own.glb\nlower_mm = 10\ndriver = left\n"
                                                         "[material.paint]\nreflection = 1\n"
                                                         "[paints]\nRed = #FF0000\nPearl White = #E7E5DF\nBlue = #0000FF\n");
    list += write_car("gt4r_test_long_26.ini", "[car]\nlabel = gt4r_test_long_26\nname = Long `26\ndonor = impreza_wrx_sti_00\ndriver_side = left\n"
                                               "[body]\nlength_mm = 5200\nwheelbase_mm = 3100\nheight_mm = 1250\n");
    list += write_car("gt4r_test_same_26.ini", "[car]\nlabel = gt4r_test_same_26\nname = Same `26\ndonor = impreza_wrx_sti_00\n"
                                               "[body]\nlength_mm = 5200\n[paints]\nRed = #FF0000\n");
    list += write_car("gt4r_test_unfit_26.ini", "[car]\nlabel = gt4r_test_unfit_26\nname = Unfit `26\ndonor = impreza_wrx_sti_00\nfit_body = no\n"
                                                "[body]\nlength_mm = 5200\n");
    db::SpecDb sdb = open_db(*disc, list);
    for (const db::ModCarStatus& s : sdb.mod_cars().statuses()) CHECK(s.loaded());

    // [paints]: the car's paint rows, their names and colors.
    bool listed = false;
    for (const db::CarEntry& e : sdb.cars())
        if (e.label == "gt4r_test_own_26") listed = e.paints == 3;
    CHECK(listed);
    const db::Table* names = sdb.table("VARIATIONamerican");
    const db::Strings* pool = sdb.strings("american_StrDB");
    const db::Table* link = sdb.table("CAR_VARIATION_american");
    const std::optional<u32> id = sdb.labels("GENERIC_CAR")->id("gt4r_test_own_26");
    CHECK(names && pool && link && id);
    if (names && pool && link && id) {
        size_t first = 0;
        const size_t n = names->rows(rd32(link->row(*id), 0), first);
        CHECK(n == 3);
        if (n == 3) {
            const ByteSpan r = names->row_at(first + 1);
            CHECK(rd32(r, 4) == 2 && pool->at(rd32(r, 0x0C)) == "Pearl White" && r[0x24] == 0xE7 && r[0x25] == 0xE5 && r[0x26] == 0xDF);
        }
    }
    // The body: its own, in the paint chosen.
    const std::optional<race::ModCarBody> own = race::mod_car_body(sdb, "gt4r_test_own_26", false, 0, 1);
    CHECK(own && own->glb && *own->glb == glb && !own->fit && std::fabs(own->lower - 0.01f) < 1e-6f);
    // Camera and fallback points come from the visual model, not the mechanical donor.
    const auto rx = db::car_parts(sdb, "rx8_03");
    CHECK(rx && own && own->donor_fit);
    if (rx && own && own->donor_fit) {
        const auto chassis = db::Chassis::read(db::part_row(sdb, rx->part(db::PartTable::Chassis)));
        CHECK(chassis && own->donor_fit->from_wheelbase == chassis->wheelbase_mm);
        CHECK(own->donor_fit->to_wheelbase == 2850 && own->donor_fit->to_length == 4800);
    }
    CHECK(own && own->materials.size() == 1 && own->materials[0].reflection == 1.0f);
    if (own) { // (its material settings tell its body apart)
        race::ModCarBody other = *own;
        other.materials[0].reflection = 0.5f;
        CHECK(other.key() != own->key());
    }
    if (own && own->paint) CHECK(std::fabs((*own->paint)[0] - 0xE7 / 255.0f) < 1e-6f);
    // Its driver's side: [model] driver over [car] driver_side, and only for a body of its own (a stretched body car keeps its seat).
    CHECK(own && own->driver_left && *own->driver_left);
    if (own) {
        race::ModCarBody right = *own, unset = *own;
        right.driver_left = false, unset.driver_left.reset();
        CHECK(right.key() != own->key() && unset.key() != own->key() && unset.key() != right.key());
    }
    for (const db::ModCarStatus& s : sdb.mod_cars().statuses())
        if (s.label == "gt4r_test_long_26")
            CHECK(std::any_of(s.warnings.begin(), s.warnings.end(), [](const std::string& w) { return w.find("driver_side") != std::string::npos; }));
    // Stretched: from the donor's dimensions to the car's.
    const std::optional<race::ModCarBody> longer = race::mod_car_body(sdb, "gt4r_test_long_26", false, 0, 0);
    CHECK(longer && !longer->glb && longer->fit);
    CHECK(longer && !longer->driver_left);
    if (longer && longer->fit) {
        CHECK(longer->fit->to_length == 5200 && longer->fit->to_wheelbase == 3100 && longer->fit->to_height == 1250);
        CHECK(std::fabs(longer->fit->to_width - longer->fit->from_width) < 1); // (the width the donor's)
        CHECK(longer->fit->from_length > 4000 && longer->fit->from_length < 4800);
    }
    CHECK(!race::mod_car_body(sdb, "gt4r_test_unfit_26", false, 0, 0));
    CHECK(!race::mod_car_body(sdb, "impreza_wrx_sti_00", false, 0, 0));
    // [paints] without a body of its own: warned, the body car's paints kept.
    bool warned = false;
    for (const db::ModCarStatus& s : sdb.mod_cars().statuses())
        if (s.label == "gt4r_test_same_26")
            for (const std::string& w : s.warnings) warned = warned || w.find("[paints]") != std::string::npos;
    CHECK(warned);
}

// A mod switched off while the game runs: its car leaves the menus' database, its dealer's list and the pools it joined, the
// garage keeps its place as a game loaded without the mod keeps it (the same save written), and it is back with its mod.
TEST(mod_car_removed_later) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    const std::string with = write_car("gt4r_test_alfa_26.ini", "[car]\nlabel = gt4r_test_alfa_26\nname = Alfa Test `26\nmaker = Alfa Romeo\nprice = 23456\n"
                                                                "donor = _147_20_twinspark_02\n[opponent]\nraces = am_sunday_0001\n");
    auto list = std::make_shared<std::string>(with);
    std::unique_ptr<menu::Runtime> rt = menus_with(*disc, list);
    auto press = [&](std::initializer_list<menu::Key> keys) {
        for (menu::Key k : keys) rt->key(k), rt->settle();
    };
    menu::GameState& game = rt->game();
    game.card.has_game_data = true, game.username = "Player", game.money = 500000;
    rt->boot();
    rt->start_project(rt->first_project());
    rt->settle();
    if (rt->current_page() && rt->current_page()->name == "MovieRoot") press({menu::Key::Start});
    CHECK(rt->finished() && rt->advance());
    rt->settle();
    CHECK(test::title_item(*rt, "GTmode"));
    press({menu::Key::Accept});
    CHECK(rt->finished() && rt->wanted_project() == "gtmode" && rt->advance());
    rt->settle();
    rt->set_focus(*rt->current_page(), rt->current_page()->child("ScrollWindow")->child("clip")->child("space")->child("DealerItaly"));
    press({menu::Key::Accept});
    const auto carlist = [&] { return rt->vm().lookup("GTmodeProject::NewCarData::alfaromeo_carlist").items(); };
    CHECK(carlist() && !carlist()->empty() && carlist()->back().as_string() == "gt4r_test_alfa_26");
    const size_t listed = carlist() ? carlist()->size() : 0; // (the dealer's cars and the mod's)
    menu::Database& d = menu::natives_of(*rt)->db();
    CHECK(d.car("gt4r_test_alfa_26") != nullptr);
    // The garage: the mod car, driven.
    menu::GarageEntry e;
    e.car = "gt4r_test_alfa_26", e.used = true, e.paint = 1, e.odometer = 1234, e.day = game.today, e.power = 15000, e.weight = 1300;
    game.garage = {e};
    game.riding_car = 0;
    const save::Codes mod_codes = save::database_codes(*d.db);
    const Bytes saved = save::write_game(game, mod_codes);
    const db::RaceEvents events(*d.db, [&](const std::string& path) { return rt->reader()(path); });
    const auto pool_size = [&] {
        const std::optional<db::RaceEvent> s = events.event("am_sunday_0001");
        return s ? events.pool(*s).size() : size_t(0);
    };
    const size_t with_pool = pool_size();

    *list = "";
    menu::refresh_mod_cars(*rt);
    CHECK(d.car("gt4r_test_alfa_26") == nullptr && !d.db->labels("GENERIC_CAR")->id("gt4r_test_alfa_26"));
    CHECK(std::none_of(d.cars.begin(), d.cars.end(), [](const db::CarEntry& c) { return c.label == "gt4r_test_alfa_26"; }));
    CHECK(carlist() && carlist()->size() + 1 == listed && rt->vm().lookup("GTmodeProject::NewCarData::alfaromeo_carnum").i == s32(listed) - 1);
    CHECK(pool_size() + 1 == with_pool);
    CHECK(game.garage.size() == 1 && game.garage[0].missing() && game.riding_car == -1 && game.riding_missing == 0);
    const Bytes without = save::write_game(game, save::database_codes(*d.db));
    CHECK(without == saved); // (as a game loaded without the mod writes it)

    *list = with;
    CHECK(menu::refresh_mod_cars(*rt) == std::vector<std::string>{"gt4r_test_alfa_26"});
    CHECK(carlist() && carlist()->size() == listed && pool_size() == with_pool);
    CHECK(game.garage.size() == 1 && game.garage[0].car == "gt4r_test_alfa_26" && game.garage[0].used && game.riding_car == 0);
    CHECK(save::write_game(game, save::database_codes(*d.db)) == saved);
    bool clean = true;
    for (const std::string& line : rt->log())
        if (line.find("script error") != std::string::npos) clean = false, std::printf("  %s\n", line.c_str());
    CHECK(clean);
}

// The same default is resolved by the menu renderer and race setup, after a fitted wheel.
TEST(mod_car_default_wheel) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    std::string error;
    std::vector<std::string> warnings;
    const std::string text = std::string(kCar) + "\n[model]\nwheel = test_f40_rim\n";
    CHECK(db::parse_mod_car(text, &error, &warnings));
    for (const std::string& w : warnings) CHECK(w.find("wheel") == std::string::npos);
    // A label that is not a wheel label is dropped with a warning: the body car's wheels.
    std::vector<std::string> bad_warnings;
    const std::optional<db::ModCarDef> bad = db::parse_mod_car(std::string(kCar) + "\n[model]\nwheel = ../My-Rim\n", &error, &bad_warnings);
    CHECK(bad && bad->wheel.empty());
    CHECK(std::any_of(bad_warnings.begin(), bad_warnings.end(), [](const std::string& w) { return w.find("[model] wheel") != std::string::npos; }));
    db::SpecDb sdb = open_db(*disc, write_car("wheel_default.ini", text));
    CHECK(sdb.mod_cars().def("gt4r_test_coupe_26"));
    CHECK(race::mod_car_wheel(sdb, "gt4r_test_coupe_26") == "test_f40_rim");
    // A wheel bought in GT Auto / chosen for this entry takes precedence; stock restores the default.
    CHECK(race::mod_car_wheel(sdb, "gt4r_test_coupe_26", "bbs_001w") == "bbs_001w");
    CHECK(race::mod_car_wheel(sdb, "gt4r_test_coupe_26", "") == "test_f40_rim");
    CHECK(race::mod_car_wheel(sdb, "impreza_wrx_sti_00").empty());
    CHECK(race::mod_car_wheel(sdb, "impreza_wrx_sti_00", "bbs_001w") == "bbs_001w");
    db::SpecDb no_default = open_db(*disc, write_car("wheel_plain.ini", kCar));
    CHECK(race::mod_car_wheel(no_default, "gt4r_test_coupe_26").empty());
}

// [model] tire / tire_blur: the tires' pictures (PNG) read for the body, the turning one the still one when left out; a picture
// that cannot be read leaves the body car's tires.
TEST(mod_car_tire_picture) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r_test_mod_cars";
    std::filesystem::create_directories(dir / "models");
    const auto png = [](u32 w, u32 h, u32 rgba) { return gt3r::encode_png(w, h, std::vector<u32>(size_t(w) * h, rgba)); };
    gt3r::write_host_file((dir / "models" / "tire_still.png").string(), png(128, 64, 0xFF00FFFFu));
    gt3r::write_host_file((dir / "models" / "tire_turning.png").string(), png(64, 32, 0xFF0000FFu));
    gt3r::write_host_file((dir / "models" / "tire_huge.png").string(), png(4096, 8, 0xFF000000u));
    using Pictures = std::array<std::shared_ptr<const gt3r::scene::Texture>, 2>;
    const auto body = [&](const std::string& file, const std::string& keys) {
        db::SpecDb sdb = open_db(*disc, write_car(file, std::string(kCar) + "\n[model]\n" + keys));
        CHECK(sdb.mod_cars().def("gt4r_test_coupe_26"));
        const std::optional<race::ModCarBody> b = race::mod_car_body(sdb, "gt4r_test_coupe_26", false, 0, 0);
        return std::pair{b, b ? b->tire_pictures() : Pictures{}}; // (read after the database is gone: the reader keeps them)
    };
    {
        const auto [b, t] = body("tire_both.ini", "tire = models/tire_still.png\ntire_blur = models/tire_turning.png\n");
        CHECK(b && t[0] && t[1] && !b->glb);
        CHECK(t[0] && t[1] && t[0]->width == 128 && t[0]->height == 64 && t[1]->width == 64);
    }
    {
        const auto [b, t] = body("tire_still.ini", "tire = models/tire_still.png\n");
        CHECK(b && t[0] && t[1] == t[0]); // (turning: the still one)
    }
    {
        const auto [b, t] = body("tire_blur_bad.ini", "tire = models/tire_still.png\ntire_blur = models/no_such_tire.png\n");
        CHECK(b && t[0] && t[1] == t[0]); // (a turning picture not read: the still one turns)
    }
    for (const char* keys : {"tire = models/no_such_tire.png\n", "tire = models/tire_huge.png\n", "tire = ../tire_still.png\n", "tire_blur = models/tire_turning.png\n"}) {
        const auto [b, t] = body("tire_bad.ini", keys);
        CHECK(!t[0] && !t[1]); // (the body car's tires)
    }
    // A rescan opens a new database. Both a picture and a failed read last only until then, even at the same path.
    const std::string list = write_car("tire_rescan.ini", std::string(kCar) + "\n[model]\ntire = models/tire_still.png\ntire_blur = models/tire_turning.png\n");
    db::SpecDb first = open_db(*disc, list);
    const Pictures before = race::mod_car_body(first, "gt4r_test_coupe_26", true, 0, 0)->tire_pictures();
    const Pictures again = race::mod_car_body(first, "gt4r_test_coupe_26", false, 0, 0)->tire_pictures();
    CHECK(before[0] && before == again);
    gt3r::write_host_file((dir / "models" / "tire_still.png").string(), png(128, 64, 0xFFABCDEFu));
    std::filesystem::remove(dir / "models" / "tire_turning.png");
    db::SpecDb second = open_db(*disc, list);
    const Pictures edited = race::mod_car_body(second, "gt4r_test_coupe_26", true, 0, 0)->tire_pictures();
    CHECK(edited[0] && edited[0]->rgba.front() == 0xFFABCDEFu && edited[1] == edited[0]);
    CHECK(before[0] && before[0]->rgba.front() == 0xFF00FFFFu);
    gt3r::write_host_file((dir / "models" / "tire_turning.png").string(), png(64, 32, 0xFF123456u));
    db::SpecDb third = open_db(*disc, list);
    const Pictures repaired = race::mod_car_body(third, "gt4r_test_coupe_26", false, 0, 0)->tire_pictures();
    CHECK(repaired[1] && repaired[1] != repaired[0] && repaired[1]->rgba.front() == 0xFF123456u);
    CHECK(db::decode_tire_picture(png(2048, 2048, 0)).width == 2048);

    // Two cars' largest pictures (still and turning, 2048 x 2048) stay decoded: going back to the first decodes nothing.
    for (const char* name : {"a0", "a1", "b0", "b1"}) gt3r::write_host_file((dir / "models" / (std::string(name) + ".png")).string(), png(2048, 2048, 0xFF000000u));
    const db::ModCars& cars = third.mod_cars();
    const auto at = [&](const char* name) { return cars.tire_picture((dir / "models" / (std::string(name) + ".png")).string()); };
    const auto a0 = at("a0"), a1 = at("a1"), b0 = at("b0"), b1 = at("b1");
    const gt3r::scene::Texture *pa0 = a0.get(), *pa1 = a1.get();
    CHECK(pa0 && pa1 && b0 && b1);
    for (const char* name : {"a0", "a1"}) std::filesystem::remove(dir / "models" / (std::string(name) + ".png")); // (a decode now would fail)
    CHECK(at("a0").get() == pa0 && at("a1").get() == pa1);
    // Past the budget the least recently used (b0) leaves it; a picture still held is found again all the same.
    std::filesystem::remove(dir / "models" / "b0.png");
    gt3r::write_host_file((dir / "models" / "c0.png").string(), png(2048, 2048, 0xFF000000u));
    CHECK(at("c0"));
    CHECK(at("b0") == b0 && at("a0").get() == pa0);
    for (const char* name : {"a0", "a1", "b0", "b1", "c0"}) std::filesystem::remove(dir / "models" / (std::string(name) + ".png"));
}

TEST(mod_car_upgrades_and_body_mounts) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    const std::string ini =
        "[car]\n"
        "label = gt4r_test_pr_26\n"
        "name = PR Test `26\n"
        "donor = impreza_wrx_sti_00\n"
        "engine_fits_donor = rx8_03\n"
        "[body]\n"
        "length_mm = 4600\n"
        "width_mm = 1900\n"
        "[model]\n"
        "exhaust = 0.25 0.30 -2.10, -0.25 0.30 -2.10 0.0 0.05 -1.0\n"
        "wing = 0.0 1.12 -2.00 1.55\n"
        "[raw.SUSPENSION.all]\n"
        "0x34 = 85\n"
        "[raw.SUSPENSION.1]\n"
        "0x35 = 111\n";
    std::string error;
    const std::optional<db::ModCarDef> def = db::parse_mod_car(ini, &error);
    CHECK(def);
    if (!def) return;
    const std::string racing =
        "[car]\nlabel = gt4r_test_track_26\nname = Track `26\ndonor = impreza_wrx_sti_00\ncategory = racing\nallow_wing = yes\n"
        "[raw.SUSPENSION.all]\n0x34 = 30\n0x35 = 150\n0x36 = 85\n"
        "[raw.LSD.all]\n0x10 = 5\n0x11 = 60\n0x12 = 17\n";
    const std::string fixed = "[car]\nlabel = gt4r_test_fixed_26\nname = Fixed `26\ndonor = m3_04\ncategory = normal\nallow_wing = no\n";
    db::SpecDb sdb = open_db(*disc, write_car("gt4r_test_pr_26.ini", ini) + write_car("gt4r_test_track_26.ini", racing) +
                                        write_car("gt4r_test_fixed_26.ini", fixed));
    CHECK(sdb.mod_cars().statuses().size() == 3);
    for (const auto& status : sdb.mod_cars().statuses()) CHECK(status.loaded());
    const auto track = db::car_parts(sdb, "gt4r_test_track_26");
    const auto* cars = sdb.table("GENERIC_CAR");
    CHECK(track && cars);
    if (!track || !cars) return;
    const auto track_row = cars->row(track->car_id);
    CHECK(track_row.size() > 0x16 && track_row[0x11] % 100 == 1 && track_row[0x16] == 0); // (allow_wing in any category)
    const auto fixed_car = db::car_parts(sdb, "gt4r_test_fixed_26");
    const auto original = db::car_parts(sdb, "m3_04");
    CHECK(fixed_car && fixed_car->car_row.size() > 0x16 && fixed_car->car_row[0x16] != 0);
    CHECK(original && original->car_row.size() > 0x16 && original->car_row[0x16] == 0);
    const auto shop = sdb.car_file(u64(track->car_id));
    CHECK(shop && shop->size() >= 8);
    if (!shop || shop->size() < 8) return;
    size_t springs = 0, diffs = 0;
    for (size_t at = 8; at + 16 <= shop->size(); at += 16) {
        const u32 table = rd32(*shop, at + 4);
        if (table != u32(db::PartTable::Suspension) && table != u32(db::PartTable::Lsd)) continue;
        auto fitted = *track;
        const auto part = db::part_id(table, rd32(*shop, at));
        if (part == fitted.parts[table - 1]) continue;
        fitted.parts[table - 1] = part;
        sim::Equipment eq;
        CHECK(sim::parts_equipment(sdb, fitted, eq));
        CHECK(eq.b(sim::Equipment::SpringFront) == 85);
        CHECK(eq.b(sim::Equipment::LsdSettings + 1) == 17);
        if (table == u32(db::PartTable::Suspension)) ++springs;
        else ++diffs;
    }
    CHECK(springs && diffs);

    // [raw.SUSPENSION.all] hits every cloned SUSPENSION row; [raw.SUSPENSION.1] hits the first upgrade row only.
    const db::Table* susp = sdb.table("SUSPENSION");
    CHECK(susp != nullptr);
    const std::optional<u32> car_id = sdb.labels("GENERIC_CAR")->id("gt4r_test_pr_26");
    CHECK(car_id.has_value());
    if (!susp || !car_id) return;
    const std::optional<Bytes> fits = sdb.car_file(u64(*car_id));
    CHECK(fits && fits->size() >= 8);
    if (!fits || fits->size() < 8) return;
    u64 n = 0;
    std::memcpy(&n, fits->data(), 8);
    std::vector<u32> susp_rows;
    auto is_asp = [](u32 t) {
        return t == u32(db::PartTable::NaTune) || t == u32(db::PartTable::TurbineKit) || t == u32(db::PartTable::Supercharger) || t == u32(db::PartTable::Intercooler);
    };
    const std::optional<u32> rx8_id = sdb.labels("GENERIC_CAR")->id("rx8_03");
    const std::optional<Bytes> rx8_fits = rx8_id ? sdb.car_file(u64(*rx8_id)) : std::nullopt;
    std::set<u64> rx8_asp, mod_asp, stock_asp;
    if (rx8_fits && rx8_fits->size() >= 8) {
        u64 rn = 0;
        std::memcpy(&rn, rx8_fits->data(), 8);
        for (u64 i = 0; i < rn && 8 + (i + 1) * 16 <= rx8_fits->size(); ++i) {
            u64 code = 0;
            std::memcpy(&code, rx8_fits->data() + 8 + i * 16, 8);
            if (is_asp(u32(code >> 32)) && (*rx8_fits)[8 + i * 16 + 8] != 0) rx8_asp.insert(code);
        }
    }
    for (u64 i = 0; i < n && 8 + (i + 1) * 16 <= fits->size(); ++i) {
        u64 code = 0;
        std::memcpy(&code, fits->data() + 8 + i * 16, 8);
        const u32 t = u32(code >> 32), row = u32(code);
        if (t == u32(db::PartTable::Suspension)) susp_rows.push_back(row);
        if (is_asp(t) && (*fits)[8 + i * 16 + 8] != 0) mod_asp.insert(code);
        else if (is_asp(t)) stock_asp.insert(code);
    }
    CHECK(susp_rows.size() >= 2);
    size_t overrides = 0;
    for (size_t i = 0; i < susp_rows.size(); ++i) {
        const ByteSpan r = susp->row(susp_rows[i]);
        CHECK(r.size() > 0x35 && r[0x34] == 85);
        if (r.size() > 0x35 && r[0x35] == 111) ++overrides;
    }
    CHECK(overrides == 1);
    // Row 0 is stock (cloned first from DEFAULT_PARTS); row 1 is the first shop upgrade.
    const std::optional<db::CarParts> cp = db::car_parts(sdb, "gt4r_test_pr_26");
    CHECK(cp.has_value());
    if (cp) {
        const auto donor = db::car_parts(sdb, "impreza_wrx_sti_00");
        for (const auto t : {db::PartTable::Lsd, db::PartTable::Steer, db::PartTable::BrakeController})
            CHECK(donor && cp->part(t) == donor->part(t));
        const ByteSpan stock_s = db::part_row(sdb, cp->part(db::PartTable::Suspension));
        CHECK(stock_s.size() > 0x35 && stock_s[0x34] == 85 && stock_s[0x35] != 111);
    }
    // engine_fits_donor = rx8_03: the RX-8's upgrades in place of the Impreza's, whose stock turbine stays.
    CHECK(!rx8_asp.empty());
    CHECK(mod_asp == rx8_asp);
    CHECK(cp && stock_asp == std::set<u64>{u64(cp->part(db::PartTable::TurbineKit))});
}

// The wing's flag is the donor's on racing cars too, [raw.<TABLE>.all] writes every table's shop parts, and the stock part in
// the shop's list is the car's own.
TEST(mod_car_wing_flag_and_shop_rows) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    db::SpecDb sdb = open_db(*disc, write_car("gt4r_test_lm_26.ini", "[car]\nlabel = gt4r_test_lm_26\nname = LM `26\ndonor = nsx_r_proto_lm_01\ncategory = racing\n") +
                                        write_car("gt4r_test_shop_26.ini", "[car]\nlabel = gt4r_test_shop_26\nname = Shop `26\ndonor = impreza_wrx_sti_00\n"
                                                                           "[raw.GEAR.all]\n0x16:u16 = 3333\n[raw.LSD]\n0x1A = 20\n"));
    const auto donor = db::car_parts(sdb, "nsx_r_proto_lm_01"), lm = db::car_parts(sdb, "gt4r_test_lm_26"), car = db::car_parts(sdb, "gt4r_test_shop_26");
    CHECK(donor && lm && car);
    if (!donor || !lm || !car) return;
    CHECK(donor->car_row.size() > 0x16 && lm->car_row.size() > 0x16 && donor->car_row[0x16] == 0 && lm->car_row[0x16] == 0);
    const auto fits = sdb.car_file(u64(car->car_id));
    CHECK(fits && fits->size() >= 8);
    if (!fits) return;
    size_t gears = 0, stock = 0;
    for (size_t at = 8; at + 16 <= fits->size(); at += 16) {
        const u32 table = rd32(*fits, at + 4);
        const auto part = db::part_id(table, rd32(*fits, at));
        if (table == u32(db::PartTable::Gear)) {
            const ByteSpan row = db::part_row(sdb, part);
            CHECK(row.size() > 0x17 && (row[0x16] | row[0x17] << 8) == 3333);
            ++gears;
        }
        if ((*fits)[at + 8] == 0 && (table == u32(db::PartTable::Gear) || table == u32(db::PartTable::Lsd))) {
            CHECK(part == car->part(db::PartTable(table)));
            ++stock;
        }
    }
    CHECK(gears > 1 && stock == 2);
}

// Each axle's own rim ([model] wheel_front, wheel_rear) and tire pictures (tire_front, tire_rear, tire_blur_front,
// tire_blur_rear): in place of `wheel`, `tire` and `tire_blur` on that axle, with their fallbacks.
TEST(mod_car_axles) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    std::string error;
    std::vector<std::string> warnings;
    // The keys; a rim label no wheel can have is dropped with a warning.
    const auto d = db::parse_mod_car(std::string(kCar) + "\n[model]\nwheel_front = front_rim\nwheel_rear = ../Rear\ntire_front = f.png\ntire_rear = r.png\n"
                                                         "tire_blur_front = fb.png\ntire_blur_rear = rb.png\n",
                                     &error, &warnings);
    CHECK(d && d->wheel_front == "front_rim" && d->wheel_rear.empty() && d->tire_front == "f.png" && d->tire_rear == "r.png");
    CHECK(d && d->tire_blur_front == "fb.png" && d->tire_blur_rear == "rb.png");
    CHECK(std::any_of(warnings.begin(), warnings.end(), [](const std::string& w) { return w.find("[model] wheel_rear") != std::string::npos; }));
    for (const std::string& w : warnings) CHECK(w.find("[model] unknown key") == std::string::npos);

    // Rims: each axle's own, else `wheel`, else the body car's; a fitted wheel on all four.
    const auto wheels = [&](const std::string& file, const std::string& keys, const std::string& fitted = {}) {
        db::SpecDb sdb = open_db(*disc, write_car(file, std::string(kCar) + "\n[model]\n" + keys));
        CHECK(sdb.mod_cars().def("gt4r_test_coupe_26"));
        return race::mod_car_wheels(sdb, "gt4r_test_coupe_26", fitted);
    };
    race::AxleWheels w = wheels("axle_both.ini", "wheel = all_rim\nwheel_front = front_rim\nwheel_rear = rear_rim\n");
    CHECK(w.front == "front_rim" && w.rear == "rear_rim" && w.own_rear());
    w = wheels("axle_rear.ini", "wheel = all_rim\nwheel_rear = rear_rim\n");
    CHECK(w.front == "all_rim" && w.rear == "rear_rim" && w.own_rear());
    w = wheels("axle_front.ini", "wheel_front = front_rim\n");
    CHECK(w.front == "front_rim" && w.rear.empty() && w.own_rear()); // (the rear: the body car's)
    w = wheels("axle_one.ini", "wheel = all_rim\n");
    CHECK(w.front == "all_rim" && w.rear == "all_rim" && !w.own_rear());
    w = wheels("axle_fitted.ini", "wheel_front = front_rim\nwheel_rear = rear_rim\n", "bbs_001w");
    CHECK(w.front == "bbs_001w" && w.rear == "bbs_001w" && !w.own_rear());
    {
        db::SpecDb sdb = open_db(*disc, write_car("axle_default.ini", std::string(kCar) + "\n[model]\nwheel = all_rim\nwheel_front = front_rim\n"));
        CHECK(race::mod_car_wheel(sdb, "gt4r_test_coupe_26") == "front_rim"); // (the front's)
        CHECK(race::mod_car_wheels(sdb, "impreza_wrx_sti_00").front.empty() && !race::mod_car_wheels(sdb, "impreza_wrx_sti_00").own_rear());
    }

    // Tire pictures.
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r_test_mod_cars";
    std::filesystem::create_directories(dir / "models");
    const auto png = [](u32 w, u32 h, u32 rgba) { return gt3r::encode_png(w, h, std::vector<u32>(size_t(w) * h, rgba)); };
    const std::pair<const char*, u32> pictures[] = {{"all", 0xFF000001u}, {"all_turn", 0xFF000002u}, {"front", 0xFF000003u},
                                                    {"rear", 0xFF000004u}, {"front_turn", 0xFF000005u}, {"rear_turn", 0xFF000006u}};
    for (const auto& [name, rgba] : pictures) gt3r::write_host_file((dir / "models" / (std::string(name) + ".png")).string(), png(16, 8, rgba));
    using Pictures = std::array<std::shared_ptr<const gt3r::scene::Texture>, 2>;
    const auto colors = [](const Pictures& p) {
        return std::pair{p[0] ? p[0]->rgba.front() : 0u, p[1] ? p[1]->rgba.front() : 0u};
    };
    const auto axles = [&](const std::string& file, const std::string& keys) {
        db::SpecDb sdb = open_db(*disc, write_car(file, std::string(kCar) + "\n[model]\n" + keys));
        const std::optional<race::ModCarBody> b = race::mod_car_body(sdb, "gt4r_test_coupe_26", false, 0, 0);
        return std::pair{b ? colors(b->tire_pictures(0)) : std::pair{0u, 0u}, b ? colors(b->tire_pictures(1)) : std::pair{0u, 0u}};
    };
    using C = std::pair<u32, u32>;
    // Every key: each axle its own, still and turning.
    auto [f, r] = axles("tires_all.ini", "tire = models/all.png\ntire_blur = models/all_turn.png\ntire_front = models/front.png\ntire_rear = models/rear.png\n"
                                         "tire_blur_front = models/front_turn.png\ntire_blur_rear = models/rear_turn.png\n");
    CHECK(f == C(0xFF000003u, 0xFF000005u) && r == C(0xFF000004u, 0xFF000006u));
    // One axle's own: the other wears `tire` (and tire_blur); the own one without a turning picture turns its still one.
    std::tie(f, r) = axles("tires_rear.ini", "tire = models/all.png\ntire_blur = models/all_turn.png\ntire_rear = models/rear.png\n");
    CHECK(f == C(0xFF000001u, 0xFF000002u) && r == C(0xFF000004u, 0xFF000004u));
    // An axle wearing `tire` takes its own turning picture over tire_blur.
    std::tie(f, r) = axles("tires_turn.ini", "tire = models/all.png\ntire_blur = models/all_turn.png\ntire_blur_front = models/front_turn.png\n");
    CHECK(f == C(0xFF000001u, 0xFF000005u) && r == C(0xFF000001u, 0xFF000002u));
    // Without `tire`: an axle without its own keeps the body car's tires.
    std::tie(f, r) = axles("tires_front_only.ini", "tire_front = models/front.png\ntire_blur_rear = models/rear_turn.png\n");
    CHECK(f == C(0xFF000003u, 0xFF000003u) && r == C(0u, 0u));
    // An axle's own picture that fails: `tire`'s on that axle, with tire_blur; with no `tire`, the body car's.
    std::tie(f, r) = axles("tires_bad.ini", "tire = models/all.png\ntire_blur = models/all_turn.png\ntire_front = models/missing.png\n");
    CHECK(f == C(0xFF000001u, 0xFF000002u) && r == C(0xFF000001u, 0xFF000002u));
    std::tie(f, r) = axles("tires_bad_alone.ini", "tire_rear = models/missing.png\n");
    CHECK(f == C(0u, 0u) && r == C(0u, 0u));
    // A turning picture that fails: the axle's still one turns.
    std::tie(f, r) = axles("tires_bad_turn.ini", "tire_front = models/front.png\ntire_blur_front = models/missing.png\n");
    CHECK(f == C(0xFF000003u, 0xFF000003u));
    // Each axle's keys tell two bodies apart.
    {
        db::SpecDb a = open_db(*disc, write_car("tires_key_a.ini", std::string(kCar) + "\n[model]\ntire = models/all.png\n"));
        const auto ka = race::mod_car_body(a, "gt4r_test_coupe_26", false, 0, 0);
        db::SpecDb b = open_db(*disc, write_car("tires_key_b.ini", std::string(kCar) + "\n[model]\ntire = models/all.png\ntire_rear = models/rear.png\n"));
        const auto kb = race::mod_car_body(b, "gt4r_test_coupe_26", false, 0, 0);
        CHECK(ka && kb && ka->key() != kb->key());
    }
    for (const auto& [name, rgba] : pictures) std::filesystem::remove(dir / "models" / (std::string(name) + ".png"));
}
