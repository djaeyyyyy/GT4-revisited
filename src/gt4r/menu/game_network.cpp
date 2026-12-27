// main::network: docs/specs/net.md "The app's lobby". The natives answer as the program's do on a console whose session
// library is not started (0x1E4B20 .. 0x1E7210): the adaptor there when the app has online races (Runtime::network_adaptor).

#include "gt4r/menu/game_network.h"

#include "base/config.h"
#include "gt4r/formats/db/car_parts.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/game_settings.h"
#include "gt4r/menu/no_card.h"
#include "gt4r/menu/native.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/menu/spec_ii.h"

#include <algorithm>

namespace gt4r::menu {

using script::Args;
using script::Value;
using script::Vm;

namespace {

constexpr const char* kPenalties[] = {"NONE", "SPEED_LIMITATION", "PASSING_PITLANE"};

} // namespace

net::RaceRules rules_from_options(const GameState& g) {
    net::RaceRules r;
    r.laps = std::clamp(g.option_int("split_race_laps", 2), 1, 99);
    r.tire_wear = g.option_int("split_tire_damage") != 0;
    r.handicap = g.option_int("split_handicap");
    r.boost = g.option_int("split_boost_level");
    r.heavy = g.option_int("LAN_heavy");
    const std::string penalty = g.option_text("penalty_type");
    for (int i = 0; i < 3; ++i)
        if (penalty == kPenalties[i]) r.penalty = i;
    return r;
}

std::vector<GarageChoice> garage_choices(Runtime& rt) {
    std::vector<GarageChoice> out;
    const std::shared_ptr<GameNatives> n = natives_of(rt);
    if (!n) return out;
    GameState& g = rt.game();
    for (size_t slot = 0; slot < g.garage.size(); ++slot) {
        if (!g.garage[slot].used) continue;
        const std::shared_ptr<CarHandle> car = car_from_entry(n->db(), g, int(slot), false);
        if (!car || car->label.empty()) continue;
        const CarRecord& rec = car->record();
        GarageChoice c;
        c.slot = int(slot);
        c.choice.label = car->label, c.choice.garage = true;
        std::copy_n(rec.active(), c.choice.equipment.bytes.size(), c.choice.equipment.bytes.begin());
        std::copy_n(rec.bytes.begin() + 0x498, c.choice.condition.size(), c.choice.condition.begin());
        c.choice.paint = u8(std::max<int>(0, gt3r::s8(rec.active()[0x18])));
        const db::PartId wheel = c.choice.equipment.part(sim::Equipment::Wheel);
        if (db::part_table(wheel) == u32(db::PartTable::Wheel)) c.wheel = n->db().label(u64(wheel));
        driving_aids(g, c.choice);
        out.push_back(std::move(c));
    }
    return out;
}

void driving_aids(const GameState& g, net::CarChoice& c) {
    const GameSettings s = settings_of(g);
    c.driver = s.steering_assist_kind(), c.wheel_aid = s.active_steering;
}

net::SpecIIAssists spec_ii_assists(const GameState& g) {
    net::SpecIIAssists assists{};
    const std::string options = g.option_text("entrance_addr");
    for (std::string_view field : gt3r::split(options, ';')) {
        if (field.size() < 3 || field[1] != '=') continue;
        const size_t i = std::string_view("out").find(field[0]); // o, u, t. The separate "as" is the A-spec reward.
        if (i == std::string_view::npos) continue;
        const std::string_view v = field.substr(2);
        if (v == "0") assists[i] = net::Assist::Off;
        else if (v == "1") assists[i] = net::Assist::On;
        else if (v == "-1") assists[i] = net::Assist::Car;
    }
    return assists;
}

void ask_for_lan_battle(Runtime& rt) {
    // The boot project's onLoad as at power on: a new game's open cars, courses and favorites (its initCourse, initAvailable,
    // initFavorite from InitData); then the saved game over them, as the boot loads it.
    rt.start_project(rt.first_project());
    if (!rt.config().console_card) load_saved_game(rt);
    // Spec II's script applies the saved camera, gauge and sound settings at the end of the opening movie.
    // The shortcut skips the movie. finish() discards the page change the script queues.
    if (is_spec_ii(rt)) {
        if (const auto boot = rt.project_value().as<LiveWidget>()) rt.call_now(*boot, "endBoot", {rt.context()});
    }
    GameState& g = rt.game();
    g.menu_stack.clear();
    g.major_menu_project = "arcade", g.major_menu_page.clear(), g.major_menu_widget.clear();
    g.next_sequence.clear();
    g.next_menu_project = "network", g.next_menu_arg = "LAN";
    rt.finish();
}

Value make_network(Runtime& rt) {
    Runtime* r = &rt;
    auto net = std::make_shared<Object>("MNetwork");
    auto answer = [&net](const char* name, s32 value) { net->method(name, [value](Vm&, const Value&, Args) { return number(value); }); };
    // The adaptor: there when the app has online races for this disc.
    for (const char* adaptor : {"isNetworkAdaptorAvailable", "isInterfaceInitialized", "isNetworkInitialized"})
        net->method(adaptor, [r](Vm&, const Value&, Args) { return number(r->network_adaptor); });
    // No session library: the arcade asks for the `network` project first.
    for (const char* no : {"isRTIMEInitialized", "isLoggedIn",
                           "isMGCLworking", "imHaveMessage", "isEnableAbort", "getInterfaceCount", "gcreateLAN", "gjoinLAN",
                           "getAvailableGameIdLAN", "amIhost", "getMemberNumLAN", "raceMenuMyIndex", "raceMenuGamePlayers", "getStyleNumLAN",
                           "gameTime", "raceMenuAllConnected", "raceMenuChanged", "raceMenuForceEnd", "isClientDisconnected", "isDisconnected"})
        answer(no, 0);
    answer("gatherMemberInfoLAN", 1); // 0x1F6A40
    answer("netSync", 1);             // (0x1F75D4: no session answers yes)
    for (const char* nothing : {"inLobby", "setLobbyMessageEnable", "disconnect", "logout", "leaveGame", "initCommunicator", "exitCommunicator",
                                "beginEnableAbort", "endEnableAbort", "setCallbackModule", "imClose", "raceMenuStart", "raceMasterNotifySvoGameId",
                                "terminateRTIME", "terminateNetwork", "setGameClosed", "raceMenuEnd", "enterNetSync", "leaveNetSync",
                                "raceMasterNotifyRaceSetting", "raceMasterNotifyCourse"})
        net->method(nothing, [](Vm&, const Value&, Args) { return Value{}; });
    // The members' records: nobody's.
    for (const char* field : {"AccountName", "Style", "Target", "Sequence", "Course", "ClientCount", "Time", "ReadyToRace", "Car", "EntrySetting"}) {
        net->method("raceMenuNotify" + std::string(field), [](Vm&, const Value&, Args) { return Value{}; });
        const bool words = std::string(field) == "Sequence" || std::string(field) == "ClientCount" || std::string(field) == "Time" ||
                           std::string(field) == "ReadyToRace";
        net->method("raceMenuPeek" + std::string(field), [words](Vm&, const Value&, Args) { return words ? number(0) : text(""); });
    }
    for (const char* empty : {"getLastErrorCode", "getMemberNameLAN", "raceMasterPeekCourse"})
        net->method(empty, [](Vm&, const Value&, Args) { return text(""); });
    net->set("network_enable", number(0)), net->set("error_exit", number(0)), net->set("my_id", number(0)), net->set("my_name", text(""));
    net->set("language", text("")), net->set("pipe", Value{}), net->set("im_pipe", Value{});
    return object_value(net);
}

} // namespace gt4r::menu
