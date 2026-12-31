// Fuel usage choices, rate scaling and the replay record's version; no game data needed for most of them.
#include "test_framework.h"

#include "gt4r/app/world_record.h"
#include "gt4r/race/fuel_usage.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/rules_fuel.h"
#include "gt4r/sim/session.h"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

using namespace gt4r;
using gt3r::ee::F;

TEST(fuel_usage_setting_labels_and_keys) {
    CHECK(std::string(fuel_usage_label(FuelUsageSetting::Default)) == "Default");
    CHECK(std::string(fuel_usage_label(FuelUsageSetting::One)) == "1x");
    CHECK(std::string(fuel_usage_label(FuelUsageSetting::Two)) == "2x");
    CHECK(std::string(fuel_usage_label(FuelUsageSetting::Four)) == "4x");
    CHECK(std::string(fuel_usage_key(FuelUsageSetting::Two)) == "2x");
    CHECK(fuel_usage_setting_from_key(" 2X ") == FuelUsageSetting::Two);
    CHECK(fuel_usage_setting_from_key("default") == FuelUsageSetting::Default);
    CHECK(!fuel_usage_setting_from_key("1.5x").has_value());
    CHECK(!fuel_usage_setting_from_key("3x").has_value());
    CHECK(!fuel_usage_forced(FuelUsageSetting::Default));
    CHECK(fuel_usage_forced(FuelUsageSetting::One));
    CHECK(fuel_usage_multiplier(FuelUsageSetting::Default) == 1.0f);
    CHECK(fuel_usage_multiplier(FuelUsageSetting::Two) == 2.0f);
    CHECK(fuel_usage_multiplier(FuelUsageSetting::Four) == 4.0f);
}

TEST(fuel_usage_resolution_precedence) {
    CHECK(resolve_fuel_usage(FuelUsageSetting::Default, FuelUsageSetting::Default) == FuelUsageSetting::Default);
    CHECK(resolve_fuel_usage(FuelUsageSetting::Default, FuelUsageSetting::One) == FuelUsageSetting::One);
    CHECK(resolve_fuel_usage(FuelUsageSetting::Four, FuelUsageSetting::Two) == FuelUsageSetting::Four);
    CHECK(resolve_fuel_usage(FuelUsageSetting::One, FuelUsageSetting::Four) == FuelUsageSetting::One);
    // A later race resolves from the original choice again, not the previous race's mod scale.
    CHECK(resolve_fuel_usage(FuelUsageSetting::Default, FuelUsageSetting::Two) == FuelUsageSetting::Two);
    CHECK(resolve_fuel_usage(FuelUsageSetting::Default, FuelUsageSetting::Four) == FuelUsageSetting::Four);
}

TEST(fuel_usage_scales_the_burn_rate) {
    sim::rules::FuelState base;
    base.rate = F(100.0f), base.capacity = F(60.0f), base.fuel = F(60.0f);
    sim::rules::FuelState doubled = base;
    sim::rules::scale_fuel_usage(doubled, 2.0f);
    CHECK(doubled.rate.host() == 200.0f);
    sim::rules::FuelState one_half = base;
    sim::rules::scale_fuel_usage(one_half, 1.5f);
    CHECK(one_half.rate.host() == 150.0f);
    sim::rules::FuelState untouched = base;
    sim::rules::scale_fuel_usage(untouched, 1.0f);
    CHECK(untouched.rate.host() == 100.0f);

    gt3r::sim::exact::Car c{};
    c.omega = F(1000.0f), c.dt = F(1.0f / 60.0f), c.hold = 0;
    sim::rules::fuel_use(c, base, 0, F(100.0f));
    sim::rules::fuel_use(c, doubled, 0, F(100.0f));
    CHECK(base.used.host() > 0.0f);
    CHECK(std::fabs(doubled.used.host() - base.used.host() * 2.0f) < 1e-5f);
    CHECK(std::fabs((base.fuel.host() - doubled.fuel.host()) - base.used.host()) < 1e-4f);
}

TEST(world_record_fuel_usage_versions) {
    WorldRecord w;
    w.setup.course = "tsukuba";
    const Bytes v1 = w.encode();
    u32 version = 0;
    std::memcpy(&version, v1.data() + 8, 4);
    CHECK(version == 1 && WorldRecord::decode(v1).setup.fuel_usage == FuelUsageSetting::Default);
    w.setup.tire_wear = TireWearSetting::Two;
    const Bytes v2 = w.encode();
    std::memcpy(&version, v2.data() + 8, 4);
    CHECK(version == 2 && WorldRecord::decode(v2).setup.fuel_usage == FuelUsageSetting::Default);
    w.setup.fuel_usage = FuelUsageSetting::Four;
    const Bytes v3 = w.encode();
    std::memcpy(&version, v3.data() + 8, 4);
    CHECK(version == 3 && WorldRecord::decode(v3).setup.fuel_usage == FuelUsageSetting::Four &&
          WorldRecord::decode(v3).setup.tire_wear == TireWearSetting::Two);
    Bytes bad = v3;
    bad[8] = 4;
    bool refused = false;
    try {
        (void)WorldRecord::decode(bad);
    } catch (const std::exception&) {
        refused = true;
    }
    CHECK(refused);
}

TEST(session_fuel_scale_multiplies_rate_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs())
        if (!disc && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const std::vector<std::string> cars{"nsx_r_02"};
    sim::Session::Options plain;
    sim::Session::Options scaled;
    scaled.fuel_scale = 2.0f;
    const std::unique_ptr<sim::Session> a = sim::Session::open(*disc, "tsukuba", cars, &plain);
    const std::unique_ptr<sim::Session> b = sim::Session::open(*disc, "tsukuba", cars, &scaled);
    CHECK(a && b);
    if (!a || !b) return;
    const float rate = a->gt4_record(0).drive.fuel.rate.host();
    CHECK(rate > 0.0f);
    CHECK(b->gt4_record(0).drive.fuel.rate.host() == rate * 2.0f);
}
