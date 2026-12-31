#include "gt4r/race/gt4_achievements.h"

#include "gt4r/disc/disc.h"
#include "gt4r/formats/db/mod_events.h"
#include "gt4r/formats/db/race_labels.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/menu/game.h"
#include "gt4r/menu/race_natives.h"
#include "gt4r/race/race_flow.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gt4r::race {
namespace {
using gt3r::ra::Memory;

// PS2 code notes for 20580 (retail) and 30930 (Spec II 1.10). Retail
// reads the profile directly as well as through the region-independent
// root. Spec II is based on the Online Test and has a separate layout.
constexpr u32 us = 0xa0be90, eu = 0xa1db10, spec = 0x9bd690;
constexpr u32 aux = 0x1000000, race = 0x1010000, field = 0x1020000, cars = 0x1020100;
constexpr u32 entry = 0x1030000, body = 0x1050000, display = 0x1060000, physics = 0x1070000;
constexpr u32 player = 0x1080000, control = 0x1080100, camera = 0x1080400, finish = 0x1080800;
constexpr u32 hud = 0x1090000, meter = 0x10a0000;

u32 profile_base(const Memory& m) {
    u8 b[4]{};
    if (!m.read(0x622f4c, b, 4)) m.read(0x664edc, b, 4);
    return rd32(b, 0);
}

void records(Memory& m, u32 p, const menu::GameState& g) {
    const bool online = p == spec;
    const u32 totals = p + (online ? 0x2bd0 : 0x390);
    m.wide(totals, u64(g.total_prize_money));
    m.word(totals + 8, g.total_prize_cars);
    // Rank 0 counts retirements. Rank 1 starts at +0x10 (save/game_data.cpp).
    for (u32 i = 0; i < g.rank_counts.size(); ++i) m.word(totals + 0xc + i * 4, g.rank_counts[i]);
    m.wide(totals + 0x28, u64(g.aspec_distance));
    m.wide(totals + 0x30, u64(g.bspec_distance));
    m.word(p + (online ? 0x20894 : 0xbc28), g.today);
    // The same RACE table index as Database::race_unit, including the
    // region-specific order of the licence and mission records.
    const u32 units = p + (online ? 0xb02c : 0x13e2c);
    for (u32 i = 0; i < g.race_units.size(); ++i) m.word(units + 4 * i, g.race_units[i]);
    const u32 series = p + (online ? 0x20800 : 0x38c20);
    m.text(series - 0x20, g.suspended_racecode, 32);
    m.byte(series, g.suspended != 0);
    m.byte(series + 1, u8(g.suspended_session));
    for (u32 i = 0; i < 6; ++i) {
        const auto& entrants = g.series.entrants;
        m.word(series + 0x14 + 16 * i, g.suspended && i < entrants.size() ? u32(entrants[i].points) : 0);
    }
}

void profile(Memory& m, const menu::GameState& g, u32 mode, std::string_view project) {
    const u32 p = profile_base(m);
    m.text(p + 0x44, g.race.race, 64);
    records(m, p, g);
    // CarRecord uses the original layout, including the three independent
    // 0x178-byte settings sheets, fitted part IDs and selected sheet.
    static const menu::CarRecord empty;
    const auto* riding = g.riding_car >= 0 && size_t(g.riding_car) < g.garage.size() ? &g.garage[size_t(g.riding_car)] : nullptr;
    const auto& record = riding && riding->record ? *riding->record : empty;
    const bool online = p == spec;
    const u32 car = p + (online ? 0xaaf8 : 0x13940);
    if (online) {
        // The Online Test extends each sheet by 24 bytes. See put_test_record.
        for (int i = 0; i < 3; ++i) m.write(car + 0x190 * i, {record.sheet(i), 0x169});
        m.word(car + 0x4d0, u32(record.active_sheet()));
        m.text(p + 0x182c, g.option_text("entrance_addr"), 0x40);
        m.word(p + 0x1ad4, u32(g.option_int("LAN_auto_machine_num", 1)));
        if (mode == 10 || mode == 11) ++mode;
        else if (mode == 0x15) mode = 0x18;
    } else m.write(car, record.bytes);
    if (riding) m.byte(car + 0x18, u8(riding->paint));
    m.byte(p + (online ? 0x690 : 0x38cc0), g.velocity_unit().factor != 1);
    const u32 transmission = p + (online ? 0x1748 : 0x39d78);
    m.word(transmission, u32(g.option_int("automatic_gear", 1)));
    const auto penalty = g.option_text("penalty_type");
    m.word(transmission + 0x1c, penalty == "SPEED_LIMITATION" ? 1 : penalty == "PASSING_PITLANE" ? 2 : 0);
    m.word(transmission + 0x28, u32(g.option_int("limit_enemies_to_favorite_car_only")));
    m.word(p + (online ? 0x1da8 : 0x3a370), mode);
    m.text(p + (online ? 0x1e1c : 0x3a3bc), project, 32);
}

void standby(Memory& m) {
    m.word(race + 0xdc, 1);
    m.word(race + 0x88, u32(-2));
    m.word(race + 0x8c, menu::kNoTime);
    m.byte(race + 0x96c, 0);
    const u32 money = aux + (profile_base(m) == spec ? 0x4a8 : 0x4a4);
    m.wide(money, 0);
    m.word(finish, 0);
}

} // namespace

gt3r::ra::Client::Init gt4_achievements(const DiscInfo& disc) {
    if (disc.game != Game::GT4) return {};
    const bool online = disc.mod == DiscMod::SpecII && disc.serial == "SCUS_974.36" && disc.verified && !disc.modified &&
                        disc.description == "Gran Turismo 4 Spec II 1.10";
    if (!online && (disc.mod != DiscMod::None || (disc.serial != "SCUS_973.28" && disc.serial != "SCES_517.19"))) return {};
    return [pal = disc.serial == "SCES_517.19", online](Memory& m) {
        if (online) {
            m.text(0x9151e4, "1.10", 5);
            m.byte(0x681353, 0);
        } else m.text(0x68bb00, pal ? "SCES-51719" : "SCUS-97328", 16);
        m.word(online ? 0x664edc : 0x622f4c, online ? spec : pal ? eu : us);
        m.word(online ? 0x660624 : 0x6187a8, aux);
        m.word(online ? 0x66335c : 0x621cb4, race);
        m.word(field + 8, cars);
        m.word(display + 0x58, player);
        m.word(player + 0x30, control);
        m.word(display + 0x70, physics);
        m.word(display + (online ? 0x1d4 : 0x1bc), camera);
        m.word(display + (online ? 0xe4dc : 0xe41c), finish);
        m.word(display + (online ? 0xe4e0 : 0xe420), hud);
        m.word(hud + 0x14, meter);
        m.text(0x670bf8, "", 96);
        // A direct operand on the other disc's region must still validate.
        const menu::GameState empty;
        if (online) profile(m, empty, 0, {});
        else for (u32 p : {us, eu}) {
            records(m, p, empty);
            m.text(p + 0x44, "", 64);
            m.byte(p + 0x38cc0, 0);
            m.write(p + 0x13940, menu::CarRecord{}.bytes);
            m.word(p + 0x3a370, 0);
            m.text(p + 0x3a3bc, "", 32);
        }
        standby(m);
        m.word(race + 0x60, 0);
        m.word(race + 0x84, 0);
    };
}

u32 gt4_sequence(std::string_view s) {
    if (s == "solo_event") return 2;
    if (s == "championship") return 3;
    if (s == "machinetest") return 4;
    if (s == "freerun") return 5;
    if (s == "practice") return 6;
    if (s == "license" || s == "license_race") return 7;
    if (s == "mission") return 8;
    if (s == "photo_drive") return 9;
    if (s == "single_race") return 10;
    if (s == "time_trial") return 11;
    return 0;
}

void AchievementEntry::set_timing(const RaceFlow& flow, size_t index) {
    const auto& car = flow.car(index);
    laps = car.laps_done;
    // The 400 m and 1000 m goals post the run time to the lap display
    // without crossing a lap line. The top speed test posts a speed instead.
    const int test = flow.setup().machine_test;
    last_lap = car.finished && (test == 1 || test == 2) ? car.best_lap_ms : car.last_lap_ms;
}

bool gt4_identify(AchievementRun& r, db::SpecDb& db, const std::string& region) {
    // Some conditions accept any win. Like GT Mode completion, exclude
    // races added by the player, even when they clone a disc event.
    if (db.campaign() || db.mod_events().series_of(r.event)) return false;
    if (const auto* labels = db.labels("RACE"))
        for (const auto& name : db::race_labels(r.event, region))
            if (const auto id = labels->id(name)) {
                r.event_id = *id;
                break;
            }
    if (const auto* labels = db.labels("COURSE")) r.course_id = labels->id(r.course).value_or(0xffffffff);
    return true;
}

void AchievementMenuFiles::read(std::string_view path) {
    constexpr std::string_view folder = "textdata/raw/";
    // The renderer can fetch the same .gpb again several frames after the
    // menu script read the regulations. Only the script changes this path.
    if (path.starts_with("textdata/raw/CustomRegulations/")) pending_ = path.substr(folder.size());
}

std::string_view AchievementMenuFiles::update(std::string_view page, std::string_view parent) {
    // The scripts may open the dialog and read its regulations in a single
    // update. Publish the dialog first, as on the original file reader.
    if (page == "EventInfoDialog") {
        if (!dialog_ || !pending_.empty()) file_ = std::exchange(pending_, {});
        if (!dialog_) {
            dialog_ = true;
            parent_ = parent;
            return {};
        }
        return file_;
    }
    // A rejected entry opens a message over the same event. Preserve its
    // regulations for another attempt, and for the tick it pops to the hall.
    if (parent == "EventInfoDialog") return {};
    if (std::exchange(dialog_, false) && !parent_.empty() && page == parent_) return file_;
    return {};
}

void gt4_menu(Memory& m, const menu::GameState& game, std::string_view project, std::string_view page,
              bool r1, std::string_view regulation) {
    profile(m, game, project == "photomode" ? 0x15 : 1, project);
    // The path of the last page or custom regulation loaded matters to
    // the Spec II conditions, including the pad state on that same tick.
    m.text(0x670bf8 + 0x11, regulation, 70);
    if (regulation.empty() && !page.empty()) m.text(0x670bf8 + 0x17, std::string(page) + ".gpb", 64);
    if (profile_base(m) == spec) m.byte(0x681353, r1);
    standby(m);
    m.word(race + 0x60, 0);
    m.word(race + 0x68, 0xffffffff);
    m.word(race + 0x78, 0xffffffff);
    m.word(race + 0x84, 0);
}

void gt4_race(Memory& m, const menu::GameState& g, const AchievementRun& r) {
    const bool online = profile_base(m) == spec;
    if (r.grid) {
        standby(m);
        profile(m, g, r.mode, {});
        m.text(0x670bf8, "", 96);
        if (online) m.byte(0x681353, 0);
        const u32 event = aux + (online ? 0x3cc : 0x3c8);
        m.text(event, r.event, 64);
        m.text(event + 0x40, r.course, 64);
        const auto tune = [&](const char* key) { return g.quick_work ? u32(g.quick_work->get(key)) : 0; };
        m.word(aux + 0x3ac, tune("QuickTuneWeightLevel"));
        m.word(aux + 0x3b0, tune("QuickTunePowerLevel"));
        m.word(aux + 0x3b4, tune("QuickTuneGearMaxSpeed"));
        m.word(aux + 0x3b8, tune("QuickTuneFrontTireType"));
        m.word(aux + 0x3bc, tune("QuickTuneRearTireType"));
        m.word(aux + 0x3c0, tune("QuickTuneTransmission"));
        m.word(aux + 0x3c4, tune("QuickTuneDrivingAssist"));
    }
    m.word(race, u32(r.laps));
    m.word(race + 0x60, field);
    m.word(race + 0x68, r.event_id);
    m.word(race + 0x78, r.course_id);
    m.word(race + 0x84, r.grid ? 0 : display);
    m.word(race + 0x88, u32(r.result));
    m.word(race + 0x8c, r.result_ms);
    m.word(race + 0xdc, r.grid);
    m.byte(race + 0x96c, u8(r.score));
    for (u32 i = 0; i < r.cars.size(); ++i) {
        const u32 p = entry + i * 0x2000, f = body + i * 0x1000;
        m.word(cars + 4 * i, i < r.count ? p : 0);
        if (i >= r.count) continue;
        const auto& car = r.cars[i];
        m.word(p + 0x18, f);
        m.word(p + (online ? 0xfd8 : 0x20), car.id);
        m.byte(p + (online ? 0xff0 : 0x38), u8(car.paint));
        m.byte(p + (online ? 0x1138 : 0x180), u8(car.front));
        m.byte(p + (online ? 0x1139 : 0x181), u8(car.rear));
        m.word(p + (online ? 0x2c : 0x1ac), u32(car.laps));
        m.word(p + (online ? 0x12a4 : 0x11dc), car.last_lap < 0 ? menu::kNoTime : u32(car.last_lap));
        m.real(f + 0x104, car.x);
        m.real(f + 0x108, car.y);
        m.real(f + 0x10c, car.z);
        m.byte(f + (online ? 0x58a : 0x56a), car.control);
        m.byte(f + (online ? 0x58b : 0x56b), car.driver);
    }
    m.word(control + 0x1bc, r.bspec ? 1 : 0);
    m.word(display + (online ? 0xd90 : 0xccc), r.bspec);
    m.word(camera + (online ? 0x184 : 0x180), u32(r.camera));
    m.byte(physics + (online ? 0x6f64 : 0x6cbc), u8(r.gear));
    m.half(physics + (online ? 0x704e : 0x6daa), r.penalty);
    m.real(physics + (online ? 0x7050 : 0x6dac), r.hit);
    for (u32 i = 0; i < 4; ++i) m.byte(physics + (online ? 0x6b0d + i * 0xf4 : 0x6e81 + i * 0x34), r.road[i]);
    if (online) m.word(physics + 0x7054, r.finish_ms);
    m.word(physics + (online ? 0x23960 : 0xf898), r.clock);
    m.word(finish, r.finished);
    m.word(hud + (online ? 0x1370 : 0x13b0), u32(r.position));
    m.word(hud + (online ? 0x1624 : 0x1664), r.lap_ms);
    m.byte(meter, 1);
    m.byte(meter + (online ? 0x1f : 0x1e), r.aids);
    m.text(meter + 0x60, r.mini ? "GT4m" : "", 8);
    const auto speed = u16(std::clamp(std::abs(r.speed_kmh) * g.velocity_unit().factor, 0.f, 65535.f));
    m.half(meter + (online ? 0x7e : 0x7a), speed);
    m.half(meter + (online ? 0xa06 : 0xa1a), speed);
}

void gt4_payout(Memory& m, const menu::GameState& game, s64 prize, s32 grand) {
    const u32 money = aux + (profile_base(m) == spec ? 0x4a8 : 0x4a4);
    m.word(money, u32(prize));
    m.word(money + 4, u32(grand));
    records(m, profile_base(m), game);
}

} // namespace gt4r::race
