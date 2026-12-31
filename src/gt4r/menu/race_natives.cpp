// The program's objects the race's menus call: MQuickWork (the program's class registered at
// 0x1255F8; its fields and defaults at 0x127E60), docs/formats/menu.md "The race's menus".

#include "gt4r/menu/race_natives.h"

#include "gt4r/menu/prologue_license.h"
#include "gt4r/race/car_liveries.h"

#include "gt4r/menu/game.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/sim/car_spec.h"
#include "gt4r/menu/native.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/menu/runtime_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <utility>

namespace gt4r::menu {

std::string next_license_test(const std::string& code) {
    // The class from the letters after "l": "0b" B, "0a" A, "ib" IB, "ia" IA, "0s" S, "0c" a coffee break test.
    const size_t at = code.size() >= 9 && code[2] == 'l' ? 2 : code.size() >= 7 && code[0] == 'l' ? 0 : std::string::npos;
    if (at == std::string::npos || code.size() != at + 7) return {};
    const std::string prefix = code.substr(0, at), cls = code.substr(at + 1, 2), digits = code.substr(at + 3);
    for (char c : digits)
        if (c < '0' || c > '9') return {};
    const int n = std::atoi(digits.c_str());
    static const char* const kClasses[] = {"0b", "0a", "ib", "ia", "0s"};
    int k = -1;
    for (int i = 0; i < 5; ++i)
        if (cls == kClasses[i]) k = i;
    char b[32];
    if (cls == "0c") {
        // A coffee break test: its license's test 9.
        if (n < 1 || n > 5) return {};
        std::snprintf(b, sizeof b, "%sl%s0009", prefix.c_str(), kClasses[n - 1]);
        return b;
    }
    if (k < 0) return {};
    if (n == 8) std::snprintf(b, sizeof b, "%sl0c%04d", prefix.c_str(), k + 1);
    else if (n + 1 < 17) std::snprintf(b, sizeof b, "%sl%s%04d", prefix.c_str(), cls.c_str(), n + 1);
    else return {};
    return b;
}

bool next_license_request(Runtime& rt, RaceRequest& request) {
    const std::string next = next_license_test(request.race);
    if (next.empty()) return false;
    // (The game's request does not carry its sequence (race_request names it on its copy): completed without "license", the
    // next test would be a garage car's race, the driven car's or none.)
    request.race = next, request.sequence = "license", request.course.clear(), request.car.clear(), request.garage_slot = -1;
    complete_race_request(rt, request);
    return true;
}

RaceRequest kept_race_request(const GameState& g, const std::string& sequence) {
    RaceRequest q = g.race;
    q.sequence = sequence;
    return q;
}

using script::Args;
using script::Kind;
using script::Value;
using script::Vm;

namespace {


// A time in ms as the quick pages write it: M'SS.mmm, with hours H:MM'SS.mmm; no time: the
// font's dashes (character 0x7F).
std::string quick_time_text(s32 ms) {
    if (ms < 0 || ms == QuickWork::kNoTime) return "\x7F\x7F'\x7F\x7F.\x7F\x7F\x7F";
    char b[40];
    if (ms >= 3600000) std::snprintf(b, sizeof b, "%d:%02d'%02d.%03d", ms / 3600000, (ms / 60000) % 60, (ms / 1000) % 60, ms % 1000);
    else std::snprintf(b, sizeof b, "%d'%02d.%03d", ms / 60000, (ms / 1000) % 60, ms % 1000);
    return b;
}

// A grid car's power and weight as the race's car is built: its showroom car (Database::stock_showroom,
// sim/showroom.h), the power truncated (0x364E90) and the weight P +0x1048 (0x364FA8). The power is 0
// (written "--") when the car's row hides its figures (GENERIC_CAR +0x12 bit 3, 0x4489A0).
struct RowFigures {
    int power = 0, weight = 0;
};
RowFigures row_figures(Runtime& rt, const std::string& label) {
    RowFigures f;
    try {
        if (std::shared_ptr<GameNatives> n = natives_of(rt)) {
            Database& d = n->db();
            if (const std::optional<sim::ShowroomFigures> fig = d.stock_showroom(label)) {
                f.power = gt3r::ee::to_int(fig->power), f.weight = fig->weight;
                const ByteSpan car = d.car_row(label);
                if (car.size() > 0x12 && (car[0x12] & 8)) f.power = 0;
            }
        }
    } catch (const std::exception&) {
    }
    return f;
}

} // namespace

void fill_player_car(Runtime& rt, QuickWork& w, const std::string& label) {
    w.player_car = label;
    try {
        std::shared_ptr<GameNatives> n = natives_of(rt);
        if (!n) return;
        Database& d = n->db();
        const ByteSpan car = d.row("GENERIC_CAR", label);
        if (car.size() > 0x11) {
            w.set("carCategory", s32(car[0x11] % 100));
            w.set("carYear", s32(s16(u16(car[0x0C] | car[0x0D] << 8))));
        }
        // The row's own drive, also where the catalog lists none (concept and race cars). The pages write "--" only for a number
        // past their five names: a negative one stops their script before an icon has the focus.
        const int t = d.spec(label).drive;
        w.set("driveTrainType", t >= 0 ? t : 0xFF);
    } catch (const std::exception&) {
    }
}

const std::vector<std::string>& QuickWork::command_names() {
    static const std::vector<std::string> names = {
        "COMMAND_NOTHING",     "COMMAND_START",       "COMMAND_EXIT",        "COMMAND_REPLAY",      "COMMAND_DEMONSTRATION", "COMMAND_RECORDS",
        "COMMAND_LOAD_GAME",   "COMMAND_SAVE_GAME",   "COMMAND_LOAD_REPLAY", "COMMAND_SAVE_REPLAY", "COMMAND_LOAD_GHOST",    "COMMAND_SAVE_GHOST",
        "COMMAND_CANCEL",      "COMMAND_CONTINUE",    "COMMAND_SPECTATOR",   "COMMAND_SETTINGS",    "COMMAND_QUICK_TUNE",    "COMMAND_RETURN_MENU",
        "COMMAND_NEXT_RACE",   "COMMAND_RETIRE_CHAMPIONSHIP", "COMMAND_FREE_QUALIFY", "COMMAND_LOGGER", "COMMAND_OPTION",
    };
    return names;
}

QuickWork::QuickWork() {
    // The plain integer attributes and the defaults the program gives them.
    for (const char* zero : {"canReplay", "canLoadGhost", "canSaveGhost", "numberOfEntries", "cursorPosition", "IsSessionFinished", "SessionNumber",
                             "IsQuickTuned", "IsDryCourse", "IsASpec", "IsBSpec", "BestMaxSpeed", "prize", "GrandPrize", "CanLogger",
                             "DisableLogger", "IsFinalSession", "carYear", "CourseLength", "Laps", "QuickTuneWeightLevel", "QuickTunePowerLevel",
                             "QuickTuneGearMaxSpeed", "QuickTuneGearMaxSpeedMin", "QuickTuneGearMaxSpeedMax", "QuickTuneTransmission",
                             "QuickTuneDrivingAssist",
                             // Prologue's: whether its license page opens on the test's guide (GuidePage, a demonstration
                             // in a scene view, ❓ not played here) or on the test's page (LicenseRoot).
                             "dispGuidePage",
                             // (Prologue's, its quick work's +0x64: 0 from its constructor 0x194AB8; the license page shows its times,
                             // not the ranks, 0x194A30)
                             "isRankQualify"})
        ints[zero] = 0;
    for (const char* minus : {"QuickTuneFrontTireType", "QuickTuneRearTireType", "playerGridNumber", "SeriesRank", "PsValue", "TorqueValue",
                              "driveTrainType", "carCategory"})
        ints[minus] = -1;
    for (const char* none : {"goldTime", "silverTime", "bronzeTime"}) ints[none] = kNoTime;
    ints["BestTime"] = 0; // (+0x498: "0'00.000" on a license test's page before a run, as the original's)
}

s32 QuickWork::get(const std::string& name) const {
    const auto it = ints.find(name);
    return it == ints.end() ? 0 : it->second;
}

std::string QuickWork::take_command() { return std::exchange(command, "COMMAND_NOTHING"); }

QuickWork& quick_work(GameState& game) {
    if (!game.quick_work) game.quick_work = std::make_shared<QuickWork>();
    return *game.quick_work;
}

std::string quick_project(const std::string& sequence) {
    static const std::map<std::string, std::string> by_sequence = {
        {"single_race", "quick-arcade"},       {"time_trial", "quick-tt"},       {"solo_event", "quick-event"}, {"championship", "quick-championship"},
        {"machinetest", "quick-mt"},           {"freerun", "quick-freerun"},     {"practice", "quick-practice"}, {"license", "quick-license"},
        {"mission", "quick-mission"},          {"photo_drive", "quick-freerun"},
        {"license_race", "quick"}, // (Prologue's license tests: its project "quick", LicenseRoot)
    };
    const auto it = by_sequence.find(sequence);
    return it == by_sequence.end() ? std::string() : it->second;
}

void install_race_natives(Runtime& rt, script::Module& menu) {
    auto cls = std::make_shared<script::Module>();
    cls->name = "MQuickWork", cls->is_class = true;
    Runtime* r = &rt;
    cls->construct = [r](Vm&, Args) {
        // Every script object reads and writes the one quick work of the game.
        auto o = std::make_shared<Object>("MQuickWork");
        auto work = [r]() -> QuickWork& { return quick_work(r->game()); };
        // The integer attributes' writer: the value as an integer, as it is.
        auto set_int = [work](const std::string& n) { return [work, n](const Value& v) { work().set(n, script::value_int(v)); }; };
        for (const auto& [name, v] : QuickWork().ints) {
            const std::string n = name;
            const bool times = n == "goldTime" || n == "silverTime" || n == "bronzeTime";
            if (times) {
                // (Prologue's by its own writer, 0x409D88: M'SS.mmm, one dash for the minutes of none)
                o->property(n, [work, n, r] {
                    const s32 t = work().get(n);
                    return text(r->is_prologue() ? prologue_time_text(t < 0 ? QuickWork::kNoTime : u32(t)) : quick_time_text(t));
                });
                continue;
            }
            // The scripts index their page's grid rows with the entry count and the player's place: no more than the page has
            // (QuickWork::page_rows).
            if (n == "numberOfEntries") {
                o->property(n, [work] { return number(std::min(work().get("numberOfEntries"), work().page_rows)); }, set_int(n));
                continue;
            }
            if (n == "playerGridNumber") {
                o->property(n, [work] {
                    const s32 p = work().get("playerGridNumber");
                    return number(p >= 0 && p < work().page_rows ? p : -1);
                }, set_int(n));
                continue;
            }
            o->property(n, [work, n] { return number(work().get(n)); }, set_int(n));
        }
        // selectedCommand: a command's name (an unknown one is COMMAND_NOTHING).
        o->property("selectedCommand", [work] { return text(work().command); }, [work](const Value& v) {
            const std::string s = v.is_nil() ? std::string() : v.to_string();
            const std::vector<std::string>& names = QuickWork::command_names();
            work().command = std::find(names.begin(), names.end(), s) != names.end() ? s : names[0];
        });
        o->property("raceLabel", [work] { return text(work().race_label); }, [work](const Value& v) { work().race_label = v.to_string().substr(0, 0x3F); });
        o->property("courseLabel", [work] { return text(work().course_label); });
        auto row = [work](Args a) -> const QuickRow* {
            const s32 i = arg_int(a, 0, -1);
            const QuickWork& w = work();
            return i >= 0 && size_t(i) < w.rows.size() ? &w.rows[size_t(i)] : nullptr;
        };
        o->method("getGridCarName", [r, row](Vm& vm, const Value&, Args a) {
            const QuickRow* q = row(a);
            if (q && q->unfinished) return text("-");
            if (!q || q->car.empty()) return text("");
            return text(vm.attribute(make_car_object(*r, q->car, q->paint), "short_name").to_string()); // (0x120238 -> 0x445450: CAR_NAME +0x08)
        });
        // Prologue's: grid1CarName .. grid6CarName, the cars' names without the year (the original's grid page).
        for (int k = 0; k < 6; ++k)
            o->property("grid" + std::to_string(k + 1) + "CarName", [r, work, k] {
                const QuickWork& w = work();
                if (size_t(k) >= w.rows.size() || w.rows[size_t(k)].car.empty()) return text("");
                const QuickRow& q = w.rows[size_t(k)];
                return text(r->vm().attribute(make_car_object(*r, q.car, q.paint), "short_name_no_year").to_string());
            });
        o->property("licenseCarName", [work]() {
            const QuickWork& w = work();
            return text(w.rows.empty() ? std::string() : w.rows[0].car);
        });
        // getColorChipInfo(i): the paint's four chip words (0x445B28).
        o->method("getColorChipInfo", [r, row](Vm& vm, const Value&, Args a) {
            const QuickRow* q = row(a);
            if (q && !q->car.empty()) {
                // The grid uses a full paint index, including a hidden
                // factory paint. A livery has its own swatch or the chip
                // of the factory finish underneath it.
                int paint = q->paint;
                const auto paints = gt3r::race::custom_paints();
                if (const auto* l = paints->at(gt3r::to_lower(q->car), paint)) {
                    if (const auto chip = race::livery_chip(*l)) {
                        std::vector<Value> words;
                        for (u32 word : *chip) words.push_back(number(s32(word)));
                        return Value::array(std::move(words));
                    }
                    if (l->colour) return Value::array({number(s32(0x01000000u | (l->rgb & 0xFFFFFFu))), number(0), number(0), number(0)});
                    paint = l->finish;
                }
                const Value car = make_car_object(*r, q->car, paint);
                const Value colors = vm.call(vm.attribute(car, "getAllColors"), {});
                if (const std::vector<Value>* list = colors.items(); list && paint >= 0 && size_t(paint) < list->size())
                    if (const Value chip = vm.attribute((*list)[size_t(paint)], "chip"); chip.items()) return chip;
            }
            return Value::array(std::vector<Value>(4, number(0)));
        });
        // The power (PS, whole) and weight of a row's car as the race builds it, when the sequence
        // gave none.
        o->method("getPower", [r, row](Vm&, const Value&, Args a) {
            const QuickRow* q = row(a);
            if (!q) return number(0);
            if (q->power >= 0 || q->car.empty()) return number(std::max(0, q->power));
            return number(row_figures(*r, q->car).power);
        });
        o->method("getWeight", [r, row](Vm&, const Value&, Args a) {
            const QuickRow* q = row(a);
            if (!q) return number(0);
            if (q->weight >= 0 || q->car.empty()) return number(std::max(0, q->weight));
            return number(row_figures(*r, q->car).weight);
        });
        o->method("getTireType", [row](Vm&, const Value&, Args a) { const QuickRow* q = row(a); return number(q ? q->tire : 0); });
        o->method("getGridTime", [row](Vm&, const Value&, Args a) { const QuickRow* q = row(a); return number(q ? s32(q->time_ms) : QuickWork::kNoTime); });
        // getCatPs(format), getCatTq(format): the player's car's catalog line.
        for (const char* m : {"getCatPs", "getCatTq"}) {
            const std::string method = m;
            o->method(method, [r, work, method](Vm& vm, const Value&, Args a) {
                const QuickWork& w = work();
                if (w.player_car.empty()) return text("----");
                return vm.call(vm.attribute(make_car_object(*r, w.player_car, 0), method), std::vector<Value>(a.begin(), a.end()));
            });
        }
        return object_value(o);
    };
    menu.define("MQuickWork", Value::of(Kind::Module, cls));
}

} // namespace gt4r::menu
