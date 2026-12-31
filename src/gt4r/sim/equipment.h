#pragma once

// A car as a race entry carries it: the car, one part per parts table and the settings the Settings
// pages edit (the program's car equipment record; docs/specs/physics.md "The car's equipment").
// Kept as the record's bytes so every field is at the offset the specification names.

#include "gt4r/formats/db/car_parts.h"

#include <array>
#include <string>

namespace gt4r::sim {

struct Equipment {
    static constexpr u32 kSize = 0x178;
    std::array<u8, kSize> bytes{};
    // Prologue's tire grip (its record's byte +0x13E, 0x406258 / 0x406400): the tire rows whose compounds the car's own sizes
    // take, db::kNoPart the car's own.
    db::PartId grip_front = db::kNoPart, grip_rear = db::kNoPart;

    // The parts' places in the record (8 bytes each: db::PartId).
    enum Slot : u32 {
        Car = 0x00,
        Variation = 0x10, // the car's row of the paint table
        Brake = 0x20,
        BrakeController = 0x28,
        Chassis = 0x30,
        Engine = 0x38,
        Drivetrain = 0x40,
        Gear = 0x48,
        Suspension = 0x50,
        Lsd = 0x58,
        FrontTire = 0x60,
        RearTire = 0x68,
        Steer = 0x70,
        Lightweight = 0x78,
        RacingModify = 0x80,
        PortPolish = 0x88,
        EngineBalance = 0x90,
        Displacement = 0x98,
        Computer = 0xA0,
        NaTune = 0xA8,
        TurbineKit = 0xB0,
        Flywheel = 0xB8,
        Clutch = 0xC0,
        PropellerShaft = 0xC8,
        Muffler = 0xD0,
        Intercooler = 0xD8,
        Ascc = 0xE0,
        Tcsc = 0xE8,
        Wheel = 0xF0, // (the setter's jump table 0x6A6DE0, 0x4468F8: table 29 here, 30 at +0x100)
        Nos = 0xF8,
        Wing = 0x100,
        Supercharger = 0x108,
    };
    // The settings' places.
    enum Setting : u32 {
        GearRatios = 0x110,  // u16 x 12: reverse, gears 1 .. 11 (x 1000)
        FinalDrive = 0x128,  // u16 (x 1000)
        GearSlider = 0x12A,  // u8: a computed gearbox's design top speed / 10 km/h
        FinalDrive2 = 0x12C, // u16: the final drive again
        TorqueSplit = 0x12E, // u8
        BrakeFront = 0x12F, BrakeRear = 0x130,          // brake controller indices
        DownforceFront = 0x131, DownforceRear = 0x132,
        Turbo = 0x133,       // 6 bytes
        CamberFront = 0x139, CamberRear = 0x13A,
        RideFront = 0x13C, RideRear = 0x13E,            // u16 mm
        ToeFront = 0x140, ToeRear = 0x141,
        SpringFront = 0x142, SpringRear = 0x143,
        MotionFront = 0x144, MotionRear = 0x145,
        Dampers = 0x146,     // 8 indices: front bound 1 / 2, front rebound (unused: the bound's serve), rear bound 1 / 2, rear rebound 1 / 2
        AntiRollFront = 0x14E, AntiRollRear = 0x14F,
        LsdSettings = 0x150, // front initial, rear initial, front acceleration, rear, front deceleration, rear
        TcscIndex = 0x156,
        AsccIndices = 0x157, // 4
        Ballast = 0x15B, BallastPlace = 0x15C,
        OutputFactor = 0x15E, // u16: the engine's output factor (per mille) when not 0
        WeightPct = 0x162, PowerPct = 0x163,
        NosSetting = 0x167,
        GripAdd = 0x168,
        PlaceNumber = 0x169, // the online public test's number of a race's place (sim::ai::grid_equipment; 0xFF none)
    };

    Equipment();
    db::PartId part(u32 slot) const;
    void set_part(u32 slot, db::PartId id);
    u8 b(u32 o) const { return bytes[o]; }
    void set_b(u32 o, u8 v) { bytes[o] = v; }
    u16 h(u32 o) const { return u16(bytes[o] | (bytes[o + 1] << 8)); }
    void set_h(u32 o, u16 v) { bytes[o] = u8(v), bytes[o + 1] = u8(v >> 8); }
};

// The default parts' places in the equipment and the parts table each takes (the tables 1 .. 26).
struct PartSlot {
    u32 slot;
    db::PartTable table;
};
inline constexpr PartSlot kPartSlots[26] = {
    {Equipment::Brake, db::PartTable::Brake},
    {Equipment::BrakeController, db::PartTable::BrakeController},
    {Equipment::Chassis, db::PartTable::Chassis},
    {Equipment::Engine, db::PartTable::Engine},
    {Equipment::Drivetrain, db::PartTable::Drivetrain},
    {Equipment::Gear, db::PartTable::Gear},
    {Equipment::Suspension, db::PartTable::Suspension},
    {Equipment::Lsd, db::PartTable::Lsd},
    {Equipment::FrontTire, db::PartTable::FrontTire},
    {Equipment::RearTire, db::PartTable::RearTire},
    {Equipment::Steer, db::PartTable::Steer},
    {Equipment::Lightweight, db::PartTable::Lightweight},
    {Equipment::RacingModify, db::PartTable::RacingModify},
    {Equipment::PortPolish, db::PartTable::PortPolish},
    {Equipment::EngineBalance, db::PartTable::EngineBalance},
    {Equipment::Displacement, db::PartTable::Displacement},
    {Equipment::Computer, db::PartTable::Computer},
    {Equipment::NaTune, db::PartTable::NaTune},
    {Equipment::TurbineKit, db::PartTable::TurbineKit},
    {Equipment::Flywheel, db::PartTable::Flywheel},
    {Equipment::Clutch, db::PartTable::Clutch},
    {Equipment::PropellerShaft, db::PartTable::PropellerShaft},
    {Equipment::Muffler, db::PartTable::Muffler},
    {Equipment::Intercooler, db::PartTable::Intercooler},
    {Equipment::Ascc, db::PartTable::Ascc},
    {Equipment::Tcsc, db::PartTable::Tcsc},
};

// A car as sold (the program's set-car routine): its default parts, then each part's default settings
// clamped to the part's range. False when the database has no such car.
bool stock_equipment(db::SpecDb& db, const std::string& car_label, Equipment& out);
// The same with a given set of parts (a car entered with another DEFAULT_PARTS row than its own: 0x444690).
bool parts_equipment(db::SpecDb& db, const db::CarParts& car, Equipment& out);

} // namespace gt4r::sim
