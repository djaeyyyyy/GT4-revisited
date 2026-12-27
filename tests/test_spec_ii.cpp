// Gran Turismo 4 Spec II: the calls its program module adds to the scripts (docs/formats/spec_ii.md).

#include "menu_run_flow.h"

#include "gt4r/audio/car_sound.h"
#include "gt4r/audio/race_tables.h"
#include "gt4r/audio/render.h"
#include "gt4r/formats/db/car_parts.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/menu/game_opponents.h"
#include "gt4r/menu/game_progress.h"
#include "gt4r/menu/stand_ins.h"
#include "gt4r/race/drive_camera.h"
#include "gt4r/race/spec_ii_switches.h"
#include "gt4r/sim/ai/entrant.h"
#include "gt4r/sim/ai/grid.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/equipment.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/rules_feel.h"
#include "gt4r/sim/session.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <map>
#include <functional>
#include <set>
#include <tuple>

using script::Value;

TEST(disc_spec_ii_module_calls) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    CHECK(f.boot_to_title());
    script::Vm& vm = f.rt->vm();
    const Value game = vm.lookup("main::game");
    const auto call = [&](const char* name, std::vector<Value> args = {}) { return vm.call(vm.attribute(game, name), std::span<const Value>(args.data(), args.size())); };
    const menu::SpecIISwitches& s = f.rt->game().spec_ii;
    // A view's call is on with an argument, off without.
    call("toggleInteriorCam", {Value::integer(1)}), call("toggleBonnetCam"), call("toggleGT3Cam", {Value::integer(1)});
    CHECK(s.interior_view && !s.bonnet_view && s.loose_chase && !s.raised_view);
    call("toggleGaugeMode", {Value::integer(1)}), call("toggleGaugeMode", {Value::integer(7)});
    CHECK(s.gauges == menu::SpecIISwitches::Gauges::Digital);
    call("setTransmissionVolume", {Value::integer(0)}), call("setTransmissionVolume", {Value::integer(9)});
    CHECK(s.transmission_volume == 0);
    call("overrideLaps", {Value::integer(5)});
    CHECK(call("overrideLaps").i == 5 && s.laps == 5);
    call("toggleMultiCategoryAI", {Value::integer(1)});
    CHECK(s.any_category);
    // The boot's scripts read the module's data: a week without a sale has none.
    CHECK(f.clean());
}

// DebugMenuRoot.setNewCar passes the riding car itself. The disc's makeNew reports its condition without changing it.
TEST(disc_spec_ii_debug_car_condition) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car());
    menu::GameState& g = f.rt->game();
    const bool riding = g.riding_car >= 0 && size_t(g.riding_car) < g.garage.size() && g.garage[size_t(g.riding_car)].record;
    CHECK(riding);
    if (!riding) return;
    auto& car = *g.garage[size_t(g.riding_car)].record;
    car.set_odometer(250125);
    car.set_condition(1, 752.5f);
    const auto before = car.bytes;
    script::Vm& vm = f.rt->vm();
    const Value current = vm.attribute(vm.attribute(vm.lookup("game"), "garage"), "riding_car");
    vm.call(vm.attribute(current, "makeNew"), {});
    CHECK(car.bytes == before);
    const auto& log = f.rt->log();
    CHECK(std::any_of(log.begin(), log.end(), [](const std::string& s) { return s == "Odometer test: 250125"; }));
    CHECK(std::any_of(log.begin(), log.end(), [](const std::string& s) { return s == "Engine life test: " + std::to_string(752.5f); }));
    CHECK(f.clean());
}

// The view button's round: the bumper view and the chase view always, then those the switches have on, in the program's order.
TEST(spec_ii_views) {
    race::SpecIISwitches s;
    s.bonnet_view = s.roof_view = s.interior_view = s.raised_view = false;
    CHECK(s.views() == std::vector<int>({0, 1}));
    s.interior_view = s.raised_view = true;
    CHECK(s.views() == std::vector<int>({0, 1, 18, 20}));
    s.bonnet_view = s.roof_view = true;
    CHECK(s.views() == std::vector<int>({0, 1, 6, 7, 18, 20}));
}

TEST(spec_ii_gauges_and_laps) {
    race::SpecIISwitches s;
    using Gauges = race::SpecIISwitches::Gauges;
    CHECK(s.dials(0) && !s.dials(1) && !s.dials(6) && !s.dials(7) && !s.dials(18) && !s.dials(20));
    s.gauges = Gauges::Analog;
    CHECK(s.dials(1) && s.dials(20));
    s.gauges = Gauges::Digital;
    CHECK(!s.dials(0) && !s.dials(6));
    CHECK(s.race_laps(3) == 3);
    s.laps = 12;
    CHECK(s.race_laps(3) == 12);
}

// Looking back from the car's places 6 and up leaves the car out; from its first view and the chase views nothing changes.
TEST(spec_ii_look_back) {
    race::CarState s;
    s.forward = {0, 0, -1}, s.up = {0, 1, 0}, s.right = {1, 0, 0};
    std::vector<race::CameraMount> mounts(25);
    for (int k : {0, 1, 6, 7, 18}) mounts[size_t(k)] = {{0, 1.2f, 0.2f}, 0, 0, 0, 2.05f, k == 0 ? 5u : 0xFu};
    gt3r::render::Mat4 body = gt3r::render::Mat4::identity();
    race::DriveCamera retail, spec;
    spec.set_spec_ii(true), retail.reset(s), spec.reset(s);
    const gt3r::render::Vec3 far{0, 1.2f, -500};
    for (int view : {0, 1, 6, 7, 18, 20}) {
        const race::ViewPose ahead = spec.pose(s, body, mounts, view, false), back = spec.pose(s, body, mounts, view, true);
        CHECK(ahead.view.transform_point(far).z < -400 && back.view.transform_point(far).z > 400);
        CHECK(ahead.body_hidden == (view == 0));
        CHECK(back.body_hidden == (view == 0 || view == 6 || view == 7 || view == 18));
        CHECK(!retail.pose(s, body, mounts, view, true).body_hidden || view == 0);
    }
}

// The chase view takes the simulation's own followed heading where it gives one.
TEST(drive_camera_given_follower) {
    race::CarState s;
    s.forward = {0, 0, -1}, s.up = {0, 1, 0}, s.right = {1, 0, 0};
    std::vector<race::CameraMount> mounts(7);
    mounts[1] = {{0, 1.7f, 6.0f}, 8, 0, 0, 2.699f, 2};
    const gt3r::render::Mat4 body = gt3r::render::Mat4::identity();
    race::DriveCamera cam;
    cam.reset(s);
    s.follow_given = true, s.follow_heading = 0.5f, s.follow_pitch = 0;
    cam.step(s, 1.0f / 60);
    const gt3r::render::Vec3 eye = cam.pose(s, body, mounts, race::DriveCamera::kChase, false).eye;
    const float followed = race::car_heading(s) - 0.5f;
    CHECK(std::fabs(eye.x + 6 * std::sin(followed)) < 1e-3f && std::fabs(eye.z + 6 * std::cos(followed)) < 1e-3f && std::fabs(eye.y - 1.7f) < 1e-3f);
}

namespace {
// Synthetic input for the scanner. Vary the source registers for every level and use made-up
// destinations. The real module is read only in the disc test below.
Bytes transmission_fields(std::initializer_list<u16> columns) {
    Bytes bytes;
    const auto field = [&](u32 op, u32 source, u32 target, u16 immediate) {
        const u32 value = (op << 26) | (source << 21) | (target << 16) | immediate;
        for (int i = 0; i < 4; ++i) bytes.push_back(u8(value >> (8 * i)));
    };
    constexpr u32 lui = 15, ori = 13, call = 3;
    field(lui, 0, 7, 0x2405); // no matching low half
    u32 reg = 8;
    for (u16 column : columns) {
        field(lui, 0, reg, 0x2405);
        field(ori, reg, 5, column);
        field(lui, 0, reg + 1, 0x1111);
        field(ori, reg + 1, 4, 0x2220);
        field(call, 0, 0, 17);
        field(0, 0, 0, 0);
        reg += 2;
    }
    return bytes;
}
} // namespace

// The transmission sound's level: the whine's gains from another column of the table, which lies in one run of numbers; the
// columns are the numbers the program's module writes for each level, read from its code.
TEST(spec_ii_transmission_volume) {
    const Bytes program = transmission_fields({200, 7, 13, 26});
    audio::RaceSoundTables base = audio::RaceSoundTables::from_program(program);
    CHECK(base.found_transmission && base.transmission_columns == (std::array<int, 4>{200, 7, 13, 26}));
    for (int v = 0; v < audio::RaceSoundTables::kViews; ++v)
        for (int c = 0; c < audio::RaceSoundTables::kChannels; ++c) base.gain[size_t(v)][size_t(c)] = float(100 * v + c);
    const auto whine = [&](const audio::RaceSoundTables& from, int level, int view) {
        audio::RaceSoundTables t = from;
        t.set_transmission_volume(level);
        CHECK(t.gain[size_t(view)][0] == from.gain[size_t(view)][0] && t.gain[size_t(view)][5] == from.gain[size_t(view)][5]);
        return t.gain[size_t(view)][size_t(audio::SoundChannel::GearWhine)];
    };
    for (int v = 0; v < audio::RaceSoundTables::kViews; ++v) {
        CHECK(whine(base, 0, v) == 0 && whine(base, 1, v) == float(100 * v + 7) && whine(base, 2, v) == float(100 * v + 13));
        CHECK(whine(base, 3, v) == (v + 1 < audio::RaceSoundTables::kViews ? float(100 * (v + 1) + 2) : 0.0f));
    }
    // Spec II 1.10 writes its initial gain before the four choices. Read the choices in order.
    const auto with_default = audio::RaceSoundTables::from_program(transmission_fields({13, 200, 7, 13, 26}));
    CHECK(with_default.found_transmission && with_default.transmission_columns == base.transmission_columns);
    // Three writes or none leave the gains unchanged.
    for (const Bytes& other : {transmission_fields({200, 7, 13}), Bytes(64, 0)}) {
        audio::RaceSoundTables t = audio::RaceSoundTables::from_program(other);
        CHECK(!t.found_transmission);
        t.gain = base.gain;
        for (int level = 0; level < 4; ++level) CHECK(whine(t, level, 1) == base.gain[1][size_t(audio::SoundChannel::GearWhine)]);
    }
}

// Spec II's program holds its module's four numbers, read from its code: the first past the gains' table (no whine), the others
// within it. The online public test's and the retail programs have none.
TEST(disc_spec_ii_transmission_columns) {
    if (test::discs().empty()) SKIP("no disc");
    for (const auto& disc : test::discs()) {
        const audio::RaceSoundTables t = audio::RaceSoundTables::from_core(disc->read_program());
        const bool spec_ii = disc->info().mod == DiscMod::SpecII;
        std::printf("  %s: %s", disc->info().description.c_str(), t.found_transmission ? "columns" : "no module numbers");
        for (const int c : t.transmission_columns) if (t.found_transmission) std::printf(" %d", c);
        std::printf("\n");
        CHECK(t.found_transmission == spec_ii);
        if (!spec_ii) continue;
        if (disc->info().verified) CHECK(t.transmission_columns == (std::array<int, 4>{255, 19, 11, 25})); // Spec II 1.10
        constexpr int table = audio::RaceSoundTables::kViews * audio::RaceSoundTables::kChannels;
        CHECK(t.transmission_columns[0] >= table);
        for (int level = 1; level < 4; ++level) CHECK(t.transmission_columns[size_t(level)] > 0 && t.transmission_columns[size_t(level)] < table);
    }
}

// The engine sound's levels with the module's changes: an engine off the throttle stays heard, a hybrid's under its idle too.
TEST(spec_ii_engine_sound_levels) {
    using sim::rules::F;
    sim::rules::FeelTables t;
    t.online_test = true;
    t.cue[25] = t.cue[26] = t.cue[27] = t.cue[28] = F(1.0f);
    const auto levels = [&](bool spec_ii, float load, u8 kind, float omega) {
        gt3r::sim::exact::Car c;
        c.turbo_load = F(load), c.torque_friction = F(30.0f), c.torque_wot = F(70.0f), c.clutch = 1, c.omega = F(omega), c.p.e.idle = 1000;
        c.x4e4 = 0, c.x4e5 = 100;
        t.spec_ii = spec_ii;
        sim::rules::engine_sound(c, t, kind, 3);
        return std::pair<int, int>(c.x4e4, c.x4e5);
    };
    CHECK(levels(true, 0.8f, 0, 300) == levels(false, 0.8f, 0, 300));
    const auto off = levels(false, 0.0f, 0, 300), off_spec = levels(true, 0.0f, 0, 300), half = levels(false, 0.5f, 0, 300);
    CHECK(off_spec.first == half.first && off_spec.first != off.first);
    CHECK(off_spec.second == half.second - 50); // (the mean with the last step's level, which is forgotten)
    CHECK(levels(false, 0.5f, 3, 10) == (std::pair<int, int>(0, 0)) && levels(true, 0.5f, 3, 10).first > 0);

    // A player's car standing and the computer's coasting, as the running original holds them (a tenth of the levels' scale).
    t.spec_ii = true, t.cue[25] = t.cue[26] = F(0.1f);
    const auto held = [&](bool computer, float share, float roll, u8 clutch) {
        gt3r::sim::exact::Car c;
        c.control = decltype(c.control)(computer ? 2 : 0), c.roll = F(roll), c.clutch = clutch;
        c.turbo_load = F(0.0f), c.torque_friction = F(share), c.torque_wot = F(1.0f - share), c.omega = F(300.0f), c.p.e.idle = 1000;
        c.x4e4 = c.x4e5 = 0;
        for (int i = 0; i < 12; ++i) sim::rules::engine_sound(c, t, 0, 3);
        return std::pair<int, int>(c.x4e4, c.x4e5);
    };
    CHECK(held(false, 0.0348f, -0.1038f, 0).second == 6);
    CHECK(held(true, 0.1555f, -0.0558f, 1).second == 2);
    CHECK(held(true, 0.1555f, -0.0558f, 1).first < held(true, 0.1555f, 0.5f, 1).first);
}

// Every category together: the list's cars of any category are drawn from.
TEST(opponents_any_category) {
    using namespace menu::opponents;
    PickInput in;
    in.player_label = "c0", in.player_category = 0, in.player_score = F(10.0f), in.range = F(100.0f);
    for (int i = 0; i < 12; ++i) in.list.push_back("c" + std::to_string(i));
    in.category = [](const std::string& label, int& c) { return c = std::atoi(label.c_str() + 1) < 6 ? 0 : 1, true; };
    in.score = [](const std::string& label) { return F(float(std::atoi(label.c_str() + 1))); };
    in.paints = [](const std::string&) { return 1; };
    bool other = false, other_any = false;
    for (int k = 0; k < 30; ++k) {
        ProgramRandom random{u32(k + 1)};
        for (const Pick& p : pick(in, random)) other = other || std::atoi(p.car.c_str() + 1) >= 6;
        in.any_category = true;
        for (const Pick& p : pick(in, random)) other_any = other_any || std::atoi(p.car.c_str() + 1) >= 6;
        in.any_category = false;
    }
    CHECK(!other && other_any);
}

// On the disc: each car has its exhaust in the module's folders, the view's follower and the in-car view as the module has them.
TEST(disc_spec_ii_race_data) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    const auto on_disc = [&](const std::string& path) { return disc->volume().find(path) != nullptr; };
    db::SpecDb db = sim::ai::open_specdb(*disc);
    int cars = 0, engines = 0, exhausts = 0;
    for (const db::CarEntry& car : db.cars()) {
        const audio::CarSoundFiles f = audio::car_sound_files(db, car.label);
        if (f.engine.empty()) continue;
        ++cars, engines += on_disc(f.engine);
        const std::string own = audio::CarSoundFiles::shared_exhaust(f.id, f.variant_index());
        exhausts += on_disc(own);
        if (!on_disc(f.engine) || !on_disc(own)) std::printf("  %s: %s, %s\n", car.label.c_str(), f.engine.c_str(), own.c_str());
    }
    std::printf("  %d cars, %d engine banks, %d exhaust banks\n", cars, engines, exhausts);
    CHECK(cars > 700 && engines == cars && exhausts == cars);
    const sim::Program program = sim::Program::load(*disc);
    CHECK(program.spec_ii() && !program.without_module().spec_ii());
    sim::rules::FeelTables t = sim::rules::feel_tables(program), stock = sim::rules::feel_tables(program.without_module());
    CHECK(t.sway_pitch_on == 0 && t.jolt_bytes[0] == 0 && stock.sway_pitch_on != 0 && stock.jolt_bytes[0] != 0);
    const float tight = t.view_gain[0].host();
    sim::rules::set_loose_chase(t, true);
    CHECK(t.view_gain[0].host() < tight && t.view_gain[1].host() < t.view_gain[0].host());
    const float kept = stock.view_gain[0].host();
    sim::rules::set_loose_chase(stock, true);
    CHECK(stock.view_gain[0].host() == kept); // (nothing on a program without the module)
}

namespace {

// The pages open now, added to `seen`, after each key.
struct PageWalk {
    Flow& f;
    std::set<std::string> seen;
    void look() {
        for (const auto& p : f.rt->open_pages()) seen.insert(p->name);
    }
    void press(std::initializer_list<menu::Key> keys) {
        for (menu::Key k : keys) f.press({k}), look();
    }
    // Back on the map; from a project the pages went on to as well.
    bool map() {
        if (f.rt->finished()) f.rt->game().next_menu_project.clear(), f.rt->start_project("gtmode"), f.rt->settle();
        for (int i = 0; i < 400 && !(f.page() == "TopRoot" && f.rt->open_pages().size() == 1); ++i)
            press({f.page() == "PresentRoot" || f.page() == "GetCourseDialog" ? menu::Key::Accept : menu::Key::Cancel});
        return f.page() == "TopRoot" && f.rt->open_pages().size() == 1;
    }
    void place(const std::string& name) {
        const bool there = map();
        if (!there) std::printf("  before %s: on %s, %zu pages, finished %d\n", name.c_str(), f.page().c_str(), f.rt->open_pages().size(), int(f.rt->finished()));
        CHECK(there);
        if (!there) return;
        f.map_focus(name);
        press({menu::Key::Accept});
        for (int i = 0; i < 4 && f.page() == "ConfirmDialog"; ++i) press({menu::Key::Accept});
    }
    // The page's widget `name` chosen.
    void choose(const std::string& name) {
        const bool there = f.focus_on(name);
        if (!there) std::printf("  no %s on %s\n", name.c_str(), f.page().c_str());
        CHECK(there);
        press({menu::Key::Accept});
    }
};

} // namespace

// Every page of Spec II's Gran Turismo mode a player can reach opens without a script error, on the program's own classes only.
TEST(disc_spec_ii_gt_mode_pages) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    using menu::Key;
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car(5000000));
    if (f.page() != "TopRoot") return;
    for (u32& unit : f.rt->game().race_units) unit = 2; // every license test, event's race and mission won (its presents follow)
    CHECK(menu::completion_permille(*f.rt) >= 200); // (the endurance hall's door, and R1 past an event's regulations)
    PageWalk w{f, {}};
    // The map's keys.
    w.press({Key::Start});
    CHECK(f.page() == "SpecIISettingRoot");
    CHECK(w.map());
    w.press({Key::Select});
    CHECK(f.page() == "QuickMenuPopup");
    w.choose("EventHall");
    CHECK(f.page() == "EventHallPopup");
    CHECK(w.map());
    // Home's.
    w.place("Home"), w.choose("Garage");
    CHECK(f.page() == "GarageRoot");
    w.choose("Line0"), w.choose("Description");
    w.place("Home"), w.choose("Diary"), w.press({Key::Left, Key::L1, Key::R1});
    w.place("Home"), f.rt->set_focus(*f.rt->current_page(), f.rt->current_page()->child("Buttons")->child("Status")), w.press({Key::Accept});
    CHECK(f.page() == "StatusRoot");
    // The dealers': a new car's page with its description and its question, the tune shop.
    w.place("DealerItaly"), w.choose("alfaromeo"), w.choose("New");
    CHECK(f.page() == "BuyCarRoot");
    w.press({Key::Right, Key::Accept, Key::Accept}), w.choose("Description"), w.press({Key::Cancel}), w.choose("Buy");
    w.place("DealerItaly"), w.choose("alfaromeo"), w.choose("Tuner"), w.press({Key::Accept, Key::Accept});
    w.place("DealerItaly"), w.choose("alfaromeo"), w.choose("Event");
    for (const char* nation : {"DealerJapan", "DealerKorea", "DealerUSA", "DealerGerman", "DealerSweden", "DealerUK", "DealerFrance", "DealerAustralia", "DealerSpain", "DealerNetherlands",
                               "DealerBelgium", "TunerCar"})
        w.place(nation), w.press({Key::Accept, Key::Accept});
    for (const char* lot : {"UsedCarUSA", "UsedCarAsia", "UsedCarEU"}) w.place(lot), w.press({Key::Down, Key::Accept});
    // GT Auto's.
    for (const char* item : {"Wash", "Oil", "Paint", "Wheel", "Wing"}) {
        w.place("GTAuto"), w.choose(item);
        if (f.page() == "WheelPopup") w.press({Key::Accept, Key::Accept});
        w.press({Key::Right, Key::Accept, Key::Cancel});
    }
    // The halls': an event's regulations, its course page with the opponents and the length multiplier.
    for (const char* hall : {"BeginnerHall", "ProfessionalHall", "ExtremeHall", "Endurance", "RaceAmerican", "RaceEuropean", "RaceJapanese", "Rally"}) {
        w.place(hall);
        if (f.page() != "EventHallRoot") std::printf("  %s: on %s\n", hall, f.page().c_str());
        CHECK(f.page() == "EventHallRoot");
        w.press({Key::Accept});
        if (f.page() != "EventInfoDialog") std::printf("  %s: then on %s\n", hall, f.page().c_str());
        CHECK(f.page() == "EventInfoDialog");
        w.press({Key::R1});
        if (f.page() != "EventCourseRoot") continue;
        w.press({Key::Start, Key::Accept, Key::R1, Key::Cancel}), w.choose("TypicalOpponents");
    }
    // The courses', the Event Synthesizer's, the missions', the licenses' and the photo travel's.
    for (const char* course : {"RealCircuit", "RoadTrack", "CityCourse", "DirtAndSnow", "DrivingPark", "PowerAndSpeed", "EventGen"}) {
        w.place(course), w.press({Key::Accept, Key::Right, Key::Accept, Key::Down});
        CHECK(f.clean());
    }
    w.place("Mission"), w.press({Key::Down, Key::Right});
    w.place("License"), w.press({Key::Accept, Key::Right});
    w.place("PhotoTravel"), w.press({Key::Down});
    CHECK(w.map());
    CHECK(f.clean());
    for (const auto& [what, n] : f.rt->vm().stub_uses) {
        const bool known = menu::known_stand_in(what) != nullptr;
        if (!known) std::printf("  stand-in %s, %u times\n", what.c_str(), n);
        CHECK(known);
    }
    for (const char* page : {"TopRoot", "CourseEntryRoot", "HomeRoot", "LogRoot", "NationRoot", "DealerRoot", "UsedCarRoot", "BuyCarRoot", "BuyCarDialog", "TuningRoot", "TuningApplyRoot", "TuningDialog",
                             "LicenseRoot", "LicenseDetailRoot", "MissionRoot", "EventHallRoot", "EventInfoDialog", "EventCourseRoot", "GTAutoRoot", "WheelPopup", "WheelMakerRoot", "WheelShopRoot",
                             "CarWashRoot", "OilChangeRoot", "WingShopRoot", "GarageRoot", "PhotoTravelRoot", "CarViewRoot", "StatusRoot", "SettingPopup", "QuickMenuPopup", "EventHallPopup",
                             "SpecIISettingRoot", "TypicalOpponentsPopup", "DescriptionPopup", "CarPaintRoot"}) {
        if (!w.seen.count(page)) std::printf("  %s was not opened\n", page);
        CHECK(w.seen.count(page));
    }
}

// The help line at the bottom: a popup's own text goes with it, the place's under it is back; a popup's button that gives an
// empty text leaves the line empty.
TEST(disc_spec_ii_help_line_after_a_popup) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car(5000000));
    if (f.page() != "TopRoot") return;
    const std::shared_ptr<menu::LiveWidget> map = f.rt->open_pages().back(), tip = map->child("Common")->child("ToolTip")->child("tip");
    f.press({menu::Key::Start, menu::Key::Down});
    f.frames(30);
    CHECK(f.page() == "SpecIISettingRoot" && tip->data.number("told") != 0 && !tip->data.text("value").empty());
    f.press({menu::Key::Cancel});
    f.frames(60);
    CHECK(f.page() == "TopRoot" && tip->data.number("told") == 0 && tip->data.text("value").empty()); // (the drawn text: the place's own tip)
    // The Status page names a text for the line; Home's under it has its own again.
    f.map_focus("Home"), f.press({menu::Key::Accept});
    f.rt->set_focus(*f.rt->current_page(), f.rt->current_page()->child("Buttons")->child("Status")), f.press({menu::Key::Accept});
    CHECK(f.page() == "StatusRoot" && !tip->data.text("key").empty());
    f.press({menu::Key::Cancel});
    f.frames(60);
    CHECK(f.page() == "HomeRoot" && tip->data.number("told") == 0 && tip->data.text("key").empty());
}

// A dealer without classics shows that counter's word gray, the others' white.
TEST(disc_spec_ii_dealer_closed_counter_is_gray) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car(5000000));
    if (f.page() != "TopRoot") return;
    f.map_focus("DealerKorea"), f.press({menu::Key::Accept});
    CHECK(f.page() == "NationRoot" && f.focus_on("hyundai"));
    f.press({menu::Key::Accept});
    CHECK(f.page() == "DealerRoot");
    if (f.page() != "DealerRoot") return;
    const auto color = [&](const char* counter) {
        const std::optional<menu::Rgba> c = f.rt->current_page()->child(counter)->child("label")->data.color("text_color");
        return c ? int(c->r) : -1;
    };
    CHECK(color("New") == 255 && color("Event") == 255);
    CHECK(color("Legend") == 102 && f.rt->current_page()->child("Legend")->insensitive());
}

// Every week's used cars on all three lots: the week's list (usedcar/US_used<week>, the weeks counted from the day Gran Turismo
// mode starts, round in 100) is the one read, its script runs without an error, and every row the lot shows has a car's name and a
// price. (Sixteen of the hundred lists differ from the beta's; the rows of one day are the original's in
// disc_gt_mode_used_cars_by_day.)
TEST(disc_spec_ii_used_cars_every_week) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    auto read = std::make_shared<std::vector<std::string>>();
    Disc& d = *disc;
    Flow f(d, "US", {}, true, {}, {}, [&d, read](const std::string& path) -> std::optional<Bytes> {
        if (path.find("usedcar/") != std::string::npos) read->push_back(path);
        const gt3r::Volume::Entry* e = d.volume().find(path);
        if (!e) return std::nullopt;
        return d.volume().read(*e);
    });
    CHECK(f.gt_mode_with_a_car());
    if (f.page() != "TopRoot") return;
    // The focused row's texts by their widgets' names.
    const auto row = [&f] {
        std::map<std::string, std::string> out;
        std::function<void(const menu::LiveWidget&)> walk = [&](const menu::LiveWidget& w) {
            if (w.is("TextFace") && !w.data.text("text").empty()) out[w.name] = w.data.text("text");
            for (const auto& c : w.children) walk(*c);
        };
        if (f.rt->focused()) walk(*f.rt->focused());
        return out;
    };
    const u32 start = f.rt->game().today;
    int wrong = 0, rows = 0;
    for (int week = 0; week < 100; ++week) {
        char want[32];
        std::snprintf(want, sizeof want, "usedcar/US_used%04d.adc", week);
        for (const char* lot : {"UsedCarUSA", "UsedCarAsia", "UsedCarEU"}) {
            f.rt->game().today = start + u32(week * 7);
            for (int k = 0; k < 4 && f.page() != "TopRoot"; ++k) f.press({menu::Key::Accept}); // (a new course's notice)
            if (f.page() != "TopRoot") {
                ++wrong, std::printf("  week %d %s: on %s\n", week, lot, f.page().c_str());
                break;
            }
            read->clear();
            f.map_focus(lot);
            f.press({menu::Key::Accept});
            if (f.page() == "ConfirmDialog") f.press({menu::Key::Accept}); // "Used car line-up has been updated"
            const bool read_week = std::any_of(read->begin(), read->end(), [&](const std::string& p) { return p == want; });
            bool ok = f.page() == "UsedCarRoot" && read_week;
            // Down through the list to its end: each row a name and a price of at least one credit.
            for (int k = 0; k < 8; ++k) f.press({menu::Key::Up});
            std::set<std::string> names;
            int here = 0;
            for (int k = 0; ok && k < 300; ++k) {
                const std::map<std::string, std::string> r = row();
                const auto name = r.find("Name"), price = r.find("Price");
                const bool digit = price != r.end() && std::any_of(price->second.begin(), price->second.end(), [](char c) { return c >= '1' && c <= '9'; });
                if (name == r.end() || !digit) {
                    ok = false;
                    std::printf("  week %d %s row %d:", week, lot, here);
                    for (const auto& [n, t] : r) std::printf(" %s=%s", n.c_str(), t.c_str());
                    std::printf("\n");
                    break;
                }
                if (!names.insert(name->second + "|" + price->second + "|" + (r.count("Spec3") ? r.at("Spec3") : "")).second) break; // the last row again
                ++here;
                f.press({menu::Key::Down});
            }
            if (!ok || here == 0) {
                ++wrong;
                std::printf("  week %d %s: page %s, %s read, %d rows\n", week, lot, f.page().c_str(), read_week ? "list" : "no list", here);
            }
            rows += here;
            for (int k = 0; k < 4 && f.page() != "TopRoot"; ++k) f.press({menu::Key::Cancel});
        }
    }
    std::printf("  %d rows over 100 weeks\n", rows);
    CHECK(wrong == 0);
    CHECK(f.clean());
}

// The track randomizer draws by the player's name and the race, from the pool of the race's tires and grid: for the name GT4R
// the Sunday Cup's races and rally races on tarmac, dirt and snow go to the courses the original's race pages show.
TEST(disc_spec_ii_randomized_tracks_of_a_name) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car(5000000));
    if (f.page() != "TopRoot") return;
    f.rt->game().username = "GT4R";
    const auto course = [&](const char* race) {
        const Value args[3] = {f.rt->vm().lookup("main::menu_context"), Value::string(race), Value::integer(1)};
        return f.rt->vm().call(f.rt->vm().lookup("GTmodeProject::getRandomCourse"), args).to_string();
    };
    const std::pair<const char*, const char*> drawn[] = {
        {"am_sunday_0001", "midfield"},                     // Mid-Field Raceway
        {"am_sunday_0002", "oval"},                         // Twin Ring Motegi Super Speedway
        {"am_sunday_0003", "sarthe_old24"},                 // Circuit de la Sarthe II
        {"rh_assisi_e_0001", "hongkong"},                   // Umbria Rally (Easy): Hong Kong
        {"rh_grandcanyon_e_0001", "r_yosemite_dirt_short"}, // Grand Canyon Rally (Easy): Cathedral Rocks Trail II Reverse
        {"rh_icerace_e_0001", "icerace"},                   // Whistler Ice Race (Easy): Ice Arena
        {"rh_nursnow_e_0001", "r_icerace"},                 // Chamonix Rally (Easy): Ice Arena Reverse
    };
    for (const auto& [race, want] : drawn) {
        const std::string got = course(race);
        if (got != want) std::printf("  %s: %s, the original %s\n", race, got.c_str(), want);
        CHECK(got == want);
    }
}

// The prize car randomizer draws by the player's name, the event and the reason. For the name GT4R, with the Beginner hall won and
// the B license passed in gold, the present page gives the cars the original gives from the same save, in its order (the paint
// is drawn without the seed).
TEST(disc_spec_ii_randomized_prize_cars_of_a_name) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-spec-ii-prize-cars";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "played"), std::filesystem::create_directories(dir / "loaded");
    {
        Flow f(*disc, "US", (dir / "played").string());
        menu::ProgressPlan plan = menu::default_progress_plan(*f.rt);
        plan.licenses = {"l0b"}, plan.event_lists = {"BeginnerHallEvents"}, plan.events_not_won = {}, plan.completion_permille = 0;
        plan.presents = false, plan.options["entrance_addr"] = std::string("r=1");
        const menu::ProgressReport r = menu::play_progress(*f.rt, plan);
        if (!r.ok) std::printf("  %s\n", r.error.c_str());
        CHECK(r.ok);
    }
    // The next start loads the card alone and goes into Gran Turismo mode.
    std::filesystem::copy(dir / "played" / "memorycard", dir / "loaded" / "memorycard", std::filesystem::copy_options::recursive);
    Flow f(*disc, "US", (dir / "loaded").string());
    f.rt->boot();
    f.rt->start_project(f.rt->first_project());
    f.rt->settle();
    for (int i = 0; i < 6 && !f.rt->finished(); ++i) f.press({f.page() == "MovieRoot" ? menu::Key::Start : menu::Key::Accept});
    const menu::GameState& g = f.rt->game();
    CHECK(f.rt->wanted_project() == "gtmode" && g.username == "GT4R");
    std::vector<size_t> used;
    for (size_t i = 0; i < g.garage.size(); ++i)
        if (g.garage[i].used) used.push_back(i);
    f.rt->start_project("gtmode");
    f.rt->settle();
    int pages = 0;
    for (int n = 0; n < 200 && f.page() != "TopRoot"; ++n) {
        if (f.page() == "PresentRoot") {
            for (int k = 0; k < 900; ++k) f.rt->update();
            f.rt->settle(), ++pages;
            f.press({menu::Key::Accept});
        } else f.press({f.page() == "ConfirmDialog" ? menu::Key::Accept : menu::Key::Cancel});
    }
    std::vector<std::string> got;
    for (size_t i = 0; i < g.garage.size(); ++i)
        if (g.garage[i].used && std::find(used.begin(), used.end(), i) == used.end()) got.push_back(g.garage[i].car);
    std::string all;
    for (const std::string& c : got) all += " " + c;
    std::printf("  %d pages:%s\n", pages, all.c_str());
    // In the present list's order: eleven events' cars, the license's paper among them (no car), the license's, all silver's and all
    // gold's cars, the hall's (as the original's pages in PCSX2).
    CHECK(f.page() == "TopRoot" && pages == 16);
    CHECK(got == std::vector<std::string>({"opera_z_04", "nsx_01", "miata_sr_lim_97", "celica_gt_four_rc_91", "mines_evo6_00", "opel_astra_race_00",
                                           "rx8_concept_01", "prelude_sir_96", "ford_gt_lm_sp2_04", "db7_vantage_coupe_00", "impreza_wrc_03",
                                           "prelude_sir_s_98", "mugen_motul_civic_87", "legnum_vr4_v_98", "celica_wrc_95"}));
    std::filesystem::remove_all(dir);
}

// The race length multiplier (the option LAN_auto_machine_num, which Spec II's event settings page sets) goes back to x1 when
// Gran Turismo mode's map opens again with no championship left in the middle: the next race starts at x1, as in the original.
TEST(disc_spec_ii_length_multiplier_back_to_one_on_the_map) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car(5000000));
    if (f.page() != "TopRoot") return;
    menu::GameState& g = f.rt->game();
    const auto multiplier = [&] {
        const auto it = g.options.find("LAN_auto_machine_num");
        return it != g.options.end() && std::holds_alternative<s32>(it->second) ? std::get<s32>(it->second) : -1;
    };
    CHECK(multiplier() == 1);
    g.options["LAN_auto_machine_num"] = s32(10); // (x10 picked for a race)
    g.next_menu_project.clear(), f.rt->start_project("gtmode"), f.rt->settle(), f.past_messages();
    CHECK(f.page() == "TopRoot" && !g.suspended);
    if (multiplier() != 1) std::printf("  the multiplier is %d on the map\n", multiplier());
    CHECK(multiplier() == 1);
}


// Every car's banks with every muffler and turbo kit it can carry: each one Spec II's program reads (its folders exh0 .. exh3)
// is on the disc, every layer's samples loop as the SPU2 plays them, and each car's engine and exhaust are heard over a sweep.
TEST(disc_spec_ii_car_banks_play) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    gt3r::Vfs vfs(&disc->volume());
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const db::Labels* mufflers = db.labels("MUFFLER");
    const db::Labels* kits = db.labels("TURBINEKIT");
    CHECK(mufflers && kits);
    std::set<std::string> banks, missing;
    int cars = 0, combos = 0;
    for (const db::CarEntry& car : db.cars()) {
        sim::Equipment eq;
        if (!sim::stock_equipment(db, car.label, eq)) continue;
        ++cars;
        std::vector<std::optional<db::PartId>> ms{std::nullopt}, ks{std::nullopt};
        for (const char* grade : {"_a", "_b", "_c", "_d", "_e", "_f"}) {
            if (const auto id = mufflers->id("mu_" + car.label + grade)) ms.push_back(db::part_id(mufflers->table_id, *id));
            if (const auto id = kits->id("tk_" + car.label + grade)) ks.push_back(db::part_id(kits->table_id, *id));
        }
        for (const auto& m : ms)
            for (const auto& k : ks) {
                sim::Equipment e = eq;
                if (m) e.set_part(sim::Equipment::Muffler, *m);
                if (k) e.set_part(sim::Equipment::TurbineKit, *k);
                const audio::CarSoundFiles f = audio::car_sound_files(db, e);
                if (f.engine.empty()) continue;
                ++combos;
                const std::string own = audio::CarSoundFiles::shared_exhaust(f.id, f.variant_index());
                banks.insert(f.engine);
                if (vfs.exists(own)) banks.insert(own);
                else if (missing.insert(car.label + " " + own + " (" + f.exhaust + (vfs.exists(f.exhaust) ? " is there)" : " is not there either)")).second)
                    std::printf("  %s\n", (car.label + " " + own).c_str());
            }
    }
    std::printf("  %d cars, %d part combinations, %zu banks, %zu combinations without their bank\n", cars, combos, banks.size(), missing.size());
    int layers = 0, looped = 0, ended = 0, odd = 0;
    for (const std::string& path : banks) {
        const auto data = vfs.read(path);
        CHECK(data.has_value());
        if (!data) continue;
        const gt3r::sound::EngineBank b = audio::parse_engine_bank(*data);
        for (size_t i = 0; i < b.layers.size(); ++i) {
            const gt3r::sound::EngineLayer& l = b.layers[i];
            ++layers;
            bool loop_start = false, done = false;
            u8 last = 0;
            for (size_t o = l.offset; o + 16 <= b.adpcm->size(); o += 16) {
                last = (*b.adpcm)[o + 1];
                loop_start = loop_start || (last & 4);
                if (last & 1) {
                    done = true;
                    break;
                }
            }
            if (done && (last & 2) && loop_start) ++looped;
            else {
                ++ended;
                std::printf("  %s layer %zu: %s (flags %02X)\n", path.c_str(), i, done ? "ends" : "runs off the data", last);
            }
            if (l.base_rpm > 0x7FFF || l.base_rpm == 0 || l.lo_rpm > l.hi_rpm || l.volume <= 0) {
                ++odd;
                std::printf("  %s layer %zu: base %u, %d..%d, volume %d, pitch %u\n", path.c_str(), i, l.base_rpm, l.lo_rpm, l.hi_rpm, l.volume, l.pitch);
            }
        }
    }
    std::printf("  %d layers: %d loop, %d do not, %d odd\n", layers, looped, ended, odd);
    CHECK(cars > 700 && missing.empty() && ended == 0);
}

// The Event Synthesizer from a course's page (CourseEntryRoot's RaceEvent, its SettingPopup): the popup closed and opened
// again, then its race. With a car of open model type 2 (the Chrysler Prowler) the race is the two-car version
// (eventgen_2car_0000, a grid of 2): the scripts choose five opponents for Tsukuba's six places, the race takes the first
// (the original's pre-race page: two cars); with the Alfa Romeo bought at the start, eventgen_0000 and all five.
TEST(disc_spec_ii_event_synthesizer_grid) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const db::RaceEvents events(db, [disc](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = disc->volume().find(path);
        return e ? std::optional<Bytes>(disc->volume().read(*e)) : std::nullopt;
    });
    for (const auto& [car, race, cars] : {std::tuple<const char*, const char*, size_t>{"", "eventgen_0000", 6}, {"prowler_02", "eventgen_2car_0000", 2}}) {
        Flow f(*disc);
        CHECK(f.gt_mode_with_a_car(5000000));
        if (f.page() != "TopRoot") return;
        for (u32& unit : f.rt->game().race_units) unit = 2; // (the licenses the button asks for)
        if (*car) {
            menu::GarageEntry e;
            e.used = true, e.car = car;
            f.rt->game().riding_car = f.rt->game().add_car(e);
        }
        f.map_focus("RealCircuit");
        f.press({menu::Key::Accept});
        CHECK(f.page() == "CourseEntryRoot");
        // Tsukuba (the list's first course), its Event Synthesizer: the popup, closed, then opened again.
        f.press({menu::Key::Accept});
        CHECK(f.focus_on("RaceEvent"));
        f.press({menu::Key::Accept});
        CHECK(f.page() == "SettingPopup");
        f.press({menu::Key::Cancel});
        CHECK(f.page() == "CourseEntryRoot");
        CHECK(f.focus_on("RaceEvent"));
        f.press({menu::Key::Accept});
        CHECK(f.page() == "SettingPopup");
        CHECK(f.focus_on("OK"));
        for (int i = 0; i < 4 && !f.rt->race_request(); ++i) f.press({menu::Key::Accept});
        const std::optional<menu::RaceRequest> q = f.rt->race_request();
        CHECK(q.has_value());
        if (!q) return;
        std::printf("  %s: %s on %s, %d chosen, %d laps\n", q->car.c_str(), q->race.c_str(), q->course.c_str(), q->overwrite_enemy_num, q->laps);
        CHECK(q->race == race && q->course == "tsukuba" && q->overwrite_enemy_num == 5);
        const std::vector<sim::ai::GridEntry> grid = sim::ai::grid_for(events, *q, 1);
        CHECK(grid.size() == cars && grid.back().player);
        if (grid.size() > 1) CHECK(grid[0].car == q->entries[1]);
        CHECK(f.clean());
    }
}

// The Event Synthesizer's prize (quick-event's PrizeRoot, calcPrize of the distance driven, km, and the place) on Tsukuba's lap
// of 2,115 m (`CourseLength`): ✔ the original's 6th place in a 2-lap race paid 2,110 Cr.; its winner, 2nd and the longer race.
TEST(disc_spec_ii_event_synthesizer_prize_formula) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car());
    f.rt->start_project("quick-event");
    f.rt->settle();
    script::Vm& vm = f.rt->vm();
    const Value calc = vm.lookup("RaceEventProject::PrizeRoot::calcPrize");
    CHECK(calc.p != nullptr);
    if (!calc.p) return;
    const auto prize = [&](int laps, int place) {
        const Value a[2] = {Value::number(2115 / 1000.0f * float(laps)), Value::integer(place)};
        const Value v = vm.call(calc, a);
        return v.kind == script::Kind::Int ? int(v.i) : int(v.f);
    };
    std::printf("  2 laps: %d %d %d %d; 10 laps: %d\n", prize(2, 1), prize(2, 2), prize(2, 5), prize(2, 6), prize(10, 1));
    CHECK(prize(2, 6) == 2110 && prize(2, 5) == 2890 && prize(2, 2) == 7560 && prize(2, 1) == 16790);
    CHECK(prize(10, 1) == 50630 && prize(99, 1) == 427100);
}

// World Circuits' course list ends at Circuit de la Sarthe II: Circuit Valencia (tt_valencia, last in the scripts' list of real
// circuits) is not offered there (✔ the original's list, PCSX2), only by the map's Event Synthesizer place among its courses.
// The list's last course's Event Synthesizer race: the popup's laps (2), five opponents chosen.
TEST(disc_spec_ii_event_synthesizer_last_world_circuit) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car(5000000));
    if (f.page() != "TopRoot") return;
    for (u32& unit : f.rt->game().race_units) unit = 2;
    f.map_focus("RealCircuit");
    f.press({menu::Key::Accept});
    CHECK(f.page() == "CourseEntryRoot");
    for (int i = 0; i < 24; ++i) f.press({menu::Key::Right}); // (the list's last)
    f.press({menu::Key::Accept});
    CHECK(f.focus_on("RaceEvent"));
    f.press({menu::Key::Accept});
    CHECK(f.page() == "SettingPopup" && f.focus_on("OK"));
    for (int i = 0; i < 4 && !f.rt->race_request(); ++i) f.press({menu::Key::Accept});
    const std::optional<menu::RaceRequest> q = f.rt->race_request();
    CHECK(q.has_value());
    if (!q) return;
    std::printf("  %s on %s, %d chosen, laps %d\n", q->race.c_str(), q->course.c_str(), q->overwrite_enemy_num, f.rt->game().spec_ii.laps);
    CHECK(q->race == "eventgen_0000" && q->course == "sarthe_old" && q->overwrite_enemy_num == 5 && f.rt->game().spec_ii.laps == 2);
    CHECK(f.clean());
}

// The Event Synthesizer on a rally course (Dirt & Snow's first, Swiss Alps): the race's tire check (checkEntryTire) before the
// popup. ✔ The original with a car without dirt tires: "You do not have the Dirt Tires necessary to enter this race.", then
// the course's page again.
TEST(disc_spec_ii_event_synthesizer_dirt_tires) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car(5000000));
    if (f.page() != "TopRoot") return;
    for (u32& unit : f.rt->game().race_units) unit = 2;
    f.map_focus("DirtAndSnow");
    f.press({menu::Key::Accept});
    CHECK(f.page() == "CourseEntryRoot");
    f.press({menu::Key::Accept});
    CHECK(f.focus_on("RaceEvent"));
    f.press({menu::Key::Accept});
    const std::string said = f.text_of("message");
    std::printf("  %s: %s\n", f.page().c_str(), said.c_str());
    CHECK(f.page() == "ConfirmDialog" && said.find("Dirt Tires") != std::string::npos);
    f.press({menu::Key::Accept});
    CHECK(f.page() == "CourseEntryRoot" && !f.rt->race_request());
    CHECK(f.clean());
}

// Spec II's weekly discounts (projects/specii/DiscountData): in a week the data names, the maker's dealer shows "-N%" and its new
// cars cost that much less (the price times the data's multiplier, by 100); in a week it does not name, the full price.
TEST(disc_spec_ii_weekly_discounts) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    struct Week {
        int week = -1;
        std::string tuner, place;
        s32 mult = 100;
    };
    std::vector<Week> weeks;
    {
        Flow f(*disc);
        CHECK(f.gt_mode_with_a_car());
        script::Vm& vm = f.rt->vm();
        // (the map's page loads the data and lets it go: loaded again here as it does)
        const Value module = vm.lookup("GTmodeProject::TopRoot::DiscountModule"), path[1] = {Value::string("/projects/specii/DiscountData")};
        vm.call(vm.attribute(module, "load"), path);
        std::set<std::string> seen;
        for (int w = 0; w < 100 && weeks.size() < 3; ++w) {
            const Value d = vm.lookup("GTmodeProject::TopRoot::DiscountModule::DiscountData::discount_week" + std::to_string(w));
            const std::vector<Value>* pair = d.items();
            if (!pair || pair->size() < 2 || !seen.insert((*pair)[0].to_string()).second) continue;
            Week k;
            k.week = w, k.tuner = (*pair)[0].to_string(), k.mult = (*pair)[1].i;
            k.place = vm.lookup("GTmodeProject::NationData::" + k.tuner).to_string();
            if (k.place.rfind("Dealer", 0) == 0) weeks.push_back(k);
        }
        // A week of none, at the first one's dealer.
        for (int w = 0; w < 100 && !weeks.empty(); ++w)
            if (vm.lookup("GTmodeProject::TopRoot::DiscountModule::DiscountData::discount_week" + std::to_string(w)).is_nil()) {
                Week k = weeks.front();
                k.week = w, k.mult = 100;
                weeks.push_back(k);
                break;
            }
    }
    CHECK(weeks.size() == 4);
    for (const Week& k : weeks) {
        Flow f(*disc);
        f.rt->game().today = menu::GameState::kFirstDay + u32(7 * k.week + 3);
        CHECK(f.gt_mode_with_a_car(5'000'000));
        script::Vm& vm = f.rt->vm();
        f.map_focus(k.place);
        f.press({menu::Key::Accept});
        CHECK(f.page() == "NationRoot" && f.focus_on(k.tuner));
        const menu::LiveWidget* item = f.rt->focused();
        const auto tag = item ? item->child("discount") : nullptr;
        const std::string shown = tag && tag->shown() ? tag->data.text("text") : std::string();
        f.press({menu::Key::Accept});
        CHECK(f.page() == "DealerRoot" && f.focus_on("New"));
        const s64 before = f.rt->game().money;
        const int cars = f.rt->game().garage_count();
        f.press({menu::Key::Accept, menu::Key::Accept, menu::Key::Accept, menu::Key::Accept, menu::Key::Right, menu::Key::Accept, menu::Key::Accept, menu::Key::Accept});
        for (int i = 0; i < 6 && f.page() != "TopRoot"; ++i) f.press({menu::Key::Cancel});
        CHECK(f.rt->game().garage_count() == cars + 1);
        const std::string car = f.rt->game().garage[size_t(cars)].car;
        const Value code[1] = {Value::string(car)};
        const s64 price = vm.call(vm.lookup("main::menu::MCarData::GetPrice"), code).i, paid = before - f.rt->game().money;
        std::printf("  week %d, %s: \"%s\", %s %lld of %lld\n", k.week, k.tuner.c_str(), shown.c_str(), car.c_str(), static_cast<long long>(paid),
                    static_cast<long long>(price));
        CHECK(price > 0 && paid == price * k.mult / 100);
        CHECK((k.mult == 100) == shown.empty());
        CHECK(f.clean());
    }
}

// The same check with a car that owns both: the course's tires are fitted, front and rear, and the race goes on. ✔ The
// original with the Impreza Sedan WRX STi '02, dirt and snow tires bought but not fitted: at Swiss Alps "Your car will now be
// equipped with Dirt Tires to conform with the race.", at Ice Arena the same with Snow Tires, then the popup; each race two
// cars (the course's places), the generator from 0x12345678 at 0x8D159EAA after the set-up.
TEST(disc_spec_ii_event_synthesizer_owned_rally_tires) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const sim::Program program = sim::Program::load(*disc);
    const db::RaceEvents events(db, [disc](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = disc->volume().find(path);
        return e ? std::optional<Bytes>(disc->volume().read(*e)) : std::nullopt;
    });
    // (Swiss Alps is the list's first course, Ice Arena its sixth.)
    for (const auto& [rights, tires, category] : {std::tuple<int, const char*, int>{0, "Dirt Tires", 11}, {5, "Snow Tires", 12}}) {
        Flow f(*disc);
        CHECK(f.gt_mode_with_a_car(5000000));
        if (f.page() != "TopRoot") return;
        for (u32& unit : f.rt->game().race_units) unit = 2;
        menu::GarageEntry e;
        e.used = true, e.car = "impreza_wrx_sti_02";
        f.rt->game().riding_car = f.rt->game().add_car(e);
        script::Vm& vm = f.rt->vm();
        const Value riding = vm.attribute(vm.attribute(vm.lookup("game"), "garage"), "riding_car");
        for (int c : {11, 12}) {
            const Value a[2] = {Value::integer(25), Value::integer(c)};
            vm.call(vm.attribute(riding, "getParts"), a);
        }
        const auto fitted = [&](int type) {
            const Value a[1] = {Value::integer(type)};
            return int(vm.call(vm.attribute(riding, "getEquipedParts"), a).i);
        };
        CHECK(fitted(25) != category && fitted(26) != category);
        f.map_focus("DirtAndSnow");
        f.press({menu::Key::Accept});
        CHECK(f.page() == "CourseEntryRoot");
        for (int i = 0; i < rights; ++i) f.press({menu::Key::Right});
        f.press({menu::Key::Accept});
        CHECK(f.focus_on("RaceEvent"));
        f.press({menu::Key::Accept});
        const std::string said = f.text_of("message");
        std::printf("  %s: %s\n", f.page().c_str(), said.c_str());
        CHECK(f.page() == "ConfirmDialog" && said.find("equipped with") != std::string::npos && said.find(tires) != std::string::npos);
        f.press({menu::Key::Accept});
        CHECK(f.page() == "SettingPopup" && fitted(25) == category && fitted(26) == category);
        CHECK(f.focus_on("OK"));
        for (int i = 0; i < 4 && !f.rt->race_request(); ++i) f.press({menu::Key::Accept});
        const std::optional<menu::RaceRequest> q = f.rt->race_request();
        CHECK(q.has_value());
        if (!q) return;
        sim::ai::RaceRandom r(0x12345678u, true);
        std::vector<sim::ai::GridEntry> drawn;
        std::vector<sim::ai::GridEntry> grid = sim::ai::grid_for(events, *q, r, true, &drawn);
        for (size_t i = 0; i + 1 < grid.size(); ++i) { // (the scripts' paints and rows, as the race's set-up gives them)
            if (i + 1 < q->entry_paints.size()) grid[i].paint = q->entry_paints[i + 1];
            if (i + 1 < q->entry_enemies.size()) grid[i].enemy = q->entry_enemies[i + 1];
            std::printf("  opponent %s paint %d row %s\n", grid[i].car.c_str(), grid[i].paint, grid[i].enemy.c_str());
        }
        sim::ai::grid_equipment(db, program, events, grid, r, nullptr, &drawn);
        std::printf("  %s on %s: %zu cars, %s first; word %08X\n", q->race.c_str(), q->course.c_str(), grid.size(), grid.empty() ? "" : grid[0].car.c_str(), r.state());
        CHECK(q->race == "eventgen_0000" && grid.size() == 2 && grid[0].car == q->entries[1] && grid[1].player && r.state() == 0x8D159EAAu);
        CHECK(f.clean());
    }
}

// Spec II's AWD swap: a car of projects/specii/DrivetrainSwapCars (the Focus RS '02) is sold the VCD controller in a tune shop's
// Others; bought, it is fitted (its drivetrain part 1) and the car is 4WD (getDTrainType reads the car's sheet).
TEST(disc_spec_ii_awd_swap_bought) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    Flow t(*disc);
    CHECK(t.gt_mode_with_a_car(5'000'000));
    script::Vm& vm = t.rt->vm();
    const Value garage = vm.attribute(vm.lookup("main::game"), "garage");
    const Value add[2] = {Value::string("focus_rs_02"), Value::integer(0)};
    const Value ride[1] = {vm.call(vm.attribute(garage, "addNewCar"), add)};
    CHECK(vm.call(vm.attribute(garage, "changeRidingCar"), ride).as_string() == "OK");
    auto drivetrain = [&] { return vm.call(vm.attribute(vm.attribute(garage, "riding_car"), "getDTrainType"), {}).to_string(); };
    const std::string before = drivetrain();
    t.map_focus("DealerUSA");
    t.press({menu::Key::Accept});
    CHECK(t.page() == "NationRoot" && t.focus_on("ford"));
    t.press({menu::Key::Accept});
    CHECK(t.page() == "DealerRoot" && t.focus_on("Tuner"));
    t.press({menu::Key::Accept});
    CHECK(t.page() == "TuningRoot" && t.focus_on("Others"));
    t.press({menu::Key::Accept});
    CHECK(t.page() == "TuningApplyRoot");
    if (t.page() != "TuningApplyRoot") return;
    std::shared_ptr<menu::LiveWidget> vcd;
    s32 price = 0;
    for (const auto& c : t.rt->current_page()->child("ScrollBox")->child("SelectBox")->children)
        if (const auto type = c->find("parts_type"); type && type->value.kind == script::Kind::Int && type->value.i == 10) {
            const auto exist = c->find("exist"), cost = c->find("price");
            if (exist && exist->value.truthy()) vcd = c, price = cost ? cost->value.i : 0;
        }
    CHECK(vcd && price > 0);
    if (!vcd) return;
    t.rt->set_focus(*t.rt->current_page(), vcd);
    const s64 money = t.rt->game().money;
    t.press({menu::Key::Accept});
    CHECK(t.page() == "TuningDialog");
    t.press({menu::Key::Right, menu::Key::Accept}); // Buy; then "purchased" and "equipped"
    for (int i = 0; i < 6 && t.page() == "ConfirmDialog"; ++i) t.press({menu::Key::Accept});
    const s32 fitted = vm.call(vm.attribute(vm.attribute(garage, "riding_car"), "getEquipedParts"), std::vector<Value>{Value::integer(10)}).i;
    std::printf("  %s -> %s, %lld Cr, drivetrain part %d\n", before.c_str(), drivetrain().c_str(), static_cast<long long>(money - t.rt->game().money), fitted);
    CHECK(before == "FF" && drivetrain() == "4WD" && money - t.rt->game().money == price && fitted == 1);
    CHECK(t.clean());
}

// Circuit Valencia (tt_valencia, offered only by the map's Event Synthesizer place) raced to the end with every car driven
// by the computer, the player's too (a B-spec race): the place's race (eventgen_0000) with the five opponents the original's
// scripts chose for the Ford GT '05 at Circuit de la Sarthe, two laps. The course takes six cars.
TEST(disc_spec_ii_event_synthesizer_valencia_to_the_end) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const sim::Program program = sim::Program::load(*disc);
    const db::RaceEvents events(db, [disc](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = disc->volume().find(path);
        return e ? std::optional<Bytes>(disc->volume().read(*e)) : std::nullopt;
    });
    menu::RaceRequest q;
    q.sequence = "solo_event", q.race = "eventgen_0000", q.course = "tt_valencia", q.car = "ford_gt_05", q.paint = 0;
    q.entries = {"ford_gt_05", "viper_gts_99", "zonda_c12_00", "ctr_87", "zonda_c12s_00", "slr_mclaren_03"};
    q.entry_paints = {0, 1, 0, 2, 0, 3};
    q.overwrite_enemy_num = 5;
    sim::ai::RaceRandom r(0x12345678u, true);
    std::vector<sim::ai::GridEntry> drawn;
    std::vector<sim::ai::GridEntry> grid = sim::ai::grid_for(events, q, r, true, &drawn);
    for (size_t i = 0; i + 1 < grid.size(); ++i) grid[i].paint = q.entry_paints[i + 1];
    const std::vector<sim::Equipment> equipment = sim::ai::grid_equipment(db, program, events, grid, r, nullptr, &drawn);
    CHECK(grid.size() == 6 && equipment.size() == 6 && grid.back().player);
    std::vector<sim::ai::FieldCar> cars;
    for (size_t i = 0; i < grid.size() && i < equipment.size(); ++i) {
        sim::ai::FieldCar c;
        c.name = grid[i].car, c.entry.equipment = equipment[i];
        cars.push_back(std::move(c));
    }
    sim::ai::Pace pace;
    if (const std::optional<db::RaceEvent> e = events.event(q.race)) pace = sim::ai::pace_for(*e);
    const sim::ai::FieldRun run = sim::ai::run_field(*disc, q.course, cars, 2, pace);
    std::printf("  %s, %.0f m a lap, %.0f s:\n", run.course.c_str(), double(run.lap_length), run.seconds);
    for (const sim::ai::CarRun& c : run.cars) std::printf("    %-16s %s %.3f s (%zu laps)\n", c.car.c_str(), c.finished ? "finished" : "did not finish", c.total, c.laps.size());
    CHECK(run.cars.size() == 6 && run.lap_length > 4000);
    for (const sim::ai::CarRun& c : run.cars) CHECK(c.finished && c.total > 0);
}

// The engine and exhaust banks Spec II's program plays for the cars its sound was compared on (its layer players' tables read
// in PCSX2, docs/formats/spec_ii.md): ours picks the same engine bank, and an exhaust bank with the same layers and samples.
TEST(disc_spec_ii_car_banks_as_played) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    gt3r::Vfs vfs(&disc->volume());
    db::SpecDb db = sim::ai::open_specdb(*disc);
    struct Case {
        const char* car;
        const char* part; // a muffler or turbo kit it carries, or ""
        const char* engine;
        const char* exhaust;
    };
    const Case cases[] = {
        {"r89c_89", "", "sound/engine/60183", "sound/exh3/60183"},
        {"r92cp_92", "", "sound/engine/60183", "sound/exh3/60183"},
        {"prelude_s_98", "", "sound/engine/60184", "sound/exh0/60184"},
        {"escudo_pikespeak_98", "", "sound/engine/60182", "sound/exh3/60182"},
        {"rx7_rs_00", "", "sound/engine/60009", "sound/exh0/60009"},
        {"rx7_rs_00", "tk_rx7_rs_00_e", "sound/engine/60009", "sound/exh0/60009"},
        {"s4_03", "", "sound/engine/60169", "sound/exh0/60169"},
        {"s4_03", "mu_s4_03_d", "sound/engine/60169", "sound/exh3/60169"},
        {"nismo400r_96", "", "sound/engine/60134", "sound/exh2/60134"},
        {"pajero_evo_sp_03", "", "sound/engine/60163", "sound/exh3/60163"},
        {"s800_rsc_68", "", "sound/engine/60091", "sound/exh3/60091"},
        {"s500_63", "", "sound/engine/60176", "sound/exh0/60176"},
        {"s600_64", "", "sound/engine/60176", "sound/exh0/60176"},
        {"s800_66", "", "sound/engine/60176", "sound/exh0/60176"},
        {"_787b_91", "", "sound/engine/60090", "sound/exh3/60090"},
        {"corvette_coupe_63", "", "sound/engine/60026", "sound/exh0/60026"},
        {"fpv_gt_04", "", "sound/engine/60053", "sound/exh0/60053"},
        {"ford_gt_05", "", "sound/engine/60142", "sound/exh0/60142"},
    };
    const auto same_bank = [&](const std::string& a, const std::string& b) {
        const auto da = vfs.read(a), db_ = vfs.read(b);
        if (!da || !db_) return false;
        const gt3r::sound::EngineBank x = audio::parse_engine_bank(*da), y = audio::parse_engine_bank(*db_);
        if (x.layers.size() != y.layers.size() || *x.adpcm != *y.adpcm) return false;
        for (size_t i = 0; i < x.layers.size(); ++i) {
            const gt3r::sound::EngineLayer &l = x.layers[i], &m = y.layers[i];
            if (l.base_rpm != m.base_rpm || l.lo_rpm != m.lo_rpm || l.hi_rpm != m.hi_rpm || l.volume != m.volume || l.pitch != m.pitch ||
                l.offset != m.offset)
                return false;
        }
        return true;
    };
    int wrong = 0;
    for (const Case& c : cases) {
        sim::Equipment eq;
        CHECK(sim::stock_equipment(db, c.car, eq));
        if (*c.part) {
            const std::string p = c.part;
            const bool muffler = p.rfind("mu_", 0) == 0;
            const db::Labels* l = db.labels(muffler ? "MUFFLER" : "TURBINEKIT");
            const auto id = l ? l->id(p) : std::nullopt;
            CHECK(id.has_value());
            if (!id) continue;
            eq.set_part(muffler ? sim::Equipment::Muffler : sim::Equipment::TurbineKit, db::part_id(l->table_id, *id));
        }
        const audio::CarSoundFiles f = audio::car_sound_files(db, eq);
        const std::string exhaust = audio::CarSoundFiles::shared_exhaust(f.id, f.variant_index());
        const bool ok = f.engine == c.engine && same_bank(exhaust, c.exhaust);
        if (!ok) {
            ++wrong;
            std::printf("  %s %s: engine %s, exhaust %s (the program's %s, %s)\n", c.car, c.part, f.engine.c_str(), exhaust.c_str(), c.engine,
                        c.exhaust);
        }
    }
    CHECK(wrong == 0);
}
