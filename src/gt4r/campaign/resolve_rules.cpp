#include "gt4r/campaign/resolve_internal.h"
#include "gt4r/campaign/authoring.h"

#include "gt4r/formats/db/mod_events.h"
#include "game/data/mod_events.h"

#include <algorithm>

namespace gt4r::campaign::detail {

Gate Resolver::gate(const Ini& ini, const std::string& section, const Gate& inherited) {
    const auto* s = ini.find(section);
    if (!s || std::none_of(s->entries.begin(), s->entries.end(), [](const auto& kv) {
            return kv.first == "require" || kv.first.starts_with("requires_");
        })) return inherited;
    Gate g;
    const auto mode = get(ini, section, "require", "all");
    if (mode == "none") return g;
    if (mode != "all" && mode != "any") issue(section, "require must be all, any or none");
    g.any = mode == "any";
    for (const auto& [k, text] : s->entries) {
        if (!k.starts_with("requires_")) continue;
        for (const auto& v : values(text)) {
            if (k == "requires_win") g.conditions.push_back({Goal::Win, v});
            else if (k == "requires_license") g.conditions.push_back({Goal::License, license_id(v)});
            else if (k == "requires_mission") g.conditions.push_back({Goal::Mission, v.starts_with("l0m") ? v : mission_label(number(v, k, 1, 99))});
            else if (k == "requires_hall") {
                const auto colon = v.rfind(':');
                if (colon == v.npos) issue(k, "Expected hall:count");
                else g.conditions.push_back({Goal::Hall, v.substr(0, colon), number(v.substr(colon + 1), k, 1, 10000)});
            } else if (k == "requires_completion") {
                const auto [whole, fraction] = parts(v, '.');
                const int n = number(whole, k, 0, 100) * 10 + (fraction.empty() ? 0 : number(fraction, k, 0, 9));
                if (n > 1000 || fraction.size() > 1) issue(k, "Expected a percentage from 0 to 100 with at most one decimal place");
                g.conditions.push_back({Goal::Completion, {}, n});
            } else issue(section, "Unknown condition " + k);
        }
    }
    return g;
}

void Resolver::race_defaults(const Ini& ini) {
    auto& d = out.rules.races;
    if (const auto source = ini.get("progression", "source")) {
        const auto [type, id] = parts(*source);
        const auto it = parents.find(id); // (rules() reports a missing parent)
        if (type == "campaign" && it != parents.end() && it->second->playable()) d = it->second->rules.races;
    }
    const auto value = [&](const char* key) -> std::optional<std::string> {
        auto v = ini.get("races", key);
        if (v && gt3r::to_lower(std::string(gt3r::trim(*v))) == "default") v = std::string();
        return v;
    };
    if (const auto v = value("cars")) d.cars = v->empty() ? -1 : number(*v, "races cars", 1, db::mod_race_opponent_room(false));
    if (const auto v = value("place")) d.place = v->empty() ? 0 : number(*v, "races place", 1, db::mod_race_opponent_room(false) + 1);
    if (const auto v = value("laps_scale")) {
        std::string n = gt3r::to_lower(*v);
        if (n.ends_with('x')) n.pop_back();
        d.laps = v->empty() ? 1 : number(n, "races laps_scale", 1, 8);
    }
    for (auto [key, scale] : {std::pair{"tire_wear_scale", &d.tire_wear}, {"fuel_usage_scale", &d.fuel_usage}})
        if (const auto v = value(key)) {
            if (v->empty()) *scale = 0;
            else if (const auto n = gt3r::data::mod_event_scale(*v)) *scale = *n;
            else issue(std::string("races ") + key, "Expected default, 1x, 2x or 4x, got '" + *v + "'");
        }
}

void Resolver::rules(const Ini& input) {
    auto& r = out.rules;
    const Catalog& catalog = *out.catalog;
    if (const auto source = input.get("progression", "source")) {
        auto [type, id] = parts(*source);
        if (type != "campaign") issue("source", "Expected campaign:id");
        else if (const auto* p = parent(id)) {
            r.settings = p->rules.settings;
            r.weeks = p->rules.weeks;
            for (auto& [n, week] : r.weeks) {
                week.file.clear();
                week.source_slots.clear();
                for (const auto& o : week.offers) week.source_slots.insert(o.slot);
            }
        }
    }
    // Each gate is one expression. A child's alternative must replace all
    // of the parent's clauses, including those of a different kind.
    for (const auto& s : input.sections())
        if (std::any_of(s.entries.begin(), s.entries.end(), [](const auto& kv) {
                return kv.first == "require" || kv.first.starts_with("requires_");
            })) set_gate(r.settings, s.name, nullptr);
    merge(r.settings, input);
    const auto& ini = r.settings;
    auto setting = [&](const std::string& key, const std::string& fallback) { return get(ini, "progression", key, fallback); };
    const auto preset = setting("preset", "open"), used = setting("used", "disc");
    if (preset != "open" && preset != "disc") issue("preset", "Choose open or disc");
    if (used != "disc" && used != "none") issue("used", "Choose disc or none");
    r.disc = preset == "disc", r.used = used == "disc";
    const auto garage = setting("garage", r.disc ? "disc" : "empty");
    if (garage != "disc" && garage != "empty") issue("garage", "Choose disc or empty");
    r.disc_garage = garage == "disc";
    const auto transfer = setting("transfer", r.disc ? "disc" : "none");
    if (transfer != "disc" && transfer != "none") issue("transfer", "Choose disc or none");
    r.transfer = transfer == "disc";
    if (auto credits = ini.get("progression", "starting_credits"); credits && *credits != "disc" && !credits->empty())
        r.credits = number(*credits, "starting_credits", 0, 999999999);
    auto include = [&](const std::string& value, bool license, auto& target) {
        const auto& key = license ? "licenses" : "missions";
        auto add = [&](const std::string& id) {
            if (license ? !catalog.licenses.count(id) : !catalog.missions.count(id)) issue(key, "Unknown " + id);
            else target.emplace(id, Gate{});
        };
        if (value == "disc" || value == "all") {
            if (license) {
                for (const auto& [id, tests] : catalog.licenses) add(id);
            } else {
                for (const auto& [id, name] : catalog.missions) add(id);
            }
        } else if (value != "none") {
            for (const auto& v : values(value)) {
                if (license) add(license_id(v));
                else if (v.starts_with("l0m")) add(v);
                else {
                    const auto [start, end] = parts(v, '-');
                    const int a = number(start, key, 1, 99), b = end.empty() ? a : number(end, key, a, 99);
                    for (int i = a; i <= b; ++i) add(mission_label(i));
                }
            }
        }
    };
    include(setting("missions", r.disc ? "disc" : "none"), false, r.missions);
    include(setting("licenses", "disc"), true, r.licenses);
    const auto required = [&](const std::string& list, bool license, auto& target, auto& dest) {
        if (list == "all" || list == "yes") {
            for (const auto& [id, g] : target) dest.insert(id);
        } else if (list != "none" && list != "no") {
            std::map<std::string, Gate> entries;
            include(list, license, entries);
            for (const auto& [id, g] : entries) {
                if (!target.count(id)) issue("required", "Removed item " + id + " is still required");
                else dest.insert(id);
            }
        }
    };
    required(setting("required_missions", "all"), false, r.missions, r.required_missions);
    required(setting("required_licenses", "none"), true, r.licenses, r.required_licenses);
    for (auto& [id, g] : r.licenses) g = gate(ini, "license:" + id);
    for (auto& [id, g] : r.missions) g = gate(ini, "mission:" + std::to_string(std::atoi(id.c_str() + 3)));
    for (const auto& event : out.events)
        if (event.original == catalog.world && !event.original.empty() && (r.world.empty() || event.id == catalog.world)) r.world = event.id;
    r.world = setting("world", r.world);
    if (ini.get("progression", "world") && !r.world.empty() && !out.event(r.world))
        issue("world", "Missing event " + r.world);
    if (r.disc) {
        const bool spec = catalog.disc.mod == DiscMod::SpecII;
        auto has = [&](std::string_view hall) {
            return std::any_of(out.events.begin(), out.events.end(), [&](const auto& e) { return e.hall == hall; });
        };
        if (has("endurance")) r.halls["endurance"].conditions.push_back({Goal::Completion, {}, spec ? 200 : 250});
        if (has("extreme")) {
            if (spec) r.halls["extreme"].conditions.push_back({Goal::License, "ib"});
            else r.halls["extreme"].conditions.push_back({Goal::Win, r.world.empty() ? catalog.world : r.world});
        }
        for (auto& e : out.events)
            if (e.id == r.world && !e.gate_set) {
                // Spec II's canEntryGTWorldChamp accepts a career with no event wins.
                if (!spec) {
                    for (const auto& other : out.events)
                        if (!other.optional && other.id != e.id && (other.hall == "beginner" || other.hall == "professional"))
                            e.gate.conditions.push_back({Goal::Win, other.id});
                }
                e.gate = gate(ini, "world", e.gate);
            }
    }
    r.ending = flag(setting("ending", "yes"), "ending");
    if (r.disc && !r.world.empty()) r.finish.conditions.push_back({Goal::Win, r.world});
    r.finish = gate(ini, "ending", r.finish);
    for (const auto& section : ini.sections()) {
        const auto& name = section.name;
        auto [type, id] = parts(name);
        if (type == "hall") {
            if (list_name(id).empty()) issue(name, "Unknown hall " + id);
            r.halls[id] = gate(ini, name, r.halls[id]);
        } else if (type == "reward") {
            if (!valid_id(id)) issue(name, "Invalid reward ID");
            if (flag(get(ini, name, "remove", "no"), name)) continue;
            Reward reward;
            reward.id = id, reward.car = get(ini, name, "car");
            car(reward.car, name);
            reward.gate = gate(ini, name);
            if (reward.gate.empty()) issue(name, "Add an unlock condition for this prize");
            reward.paint = number(get(ini, name, "paint", "-1"), name, -1, 254);
            paint(reward.car, reward.paint, name);
            reward.repeat = flag(get(ini, name, "repeat", "no"), name);
            r.rewards.push_back(std::move(reward));
        } else if (name == "awards") {
            for (const auto& [key, value] : section.entries) {
                if (std::none_of(catalog.awards.begin(), catalog.awards.end(), [&](const auto& a) { return a.id == key; }))
                    issue(name, "Unknown disc prize " + key);
                if (!value.empty() && value != "none") car(value, key);
                r.award_changes[key] = value;
            }
        } else if (!name.empty() && name != "progression" && name != "races" && name != "world" && name != "ending" && type != "license" && type != "mission")
            issue(name, "Unknown progression section");
    }
}

} // namespace gt4r::campaign::detail
