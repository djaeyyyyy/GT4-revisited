#pragma once

// A player's car as it travels to the other machines (docs/specs/net.md "The car"): a disc car by its label, its paint
// and the tires chosen; a garage car with its parts, its settings and its condition as well, and so a disc car whose settings
// were changed in the lobby (`lobby_setup`). Every machine builds the car
// from its own disc, and the digest of the parameter block its converter makes of it must be the owner's.

#include "gt4r/net/online_race.h"
#include "gt4r/sim/pit_tires.h"
#include "gt4r/sim/program.h"

#include "game/wheel_offer.h"
#include "net/protocol.h"

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gt4r::sim {
class Showroom;
}

namespace gt4r::net {

struct CarChoice {
    std::string label;
    u8 paint = 0;
    int tire = -1;      // the kind of tires chosen (0 .. 12: the arcade's setting page); -1: the car's own
    bool garage = false; // with `equipment` and `condition`
    bool lobby_setup = false; // (with `garage`) a disc car as sold with settings of the lobby's, no car of a saved game's garage
    sim::Equipment equipment;
    std::array<u8, 0x20> condition{};
    bool automatic = true, asm_on = true, tcs_on = true, wheel_aid = false;
    u8 driver = 0;      // sim::Entry::driver
    u64 digest = 0;     // CarBuilder::digest of the car on a paved course
    // A mod car's (formats/db/mod_cars.h): its package's SHA-256 (lower-case hex) and size, and its donor; "" for a disc car.
    // A mod car that cannot be shared has its donor alone.
    // A machine that lacks the car and has the donor fetches the package from its owner (net/mod_car_package.h).
    std::string package, donor;
    u32 package_size = 0;
    // A fitted mod rim can fall back to stock even when it cannot be shared.
    // With no fitted rim, the definition can offer different wheels per axle.
    std::string wheel;
    gt3r::game::WheelOffers wheels;
    // The livery it wears (race/car_liveries.h): its package's SHA-256 (lower-case hex) and size (the engine's
    // game/livery_package.h); `paint` is then the livery's paint, what a machine without the livery shows. It travels in the
    // lobby's record (net/lobby.h), not in write_choice's.
    std::string livery;
    u32 livery_size = 0;
    // A colour of a mod's it wears, or under its livery's pictures (race/car_liveries.h), bytes R, G, B: `paint` is then the
    // colour's finish, what a machine shows that does not take the colour. In the lobby's record too.
    std::optional<u32> colour;

    bool operator==(const CarChoice& o) const;
    bool from_garage() const { return garage && !lobby_setup; }
};
// The condition block of a car that has none of its own (a disc car's): no wear at all.
std::array<u8, 0x20> new_condition();
bool write_choice(gt3r::net::Writer& w, const CarChoice& c);
// `next`: a byte after the record that is no section of it, read past (the tag of the next section; 0: none).
bool read_choice(gt3r::net::Reader& r, CarChoice& c, u8* next = nullptr);

// Why an equipment's settings are none the settings pages give ("" : they are): each the default of its fitted part or within
// the page's range (the part's row: 0x1490B0 on, menu/game_car.cpp), the numbers no page sets as the program's set-car leaves
// them; an aid's level may be 0 (the aid off), the body's stiffness work 0 or 1. A settable gearbox's ratios are held to the
// ranges round the set its slider makes with the final drive the set was made with (FinalDrive2), a quarter wider (❓ judged:
// parts fitted after the box was set move the set, not the ratios).
std::string settings_problem(db::SpecDb& db, const sim::Program& program, const sim::Equipment& eq);

// The settings the settings pages give (the rest of an equipment is its parts): as text for config.ini, the hex of their bytes.
std::string settings_text(const sim::Equipment& eq);

// Spec II's three independent choices, in menu order (oversteer ASM, understeer ASM, traction control).
// Car keeps the fitted level. On sets level one, even on a car with the assist turned off.
enum class Assist { Car, Off, On };
using SpecIIAssists = std::array<Assist, 3>;

// What the host's car rules look at (net/lobby.h LobbyLimits), of the car as it is built.
struct CarFacts {
    bool known = false;            // this disc has the car
    bool mod = false;              // a mod's car
    int category = 0;              // GENERIC_CAR +0x11 modulo 100: 0 normal, 1 racing, 2 tuned, 3 concept
    int drive = 0;                 // a kDriveRules value (1 FF, 2 FR, 3 4WD, 4 MR, 5 RR); 0 not known
    int aspiration = 0;            // a kAspirationRules value (1 naturally aspirated, 2 turbo, 3 supercharged)
    bool tuned = false;            // parts the car as sold does not have (its tires and wheels are not counted)
    bool settings_changed = false; // settings other than its parts' own, excluding Spec II's driving assists
    bool assists_changed = false;  // on Spec II only, still counted when resetting the settings sheet
    std::array<int, 2> tires{-1, -1};
};

// The disc's side: builds the cars of descriptors.
class CarBuilder {
public:
    // `db` and `program` kept by reference; `read` (kept) reads a file of the disc by its path.
    CarBuilder(db::SpecDb& db, const sim::Program& program, sim::FileReader read);
    ~CarBuilder();

    // The car's equipment as it races on a course of `course_kind` (COURSE +0x10: 2 dirt, 3 snow), its tires on
    // (sim/race_tires.h); nullopt with the reason in `why` when this disc has no such car.
    std::optional<sim::Equipment> raced(const CarChoice& c, int course_kind, std::string* why = nullptr) const;
    // FNV-1a of the parameter block (0x1100 bytes) the converter makes of the car on a paved course, and of its condition;
    // 0 when it cannot be built.
    u64 digest(const CarChoice& c) const;
    // Why a car received cannot race here ("" : it can): no such car, a part that does not fit it, settings it cannot have,
    // another digest than its owner's.
    std::string problem(const CarChoice& c) const;
    // The menus' figures of the car as raced: its power (PS) and weight (kg); 0 when it cannot be built.
    int power(const CarChoice& c) const;
    int weight(const CarChoice& c) const;
    // The rules' facts but the power (power(), which builds the car).
    CarFacts facts(const CarChoice& c) const;
    // The car on tires of `kind` on both axles where it has them: a disc car by its choice, one with its equipment by its parts.
    // False (unchanged): it has none of that kind.
    bool put_on_tires(CarChoice& c, int kind) const;
    // The car with these settings (a settings_text) on its parts; a disc car becomes one with the lobby's settings (lobby_setup),
    // on the tires it was on. False (unchanged): no text of settings, or none its parts can have.
    bool put_on_settings(CarChoice& c, const std::string& text) const;
    // Apply to the player's race copy after tires and settings, before taking its digest.
    void put_on_assists(CarChoice& c, const SpecIIAssists& assists) const;
    // A car's equipment with its parts' own settings (for a disc car: as sold); nullopt: no such car.
    std::optional<sim::Equipment> own_settings(const CarChoice& c) const;
    // The car's tire kinds as raced on a paved course, front and rear (sim::tire_kind; -1: none or no such car).
    std::array<int, 2> tires(const CarChoice& c) const;
    // The kinds a car can be put on, in order: those of which the car has a part on either axle (its CARS file).
    std::vector<int> tire_choices(const CarChoice& c) const;
    db::SpecDb& db() const { return db_; }

private:
    const std::vector<sim::FittingPart>& fitting(db::PartId car) const; // (a car's, read once)
    db::SpecDb& db_;
    const sim::Program& program_;
    sim::FileReader read_;
    mutable std::map<db::PartId, std::vector<sim::FittingPart>> fitting_;
    std::unique_ptr<sim::Showroom> showroom_;
};

} // namespace gt4r::net
