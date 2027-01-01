#include "gt4r/app/campaign_creator.h"
#include "gt4r/app/screen_campaign_creator.h"

#include "game/data/mod_events.h"
#include "gt4r/formats/db/mod_events.h"
#include "gt4r/formats/db/mod_makers.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/save/host_files.h"
#include "vfs/vfs.h"

#include <algorithm>

namespace gt4r::campaign {

std::string Creator::hall_name(const std::string& id) const {
    if (id.starts_with("dealer:")) {
        const auto it = makers_.find(id.substr(7));
        return (it == makers_.end() ? display_name(id.substr(7)) : it->second) + " one-make";
    }
    const auto* hall = catalog_->hall(id);
    return hall && can_show(hall->title) && !hall->title.empty() ? hall->title : db::mod_event_destination(id);
}

Options Creator::halls(bool all) const {
    Options result;
    std::set<std::string> seen;
    auto add = [&](const std::string& id) {
        if (!all && std::none_of(career_->events.begin(), career_->events.end(), [&](const auto& e) { return e.hall == id; })) return;
        if (seen.insert(id).second) result.emplace_back(id, hall_name(id));
    };
    for (const auto& h : catalog_->halls) add(h.id);
    for (const auto& e : career_->events) add(e.hall);
    if (all) {
        for (const auto& counter : catalog_->stock)
            if (counter.page != "complete") add("dealer:" + counter.maker);
        for (const auto& maker : app_.db()->mod_makers().makers()) add("dealer:" + maker.key);
    }
    return result;
}

Options Creator::events() const {
    Options result;
    for (const auto& e : career_->events) result.emplace_back(e.id, e.title(*catalog_) + "    " + e.id);
    return result;
}

int Creator::next_order(const std::string& hall) const {
    int pos = 0;
    for (const auto& e : career_->events) if (e.hall == hall) pos = std::max(pos, e.order);
    return std::min(1000000, pos + 10);
}

void Creator::add_event(const std::string& hall, const std::string& source, const std::string& key) {
    auto id = unique_id(*draft_, "events", key);
    if (career_->event(id)) id = unique_id(*draft_, "events", id + "_copy");
    const auto path = "events/" + id + ".ini";
    int order = next_order(hall);
    if (pages_.back().page == Page::Summary) {
        int original = 0;
        for (const auto& e : catalog_->events) {
            if (e.hall != hall) continue;
            original += 10;
            if (e.placement == key) { order = original; break; }
        }
    }
    Draft::Edit changes{{path, event_reference(id, source, hall, order)}};
    if (apply(std::move(changes))) {
        if (pages_.back().page == Page::Sources) back();
        if (pages_.back().page == Page::Hall) pages_.back().focus_id = id;
        say("Event added to " + hall_name(hall) + ".");
    }
}

void Creator::source_list(PageRows& r, const std::string& hall) {
    button(r, "From this disc", catalog_->disc.key, "choose an original event", [this, hall] {
        Options options;
        for (const auto& e : catalog_->events) {
            auto title = e.title + (e.level.empty() ? "" : "    " + e.level) + "    " + hall_name(e.hall);
            options.emplace_back(e.placement, std::move(title));
        }
        choose("Disc events", std::move(options), [this, hall](const auto& id) {
            for (const auto& e : catalog_->events)
                if (e.placement == id) return add_event(hall, "disc:" + e.code, id);
        });
    });
    button(r, "From a mod", "Installed events", "Choose an event from an enabled mod", [this, hall] {
        Options options;
        for (const auto& mod : app_.vfs()->mods()) {
            if (!mod.active()) continue;
            for (const auto& e : db::read_mod_event_folder(mod.root))
                options.emplace_back(mod.id + "/" + e.id, e.title + "    " + mod.name);
        }
        choose("Mod events", std::move(options), [this, hall](const auto& id) {
            add_event(hall, "mod:" + id, id.substr(id.find('/') + 1));
        });
    });
    button(r, "From this campaign", "Custom events", "Reuse an event you created here", [this, hall] {
        Options options;
        for (const auto& file : host::entries(draft_->manifest.root + "/definitions")) {
            if (file.dir || !file.name.ends_with(".ini")) continue;
            const auto key = file.name.substr(0, file.name.size() - 4);
            const auto doc = draft_->open("definitions/" + file.name);
            options.emplace_back(key, doc.get("event", "title").value_or(key));
        }
        choose("Custom events", std::move(options), [this, hall](const auto& id) { add_event(hall, "local:" + id, id); });
    });
}

void Creator::event_position(PageRows& r, const Event& event) {
    std::vector<std::string> names, files;
    size_t current = 0;
    for (const auto& e : career_->events) {
        if (event.hall != e.hall) continue;
        if (e.id == event.id) current = files.size();
        files.push_back(e.file);
        names.push_back(std::to_string(files.size()));
    }
    if (files.size() < 2) return;
    r.choice("Position in hall", names, current, [this, current, files = std::move(files)](size_t pos) mutable {
        if (pos == current || pos >= files.size()) return;
        auto moved = files[current];
        files.erase(files.begin() + long(current));
        files.insert(files.begin() + long(pos), moved);
        Draft::Edit batch;
        for (size_t i = 0; i < files.size(); ++i) {
            auto doc = draft_->open(files[i]);
            const auto order = std::to_string((i + 1) * 10);
            if (doc.get("event", "order") == order) continue;
            doc.set("event", "order", order);
            batch[files[i]] = doc.serialize();
        }
        apply(std::move(batch));
    });
}

void Creator::edit_event(const std::string& id, EventAction action) {
    const auto* entry = career_->event(id);
    if (!entry) return;
    auto edit = EventEdit::existing(draft_, *entry, *career_, *app_.db(), action == EventAction::Shared);
    app_.push(make_campaign_event_screen(app_, std::move(edit), action == EventAction::Prizes));
    returning_ = true;
}

std::string Creator::prize_name(const Event& event) const {
    const auto cars = career_->prize_cars(event);
    if (cars.empty()) return "No prize car";
    if (cars.size() == 1) return cars_->name(cars.front().car);
    return std::to_string(cars.size()) + " cars in draw";
}

void Creator::event_changes(PageRows& r, const Event& event) {
    const auto keep = [](const std::string& k) {
        return k == "id" || k == "source" || k == "hall" || k == "order" || k == "optional" ||
               k == "repeat" || k == "require" || k.starts_with("requires_");
    };
    const auto& file = event.file;
    const auto& doc = document(file);
    for (const auto& section : doc.sections()) {
        if (section.name == "prize") continue;
        std::string label = display_name(section.name), race, pool = section.name;
        bool added = false;
        for (size_t i = 0; i < event.rounds.size(); ++i)
            if (section.name == "race:" + event.rounds[i].id) {
                label = "Race " + std::to_string(i + 1);
                pool = "race" + std::to_string(i + 1);
                race = event.rounds[i].id;
                added = event.from_disc() && race != event.rounds[i].original;
                break;
            }
        for (const auto& [k, v] : section.entries) {
            if (section.name == "event" && (keep(k) || (k == "prize_paint" && doc.get("event", "prize_car")))) continue;
            if (section.name == "event" && (k == "rounds" || k == "championship")) {
                if (k == "rounds") r.info("Race order", event.rounds.size() == 1 ? "1 race" : std::to_string(event.rounds.size()) + " races");
                else r.info("Format", event.def.championship ? "Championship" : "Single races");
                continue;
            }
            if (k == "course" && added) continue;
            const bool car = section.name == "event" && (k == "prize_cars" || k == "prize_car");
            auto name = "Reset " + label + "  /  " + display_name(k);
            auto value = v.empty() ? "Cleared" : v;
            if (car) name = "Reset prize car", value = prize_name(event);
            if (k == "prizes") {
                name = race.empty() ? "Reset event prize money" : "Reset " + label + " prize money";
                value = credits(std::strtoul(v.c_str(), nullptr, 10)) + " for 1st";
            }
            button(r, name, value, "Restore original value", [this, file, s = section.name, k, pool] {
                auto doc = draft_->open(file);
                doc.remove(s, k);
                if (k == "prize_car") doc.remove(s, "prize_paint");
                if (k == "opponents") {
                    clear_pool_paints(doc, pool);
                    clear_pool_paints(doc, s);
                }
                if (const auto* section = doc.find(s); section && section->entries.empty()) remove_section(doc, s);
                write(file, doc);
            });
            if (focused(r) && !race.empty()) preview_ = {Page::Round, event.id, race};
            if (focused(r) && car) preview_ = {Page::Event, event.id, "prizes"};
        }
    }
    if (!r.rows.empty()) button(r, "Reset all event settings", "", "Restore source races and settings, keep hall order and unlocks", [this, file, keep] {
        auto doc = draft_->open(file);
        std::erase_if(doc.sections(), [](const auto& s) { return s.name != "event" && s.name != "prize"; });
        std::erase_if(doc.get_or_add("event").entries, [&](const auto& pair) { return !keep(pair.first); });
        write(file, doc);
    });
    if (const auto* a = career_->disc_prize(event); a && career_->rules.award_changes.count(a->id)) {
        // A win override in progression.ini can supply several copies of the
        // same event. Reset only this copy when another ticket depends on it.
        const auto& progress = document(kProgress);
        const bool shared = progress.get("progression", "source") ||
            std::any_of(career_->events.begin(), career_->events.end(), [&](const auto& other) {
                return other.id != event.id && (other.original == event.original || other.inherits_prize(*a));
            });
        r.info("Campaign prize", prize_name(event));
        button(r, "Restore disc prize", cars_->name(a->content), "Restore the disc prize for this event only", [this, file, a = *a, shared] {
            if (!shared) set(kProgress, "awards", a.id, std::nullopt);
            else set(file, "event", "prize_cars", a.content + (a.paint() < 0 ? "" : ":" + std::to_string(a.paint())));
        });
    }
    for (const auto& reward : career_->rules.rewards)
        if (career_->bonus_event(reward) == &event) reward_row(r, reward, "Bonus car");
    if (r.rows.empty()) r.info("No changes", "Using original event settings");
    undo(r);
}

Creator::RaceLength Creator::race_length(const Event& event, const DiscEvent* base, size_t index) {
    // A disc reference only stores the race length when the author changes it.
    const auto section = "race" + std::to_string(index + 1);
    if (base && !event.sets(section, "laps") && !event.sets(section, "time_limit"))
        if (const auto* row = base->round(event.rounds[index].original)) return {row->laps, row->minutes};
    return {event.def.races[index].laps, event.def.limits.time_limit(index)};
}

void Creator::event_pages(Panel& p) {
    auto& r = p.rows;
    const auto& c = *career_;
    if (p.page == Page::Halls) {
        // The race settings for every event ([races] in progression.ini); a placement's own value comes first.
        const RaceDefaults& d = c.rules.races;
        const auto races = [this](const char* key) {
            return [this, key](const std::string& value) {
                // (a campaign built on another writes "default" to drop the parent's setting)
                const bool child = document(kProgress).get("progression", "source").has_value();
                set(kProgress, "races", key, !value.empty() ? std::optional(value) : child ? std::optional<std::string>("default") : std::nullopt);
            };
        };
        const Options own{{"", "Event's own"}};
        r.heading("All races");
        Options cars = own, places = own, laps = own, scales = own;
        for (int n = 1; n <= db::mod_race_opponent_room(false); ++n) cars.emplace_back(std::to_string(n), std::to_string(n));
        for (int n = 1; n <= db::mod_race_opponent_room(false) + 1; ++n) {
            const int tens = n % 100 / 10, ones = n % 10;
            const char* th = tens == 1 || ones > 3 || ones == 0 ? "th" : ones == 1 ? "st" : ones == 2 ? "nd" : "rd";
            places.emplace_back(std::to_string(n), n == 1 ? "Pole" : std::to_string(n) + th);
        }
        for (int n = 2; n <= 8; ++n) laps.emplace_back(std::to_string(n) + "x", std::to_string(n) + "x");
        for (int n : {1, 2, 4}) scales.emplace_back(gt3r::data::mod_event_scale_key(n), gt3r::data::mod_event_scale_key(n));
        r.pick("Opponents", cars, d.cars >= 0 ? std::to_string(d.cars) : "", races("cars"));
        r.pick("Starting place", places, d.place > 0 ? std::to_string(d.place) : "", races("place"));
        r.pick("Laps", laps, d.laps > 1 ? std::to_string(d.laps) + "x" : "", races("laps_scale"));
        r.pick("Tire wear", scales, d.tire_wear ? gt3r::data::mod_event_scale_key(d.tire_wear) : "", races("tire_wear_scale"));
        r.pick("Fuel usage", scales, d.fuel_usage ? gt3r::data::mod_event_scale_key(d.fuel_usage) : "", races("fuel_usage_scale"));
        r.heading("Halls");
        bool dealers = false;
        std::map<std::string, int> count;
        for (const auto& e : c.events) ++count[e.hall];
        for (const auto& [id, name] : halls()) {
            if (!dealers && id.starts_with("dealer:")) {
                dealers = true;
                r.heading("One-make races");
                button(r, "Choose a dealer", "", "add one-make events", [this] {
                    auto choices = halls();
                    std::erase_if(choices, [](const auto& row) { return !row.first.starts_with("dealer:"); });
                    choose("One-make races", std::move(choices), [this](const auto& maker) { open(Page::Hall, hall_name(maker), maker); });
                });
            }
            if (id.starts_with("dealer:") && !count[id]) continue;
            button(r, name, count[id] ? std::to_string(count[id]) + (count[id] == 1 ? " event" : " events") : "Empty",
                   "Edit events in this hall", [this, id, name] { open(Page::Hall, name, id); });
            if (focused(r)) preview_ = {Page::Hall, id};
        }
        return;
    }
    if (p.page == Page::Sources) return source_list(r, p.id);
    if (p.page == Page::Hall) {
        const auto& hall = p.id;
        r.heading("Hall settings");
        button(r, "Add existing event", "", "Choose an event from the disc, a mod or this campaign", [this, hall] { open(Page::Sources, "Add existing event", hall); });
        button(r, "Create new event", "", "Open Event creator", [this, hall] {
            auto edit = EventEdit::fresh(draft_, hall, next_order(hall));
            pages_.back().focus_id = edit.id;
            app_.push(make_campaign_event_screen(app_, std::move(edit)));
            returning_ = true;
        });
        const auto gate = c.rules.halls.find(hall);
        condition(r, "Hall requirements", kProgress, "hall:" + hall, gate == c.rules.halls.end() ? Gate{} : gate->second);
        r.heading("Event order");
        int pos = 0;
        for (const auto& e : c.events) {
            if (e.hall != hall) continue;
            const auto title = e.title(*catalog_);
            const auto level = e.def.level.empty() ? "" : "  " + e.def.level;
            button(r, std::to_string(++pos) + ". " + title + level, e.optional ? "Optional" : e.def.championship ? "Championship" : e.rounds.size() == 1 ? "1 race" : std::to_string(e.rounds.size()) + " races",
                   "Edit event", [this, id = e.id, title] { open(Page::Event, title, id); });
            if (r.selected < 0 || p.focus_id == e.id) p.focus_last();
            if (focused(r)) preview_ = {Page::Event, e.id};
        }
        if (!pos) r.info("Empty hall", "Hidden in GT Mode");
        undo(r);
        return;
    }
    const auto* e = c.event(p.id);
    if (!e) {
        r.info("Event unavailable", p.id).bad = true;
        undo(r);
        return;
    }
    const auto id = e->id, file = e->file;
    if (p.page == Page::Overrides) return event_changes(r, *e);
    if (p.page == Page::Round) {
        const auto it = std::find_if(e->rounds.begin(), e->rounds.end(), [&](const auto& round) { return round.id == p.key; });
        if (it == e->rounds.end()) return;
        const auto index = size_t(it - e->rounds.begin());
        const auto section = "race:" + p.key;
        const auto* base = catalog_->event(e->original);
        const auto& round = e->def.races[index];
        r.heading(course_name(round.course));
        const auto sec = "race" + std::to_string(index + 1);
        const auto& original = document(file);
        const auto length = race_length(*e, base, index);
        const bool timed = length.minutes > 0;
        button(r, timed ? "Time limit" : "Laps", timed ? std::to_string(length.minutes) + " min" : std::to_string(length.laps),
               timed ? "Change the time limit in minutes" : "Change the lap count", [this, file, section, length, timed] {
            number(timed ? "Time limit in minutes" : "Laps", timed ? length.minutes : length.laps, 1,
                   timed ? gt3r::data::kModEventMaxTimeLimit : 99, [this, file, section, timed](int value) {
                auto doc = draft_->open(file);
                doc.set(section, timed ? "time_limit" : "laps", std::to_string(value));
                doc.remove(section, timed ? "laps" : "time_limit");
                write(file, doc);
            });
        });
        if (const auto* applied = e->defaults.find(sec); applied && !applied->entries.empty()) {
            std::vector<std::string> parts;
            for (const auto& [key, value] : applied->entries) {
                if (key == "cars") parts.push_back(value + (value == "1" ? " opponent" : " opponents"));
                else if (key == "place") parts.push_back(value == "1" ? "pole" : "start " + value);
                else if (key == "laps") parts.push_back(value + " laps");
                else if (key == "tire_wear_scale") parts.push_back("tire wear " + value);
                else if (key == "fuel_usage_scale") parts.push_back("fuel usage " + value);
            }
            r.info("All races", join(parts));
        }
        auto payouts = e->def.prizes;
        const auto* row = base ? base->round(it->original) : nullptr;
        if (row && !e->overrides("event", "prizes")) {
            const auto& prizes = row->prizes;
            for (size_t i = 0; i < std::min(payouts.size(), prizes.size()); ++i) payouts[i] = 100 * prizes[i];
        }
        if (const auto local = e->changes.get(sec, "prizes")) {
            const auto list = values(*local);
            for (size_t i = 0; i < payouts.size(); ++i) payouts[i] = i < list.size() ? u32(std::strtoul(list[i].c_str(), nullptr, 10)) : 0;
        }
        r.heading("Prize money");
        for (size_t place = 0; place < payouts.size(); ++place)
            button(r, std::to_string(place + 1) + (place == 0 ? "st" : place == 1 ? "nd" : place == 2 ? "rd" : "th") + " place",
                   credits(payouts[place]), "Set prize in multiples of 100 Cr.", [this, file, section, payouts, place] {
                number("Prize in credits", int(payouts[place]), 0, 6553500, [this, file, section, payouts, place](int amount) {
                    if (amount % 100) return say("Choose a multiple of 100 credits.", true);
                    std::vector<std::string> list;
                    for (size_t i = 0; i < payouts.size(); ++i) list.push_back(std::to_string(i == place ? u32(amount) : payouts[i]));
                    set(file, section, "prizes", join(list));
                });
            });
        if (const auto* changes = original.find(section); changes && !changes->entries.empty())
            button(r, "Reset this race", "", "Restore original race settings", [this, file, section, sec,
                   keep_course = base && it->id != it->original] {
                auto doc = draft_->open(file);
                const auto course = doc.get(section, "course");
                remove_section(doc, section);
                if (keep_course && course) doc.set(section, "course", *course);
                clear_pool_paints(doc, section);
                clear_pool_paints(doc, sec);
                write(file, doc);
            });
        return;
    }
    p.title = e->title(*catalog_);
    r.heading("Event settings");
    if (app_.ui().safe().w < 600) r.info("Source", source_name(e->source));
    button(r, "Edit this event", "Cars, rules and races", "Open Event creator for this event only", [this, id] { edit_event(id, EventAction::Edit); });
    if (e->source.starts_with("local:"))
        button(r, "Edit shared event", "All uses in this campaign", "Edit the original custom event", [this, id] { edit_event(id, EventAction::Shared); });
    button(r, "Review and reset changes", "", "Restore individual event settings", [this, id] { open(Page::Overrides, "Event changes", id); });
    const auto first_prize_row = int(r.rows.size());
    auto& prizes = button(r, "Prizes", prize_name(*e), "Edit prize money and prize cars", [this, id] { edit_event(id, EventAction::Prizes); });
    prizes.other_hint = "Add bonus car";
    prizes.other = [this, id] { next_ = [this, id] { add_reward(id); }; };
    condition(r, "Extra prize requirements", file, "prize", e->prize_gate);
    r.choice("Prize car frequency", {"Original", "Once", "Every win"}, !e->repeat_set ? 0 : e->repeat ? 2 : 1, [this, file](size_t i) {
        set(file, "event", "repeat", i ? std::optional<std::string>(i == 2 ? "yes" : "no") : std::nullopt);
    });
    if (r.selected >= first_prize_row && r.selected < int(r.rows.size())) preview_ = {Page::Event, id, "prizes"};
    for (const auto& reward : c.rules.rewards)
        if (c.bonus_event(reward) == e) reward_row(r, reward, "Bonus car");
    r.heading("Location and requirements");
    button(r, "Hall", hall_name(e->hall), "move without losing results", [this, file] {
        choose("Move to hall", halls(), [this, file](const auto& hall) {
            auto doc = draft_->open(file);
            doc.set("event", "hall", hall);
            doc.set("event", "order", std::to_string(next_order(hall)));
            if (write(file, doc)) back();
        });
    });
    event_position(r, *e);
    r.choice("Completion", {"Required", "Optional"}, size_t(e->optional), [this, file](size_t i) { set(file, "event", "optional", i ? "yes" : "no"); });
    condition(r, "Entry requirements", file, "event", e->gate);
    r.heading("Race length and prize money");
    for (size_t i = 0; i < e->rounds.size(); ++i) {
        const auto& course = e->def.races[i].course;
        const auto title = "Race " + std::to_string(i + 1);
        button(r, title, course_name(course), "Edit race length and prize money", [this, title, id, key = e->rounds[i].id] {
            open(Page::Round, title, id, key);
        });
        if (focused(r)) preview_ = {Page::Round, id, e->rounds[i].id};
    }
    r.heading("Manage event");
    button(r, "Duplicate event", "Separate results", "Add a copy to this hall", [this, id, file, hall = e->hall] {
        const auto copy = unique_id(*draft_, "events", id + "_copy");
        auto doc = draft_->open(file);
        doc.set("event", "id", copy);
        doc.set("event", "order", std::to_string(next_order(hall)));
        if (write("events/" + copy + ".ini", doc)) {
            pages_.back().id = copy;
            say("Editing the duplicate. Results and awards are separate.");
        }
    });
    button(r, "Remove from campaign", "", "keep the source and saved results", [this, file, title = p.title] {
        question_.ask("Remove event?", {title, "The source stays available."}, "Remove", "Cancel", [this, file] {
            if (apply({{file, std::nullopt}})) back();
        });
    });
    undo(r);
}

} // namespace gt4r::campaign
