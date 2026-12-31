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
        for (const auto& car : rows.pool(*row))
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
    }
    return edit;
}

Ini changed_fields(Ini placement, const EventEdit& edit, const db::EventDefinition& event) {
    const auto before = Ini::parse(db::format_event(edit.opened));
    const auto after = Ini::parse(db::format_event(event));
    std::set<std::pair<std::string, std::string>> keys;
    for (const auto* doc : {&before, &after})
        for (const auto& s : doc->sections())
            for (const auto& [k, v] : s.entries) keys.emplace(s.name, k);
    std::set<std::string> pools;
    for (const auto& [sec, k] : keys) {
        if (sec == "event" && (k == "league" || k == "championship" || k == "base")) continue;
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
        if (!value && (k == "start" || k == "tire_wear" || k == "catch_up" || k == "tires")) placement.remove(target, k);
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
        placement.set(target, "opponents", after.get(pool, "opponents").value_or(""));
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
        if (event.races.size() != rounds.size()) {
            error = "A reference keeps its source rounds.";
            return false;
        }
        edit[placement] = changed_fields(draft->open(placement), *this, event).serialize();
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
