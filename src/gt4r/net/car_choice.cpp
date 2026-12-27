#include "gt4r/net/car_choice.h"

#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/db/mod_wheels.h"
#include "gt4r/sim/car_spec.h"
#include "gt4r/sim/convert.h"
#include "gt4r/sim/race_tires.h"
#include "gt4r/sim/showroom.h"
#include "vfs/mod_wheels.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace gt4r::net {

namespace {

// A garage car may use a downloaded wheel or the stock one here. No other missing
// equipment qualifies, even another WHEEL row with a different label.
bool fitted_mod_wheel(const CarChoice& c) {
    return c.garage && !c.wheel.empty() && c.equipment.part(sim::Equipment::Wheel) ==
           db::part_id(u32(db::PartTable::Wheel), db::mod_row_id(c.wheel, "WHEEL", 0));
}

u64 fnv(ByteSpan b, u64 h = 0xCBF29CE484222325ull) {
    for (u8 v : b) h = (h ^ v) * 0x100000001B3ull;
    return h;
}

// The equipment's part slots and the parts table each takes (sim/equipment.h).
struct SlotTable {
    u32 slot;
    db::PartTable table;
};
constexpr SlotTable kSlots[] = {
    {sim::Equipment::Brake, db::PartTable::Brake},
    {sim::Equipment::BrakeController, db::PartTable::BrakeController},
    {sim::Equipment::Chassis, db::PartTable::Chassis},
    {sim::Equipment::Engine, db::PartTable::Engine},
    {sim::Equipment::Drivetrain, db::PartTable::Drivetrain},
    {sim::Equipment::Gear, db::PartTable::Gear},
    {sim::Equipment::Suspension, db::PartTable::Suspension},
    {sim::Equipment::Lsd, db::PartTable::Lsd},
    {sim::Equipment::FrontTire, db::PartTable::FrontTire},
    {sim::Equipment::RearTire, db::PartTable::RearTire},
    {sim::Equipment::Steer, db::PartTable::Steer},
    {sim::Equipment::Lightweight, db::PartTable::Lightweight},
    {sim::Equipment::RacingModify, db::PartTable::RacingModify},
    {sim::Equipment::PortPolish, db::PartTable::PortPolish},
    {sim::Equipment::EngineBalance, db::PartTable::EngineBalance},
    {sim::Equipment::Displacement, db::PartTable::Displacement},
    {sim::Equipment::Computer, db::PartTable::Computer},
    {sim::Equipment::NaTune, db::PartTable::NaTune},
    {sim::Equipment::TurbineKit, db::PartTable::TurbineKit},
    {sim::Equipment::Flywheel, db::PartTable::Flywheel},
    {sim::Equipment::Clutch, db::PartTable::Clutch},
    {sim::Equipment::PropellerShaft, db::PartTable::PropellerShaft},
    {sim::Equipment::Muffler, db::PartTable::Muffler},
    {sim::Equipment::Intercooler, db::PartTable::Intercooler},
    {sim::Equipment::Ascc, db::PartTable::Ascc},
    {sim::Equipment::Tcsc, db::PartTable::Tcsc},
    {sim::Equipment::Wheel, db::PartTable::Wheel},
    {sim::Equipment::Nos, db::PartTable::Nos},
    {sim::Equipment::Wing, db::PartTable::Wing},
    {sim::Equipment::Supercharger, db::PartTable::Supercharger},
};

// The equipment of the fitted parts' own settings: those of `eq`.
bool default_settings(db::SpecDb& db, const sim::Program& program, const sim::Equipment& eq, sim::Equipment& def) {
    db::CarParts parts;
    parts.car_id = db::part_row_id(eq.part(sim::Equipment::Car));
    for (const SlotTable& s : kSlots)
        if (u32(s.table) >= 1 && u32(s.table) <= 26) parts.parts[u32(s.table) - 1] = eq.part(s.slot);
    if (!sim::parts_equipment(db, parts, def)) return false;
    sim::computed_gears(db, program, def);
    return true;
}

// The settings the pages give, by their places in the equipment.
constexpr std::pair<u32, u32> kSettings[] = {
    {sim::Equipment::GearRatios, sim::Equipment::Turbo},                    // the gears, torque split, brakes and downforce
    {sim::Equipment::CamberFront, sim::Equipment::CamberRear + 1},
    {sim::Equipment::RideFront, sim::Equipment::MotionFront},               // ride height, toe, springs
    {sim::Equipment::Dampers, sim::Equipment::BallastPlace + 1},            // dampers, bars, differential, aids, ballast
};

void with_equipment(CarChoice& c, const sim::Equipment& eq) {
    if (!c.garage) c.garage = c.lobby_setup = true, c.condition = new_condition(), c.tire = -1;
    c.equipment = eq;
}

constexpr u8 kAsccLimits[4] = {0x04, 0x0A, 0x0F, 0x15};

} // namespace

std::array<u8, 0x20> new_condition() {
    std::array<u8, 0x20> c{};
    c[0x14] = 1; // (its "no wear at all")
    return c;
}

std::string settings_problem(db::SpecDb& db, const sim::Program& program, const sim::Equipment& eq) {
    using E = sim::Equipment;
    // The fitted parts' defaults.
    E def;
    if (!default_settings(db, program, eq, def)) return "no such car";
    auto row = [&](u32 slot) { return db::part_row(db, eq.part(slot)); };
    auto at = [](ByteSpan r, size_t o) { return o < r.size() ? int(r[o]) : 0; };
    auto word = [&](ByteSpan r, size_t o) { return at(r, o) | at(r, o + 1) << 8; };
    std::string why;
    auto byte = [&](u32 o, int lo, int hi, const char* what) {
        const int v = eq.b(o);
        bool ok = v == def.b(o) || (lo <= v && v <= hi);
        if (!ok && lo > hi) ok = gt3r::s8(lo) <= gt3r::s8(v) && gt3r::s8(v) <= gt3r::s8(hi); // (a signed range)
        if (!ok && why.empty()) why = std::string("a setting out of its range (") + what + ")";
    };
    auto half = [&](u32 o, int lo, int hi, const char* what) {
        const int v = eq.h(o);
        if (v != def.h(o) && (v < lo || v > hi) && why.empty()) why = std::string("a setting out of its range (") + what + ")";
    };
    const ByteSpan brake = row(E::BrakeController), train = row(E::Drivetrain), body = row(E::RacingModify), lsd = row(E::Lsd), susp = row(E::Suspension),
                   ascc = row(E::Ascc), tcsc = row(E::Tcsc), nos = row(E::Nos), gear = row(E::Gear), wing = row(E::Wing);
    byte(E::BrakeFront, 1, at(brake, 3), "brakes"), byte(E::BrakeRear, 1, at(brake, 7), "brakes");
    byte(E::TorqueSplit, at(train, 0x12), at(train, 0x13), "torque split");
    byte(E::DownforceFront, at(body, 0x0D) + at(wing, 3), at(body, 0x0E) + at(wing, 4), "downforce");
    byte(E::DownforceRear, at(body, 0x10) + at(wing, 3), at(body, 0x11) + at(wing, 4), "downforce");
    for (u32 i = 0; i < 6; ++i) byte(E::Turbo + i, 1, 0, "turbo");
    static constexpr u8 kLsd[6] = {0x04, 0x10, 0x08, 0x14, 0x0C, 0x18};
    for (u32 i = 0; i < 6; ++i) byte(E::LsdSettings + i, at(lsd, kLsd[i]), at(lsd, kLsd[i] + 1u), "differential");
    byte(E::CamberFront, at(susp, 0x0F), at(susp, 0x10), "camber"), byte(E::CamberRear, at(susp, 0x12), at(susp, 0x13), "camber");
    half(E::RideFront, word(susp, 0), word(susp, 2), "ride height"), half(E::RideRear, word(susp, 6), word(susp, 8), "ride height");
    byte(E::ToeFront, at(susp, 0x27), at(susp, 0x28), "toe"), byte(E::ToeRear, at(susp, 0x2A), at(susp, 0x2B), "toe");
    byte(E::SpringFront, at(susp, 0x34), at(susp, 0x35), "springs"), byte(E::SpringRear, at(susp, 0x37), at(susp, 0x38), "springs");
    byte(E::MotionFront, 1, 0, "suspension"), byte(E::MotionRear, 1, 0, "suspension");
    static constexpr u8 kDamper[8] = {0x48, 0x48, 0x4F, 0x4F, 0x56, 0x56, 0x5D, 0x5D};
    for (u32 i = 0; i < 8; ++i) byte(E::Dampers + i, 1, at(susp, kDamper[i]), "dampers");
    byte(E::AntiRollFront, 1, at(susp, 0x66), "anti-roll bars"), byte(E::AntiRollRear, 1, at(susp, 0x6A), "anti-roll bars");
    // (0: the aid off.)
    for (u32 i = 0; i < 4; ++i) byte(E::AsccIndices + i, 0, ascc.empty() ? 0 : at(ascc, kAsccLimits[i]), "ASM");
    byte(E::TcscIndex, 0, tcsc.empty() ? 0 : at(tcsc, 6), "TCS");
    byte(E::Ballast, 0, 200, "ballast");
    if (const int place = gt3r::s8(eq.b(E::BallastPlace)); (place < -50 || place > 50) && why.empty()) why = "a setting out of its range (ballast)";
    // (Without a kit the strength is not read: a kit taken off leaves the strength it was set to.)
    if (!nos.empty()) byte(E::NosSetting, 0, std::max({at(nos, 5), at(nos, 6), at(nos, 7)}), "nitrous");
    // What no page sets.
    half(E::OutputFactor, 1, 0, "output");
    for (u32 o : {u32(E::WeightPct), u32(E::PowerPct), 0x164u}) byte(o, 1, 0, "output");
    byte(E::GripAdd, 0, 1, "body stiffness"); // (1: the body's stiffness work done)
    // The gears.
    const int gears = std::clamp(at(gear, 0x24), 0, 7);
    if (at(gear, 0x25)) {
        half(E::FinalDrive, word(gear, 0x18), word(gear, 0x1A), "gears"), half(E::FinalDrive2, word(gear, 0x18), word(gear, 0x1A), "gears");
        byte(E::GearSlider, at(gear, 0x26), at(gear, 0x27), "gears");
        // (The set the slider made, with the final drive it was made with: a final drive changed since leaves the ratios.)
        E set = eq;
        set.set_h(E::FinalDrive, eq.h(E::FinalDrive2));
        sim::computed_gears(db, program, set);
        auto ratio = [&](int g) { return int(s16(set.h(E::GearRatios + 2 * u32(g)))); };
        for (int g = 0; g <= gears; ++g) {
            const int lo = g == 0 || g == gears ? ratio(g) * 7 / 8 : (2 * ratio(g) + ratio(g + 1)) / 3;
            const int hi = g <= 1 ? ratio(g) * 9 / 8 : (ratio(g - 1) + 2 * ratio(g)) / 3;
            half(E::GearRatios + 2 * u32(g), std::min(lo, ratio(g)) * 3 / 4, std::max(hi, ratio(g)) * 4 / 3, "gears");
        }
    } else {
        half(E::FinalDrive, 1, 0, "gears"), byte(E::GearSlider, 1, 0, "gears");
        for (int g = 0; g <= 11; ++g) half(E::GearRatios + 2 * u32(g), 1, 0, "gears");
    }
    return why;
}

std::string settings_text(const sim::Equipment& eq) {
    static const char* const kHex = "0123456789abcdef";
    std::string out;
    for (const auto& [from, to] : kSettings)
        for (u32 o = from; o < to; ++o) out += kHex[eq.bytes[o] >> 4], out += kHex[eq.bytes[o] & 15];
    return out;
}

bool CarChoice::operator==(const CarChoice& o) const {
    return label == o.label && paint == o.paint && tire == o.tire && garage == o.garage && lobby_setup == o.lobby_setup && equipment.bytes == o.equipment.bytes && condition == o.condition &&
           automatic == o.automatic && asm_on == o.asm_on && tcs_on == o.tcs_on && wheel_aid == o.wheel_aid && driver == o.driver && digest == o.digest &&
           package == o.package && package_size == o.package_size && donor == o.donor && livery == o.livery && livery_size == o.livery_size && colour == o.colour &&
           wheel == o.wheel && wheels == o.wheels;
}

bool write_choice(gt3r::net::Writer& w, const CarChoice& c) {
    w.str(c.label);
    w.u8_(c.paint);
    w.u8_(u8(c.tire + 1));
    w.u8_(u8((c.automatic ? 1 : 0) | (c.asm_on ? 2 : 0) | (c.tcs_on ? 4 : 0) | (c.wheel_aid ? 8 : 0) |
             (c.garage ? 16 : 0) | (c.garage && c.lobby_setup ? 32 : 0) | (!c.wheel.empty() ? 64 : 0)));
    w.u8_(c.driver);
    w.u32_(u32(c.digest)), w.u32_(u32(c.digest >> 32));
    if (c.garage) {
        w.bytes(c.equipment.bytes);
        w.bytes(c.condition);
    }
    if (!c.wheel.empty()) w.str(c.wheel);
    if (!gt3r::game::write_wheel_offers(w, c.wheels)) return false;
    // A mod car's package after the rest (a reader that knows none stops before it).
    if (!c.package.empty()) w.u8_('P'), w.str(c.package), w.u32_(c.package_size), w.str(c.donor);
    else if (!c.donor.empty()) w.u8_('D'), w.str(c.donor); // (a mod car that cannot be shared: what stands in for it)
    return true;
}

bool read_choice(gt3r::net::Reader& r, CarChoice& c, u8* next) {
    if (next) *next = 0;
    c.label = r.str();
    c.paint = r.u8_();
    c.tire = int(r.u8_()) - 1;
    const u8 flags = r.u8_();
    c.automatic = flags & 1, c.asm_on = flags & 2, c.tcs_on = flags & 4, c.wheel_aid = flags & 8, c.garage = flags & 16;
    c.lobby_setup = c.garage && (flags & 32);
    c.driver = r.u8_();
    const u32 lo = r.u32_(), hi = r.u32_();
    c.digest = u64(lo) | u64(hi) << 32;
    if (c.garage) {
        const ByteSpan eq = r.bytes(c.equipment.bytes.size()), cond = r.bytes(c.condition.size());
        if (!r.ok()) return false;
        std::copy(eq.begin(), eq.end(), c.equipment.bytes.begin());
        std::copy(cond.begin(), cond.end(), c.condition.begin());
    }
    c.wheel = (flags & 64) ? r.str() : std::string{};
    if ((flags & 64) && (!gt3r::valid_wheel_label(c.wheel) || !fitted_mod_wheel(c))) return false;
    if (!gt3r::game::read_wheel_offers(r, c.wheels)) return false;
    if (!c.wheel.empty() && !c.wheels.empty() && (c.wheels.size() != 1 || c.wheels.front().label != c.wheel)) return false;
    c.package.clear(), c.package_size = 0, c.donor.clear();
    if (r.ok() && r.remaining() > 0) {
        if (const u8 tag = r.u8_(); tag == 'P') {
            c.package = r.str(), c.package_size = r.u32_(), c.donor = r.str();
            if (c.package.size() != 64 || c.package_size > gt3r::net::kMaxPackage || c.donor.size() >= 0x40) return false;
            if (next && r.ok() && r.remaining() > 0) *next = r.u8_();
        } else if (tag == 'D') {
            c.donor = r.str();
            if (c.donor.size() >= 0x40) return false;
            if (next && r.ok() && r.remaining() > 0) *next = r.u8_();
        } else if (next) {
            *next = tag;
        }
    }
    return r.ok() && c.label.size() < 0x40 && c.tire <= 12 && c.driver <= 2;
}

CarBuilder::CarBuilder(db::SpecDb& db, const sim::Program& program, sim::FileReader read)
    : db_(db), program_(program), read_(std::move(read)), showroom_(std::make_unique<sim::Showroom>(db_, program_)) {}
CarBuilder::~CarBuilder() = default;

std::optional<sim::Equipment> CarBuilder::raced(const CarChoice& c, int course_kind, std::string* why) const {
    sim::Equipment eq;
    if (!sim::stock_car(db_, program_, c.label, eq)) {
        if (why) *why = "this disc has no car " + c.label;
        return std::nullopt;
    }
    if (c.garage) {
        if (c.equipment.part(sim::Equipment::Car) != eq.part(sim::Equipment::Car)) {
            if (why) *why = "the car's parts are another car's";
            return std::nullopt;
        }
        const auto stock_wheel = eq.part(sim::Equipment::Wheel);
        eq = c.equipment;
        if (fitted_mod_wheel(c) && !db_.mod_wheels().find(c.wheel)) eq.set_part(sim::Equipment::Wheel, stock_wheel);
    }
    sim::fit_race_tires(db_, read_, eq, course_kind, c.garage ? -1 : c.tire);
    eq.set_b(0x18, c.paint);
    return eq;
}

u64 CarBuilder::digest(const CarChoice& c) const {
    const std::optional<sim::Equipment> eq = raced(c, 0);
    if (!eq) return 0;
    sim::Spec spec;
    sim::Record rec;
    auto block = std::make_unique<sim::ParamBlock>();
    if (!showroom_->record(*eq, spec, rec, -1, block.get())) return 0;
    u64 h = fnv(block->bytes);
    if (c.garage) h = fnv(c.condition, h);
    return h ? h : 1;
}

std::string CarBuilder::problem(const CarChoice& c) const {
    std::string why;
    sim::Equipment stock;
    if (!sim::stock_car(db_, program_, c.label, stock)) return "this disc has no car " + c.label;
    if (c.garage) {
        if (c.equipment.part(sim::Equipment::Car) != stock.part(sim::Equipment::Car)) return "the car's parts are another car's";
        const std::vector<sim::FittingPart>& fit = fitting(stock.part(sim::Equipment::Car));
        for (const SlotTable& s : kSlots) {
            const db::PartId id = c.equipment.part(s.slot);
            if (id == db::kNoPart || id == stock.part(s.slot)) continue;
            if (db::part_table(id) != u32(s.table)) return std::string("a part of the wrong kind (") + db::part_table_name(u32(s.table)) + ")";
            if (s.slot == sim::Equipment::Wheel && fitted_mod_wheel(c)) continue; // raced() uses stock if missing
            if (db::part_row(db_, id).empty()) return std::string("a part this disc does not have (") + db::part_table_name(u32(s.table)) + ")";
            if (s.table == db::PartTable::Wheel || s.table == db::PartTable::Wing) continue;
            if (std::none_of(fit.begin(), fit.end(), [&](const sim::FittingPart& f) { return f.part == id; }))
                return std::string("a part that does not fit the car (") + db::part_table_name(u32(s.table)) + ")";
        }
        if (const std::string why = settings_problem(db_, program_, c.equipment); !why.empty()) return why;
    }
    const u64 here = digest(c);
    if (!here) return "the car cannot be built here";
    if (here != c.digest) return "the car is different on this disc";
    return {};
}

int CarBuilder::power(const CarChoice& c) const {
    const std::optional<sim::Equipment> eq = raced(c, 0);
    const std::optional<sim::ShowroomFigures> f = eq ? showroom_->figures(*eq) : std::nullopt;
    return f ? gt3r::ee::to_int(f->power) : 0;
}

std::array<int, 2> CarBuilder::tires(const CarChoice& c) const {
    const std::optional<sim::Equipment> eq = raced(c, 0);
    if (!eq) return {-1, -1};
    std::array<int, 2> out{};
    for (int axle = 0; axle < 2; ++axle) {
        const u8 k = sim::tire_kind(db_, *eq, axle);
        out[size_t(axle)] = k > 12 ? -1 : int(k);
    }
    return out;
}

std::vector<int> CarBuilder::tire_choices(const CarChoice& c) const {
    std::vector<int> out;
    sim::Equipment stock;
    if (!sim::stock_car(db_, program_, c.label, stock)) return out;
    const std::vector<sim::FittingPart>& fit = fitting(stock.part(sim::Equipment::Car));
    for (int k = 0; k <= 12; ++k)
        if (sim::fitting_part(fit, u32(db::PartTable::FrontTire), u8(k)) != db::kNoPart ||
            sim::fitting_part(fit, u32(db::PartTable::RearTire), u8(k)) != db::kNoPart)
            out.push_back(k);
    return out;
}

const std::vector<sim::FittingPart>& CarBuilder::fitting(db::PartId car) const {
    const auto it = fitting_.find(car);
    return it != fitting_.end() ? it->second : fitting_[car] = sim::fitting_parts(read_, db_, car);
}

bool CarBuilder::put_on_tires(CarChoice& c, int kind) const {
    const std::vector<int> has = tire_choices(c);
    if (std::find(has.begin(), has.end(), kind) == has.end()) return false;
    if (c.garage) sim::fit_race_tires(db_, read_, c.equipment, 0, kind);
    else c.tire = kind;
    return true;
}

bool CarBuilder::put_on_settings(CarChoice& c, const std::string& text) const {
    std::optional<sim::Equipment> eq = c.garage ? std::optional(c.equipment) : raced(c, 0);
    if (!eq) return false;
    auto digit = [](char h) { return h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : -1; };
    size_t at = 0;
    for (const auto& [from, to] : kSettings)
        for (u32 o = from; o < to; ++o, at += 2) {
            if (at + 2 > text.size()) return false;
            const int hi = digit(text[at]), lo = digit(text[at + 1]);
            if (hi < 0 || lo < 0) return false;
            eq->bytes[o] = u8(hi << 4 | lo);
        }
    if (at != text.size() || !settings_problem(db_, program_, *eq).empty()) return false;
    with_equipment(c, *eq);
    return true;
}

void CarBuilder::put_on_assists(CarChoice& c, const SpecIIAssists& assists) const {
    if (!program_.spec_ii()) return;
    using E = sim::Equipment;
    const std::optional<E> base = c.garage ? std::optional(c.equipment) : raced(c, 0);
    if (!base) return;
    E eq = *base;
    // GTmodeProject::refreshRideCar sets level one. Each ASM level has two indices and TCS counts backwards.
    const ByteSpan ascc = db::part_row(db_, eq.part(E::Ascc));
    for (u32 i = 0; i < 4; ++i) {
        const Assist mode = assists[i / 2];
        if (mode == Assist::Car) continue;
        const u8 at = kAsccLimits[i];
        eq.set_b(E::AsccIndices + i, mode == Assist::On && at < ascc.size() && ascc[at] >= 2 ? 2 : 0);
    }
    if (assists[2] != Assist::Car) {
        const ByteSpan tcsc = db::part_row(db_, eq.part(E::Tcsc));
        eq.set_b(E::TcscIndex, assists[2] == Assist::On && tcsc.size() > 6 ? tcsc[6] : 0);
    }
    c.asm_on = eq.b(E::AsccIndices) || eq.b(E::AsccIndices + 2);
    c.tcs_on = eq.b(E::TcscIndex) != 0;
    if (eq.bytes != base->bytes) with_equipment(c, eq);
}

std::optional<sim::Equipment> CarBuilder::own_settings(const CarChoice& c) const {
    const std::optional<sim::Equipment> eq = raced(c, 0);
    sim::Equipment def;
    if (!eq || !default_settings(db_, program_, *eq, def)) return std::nullopt;
    sim::Equipment out = *eq;
    for (const auto& [from, to] : kSettings) std::copy(def.bytes.begin() + from, def.bytes.begin() + to, out.bytes.begin() + from);
    return out;
}

CarFacts CarBuilder::facts(const CarChoice& c) const {
    using E = sim::Equipment;
    CarFacts f;
    f.mod = !c.package.empty() || !c.donor.empty() || db_.mod_cars().def(c.label);
    sim::Equipment stock;
    const std::optional<sim::Equipment> eq = raced(c, 0);
    if (!eq || !sim::stock_car(db_, program_, c.label, stock)) return f;
    f.known = true;
    const ByteSpan car = db::part_row(db_, stock.part(E::Car)), train = db::part_row(db_, stock.part(E::Drivetrain));
    if (car.size() > 0x11) f.category = car[0x11] % 100;
    // (a car's drivetrain is its own whatever is fitted, as the menus' catalog line has it)
    static constexpr u8 kDrive[5] = {2, 1, 3, 4, 5}; // FR, FF, 4WD, MR, RR
    if (train.size() > 0x10 && train[0x10] < 5) f.drive = kDrive[train[0x10]];
    // (the menus' isTurbo and isSuperCharger: the turbine fitted, the car's own charger or the kit)
    const ByteSpan turbine = db::part_row(db_, eq->part(E::TurbineKit)), kit = db::part_row(db_, eq->part(E::Supercharger));
    const bool turbo = turbine.size() > 9 && turbine[9], charger = (car.size() > 0x17 && car[0x17]) || (kit.size() > 6 && kit[6] == 1);
    f.aspiration = turbo ? 2 : charger ? 3 : 1;
    for (const SlotTable& s : kSlots) {
        if (s.slot == E::FrontTire || s.slot == E::RearTire || s.slot == E::Wheel) continue;
        f.tuned = f.tuned || (c.garage && eq->part(s.slot) != stock.part(s.slot));
    }
    sim::Equipment def;
    if (c.garage && default_settings(db_, program_, *eq, def))
        for (const auto& [from, to] : kSettings)
            for (u32 o = from; o < to; ++o) {
                if (eq->b(o) == def.b(o)) continue;
                if (program_.spec_ii() && o >= E::TcscIndex && o < E::Ballast) f.assists_changed = true;
                else f.settings_changed = true;
            }
    f.tires = tires(c);
    return f;
}

int CarBuilder::weight(const CarChoice& c) const {
    const std::optional<sim::Equipment> eq = raced(c, 0);
    const std::optional<sim::ShowroomFigures> f = eq ? showroom_->figures(*eq) : std::nullopt;
    return f ? f->weight : 0;
}

} // namespace gt4r::net
