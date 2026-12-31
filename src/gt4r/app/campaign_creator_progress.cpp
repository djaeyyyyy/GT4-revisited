#include "gt4r/app/campaign_creator.h"
#include "gt4r/campaign/progress.h"
#include "gt4r/save/codec.h"

#include <algorithm>
#include <charconv>

namespace gt4r::campaign {
namespace {

std::string license_title(const std::string& id) {
    if (id == "coffee") return "Coffee breaks";
    std::string label = id;
    for (auto& c : label) c = char(std::toupper((unsigned char)c));
    return "License " + label;
}

std::string mission_number(const std::string& id) {
    return id.starts_with("l0m") ? std::to_string(std::atoi(id.c_str() + 3)) : id;
}

std::string mission_title(const Catalog& catalog, const std::string& id) {
    const auto it = catalog.missions.find(id);
    auto title = "Mission " + mission_number(id);
    if (it != catalog.missions.end() && can_show(it->second) && !it->second.empty()) title += "    " + it->second;
    return title;
}

std::string required_list(const std::set<std::string>& ids) {
    return ids.empty() ? "none" : join({ids.begin(), ids.end()});
}

} // namespace

std::string Creator::describe(const Requirement& goal) const {
    switch (goal.kind) {
    case Goal::Win: {
        const auto* e = career_->event(goal.id);
        if (!e) return "Win " + goal.id;
        const auto title = e->title(*catalog_);
        const bool shared = std::any_of(career_->events.begin(), career_->events.end(), [&](const auto& other) {
            return &other != e && other.title(*catalog_) == title;
        });
        return "Win " + title + (shared ? " (" + goal.id + ")" : "");
    }
    case Goal::Hall: return "Win " + std::to_string(goal.count) + " in " + hall_name(goal.id);
    case Goal::License: return goal.id == "coffee" ? "Complete the coffee breaks" : "Earn " + license_title(goal.id);
    case Goal::Mission: return mission_title(*catalog_, goal.id);
    case Goal::Completion: return "Reach " + percentage(goal.count) + "% completion";
    }
    return {};
}

std::string Creator::describe(const Gate& gate, const std::string& empty) const {
    if (gate.empty()) return empty;
    if (gate.conditions.size() == 1) return describe(gate.conditions.front());
    if (gate.conditions.size() == 2) return gate.any ? "Either condition" : "Both conditions";
    return (gate.any ? "Any of " : "All ") + std::to_string(gate.conditions.size()) + " conditions";
}

void Creator::condition(PageRows& r, const std::string& title, const std::string& path, const std::string& section, const Gate& gate,
                        const std::string& subject) {
    const auto value = describe(gate, section == "ending" ? "100% completion" : section.starts_with("reward:") ? "Choose a goal" : "None");
    button(r, title, value, "Edit requirements", [=, this] {
        gate_ = gate, gate_path_ = path, gate_section_ = section;
        open(Page::Gate, std::string(gt3r::trim(title)), subject);
    });
}

void Creator::save_gate(bool reset) {
    auto doc = gate_path_.starts_with("used/") ? week_file(std::atoi(gate_path_.c_str() + 5)) : draft_->open(gate_path_);
    set_gate(doc, gate_section_, reset ? nullptr : &gate_);
    if (write(gate_path_, doc) && reset) back();
}

void Creator::build_gate(PageRows& r) {
    r.choice("Match", {"All conditions", "Any condition"}, size_t(gate_.any), [this](size_t i) {
        gate_.any = i == 1;
        if (!gate_.empty()) save_gate();
    });
    const auto add = [this](Requirement req) {
        if (std::any_of(gate_.conditions.begin(), gate_.conditions.end(), [&](const auto& g) {
                return g.kind == req.kind && g.id == req.id && g.count == req.count;
            })) return say("That condition is already on the list.");
        gate_.conditions.push_back(std::move(req));
        save_gate();
    };
    r.heading("Add condition");
    button(r, "Win an event", "", "Choose an event", [this, add] {
        choose("Win an event", events(), [add](auto id) { add({Goal::Win, id}); });
    });
    button(r, "Wins in a hall", "", "choose a hall and count", [this, add] {
        choose("Choose a hall", halls(false), [this, add](const auto& id) {
            int count = 0;
            for (const auto& e : career_->events) if (e.hall == id) ++count;
            number("Wins in " + hall_name(id), 1, 1, count, [add, id](int n) { add({Goal::Hall, id, n}); });
        });
    });
    button(r, "Earn a license", "", "choose a category", [this, add] {
        Options list;
        for (const auto& [id, g] : career_->rules.licenses) list.emplace_back(id, license_title(id));
        choose("Earn a license", std::move(list), [add](auto id) { add({Goal::License, id}); });
    });
    button(r, "Win a mission", "", "choose a mission", [this, add] {
        Options list;
        for (const auto& [id, g] : career_->rules.missions) list.emplace_back(id, mission_title(*catalog_, id));
        choose("Win a mission", std::move(list), [add](auto id) { add({Goal::Mission, id}); });
    });
    button(r, "Completion", "0 to 100%", "set a percentage", [this, add] {
        type("Completion percentage", "50", [this, add](const std::string& s) {
            const auto dot = s.find('.');
            const auto* end = s.data() + std::min(dot, s.size());
            int v = 0;
            const auto result = std::from_chars(s.data(), end, v);
            if (result.ec != std::errc{} || result.ptr != end || v < 0 || v > 100 ||
                (dot != s.npos && (dot + 2 != s.size() || s.back() < '0' || s.back() > '9' || (v == 100 && s.back() != '0'))))
                return say("Use 0 to 100 and at most one decimal place.", true);
            add({Goal::Completion, {}, 10 * v + (dot == s.npos ? 0 : s.back() - '0')});
        });
    });
    r.heading("Current conditions");
    if (gate_.empty()) r.info("None", gate_section_ == "ending" ? "Finish at 100% completion" :
                             gate_section_.starts_with("reward:") ? "Add at least one condition" : "No extra requirements");
    for (size_t i = 0; i < gate_.conditions.size(); ++i)
        button(r, describe(gate_.conditions[i]), "Remove", "remove condition", [this, i] {
            gate_.conditions.erase(gate_.conditions.begin() + long(i));
            save_gate();
        });
    if (!gate_.empty()) button(r, "Clear all conditions", "", "remove requirements", [this] { gate_ = {}; save_gate(); });
    button(r, "Restore original requirements", "", "Undo custom requirements", [this] { save_gate(true); });
}

void Creator::targets(PageRows& r, bool licenses) {
    const auto& rules = career_->rules;
    const auto& active = licenses ? rules.licenses : rules.missions;
    const auto& required = licenses ? rules.required_licenses : rules.required_missions;
    const std::string key = licenses ? "licenses" : "missions";
    const auto change = [this, key, licenses](const std::string& id, size_t value) {
        const auto& rules = career_->rules;
        auto doc = draft_->open(kProgress);
        if (id.empty()) {
            doc.set("progression", key, value ? "disc" : "none");
            doc.set("progression", "required_" + key, value == 2 ? "all" : "none");
        } else {
            std::set<std::string> included;
            for (const auto& [name, g] : licenses ? rules.licenses : rules.missions) included.insert(name);
            auto goals = licenses ? rules.required_licenses : rules.required_missions;
            if (value) included.insert(id);
            else included.erase(id);
            if (value == 2) goals.insert(id);
            else goals.erase(id);
            doc.set("progression", key, required_list(included));
            doc.set("progression", "required_" + key, required_list(goals));
        }
        write(kProgress, doc);
    };
    button(r, "Set all", std::to_string(active.size()) + " included", "change the entire list", [this, key, change] {
        choose("All " + key, {{"0", "Off"}, {"1", "Optional"}, {"2", "Required for completion"}, {"reset", "Reset to source"}},
               [this, key, change](const auto& value) {
            if (value != "reset") return change({}, size_t(value.front() - '0'));
            auto doc = draft_->open(kProgress);
            doc.remove("progression", key);
            doc.remove("progression", "required_" + key);
            write(kProgress, doc);
        });
    });
    undo(r);
    const auto one = [&](const std::string& id, const std::string& name, const std::string& section) {
        const auto it = active.find(id);
        r.choice(name, {"Off", "Optional", "Required"}, it == active.end() ? 0 : required.count(id) ? 2 : 1,
                 [change, id](size_t i) { change(id, i); });
        if (it != active.end()) condition(r, "    Requirements", kProgress, section, it->second, name);
    };
    if (licenses) {
        for (const std::string id : {"b", "a", "ib", "ia", "s", "coffee"})
            if (catalog_->licenses.count(id)) one(id, license_title(id), "license:" + id);
    } else {
        for (const auto& [id, name] : catalog_->missions) one(id, mission_title(*catalog_, id), "mission:" + mission_number(id));
    }
}

void Creator::add_reward(const std::string& event) {
    car(event.empty() ? "Milestone reward" : "Bonus car", {}, [this, event](const auto& c) {
        auto doc = draft_->open(kProgress);
        auto id = std::string("reward_1");
        for (int n = 2; career_->rules.settings.find("reward:" + id); ++n) id = "reward_" + std::to_string(n);
        const auto section = "reward:" + id;
        doc.set(section, "car", c.label);
        doc.set(section, "paint", std::to_string(c.paint));
        if (!event.empty()) doc.set(section, "requires_win", event);
        if (write(kProgress, doc)) {
            open(Page::Reward, "Custom reward", id);
            pages_.back().focus_id = id;
        }
    }, true);
}

void Creator::reward_row(PageRows& r, const Reward& reward, const std::string& label) {
    button(r, label, cars_->name(reward.car), "Edit the prize car and requirements", [this, id = reward.id] {
        open(Page::Reward, "Custom reward", id);
    }).bad = reward.gate.empty();
    if (focused(r)) preview_ = {Page::Reward, reward.id};
}

std::string Creator::milestone_count() const {
    const auto total = career_->milestone_counts().active;
    return std::to_string(total) + (total == 1 ? " car" : " cars");
}

void Creator::milestone_link(PageRows& r) {
    button(r, "Milestone rewards", milestone_count(), "Edit rewards for licenses, missions and campaign progress", [this] {
        open(Page::Milestones, "Milestone rewards");
    });
    if (focused(r)) preview_ = {Page::Milestones};
}

void Creator::milestones(PageRows& r) {
    const auto& rules = career_->rules;
    r.heading("Custom rewards");
    button(r, "Add milestone reward", "", "Choose a car, color and requirements", [this] { add_reward(); });
    for (const auto& reward : rules.rewards) {
        if (career_->bonus_event(reward)) continue;
        reward_row(r, reward, describe(reward.gate, "Needs a condition"));
    }
    std::string section;
    for (const auto& source : catalog_->awards) {
        if (!source.milestone()) continue;
        const auto a = rules.apply_changes(source);
        std::string group, name;
        if (a.kind == "license" || a.kind == "all_silver" || a.kind == "all_gold") {
            group = "Licenses";
            const auto title = license_title(license_id(a.detail));
            name = a.kind == "license" ? "Pass " + title : title + (a.kind == "all_silver" ? ", silver or better" : ", all gold");
        } else if (a.kind.starts_with("mission_")) {
            group = "Driving missions";
            const std::string place = a.kind == "mission_2nd" ? "Top two in " : a.kind == "mission_3rd" ? "Top three in " : "Win ";
            name = place + "missions " + join(values(a.detail), " to ");
        } else if (a.kind == "achievement") {
            group = "Campaign completion";
            name = a.detail + "% complete";
        } else if (a.kind == "hall_clear") {
            group = "Win every event";
            name = display_name(a.detail);
            for (const auto& h : catalog_->halls) if (h.list == a.detail) name = hall_name(h.id);
        } else if (a.kind.starts_with("aspec_")) {
            group = "A-spec points";
            name = "Reward " + a.detail;
        } else {
            group = "Other milestones";
            name = display_name(a.kind) + "    " + a.detail;
        }
        if (group != section) r.heading(section = group);
        const auto value = a.removed() ? "Removed" : rules.includes(a) ? cars_->name(a.content) : "Off";
        button(r, name, value, "Change or remove this reward", [this, id = a.id, label = a.removed() ? source.content : a.content, name] {
            choose(name, {{"car", "Change car"}, {"none", "Remove reward"}, {"reset", "Reset to source"}}, [this, id, label](const auto& action) {
                if (action == "car") return car("Prize car", label, [this, id](const auto& c) { set(kProgress, "awards", id, c.label); });
                set(kProgress, "awards", id, action == "none" ? std::optional<std::string>("none") : std::nullopt);
            });
        });
        if (focused(r)) preview_ = {Page::Milestones, a.id, name};
    }
    undo(r);
}

void Creator::progression_pages(Panel& p) {
    auto& r = p.rows;
    const auto& rules = career_->rules;
    if (p.page == Page::Licenses || p.page == Page::Missions) return targets(r, p.page == Page::Licenses);
    if (p.page == Page::Milestones) return milestones(r);
    if (p.page == Page::Reward) {
        const auto it = std::find_if(rules.rewards.begin(), rules.rewards.end(), [&](const auto& a) { return a.id == p.id; });
        if (it == rules.rewards.end()) {
            r.info("Reward removed", p.id);
            return undo(r);
        }
        const auto section = "reward:" + it->id;
        const auto* target = career_->bonus_event(*it);
        p.title = target ? "Bonus car" : "Custom reward";
        button(r, "Prize car", cars_->name(it->car), "Choose a car and factory color", [this, section, label = it->car] {
            car("Prize car", label, [this, section](const auto& c) {
                auto doc = draft_->open(kProgress);
                doc.set(section, "car", c.label);
                doc.set(section, "paint", std::to_string(c.paint));
                write(kProgress, doc);
            }, true);
        });
        Options paints{{"-1", "Random"}};
        for (const auto& paint : cars_->paints(it->car))
            if (!paint.custom) paints.emplace_back(std::to_string(paint.pick), paint.name);
        const auto selected = std::to_string(it->paint);
        if (std::none_of(paints.begin(), paints.end(), [&](const auto& p) { return p.first == selected; }))
            paints.emplace_back(selected, "Color " + std::to_string(it->paint + 1));
        r.pick("Color", paints, selected, [this, section](const auto& paint) { set(kProgress, section, "paint", paint); });
        condition(r, "Requirements", kProgress, section, it->gate, cars_->name(it->car));
        if (p.focus_id == it->id) p.focus_last();
        r.choice("Frequency", {"Once", "Repeat"}, size_t(it->repeat), [this, section](size_t i) { set(kProgress, section, "repeat", i ? "yes" : "no"); });
        const auto& parent = pages_[pages_.size() - 2];
        if (target && (parent.page != Page::Event || parent.id != target->id)) r.info("Listed under Events", target->title(*catalog_));
        if (!target && parent.page == Page::Event) r.info("Listed under Progression", "Milestone rewards");
        r.info("Reward ID", it->id);
        button(r, target ? "Remove bonus car" : "Remove reward", "", "Remove this reward", [this, section] {
            auto doc = draft_->open(kProgress);
            remove_section(doc, section);
            if (doc.get("progression", "source")) doc.set(section, "remove", "yes");
            if (write(kProgress, doc)) back();
        });
        return undo(r);
    }

    r.heading("New game");
    r.choice("Progression rules", {"Open", "Disc rules"}, size_t(rules.disc), [this](size_t i) { set(kProgress, "progression", "preset", i ? "disc" : "open"); });
    button(r, "Starting credits", rules.credits ? credits(*rules.credits) : "Disc amount", "set one-time opening balance", [this] {
        number("Starting credits", int(career_->rules.credits.value_or(-1)), 0, 999999999,
               [this](int n) { set(kProgress, "progression", "starting_credits", std::to_string(n)); });
    });
    if (rules.credits) button(r, "Use disc credits", "", "restore opening balance", [this] { set(kProgress, "progression", "starting_credits", "disc"); });
    r.choice("Starting garage", {"Empty", "Disc cars"}, size_t(rules.disc_garage), [this](size_t i) {
        set(kProgress, "progression", "garage", i ? "disc" : "empty");
    });
    if (!save::online_test_product(catalog_->disc.product))
        r.choice("Earlier save transfer", {"Off", "Disc rules"}, size_t(rules.transfer), [this](size_t i) {
            set(kProgress, "progression", "transfer", i ? "disc" : "none");
        });
    r.heading("Activities and rewards");
    button(r, "Licenses", std::to_string(rules.licenses.size()) + " categories", "Choose available and required licenses", [this] { open(Page::Licenses, "Licenses"); });
    button(r, "Driving missions", std::to_string(rules.missions.size()) + " offered", "Choose available and required missions", [this] { open(Page::Missions, "Driving missions"); });
    milestone_link(r);
    r.heading("Completion and ending");
    r.info("Required goals", std::to_string(progress(*career_, [](const auto&) { return 0; }).goals));
    if (rules.disc) {
        const auto* world = career_->event(rules.world);
        button(r, "World Championship", world ? world->title(*catalog_) : "No event", "Choose the championship used by the disc rules", [this] {
            auto list = events();
            list.insert(list.begin(), {"", "Use the disc default"});
            choose("World Championship", std::move(list), [this](const auto& id) {
                set(kProgress, "progression", "world", id.empty() ? std::nullopt : std::optional(id));
            });
        });
    }
    r.choice("Show ending", {"Off", "On"}, size_t(rules.ending), [this](size_t i) { set(kProgress, "progression", "ending", i ? "yes" : "no"); });
    if (rules.ending) condition(r, "Finish campaign", kProgress, "ending", rules.finish);
    undo(r);
}

} // namespace gt4r::campaign
