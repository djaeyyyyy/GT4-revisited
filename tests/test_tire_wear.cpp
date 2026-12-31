// Tire wear choices, curve validity and threshold scaling; no game data needed.
#include "test_framework.h"

#include "gt4r/app/world_record.h"
#include "gt4r/race/start_rule.h"
#include "gt4r/race/tire_wear.h"
#include "gt4r/sim/rules_wear.h"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

using namespace gt4r;
using gt3r::ee::F;

TEST(tire_wear_setting_labels_and_keys) {
    CHECK(std::string(tire_wear_label(TireWearSetting::Default)) == "Default");
    CHECK(std::string(tire_wear_label(TireWearSetting::One)) == "1x");
    CHECK(std::string(tire_wear_label(TireWearSetting::Two)) == "2x");
    CHECK(std::string(tire_wear_label(TireWearSetting::Four)) == "4x");
    CHECK(std::string(tire_wear_key(TireWearSetting::Two)) == "2x");
    CHECK(tire_wear_setting_from_key(" 2X ") == TireWearSetting::Two);
    CHECK(tire_wear_setting_from_key("default") == TireWearSetting::Default);
    CHECK(!tire_wear_setting_from_key("1.5x").has_value());
    CHECK(!tire_wear_setting_from_key("3x").has_value());
    CHECK(!tire_wear_forced(TireWearSetting::Default));
    CHECK(tire_wear_forced(TireWearSetting::One));
    CHECK(tire_wear_multiplier(TireWearSetting::Default) == 1.0f);
    CHECK(tire_wear_multiplier(TireWearSetting::Two) == 2.0f);
    CHECK(tire_wear_multiplier(TireWearSetting::Four) == 4.0f);
}

TEST(scale_wear_thresholds_keeps_losses_and_pit_limit) {
    sim::rules::WearRules k;
    k.tread_neg = F(-10000.0f), k.tread_knee1 = F(40000.0f), k.tread_knee2 = F(50000.0f), k.tread_max = F(80000.0f);
    k.tread_neg_loss = F(0.05f), k.tread_loss1 = F(0.0f), k.tread_loss2 = F(0.05f), k.tread_max_loss = F(0.40f);
    k.tread_pit = F(0.88f), k.tread_cap = F(1.0f), k.tread_skid = F(1.0f);
    sim::rules::scale_wear_thresholds(k, 2.0f);
    CHECK(k.tread_neg.host() == -5000.0f && k.tread_knee1.host() == 20000.0f);
    CHECK(k.tread_knee2.host() == 25000.0f && k.tread_max.host() == 40000.0f);
    CHECK(k.tread_neg_loss.host() == 0.05f && k.tread_loss2.host() == 0.05f && k.tread_max_loss.host() == 0.40f);
    CHECK(k.tread_pit.host() == 0.88f && k.tread_cap.host() == 1.0f && k.tread_skid.host() == 1.0f);
    sim::rules::WearRules h;
    h.tread_neg = F(-10000.0f), h.tread_knee1 = F(40000.0f), h.tread_knee2 = F(50000.0f), h.tread_max = F(80000.0f);
    sim::rules::scale_wear_thresholds(h, 1.5f);
    CHECK(std::fabs(h.tread_max.host() - 80000.0f / 1.5f) < 1.0f);
    CHECK(std::fabs(h.tread_knee1.host() - 40000.0f / 1.5f) < 1.0f);
    CHECK(h.tread_neg.host() > -10000.0f && h.tread_neg.host() < 0.0f);
    sim::rules::WearRules untouched;
    untouched.tread_max = F(80000.0f);
    sim::rules::scale_wear_thresholds(untouched, 1.0f);
    CHECK(untouched.tread_max.host() == 80000.0f);
}

TEST(tire_wear_resolution_precedence) {
    CHECK(resolve_tire_wear(TireWearSetting::Default, TireWearSetting::Default) == TireWearSetting::Default);
    CHECK(resolve_tire_wear(TireWearSetting::Default, TireWearSetting::One) == TireWearSetting::One);
    CHECK(resolve_tire_wear(TireWearSetting::Four, TireWearSetting::Two) == TireWearSetting::Four);
    CHECK(resolve_tire_wear(TireWearSetting::One, TireWearSetting::Four) == TireWearSetting::One);
    // A later race resolves from the original choice again, not the previous race's mod scale.
    CHECK(resolve_tire_wear(TireWearSetting::Default, TireWearSetting::Two) == TireWearSetting::Two);
    CHECK(resolve_tire_wear(TireWearSetting::Default, TireWearSetting::Four) == TireWearSetting::Four);
}

TEST(wear_curve_validity_and_force) {
    std::vector<u8> row(0x92, 0);
    CHECK(!race::has_wear_curve(row));
    race::force_wear_curve(row);
    CHECK(race::has_wear_curve(row));
    row[0x6B] = 1; // max below knee2: malformed order
    row[0x70] = 2;
    CHECK(!race::has_wear_curve(row));
    race::force_wear_curve(row);
    CHECK(race::has_wear_curve(row));
}

TEST(world_record_tire_wear_versions) {
    WorldRecord w;
    w.setup.course = "tsukuba";
    w.setup.tire_wear = TireWearSetting::Default;
    const Bytes v1 = w.encode();
    u32 version = 0;
    std::memcpy(&version, v1.data() + 8, 4);
    CHECK(version == 1 && WorldRecord::decode(v1).setup.tire_wear == TireWearSetting::Default);
    w.setup.tire_wear = TireWearSetting::Two;
    const Bytes v2 = w.encode();
    std::memcpy(&version, v2.data() + 8, 4);
    CHECK(version == 2 && WorldRecord::decode(v2).setup.tire_wear == TireWearSetting::Two);
    Bytes bad = v2;
    bad[8] = 3;
    bool refused = false;
    try {
        (void)WorldRecord::decode(bad);
    } catch (const std::exception&) {
        refused = true;
    }
    CHECK(refused);
}
