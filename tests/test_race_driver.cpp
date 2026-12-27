// The driver in a race car: the cockpit's places, the character files by cockpit kind, the driver
// sets' parts placed at the skeleton's nodes (race/driver_figure.h), on the cars of GT4R_DISC.
#include "test_framework.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/formats/model/mdls.h"
#include "gt4r/race/car_spec.h"
#include "gt4r/race/driver_figure.h"
#include "gt4r/race/driver_state.h"
#include "gt4r/formats/db/car_parts.h"
#include "gt4r/sim/ai/run.h"
#include "base/file.h"
#include "vfs/vfs.h"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <random>
#include <utility>
#include <vector>

using namespace gt4r;
namespace render = gt3r::render;

TEST(driver_character_files) {
    CHECK(race::character_driver_file(0x20, false, 0).empty()); // the cars with a set of their own
    CHECK(race::character_driver_file(1, false, 0) == "character/driver2.mdl");
    CHECK(race::character_driver_file(1, false, 1) == "character/driver.mdl");
    CHECK(race::character_driver_file(1, false, race::kCharacterFigure) == "character/driver3.mdl"); // every car's figure number
    CHECK(race::character_driver_file(1, false, 5) == "character/driver3.mdl");
    CHECK(race::character_driver_file(2, false, 0) == "character/driver4.mdl");
    CHECK(race::character_driver_file(0xF, true, 0) == "character/driver_mtr.mdl");
    CHECK(race::character_driver_file(0xF, false, 0) == "character/driver_nike.mdl");
}

TEST(disc_spec_ii_tank_car_driver) {
    namespace rp = race::posture;
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    gt3r::Vfs vfs(&disc->volume());
    const std::string path = "car/open/jay_0001";
    auto raw = vfs.read(path);
    const auto body = race::read_race_body(vfs, path, true);
    CHECK(raw && body);
    if (!raw || !body) return;
    CHECK(raw == vfs.read("car/lod/jay_0001"));
    CHECK(race::read_race_body(vfs, "car/lod/jay_0001", true) == raw);
    CHECK(race::read_race_body(vfs, path, false) == raw);
    const car::CarFile c = car::CarFile::parse(*raw);
    CHECK(!c.driver && race::read_cockpit_bytes(*raw).kind == 0);
    (*raw)[c.info + 2] = 6;
    CHECK(*body == *raw);
    const race::CockpitBytes cp = race::read_cockpit_bytes(*body);
    const std::string driver = race::character_driver_file(cp.kind, cp.co_driver, race::kCharacterFigure);
    CHECK(driver == "character/classic2.mdl" && vfs.exists(driver));
    const auto cockpit = rp::read_posture_cockpit(*body, false);
    CHECK(cockpit.kind == cp.kind && rp::figure_class(cockpit.kind) == rp::FigureClass::Whole);
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const auto parts = db::car_parts(db, "tank_car_03");
    CHECK(parts);
    if (!parts) return;
    const auto layout = rp::gear_layout(db::part_row(db, parts->part(db::PartTable::Gear)));
    CHECK(layout.kind == 4);
    const auto motion = [&](int gear) {
        rp::DriverState state;
        state.reset(cockpit, layout, gear);
        state.after.at(0x34) = rp::f(0.5f); // wheel angle
        return rp::model_block(cockpit, state.after, false);
    };
    const auto forward = motion(1), reverse = motion(0);
    CHECK(forward.wheel_angle.host() == 0.5f && forward.lever && reverse.lever);
    CHECK(forward.lever_matrix[9].host() < 0 && reverse.lever_matrix[9].host() > 0);
}

TEST(spec_ii_tank_car_keeps_mod_cockpit) {
    namespace fs = std::filesystem;
    const fs::path mods = fs::temp_directory_path() / ("gt4r-test-driver-mods-" + std::to_string(std::random_device{}()));
    const std::string path = "car/open/jay_0001";
    const fs::path file = mods / "replacement/files" / path;
    fs::create_directories(file.parent_path());
    // A mod can deliberately leave the seat empty. Only the car header and model signature are needed here.
    Bytes body(0x100);
    std::memcpy(body.data(), "CAR4", 4);
    body[0x10] = 0x40;
    body[0x18] = 0x80;
    std::memcpy(body.data() + 0x80, "MDLS", 4);
    CHECK(gt3r::write_host_file(file.string(), body));
    gt3r::Vfs vfs(nullptr);
    vfs.scan_mods(mods.string(), nullptr);
    CHECK(race::read_race_body(vfs, path, true) == body);
    fs::remove_all(mods);
}

// The posture's arithmetic against the host's.
TEST(driver_posture_math) {
    namespace rp = race::posture;
    const auto near = [](rp::F a, float b, float tol = 1e-4f) { return std::fabs(a.host() - b) < tol; };
    for (float x = -1; x <= 1; x += 0.0625f) CHECK(near(rp::asin(rp::f(x)), std::asin(x)));
    const rp::V3 a = rp::normalized({rp::f(0.3f), rp::f(-0.5f), rp::f(0.8f)}), b = rp::normalized({rp::f(-0.7f), rp::f(0.1f), rp::f(0.4f)});
    const rp::V3 c = rp::rotate(rp::between(a, b), a);
    CHECK(near(c.x, b.x.host()) && near(c.y, b.y.host()) && near(c.z, b.z.host()));
    const rp::V3 d = rp::rotate(rp::align(rp::axis_y(), rp::axis_z(), a, b), rp::axis_y());
    CHECK(near(d.x, a.x.host()) && near(d.y, a.y.host()) && near(d.z, a.z.host()));
    CHECK(near(rp::wrap(rp::f(7), rp::f(-rp::kPi)), 7 - 6.2831853f) && near(rp::wrap(rp::f(-4), rp::f(-rp::kPi)), -4 + 6.2831853f));
    CHECK(near(rp::triangle_angle(rp::f(3), rp::f(4), rp::f(5)), 1.5707963f));
}

// A record that went round and a hand that took a new grip.
TEST(driver_record_blend) {
    namespace rp = race::posture;
    rp::DriverRecord a, b;
    a.at(0x0C) = rp::f(1), b.at(0x0C) = rp::f(3);
    a.at(0xE0) = rp::f(2.9f), b.at(0xE0) = rp::f(0.1f); // past its end: back at its start
    a.at(0x48) = a.at(0x40) = rp::f(-1), b.at(0x48) = rp::f(-2), b.at(0x40) = rp::f(-1), b.at(0x50) = rp::f(0.5f);
    const rp::DriverRecord r = rp::blend_records(a, b, rp::f(0.5f));
    CHECK(std::fabs(r.at(0x0C).host() - 2) < 1e-6f);
    CHECK(std::fabs(r.at(0x48).host() + 2) < 1e-6f && std::fabs(r.at(0x40).host() + 1) < 1e-6f && std::fabs(r.at(0x50).host() - 0.75f) < 1e-6f);
}

TEST(driver_figure_disc) {
    namespace rp = race::posture;
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t ran = 0;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        gt3r::Volume& vol = disc->volume();
        size_t cars = 0, with_set = 0, boards = 0, torsos = 0, reach = 0;
        for (const std::string& name : vol.list_dir("car/lod")) {
            const gt3r::Volume::Entry* e = vol.find("car/lod/" + name);
            if (!e) continue;
            const Bytes file = vol.read(*e);
            if (!car::CarFile::is_car(file)) continue;
            ++cars;
            const rp::Cockpit c = rp::read_posture_cockpit(file, false);
            const rp::FigureClass cls = rp::figure_class(c.kind);
            boards += cls == rp::FigureClass::Board;
            torsos += cls == rp::FigureClass::Torso;
            const car::CarFile cf = car::CarFile::parse(file);
            if (!cf.driver) continue;
            ++with_set;
            const ByteSpan set = ByteSpan(file).subspan(cf.driver);
            const std::vector<race::DriverPart> parts = race::driver_parts(set);
            CHECK(!parts.empty());
            rp::Skeleton s = race::driver_skeleton(set);
            CHECK(std::fabs(s[rp::kLThigh].len.host() - 0.4513f) < 1e-3f && std::fabs(s[rp::kLHand].len.host() - 0.0974f) < 1e-3f);
            rp::PostureInput in;
            if (cls == rp::FigureClass::Board) {
                in = rp::still_posture(c);
            } else {
                rp::DriverState state;
                state.reset(c);
                in = rp::driving_posture(c, state.after, {}, {}, false);
            }
            rp::solve(in.controls, s, in.places, in.has_gaze ? &in.gaze : nullptr);
            const auto v = [](rp::V3 p) { return render::Vec3{p.x.host(), p.y.host(), p.z.host()}; };
            // The pelvis at the seat, the head above it, no farther behind it than half a meter, and the
            // hands within the rim's reach of the wheel.
            const render::Vec3 seat = v(c.seat), pelvis = v(s[rp::kPelvis].pos), head = v(s[rp::kCranium].pos), wheel = v(c.wheel);
            CHECK(render::length(pelvis - seat) < 2e-3f || cls == rp::FigureClass::Whole);
            CHECK(head.y - pelvis.y > 0.3f && head.y - pelvis.y < 0.75f && head.z - pelvis.z > -0.3f && head.z - pelvis.z < 0.55f);
            bool on_rim = true;
            for (int n : {rp::kLHand, rp::kRHand}) on_rim &= render::length(v(rp::bone_end(s[n])) - wheel) < c.wheel_radius.host() + 0.06f;
            reach += on_rim;
            if (name == "niss0021") {
                // The R34: a head and shoulders bound to CRANIUM.
                CHECK(parts.size() == 1 && !parts[0].skinned && parts[0].node == rp::kCranium && cls == rp::FigureClass::Board);
                CHECK(std::fabs(seat.x - 0.369f) < 0.001f && std::fabs(wheel.z + 0.241f) < 0.001f);
            }
        }
        std::printf("    %zu cars, %zu sets, %zu boards, %zu single-seaters, %zu with both hands at the wheel\n", cars, with_set, boards, torsos, reach);
        CHECK(cars > 800 && with_set > 790 && boards > 780 && torsos == 10 && reach > with_set * 95 / 100);
        ++ran;
    }
    if (!ran) SKIP("no Gran Turismo 4 disc");
}

// The hands go round with the wheel and take new grips when their turn ends; let go, they come back.
TEST(driver_hands) {
    namespace rp = race::posture;
    rp::Cockpit c;
    c.kind = 0x11;
    rp::DriverState s;
    s.reset(c);
    rp::HandSpeeds speeds;
    for (rp::F& v : speeds) v = rp::f(1);
    const rp::F dt(1 / 60.0f);
    // A little to the left and back: the grips go along.
    s.step(c, rp::f(0.5f), dt, speeds);
    CHECK(std::fabs(s.after.at(0x34).host() + 0.2f) < 1e-5f);
    CHECK(std::fabs(s.after.at(0x48).host() - (-1.09955728f - 0.2f)) < 1e-4f);
    // Far round: a new grip, and the hands never past their ends.
    bool moved = false;
    for (int i = 0; i < 400; ++i) {
        s.step(c, rp::f(20.0f * std::sin(float(i) * 0.02f)), dt, speeds);
        moved |= s.state[0] != 0 || s.state[1] != 0;
        for (u32 h = 0; h < 2; ++h) CHECK(std::fabs(s.hand[h].host()) < 3.2f);
        CHECK(std::fabs(s.after.at(0x34).host()) <= 8.3776f);
    }
    CHECK(moved);
}

// Where the driver looks (driver_gaze.h): the aim on the road within 60 degrees of straight ahead, the place 2.5 m from the
// eye toward it, reached by its springs. gt4r_diff posture with GT4R_POSTURE_GAZE checks it against the program bit for bit.
TEST(driver_gaze) {
    namespace rp = race::posture;
    const auto near = [](rp::F a, float b, float tol = 1e-3f) { return std::fabs(a.host() - b) < tol; };
    rp::Cockpit c;
    c.seat = {rp::f(0.3f), rp::f(0.1f), rp::f(0.2f)};
    // An aim ahead and a little right is kept; one straight to the right is turned onto the 60 degree edge; one behind is none.
    const auto ahead = rp::road_target(c, {rp::f(3), rp::f(0.9f), rp::f(-28)});
    CHECK(ahead && near(ahead->x, 3) && near(ahead->z, -28) && near(ahead->y, 0.9f));
    const auto side = rp::road_target(c, {rp::f(10), rp::f(0.9f), rp::f(-1)});
    CHECK(side && near(rp::atan2(side->x, -side->z), 1.0471976f));
    CHECK(!rp::road_target(c, {rp::f(0.5f), rp::f(0.9f), rp::f(10)}));
    // Straight ahead, turned left by the front wheels.
    const rp::V3 left = rp::ahead_of_seat(c, rp::f(0.2f));
    CHECK(left.x < rp::f(0) && near(left.y, 0.1f));
    // The first step puts the place 2.5 m out at once; then it follows a target to the side, at most 60 degrees round.
    rp::DriverGaze g;
    rp::DriverRecord r;
    rp::DriverGaze::Inputs in;
    in.dt = rp::f(1.0f / 60), in.first = true, in.aim = rp::V3{rp::f(0), rp::f(0.9f), rp::f(-28)};
    g.step(c, in, r);
    CHECK(near(r.at(0x58), 0.3f - 2.5f * 0.3f / std::sqrt(0.09f + 28.2f * 28.2f)) && near(r.at(0x5C), 0.9f) && near(r.at(0x60), 0.2f - 2.5f, 0.01f));
    in.first = false, in.aim = rp::V3{rp::f(-30), rp::f(0.9f), rp::f(-2)};
    for (int k = 0; k < 120; ++k) g.step(c, in, r);
    const float dx = r.at(0x58).host() - 0.3f, dz = r.at(0x60).host() - 0.2f;
    CHECK(near(rp::f(std::sqrt(dx * dx + dz * dz)), 2.5f, 0.01f) && near(rp::f(std::atan2(-dx, -dz)), 1.0471976f, 0.01f));
}

// The hand on the gear lever (driver_gear.h): gt4r_diff <disc> gear and posture (GT4R_POSTURE_GEAR) check it against the
// program bit for bit; here what it does.
TEST(driver_gear_change) {
    namespace rp = race::posture;
    const auto near = [](rp::F a, float b) { return std::fabs(a.host() - b) < 1e-6f; };
    // A five-speed gate from slot 1, reverse at 6: first up left, second down left, ..., fifth up right, reverse down right.
    const rp::GearLayout gate{1, 1, 6, 5};
    rp::F x, y;
    const float places[7][2] = {{0.5f, -1}, {-0.5f, 1}, {-0.5f, -1}, {0, 1}, {0, -1}, {0.5f, 1}, {0.5f, 1}};
    for (int g = 0; g <= 6; ++g) {
        rp::gate_place(gate, g, x, y);
        CHECK(near(x, places[g][0]) && near(y, places[g][1]));
    }
    rp::gate_place({1, 1, -1, 5}, 0, x, y); // reverse left of first
    CHECK(near(x, -1) && near(y, 1));
    rp::gate_place({4, 0, 0, 3}, 0, x, y); // a selector: forward or not
    CHECK(near(x, 0) && near(y, 1));
    rp::gate_place({4, 0, 0, 3}, 2, x, y);
    CHECK(near(y, -1));
    rp::gate_place({0, 0, 0, 5}, 3, x, y);
    CHECK(near(x, 0) && near(y, 0));
    // The reach: near the up-shift on the throttle, near the down-shift off it.
    rp::ShiftInputs si;
    si.top = 5, si.gear = 3, si.up_rpm = 7000, si.down_rpm = 4000, si.suggested = 3;
    si.rpm = 6800, si.throttle = rp::f(0.9f);
    CHECK(rp::shift_reach(si).up && !rp::shift_reach(si).down);
    si.rpm = 6600;
    CHECK(!rp::shift_reach(si).any());
    si.rpm = 4400, si.throttle = rp::f(0), si.brake = rp::f(0.5f), si.suggested = 2;
    CHECK(rp::shift_reach(si).down && rp::shift_reach(si).far);
    // A shift from second to third: the hand to the lever, across the gate's middle row and up, back to the wheel; the left
    // foot down while it is off the wheel.
    rp::Cockpit c;
    c.kind = 1;
    c.seat = {rp::f(0.35f), rp::f(0.2f), rp::f(0.1f)}, c.lever = {rp::f(0.05f), rp::f(0.15f), rp::f(-0.2f)};
    rp::DriverState s;
    s.reset(c, gate, 2);
    CHECK(near(s.after.at(0x20), -0.5f) && near(s.after.at(0x24), -1));
    rp::HandSpeeds speeds;
    for (rp::F& v : speeds) v = rp::f(1);
    rp::GearInput in;
    in.layout = gate, in.gear = 3;
    rp::DriverMotion m;
    m.turn = rp::identity(), m.gear = &in;
    const rp::F dt(1 / 60.0f);
    int phases = 0, steps = 0;
    float foot = 0, hand = 0;
    for (; steps < 600; ++steps) {
        s.step(c, rp::f(0), dt, speeds, &m);
        phases |= 1 << s.phase;
        foot = std::max(foot, s.after.at(0x30).host());
        hand = std::max(hand, s.after.at(0x1C).host());
        if (steps > 10 && s.phase == 0) break;
    }
    std::printf("    the shift took %d steps (phases %03X)\n", steps, phases);
    CHECK(s.held_gear == 3 && s.phase == 0 && steps < 200);
    CHECK((phases & 0x3D0) == 0x3D0); // 4, 6, 7, 8, 9 (2 goes on to 4 in its step)
    CHECK(near(s.after.at(0x20), 0) && near(s.after.at(0x24), 1));
    CHECK(foot > 0.99f && hand > 0.99f && near(s.after.at(0x1C), 0));
    // A reach with no shift: to the lever and back, the gear as it was.
    in.reach.up = true;
    s.step(c, rp::f(0), dt, speeds, &m);
    CHECK(s.phase == 1 || s.phase == 3);
    in.reach.up = false;
    for (int i = 0; i < 300 && s.phase != 0; ++i) s.step(c, rp::f(0), dt, speeds, &m);
    CHECK(s.phase == 0 && s.held_gear == 3);
}

// Which cars move the lever: the open cars' figures (not the head-and-shoulders boards) with a gearbox of lever kind 1 or 4.
TEST(driver_gear_layouts_disc) {
    namespace rp = race::posture;
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t ran = 0;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        db::SpecDb db = sim::ai::open_specdb(*disc);
        gt3r::Volume& vol = disc->volume();
        int kinds[6] = {}, moving[6] = {};
        std::string shown;
        for (const db::CarEntry& car : db.cars()) {
            const gt3r::Volume::Entry* e = vol.find("car/lod/" + car.model);
            if (!e) continue;
            const Bytes file = vol.read(*e);
            if (!car::CarFile::is_car(file)) continue;
            const std::string& name = car.model;
            const std::optional<db::CarParts> parts = db::car_parts(db, car.label);
            if (!parts) continue;
            const rp::GearLayout g = rp::gear_layout(db::part_row(db, parts->part(db::PartTable::Gear)));
            CHECK(g.kind >= 0 && g.kind <= 5);
            ++kinds[std::min(g.kind, 5)];
            const rp::Cockpit c = rp::read_posture_cockpit(file, false);
            if (rp::figure_class(c.kind) == rp::FigureClass::Board || c.kind == 0) continue;
            ++moving[std::min(g.kind, 5)];
            if ((g.kind == 1 || g.kind == 4) && shown.size() < 400) shown += " " + name + "(" + std::to_string(g.kind) + ")";
            if (g.kind == 1) CHECK(g.count >= 1 && g.count <= 7);
        }
        std::printf("    lever kinds 0..5: %d %d %d %d %d %d; of the moving drivers' cars %d %d %d %d %d %d:%s\n", kinds[0], kinds[1], kinds[2], kinds[3], kinds[4],
                    kinds[5], moving[0], moving[1], moving[2], moving[3], moving[4], moving[5], shown.c_str());
        CHECK(kinds[1] > 0 && moving[1] + moving[4] > 0);
        ++ran;
    }
    if (!ran) SKIP("no Gran Turismo 4 disc");
}

// A seat moved to the car's other side (a mod car's [model] driver): seat, wheel and pedals across, the levers mirrored, the
// hand that changes gear the one on the lever's side; a co-driver swaps seats; a centered seat stays.
TEST(driver_other_side) {
    namespace rp = race::posture;
    const auto v = [](float x, float y, float z) { return rp::V3{rp::f(x), rp::f(y), rp::f(z)}; };
    const auto near = [](rp::F a, float b) { return std::fabs(a.host() - b) < 1e-6f; };
    rp::Cockpit c; // a right-hand drive car's seat: x > 0 is right
    c.kind = 1;
    c.seat = v(0.37f, 0.2f, 0.1f), c.wheel = v(0.38f, 0.6f, -0.3f), c.pedal[0] = v(0.3f, 0.1f, -0.8f), c.pedal[1] = v(0.45f, 0.1f, -0.8f);
    c.lever = c.place_6c = v(0.05f, 0.3f, -0.2f); // on the center console
    c.lever_pivot = v(0.01f, 0.2f, 0.03f);
    const int before = rp::still_posture(c).places.shift_hand;
    CHECK(before == 1); // the left hand
    std::vector<rp::Cockpit> seats{c};
    CHECK(!rp::seat_driver(seats, false)); // (already on the right)
    CHECK(rp::seat_driver(seats, true));
    const rp::Cockpit& m = seats[0];
    CHECK(near(m.seat.x, -0.37f) && near(m.wheel.x, 0.38f - 0.74f) && near(m.pedal[0].x, 0.3f - 0.74f) && near(m.pedal[1].x, 0.45f - 0.74f));
    CHECK(m.pedal[0].x < m.pedal[1].x); // (the feet keep their pedals)
    CHECK(near(m.seat.y, 0.2f) && near(m.wheel.z, -0.3f) && near(m.lever.y, 0.3f));
    CHECK(near(m.lever.x, -0.05f) && near(m.place_6c.x, -0.05f) && near(m.lever_pivot.x, 0.01f)); // (the gate as it was)
    CHECK(rp::still_posture(m).places.shift_hand == 2); // the right hand, on the console's side
    CHECK(!rp::seat_driver(seats, true));
    // A lever beside the seat, outboard: the outboard hand on either side.
    rp::Cockpit o = c;
    o.lever = o.place_6c = v(0.7f, 0.3f, -0.1f);
    CHECK(rp::still_posture(o).places.shift_hand == 2);
    rp::move_to_other_side(o);
    CHECK(near(o.lever.x, -0.7f) && rp::still_posture(o).places.shift_hand == 1);
    // A style 3 lever's third place mirrored with the others.
    rp::Cockpit t = c;
    t.style = 3;
    const rp::DriverRecord r;
    const float third = rp::driving_posture(t, r, {}, {}, false).places.lever[2].x.host();
    rp::move_to_other_side(t);
    CHECK(std::fabs(rp::driving_posture(t, r, {}, {}, false).places.lever[2].x.host() + third) < 1e-6f && std::fabs(third) > 0.5f);
    // A co-driver: the two seats swap sides.
    rp::Cockpit co = c;
    rp::move_to_other_side(co); // (as the program seats one)
    std::vector<rp::Cockpit> pair{c, co};
    CHECK(rp::seat_driver(pair, true));
    CHECK(near(pair[0].seat.x, -0.37f) && near(pair[1].seat.x, 0.37f) && near(pair[1].wheel.x, 0.38f));
    // No side to change: a centered seat, the handlebar cockpits.
    rp::Cockpit mid = c;
    mid.seat.x = rp::f(0);
    std::vector<rp::Cockpit> one{mid};
    CHECK(!rp::seat_driver(one, true) && !rp::seat_driver(one, false));
    rp::Cockpit bars = c;
    bars.handlebars = true;
    std::vector<rp::Cockpit> ride{bars};
    CHECK(!rp::seat_driver(ride, true) && near(ride[0].seat.x, 0.37f));
    std::vector<rp::Cockpit> none;
    CHECK(!rp::seat_driver(none, true));
}

// Every car of the disc with a side to its seat moved to the other: the driver's places as they were against the seat, the
// shifting hand on the same side of the wheel as the lever, a co-driver on the driver's old side.
TEST(driver_other_side_disc) {
    namespace rp = race::posture;
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t ran = 0;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        gt3r::Volume& vol = disc->volume();
        size_t moved = 0, left = 0, centered = 0, hands = 0, hands_checked = 0;
        for (const std::string& name : vol.list_dir("car/lod")) {
            const gt3r::Volume::Entry* e = vol.find("car/lod/" + name);
            if (!e) continue;
            const Bytes file = vol.read(*e);
            if (!car::CarFile::is_car(file)) continue;
            const rp::Cockpit c = rp::read_posture_cockpit(file, false);
            if (rp::figure_class(c.kind) == rp::FigureClass::None) continue;
            const rp::Cockpit co = rp::read_posture_cockpit(file, true);
            std::vector<rp::Cockpit> seats{c, co};
            const bool on_left = c.seat.x < rp::f(0);
            left += on_left;
            if (!rp::seat_driver(seats, !on_left)) {
                centered += 1;
                CHECK(c.handlebars || c.seat.x == rp::f(0));
                continue;
            }
            ++moved;
            const rp::Cockpit& m = seats[0];
            const float s = c.seat.x.host();
            CHECK(std::fabs(m.seat.x.host() + s) < 1e-6f && (m.seat.x < rp::f(0)) != on_left);
            for (const auto& [a, b] : std::initializer_list<std::pair<rp::V3, rp::V3>>{{m.wheel, c.wheel}, {m.pedal[0], c.pedal[0]}, {m.pedal[1], c.pedal[1]}})
                CHECK(std::fabs((a.x - m.seat.x).host() - (b.x - c.seat.x).host()) < 1e-5f && a.y == b.y && a.z == b.z);
            CHECK(m.lever.x.host() == -c.lever.x.host() && m.lever.y == c.lever.y && m.lever.z == c.lever.z);
            // The co-driver's seat (the program's other one, its own place on some cars) mirrored too: on the driver's old side.
            CHECK(std::fabs(seats[1].seat.x.host() + co.seat.x.host()) < 1e-6f);
            CHECK(co.seat.x == rp::f(0) || (seats[1].seat.x < rp::f(0)) == (c.seat.x < rp::f(0)) || (co.seat.x < rp::f(0)) == (c.seat.x < rp::f(0)));
            // The hand toward the lever: the same one relative to the seat's side wherever the wheel's small offset cannot decide.
            const float lw = c.lever.x.host() - c.wheel.x.host(), ws = c.wheel.x.host() - s;
            if (std::fabs(lw) > 2 * std::fabs(ws) + 1e-4f) {
                ++hands_checked;
                const bool inboard = (rp::still_posture(c).places.shift_hand == 1) == (s > 0);
                const bool inboard_now = (rp::still_posture(m).places.shift_hand == 1) == (m.seat.x.host() > 0);
                hands += inboard == inboard_now;
            }
        }
        std::printf("    %zu seats moved (%zu were on the left), %zu without a side; the shifting hand kept on %zu of %zu\n", moved, left,
                    centered, hands, hands_checked);
        CHECK(moved > 700 && centered < 40 && hands == hands_checked && hands_checked > moved / 2);
        ++ran;
    }
    if (!ran) SKIP("no Gran Turismo 4 disc");
}
