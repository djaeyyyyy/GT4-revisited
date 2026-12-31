// The GT4ESNAP codec and the capture/install access of the objects it mirrors (docs/formats/suspend.md). Every field
// is written readably and fixed-width little-endian; nothing is a copy of object memory. The sections sit in the GSNP
// payload in a fixed order, each with its own schema version, so a reader validates structure before content.

#include "gt4r/sim/suspend_snapshot.h"

#include "gt4r/sim/suspend_chunks.h"
#include "sim/exact/car_fields.h"

#include <algorithm>
#include <cstring>

namespace gt4r::sim::suspend {

namespace xs = gt3r::sim::exact::suspend;
using gt3r::ee::F;

namespace {

[[noreturn]] void fail(const char* message) { throw gt3r::FormatError(std::string("GT4ESNAP: ") + message); }
void need(bool ok, const char* message) {
    if (!ok) fail(message);
}

void boolean(xs::Writer& w, bool v) { w.u8v(v ? 1 : 0); }
bool boolean(xs::Reader& r) {
    const u8 v = r.u8v();
    need(v <= 1, "boolean out of range");
    return v != 0;
}
void fw(xs::Writer& w, F v) { w.u32v(v.bits); }
F fr(xs::Reader& r) { return F::raw(r.u32v()); }
void flw(xs::Writer& w, float v) {
    u32 bits = 0;
    static_assert(sizeof bits == sizeof v);
    std::memcpy(&bits, &v, 4);
    w.u32v(bits);
}
float flr(xs::Reader& r) {
    const u32 bits = r.u32v();
    float v = 0;
    std::memcpy(&v, &bits, 4);
    return v;
}

// ---- the car records -------------------------------------------------------------------------------------------

// The engine mirror of the record, sparse by its field schema (the pattern of the engine's own exact snapshot).
void write_car_sparse(xs::Writer& w, const gt3r::sim::exact::Car& c) {
    const auto& schema = gt3r::sim::exact::car_field_schema();
    w.u32v(u32(schema.size()));
    for (const gt3r::sim::exact::CarFieldSchema& x : schema) {
        u64 bits = 0;
        need(gt3r::sim::exact::car_field_read(c, x.ordinal, &bits), "car schema ordinal missing");
        w.u16v(x.ordinal);
        w.u8v(u32(x.type));
        w.u8v(x.width);
        w.u32v(0);
        for (unsigned k = 0; k < x.width; ++k) w.u8v(u32((bits >> (8 * k)) & 0xff));
    }
}
void read_car_sparse(xs::Reader& r, gt3r::sim::exact::Car& c) {
    const auto& schema = gt3r::sim::exact::car_field_schema();
    const u32 count = r.u32v();
    need(count == schema.size(), "car sparse field count mismatch");
    u32 last = 0;
    for (u32 k = 0; k < count; ++k) {
        const u16 ordinal = r.u16v();
        const u8 type = r.u8v();
        const u8 width = r.u8v();
        need(r.u32v() == 0, "car sparse reserved word nonzero");
        need(k == 0 || ordinal > last, "car sparse ordinals not ascending");
        last = ordinal;
        need(ordinal < schema.size(), "car sparse ordinal out of range");
        const gt3r::sim::exact::CarFieldSchema& x = schema[ordinal];
        need(type == u8(x.type) && width == x.width, "car sparse field type mismatch");
        u64 bits = 0;
        for (unsigned j = 0; j < width; ++j) bits |= u64(r.u8v()) << (8 * j);
        need(gt3r::sim::exact::car_field_write(c, ordinal, bits), "car sparse write failed");
    }
}

// Gran Turismo 4's own part of the record (sim/record.h's Extra), positional in the schema's visitation order: the
// same template writes and reads, so the two cannot disagree. Widths come from the member types; a schema change is a
// format change, pinned by the digest test (tests/test_suspend_format.cpp).
template <class T> void member_write(xs::Writer& w, const T& v) {
    if constexpr (std::is_same_v<T, F>) w.u32v(v.bits);
    else if constexpr (std::is_same_v<T, float>) flw(w, v);
    else if constexpr (std::is_same_v<T, bool>) w.u8v(v ? 1 : 0);
    else if constexpr (sizeof(T) == 1) w.u8v(u32(static_cast<u8>(v)));
    else if constexpr (sizeof(T) == 2) w.u16v(u32(static_cast<u16>(v)));
    else if constexpr (sizeof(T) == 4) w.u32v(static_cast<u32>(v));
    else if constexpr (sizeof(T) == 8) w.u64v(static_cast<u64>(v));
    else static_assert(sizeof(T) == 0, "unhandled Extra member type");
}
template <class T> void member_read(xs::Reader& r, T& v) {
    if constexpr (std::is_same_v<T, F>) v = F::raw(r.u32v());
    else if constexpr (std::is_same_v<T, float>) v = flr(r);
    else if constexpr (std::is_same_v<T, bool>) {
        const u8 x = r.u8v();
        need(x <= 1, "boolean member out of range");
        v = x != 0;
    } else if constexpr (sizeof(T) == 1) v = static_cast<T>(r.u8v());
    else if constexpr (sizeof(T) == 2) v = static_cast<T>(r.u16v());
    else if constexpr (sizeof(T) == 4) v = static_cast<T>(r.u32v());
    else if constexpr (sizeof(T) == 8) v = static_cast<T>(r.u64v());
    else static_assert(sizeof(T) == 0, "unhandled Extra member type");
}

struct ExtraWriteVisitor {
    xs::Writer& w;
    template <class T> void operator()(const char*, int, layout::Block, u32, const T& member) const { member_write(w, member); }
};
struct ExtraReadVisitor {
    xs::Reader& r;
    template <class T> void operator()(const char*, int, layout::Block, u32, T& member) const { member_read(r, member); }
};

void write_view(xs::Writer& w, const rules::ViewState& v) {
    fw(w, v.heading), fw(w, v.heading_rate), fw(w, v.heading_acc), fw(w, v.pitch), fw(w, v.pitch_rate);
    fw(w, v.sway_pitch_rate), fw(w, v.sway_pitch), fw(w, v.jolt_forward), fw(w, v.jolt_side), w.u32v(v.jolt);
    fw(w, v.sway_roll_rate), fw(w, v.sway_roll);
}
rules::ViewState read_view(xs::Reader& r) {
    rules::ViewState v;
    v.heading = fr(r), v.heading_rate = fr(r), v.heading_acc = fr(r), v.pitch = fr(r), v.pitch_rate = fr(r);
    v.sway_pitch_rate = fr(r), v.sway_pitch = fr(r), v.jolt_forward = fr(r), v.jolt_side = fr(r), v.jolt = r.u32v();
    v.sway_roll_rate = fr(r), v.sway_roll = fr(r);
    return v;
}

// Extra whole: the schema's fields, then what it does not reach (the camera follower's and the pad's state in the
// conductor's blocks, the steering force's record).
void write_extra(xs::Writer& w, const sim::Extra& x) {
    extra_fields(const_cast<sim::Extra&>(x), ExtraWriteVisitor{w});
    write_view(w, x.feel.view);
    w.u8v(x.feel.pad[0]), w.u8v(x.feel.pad[1]);
    w.u8v(x.force.out);
    for (u8 v : x.force.wheel) w.u8v(v);
    fw(w, x.force.scaled);
}
void read_extra(xs::Reader& r, sim::Extra& x) {
    extra_fields(x, ExtraReadVisitor{r});
    x.feel.view = read_view(r);
    x.feel.pad[0] = r.u8v(), x.feel.pad[1] = r.u8v();
    x.force.out = r.u8v();
    for (u8& v : x.force.wheel) v = r.u8v();
    x.force.scaled = fr(r);
}

void write_equipment(xs::Writer& w, const sim::Equipment& e) {
    w.bytes(ByteSpan(e.bytes.data(), e.bytes.size()));
    w.u64v(u64(e.grip_front)), w.u64v(u64(e.grip_rear));
}
sim::Equipment read_equipment(xs::Reader& r) {
    sim::Equipment e;
    const Bytes got = r.bytes(sim::Equipment::kSize);
    need(got.size() == sim::Equipment::kSize, "equipment short");
    std::copy(got.begin(), got.end(), e.bytes.begin());
    e.grip_front = db::PartId(r.u64v()), e.grip_rear = db::PartId(r.u64v());
    return e;
}

void write_vec3(xs::Writer& w, const course::Vec3& v) { flw(w, v.x), flw(w, v.y), flw(w, v.z); }
course::Vec3 read_vec3(xs::Reader& r) {
    course::Vec3 v;
    v.x = flr(r), v.y = flr(r), v.z = flr(r);
    return v;
}

void write_wheel_state(xs::Writer& w, const race::WheelState& v) {
    write_vec3(w, v.center);
    flw(w, v.steer), flw(w, v.spin), flw(w, v.spin_rate), flw(w, v.travel), flw(w, v.slip);
    flw(w, v.slip_angle), flw(w, v.slip_ratio), flw(w, v.slip_speed), flw(w, v.brake_heat);
    boolean(w, v.on_ground);
    flw(w, v.ground);
    boolean(w, v.ground_given);
    w.u8v(v.surface), w.u8v(v.material);
    flw(w, v.smoke);
}
race::WheelState read_wheel_state(xs::Reader& r) {
    race::WheelState v;
    v.center = read_vec3(r);
    v.steer = flr(r), v.spin = flr(r), v.spin_rate = flr(r), v.travel = flr(r), v.slip = flr(r);
    v.slip_angle = flr(r), v.slip_ratio = flr(r), v.slip_speed = flr(r), v.brake_heat = flr(r);
    v.on_ground = boolean(r);
    v.ground = flr(r);
    v.ground_given = boolean(r);
    v.surface = r.u8v(), v.material = r.u8v();
    v.smoke = flr(r);
    return v;
}

void write_published_state(xs::Writer& w, const race::CarState& v) {
    write_vec3(w, v.position), write_vec3(w, v.right), write_vec3(w, v.up), write_vec3(w, v.forward), write_vec3(w, v.velocity);
    flw(w, v.speed), flw(w, v.engine_rpm);
    w.s32v(v.gear);
    boolean(w, v.clutch_closed);
    flw(w, v.throttle), flw(w, v.brake), flw(w, v.steer);
    boolean(w, v.brake_lamps), boolean(w, v.reverse_lamps);
    for (const race::WheelState& wheel : v.wheels) write_wheel_state(w, wheel);
    for (float x : v.flaps) flw(w, x);
    for (float x : v.speed_parts) flw(w, x);
    flw(w, v.course_v);
    w.s32v(v.lap);
    flw(w, v.contact);
    w.u8v(v.contact_kind);
    w.s32v(v.contact_car);
    flw(w, v.wall_hit), flw(w, v.car_hit);
    boolean(w, v.landed);
    boolean(w, v.body_placed);
    flw(w, v.ground_drop);
    boolean(w, v.jolt);
    flw(w, v.jolt_forward), flw(w, v.jolt_side);
    boolean(w, v.nod_given);
    flw(w, v.nod);
    flw(w, v.accel_side), flw(w, v.accel_up);
    boolean(w, v.rolling);
}
race::CarState read_published_state(xs::Reader& r) {
    race::CarState v;
    v.position = read_vec3(r), v.right = read_vec3(r), v.up = read_vec3(r), v.forward = read_vec3(r), v.velocity = read_vec3(r);
    v.speed = flr(r), v.engine_rpm = flr(r);
    v.gear = r.s32v();
    v.clutch_closed = boolean(r);
    v.throttle = flr(r), v.brake = flr(r), v.steer = flr(r);
    v.brake_lamps = boolean(r), v.reverse_lamps = boolean(r);
    for (race::WheelState& wheel : v.wheels) wheel = read_wheel_state(r);
    for (float& x : v.flaps) x = flr(r);
    for (float& x : v.speed_parts) x = flr(r);
    v.course_v = flr(r);
    v.lap = r.s32v();
    v.contact = flr(r);
    v.contact_kind = r.u8v();
    v.contact_car = r.s32v();
    v.wall_hit = flr(r), v.car_hit = flr(r);
    v.landed = boolean(r);
    v.body_placed = boolean(r);
    v.ground_drop = flr(r);
    v.jolt = boolean(r);
    v.jolt_forward = flr(r), v.jolt_side = flr(r);
    v.nod_given = boolean(r);
    v.nod = flr(r);
    v.accel_side = flr(r), v.accel_up = flr(r);
    v.rolling = boolean(r);
    return v;
}

// ---- the collision bodies --------------------------------------------------------------------------------------

void write_point(xs::Writer& w, const collide::Point& p) {
    fw(w, p.lx), fw(w, p.ly), fw(w, p.ux), fw(w, p.uy), fw(w, p.sx), fw(w, p.sy), fw(w, p.ex), fw(w, p.ey);
    w.u32v(p.flags), w.u32v(p.hit), fw(w, p.t), w.s32v(p.wall), fw(w, p.tx), fw(w, p.ty), w.s32v(p.other), w.s32v(p.edge);
}
collide::Point read_point(xs::Reader& r) {
    collide::Point p;
    p.lx = fr(r), p.ly = fr(r), p.ux = fr(r), p.uy = fr(r), p.sx = fr(r), p.sy = fr(r), p.ex = fr(r), p.ey = fr(r);
    p.flags = r.u32v(), p.hit = r.u32v(), p.t = fr(r), p.wall = r.s32v(), p.tx = fr(r), p.ty = fr(r), p.other = r.s32v(), p.edge = r.s32v();
    return p;
}
void write_edge(xs::Writer& w, const collide::Edge& e) {
    fw(w, e.sx), fw(w, e.sy), fw(w, e.ex), fw(w, e.ey), fw(w, e.nx), fw(w, e.ny), fw(w, e.d);
    w.u32v(e.x1c), w.u32v(e.hit), fw(w, e.t), w.s32v(e.wall);
}
collide::Edge read_edge(xs::Reader& r) {
    collide::Edge e;
    e.sx = fr(r), e.sy = fr(r), e.ex = fr(r), e.ey = fr(r), e.nx = fr(r), e.ny = fr(r), e.d = fr(r);
    e.x1c = r.u32v(), e.hit = r.u32v(), e.t = fr(r), e.wall = r.s32v();
    return e;
}

void write_body(xs::Writer& w, const collide::Body& b) {
    fw(w, b.im), fw(w, b.ii);
    for (const collide::Point& p : b.p) write_point(w, p);
    for (const collide::Edge& e : b.e) write_edge(w, e);
    fw(w, b.radius), fw(w, b.ts), fw(w, b.sx), fw(w, b.sy), fw(w, b.sz), fw(w, b.sh);
    fw(w, b.te), fw(w, b.ex), fw(w, b.ey), fw(w, b.ez), fw(w, b.eh);
    fw(w, b.dx), fw(w, b.dy), fw(w, b.dz), fw(w, b.dh), fw(w, b.vx), fw(w, b.vy), fw(w, b.vz), fw(w, b.w);
    fw(w, b.bx0), fw(w, b.by0), fw(w, b.bx1), fw(w, b.by1), fw(w, b.bw), fw(w, b.bh);
    w.u32v(b.have_points), w.u32v(b.pair), w.u32v(b.wpoint), w.u32v(b.wcorner);
    fw(w, b.t), w.u32v(b.sensor), fw(w, b.sensor_t);
    w.s32v(b.hit_edge), w.s32v(b.other), w.s32v(b.vertex);
    fw(w, b.cpx), fw(w, b.cpy), w.s32v(b.wk), fw(w, b.ux), fw(w, b.uy), w.s32v(b.wseg), w.s32v(b.we);
    // Contact state 2 preserves the overlap check across a save at pit exit.
    w.u32v(b.pit_ghost ? 2 : b.enabled), w.u32v(b.front), w.u32v(b.rear), w.u32v(b.wall_hit), w.u32v(b.car_hit), w.u32v(b.sensor_hit);
    fw(w, b.strength), w.s32v(b.car);
    fw(w, b.cx), fw(w, b.cy), fw(w, b.cz), fw(w, b.cvx), fw(w, b.cvy), fw(w, b.cvz);
    fw(w, b.pitch), fw(w, b.roll), fw(w, b.heading), fw(w, b.pitch_rate), fw(w, b.roll_rate), fw(w, b.yaw_rate);
    w.s32v(b.hint);
    fw(w, b.front_len), fw(w, b.rear_len), fw(w, b.half_width), fw(w, b.mass), fw(w, b.iz10), fw(w, b.chamfer1), fw(w, b.chamfer2);
    for (F v : b.rsum) fw(w, v);
    for (F v : b.r2) fw(w, v);
    fw(w, b.dt);
    w.s32v(b.rumble_steps), fw(w, b.rumble_level), w.s32v(b.sound_steps), fw(w, b.sound_level);
    fw(w, b.hit_sound), w.s32v(b.hit_kind), w.s32v(b.hit_other);
}
collide::Body read_body(xs::Reader& r) {
    collide::Body b;
    b.im = fr(r), b.ii = fr(r);
    for (collide::Point& p : b.p) p = read_point(r);
    for (collide::Edge& e : b.e) e = read_edge(r);
    b.radius = fr(r), b.ts = fr(r), b.sx = fr(r), b.sy = fr(r), b.sz = fr(r), b.sh = fr(r);
    b.te = fr(r), b.ex = fr(r), b.ey = fr(r), b.ez = fr(r), b.eh = fr(r);
    b.dx = fr(r), b.dy = fr(r), b.dz = fr(r), b.dh = fr(r), b.vx = fr(r), b.vy = fr(r), b.vz = fr(r), b.w = fr(r);
    b.bx0 = fr(r), b.by0 = fr(r), b.bx1 = fr(r), b.by1 = fr(r), b.bw = fr(r), b.bh = fr(r);
    b.have_points = r.u32v(), b.pair = r.u32v(), b.wpoint = r.u32v(), b.wcorner = r.u32v();
    b.t = fr(r), b.sensor = r.u32v(), b.sensor_t = fr(r);
    b.hit_edge = r.s32v(), b.other = r.s32v(), b.vertex = r.s32v();
    b.cpx = fr(r), b.cpy = fr(r), b.wk = r.s32v(), b.ux = fr(r), b.uy = fr(r), b.wseg = r.s32v(), b.we = r.s32v();
    const u32 contact = r.u32v();
    need(contact <= 2, "unknown car contact state");
    b.pit_ghost = contact == 2, b.enabled = contact == 1;
    b.front = r.u32v(), b.rear = r.u32v(), b.wall_hit = r.u32v(), b.car_hit = r.u32v(), b.sensor_hit = r.u32v();
    b.strength = fr(r), b.car = r.s32v();
    b.cx = fr(r), b.cy = fr(r), b.cz = fr(r), b.cvx = fr(r), b.cvy = fr(r), b.cvz = fr(r);
    b.pitch = fr(r), b.roll = fr(r), b.heading = fr(r), b.pitch_rate = fr(r), b.roll_rate = fr(r), b.yaw_rate = fr(r);
    b.hint = r.s32v();
    b.front_len = fr(r), b.rear_len = fr(r), b.half_width = fr(r), b.mass = fr(r), b.iz10 = fr(r), b.chamfer1 = fr(r), b.chamfer2 = fr(r);
    for (F& v : b.rsum) v = fr(r);
    for (F& v : b.r2) v = fr(r);
    b.dt = fr(r);
    b.rumble_steps = r.s32v(), b.rumble_level = fr(r), b.sound_steps = r.s32v(), b.sound_level = fr(r);
    b.hit_sound = fr(r), b.hit_kind = r.s32v(), b.hit_other = r.s32v();
    return b;
}

// ---- the shared small records -----------------------------------------------------------------------------------

void write_aids(xs::Writer& w, const gt3r::sim::exact::Aids& a) {
    fw(w, a.a_gain), fw(w, a.a_thr), fw(w, a.d_gain);
    for (u8 v : a.a_wheels) w.u8v(v);
    for (u8 v : a.d_wheels) w.u8v(v);
    fw(w, a.c_gain), fw(w, a.c_thr), fw(w, a.e_gain);
    for (u8 v : a.c_wheels) w.u8v(v);
    for (u8 v : a.e_wheels) w.u8v(v);
    fw(w, a.tcs_gain), fw(w, a.tcs_lat_a), fw(w, a.tcs_lat_b), fw(w, a.tcs_scale);
    for (u8 v : a.on) w.u8v(v);
}
gt3r::sim::exact::Aids read_aids(xs::Reader& r) {
    gt3r::sim::exact::Aids a;
    a.a_gain = fr(r), a.a_thr = fr(r), a.d_gain = fr(r);
    for (u8& v : a.a_wheels) v = r.u8v();
    for (u8& v : a.d_wheels) v = r.u8v();
    a.c_gain = fr(r), a.c_thr = fr(r), a.e_gain = fr(r);
    for (u8& v : a.c_wheels) v = r.u8v();
    for (u8& v : a.e_wheels) v = r.u8v();
    a.tcs_gain = fr(r), a.tcs_lat_a = fr(r), a.tcs_lat_b = fr(r), a.tcs_scale = fr(r);
    for (u8& v : a.on) v = r.u8v();
    return a;
}

void write_params(xs::Writer& w, const ai::Params& p) {
    fw(w, p.brake), fw(w, p.corner_scale), fw(w, p.corner_offset), fw(w, p.yaw_gain);
    fw(w, p.sat_throttle), fw(w, p.sat_brake), fw(w, p.look_speed), fw(w, p.look_min), fw(w, p.look_max);
    fw(w, p.front_weight), fw(w, p.corner_bonus), fw(w, p.steer_rate), fw(w, p.pit_speed);
    w.s32v(p.bonus_ticks);
    fw(w, p.throttle), fw(w, p.downforce), fw(w, p.aero_bonus);
    boolean(w, p.straight_bonus);
    fw(w, p.bonus_angle), fw(w, p.bonus_speed);
    for (F v : p.grip) fw(w, v);
    boolean(w, p.along_line);
    w.u8v(p.look_by_speed);
    for (F v : p.look_curve) fw(w, v);
    write_aids(w, p.aids);
}
ai::Params read_params(xs::Reader& r) {
    ai::Params p;
    p.brake = fr(r), p.corner_scale = fr(r), p.corner_offset = fr(r), p.yaw_gain = fr(r);
    p.sat_throttle = fr(r), p.sat_brake = fr(r), p.look_speed = fr(r), p.look_min = fr(r), p.look_max = fr(r);
    p.front_weight = fr(r), p.corner_bonus = fr(r), p.steer_rate = fr(r), p.pit_speed = fr(r);
    p.bonus_ticks = r.s32v();
    p.throttle = fr(r), p.downforce = fr(r), p.aero_bonus = fr(r);
    p.straight_bonus = boolean(r);
    p.bonus_angle = fr(r), p.bonus_speed = fr(r);
    for (F& v : p.grip) v = fr(r);
    p.along_line = boolean(r);
    p.look_by_speed = r.u8v();
    for (F& v : p.look_curve) v = fr(r);
    p.aids = read_aids(r);
    return p;
}


// ---- one car (SCAR rows) ----------------------------------------------------------------------------------------

void write_car_row(xs::Writer& w, const CarSnapshot& c) {
    write_car_sparse(w, c.car);
    write_extra(w, c.x);
    w.s32v(c.checkpoint);
    flw(w, c.last_v);
    boolean(w, c.has_v != 0);
    for (u8 v : c.kinds) w.u8v(v);
    for (u8 v : c.materials) w.u8v(v);
    w.u8v(c.prev_buttons);
    for (float v : c.spin) flw(w, v);
    for (float v : c.rest_drop) flw(w, v);
    for (u8 v : c.rest_set) w.u8v(v);
    for (u8 v : c.airborne) w.u8v(v);
    flw(w, c.contact);
    w.u8v(c.contact_kind);
    w.s32v(c.contact_car);
    flw(w, c.wall_hit), flw(w, c.car_hit);
    for (u8 v : c.mail.pit) w.u8v(v);
    for (u8 v : c.mail.command) w.u8v(v);
    w.u16v(u32(u16(c.wheel_options[0]))), w.u16v(u32(u16(c.wheel_options[1])));
    boolean(w, c.hold_heading_valid != 0);
    if (c.hold_heading_valid) w.u32v(c.hold_heading_bits);
    boolean(w, c.line_heading_valid != 0);
    if (c.line_heading_valid) w.u32v(c.line_heading_bits);
    w.u8v(c.pit_by_caller);
    w.u32v(c.start_counter);
    w.u8v(c.pace_kmh);
    w.u8v(c.back_crossings);
    write_equipment(w, c.equipment);
    write_published_state(w, c.published);
}
void read_car_row(xs::Reader& r, CarSnapshot& c) {
    read_car_sparse(r, c.car);
    read_extra(r, c.x);
    c.checkpoint = r.s32v();
    c.last_v = flr(r);
    c.has_v = boolean(r);
    for (u8& v : c.kinds) v = r.u8v();
    for (u8& v : c.materials) v = r.u8v();
    c.prev_buttons = r.u8v();
    for (float& v : c.spin) v = flr(r);
    for (float& v : c.rest_drop) v = flr(r);
    for (u8& v : c.rest_set) {
        v = r.u8v();
        need(v <= 1, "rest_set out of range");
    }
    for (u8& v : c.airborne) {
        v = r.u8v();
        need(v <= 1, "airborne out of range");
    }
    c.contact = flr(r);
    c.contact_kind = r.u8v();
    c.contact_car = r.s32v();
    c.wall_hit = flr(r), c.car_hit = flr(r);
    for (u8& v : c.mail.pit) v = r.u8v();
    for (u8& v : c.mail.command) v = r.u8v();
    c.wheel_options[0] = s16(r.u16v()), c.wheel_options[1] = s16(r.u16v());
    c.hold_heading_valid = boolean(r);
    if (c.hold_heading_valid) c.hold_heading_bits = r.u32v();
    c.line_heading_valid = boolean(r);
    if (c.line_heading_valid) c.line_heading_bits = r.u32v();
    c.pit_by_caller = r.u8v();
    c.start_counter = r.u32v();
    c.pace_kmh = r.u8v();
    c.back_crossings = r.u8v();
    c.equipment = read_equipment(r);
    c.published = read_published_state(r);
}

// SGLB: the session's counters, switches and race rules.
void write_sglb(xs::Writer& w, const SessionGlobalState& g) {
    w.u64v(g.steps), w.u64v(g.run_steps), w.u32v(g.countdown), w.u8v(g.holding);
    w.u32v(g.random_state), w.u32v(g.rng_r);
    w.u16v(u32(u16(g.pylons_hit)));
    w.u32v(g.active_on);
    w.u8v(g.crossings_set);
    flw(w, g.pending);
    w.u8v(g.course_kind), w.u8v(g.course_road), w.u8v(g.loose);
    w.u8v(g.gt4_rules), w.u8v(g.japan), w.u8v(g.simplified_chinese), w.u8v(g.step_rate_fifty);
    boolean(w, g.online_test);
    w.u8v(g.rule_kind);
    w.u8v(g.hit_pylons), w.u8v(g.hit_car_limit), w.u8v(g.hit_wall_limit), w.u8v(g.hit_penalty);
    w.u8v(g.aid_course_kind);
    w.u8v(g.aid_speed_cap[0]), w.u8v(g.aid_speed_cap[1]);
    w.u8v(g.aid_start_cap), w.u8v(g.aid_fuel_cap), w.u8v(g.aid_start_speed);
    w.u32v(g.aid_lap_length_bits);
}
SessionGlobalState read_sglb(xs::Reader& r) {
    SessionGlobalState g;
    g.steps = r.u64v(), g.run_steps = r.u64v(), g.countdown = r.u32v();
    g.holding = r.u8v();
    need(g.holding <= 1, "holding out of range");
    g.random_state = r.u32v(), g.rng_r = r.u32v();
    g.pylons_hit = s16(r.u16v());
    g.active_on = r.u32v();
    g.crossings_set = r.u8v();
    need(g.crossings_set <= 1, "crossings_set out of range");
    g.pending = flr(r);
    g.course_kind = r.u8v(), g.course_road = r.u8v(), g.loose = r.u8v();
    need(g.loose <= 1, "loose out of range");
    g.gt4_rules = r.u8v(), g.japan = r.u8v(), g.simplified_chinese = r.u8v(), g.step_rate_fifty = r.u8v();
    g.online_test = boolean(r);
    g.rule_kind = r.u8v();
    need(g.gt4_rules == 1, "not a Gran Turismo 4 session");
    need(g.japan <= 1 && g.simplified_chinese <= 1 && g.step_rate_fifty <= 1, "release or step rate flag out of range");
    g.hit_pylons = r.u8v(), g.hit_car_limit = r.u8v(), g.hit_wall_limit = r.u8v(), g.hit_penalty = r.u8v();
    g.aid_course_kind = r.u8v();
    g.aid_speed_cap[0] = r.u8v(), g.aid_speed_cap[1] = r.u8v();
    g.aid_start_cap = r.u8v(), g.aid_fuel_cap = r.u8v(), g.aid_start_speed = r.u8v();
    g.aid_lap_length_bits = r.u32v();
    return g;
}

// SAID: the drivers.
void write_driver(xs::Writer& w, const DriverSnapshot& d) {
    w.s32v(d.car), w.s32v(d.control), w.s32v(d.index), w.s32v(d.drive_class);
    write_params(w, d.p);
    w.s32v(d.line), w.s32v(d.prev_line), w.s32v(d.next), w.s32v(d.mode), w.s32v(d.next_kind);
    w.u32v(d.v_cur_bits), w.u32v(d.v_next_bits), w.u32v(d.blend_bits);
    w.u16v(d.arc_ticks);
    w.s32v(d.state), w.s32v(d.status), w.s32v(d.state_hold);
    w.u16v(u32(u16(d.cooldown)));
    w.s32v(d.start_flag), w.s32v(d.stop_count), w.s32v(d.pit);
    w.u8v(d.overtake), w.s32v(d.pace), w.u8v(d.shift);
    w.u32v(d.pace_brake_bits), w.u32v(d.pace_corner_bits), w.u32v(d.offset_bits);
    w.u16v(d.rand);
    w.u32v(d.corner_mult_bits), w.u32v(d.brake_mult_bits), w.u32v(d.alongside_mult_bits);
    for (u32 v : d.pd_last_bits) w.u32v(v);
    w.u32v(d.pd_rate_bits);
    w.u8v(d.suggest_on), w.u32v(d.suggest_speed_bits), w.u8v(d.suggest_firm);
    w.bytes(ByteSpan(d.record.data(), d.record.size()));
    w.s32v(d.car_class);
    w.u32v(d.steer_bits), w.u32v(d.throttle_bits), w.u32v(d.brake_bits);
    w.u8v(d.reverse), w.u16v(d.shift_lock);
    flw(w, d.applied_throttle);
    w.s32v(d.prev_state);
    flw(w, d.s);
    w.u8v(d.hit_front), w.u8v(d.hit_rear), w.u8v(d.blip);
    flw(w, d.look);
    w.u32v(d.eps_bits), w.u32v(d.aim_x_bits), w.u32v(d.aim_y_bits);
    flw(w, d.brake_dist), flw(w, d.brake_to);
    w.s32v(d.kind), w.u8v(d.event_done);
    boolean(w, d.ended);
}
DriverSnapshot read_driver(xs::Reader& r) {
    DriverSnapshot d;
    d.car = r.s32v(), d.control = r.s32v(), d.index = r.s32v(), d.drive_class = r.s32v();
    d.p = read_params(r);
    d.line = r.s32v(), d.prev_line = r.s32v(), d.next = r.s32v(), d.mode = r.s32v(), d.next_kind = r.s32v();
    d.v_cur_bits = r.u32v(), d.v_next_bits = r.u32v(), d.blend_bits = r.u32v();
    d.arc_ticks = r.u16v();
    d.state = r.s32v(), d.status = r.s32v(), d.state_hold = r.s32v();
    d.cooldown = s16(r.u16v());
    d.start_flag = r.s32v(), d.stop_count = r.s32v(), d.pit = r.s32v();
    d.overtake = r.u8v(), d.pace = r.s32v(), d.shift = r.u8v();
    need(d.overtake <= 1, "driver overtake out of range");
    d.pace_brake_bits = r.u32v(), d.pace_corner_bits = r.u32v(), d.offset_bits = r.u32v();
    d.rand = r.u16v();
    d.corner_mult_bits = r.u32v(), d.brake_mult_bits = r.u32v(), d.alongside_mult_bits = r.u32v();
    for (u32& v : d.pd_last_bits) v = r.u32v();
    d.pd_rate_bits = r.u32v();
    d.suggest_on = r.u8v(), d.suggest_speed_bits = r.u32v(), d.suggest_firm = r.u8v();
    need(d.suggest_on <= 1 && d.suggest_firm <= 1, "suggest flags out of range");
    const Bytes rec = r.bytes(d.record.size());
    need(rec.size() == d.record.size(), "driver record short");
    std::copy(rec.begin(), rec.end(), d.record.begin());
    d.car_class = r.s32v();
    d.steer_bits = r.u32v(), d.throttle_bits = r.u32v(), d.brake_bits = r.u32v();
    d.reverse = r.u8v(), d.shift_lock = r.u16v();
    need(d.reverse <= 1, "driver reverse out of range");
    d.applied_throttle = flr(r);
    d.prev_state = r.s32v();
    d.s = flr(r);
    d.hit_front = r.u8v(), d.hit_rear = r.u8v(), d.blip = r.u8v();
    need(d.hit_front <= 1 && d.hit_rear <= 1, "hit flags out of range");
    d.look = flr(r);
    d.eps_bits = r.u32v(), d.aim_x_bits = r.u32v(), d.aim_y_bits = r.u32v();
    d.brake_dist = flr(r), d.brake_to = flr(r);
    d.kind = r.s32v(), d.event_done = r.u8v();
    d.ended = boolean(r);
    need(d.event_done <= 1, "event_done out of range");
    return d;
}

void write_field(xs::Writer& w, const FieldSnapshot& f) {
    need(f.near.size() == f.ranks.size() && f.marks.size() == f.ranks.size() && f.lat_v_bits.size() == f.ranks.size() &&
             f.lat_x_bits.size() == f.ranks.size() && f.rate_bits.size() == f.ranks.size() && f.last_s_bits.size() == f.ranks.size() &&
             f.scale_bits.size() == f.ranks.size(),
         "field per-car count mismatch");
    w.u32v(f.hold_count), w.u8v(f.spread_live), w.u64v(f.steps), w.u8v(f.first_step), w.u8v(f.step_rate_fifty), w.u32v(f.clock);
    w.u32v(f.band_slow_bits), w.u32v(f.band_slow_start_bits), w.u32v(f.band_slow_full_bits);
    w.u32v(f.band_fast_bits), w.u32v(f.band_fast_start_bits), w.u32v(f.band_fast_full_bits), w.u32v(f.band_global_bits);
    w.s32v(f.band_mode), w.u8v(f.band_on);
    w.u8v(f.limit_player), w.u8v(f.limit_computer);
    w.u32v(u32(f.ranks.size()));
    for (s32 v : f.ranks) w.s32v(v);
    for (const NearSnapshot& n : f.near) {
        for (u8 v : n.zone) w.u8v(v);
        w.u32v(n.gap_left_bits), w.u32v(n.gap_right_bits), w.u32v(n.contact_bits);
        w.s32v(n.follow), w.s32v(n.chain), w.s32v(n.threat);
        w.u32v(n.threat_gap_bits), w.u32v(n.threat_rate_bits);
    }
    for (const auto& m : f.marks) w.u8v(m[0]), w.u8v(m[1]);
    for (u32 v : f.lat_v_bits) w.u32v(v);
    for (u32 v : f.lat_x_bits) w.u32v(v);
    for (u32 v : f.rate_bits) w.u32v(v);
    for (u32 v : f.last_s_bits) w.u32v(v);
    for (u32 v : f.scale_bits) w.u32v(v);
    w.u32v(u32(f.drivers.size()));
    for (const DriverSnapshot& d : f.drivers) write_driver(w, d);
}
FieldSnapshot read_field(xs::Reader& r) {
    FieldSnapshot f;
    f.hold_count = r.u32v(), f.spread_live = r.u8v(), f.steps = r.u64v(), f.first_step = r.u8v(), f.step_rate_fifty = r.u8v(), f.clock = r.u32v();
    need(f.spread_live <= 1 && f.first_step <= 1, "field flags out of range");
    f.band_slow_bits = r.u32v(), f.band_slow_start_bits = r.u32v(), f.band_slow_full_bits = r.u32v();
    f.band_fast_bits = r.u32v(), f.band_fast_start_bits = r.u32v(), f.band_fast_full_bits = r.u32v(), f.band_global_bits = r.u32v();
    f.band_mode = r.s32v(), f.band_on = r.u8v();
    need(f.band_on <= 1, "band on out of range");
    f.limit_player = r.u8v(), f.limit_computer = r.u8v();
    const u32 cars = r.u32v();
    need(cars >= 1 && cars <= 64, "field car count out of range");
    f.ranks.resize(cars);
    for (s32& v : f.ranks) v = r.s32v();
    f.near.resize(cars);
    for (NearSnapshot& n : f.near) {
        for (u8& v : n.zone) v = r.u8v();
        n.gap_left_bits = r.u32v(), n.gap_right_bits = r.u32v(), n.contact_bits = r.u32v();
        n.follow = r.s32v(), n.chain = r.s32v(), n.threat = r.s32v();
        n.threat_gap_bits = r.u32v(), n.threat_rate_bits = r.u32v();
    }
    f.marks.resize(cars);
    for (auto& m : f.marks) {
        m[0] = r.u8v(), m[1] = r.u8v();
        need(m[0] <= 1 && m[1] <= 1, "marks out of range");
    }
    f.lat_v_bits.resize(cars), f.lat_x_bits.resize(cars), f.rate_bits.resize(cars), f.last_s_bits.resize(cars), f.scale_bits.resize(cars);
    for (u32& v : f.lat_v_bits) v = r.u32v();
    for (u32& v : f.lat_x_bits) v = r.u32v();
    for (u32& v : f.rate_bits) v = r.u32v();
    for (u32& v : f.last_s_bits) v = r.u32v();
    for (u32& v : f.scale_bits) v = r.u32v();
    const u32 drivers = r.u32v();
    need(drivers <= cars, "field driver count out of range");
    f.drivers.resize(drivers);
    for (DriverSnapshot& d : f.drivers) d = read_driver(r);
    return f;
}

// SPIT: the pit stops.
void write_pit_car(xs::Writer& w, const ai::PitCar& c) {
    w.u8v(c.flags), w.u8v(c.x4B2), w.u8v(u32(u8(c.box)));
    w.u16v(c.service), w.u16v(c.hold);
    w.u8v(c.x5C1), w.u8v(c.tire_out), w.u8v(c.speeding);
    w.u8v(c.status), w.u8v(c.status_time), w.u8v(c.pad_state);
    w.u16v(u32(u16(c.x64C)));
    w.u8v(c.tire_front), w.u8v(c.tire_rear);
}
ai::PitCar read_pit_car_rec(xs::Reader& r) {
    ai::PitCar c;
    c.flags = r.u8v(), c.x4B2 = r.u8v(), c.box = gt3r::s8(r.u8v());
    c.service = r.u16v(), c.hold = r.u16v();
    c.x5C1 = r.u8v(), c.tire_out = r.u8v(), c.speeding = r.u8v();
    c.status = r.u8v(), c.status_time = r.u8v(), c.pad_state = r.u8v();
    c.x64C = s16(r.u16v());
    c.tire_front = r.u8v(), c.tire_rear = r.u8v();
    return c;
}

void write_pits(xs::Writer& w, const PitSnapshot& p) {
    w.u8v(p.japan), w.u8v(p.step_rate_fifty);
    for (gt3r::s8 v : p.axle) w.u8v(u32(u8(v)));
    w.u32v(u32(p.cars.size()));
    for (const PitCarSnapshot& c : p.cars) {
        write_pit_car(w, c.car);
        w.u32v(c.last_d_bits);
        w.s32v(c.last_lap), w.s32v(c.stops), w.s32v(c.lap_state);
        for (const ai::PitStops::StopRecord& rec : c.records) w.s32v(rec.lap), w.s32v(rec.front), w.s32v(rec.rear);
        w.u8v(c.default_choice);
        w.u8v(c.pending_valid);
        if (c.pending_valid)
            for (u8 v : c.pending) w.u8v(v);
        w.u8v(c.took_default), w.u8v(c.recorded);
    }
}
PitSnapshot read_pits(xs::Reader& r) {
    PitSnapshot p;
    p.japan = r.u8v(), p.step_rate_fifty = r.u8v();
    need(p.japan <= 1, "pits japan out of range");
    for (gt3r::s8& v : p.axle) v = gt3r::s8(r.u8v());
    const u32 cars = r.u32v();
    need(cars <= 64, "pits car count out of range");
    p.cars.resize(cars);
    for (PitCarSnapshot& c : p.cars) {
        c.car = read_pit_car_rec(r);
        c.last_d_bits = r.u32v();
        c.last_lap = r.s32v(), c.stops = r.s32v(), c.lap_state = r.s32v();
        for (ai::PitStops::StopRecord& rec : c.records) rec.lap = r.s32v(), rec.front = r.s32v(), rec.rear = r.s32v();
        c.default_choice = r.u8v();
        c.pending_valid = r.u8v();
        need(c.default_choice <= 1 && c.pending_valid <= 1, "pit choice flags out of range");
        if (c.pending_valid)
            for (u8& v : c.pending) v = r.u8v();
        c.took_default = r.u8v(), c.recorded = r.u8v();
        need(c.took_default <= 1 && c.recorded <= 1, "pit flags out of range");
    }
    return p;
}

// SFLW: the race's flow.
void write_flow_car(xs::Writer& w, const race::RaceFlow::CarRecord& c) {
    w.s32v(c.counter), w.s32v(c.laps_done);
    boolean(w, c.finished);
    w.s32v(c.finish_order);
    w.u64v(u64(c.finish_units)), w.u64v(u64(c.seen_units)), w.u64v(u64(c.base_ms)), w.u64v(u64(c.start_ms)), w.u64v(u64(c.line_ms));
    w.u8v(c.mark), w.u8v(c.back);
    w.u64v(u64(c.last_lap_ms)), w.u64v(u64(c.best_lap_ms));
    flw(w, c.prev_v);
    boolean(w, c.has_v);
}
race::RaceFlow::CarRecord read_flow_car(xs::Reader& r) {
    race::RaceFlow::CarRecord c;
    c.counter = r.s32v(), c.laps_done = r.s32v();
    c.finished = boolean(r);
    c.finish_order = r.s32v();
    c.finish_units = s64(r.u64v()), c.seen_units = s64(r.u64v()), c.base_ms = s64(r.u64v()), c.start_ms = s64(r.u64v()), c.line_ms = s64(r.u64v());
    c.mark = r.u8v(), c.back = r.u8v();
    c.last_lap_ms = s64(r.u64v()), c.best_lap_ms = s64(r.u64v());
    c.prev_v = flr(r);
    c.has_v = boolean(r);
    return c;
}

void write_flow(xs::Writer& w, const FlowSnapshot& f) {
    w.u8v(f.signal_start);
    w.u32v(u32(f.claims.size()));
    for (s64 v : f.claims) w.u64v(u64(v));
    w.u32v(u32(f.cars.size()));
    for (const race::RaceFlow::CarRecord& c : f.cars) write_flow_car(w, c);
    w.u32v(u32(f.order.size()));
    for (u32 v : f.order) w.u32v(v);
    w.u32v(u32(f.practice.size()));
    for (u32 v : f.practice) w.u32v(v);
    w.s32v(f.hold), w.s32v(f.hold_total);
    w.u64v(u64(f.clock));
    w.u8v(f.clock_running);
    w.s32v(f.finishers);
    w.u8v(f.step_rate_fifty);
    w.s32v(f.player_finish_steps), w.s32v(f.started_steps);
    if (std::any_of(f.cars.begin(), f.cars.end(), [](const auto& c) { return bool(c.steward); })) {
        w.u32v(0x31545645); // EVT1. Absent on ordinary races.
        for (const auto& c : f.cars) {
            need(c.steward.has_value(), "missing event state");
            const auto& a = *c.steward;
            w.s32v(a.stops), w.s32v(a.penalties), w.s32v(a.contact_until_ms);
            boolean(w, a.off), boolean(w, a.touching), boolean(w, a.finished);
        }
    }
}
FlowSnapshot read_flow(xs::Reader& r) {
    FlowSnapshot f;
    f.signal_start = r.u8v();
    need(f.signal_start <= 1, "flow signal out of range");
    const u32 claims = r.u32v();
    need(claims <= 64, "flow claims out of range");
    f.claims.resize(claims);
    for (s64& v : f.claims) v = s64(r.u64v());
    const u32 cars = r.u32v();
    need(cars >= 1 && cars <= 64, "flow car count out of range");
    f.cars.resize(cars);
    for (race::RaceFlow::CarRecord& c : f.cars) c = read_flow_car(r);
    const u32 order = r.u32v();
    need(order <= 64, "flow order out of range");
    f.order.resize(order);
    for (u32& v : f.order) v = r.u32v();
    const u32 practice = r.u32v();
    need(practice <= 64, "flow practice out of range");
    f.practice.resize(practice);
    for (u32& v : f.practice) v = r.u32v();
    f.hold = r.s32v(), f.hold_total = r.s32v();
    f.clock = s64(r.u64v());
    f.clock_running = r.u8v();
    need(f.clock_running <= 1, "flow clock running out of range");
    f.finishers = r.s32v();
    f.step_rate_fifty = r.u8v();
    f.player_finish_steps = r.s32v(), f.started_steps = r.s32v();
    if (r.remaining()) {
        need(r.u32v() == 0x31545645, "unknown event state");
        for (auto& c : f.cars) {
            auto& a = c.steward.emplace();
            a.stops = r.s32v(), a.penalties = r.s32v(), a.contact_until_ms = r.s32v();
            need(a.stops >= 0 && a.stops <= 1000000 && a.penalties >= 0 && a.penalties <= 86400 &&
                 a.contact_until_ms >= -1, "invalid event state");
            a.off = boolean(r), a.touching = boolean(r), a.finished = boolean(r);
            need(a.finished == c.finished, "inconsistent event finish");
        }
    }
    return f;
}

// SWLD: the race world's bookkeeping (app/race_world.cpp fills and reads it; the codec is here with the rest).
void write_gadget(xs::Writer& w, const race::GadgetBodies::Body& b) {
    w.s32v(b.kind);
    for (float v : b.angles) flw(w, v);
    for (float v : {b.pos.x, b.pos.y, b.pos.z}) flw(w, v);
    for (float v : {b.vel.x, b.vel.y, b.vel.z}) flw(w, v);
    for (float v : b.omega) flw(w, v);
    for (float v : b.plane) flw(w, v);
    boolean(w, b.on_road);
    flw(w, b.hits);
    for (u8 v : b.contact) w.u8v(v);
    w.s32v(b.spent);
    for (float v : b.rot) flw(w, v);
    boolean(w, b.awake), boolean(w, b.removed);
    for (float v : {b.home.x, b.home.y, b.home.z}) flw(w, v);
    flw(w, b.floor);
}
race::GadgetBodies::Body read_gadget(xs::Reader& r) {
    race::GadgetBodies::Body b;
    b.kind = r.s32v();
    for (float& v : b.angles) v = flr(r);
    b.pos.x = flr(r), b.pos.y = flr(r), b.pos.z = flr(r);
    b.vel.x = flr(r), b.vel.y = flr(r), b.vel.z = flr(r);
    for (float& v : b.omega) v = flr(r);
    for (float& v : b.plane) v = flr(r);
    b.on_road = boolean(r);
    b.hits = flr(r);
    for (u8& v : b.contact) v = r.u8v();
    b.spent = r.s32v();
    for (float& v : b.rot) v = flr(r);
    b.awake = boolean(r), b.removed = boolean(r);
    b.home.x = flr(r), b.home.y = flr(r), b.home.z = flr(r);
    b.floor = flr(r);
    return b;
}

void write_world(xs::Writer& w, const WorldSnapshot& x) {
    w.u32v(u32(x.commands.size()));
    for (const auto& c : x.commands) w.s32v(c.first), w.u8v(c.second);
    w.u8v(x.computer_player);
    w.u32v(u32(x.ended.size()));
    for (u8 v : x.ended) w.u8v(v);
    w.u32v(u32(x.pace_kmh.size()));
    for (float v : x.pace_kmh) flw(w, v);
    w.u32v(u32(x.left_pits.size()));
    for (u8 v : x.left_pits) w.u8v(v);
    need(x.pit_asked.size() == x.left_pits.size(), "world pit vector mismatch");
    for (u8 v : x.pit_asked) w.u8v(v);
    w.u8v(x.bspec_driven);
    flw(w, x.player_ps);
    w.u8v(x.oil_from_valid);
    if (x.oil_from_valid) flw(w, x.oil_from);
    w.u32v(x.gadget_hits);
    w.u32v(u32(x.gadget_bodies.size()));
    for (const race::GadgetBodies::Body& b : x.gadget_bodies) write_gadget(w, b);
    w.u32v(x.weather_steps);
}
WorldSnapshot read_world(xs::Reader& r) {
    WorldSnapshot x;
    const u32 commands = r.u32v();
    need(commands <= 64, "world commands out of range");
    x.commands.resize(commands);
    for (auto& c : x.commands) c.first = r.s32v(), c.second = r.u8v();
    x.computer_player = r.u8v();
    need(x.computer_player <= 1, "computer_player out of range");
    const u32 ended = r.u32v();
    need(ended <= 64, "world ended out of range");
    x.ended.resize(ended);
    for (u8& v : x.ended) v = r.u8v();
    const u32 pace = r.u32v();
    need(pace <= 64, "world pace out of range");
    x.pace_kmh.resize(pace);
    for (float& v : x.pace_kmh) v = flr(r);
    const u32 pits = r.u32v();
    need(pits <= 64, "world pits out of range");
    x.left_pits.resize(pits), x.pit_asked.resize(pits);
    for (u8& v : x.left_pits) v = r.u8v();
    for (u8& v : x.pit_asked) v = r.u8v();
    x.bspec_driven = r.u8v();
    need(x.bspec_driven <= 1, "bspec_driven out of range");
    x.player_ps = flr(r);
    x.oil_from_valid = r.u8v();
    need(x.oil_from_valid <= 1, "oil flag out of range");
    if (x.oil_from_valid) x.oil_from = flr(r);
    x.gadget_hits = r.u32v();
    const u32 gadgets = r.u32v();
    need(gadgets <= 4096, "world gadget count out of range");
    x.gadget_bodies.resize(gadgets);
    for (race::GadgetBodies::Body& b : x.gadget_bodies) b = read_gadget(r);
    x.weather_steps = r.u32v();
    return x;
}

// ---- the sections -----------------------------------------------------------------------------------------------

constexpr std::array<xs::ChunkTag, 8> kSectionTags = {xs::tag("SGLB"), xs::tag("SCAR"), xs::tag("SPRM"), xs::tag("SBOD"),
                                                      xs::tag("SAID"), xs::tag("SPIT"), xs::tag("SFLW"), xs::tag("SWLD")};

// Version 1 lacked the Online driver settings and the release flag. A default here silently changes the next step.
constexpr u32 section_schema(xs::ChunkTag tag) {
    return tag == xs::tag("SGLB") || tag == xs::tag("SAID") ? 2 : 1;
}

void write_section(xs::Writer& w, xs::ChunkTag tag, const Bytes& payload) {
    w.bytes(ByteSpan(reinterpret_cast<const u8*>(tag.data()), 4));
    w.u32v(section_schema(tag));
    w.u32v(0);    // reserved
    w.u64v(payload.size());
    w.bytes(ByteSpan(payload.data(), payload.size()));
}

// The section payloads in order. Empty SAID / SPIT for a race without drivers / pit stops.
std::array<Bytes, 8> encode_sections(const RaceSnapshot& s) {
    std::array<Bytes, 8> out;
    {
        xs::Writer w;
        write_sglb(w, s.global);
        out[0] = w.finish();
    }
    {
        xs::Writer w;
        need(!s.cars.empty() && s.cars.size() <= 64, "car count out of range");
        for (const CarSnapshot& c : s.cars) write_car_row(w, c);
        out[1] = w.finish();
    }
    {
        xs::Writer w;
        for (const CarSnapshot& c : s.cars) {
            w.bytes(ByteSpan(c.block.bytes.data(), c.block.bytes.size()));
            w.u32v(c.block.base);
            w.u16v(c.block.built_down_rpm0);
        }
        out[2] = w.finish();
    }
    {
        xs::Writer w;
        for (const CarSnapshot& c : s.cars) write_body(w, c.body);
        out[3] = w.finish();
    }
    if (s.field) {
        xs::Writer w;
        write_field(w, *s.field);
        out[4] = w.finish();
    }
    if (s.pits) {
        xs::Writer w;
        write_pits(w, *s.pits);
        out[5] = w.finish();
    }
    {
        xs::Writer w;
        write_flow(w, s.flow);
        out[6] = w.finish();
    }
    {
        xs::Writer w;
        write_world(w, s.world);
        out[7] = w.finish();
    }
    return out;
}

} // namespace

Bytes encode_snapshot(const RaceSnapshot& state, u64 checkpoint_tick, u64 race_hash, u32 feature_flags) {
    const std::array<Bytes, 8> payloads = encode_sections(state);
    xs::Writer out;
    out.bytes(ByteSpan(reinterpret_cast<const u8*>("GT4ESNAP"), 8));
    out.u32v(1), out.u32v(8), out.u64v(checkpoint_tick), out.u64v(race_hash), out.u32v(u32(state.cars.size())), out.u32v(feature_flags);
    for (size_t k = 0; k < 8; ++k) write_section(out, kSectionTags[k], payloads[k]);
    return out.finish();
}

SnapshotPackage parse_snapshot(ByteSpan bytes) {
    xs::Reader r(bytes);
    need(r.bytes(8) == Bytes({'G', 'T', '4', 'E', 'S', 'N', 'A', 'P'}), "bad exact snapshot magic");
    need(r.u32v() == 1, "unsupported exact snapshot schema");
    const u32 sections = r.u32v();
    need(sections == 8, "exact snapshot section count mismatch");
    SnapshotPackage out;
    out.checkpoint_tick = r.u64v(), out.race_hash = r.u64v(), out.car_count = r.u32v(), out.feature_flags = r.u32v();
    need(out.car_count >= 1 && out.car_count <= 64, "invalid exact snapshot car count");
    std::array<Bytes, 8> payloads;
    for (size_t k = 0; k < 8; ++k) {
        const Bytes tag_bytes = r.bytes(4);
        need(std::equal(tag_bytes.begin(), tag_bytes.end(), kSectionTags[k].data()), "exact snapshot section order mismatch");
        need(r.u32v() == section_schema(kSectionTags[k]), "unsupported snapshot section schema");
        need(r.u32v() == 0, "snapshot section reserved word nonzero");
        const u64 n = r.u64v();
        need(n <= r.remaining(), "snapshot section beyond end");
        need(n <= 64u * 1024 * 1024, "snapshot section too large");
        payloads[k] = r.bytes(size_t(n));
    }
    r.require_done("GSNP");
    RaceSnapshot& s = out.state;
    {
        xs::Reader sr(payloads[0]);
        need(!payloads[0].empty(), "empty SGLB section");
        s.global = read_sglb(sr);
        sr.require_done("SGLB");
    }
    s.cars.resize(out.car_count);
    {
        xs::Reader sr(payloads[1]);
        need(!payloads[1].empty(), "empty SCAR section");
        for (CarSnapshot& c : s.cars) read_car_row(sr, c);
        sr.require_done("SCAR");
    }
    {
        xs::Reader sr(payloads[2]);
        need(!payloads[2].empty(), "empty SPRM section");
        for (CarSnapshot& c : s.cars) {
            const Bytes block = sr.bytes(ParamBlock::kSize);
            need(block.size() == ParamBlock::kSize, "param block short");
            std::copy(block.begin(), block.end(), c.block.bytes.begin());
            c.block.base = sr.u32v();
            c.block.built_down_rpm0 = sr.u16v();
        }
        sr.require_done("SPRM");
    }
    {
        xs::Reader sr(payloads[3]);
        need(!payloads[3].empty(), "empty SBOD section");
        for (CarSnapshot& c : s.cars) c.body = read_body(sr);
        sr.require_done("SBOD");
    }
    if (!payloads[4].empty()) {
        xs::Reader sr(payloads[4]);
        s.field = read_field(sr);
        sr.require_done("SAID");
        need(s.field->ranks.size() == out.car_count, "driver car count mismatch");
    }
    if (!payloads[5].empty()) {
        xs::Reader sr(payloads[5]);
        s.pits = read_pits(sr);
        sr.require_done("SPIT");
        need(s.pits->cars.size() == out.car_count, "pit car count mismatch");
    }
    {
        xs::Reader sr(payloads[6]);
        need(!payloads[6].empty(), "empty SFLW section");
        s.flow = read_flow(sr);
        sr.require_done("SFLW");
        need(s.flow.cars.size() == out.car_count, "flow car count mismatch");
    }
    {
        xs::Reader sr(payloads[7]);
        need(!payloads[7].empty(), "empty SWLD section");
        s.world = read_world(sr);
        sr.require_done("SWLD");
    }
    return out;
}

u64 snapshot_hash(const RaceSnapshot& state) {
    // FNV-1a over the canonical section frames (tag, schema, reserved, length, payload), compression-independent.
    u64 h = 0xcbf29ce484222325ull;
    const std::array<Bytes, 8> payloads = encode_sections(state);
    xs::Writer all;
    for (size_t k = 0; k < 8; ++k) write_section(all, kSectionTags[k], payloads[k]);
    for (u8 b : all.finish()) {
        h ^= b;
        h *= 0x100000001b3ull;
    }
    return h;
}


// ---- capture and install ----------------------------------------------------------------------------------------
//
// The access structs are the objects' friends (sim/session.h, sim/ai/drivers.h, sim/ai/pit_stops.h, race/race_flow.h):
// the only place the snapshot reaches into them. Capture validates what it does not serialize: a session running
// Prologue's rules, a pose still pending, per-car tables a set-up has not filled — a checkpoint never holds those.

namespace {

template <class T> const T& at_or(const std::vector<T>& v, size_t i, const T& empty) {
    return i < v.size() ? v[i] : empty;
}

template <class T> void sized(const std::vector<T>& v, size_t n, const char* what) {
    need(v.size() == n, what);
}

} // namespace

struct SessionAccess {
    static void validate(const sim::Session& s) {
        need(!s.prologue_, "Prologue session cannot suspend");
        need(s.gt4_rules_, "not a Gran Turismo 4 session");
        for (u8 v : s.posed_) need(v == 0, "a car is posed: capture at a completed tick");
        for (const auto& pose : s.poses_) need(!pose.set, "a pose is pending: capture at a completed tick");
    }

    static void capture(const sim::Session& s, SessionGlobalState& g, std::vector<CarSnapshot>& out) {
        validate(s);
        g.steps = s.steps_, g.run_steps = s.run_steps_;
        g.countdown = s.countdown_;
        g.holding = s.holding_ ? 1 : 0;
        g.random_state = s.random_state_;
        g.rng_r = s.rng_.r;
        g.pylons_hit = s.pylons_hit_;
        g.active_on = s.active_on_;
        g.crossings_set = s.crossings_set_ ? 1 : 0;
        g.pending = s.pending_;
        g.course_kind = s.course_kind_, g.course_road = s.course_road_;
        g.loose = s.loose_ ? 1 : 0;
        g.gt4_rules = s.gt4_rules_ ? 1 : 0;
        g.japan = s.japan_ ? 1 : 0;
        g.simplified_chinese = s.simplified_chinese_ ? 1 : 0;
        g.step_rate_fifty = s.rate_.fifty() ? 1 : 0;
        g.online_test = s.online_test_;
        g.rule_kind = s.rule_kind_;
        g.hit_pylons = s.hit_rules_.pylons, g.hit_car_limit = s.hit_rules_.car_limit;
        g.hit_wall_limit = s.hit_rules_.wall_limit, g.hit_penalty = s.hit_rules_.penalty;
        g.aid_course_kind = s.aid_race_.course_kind;
        g.aid_speed_cap = s.aid_race_.speed_cap;
        g.aid_start_cap = s.aid_race_.start_cap, g.aid_fuel_cap = s.aid_race_.fuel_cap, g.aid_start_speed = s.aid_race_.start_speed;
        g.aid_lap_length_bits = s.aid_race_.lap_length.bits;

        const size_t n = s.cars_.size();
        need(s.states_.size() == n, "published state vector mismatch");
        out.resize(n);
        static const rules::PadMail empty_mail{};
        static const std::array<gt3r::s16, 2> empty_wheels{1, 1};
        for (size_t i = 0; i < n; ++i) {
            CarSnapshot& c = out[i];
            c.car = s.cars_[i];
            c.x = s.gx_[i];
            c.block = s.blocks_[i];
            c.body = s.bodies_[i];
            const sim::Session::Extra& x = s.extra_[i];
            c.checkpoint = x.checkpoint, c.last_v = x.last_v, c.has_v = x.has_v ? 1 : 0;
            std::copy(std::begin(x.kinds), std::end(x.kinds), c.kinds.begin());
            std::copy(std::begin(x.materials), std::end(x.materials), c.materials.begin());
            c.prev_buttons = x.prev_buttons;
            std::copy(std::begin(x.spin), std::end(x.spin), c.spin.begin());
            std::copy(std::begin(x.rest_drop), std::end(x.rest_drop), c.rest_drop.begin());
            for (int k = 0; k < 4; ++k) c.rest_set[k] = x.rest_set[k] ? 1 : 0, c.airborne[k] = x.airborne[k] ? 1 : 0;
            c.contact = x.contact, c.contact_kind = x.contact_kind, c.contact_car = x.contact_car;
            c.wall_hit = x.wall_hit, c.car_hit = x.car_hit;
            c.mail = at_or(s.mail_, i, empty_mail);
            c.wheel_options = at_or(s.wheel_options_, i, empty_wheels);
            if (i < s.hold_heading_.size() && s.hold_heading_[i]) c.hold_heading_valid = 1, c.hold_heading_bits = s.hold_heading_[i]->bits;
            if (i < s.line_heading_.size() && s.line_heading_[i]) c.line_heading_valid = 1, c.line_heading_bits = s.line_heading_[i]->bits;
            if (i < s.pit_by_caller_.size()) c.pit_by_caller = s.pit_by_caller_[i];
            if (i < s.start_counters_.size()) c.start_counter = s.start_counters_[i];
            if (i < s.pace_kmh_.size()) c.pace_kmh = s.pace_kmh_[i];
            if (i < s.back_.size()) c.back_crossings = s.back_[i];
            c.equipment = s.equipment_[i];
            c.published = s.states_[i];
        }
    }

    static void install(sim::Session& s, const SessionGlobalState& g, const std::vector<CarSnapshot>& cars) {
        validate(s);
        need(cars.size() == s.cars_.size(), "car count mismatch against the rebuilt race");
        s.steps_ = g.steps, s.run_steps_ = g.run_steps;
        s.countdown_ = g.countdown;
        s.holding_ = g.holding != 0;
        s.random_state_ = g.random_state;
        s.rng_.r = g.rng_r;
        s.pylons_hit_ = g.pylons_hit;
        s.active_on_ = g.active_on;
        s.crossings_set_ = g.crossings_set != 0;
        s.pending_ = g.pending;
        need(s.course_kind_ == g.course_kind && s.course_road_ == g.course_road, "course kind mismatch against the rebuilt race");
        need(s.loose_ == (g.loose != 0), "course surface mismatch against the rebuilt race");
        need(s.gt4_rules_ == (g.gt4_rules != 0) && s.japan_ == (g.japan != 0) && s.simplified_chinese_ == (g.simplified_chinese != 0) &&
                 s.online_test_ == g.online_test,
             "release mismatch against the rebuilt race");
        need(s.rule_kind_ == g.rule_kind, "rule kind mismatch against the rebuilt race");
        need(s.rate_.fifty() == (g.step_rate_fifty != 0), "step rate mismatch against the rebuilt race");
        s.hit_rules_.pylons = g.hit_pylons, s.hit_rules_.car_limit = g.hit_car_limit;
        s.hit_rules_.wall_limit = g.hit_wall_limit, s.hit_rules_.penalty = g.hit_penalty;
        s.aid_race_.course_kind = g.aid_course_kind;
        s.aid_race_.speed_cap = g.aid_speed_cap;
        s.aid_race_.start_cap = g.aid_start_cap, s.aid_race_.fuel_cap = g.aid_fuel_cap, s.aid_race_.start_speed = g.aid_start_speed;
        s.aid_race_.lap_length = F::raw(g.aid_lap_length_bits);

        const size_t n = cars.size();
        sized(s.gx_, n, "record vector mismatch");
        sized(s.blocks_, n, "param block vector mismatch");
        sized(s.bodies_, n, "body vector mismatch");
        sized(s.extra_, n, "extra vector mismatch");
        sized(s.equipment_, n, "equipment vector mismatch");
        sized(s.states_, n, "published state vector mismatch");
        // The lazy per-car vectors (the mail, the wheel options, the pit headings, the caller, the start counters,
        // the pace, the back crossings) are dense here whatever the captured race had lazily grown to: the capture
        // reads beyond a short vector as the empty fill, which is what the sim's own reads default to there (the
        // wheel force's strength and factor 1, the flags 0), so a dense install is the same race.
        s.mail_.resize(n);
        s.wheel_options_.resize(n, {gt3r::s16(1), gt3r::s16(1)});
        s.hold_heading_.resize(n);
        s.line_heading_.resize(n);
        s.pit_by_caller_.resize(n, 0);
        s.start_counters_.resize(n, 0);
        s.pace_kmh_.resize(n, 0);
        s.back_.resize(n, 0);
        for (size_t i = 0; i < n; ++i) {
            const CarSnapshot& c = cars[i];
            s.cars_[i] = c.car;
            s.gx_[i] = c.x;
            s.blocks_[i] = c.block;
            s.bodies_[i] = c.body;
            sim::Session::Extra& x = s.extra_[i];
            x.checkpoint = c.checkpoint, x.last_v = c.last_v, x.has_v = c.has_v != 0;
            std::copy(c.kinds.begin(), c.kinds.end(), std::begin(x.kinds));
            std::copy(c.materials.begin(), c.materials.end(), std::begin(x.materials));
            x.prev_buttons = c.prev_buttons;
            std::copy(c.spin.begin(), c.spin.end(), std::begin(x.spin));
            std::copy(c.rest_drop.begin(), c.rest_drop.end(), std::begin(x.rest_drop));
            for (int k = 0; k < 4; ++k) x.rest_set[k] = c.rest_set[k] != 0, x.airborne[k] = c.airborne[k] != 0;
            x.contact = c.contact, x.contact_kind = c.contact_kind, x.contact_car = c.contact_car;
            x.wall_hit = c.wall_hit, x.car_hit = c.car_hit;
            s.mail_[i] = c.mail;
            s.wheel_options_[i] = c.wheel_options;
            s.hold_heading_[i] = c.hold_heading_valid ? std::optional<F>(F::raw(c.hold_heading_bits)) : std::nullopt;
            s.line_heading_[i] = c.line_heading_valid ? std::optional<F>(F::raw(c.line_heading_bits)) : std::nullopt;
            s.pit_by_caller_[i] = c.pit_by_caller;
            s.start_counters_[i] = c.start_counter;
            s.pace_kmh_[i] = c.pace_kmh;
            s.back_[i] = c.back_crossings;
            s.equipment_[i] = c.equipment;
            s.states_[i] = c.published;
        }
    }
};

struct PitsAccess {
    static PitSnapshot capture(const ai::PitStops& p) {
        PitSnapshot out;
        out.japan = p.japan_ ? 1 : 0;
        out.step_rate_fifty = p.rate_.fifty() ? 1 : 0;
        need(p.axle_.size() == 4, "axle layout unexpected");
        for (size_t k = 0; k < 4; ++k) out.axle[k] = p.axle_[k];
        const size_t n = p.cars_.size();
        out.cars.resize(n);
        for (size_t i = 0; i < n; ++i) {
            PitCarSnapshot& c = out.cars[i];
            c.car = p.cars_[i];
            c.last_d_bits = p.last_d_[i].bits;
            c.last_lap = p.last_lap_[i], c.stops = p.stops_[i], c.lap_state = p.lap_state_[i];
            c.records = p.records_[i];
            c.default_choice = p.default_choice_[i] ? 1 : 0;
            if (p.pending_[i]) {
                c.pending_valid = 1;
                c.pending = {p.pending_[i]->command, p.pending_[i]->front, p.pending_[i]->rear, p.pending_[i]->fuel};
            }
            c.took_default = p.took_default_[i] ? 1 : 0, c.recorded = p.recorded_[i] ? 1 : 0;
        }
        return out;
    }

    static void install(ai::PitStops& p, const PitSnapshot& in) {
        need(p.japan_ == (in.japan != 0), "release mismatch against the rebuilt race");
        need(p.rate_.fifty() == (in.step_rate_fifty != 0), "step rate mismatch against the rebuilt race");
        need(in.cars.size() == p.cars_.size(), "pit car count mismatch against the rebuilt race");
        for (size_t k = 0; k < 4; ++k) p.axle_[k] = in.axle[k];
        for (size_t i = 0; i < in.cars.size(); ++i) {
            const PitCarSnapshot& c = in.cars[i];
            p.cars_[i] = c.car;
            p.last_d_[i] = F::raw(c.last_d_bits);
            p.last_lap_[i] = c.last_lap, p.stops_[i] = c.stops, p.lap_state_[i] = c.lap_state;
            p.records_[i] = c.records;
            p.default_choice_[i] = c.default_choice != 0;
            if (c.pending_valid) {
                ai::PitStops::Choice choice;
                choice.command = c.pending[0], choice.front = c.pending[1], choice.rear = c.pending[2], choice.fuel = c.pending[3];
                p.pending_[i] = choice;
            } else p.pending_[i].reset();
            p.took_default_[i] = c.took_default != 0, p.recorded_[i] = c.recorded != 0;
        }
    }
};

struct FlowAccess {
    static FlowSnapshot capture(const race::RaceFlow& f) {
        FlowSnapshot out;
        out.signal_start = f.signal_start_ ? 1 : 0;
        out.claims = f.claims_;
        out.cars = f.cars_;
        out.order.resize(f.order_.size());
        for (size_t i = 0; i < f.order_.size(); ++i) out.order[i] = u32(f.order_[i]);
        out.practice.resize(f.practice_.size());
        for (size_t i = 0; i < f.practice_.size(); ++i) out.practice[i] = u32(f.practice_[i]);
        out.hold = f.hold_, out.hold_total = f.hold_total_;
        out.clock = f.clock_;
        out.clock_running = f.clock_running_ ? 1 : 0;
        out.finishers = f.finishers_;
        out.step_rate_fifty = f.rate_.fifty() ? 1 : 0;
        out.player_finish_steps = f.player_finish_steps_, out.started_steps = f.started_steps_;
        return out;
    }

    static void install(race::RaceFlow& f, const FlowSnapshot& in) {
        need(in.cars.size() == f.cars_.size(), "flow car count mismatch against the rebuilt race");
        f.signal_start_ = in.signal_start != 0;
        need(in.claims.size() == f.claims_.size() || f.claims_.empty(), "flow claims mismatch against the rebuilt race");
        f.claims_ = in.claims;
        f.cars_ = in.cars;
        f.order_.resize(in.order.size());
        for (size_t i = 0; i < in.order.size(); ++i) f.order_[i] = in.order[i];
        f.practice_.resize(in.practice.size());
        for (size_t i = 0; i < in.practice.size(); ++i) f.practice_[i] = in.practice[i];
        f.hold_ = in.hold, f.hold_total_ = in.hold_total;
        f.clock_ = in.clock;
        f.clock_running_ = in.clock_running != 0;
        f.finishers_ = in.finishers;
        need(f.rate_.fifty() == (in.step_rate_fifty != 0), "step rate mismatch against the rebuilt race");
        f.player_finish_steps_ = in.player_finish_steps, f.started_steps_ = in.started_steps;
    }
};

// ---- the public capture/install ---------------------------------------------------------------------------------

void capture_session(const sim::Session& session, SessionGlobalState& global, std::vector<CarSnapshot>& cars) {
    SessionAccess::capture(session, global, cars);
}
FieldSnapshot capture_field(const sim::ai::Field& field) { return FieldAccess::capture(field); } // (sim/ai/drivers.cpp)
PitSnapshot capture_pits(const sim::ai::PitStops& pits) { return PitsAccess::capture(pits); }
FlowSnapshot capture_flow(const race::RaceFlow& flow) { return FlowAccess::capture(flow); }

void install_session(sim::Session& session, const SessionGlobalState& global, const std::vector<CarSnapshot>& cars) {
    SessionAccess::install(session, global, cars);
}
void install_field(sim::ai::Field& field, const FieldSnapshot& state) { FieldAccess::install(field, state); }
void install_pits(sim::ai::PitStops& pits, const PitSnapshot& state) { PitsAccess::install(pits, state); }
void install_flow(race::RaceFlow& flow, const FlowSnapshot& state) { FlowAccess::install(flow, state); }

RaceSnapshot capture_snapshot(const sim::Session& session, const sim::ai::Field* field, const sim::ai::PitStops* pits,
                              const race::RaceFlow& flow) {
    RaceSnapshot out;
    SessionAccess::capture(session, out.global, out.cars);
    if (field) out.field = FieldAccess::capture(*field);
    if (pits) out.pits = PitsAccess::capture(*pits);
    out.flow = FlowAccess::capture(flow);
    return out;
}

void install_snapshot(sim::Session& session, sim::ai::Field* field, sim::ai::PitStops* pits, race::RaceFlow& flow,
                      const RaceSnapshot& state) {
    SessionAccess::install(session, state.global, state.cars);
    if (state.field) {
        need(field != nullptr, "snapshot has drivers the rebuilt race does not");
        FieldAccess::install(*field, *state.field);
    }
    if (state.pits) {
        need(pits != nullptr, "snapshot has pit stops the rebuilt race does not");
        PitsAccess::install(*pits, *state.pits);
    }
    FlowAccess::install(flow, state.flow);
}

} // namespace gt4r::sim::suspend
