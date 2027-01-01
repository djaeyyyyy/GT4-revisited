#include "gt4r/campaign/edit_event.h"

#include "gt4r/formats/db/mod_events.h"
#include "gt4r/formats/db/race_events.h"
#include "gt4r/save/host_files.h"

#include <algorithm>
#include <chrono>

namespace gt4r::campaign {
namespace {

using Ini = gt3r::IniDocument;

u32 word(ByteSpan b, size_t i) {
    if (b.size() < i + 4) return 0xFFFFFFFFu;
    return b[i] | u32(b[i + 1]) << 8 | u32(b[i + 2]) << 16 | u32(b[i + 3]) << 24;
}

void display_entry(const Event& e, db::SpecDb& db, db::EventDefinition& d, const db::RaceEvent& row) {
    const auto inherit = [&](const char* name) { return !e.overrides("entry", name); };
    if (inherit("license")) d.license = row.need_license;
    if (inherit("drivetrain")) d.drivetrain = row.need_drivetrain == 1 ? 2 : row.need_drivetrain == 2 ? 1 : row.need_drivetrain;
    if (inherit("aspiration")) d.aspiration = row.need_aspiration;
    if (inherit("cars")) d.car_class = row.need_car_type == 1 ? 3 : row.need_car_type == 2 ? 1 : 0;
    if (inherit("tires")) d.limits.tires = row.need_tire;
    if (inherit("years")) d.limits.year_from = row.year_from, d.limits.year_to = row.year_to;
    if (inherit("min_power")) d.limits.min_power = row.need_ps;
    if (inherit("max_weight")) d.limits.max_weight = row.limit_weight * 10;
    if (inherit("max_length")) d.limits.max_length = row.limit_length * 100;
    if (inherit("country")) d.limits.country = row.need_country;
    if (inherit("allowed")) {
        const auto* allow = db.table("ALLOW_ENTRY");
        const auto* cars = db.labels("GENERIC_CAR");
        const u32 id = word(row.bytes, 8);
        if (allow && cars && id != 0xFFFFFFFFu) {
            const auto list = allow->row(id);
            for (size_t i = 0; i + 8 <= list.size(); i += 8)
                if (const auto* name = cars->label(word(list, i))) d.allowed.push_back(*name);
        }
    }
    if (!e.overrides("event", "prizes"))
        for (size_t i = 0; i < row.prize.size(); ++i) d.prizes[i] = row.prize[i] * 100u;
    if (!e.overrides("event", "bonus")) d.bonus = u32(std::max<int>(0, row.prize_x2c)) * 100;
}

void display_disc(const Event& entry, const Resolved& campaign, db::SpecDb& db, db::EventDefinition& d) {
    if (!entry.from_disc()) return;
    d.title = entry.title(*campaign.catalog);
    d.prize_cars = campaign.prize_cars(entry);
    const db::RaceEvents rows(db, {});
    d.limits.time_limits.resize(d.races.size());
    const auto* source = campaign.catalog->event(entry.original);
    for (size_t i = 0; i < entry.rounds.size(); ++i) {
        const auto sec = "race" + std::to_string(i + 1);
        const auto row = rows.event(entry.rounds[i].original);
        if (!row) continue;
        if (!i) display_entry(entry, db, d, *row);
        auto& r = d.races[i];
        if (!entry.overrides(sec, "laps") && !entry.overrides(sec, "time_limit")) {
            r.laps = std::max(1, row->laps);
            d.limits.time_limits[i] = row->time_limit;
        }
        if (!entry.overrides(sec, "cars")) r.cars = std::max(0, row->grid - 1);
        if (!entry.overrides(sec, "tire_wear") && row->bytes.size() > 0x4F) r.wear = row->bytes[0x4F] != 0;
        if (entry.overrides("field", "opponents") || entry.overrides(sec, "opponents") || (i && d.championship)) continue;
        auto& pool = d.championship ? d.field : r.opponents;
        const auto shared = d.championship && !source->championship ? rows.event(source->rounds.front().code) : std::nullopt;
        for (const auto& car : rows.pool(shared ? *shared : *row))
            if (!car.enemy.empty()) pool.push_back({car.enemy, u32(car.paint)});
    }
}

std::string mapped_section(const EventEdit& edit, const std::string& key) {
    if (!key.starts_with("race")) return key;
    const int i = std::atoi(key.c_str() + 4);
    return i > 0 && size_t(i) <= edit.rounds.size() ? "race:" + edit.rounds[size_t(i) - 1] : key;
}

} // namespace

std::string unique_id(const Draft& draft, const std::string& folder, const std::string& suggested) {
    const auto base = valid_id(suggested) ? suggested.substr(0, 80) : db::mod_event_id(suggested).substr(0, 80);
    auto id = base;
    // A placement may have been renamed on disk without changing its ID.
    std::set<std::string> used;
    for (const auto& file : host::entries(draft.manifest.root + "/" + folder))
        if (!file.dir && file.name.ends_with(".ini"))
            if (const auto name = draft.open(folder + "/" + file.name).get(folder == "events" ? "event" : "dealer", "id")) used.insert(*name);
    for (int i = 2; used.count(id) || host::exists(draft.manifest.root + "/" + folder + "/" + id + ".ini") ||
         (folder == "events" && host::exists(draft.manifest.root + "/definitions/" + id + ".ini")); ++i) id = base + "_" + std::to_string(i);
    return id;
}

EventEdit EventEdit::fresh(const std::shared_ptr<Draft>& draft, std::string hall, int order) {
    EventEdit edit;
    edit.draft = draft, edit.hall = std::move(hall), edit.order = order, edit.create = true;
    edit.id = unique_id(*draft, "events", "event");
    edit.placement = "events/" + edit.id + ".ini";
    edit.definition = "definitions/" + edit.id + ".ini";
    return edit;
}

EventEdit EventEdit::existing(const std::shared_ptr<Draft>& draft, const Event& entry, const Resolved& campaign,
                              db::SpecDb& db, bool edit_definition) {
    EventEdit edit;
    edit.draft = draft, edit.hall = entry.hall, edit.id = entry.id, edit.placement = entry.file;
    for (const auto& r : entry.rounds) edit.rounds.push_back(r.id);
    if (edit_definition && entry.source.starts_with("local:")) {
        edit.id = entry.source.substr(6);
        edit.definition = "definitions/" + edit.id + ".ini";
        std::string error;
        auto def = db::parse_event(draft->open(edit.definition).serialize(), edit.id, &error);
        if (!def) throw FormatError(error);
        edit.opened = std::move(*def);
    } else {
        edit.original = entry.original;
        edit.opened = entry.def;
        display_disc(entry, campaign, db, edit.opened);
        edit.disc_source = entry.source.starts_with("disc:");
        if (edit.disc_source) {
            edit.initial_rounds = edit.rounds;
            const auto* source = campaign.catalog->event(entry.original);
            const db::RaceEvents rows(db, {});
            edit.new_race.laps = 0; // always save a new race's distance
            if (const auto row = rows.event(source->rounds.front().code)) {
                edit.new_race.cars = std::max(0, row->grid - 1);
                edit.new_race.wear = row->bytes.size() > 0x4F && row->bytes[0x4F] != 0;
                if (edit.opened.field.empty())
                    for (const auto& car : rows.pool(*row))
                        if (!car.enemy.empty()) edit.new_race.opponents.push_back({car.enemy, u32(car.paint)});
            }
        }
    }
    return edit;
}

void EventEdit::add_round(db::EventDefinition& event, gt3r::data::ModEventRace race) {
    if (disc_source) {
        race.cars = new_race.cars;
        race.wear = new_race.wear;
        if (event.field.empty()) race.opponents = new_race.opponents;
        else race.opponents.clear();
    }
    if (create && rounds.empty() && !event.races.empty()) rounds.push_back("round1");
    const auto stamp = std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    rounds.push_back("round_" + stamp + "_" + std::to_string(rounds.size() + 1));
    event.races.push_back(std::move(race));
}

void EventEdit::remove_round(db::EventDefinition& event, size_t index) {
    event.races.erase(event.races.begin() + index);
    auto& times = event.limits.time_limits;
    if (index < times.size()) times.erase(times.begin() + index);
    rounds.erase(rounds.begin() + index);
}

void EventEdit::move_round(db::EventDefinition& event, size_t index, size_t to) {
    std::swap(event.races[index], event.races[to]);
    auto& times = event.limits.time_limits;
    times.resize(event.races.size());
    std::swap(times[index], times[to]);
    std::swap(rounds[index], rounds[to]);
}

void EventEdit::set_championship(db::EventDefinition& event, bool championship) {
    if (disc_source && championship && event.field.empty()) {
        // Show the inherited field without writing the disc's lineup to the ZIP.
        event.field = new_race.opponents;
    } else if (disc_source && !championship && opened.field.empty() &&
               std::equal(event.field.begin(), event.field.end(), new_race.opponents.begin(), new_race.opponents.end(),
                          [](const auto& a, const auto& b) { return a.label == b.label && a.color == b.color; })) {
        event.field.clear();
    }
    event.championship = championship;
}

Ini changed_fields(Ini placement, const EventEdit& edit, const db::EventDefinition& event) {
    // Compare each race to itself, even after several moves, insertions or deletions.
    auto baseline = edit.opened;
    if (edit.disc_source && edit.initial_rounds != edit.rounds) {
        baseline.races.clear();
        baseline.limits.time_limits.clear();
        for (const auto& key : edit.rounds) {
            const auto it = std::find(edit.initial_rounds.begin(), edit.initial_rounds.end(), key);
            const auto i = size_t(it - edit.initial_rounds.begin());
            baseline.races.push_back(it == edit.initial_rounds.end() ? edit.new_race : edit.opened.races[i]);
            baseline.limits.time_limits.push_back(edit.opened.limits.time_limit(i));
        }
    }
    if (edit.disc_source && event.championship && !baseline.championship && baseline.field.empty())
        baseline.field = edit.new_race.opponents;
    const auto before = Ini::parse(db::format_event(baseline));
    const auto after = Ini::parse(db::format_event(event));
    std::set<std::pair<std::string, std::string>> keys;
    for (const auto* doc : {&before, &after})
        for (const auto& s : doc->sections())
            for (const auto& [k, v] : s.entries) keys.emplace(s.name, k);
    std::set<std::string> pools;
    for (const auto& [sec, k] : keys) {
        if (k == "laps" && after.get(sec, "time_limit")) continue;
        if (sec == "event" && (k == "league" || k == "base" || (k == "championship" && !edit.disc_source))) continue;
        const auto value = after.get(sec, k);
        if (value == before.get(sec, k)) continue;
        auto target = mapped_section(edit, sec);
        if (sec == "event" && k == "prize_cars") placement.remove("event", "prize_car"), placement.remove("event", "prize_paint");
        if (sec == "liveries" || k == "opponents") {
            pools.insert(sec == "liveries" ? k.substr(0, k.find('.')) : sec);
            continue;
        }
        if (sec.starts_with("tune:") && !after.find(sec)) {
            std::erase_if(placement.sections(), [&](const auto& s) { return s.name == sec; });
            continue;
        }
        if (!value && sec == "event" && (k == "bonus" || k == "points")) placement.remove(sec, k);
        else if (!value && (k == "start" || k == "tire_wear" || k == "catch_up" || k == "tires")) placement.remove(target, k);
        else if (!value && k == "time_limit") {
            placement.remove(target, k);
            placement.set(target, "laps", after.get(sec, "laps").value_or("1"));
        } else if (k == "time_limit" && value) {
            placement.remove(target, "laps");
            placement.set(target, k, *value);
        } else placement.set(target, k, value.value_or(k == "prize_cars" ? "none" : ""));
    }
    // A lineup and its paint references are one value. This also covers a
    // livery change that leaves the numeric fallback paint untouched.
    for (const auto& pool : pools) {
        const auto target = mapped_section(edit, pool);
        clear_pool_paints(placement, pool);
        clear_pool_paints(placement, target);
        if (event.championship && pool.starts_with("race")) placement.remove(target, "opponents");
        else placement.set(target, "opponents", after.get(pool, "opponents").value_or(""));
        if (const auto* refs = after.find("liveries"))
            for (const auto& [k, v] : refs->entries)
                if (k.starts_with(pool + ".")) placement.set("liveries", target + k.substr(pool.size()), v);
    }
    return placement;
}

bool EventEdit::save(db::EventDefinition event, const std::optional<Bytes>& banner, const std::optional<Bytes>& ticket, std::string& error) const {
    Draft::Edit edit;
    const auto picture = [&](const std::optional<Bytes>& bytes, std::string& name, const std::string& suffix) {
        if (!bytes) return;
        if (bytes->empty()) {
            name.clear();
            return;
        }
        name = "pictures/" + std::string(reference() ? "entry_" : "event_") + id + suffix + ".png";
        edit[name] = std::string(bytes->begin(), bytes->end());
    };
    picture(banner, event.picture, "");
    picture(ticket, event.icon, "_icon");
    if (reference()) {
        if (disc_source && event.prize_cars.size() > event.prize_room()) {
            error = "A set of single races can award one prize car. Keep one car in Prizes or use a championship.";
            return false;
        }
        if (event.races.empty() || event.races.size() != rounds.size() || event.races.size() > 99) {
            error = "Expected 1 to 99 races with matching IDs.";
            return false;
        }
        auto doc = changed_fields(draft->open(placement), *this, event);
        if (disc_source && rounds != initial_rounds) {
            doc.set("event", "rounds", join(rounds));
            for (const auto& key : initial_rounds) {
                if (std::find(rounds.begin(), rounds.end(), key) != rounds.end()) continue;
                std::erase_if(doc.sections(), [&](const auto& s) { return s.name == "race:" + key; });
                clear_pool_paints(doc, "race:" + key);
            }
        }
        edit[placement] = doc.serialize();
    } else {
        auto def = Ini::parse(db::format_event(event));
        // The shared event editor handles event-wide payouts. Retain any
        // per-round payouts in hand-written definitions by stable round ID.
        std::map<std::string, std::string> payouts;
        if (!create) {
            const auto source = draft->open(definition);
            for (size_t i = 0; i < opened.races.size(); ++i) {
                const auto n = std::to_string(i + 1);
                if (auto value = source.get("race" + n, "prizes"))
                    payouts[source.get("race" + n, "id").value_or("round" + n)] = *value;
            }
        }
        // New rounds never take over a removed round's saved records.
        const auto stamp = std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
        for (size_t i = 0; i < event.races.size(); ++i) {
            const auto n = std::to_string(i + 1);
            auto key = i < rounds.size() ? rounds[i] : (create ? "round" + n : "round_" + stamp + "_" + n);
            def.set("race" + n, "id", key);
            if (const auto it = payouts.find(key); it != payouts.end()) def.set("race" + n, "prizes", it->second);
        }
        if (create) edit[placement] = event_reference(id, "local:" + id, hall, order);
        edit[definition] = def.serialize();
    }
    return draft->apply(edit, error);
}

} // namespace gt4r::campaign
