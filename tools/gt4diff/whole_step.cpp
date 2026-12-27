// The whole race step from the program's state; see whole_step.h.

#include "whole_step.h"

#include "collide_check.h"
#include "online_layout.h"
#include "taps.h"

#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/session.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace gt4r::diff {

namespace {

using gt3r::ee::F;

// The online public test's own member of a car's record: the value its steering follower follows (its F +0x690).
constexpr u32 kFollowValue = kF + 0x690;

// The drivers' Field and the view own these values. RaceFlow supplies the lap counter,
// place and crossing time. The harness has no best-lap recorder.
bool outside(const std::string& name) {
    static const char* const kNames[] = {"input.line_", "input.driver_", "near.driver_line", "lag_", "start.x6c4", "lap_base", "prev.f3e4", "prev.lag_", "best_lap"};
    for (const char* n : kNames)
        if (name.rfind(n, 0) == 0) return true;
    // (a body's pitch and roll rates: copied from the car for a step that never reads them)
    return name == "body.pitch_rate" || name == "body.roll_rate";
}

} // namespace

WholeStep::WholeStep(Ee& ee, const OrigRace& race, Disc& disc, const std::string& course, const std::vector<std::string>& cars,
                     const sim::ai::Field& field, const sim::ai::Pace& pace, bool whole_race)
    : ee_(ee), race_(race) {
    if (const char* car = std::getenv("GT4R_AI_WHOLECAR")) {
        const char* end = car + std::strlen(car);
        auto [next, ec] = std::from_chars(car, end, only_);
        if (ec != std::errc{} || next != end || only_ < 0 || only_ >= race_.cars) throw std::runtime_error("GT4R_AI_WHOLECAR must name a car on the grid (zero-based)");
    }
    sim::Session::Options options;
    options.skip_module = true;
    session_ = sim::Session::open(disc, course, cars, &options);
    online_ = running_release() == sim::Release::OnlineTest;
    if (std::getenv("GT4R_AI_GLOBALS")) { // the program's data words the race's set-up changed (the image holds others)
        const sim::Program program = sim::Program::load(disc);
        for (u32 a = 0x620000; a < 0x624000; a += 4)
            if (program.w(a) != ee.r32(a)) std::printf("global %06X: image %08X, race %08X\n", a, program.w(a), ee.r32(a));
    }
    const char* free = std::getenv("GT4R_AI_WHOLEFREE");
    free_ = whole_race || free != nullptr;
    drives_ = whole_race || (free && std::atoi(free) == 2);
    std::vector<size_t> computer(cars.size());
    for (size_t i = 0; i < cars.size(); ++i) computer[i] = i;
    own_ = sim::ai::Field::open(disc, course, *session_, computer, pace);
    for (size_t i : computer) session_->set_driver_aids(i, field.params(i).aids, field.params(i).grip);
    applied_scale_.resize(computer.size());
    if (free_) {
        // Use the same event and driver setup as the program checks. After the initial
        // load the two races receive only the same commands, never each other's plans.
        open_drivers_ = [this, &disc, &field, course, computer, setup = pace]() mutable {
            setup.start_look = ee_.r8(race_.car(0) + 0x14 + 0x1A); // the flag the program's grid setup left
            own_ = sim::ai::Field::open(disc, course, *session_, computer, setup);
            own_->set_band(field.band());
            if (const char* mode = std::getenv("GT4R_AI_STEERMODE")) own_->set_steer_mode(u8(std::atoi(mode)));
            for (size_t i : computer) {
                if (field.control(i) == 1) own_->set_bspec(i);
                own_->start_line(i, ee_.r8(race_.car(int(i)) + 0x14 + 0x1C));
                if (field.control(i) == 1) {
                    const auto driver = field.probe_get(i);
                    own_->set_bspec_record(i, driver.record, driver.car_class);
                    own_->set_bspec_skill(i, driver.corner_mult, driver.brake_mult, driver.alongside_mult);
                    own_->command(i, {field.pace_level(i), field.overtaking(i)});
                }
            }
        };
    }
    // The race's wear rules, from its rule block (GT4R_STEP_TREAD).
    u8 rules[0x80];
    ee_.read_bytes(race_.cond + cond_off(0xF818), rules, sizeof rules);
    if (ee_.r8(race_.cond + 4 + 0x68) == 0) std::memset(rules, 0, sizeof rules); // (none on a loose course or one that counts none)
    session_->set_wear_rules(rules, ee_.r8(race_.cond + 4 + 0x69) != 0, sim::Program::load(disc));
    // GT4R_WHOLE_KICK=<every>,<speed>[,<yaw>]: every that many steps the next car is thrown, in the program's record before both
    // steps: at its nearest neighbor, to a side, up, and turned, by turns.
    if (const char* k = std::getenv("GT4R_WHOLE_KICK")) std::sscanf(k, "%d,%f,%f", &kick_every_, &kick_speed_, &kick_yaw_);
    // GT4R_WHOLE_COUNT=<steps>: the race's countdown set at the first step compared, counted down one a step in both.
    if (const char* k = std::getenv("GT4R_WHOLE_COUNT")) count_ = u32(std::atoi(k));
    if (const char* k = std::getenv("GT4R_WHOLE_SENSE")) std::sscanf(k, "%d,%d,%d", &sense_at_, &sense_car_, &sense_steps_);
}
WholeStep::~WholeStep() = default;

void WholeStep::kick() {
    if (kick_every_ <= 0 || (steps_ + 1) % u64(kick_every_) != 0) return;
    const u64 n = kicks_++;
    const int i = int(n % u64(race_.cars)), kind = int(n / u64(race_.cars) % 5);
    const u32 R = race_.car(i);
    const u32 vx = R + car_off(kF + 0x544), vy = vx + 4, vz = vx + 8;
    float ux = 0, uy = 0;
    if (kind == 0 || kind == 3) { // at the nearest other car
        float best = 1e9f;
        for (int j = 0; j < race_.cars; ++j) {
            if (j == i) continue;
            const float dx = ee_.rf(race_.car(j) + kF) - ee_.rf(R + kF), dy = ee_.rf(race_.car(j) + kF + 4) - ee_.rf(R + kF + 4), d = std::sqrt(dx * dx + dy * dy);
            if (d > 0 && d < best) best = d, ux = dx / d, uy = dy / d;
        }
    } else { // to a side
        const float x = ee_.rf(vx), y = ee_.rf(vy), v = std::sqrt(x * x + y * y);
        if (v > 0.1f) ux = (kind == 1 ? -y : y) / v, uy = (kind == 1 ? x : -x) / v;
    }
    ee_.wf(vx, ee_.rf(vx) + kick_speed_ * ux), ee_.wf(vy, ee_.rf(vy) + kick_speed_ * uy);
    if (kind == 4) ee_.wf(vz, ee_.rf(vz) + 0.5f * kick_speed_);
    if (kind >= 2) ee_.wf(R + car_off(kF + 0x57C), ee_.rf(R + car_off(kF + 0x57C)) + (n % 2 ? kick_yaw_ : -kick_yaw_));
}

void WholeStep::sense() {
    const u32 R = race_.car(sense_car_), size = online_ ? kOnlineTestCarSize : sim::layout::kCarSize;
    std::vector<u8> placed(size, 0);
    auto place = [&](u32 at, u32 n) {
        for (u32 k = 0; k < n && at + k < size; ++k) placed[at + k] = 1;
    };
    for (const Slot& s : slots())
        if (s.place.block == sim::layout::Block::Car)
            if (const u32 at = online_ ? online_test_car_place(s.place.offset) : s.place.offset; at || !s.place.offset) place(at, s.size);
    if (online_) place(kFollowValue, 4);
    // The program's memory as it stands, put back before every try.
    std::vector<u8> ram(Ee::kRamSize), scratch(Ee::kScratchSize);
    ee_.read_bytes(0, ram.data(), Ee::kRamSize), ee_.read_bytes(Ee::kScratchBase, scratch.data(), Ee::kScratchSize);
    auto back = [&] {
        std::memcpy(ee_.host_ptr(0, Ee::kRamSize), ram.data(), ram.size());
        std::memcpy(ee_.host_ptr(Ee::kScratchBase, Ee::kScratchSize), scratch.data(), scratch.size());
    };
    const u32 body = online_ ? body_size() : 0x4F0;
    auto outcome = [&] { // every car's placed fields, then the collision bodies
        std::vector<Image> im;
        for (int i = 0; i < race_.cars; ++i) im.push_back(read_image(ee_, race_.car(i)));
        std::vector<u8> bodies(body * size_t(race_.cars));
        ee_.read_bytes(race_.cond + cond_off(0xDA6C), bodies.data(), u32(bodies.size()));
        return std::make_pair(std::move(im), std::move(bodies));
    };
    OrigRace& race = const_cast<OrigRace&>(race_);
    auto run = [&] {
        for (int k = 0; k < sense_steps_; ++k) orig_step(ee_, race);
    };
    run();
    const auto base = outcome();
    back();
    u32 tried = 0, pointers = 0, read = 0;
    std::printf("sense: car %d at step %llu, %d steps after each change\n", sense_car_, static_cast<unsigned long long>(steps_), sense_steps_);
    for (u32 o = 0; o < size; o += 4) {
        u32 mask = 0;
        for (u32 k = 0; k < 4; ++k)
            if (!placed[o + k]) mask |= 0xFFu << (8 * k);
        if (!mask) continue;
        const u32 was = ee_.r32(R + o);
        if (mask == ~0u && was >= 0x100000 && was < Ee::kRamSize && (was & 3) == 0) {
            ++pointers;
            std::printf("  +%04X: a pointer (%08X)\n", o, was);
            continue;
        }
        ++tried;
        std::string found;
        for (const u32 v : {was ^ (0x01010101u & mask), (was & ~mask) | (0x3F8CCCCDu & mask), was & ~mask}) {
            if (v == was) continue;
            ee_.w32(R + o, v);
            std::string hit;
            try {
                run();
                const auto now = outcome();
                int n = 0;
                for (int i = 0; i < race_.cars; ++i)
                    for (const Slot& s : slots()) {
                        const bool car = s.place.block == sim::layout::Block::Car;
                        const std::vector<u8>&a = car ? base.first[size_t(i)].car : base.first[size_t(i)].params, &b = car ? now.first[size_t(i)].car : now.first[size_t(i)].params;
                        if (std::memcmp(&a[s.place.offset], &b[s.place.offset], s.size) != 0 && n++ < 6) hit += " " + std::to_string(i) + ":" + s.name;
                    }
                if (now.second != base.second) hit += " bodies";
                if (n > 6) hit += " (" + std::to_string(n) + ")";
            } catch (const std::exception& e) {
                hit = std::string(" stopped: ") + e.what();
            }
            back();
            if (!hit.empty()) {
                char t[32];
                std::snprintf(t, sizeof t, " [%08X]", v);
                found += t + hit;
            }
        }
        if (found.empty()) continue;
        ++read;
        std::printf("  +%04X (%08X, mask %08X):%s\n", o, was, mask, found.c_str());
    }
    std::printf("sense: %u words changed, %u with an effect, %u pointers left alone\n", tried, read, pointers);
}

void WholeStep::command(size_t car, int pace, int overtake) {
    if (drives_ && loaded_) own_->command(car, {pace, overtake});
}

void WholeStep::before() {
    kick();
    if (sense_at_ >= 0 && steps_ == u64(sense_at_)) sense_at_ = -1, sense();
    // GT4R_WHOLE_WATCH=<hex>: every write of the program's into that place of a car's record printed (its own offsets; car 0's, or
    // GT4R_AI_WHOLECAR's).
    if (const char* w = std::getenv("GT4R_WHOLE_WATCH")) {
        ee_.watch = race_.car(std::max(0, only_)) + u32(std::strtoul(w, nullptr, 16));
    }
    if (count_ > 0) {
        --count_;
        ee_.w32(race_.info + 0xBC, count_), session_->set_countdown(count_);
    }
    // The conductor writes the next step's time scale at the end of this one.
    // Our Field computes it at the start. Compare the scale *used* for this step.
    for (size_t i = 0; i < applied_scale_.size(); ++i) applied_scale_[i] = ee_.r32(race_.car(int(i)) + car_off(kF + 0x444));
    if (free_ && loaded_) {
        // With the program's pedals our session still owns the cars, their places and time scales.
        if (!drives_) {
            own_->begin_step(false);
            own_->apply_time_scales(*session_);
            own_->end_step();
        }
        return;
    }
    loaded_ = true;
    const u32 walls = ee_.r32(race_.runway + 0x84);
    const u32 manager = race_.cond + cond_off(0xDA6C);
    for (int i = 0; i < race_.cars; ++i) {
        // (a car in its pit box is turned to the box's heading while its hold runs)
        const u32 R = race_.car(i);
        const int box = int(gt3r::s8(ee_.r8(R + car_off(kF + 0x4B7))));
        if (own_ && ee_.r16(R + car_off(kF + 0x4BA)) != 0 && box >= 0 && size_t(box) < own_->lines().line(4).size())
            session_->stop_in_box(size_t(i), F(own_->lines().line(4)[size_t(box)].heading));
        sim::Record r;
        r.car = session_->record(size_t(i));
        r.x = session_->gt4_record(size_t(i));
        r.layout = session_->wheel_layout(size_t(i));
        load(r, read_image(ee_, R));
        if (online_) r.x.input.follow_value = F::raw(ee_.r32(R + kFollowValue));
        if (open_drivers_) session_->load_moment(size_t(i), r.car, r.x); // (its place along the course too)
        else session_->load_state(size_t(i), r.car, r.x);
        load_body(ee_, manager, i, walls, session_->body(size_t(i)));
    }
    if (!online_) session_->set_random_state(ee_.r32(pa(0x874D50))); // (the program's shared random stream: the flaps')
    if (open_drivers_) open_drivers_(), open_drivers_ = nullptr;
    // The race's lap pass owns the clock, places and crossings that a bare Session lacks.
    // Seed it alongside the cars. In a free run neither is loaded again after this point.
    race::FlowSetup setup;
    setup.start = race::StartType::None, setup.lap_length = own_->lines().lap(), setup.laps = 0;
    flow_.begin(setup, session_->cars());
    const u32 clock = ee_.r32(race_.cond + cond_off(0xF89C));
    own_->set_clock(clock);
    for (int i = 0; i < race_.cars; ++i) {
        const auto& car = session_->record(size_t(i));
        const u8 back = ee_.r8(race_.car(i) + car_off(kF + 0x4B0));
        flow_.resume(size_t(i), car.laps, session_->gt4_record(size_t(i)).start.x614, clock, car.f3e4.host(), back);
        session_->set_crossings(size_t(i), car.laps);
        session_->set_back_crossings(size_t(i), back);
    }
}

void WholeStep::after() {
    // The drivers' outputs of this step (0x464F38 writes them into the controls: the driver object at car + 0x14).
    std::vector<race::CarInput> in(size_t(race_.cars));
    std::array<race::PadRecord, 6> pads;
    for (int i = 0; !drives_ && i < race_.cars; ++i) {
        const u32 D = race_.car(i) + 0x14;
        race::CarInput& c = in[size_t(i)];
        c.computer = true;
        if (ee_.r8(race_.car(i) + car_off(kF + 0x466)) == 1) {
            // The B-spec driver's outputs include pace and passing, while the pad
            // is still read separately for the player's throttle indicator.
            const size_t k = size_t(i);
            pad_frame(race_.pad[k], pads[k].bytes.data());
            c.pad = &pads[k], c.control = 1;
            session_->set_pace_level(k, ee_.r8(D + 0x6D));
            session_->set_bspec_commands(k, F::raw(ee_.r32(D + 0x70)), F::raw(ee_.r32(D + 0x74)), ee_.r8(D + 0x6E) != 0);
            session_->set_shift_factor(k, ee_.r8(D + 0x6F));
        }
        c.steer_angle = F::raw(ee_.r32(D + 0x30)).host();
        c.throttle = F::raw(ee_.r32(D + 0x34)).host();
        c.brake = F::raw(ee_.r32(D + 0x38)).host();
        c.reverse = ee_.r8(D + 0x3E) != 0;
        c.shift_lock = u8(ee_.r16(D + 0x3C));
    }
    if (drives_ && own_) { // our drivers on our session, as a race steps them: their outputs against the program's drivers'
        own_->step(*session_, in);
        for (int i = 0; i < race_.cars; ++i) {
            const u32 D = race_.car(i) + 0x14;
            const sim::ai::Field::Probe p = own_->probe_get(size_t(i));
            // GT4R_WHOLE_DRIVERS=<steps>: every word of the driver objects unequal in the first steps.
            if (const char* n = std::getenv("GT4R_WHOLE_DRIVERS"); n && steps_ < u64(std::atoi(n))) {
                auto line = [&](const char* what, double x, double y) {
                    if (x != y) std::printf("  driver step %llu car %d %s: the program's %.9g, ours %.9g\n", static_cast<unsigned long long>(steps_), i, what, x, y);
                };
                auto f = [&](const char* what, u32 at, F y) { line(what, F::raw(ee_.r32(D + at)).value(), y.value()); };
                auto b = [&](const char* what, u32 at, int y) { line(what, ee_.r8(D + at), u8(y)); };
                line("distance", F::raw(ee_.r32(race_.car(i) + car_off(kF + 0x4A4))).value(), session_->record(size_t(i)).f3e4.value());
                f("corner", 0xB8, p.corner_mult), f("brake skill", 0xBC, p.brake_mult), f("alongside", 0xC0, p.alongside_mult);
                f("v_cur", 0x24, p.v_cur), f("v_next", 0x28, p.v_next), f("blend", 0x2C, p.blend), f("contact", 0x44, p.contact), f("offset", 0x54, p.offset);
                f("gap left", 0x58, p.gap_left), f("gap right", 0x5C, p.gap_right), f("threat gap", 0x60, p.threat_gap), f("threat rate", 0x64, p.threat_rate);
                f("steer", 0x30, p.steer), f("throttle", 0x34, p.throttle), f("brake", 0x38, p.brake);
                b("start flag", 0x1A, p.start_flag), b("state", 0x1B, p.state), b("line", 0x1C, p.line), b("next", 0x1D, p.next), b("mode", 0x1E, p.mode);
                b("next kind", 0x1F, p.next_kind), b("pit", 0x20, p.pit), b("last line", 0x21, p.prev_line), b("status", 0x43, p.status), b("follow", 0x51, p.follow);
                b("stop count", 0x52, p.stop_count), b("threat", 0x53, p.threat), b("chain", 0x6A, p.chain), b("state hold", 0x6B, p.state_hold);
                for (u32 k = 0; k < 8; ++k) b("zone", 0x48 + k, p.zone[k]);
                line("draw", ee_.r16(D + 0x68), p.rand), line("arc ticks", ee_.r16(D + 0x22), p.arc_ticks), line("cooldown", s16(ee_.r16(D + 0x18)), p.cooldown);
            }
            auto note = [&](const char* name, F x, F y) {
                if (x.bits == y.bits) return;
                Stat& st = inputs_[name];
                if (st.off++ == 0) {
                    char t[320];
                    std::snprintf(t, sizeof t, "first at step %llu car %d: the program's %.9g, ours %.9g (mode %u/%d line %u/%d status %d/%d next %u/%d s %.9g/%.9g aim %.9g,%.9g/%.9g,%.9g)",
                                  static_cast<unsigned long long>(steps_), i, x.value(), y.value(), ee_.r8(D + 0x1E), p.mode, ee_.r8(D + 0x1C), p.line,
                                  int(gt3r::s8(ee_.r8(D + 0x43))), p.status, ee_.r8(D + 0x1D), p.next, double(ee_.rf(race_.car(i) + car_off(kF + 0x4A4))), double(p.s),
                                  double(ee_.rf(race_.car(i) + car_off(kF + 0x61C))), double(ee_.rf(race_.car(i) + car_off(kF + 0x620))), p.aim_x.value(), p.aim_y.value());
                    st.first = t;
                }
            };
            note("driver steer", F::raw(ee_.r32(D + 0x30)), p.steer), note("driver throttle", F::raw(ee_.r32(D + 0x34)), p.throttle);
            note("driver brake", F::raw(ee_.r32(D + 0x38)), p.brake);
        }
    } else {
        // (a car's driving line as the program's decision of this step has it: line 4 leaves it out of the others' company)
        session_->step_once(in, [this](size_t i, race::CarInput& input) {
            // 0x464F38 slews the pedal after prep has computed this step's dt.
            // The previous dt can differ when the band is active.
            const u32 D = race_.car(int(i)) + 0x14;
            const u8 mode = ee_.r8(D + 0x1E);
            if (ee_.r8(da(0x623E50)) == 0 && (mode == 1 || mode == 2)) {
                const ex::Car& car = session_->record(i);
                const F cur = car.throttle_pedal, thr = F::raw(ee_.r32(D + 0x34));
                input.throttle = (cur < thr ? std::min(thr, cur + car.dt) : std::max(thr, cur - car.dt)).host();
            }
            sim::Extra x = session_->gt4_record(i);
            x.near.driver_line = ee_.r8(D + 0x1C);
            session_->load_state(i, ex::Car(session_->record(i)), x);
        });
    }
    flow_.step(session_->cars());
    for (size_t i = 0; i < flow_.car_count(); ++i) {
        session_->set_crossings(i, flow_.car(i).counter);
        session_->set_back_crossings(i, flow_.car(i).back);
        session_->set_rank(i, flow_.place(i));
    }
    ++steps_;
    bool clean = true;
    for (int i = 0; i < race_.cars; ++i) {
        if (only_ >= 0 && only_ != i) continue;
        sim::Record theirs;
        theirs.car = session_->record(size_t(i));
        theirs.x = session_->gt4_record(size_t(i));
        load(theirs, read_image(ee_, race_.car(i)));
        theirs.car.time_scale = F::raw(applied_scale_[size_t(i)]);
        sim::Record mine;
        mine.car = session_->record(size_t(i));
        mine.x = session_->gt4_record(size_t(i));
        mine.x.start.x614 = u32(flow_.car(size_t(i)).base_ms);
        const bool moods = mine.x.wear.category == 1; // (car +0x788 .. +0x78F: a category 1 car's mood state, other cars' own state)
        for (const Slot& s : slots()) {
            if (moods ? s.name.rfind("hybrid.", 0) == 0 || s.name.rfind("motors.", 0) == 0 : s.name.rfind("phases.special", 0) == 0) continue;
            // (a category 3 car's heartbeat there, 0x355868, is kept by the sound)
            if (mine.x.wear.category == 3 && s.name.rfind("hybrid.", 0) == 0) continue;
            // (a three-wheeler's fourth wheel: no wheel)
            if (s.name.size() > 3 && s.name.ends_with("[3]") && session_->wheel_layout(size_t(i)).count < 4 && (s.name.rfind("w.", 0) == 0 || s.name.rfind("g.", 0) == 0)) continue;
            // (the aids' copy of the fuel is made anew at each step's start; the fuel itself is compared)
            if (s.name == "aids.fuel") continue;
            const u8* a = reinterpret_cast<const u8*>(&theirs) + s.member;
            const u8* b = reinterpret_cast<const u8*>(&mine) + s.member;
            if (std::memcmp(a, b, s.size) == 0) continue;
            // (the online public test's flaps follow the console's clock)
            const bool known = outside(s.name) || (s.name == "x535" && ((*a ^ *b) & ~0xEF) == 0) || (online_ && (s.name.rfind("w.flap", 0) == 0 || s.name.rfind("prev.flap", 0) == 0)) || (steps_ == 1 && s.name == "near.course_rate");
            if (known && !std::getenv("GT4R_WHOLE_ALL")) continue;
            clean = clean && known;
            double x = 0, y = 0;
            if (s.real) {
                F fa, fb;
                std::memcpy(&fa, a, 4), std::memcpy(&fb, b, 4);
                x = fa.host(), y = fb.host();
            } else {
                u32 ua = 0, ub = 0;
                std::memcpy(&ua, a, std::min<u32>(s.size, 4)), std::memcpy(&ub, b, std::min<u32>(s.size, 4));
                x = ua, y = ub;
            }
            note(s.name, i, x, y, s.real);
            if (const char* show = std::getenv("GT4R_WHOLE_SHOW"); show && s.name == show) // (that field, every step it differs)
                std::printf("  %s step %llu car %d: the program's %.9g, ours %.9g\n", show, static_cast<unsigned long long>(steps_), i, x, y);
        }
        if (online_) {
            const F a = F::raw(ee_.r32(race_.car(i) + kFollowValue)), b = mine.x.input.follow_value;
            if (a.bits != b.bits) clean = false, note("input.follow_value", i, a.host(), b.host(), true);
        }
        compare_body(ee_, race_.cond + cond_off(0xDA6C), i, ee_.r32(race_.runway + 0x84), session_->body(size_t(i)), [&](const std::string& n, double x, double y) {
            if (outside("body." + n)) return;
            clean = false, note("body." + n, i, x, y, true);
        });
        walls_met_ += session_->body(size_t(i)).wall_hit != 0, cars_met_ += session_->body(size_t(i)).car_hit != 0;
        bool air = false, turned = false;
        for (int w = 0; w < 4; ++w) air = air || mine.car.w[size_t(w)].load.bits == 0;
        turned = std::fabs(mine.car.lat_speed.host()) > std::fabs(mine.car.speed.host());
        air_ += air, turned_ += turned, still_ += std::fabs(mine.car.speed.host()) < 0.5f, pit_ += mine.car.hold != 0;
    }
    for (int i = 0; i < race_.cars; ++i) ++surfaces_[session_->record(size_t(i)).w[0].surface];
    clean_ += clean;
}

void WholeStep::note(const std::string& name, int car, double x, double y, bool real) {
    Stat& st = fields_[name];
    if (st.off++ == 0) {
        char t[160];
        std::snprintf(t, sizeof t, "first at step %llu car %d: the program's %.9g, ours %.9g", static_cast<unsigned long long>(steps_), car, x, y);
        st.first = t;
    }
    const double d = std::fabs(x - y), rel = real ? d / std::max(std::fabs(x), 1e-6) : d;
    if (rel < st.worst) return;
    st.worst = rel;
    char t[160];
    std::snprintf(t, sizeof t, "the program's %.9g, ours %.9g (car %d, step %llu)", x, y, car, static_cast<unsigned long long>(steps_));
    st.example = t;
}

void WholeStep::print() const {
    std::printf("  seen (cars x steps): walls met %llu, cars met %llu, a wheel without load %llu, sideways %llu, standing %llu, in a pit hold %llu; surfaces",
                static_cast<unsigned long long>(walls_met_), static_cast<unsigned long long>(cars_met_), static_cast<unsigned long long>(air_),
                static_cast<unsigned long long>(turned_), static_cast<unsigned long long>(still_), static_cast<unsigned long long>(pit_));
    for (const auto& [k, n] : surfaces_) std::printf(" %d:%llu", k, static_cast<unsigned long long>(n));
    std::printf("\n");
    std::printf("  whole step from the program's state  %llu steps, %llu with every placed field equal\n", static_cast<unsigned long long>(steps_),
                static_cast<unsigned long long>(clean_));
    for (const auto& [n, s] : inputs_)
        std::printf("      %-28s differs in %llu: %s\n", n.c_str(), static_cast<unsigned long long>(s.off), s.first.c_str());
    for (const auto& [n, s] : fields_)
        std::printf("      %-28s differs in %llu, most by %.3g: %s; %s\n", n.c_str(), static_cast<unsigned long long>(s.off), s.worst, s.example.c_str(), s.first.c_str());
}

} // namespace gt4r::diff
