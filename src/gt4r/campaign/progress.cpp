#include "gt4r/campaign/progress.h"

#include <algorithm>
#include <cstdlib>

namespace gt4r::campaign {

int Award::paint() const {
    if (extra.empty() || extra == "-" || extra == "ending") return -1;
    return std::max(0, std::atoi(extra.c_str()) - 1);
}

bool Event::inherits_prize(const Award& award) const {
    // A ticket may name the first race (01) while its prize names the group (00).
    const auto group = [](std::string_view code) { return code.size() > 2 ? code.substr(0, code.size() - 2) : code; };
    return from_disc() && award.kind == "win" && group(original) == group(award.detail) &&
           !overrides("event", "prize_car") && !overrides("event", "prize_cars");
}

bool Rules::includes(const Award& a) const {
    if (a.kind == "license" || a.kind == "all_silver" || a.kind == "all_gold") return licenses.count(license_id(a.detail));
    if (a.kind.starts_with("mission_")) {
        const auto range = values(a.detail);
        if (range.empty()) return false;
        const int first = std::atoi(range.front().c_str()), last = std::atoi(range.back().c_str());
        if (first < 1 || last < first || last > 99) return false;
        for (int i = first; i <= last; ++i)
            if (!missions.count(mission_label(i))) return false;
        return true;
    }
    return disc || award_changes.count(a.id);
}

Award Rules::apply_changes(const Award& a) const {
    const auto change = award_changes.find(a.id);
    if (change == award_changes.end()) return a;
    return {a.id, a.kind, a.detail, a.type, change->second, "-"};
}

const Award* Resolved::disc_prize(const Event& event) const {
    // A win prize in [awards] remains the source until the placement sets its own.
    if (!catalog || !event.from_disc()) return nullptr;
    const Award* removed = nullptr;
    for (const auto& a : catalog->awards) {
        if (a.type != "car" || !event.inherits_prize(a)) continue;
        if (!rules.apply_changes(a).removed()) return &a;
        removed = &a;
    }
    return removed;
}

std::vector<gt3r::data::ModEventPrize> Resolved::prize_cars(const Event& event) const {
    if (const auto* source = disc_prize(event)) {
        const auto prize = rules.apply_changes(*source);
        if (prize.removed()) return {};
        return {{prize.content, prize.paint()}};
    }
    return event.def.prize_cars;
}

const Event* Resolved::bonus_event(const Reward& reward) const {
    // Only a single win belongs to one event. A missing target stays in the
    // milestone list so the author can repair the condition.
    const auto& goals = reward.gate.conditions;
    if (goals.size() != 1 || goals.front().kind != Goal::Win) return nullptr;
    return event(goals.front().id);
}

MilestoneCounts Resolved::milestone_counts() const {
    MilestoneCounts counts;
    for (const auto& a : catalog->awards) {
        if (!a.milestone()) continue;
        if (rules.award_changes.count(a.id)) ++counts.changed;
        if (rules.includes(a) && !rules.apply_changes(a).removed()) ++counts.active;
    }
    for (const auto& reward : rules.rewards) {
        if (bonus_event(reward)) continue;
        ++counts.custom;
        if (!reward.gate.empty()) ++counts.active;
    }
    return counts;
}

bool Progress::meets(const Requirement& goal) const {
    switch (goal.kind) {
    case Goal::Win: return wins.count(goal.id);
    case Goal::License: return licenses.count(goal.id);
    case Goal::Mission: return missions.count(goal.id);
    case Goal::Completion: return permille() >= goal.count;
    case Goal::Hall: {
        const auto it = halls.find(goal.id);
        return (it == halls.end() ? 0 : it->second) >= goal.count;
    }
    }
    return false;
}

bool Progress::allows(const Gate& gate) const {
    for (const auto& goal : gate.conditions)
        if (meets(goal) == gate.any) return gate.any;
    return gate.empty() || !gate.any;
}

bool Progress::allows(const Event& e, const Rules& rules) const {
    const auto it = rules.halls.find(e.hall);
    return (it == rules.halls.end() || allows(it->second)) && allows(e.gate);
}

bool Progress::finished(const Rules& rules) const {
    return rules.ending && (rules.finish.empty() ? goals > 0 && achieved == goals : allows(rules.finish));
}

std::string Progress::explain(const Gate& gate, const Resolved& c) const {
    if (allows(gate)) return {};
    std::vector<std::string> text;
    for (const auto& g : gate.conditions) {
        if (meets(g)) continue;
        switch (g.kind) {
        case Goal::Win: {
            const auto* e = c.event(g.id);
            text.push_back("Win " + (e ? e->title(*c.catalog) : g.id));
            break;
        }
        case Goal::Hall: text.push_back("Win " + std::to_string(g.count) + " in " + g.id); break;
        case Goal::License: text.push_back("Earn license " + g.id); break;
        case Goal::Mission: text.push_back("Win mission " + g.id); break;
        case Goal::Completion: text.push_back("Reach " + std::to_string(g.count / 10) + (g.count % 10 ? "." + std::to_string(g.count % 10) : "") + "%"); break;
        }
    }
    return join(text, gate.any ? " or " : " and ");
}

namespace {
bool won(u32 w) { return (w & 15) != 0 && (w >> 4 & 15) == 0; }
int weight(const Event& e) { return e.optional ? 0 : int(e.rounds.size()) + int(e.def.championship); }
int goals(const Resolved& c) {
    int total = int(c.rules.required_missions.size() + c.rules.required_licenses.size());
    for (const auto& e : c.events) total += weight(e);
    return total;
}
} // namespace

Progress progress(const Resolved& c, const Record& read) {
    Progress p;
    p.goals = goals(c);
    for (const auto& e : c.events) {
        bool all = !e.rounds.empty();
        for (const auto& r : e.rounds) {
            const auto w = read(r.code);
            const bool first = won(w);
            all &= first;
            if (!e.optional && first) ++p.achieved;
            p.points += int(w >> 16 & 255);
        }
        if (e.def.championship) {
            const auto title = read(e.item);
            all = won(title);
            p.points += int(title >> 16 & 255);
            if (all && !e.optional) ++p.achieved;
        }
        if (all) p.wins.insert(e.id), ++p.halls[e.hall];
    }
    for (const auto& [id, gate] : c.rules.missions) {
        const auto w = read(id);
        if (won(w)) {
            p.missions.insert(id);
            if (c.rules.required_missions.count(id)) ++p.achieved;
        }
        p.points += int(w >> 16 & 255);
    }
    for (const auto& [id, gate] : c.rules.licenses) {
        const auto it = c.catalog->licenses.find(id);
        if (it == c.catalog->licenses.end() || it->second.empty()) continue;
        const bool passed = std::all_of(it->second.begin(), it->second.end(), [&](const auto& label) {
            const u32 w = read(label);
            return (w & 15) == 1 ? (w >> 4 & 15) < 13 : won(w);
        });
        if (passed) {
            p.licenses.insert(id);
            if (c.rules.required_licenses.count(id)) ++p.achieved;
        }
    }
    return p;
}

void check_progression(Resolved& c) {
    Progress possible;
    possible.goals = goals(c);
    // Monotone unlocks can be solved by adding every reachable goal until
    // nothing changes. A loop with an alternative entrance is legitimate.
    for (;;) {
        const size_t before = possible.licenses.size() + possible.missions.size() + possible.wins.size();
        for (const auto& [id, gate] : c.rules.licenses)
            if (possible.allows(gate) && possible.licenses.insert(id).second && c.rules.required_licenses.count(id)) ++possible.achieved;
        for (const auto& [id, gate] : c.rules.missions)
            if (possible.allows(gate) && possible.missions.insert(id).second && c.rules.required_missions.count(id)) ++possible.achieved;
        for (const auto& e : c.events)
            if (possible.allows(e, c.rules) && possible.wins.insert(e.id).second) {
                ++possible.halls[e.hall];
                possible.achieved += weight(e);
            }
        if (before == possible.licenses.size() + possible.missions.size() + possible.wins.size()) break;
    }
    auto check = [&](const std::string& path, const std::string& key, const Gate& gate, bool optional = false) {
        for (const auto& r : gate.conditions) {
            if ((r.kind == Goal::Win && !c.event(r.id)) || (r.kind == Goal::License && !c.rules.licenses.count(r.id)) ||
                (r.kind == Goal::Mission && !c.rules.missions.count(r.id)) ||
                (r.kind == Goal::Hall && std::none_of(c.events.begin(), c.events.end(), [&](const auto& e) { return e.hall == r.id; }))) {
                c.notices.push_back({path, key, "Missing requirement " + r.id});
                return;
            }
        }
        if (!possible.allows(gate)) c.notices.push_back({path, key, "Unreachable. " + possible.explain(gate, c), optional});
    };
    for (const auto& e : c.events) {
        check(e.file, "event", e.gate, e.optional);
        // A missing license can bar an A-Spec entry. B-Spec may still
        // be an alternative, so only explicit unlocks are hard failures.
        const auto* source = c.catalog ? c.catalog->event(e.original) : nullptr;
        std::set<int> licenses;
        if (source && !e.overrides("entry", "license")) {
            for (const auto& round : e.rounds)
                if (const auto* row = source->round(round.original)) licenses.insert(row->license);
        } else licenses.insert(e.def.license);
        constexpr const char* ids[] = {"", "b", "a", "ib", "ia", "s"};
        for (int license : licenses)
            if (license > 0 && license <= 5 && !c.rules.licenses.count(ids[license]))
                c.notices.push_back({e.file, "license", "A-Spec needs license " + std::string(ids[license]) + " which is unavailable.", true});
        check(e.file, "prize", e.prize_gate);
        if (e.def.allowed.size() == 1) {
            const auto prizes = c.prize_cars(e);
            if (std::any_of(prizes.begin(), prizes.end(), [&](const auto& p) { return p.car == e.def.allowed[0]; }))
                c.notices.push_back({e.file, "allowed", "Check that the required car is available before its own prize.", true});
        }
    }
    for (const auto& [id, gate] : c.rules.halls) check("progression.ini", "hall:" + id, gate);
    for (const auto& [id, gate] : c.rules.licenses) check("progression.ini", "license:" + id, gate, !c.rules.required_licenses.count(id));
    for (const auto& [id, gate] : c.rules.missions) check("progression.ini", "mission:" + id, gate, !c.rules.required_missions.count(id));
    for (const auto& r : c.rules.rewards) check("progression.ini", "reward:" + r.id, r.gate);
    if (c.rules.ending) check("progression.ini", "ending", c.rules.finish);
    bool starter = c.rules.used && !c.rules.weeks.count(0), unknown = false;
    for (const auto& d : c.dealers) {
        check(d.file, "dealer", d.gate);
        for (const auto& o : d.cars) {
            check(d.file, o.car, o.gate);
            if (!Progress{}.allows(d.gate) || !Progress{}.allows(o.gate)) continue;
            const auto it = c.catalog->prices.find(o.car);
            if (!o.price && it == c.catalog->prices.end()) unknown = true;
            else if (!c.rules.credits || (o.price ? *o.price : it->second) <= *c.rules.credits) starter = true;
        }
    }
    for (const auto& [week, w] : c.rules.weeks)
        for (const auto& o : w.offers) {
            check("used/" + std::to_string(week) + ".ini", std::to_string(o.slot), o.gate);
            if (week || !Progress{}.allows(o.gate)) continue;
            if (!o.price) unknown = true;
            else if (!c.rules.credits || *o.price <= *c.rules.credits) starter = true;
        }
    if (!starter && !unknown && !c.rules.disc_garage) c.notices.push_back({"progression.ini", "starting_credits", "No affordable starter car was found. Check other ways to earn one.", true});
    if (!possible.goals) c.notices.push_back({"progression.ini", "", "No required events, missions or licenses. Completion stays at 0%.", true});
    if (c.events.empty() && !possible.goals) c.notices.push_back({"events", "", "Add an event or a required mission or license before playing."});
}

} // namespace gt4r::campaign
