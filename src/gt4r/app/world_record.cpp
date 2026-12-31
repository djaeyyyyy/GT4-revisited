#include "gt4r/app/world_record.h"

#include "base/gzip.h"
#include "gt4r/race/replay_file.h"
#include "gt4r/formats/db/event_paints.h"

#include <cstring>

namespace gt4r {

namespace {

using race::ByteReader;
using race::ByteWriter;

void put_vec(ByteWriter& w, const race::Vec3& v) { w.f(v.x), w.f(v.y), w.f(v.z); }
race::Vec3 get_vec(ByteReader& r) {
    race::Vec3 v;
    v.x = r.f(), v.y = r.f(), v.z = r.f();
    return v;
}

void put_equipment(ByteWriter& w, const sim::Equipment& e) {
    w.bytes(e.bytes);
    w.u32v(u32(e.grip_front)), w.u32v(u32(e.grip_front >> 32)), w.u32v(u32(e.grip_rear)), w.u32v(u32(e.grip_rear >> 32));
}
sim::Equipment get_equipment(ByteReader& r) {
    sim::Equipment e;
    const ByteSpan b = r.bytes(e.bytes.size());
    std::copy(b.begin(), b.end(), e.bytes.begin());
    const u64 f = r.u32v() | u64(r.u32v()) << 32, g = r.u32v() | u64(r.u32v()) << 32;
    e.grip_front = db::PartId(f), e.grip_rear = db::PartId(g);
    return e;
}

void put_entry(ByteWriter& w, const WorldEntry& e) {
    w.str(e.label), w.u32v(e.paint), w.s32v(e.grid_place);
    w.u8v(e.automatic), w.s32v(e.pedal_style), w.u8v(e.asm_on), w.u8v(e.tcs_on), w.u8v(e.wheel_aid), w.u8v(e.driver);
    w.f(e.start_speed);
    w.u8v(e.equipment.has_value());
    if (e.equipment) put_equipment(w, *e.equipment);
    w.u8v(e.condition.has_value());
    if (e.condition) w.bytes(*e.condition);
    w.str(e.wing), w.str(e.wheel), w.s32v(e.start_kind), w.f(e.start_distance);
    w.u8v(e.place.has_value());
    if (e.place) put_vec(w, e.place->pos), w.f(e.place->heading);
    w.u8v(e.remote);
}
WorldEntry get_entry(ByteReader& r) {
    WorldEntry e;
    e.label = r.str(256), e.paint = r.u32v(), e.grid_place = r.s32v();
    e.automatic = r.u8v(), e.pedal_style = r.s32v(), e.asm_on = r.u8v(), e.tcs_on = r.u8v(), e.wheel_aid = r.u8v(), e.driver = r.u8v();
    e.start_speed = r.f();
    if (r.u8v()) e.equipment = get_equipment(r);
    if (r.u8v()) {
        std::array<u8, 0x20> c{};
        const ByteSpan b = r.bytes(c.size());
        std::copy(b.begin(), b.end(), c.begin());
        e.condition = c;
    }
    e.wing = r.str(256), e.wheel = r.str(256), e.start_kind = r.s32v(), e.start_distance = r.f();
    if (r.u8v()) {
        course::Runway::Place p;
        p.pos = get_vec(r), p.heading = r.f();
        e.place = p;
    }
    e.remote = r.u8v();
    return e;
}

void put_pace(ByteWriter& w, const sim::ai::Pace& p) {
    w.bytes(p.throttle), w.bytes(p.brake), w.bytes(p.corner);
    for (float v : {p.slow, p.slow_start, p.slow_full, p.fast, p.fast_start, p.fast_full, p.global}) w.f(v);
    for (u8 v : {p.band_global, p.band_mode, p.slow_pct, p.slow_start_m, p.slow_full_10m, p.fast_pct, p.fast_start_m, p.fast_full_10m}) w.u8v(v);
    w.u8v(p.random_spread), w.u8v(p.standing_start), w.u8v(p.start_speed);
    for (s16 d : p.start_delay) w.u16v(u16(d));
    w.u8v(p.contact), w.u8v(p.solo), w.u8v(p.strip), w.u8v(p.start_look);
}
sim::ai::Pace get_pace(ByteReader& r) {
    sim::ai::Pace p;
    for (std::array<u8, 4>* a : {&p.throttle, &p.brake, &p.corner}) {
        const ByteSpan b = r.bytes(4);
        std::copy(b.begin(), b.end(), a->begin());
    }
    for (float* v : {&p.slow, &p.slow_start, &p.slow_full, &p.fast, &p.fast_start, &p.fast_full, &p.global}) *v = r.f();
    for (u8* v : {&p.band_global, &p.band_mode, &p.slow_pct, &p.slow_start_m, &p.slow_full_10m, &p.fast_pct, &p.fast_start_m, &p.fast_full_10m}) *v = r.u8v();
    p.random_spread = r.u8v(), p.standing_start = r.u8v(), p.start_speed = r.u8v();
    for (s16& d : p.start_delay) d = s16(r.u16v());
    p.contact = r.u8v(), p.solo = r.u8v(), p.strip = r.u8v(), p.start_look = r.u8v();
    return p;
}

void put_setup(ByteWriter& w, const WorldSetup& s, u32 version) {
    w.str(s.course);
    w.u32v(u32(s.entries.size()));
    for (const WorldEntry& e : s.entries) put_entry(w, e);
    w.u8v(s.smoke), w.u8v(s.reflection), w.u8v(s.drivers), w.u8v(s.rail);
    put_pace(w, s.pace);
    w.u8v(s.event_grips);
    w.u32v(u32(s.event_row.size())), w.bytes(s.event_row);
    w.u8v(u8(s.conductor)), w.s32v(s.section);
    w.u8v(s.pit_rule.pits), w.s32v(s.pit_rule.mode);
    w.u8v(s.own_hold), w.s32v(s.lan_wear), w.s32v(s.lan_boost), w.s32v(s.laps), w.s32v(s.players);
    w.u8v(s.split_screen), w.u8v(s.showroom_wheels), w.u8v(s.computer_player), w.u8v(s.computer_cars);
    for (u16 v : s.bspec_book) w.u16v(v);
    w.u8v(s.bspec_info.has_value());
    if (s.bspec_info) w.bytes(*s.bspec_info);
    w.bytes(s.bspec_course_marks), w.u8v(s.bspec_course_known);
    w.u32v(u32(s.options.size()));
    for (const auto& [key, value] : s.options) {
        w.str(key);
        w.u8v(u8(value.index()));
        if (const s32* i = std::get_if<s32>(&value)) w.s32v(*i);
        else if (const float* f = std::get_if<float>(&value)) w.f(*f);
        else w.str(std::get<std::string>(value));
    }
    w.u8v(s.your_music), w.u8v(s.remember_song);
    if (version >= WorldRecord::kVersionTireWear) w.u8v(u8(s.tire_wear));
    if (version >= WorldRecord::kVersionFuelUsage) w.u8v(u8(s.fuel_usage));
}
WorldSetup get_setup(ByteReader& r, u32 version) {
    WorldSetup s;
    s.course = r.str(256);
    const u32 n = r.u32v();
    if (n > 32) throw FormatError("race record: too many cars");
    for (u32 i = 0; i < n; ++i) s.entries.push_back(get_entry(r));
    s.smoke = r.u8v(), s.reflection = r.u8v(), s.drivers = r.u8v(), s.rail = r.u8v();
    s.pace = get_pace(r);
    s.event_grips = r.u8v();
    const u32 row = r.u32v();
    if (row > 0x1000) throw FormatError("race record: a bad event row");
    const ByteSpan rb = r.bytes(row);
    s.event_row.assign(rb.begin(), rb.end());
    s.conductor = race::Conductor(r.u8v()), s.section = r.s32v();
    s.pit_rule.pits = r.u8v(), s.pit_rule.mode = r.s32v();
    s.own_hold = r.u8v(), s.lan_wear = r.s32v(), s.lan_boost = r.s32v(), s.laps = r.s32v(), s.players = r.s32v();
    s.split_screen = r.u8v(), s.showroom_wheels = r.u8v(), s.computer_player = r.u8v(), s.computer_cars = r.u8v();
    for (u16& v : s.bspec_book) v = r.u16v();
    if (r.u8v()) {
        std::array<u8, 0x40> info{};
        const ByteSpan b = r.bytes(info.size());
        std::copy(b.begin(), b.end(), info.begin());
        s.bspec_info = info;
    }
    const ByteSpan marks = r.bytes(s.bspec_course_marks.size());
    std::copy(marks.begin(), marks.end(), s.bspec_course_marks.begin());
    s.bspec_course_known = r.u8v();
    const u32 options = r.u32v();
    if (options > 4096) throw FormatError("race record: too many options");
    for (u32 i = 0; i < options; ++i) {
        std::string key = r.str(256);
        const u8 kind = r.u8v();
        if (kind == 0) s.options[key] = r.s32v();
        else if (kind == 1) s.options[key] = r.f();
        else if (kind == 2) s.options[key] = r.str(4096);
        else throw FormatError("race record: an option of a kind not known");
    }
    s.your_music = r.u8v(), s.remember_song = r.u8v();
    if (version >= WorldRecord::kVersionTireWear) {
        const u8 setting = r.u8v();
        if (setting > u8(TireWearSetting::Four)) throw FormatError("race record: a tire wear setting not known");
        s.tire_wear = TireWearSetting(setting);
    }
    if (version >= WorldRecord::kVersionFuelUsage) {
        const u8 setting = r.u8v();
        if (setting > u8(FuelUsageSetting::Four)) throw FormatError("race record: a fuel usage setting not known");
        s.fuel_usage = FuelUsageSetting(setting);
    }
    return s;
}

constexpr char kMagic[] = "GT4RWREC";

} // namespace

Bytes WorldRecord::encode() const { return encode_with_log(log); }

Bytes WorldRecord::encode_with_log(ByteSpan bytes) const {
    const u32 version = setup.behavior ? kEventVersion
                        : setup.fuel_usage != FuelUsageSetting::Default ? kVersionFuelUsage
                        : setup.tire_wear != TireWearSetting::Default ? kVersionTireWear
                                                                    : kVersion;
    ByteWriter w;
    put_setup(w, setup, version);
    w.u32v(u32(overrides.size()));
    for (const std::optional<WorldEntry>& o : overrides) {
        w.u8v(o.has_value());
        if (o) put_entry(w, *o);
    }
    w.u32v(u32(choices.size()));
    for (const RaceWorld::PlayerChoice& c : choices) {
        w.u8v(c.automatic), w.u8v(c.asm_on), w.u8v(c.tcs_on), w.u8v(c.wheel_aid), w.u8v(c.wheel_lock);
        w.u16v(u16(c.wheel_strength)), w.u16v(u16(c.wheel_assist));
    }
    w.u32v(u32(commands.size()));
    for (const auto& [pace, overtake] : commands) w.s32v(pace), w.u8v(overtake);
    w.u8v(computer_player);
    w.u32v(steps);
    w.u32v(u32(end.size()));
    for (const race::Vec3& v : end) put_vec(w, v);
    // Version 4 adds the event definition after the step rate. All versions
    // can end with livery references for the initial grid and replacements.
    ByteWriter paints;
    auto remember = [&](size_t i, const WorldEntry& e) {
        if (auto p = db::installed_event_paint(e.label, int(e.paint))) {
            paints.u8v(u8(i)), paints.u8v(u8(p->finish)), paints.str(p->id);
        }
    };
    for (size_t i = 0; i < setup.entries.size(); ++i) remember(i, setup.entries[i]);
    for (size_t i = 0; i < overrides.size(); ++i)
        if (overrides[i]) remember(i + 32, *overrides[i]);
    const bool rate = setup.rate.hz != 60 || setup.behavior || !paints.b.empty();
    const std::string behavior = setup.behavior ? setup.behavior->source.serialize() : std::string();
    w.u32v(u32(bytes.size()));
    // Room for the log and everything after it, so growing the buffer cannot copy the whole log.
    w.b.reserve(w.b.size() + bytes.size() + rate + (setup.behavior ? 4 + behavior.size() : 0) + paints.b.size());
    w.bytes(bytes);
    if (rate) w.u8v(u8(setup.rate.hz));
    if (setup.behavior) w.str(behavior);
    if (!paints.b.empty()) w.bytes(paints.b);
    ByteWriter out;
    for (const char* c = kMagic; *c; ++c) out.u8v(u8(*c));
    out.u32v(version | (setup.pit_ghosting && setup.entries.size() > 6 ? kPitGhosting : 0));
    out.u32v(u32(w.b.size()));
    const Bytes packed = gt3r::deflate_zlib(w.b);
    out.u32v(u32(packed.size()));
    out.bytes(packed);
    return std::move(out.b);
}

WorldRecord WorldRecord::decode(ByteSpan b) {
    if (b.size() < 20 || std::memcmp(b.data(), kMagic, 8) != 0) throw FormatError("race record: not one");
    const u32 header = rd32(b, 8), version = header & ~kPitGhosting;
    if (version < kVersion || version > kEventVersion) throw race::ReplayTooOld(race::kReplayTooOld);
    const u32 size = rd32(b, 12), packed = rd32(b, 16);
    if (size > (1u << 30) || 20 + u64(packed) > b.size() || packed < 6) throw FormatError("race record: bad sizes");
    // (zlib: a two-byte header, the raw stream, the checksum.)
    const Bytes body = gt3r::inflate_raw(b.subspan(22, packed - 2), size);
    ByteReader r{body};
    WorldRecord w;
    w.setup = get_setup(r, version);
    w.setup.pit_ghosting = (header & kPitGhosting) != 0;
    const u32 overrides = r.u32v();
    if (overrides > 32) throw FormatError("race record: too many overrides");
    for (u32 i = 0; i < overrides; ++i) w.overrides.push_back(r.u8v() ? std::optional<WorldEntry>(get_entry(r)) : std::nullopt);
    const u32 choices = r.u32v();
    if (choices > 32) throw FormatError("race record: too many choices");
    for (u32 i = 0; i < choices; ++i) {
        RaceWorld::PlayerChoice c;
        c.automatic = r.u8v(), c.asm_on = r.u8v(), c.tcs_on = r.u8v(), c.wheel_aid = r.u8v(), c.wheel_lock = r.u8v();
        c.wheel_strength = gt3r::s16(r.u16v()), c.wheel_assist = gt3r::s16(r.u16v());
        w.choices.push_back(c);
    }
    const u32 commands = r.u32v();
    if (commands > 32) throw FormatError("race record: too many commands");
    for (u32 i = 0; i < commands; ++i) {
        const int pace = r.s32v();
        w.commands.emplace_back(pace, r.u8v() != 0);
    }
    w.computer_player = r.u8v();
    w.steps = r.u32v();
    const u32 cars = r.u32v();
    if (cars > 32) throw FormatError("race record: too many cars");
    for (u32 i = 0; i < cars; ++i) w.end.push_back(get_vec(r));
    const u32 log = r.u32v();
    const ByteSpan lb = r.bytes(log);
    w.log.assign(lb.begin(), lb.end());
    if (r.at < r.d.size()) {
        w.setup.rate.hz = r.u8v();
        if (w.setup.rate.hz != 50 && w.setup.rate.hz != 60) throw FormatError("race record: a step rate not known");
    }
    if (version == kEventVersion) {
        std::string error;
        w.setup.behavior = gt3r::rules::read(gt3r::IniDocument::parse(r.str(128 * 1024)), "", error);
        if (!w.setup.behavior || w.setup.lan_wear >= 0 || w.setup.players != 1 ||
            w.setup.split_screen || w.setup.rail || w.setup.conductor != race::Conductor::Other)
            throw FormatError("race record: invalid offline rules " + error);
    }
    while (r.at < r.d.size()) {
        const size_t i = r.u8v();
        const int fallback = r.u8v();
        WorldEntry* entry = i < w.setup.entries.size() ? &w.setup.entries[i] :
                            i >= 32 && i - 32 < w.overrides.size() && w.overrides[i - 32] ? &*w.overrides[i - 32] : nullptr;
        if (!entry) throw FormatError("race record: unknown car for a livery");
        const int pick = db::EventPaint{entry->label, r.str(1024), fallback}.pick();
        entry->paint = u32(pick < 0 ? fallback : pick);
    }
    return w;
}

} // namespace gt4r
