// Our session beside the program's run of a demonstration (floats.h OursBeside): from the program's set-up (every car's
// record and collision body, the random register, the start's hold), fed the same pad records, the driving line's
// heading the program's active steering read and the computer drivers' outputs of the program's run, compared with the
// program's car 0 after every step.

#include "floats.h"
#include "collide_check.h"
#include "orig.h"
#include "taps.h"

#include "gt4r/sim/car_layout.h"

#include "gt4r/formats/course/course_file.h"
#include "gt4r/race/race_start.h"
#include "gt4r/race/start_rule.h"
#include "gt4r/formats/db/race_events.h"
#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/ai/grid.h"
#include "gt4r/formats/course/runway_gtrw.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/rules_body.h"
#include "gt4r/sim/session.h"

#include <cmath>
#include <cstring>

namespace gt4r::diff {

namespace {

using gt3r::ee::F;
namespace ex = gt3r::sim::exact;

constexpr Co kCfg{0xF818};                // the conductor's configuration (CFG)
constexpr Pa kRandom{0x874D50};          // the program's shared random stream
constexpr Pa kAfterLineHeading{0x3491AC}; // 0x4649F0's return into the steering 0x348850 ($s1 = F, f0 the heading)

// (as states.cpp reads them)
ex::Aids read_aids(Ee& ee, u32 at) {
    ex::Aids a;
    auto f = [&](u32 o) { return F::raw(ee.r32(at + o)); };
    a.a_gain = f(0x00), a.a_thr = f(0x04), a.d_gain = f(0x08), a.c_gain = f(0x10), a.c_thr = f(0x14), a.e_gain = f(0x18);
    a.tcs_gain = f(0x20), a.tcs_lat_a = f(0x24), a.tcs_lat_b = f(0x28), a.tcs_scale = f(0x2C);
    for (u32 k = 0; k < 2; ++k) {
        a.a_wheels[k] = ee.r8(at + 0x0C + k), a.d_wheels[k] = ee.r8(at + 0x0E + k);
        a.c_wheels[k] = ee.r8(at + 0x1C + k), a.e_wheels[k] = ee.r8(at + 0x1E + k);
    }
    for (u32 k = 0; k < 4; ++k) a.on[k] = ee.r8(at + 0x30 + k);
    return a;
}

} // namespace

struct OursBeside::Impl {
    Disc& disc;
    OrigRace* o = nullptr;
    std::unique_ptr<sim::Program> program;
    std::unique_ptr<sim::Session> session;
    std::unique_ptr<sim::ai::Field> field; // (our own set-up: our drivers beside the program's)
    int field_prints = 0;
    std::map<u32, F> heading;
    race::PadRecord pad, idle;
    bool rolling0 = false, released = false;
    explicit Impl(Disc& d) : disc(d) {}
};

OursBeside::OursBeside(Disc& disc) : impl_(std::make_unique<Impl>(disc)) {}
OursBeside::~OursBeside() = default;

void OursBeside::load_all(Ee& ee, int first) {
    Impl& m = *impl_;
    OrigRace& o = *m.o;
    // Every car's record and collision body as the program's set-up left them.
    const u32 walls = ee.r32(o.runway + 0x84), manager = o.cond + cond_off(0xDA6C);
    for (int i = first; i < o.cars; ++i) {
        sim::Record r;
        r.car = m.session->record(size_t(i));
        r.x = m.session->gt4_record(size_t(i));
        r.layout = m.session->wheel_layout(size_t(i));
        load(r, read_image(ee, o.car(i)));
        m.session->load_state(size_t(i), r.car, r.x);
        load_body(ee, manager, i, walls, m.session->body(size_t(i)));
    }
    if (first == 0) m.session->set_random_state(ee.r32(kRandom));
}

bool OursBeside::begin(Ee& ee, OrigRace& o, db::SpecDb& sdb, const std::string& course, int hold, bool license) {
    Impl& m = *impl_;
    m.o = &o;
    try {
        m.program = std::make_unique<sim::Program>(sim::Program::load(m.disc));
        const gt3r::Volume::Entry* file = m.disc.volume().find("crs/" + course);
        if (!file) return error = "no course file " + course, false;
        const Bytes data = m.disc.volume().read(*file);
        const course::CourseFile parsed = course::CourseFile::parse(data);
        std::optional<course::Runway> road = course::course_road(parsed, data);
        if (!road) return error = "the course has no road", false;
        std::vector<sim::Entry> entries(size_t(o.cars));
        for (int i = 0; i < o.cars; ++i) {
            const u32 en = o.entries[size_t(i)];
            const EntryLayout E = entry_layout();
            ee.read_bytes(en + E.equipment, entries[size_t(i)].equipment.bytes.data(), sim::Equipment::kSize);
            entries[size_t(i)].grid_place = E.narrow ? int(s16(ee.r16(en + E.start))) : int(ee.r32(en + E.start));
            entries[size_t(i)].automatic = ee.r8(en + E.pedal) == 0;
            entries[size_t(i)].asm_on = ee.r8(en + E.aids) != 0;
            entries[size_t(i)].tcs_on = ee.r8(en + E.aids + E.aid_stride) != 0;
            // With our own grid, put_start sets the initial speed. The pace limit below can be nonzero even
            // for a standing start behind a pace car (B-5, B-10 and B-15).
            if (own && license) continue;
            // (the rolling start's pace, 0x3F7880: the race's speed CFG +0x6E km/h; without one, CFG +0x4E when the
            // conductor's virtual 6 answers (a license test's does), else the place's byte K +0xF866 + i; the session takes
            // it from the entries)
            u32 kmh = ee.r8(o.cond + kCfg + 0x6E);
            if (kmh == 0) {
                const u32 vt = ee.r32(o.cond + kCondVtable), slot = vt + 8 * 6;
                const bool v6 = ee.call(ee.r32(slot + 4), {Arg::ptr(o.cond + u32(s32(s16(ee.r16(slot)))))}, 1'000'000).v0.lo != 0;
                kmh = v6 ? ee.r8(o.cond + kCfg + 0x4E) : ee.r8(o.cond + cond_off(0xF866) + ee.r8(o.car(i) + car_off(kF + 0x440)));
            }
            entries[size_t(i)].start_speed = float(kmh) / 3.6f;
        }
        if (own) {
            std::vector<u8> row(151);
            ee.read_bytes(ee.r32(o.info + 0x70), row.data(), u32(row.size()));
            const race::Conductor c = ee.r32(o.cond + kCondVtable) == pa(0x685F50) ? race::Conductor::Training : race::Conductor::License;
            race::StartCourse starts(*road, parsed.section(data, course::kSlotRunway), race::course_start(sdb, course).way);
            const race::StartRace& race = starts.set_race(c, row, int(gt3r::s8(ee.r8(o.cond + kCfg + 0x21))));
            if (const std::optional<course::AiData> ad = sim::ai::Field::read(m.disc, course)) starts.add_lines(*ad, sim::ai::Tables::load(*m.program));
            for (int i = 0; i < o.cars; ++i) {
                sim::Entry& e = entries[size_t(i)];
                const u32 en = o.entries[size_t(i)];
                if (license && e.grid_place < 0) e.grid_place = i;
                const race::PlannedStart p = race::plan_start(race, size_t(i), e.grid_place);
                if (license) race::put_start(e, race, p, i == 0, e.grid_place, *m.program);
                else e.line_start = p.line, e.place = p.place;
                const EntryLayout E = entry_layout();
                e.wheel_aid = ee.r8(en + E.aids + 2 * E.aid_stride) != 0, e.driver = ee.r8(en + E.driver), e.control = i > 0 ? 2 : 0;
                e.condition.emplace();
                ee.read_bytes(en + E.condition, e.condition->data(), 0x20);
            }
            sim::Session::Options so;
            so.hold_steps = 0;
            if (license) so.rules = race::event_rule_block(row);
            m.session = std::make_unique<sim::Session>(sdb, *m.program, std::make_shared<const course::Runway>(*road), entries, sim::course_row(sdb, course), &so);
            for (int i = 0; i < o.cars; ++i)
                m.session->set_crossings(size_t(i), race::planned_crossings(race, race::plan_start(race, size_t(i), entries[size_t(i)].grid_place), m.session->cars()[size_t(i)].course_v));
            if (const std::optional<course::AiData> ad = sim::ai::Field::read(m.disc, course)) {
                std::vector<size_t> cars(size_t(o.cars));
                for (size_t i = 0; i < cars.size(); ++i) cars[i] = i;
                sim::ai::Pace pace;
                gt3r::Volume* vol = &m.disc.volume();
                const db::RaceEvents events(sdb, [vol](const std::string& p) -> std::optional<Bytes> {
                    const gt3r::Volume::Entry* f = vol->find(p);
                    return f ? std::optional<Bytes>(vol->read(*f)) : std::nullopt;
                });
                for (const std::string& l : events.labels())
                    if (const auto ev = events.event(l); ev && ev->bytes == row) {
                        pace = sim::ai::pace_for(*ev);
                        break;
                    }
                pace.random_spread = false;
                pace.solo = c == race::Conductor::License;
                m.field = std::make_unique<sim::ai::Field>(*m.session, *ad, *m.program, cars, pace);
                m.field->set_shadow(0);
                if (std::getenv("GT4R_FLOATS_DRIVER"))
                    for (size_t i = 0; i < cars.size(); ++i) {
                        const u32 pb = ee.r32(o.cond + cond_off(0x10024) + 4 * u32(i));
                        std::printf("  driver %zu's block:", i);
                        for (u32 k = 0; k < 0xD4; k += 4) std::printf(" %02X:%g", k, double(ee.rf(pb + k)));
                        const sim::ai::Params& q = m.field->params(i);
                        std::printf("\n  ours: corner scale %g offset %g bonus %g brake %g throttle %g yaw %g look %g %g %g weight %g downforce %g aero %g grip %g %g %g\n", double(q.corner_scale.host()),
                                    double(q.corner_offset.host()), double(q.corner_bonus.host()), double(q.brake.host()), double(q.throttle.host()), double(q.yaw_gain.host()),
                                    double(q.look_min.host()), double(q.look_max.host()), double(q.look_speed.host()), double(q.front_weight.host()), double(q.downforce.host()),
                                    double(q.aero_bonus.host()), double(q.grip[0].host()), double(q.grip[1].host()), double(q.grip[2].host()));
                        const u32 D = o.car(int(i)); // (its driver part: car_off(kDriver + ..))
                        std::printf("  program D: B8 %g BC %g C0 %g 70 %g 74 %g  ours corner %g brake %g\n", double(ee.rf(D + car_off(sim::layout::kDriver + 0xB8))), double(ee.rf(D + car_off(sim::layout::kDriver + 0xBC))), double(ee.rf(D + car_off(sim::layout::kDriver + 0xC0))), double(ee.rf(D + car_off(sim::layout::kDriver + 0x70))),
                                    double(ee.rf(D + car_off(sim::layout::kDriver + 0x74))), double(m.field->probe_get(i).corner_mult.host()), double(m.field->probe_get(i).brake_mult.host()));
                    }
                for (size_t i = 0; i < cars.size(); ++i) {
                    m.field->start_line(i, race::first_line(race, race::plan_start(race, i, entries[i].grid_place), i == 0, entries[i].grid_place, *m.program));
                    if (m.session->cars()[i].rolling) m.field->hold_rolling(i);
                }
            }
        } else
        m.session = std::make_unique<sim::Session>(sdb, *m.program, std::make_shared<const course::Runway>(std::move(*road)), entries);
    } catch (const std::exception& e) {
        return error = std::string("our session: ") + e.what(), false;
    }
    // The course's kind as the program's conductor has it (K +0xCBDD).
    m.session->set_course_kind(*m.program, ee.r8(o.cond + cond_off(0xCBDD)));
    if (std::getenv("GT4R_FLOATS_BUMPS")) {
        const sim::rules::BumpTables mine = sim::rules::bump_tables(std::as_const(*m.program), ee.r8(o.cond + cond_off(0xCBDD)));
        const sim::rules::BumpTables theirs = sim::rules::bump_tables([&](u32 a) { return ee.r32(a); }, [&](u32 a) { return ee.r8(a); });
        for (int s = 0; s < 24; ++s)
            if (mine.amp[size_t(s)].bits != theirs.amp[size_t(s)].bits || mine.freq[size_t(s)].bits != theirs.freq[size_t(s)].bits ||
                mine.scaled[size_t(s)] != theirs.scaled[size_t(s)] || mine.mode[size_t(s)] != theirs.mode[size_t(s)])
                std::printf("  bump row %d: ours %08X %08X %u %u program %08X %08X %u %u\n", s, mine.amp[size_t(s)].bits, mine.freq[size_t(s)].bits,
                            mine.scaled[size_t(s)], mine.mode[size_t(s)], theirs.amp[size_t(s)].bits, theirs.freq[size_t(s)].bits, theirs.scaled[size_t(s)],
                            theirs.mode[size_t(s)]);
    }
    // The race's class grips as the program's conductor has them (CFG +0x18 .. +0x1B).
    std::array<gt3r::s8, 4> grip_bytes;
    for (u32 k = 0; k < 4; ++k) grip_bytes[k] = gt3r::s8(ee.r8(o.cond + kCfg + 0x18 + k));
    m.session->set_class_grip(grip_bytes);
    // A computer's car: its driver's aid block and grip by tire class (the driver's parameter block, conductor + 0x10024 + 4 i).
    // (the player's too: while its driver drives it in its rolling start, 0x3F7828 reads the block)
    for (int i = 0; i < o.cars; ++i) {
        const u32 pb = ee.r32(o.cond + cond_off(0x10024) + 4 * u32(i));
        if (!pb) continue;
        std::array<F, 3> grip;
        for (u32 k = 0; k < 3; ++k) grip[k] = F::raw(ee.r32(pb + 0xA8 + 4 * k));
        m.session->set_driver_aids(size_t(i), read_aids(ee, pb + 0x24), grip);
    }
    if (!own) load_all(ee);
    else {
        compare(ee, "start");
        m.session->set_random_state(ee.r32(kRandom));
    }
    // (the program counts the race information's +0xBC down before its step and holds while it is not 0; the session
    // holds while its count is not 0 and counts it down after)
    if (hold > 1) m.session->set_countdown(u32(hold - 1));
    Impl* mp = &m;
    // The player's car let go from its rolling start in the program's step (0x345228, at its crossing): ours after its step.
    const u32 car0 = o.car(0);
    ee.add_probe(pa(0x345228), [mp, car0](Ee& e) {
        if (e.g32(4) == car0) mp->released = true;
    });
    ee.add_probe(kAfterLineHeading, [mp](Ee& e) { mp->heading[e.g32(17) - kF] = F::raw(e.fpr[0]); });
    return true;
}

// Every placed field of every car that differs.
int OursBeside::compare(Ee& ee, const char* what) {
    Impl& m = *impl_;
    int n = 0;
    for (int i = 0; i < m.o->cars; ++i) {
        sim::Record theirs, mine;
        theirs.car = mine.car = m.session->record(size_t(i));
        theirs.x = mine.x = m.session->gt4_record(size_t(i));
        theirs.layout = mine.layout = m.session->wheel_layout(size_t(i));
        load(theirs, read_image(ee, m.o->car(i)));
        for (const Slot& sl : slots()) {
            const u8* a = reinterpret_cast<const u8*>(&theirs) + sl.member;
            const u8* b = reinterpret_cast<const u8*>(&mine) + sl.member;
            if (std::memcmp(a, b, sl.size) == 0) continue;
            u32 x = 0, y = 0;
            std::memcpy(&x, a, std::min<u32>(sl.size, 4)), std::memcpy(&y, b, std::min<u32>(sl.size, 4));
            std::printf("  ours %s car %d: %s program %08X ours %08X (%g %g)\n", what, i, sl.name.c_str(), x, y, double(F::raw(x).host()), double(F::raw(y).host()));
            ++n;
        }
    }
    return n;
}

void OursBeside::before_step(gt3r::diff::Ee& ee) {
    impl_->heading.clear();
    impl_->rolling0 = ee.r8(impl_->o->car(0) + car_off(kF + 0x467)) == 1;
    if (resync) load_all(ee);
    else if (pin_others) load_all(ee, 1);
    // The rubber band's step lengths as the program's last step left them (F +0x444; the pace car's).
    for (int i = 0; i < impl_->o->cars; ++i) impl_->session->set_time_scale_raw(size_t(i), ee.r32(impl_->o->car(i) + car_off(kF + 0x444)));
    // This check runs the car step only. Give it the preceding lap pass's crossings
    // and places (0x358608), as the app does after RaceFlow advances.
    for (int i = 0; i < impl_->o->cars; ++i) {
        const u32 car = impl_->o->car(i);
        impl_->session->set_crossings(size_t(i), int(s16(ee.r16(car + car_off(kF + 0x4AC)))));
        impl_->session->set_rank(size_t(i), gt3r::s8(ee.r8(car + car_off(kF + 0x4AF))));
        impl_->session->set_back_crossings(size_t(i), ee.r8(car + car_off(kF + 0x4B0)));
    }
}

void OursBeside::step(Ee& ee, const u8* record) {
    Impl& m = *impl_;
    OrigRace& o = *m.o;
    std::copy(record, record + 0x20, m.pad.bytes.begin());
    std::vector<race::CarInput> in(size_t(o.cars));
    // A computer driver's outputs of this step (0x464F38 into its driver object), the pedal slewed by the step in its
    // modes 1 and 2 (as states.cpp).
    auto computer = [&](int i, race::CarInput& c) {
        const u32 D = o.car(i); // (its driver part: car_off(kDriver + ..))
        c.steer_angle = F::raw(ee.r32(D + car_off(sim::layout::kDriver + 0x30))).host();
        F thr = F::raw(ee.r32(D + car_off(sim::layout::kDriver + 0x34)));
        const u8 mode = ee.r8(D + car_off(sim::layout::kDriver + 0x1E));
        if (ee.r8(da(0x623E50)) == 0 && (mode == 1 || mode == 2)) {
            const ex::Car& car = m.session->record(size_t(i));
            const F cur = car.throttle_pedal;
            if (cur < thr) {
                const F n = cur + car.dt;
                thr = thr < n ? thr : n;
            } else {
                const F n = cur - car.dt;
                thr = n < thr ? thr : n;
            }
        }
        c.throttle = thr.host();
        c.brake = F::raw(ee.r32(D + car_off(sim::layout::kDriver + 0x38))).host();
        c.reverse = ee.r8(D + car_off(sim::layout::kDriver + 0x3E)) != 0;
        c.shift_lock = u8(ee.r16(D + car_off(sim::layout::kDriver + 0x3C)));
    };
    for (int i = 0; i < o.cars; ++i) {
        race::CarInput& c = in[size_t(i)];
        if (const auto h = m.heading.find(o.car(i)); h != m.heading.end()) m.session->set_line_heading(size_t(i), h->second);
        if (i == 0) {
            c.pad = &m.pad;
            // (held in its rolling start, driver kind 1 before the step: its computer driver's outputs drive it)
            if (m.rolling0) computer(i, c);
            continue;
        }
        if (ee.r8(o.car(i) + car_off(kF + 0x466)) == 0) {
            c.pad = &m.idle;
            continue;
        }
        c.computer = true;
        computer(i, c);
    }
    // (our own drivers on our own cars: the player's while its driver drives it, listed where they part)
    // (GT4R_FLOATS_FREE=1: ours alone, as the race screen runs it: our drivers in our session's step)
    if (m.field && std::getenv("GT4R_FLOATS_FREE")) {
        pin_others = false;
        std::vector<race::CarInput> own_in(in.size());
        own_in[0].pad = &m.pad;
        m.field->step(*m.session, own_in, -1, m.session->countdown());
    } else {
    bool rolling_before = false;
    const bool held = m.session->countdown() > 0;
    if (m.field) {
        const bool before = m.session->cars()[0].rolling;
        m.field->begin_step();
        rolling_before = before;
    }
    if (m.field && steps > 0) m.field->apply_time_scales(*m.session);
    m.session->step_once(in, [&](size_t car, race::CarInput& out) {
        if (!m.field) return;
        race::CarInput unused;
        m.field->decide_car(car, unused);
        (void)out;
        if ((car > 0 ? steps >= 479 : rolling_before) && m.field_prints < 20) {
            const u32 D = o.car(int(car)); // (its driver part: car_off(kDriver + ..))
            const sim::ai::Field::Probe p = m.field->probe_get(car);
            const u32 a[3] = {ee.r32(D + car_off(sim::layout::kDriver + 0x30)), ee.r32(D + car_off(sim::layout::kDriver + 0x34)), ee.r32(D + car_off(sim::layout::kDriver + 0x38))}, b[3] = {p.steer.bits, p.throttle.bits, p.brake.bits};
            if (std::getenv("GT4R_FLOATS_DRIVER") || a[0] != b[0] || a[1] != b[1] || a[2] != b[2]) {
                ++m.field_prints;
                std::printf("  driver %zu step %d: steer %08X %08X (%g %g) throttle %08X %08X brake %08X %08X; next %u %d mode %u %d look.. line %u %d prev %u %d blend %08X %08X off %08X %08X vcur %08X %08X vnext %08X %08X aim %08X %08X / %08X %08X\n", car, steps, a[0], b[0],
                            double(F::raw(a[0]).host()), double(p.steer.host()), a[1], b[1], a[2], b[2], ee.r8(D + car_off(sim::layout::kDriver + 0x1D)), p.next, ee.r8(D + car_off(sim::layout::kDriver + 0x1E)), p.mode, ee.r8(D + car_off(sim::layout::kDriver + 0x1C)), p.line,
                            ee.r8(D + car_off(sim::layout::kDriver + 0x21)), p.prev_line, ee.r32(D + car_off(sim::layout::kDriver + 0x2C)), p.blend.bits, ee.r32(D + car_off(sim::layout::kDriver + 0x54)), p.offset.bits, ee.r32(D + car_off(sim::layout::kDriver + 0x24)), p.v_cur.bits, ee.r32(D + car_off(sim::layout::kDriver + 0x28)), p.v_next.bits,
                            ee.r32(o.car(int(car)) + car_off(kF + 0x61C)), p.aim_x.bits, ee.r32(o.car(int(car)) + car_off(kF + 0x620)), p.aim_y.bits);
            }
        }
    });
    if (m.field && !held) m.field->end_step();
    }
    if (m.released) {
        if (m.field) m.field->release_rolling(0);
        m.session->release_start(0), m.released = false;
    }
    // Car 0 against the program's: its place (F +0 .. +8) and velocity.
    const ex::Car& c = m.session->record(0);
    const u32 F0 = o.car(0) + car_off(kF); // (x, y, z: v1.01's and every release's three words in a row)
    const double dx = double(c.pos.x.host()) - ee.rf(F0), dy = double(c.pos.y.host()) - ee.rf(F0 + 4), dz = double(c.pos.z.host()) - ee.rf(F0 + 8);
    const double d = std::sqrt(dx * dx + dy * dy + dz * dz);
    const bool same = c.pos.x.bits == ee.r32(F0) && c.pos.y.bits == ee.r32(F0 + 4) && c.pos.z.bits == ee.r32(F0 + 8);
    // The placed fields of every car that differ (from the first step any does, for `list_steps` steps).
    const char* list_from = std::getenv("GT4R_FLOATS_LIST_FROM");
    if (list_steps > 0 && (!list_from || steps >= std::atoi(list_from)) && (first_fields_step >= 0 ? steps < first_fields_step + list_steps : true)) {
        for (int i = 0; i < o.cars; ++i) {
            sim::Record theirs, mine;
            theirs.car = mine.car = m.session->record(size_t(i));
            theirs.x = mine.x = m.session->gt4_record(size_t(i));
            theirs.layout = mine.layout = m.session->wheel_layout(size_t(i));
            load(theirs, read_image(ee, o.car(i)));
            for (const Slot& sl : slots()) {
                const u8* a = reinterpret_cast<const u8*>(&theirs) + sl.member;
                const u8* b = reinterpret_cast<const u8*>(&mine) + sl.member;
                if (std::memcmp(a, b, sl.size) == 0) continue;
                if (first_fields_step < 0) first_fields_step = steps;
                u32 x = 0, y = 0;
                std::memcpy(&x, a, std::min<u32>(sl.size, 4)), std::memcpy(&y, b, std::min<u32>(sl.size, 4));
                std::printf("  ours step %d car %d: %s program %08X ours %08X\n", steps, i, sl.name.c_str(), x, y);
            }
        }
    }
    if (!same && first_bits < 0) first_bits = steps;
    last_distance = d;
    worst = std::max(worst, d);
    if (first_apart < 0 && d > 0.001) first_apart = steps;
    ++steps;
}

} // namespace gt4r::diff
