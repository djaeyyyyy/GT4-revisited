#include "gt4r/menu/campaign_menus.h"
#include "gt4r/menu/race_natives.h"

#include <algorithm>
#include <array>
#include <map>

namespace gt4r::menu {
using script::Module;
using script::Value;
using script::Vm;

namespace {

std::string paint(int n) { return n < 0 ? "-" : std::to_string(n + 1); }

// PresentRoot::win normally consumes present_result and improves spot_result, the
// place shown on the ticket and course page. Campaign claims bypass that script,
// and events without a prize never call it. Take pending results on entry to GT
// mode so this also covers earlier saves, without undoing a player's Clear Results.
void update_spot_results(GameNatives& n, const campaign::Event& e) {
    auto& units = n.state().mod_race_units;
    for (const auto& round : e.rounds) {
        const auto it = units.find(n.config.campaign->record(round.code));
        if (it == units.end()) continue;
        auto& word = it->second;
        const u32 last = word >> 8 & 15, shown = word >> 12 & 15;
        if (last < 8 && last < shown) word = (word & ~0xF000u) | last << 12;
        word |= 0xF00u;
    }
}

void replace_prizes(GameNatives& n, const std::shared_ptr<Module>& data) {
    constexpr std::array<const char*, 5> names{"condition", "detail", "type", "content", "content2"};
    const auto& c = *n.config.campaign;
    auto& menus = campaign_menus(n);
    if (menus.presents.lock() == data || !data->find("condition_carlist")) return;
    menus.presents = data;
    menus.prizes.clear();
    menus.ending_prize = nullptr;
    n.disc_presents = 0;
    n.mod_presents.clear();
    std::array<std::vector<Value>, 5> lists;
    const auto put = [&](CampaignPrize p, const std::array<std::string, 5>& row) {
        for (size_t i = 0; i < lists.size(); ++i) lists[i].push_back(Value::string(row[i]));
        n.mod_presents.push_back(p.key);
        menus.prizes.push_back(std::move(p));
    };
    const auto& rules = c.rules;
    const auto finish = [&](const campaign::Event& e) {
        return rules.ending && rules.finish.conditions.size() == 1 && rules.finish.conditions.front().kind == campaign::Goal::Win &&
               rules.finish.conditions.front().id == e.id;
    };
    std::map<std::string, bool> placed; // record owner -> the disc's win script handles the prize
    for (const auto& source : c.catalog->awards) {
        const auto a = rules.apply_changes(source);
        if (a.removed() && rules.award_changes.count(a.id)) continue;
        if (a.kind == "win") {
            for (const auto& e : c.events) {
                if (!e.inherits_prize(a)) continue;
                const auto& key = c.record_owner(e);
                const bool inherited = e.prize_gate.empty() && !e.repeat_set && rules.disc;
                if (!placed.emplace(key, inherited).second) continue;
                std::string extra = a.extra;
                if (extra == "ending" && (!finish(e) || !e.prize_gate.empty())) extra = "-";
                if (extra == "ending") menus.ending_prize = &e;
                const auto detail = e.uses_original_codes() ? a.detail : e.item;
                put({"prize:" + key, &e, nullptr, inherited}, {a.kind, detail, a.type, a.content, extra});
            }
        } else if (rules.includes(a)) {
            put({"award:" + a.id}, {a.kind, a.detail, a.type, a.content, a.extra});
        }
    }
    for (const auto& e : c.events) {
        const auto prize = placed.find(c.record_owner(e));
        if (!e.def.championship && (prize == placed.end() || !prize->second)) update_spot_results(n, e);
        if (e.def.prize_cars.empty() || prize != placed.end()) continue;
        const auto& first = e.def.prize_cars.front();
        put({"prize:" + e.id, &e}, {"win", e.item, "car", first.car, paint(first.paint)});
    }
    for (const auto& r : rules.rewards)
        put({"reward:" + r.id, nullptr, &r}, {"win", "reward_" + r.id, "car", r.car, paint(r.paint)});
    for (size_t i = 0; i < lists.size(); ++i) {
        const std::string prefix = names[i];
        if (const auto v = data->find(prefix + "_carnum")) v->value = Value::integer(s32(lists[i].size()));
        if (const auto v = data->find(prefix + "_carlist")) v->value = Value::array(std::move(lists[i]));
    }
}

// Leave the actual award to the disc's PresentRoot. This keeps its
// animation, prize car, calendar, paint draw and Spec II randomizer.
void check_claims(GameNatives& n) {
    const auto page = n.rt.vm().lookup("GTmodeProject::PresentRoot").as<Module>();
    if (!page) return;
    const auto cell = page->find("win");
    const auto fn = cell ? cell->value.as<script::Function>() : nullptr;
    if (!fn || fn->native) return;
    cell->value = Vm::native("win", [&n, was = cell->value](Vm& vm, const Value&, script::Args a) {
        const auto& prizes = campaign_menus(n).prizes;
        const auto index = a.empty() ? prizes.size() : size_t(vm.integer(a[0]));
        if (index >= prizes.size()) return Value::integer(0);
        const auto& gift = prizes[index];
        if (gift.inherited) {
            vm.then_call(was, std::vector<Value>(a.begin(), a.end()));
            return Value{};
        }
        auto& units = n.state().mod_race_units;
        if (units.count(gift.key)) return Value::integer(0);
        const auto p = campaign_progress(n);
        if (gift.event && (!p.wins.count(gift.event->id) || !p.allows(gift.event->prize_gate))) return Value::integer(0);
        if (gift.reward && !p.allows(gift.reward->gate)) return Value::integer(0);
        if (!gift.reward && !gift.event) return Value::integer(0);
        units[gift.key] = 1;
        return Value::integer(1);
    });
}

} // namespace

void campaign_presents(GameNatives& n) {
    if (const auto data = n.rt.vm().lookup("GTmodeProject::PresentData").as<Module>()) replace_prizes(n, data);
    check_claims(n);
}

void campaign_result(GameNatives& n, const RaceResult& r) {
    if (!r.finished || r.kind == RaceResult::Kind::Course) return;
    const auto& c = *n.config.campaign;
    auto& s = n.state();
    const auto p = campaign_progress(n);
    const auto* e = c.by_code(r.race);
    const bool win = e && (r.kind == RaceResult::Kind::Championship ?
                     (!e->rounds.empty() && r.race == e->rounds.back().code && quick_work(s).get("SeriesRank") == 0) : r.place == 0);
    if (win && e->repeat) s.mod_race_units.erase("prize:" + e->id);
    // Repeating a win can earn the associated prize again. A different
    // race must never reopen an unrelated, already claimed reward.
    const bool mission = r.kind == RaceResult::Kind::Mission && r.place == 0;
    const bool license = r.kind == RaceResult::Kind::License && (r.result == "bronze" || r.result == "silver" || r.result == "gold");
    const auto category = license ? campaign::license_id(r.race.substr(0, 3)) : std::string();
    const auto repeated = [&](const campaign::Requirement& goal) {
        if (!p.meets(goal)) return false;
        switch (goal.kind) {
        case campaign::Goal::Win: return win && e->id == goal.id;
        case campaign::Goal::Hall: return win && e->hall == goal.id;
        case campaign::Goal::Mission: return mission && r.race == goal.id;
        case campaign::Goal::License: return license && category == goal.id;
        case campaign::Goal::Completion:
            return (win && !e->optional) || (mission && c.rules.required_missions.count(r.race)) ||
                   (license && c.rules.required_licenses.count(category));
        }
        return false;
    };
    for (const auto& reward : c.rules.rewards) {
        const auto& goals = reward.gate.conditions;
        if (reward.repeat && p.allows(reward.gate) && std::any_of(goals.begin(), goals.end(), repeated))
            s.mod_race_units.erase("reward:" + reward.id);
    }
    if (p.finished(c.rules) && !s.mod_race_units.count("ending")) {
        s.mod_race_units["ending"] = 1;
        s.options["can_watch_ending"] = s32(1);
        // Otherwise the disc's prize sequence already plays the ending.
        auto& menus = campaign_menus(n);
        menus.ending_pending = !e || menus.ending_prize != e;
        n.rt.note("Campaign complete. " + c.manifest.name);
    }
}

} // namespace gt4r::menu
