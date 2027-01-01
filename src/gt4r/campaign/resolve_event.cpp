#include "gt4r/campaign/resolve_internal.h"
#include "gt4r/campaign/authoring.h"

#include "game/data/mod_events.h"
#include "gt4r/formats/db/mod_events.h"
#include "gt4r/formats/db/race_events.h"
#include "gt4r/save/host_files.h"
#include "vfs/vfs.h"
#include "formats/png_reader.h"

#include <algorithm>
#include <cstdio>

namespace gt4r::campaign::detail {
namespace {

std::string race_section(size_t n) { return "race" + std::to_string(n + 1); }

std::string suffix(int count, int round) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "_%02d%02d", count, round);
    return buffer;
}

// The menus expect a series name followed by a four-digit count and
// round. Save records have their own keys, independent of these names.
void assign_codes(Event& e, const DiscEvent* original, const Catalog& catalog) {
    const bool linked = original && e.gate.empty() && e.prize_gate.empty() && !e.repeat_set && !e.optional &&
                        std::any_of(catalog.events.begin(), catalog.events.end(), [&](const auto& item) {
                            return item.code == e.original && item.placement == e.id && item.hall == e.hall;
                        });
    const bool direct = original && linked && e.changes.sections().empty() && e.defaults.sections().empty();
    if (direct) {
        e.item = original->code, e.series = e.item.substr(0, e.item.size() - 5);
        for (auto& r : e.rounds) r.code = r.original;
        return;
    }
    const std::string league = original ? original->hall : e.def.league;
    e.series = db::series_stem(league, "c", hash_text(e.id).substr(0, 14), e.def.level);
    const int count = e.def.championship ? int(e.rounds.size()) : 0;
    for (size_t i = 0; i < e.rounds.size(); ++i) e.rounds[i].code = e.series + suffix(count, int(i + 1));
    e.item = e.series + suffix(count, !e.def.championship && e.rounds.size() == 1 ? 1 : 0);
    if (original && !e.def.championship && !original->championship && !e.overrides("event", "rounds"))
        e.item = e.series + original->code.substr(original->code.size() - 5);
}

bool yes(const std::optional<std::string>& v) {
    const auto s = gt3r::to_lower(v.value_or(""));
    return s == "yes" || s == "true" || s == "1";
}

bool event_meta(const std::string& key) {
    return key == "id" || key == "source" || key == "hall" || key == "order" || key == "optional" || key == "repeat" ||
           key.starts_with("requires_") || key == "require";
}

} // namespace

// Placement changes come first, then the campaign's race settings, then the source's own values.
void Resolver::apply_race_defaults(Event& e, const DiscEvent* original, Ini& definition) {
    // An event from another campaign starts again from its source's values.
    for (const auto& s : e.replaced.sections())
        for (const auto& [key, value] : s.entries) {
            if (e.overrides(s.name, key)) continue;
            if (value.empty()) definition.remove(s.name, key);
            else definition.set(s.name, key, value);
        }
    e.defaults = {}, e.replaced = {};
    const RaceDefaults& d = out.rules.races;
    if (!d.any()) return;
    const int room = db::mod_race_opponent_room(yes(definition.get("event", "championship")));
    for (size_t i = 0; i < e.rounds.size(); ++i) {
        const auto sec = race_section(i);
        const auto put = [&](const char* key, const std::string& value) {
            e.replaced.set(sec, key, definition.get(sec, key).value_or(""));
            definition.set(sec, key, value);
            e.defaults.set(sec, key, value);
        };
        const DiscRound* disc = original ? original->round(e.rounds[i].original) : nullptr;
        int own = -1; // the round's opponents (-1 uses the default of five)
        if (const auto v = definition.get(sec, "cars")) own = std::atoi(v->c_str());
        else if (disc) own = std::max(0, disc->grid - 1);
        const bool alone = own == 0; // (a race alone stays alone)
        if (!alone && d.cars >= 0 && !e.overrides(sec, "cars")) put("cars", std::to_string(std::min(d.cars, room)));
        if (!alone && d.place > 0 && !e.overrides(sec, "place")) put("place", std::to_string(std::min(d.place, room + 1)));
        if (d.laps > 1 && e.hall != "endurance" && !e.overrides(sec, "laps") && !e.overrides(sec, "time_limit")) {
            int laps = 0;
            if (disc) laps = disc->minutes ? 0 : disc->laps;
            else if (std::atoi(definition.get(sec, "time_limit").value_or("0").c_str()) == 0)
                laps = std::atoi(definition.get(sec, "laps").value_or("3").c_str());
            if (laps > 0) put("laps", std::to_string(std::min(99, laps * d.laps)));
        }
        if (d.tire_wear && !e.overrides(sec, "tire_wear_scale") && !e.overrides(sec, "tire_wear")) {
            put("tire_wear_scale", gt3r::data::mod_event_scale_key(d.tire_wear));
            if (const auto wear = definition.get(sec, "tire_wear")) { // (the scale turns wear on)
                e.replaced.set(sec, "tire_wear", *wear);
                definition.remove(sec, "tire_wear");
            }
        }
        if (d.fuel_usage && !e.overrides(sec, "fuel_usage_scale")) put("fuel_usage_scale", gt3r::data::mod_event_scale_key(d.fuel_usage));
    }
}

void Resolver::event(const Ini& ini) {
    const auto id = get(ini, "event", "id"), source = get(ini, "event", "source");
    if (!valid_id(id) || out.event(id)) return issue("id", "Invalid or duplicate event ID " + id);
    const auto [type, target] = parts(source);
    Event e;
    e.assets = out.manifest.root;
    Ini definition;
    const DiscEvent* original = nullptr;
    bool inherited = false;
    if (type == "campaign") {
        const auto [parent_id, entry] = parts(target, '/');
        const auto* p = parent(parent_id);
        if (!p) return;
        const auto* base = p->event(entry);
        if (!base) return issue("source", "Missing event " + source);
        e = *base, inherited = true;
        if (e.from_disc()) original = out.catalog->event(e.original);
        else definition = Ini::parse(db::format_event(e.def));
    } else if (type == "disc") {
        original = out.catalog->event(target);
        if (!original) return issue("source", "Missing disc event " + target);
        e.original = target, e.hall = original->hall;
        if (const auto order = ini.get("event", "rounds")) {
            // A new ID gets the first disc race's rules and lineup, never its result.
            if (original->rounds.empty()) return issue("source", "No disc races to copy");
            for (const auto& key : values(*order)) {
                const auto* row = original->round(key);
                if (!row && !ini.get("race:" + key, "course")) return issue("rounds", "Missing course for new race " + key);
                e.rounds.push_back({key, row ? row->code : original->rounds.front().code, {}});
            }
        } else {
            for (const auto& r : original->rounds) e.rounds.push_back({r.code, r.code, {}});
        }
    } else if (type == "mod" || type == "local") {
        auto [pack_id, key] = parts(target, '/');
        if (type == "local") key = target;
        else {
            provider(pack_id, "source");
            const auto* pack = mod(pack_id);
            if (!pack) return;
            e.assets = pack->root;
        }
        if (!valid_id(key)) return issue("source", "Invalid definition ID " + key);
        const auto base = read((type == "local" ? "definitions/" : "events/") + key + ".ini", e.assets);
        if (!base) return;
        definition = *base;
        e.hall = get(definition, "event", "league", "beginner");
        if (e.hall == db::mod_event_league(db::ModEventHall::Beginner)) e.hall = "beginner";
        for (size_t i = 0; i < 99 && definition.find(race_section(i)); ++i) {
            const auto key = get(definition, race_section(i), "id", "round" + std::to_string(i + 1));
            e.rounds.push_back({key, {}, {}});
        }
    } else return issue("source", "Expected disc:, local:, mod: or campaign:, got " + source);

    if (type != "disc" && (ini.get("event", "rounds") || ini.get("event", "championship")))
        return issue("source", "Change the format and rounds on the source event");
    if (e.rounds.empty() || e.rounds.size() > 99) return issue("source", "Expected 1 to 99 rounds");
    e.id = id, e.source = source, e.file = path;
    e.hall = get(ini, "event", "hall", e.hall);
    if (list_name(e.hall).empty() || (e.hall.starts_with("dealer:") && !valid_id(e.hall.substr(7))))
        return issue("hall", "Unknown hall " + e.hall);
    if (e.hall.starts_with("dealer:")) maker(e.hall.substr(7), "hall");
    if (auto order = ini.get("event", "order")) e.order = number(*order, "order", 0, 1000000);
    if (auto optional = ini.get("event", "optional")) e.optional = flag(*optional, "optional");
    if (auto repeat = ini.get("event", "repeat")) e.repeat = flag(*repeat, "repeat"), e.repeat_set = true;
    // A preset-generated World Championship gate belongs to the parent's
    // list of tickets. Recompute it for this career unless explicitly set.
    if (!e.gate_set) e.gate = {};
    if (const auto* s = ini.find("event"))
        for (const auto& [k, v] : s->entries)
            if (k == "require" || k.starts_with("requires_")) e.gate_set = true;
    e.gate = gate(ini, "event", e.gate), e.prize_gate = gate(ini, "prize", e.prize_gate);

    if (original) {
        definition.set("event", "championship", original->championship ? "yes" : "no");
        definition.set("event", "base", e.rounds.front().original);
        if (!original->level.empty()) definition.set("event", "level", original->level);
        for (size_t i = 0; i < e.rounds.size(); ++i) {
            const auto* row = original->round(e.rounds[i].original);
            if (!row) return issue("source", "Missing disc round " + e.rounds[i].original);
            definition.set(race_section(i), "course", row->course);
        }
    }
    Ini overlay;
    for (const auto& s : ini.sections()) {
        std::string section = s.name;
        if (section.empty() || section == "prize") continue;
        if (section.starts_with("race:")) {
            const auto key = section.substr(5);
            const auto it = std::find_if(e.rounds.begin(), e.rounds.end(), [&](const auto& r) { return r.id == key; });
            if (it == e.rounds.end()) {
                issue(section, "Missing round " + key);
                continue;
            }
            section = race_section(size_t(it - e.rounds.begin()));
        } else if (section != "event" && section != "entry" && section != "field" && section != "liveries" && !section.starts_with("tune:")) {
            issue(section, "Unknown section. Use [race:round_id] to change a round.");
            continue;
        }
        for (const auto& [k, v] : s.entries) {
            if (section == "event" && event_meta(k)) continue;
            if (section == "liveries" && k.starts_with("race:")) {
                const size_t dot = k.rfind('.');
                const auto key = k.substr(5, dot - 5);
                const auto it = std::find_if(e.rounds.begin(), e.rounds.end(), [&](const auto& r) { return r.id == key; });
                if (dot == k.npos || it == e.rounds.end()) issue(k, "Expected race:round_id.opponent_number");
                else overlay.set(section, race_section(size_t(it - e.rounds.begin())) + k.substr(dot), v);
                continue;
            }
            if (section == "event" && (k == "base" || k == "league")) {
                issue(k, "Change the source definition or the placement's hall instead");
                continue;
            }
            overlay.set(section, k, v);
        }
    }
    for (const auto& s : overlay.sections()) {
        if (overlay.get(s.name, "opponents")) {
            clear_pool_paints(e.changes, s.name);
            clear_pool_paints(definition, s.name);
        }
        if (s.name.starts_with("race")) {
            if (overlay.get(s.name, "laps")) {
                e.changes.remove(s.name, "time_limit");
                definition.remove(s.name, "time_limit");
            }
            if (overlay.get(s.name, "time_limit")) e.changes.remove(s.name, "laps");
        }
    }
    // A singular and a list prize are two spellings of one field. A
    // nearer spelling also supersedes a parent's override in the other.
    if (overlay.get("event", "prize_cars")) {
        e.changes.remove("event", "prize_car");
        e.changes.remove("event", "prize_paint");
    }
    if (overlay.get("event", "prize_car")) e.changes.remove("event", "prize_cars");
    merge(e.changes, overlay);
    merge(definition, e.changes);
    if (e.overrides("event", "prize_car")) definition.remove("event", "prize_cars");
    if (e.overrides("event", "prize_cars")) definition.remove("event", "prize_car");
    if (get(definition, "event", "prize_car") == "none") definition.set("event", "prize_car", "");
    if (get(definition, "event", "prize_cars") == "none") definition.set("event", "prize_cars", "");
    definition.set("event", "league", e.hall);
    apply_race_defaults(e, original, definition);
    std::string error;
    std::vector<std::string> warnings;
    auto def = db::parse_event(definition.serialize(), id, &error, &warnings);
    if (!def) return issue("source", error);
    if (!def->game.empty() && def->game != "gt4") return issue("game", "This event is for " + def->game);
    for (const auto& warning : warnings) issue("source", warning);
    if (def->races.size() != e.rounds.size()) return issue("source", "A round could not be read");
    if (!def->base.empty() && (!label("RACE", def->base) || db.mod_events().series_of(def->base)))
        issue("base", "Missing disc race " + def->base);
    if (!def->championship && !def->points.empty()) issue("points", "Points only apply to a championship");
    if (def->license > 5) issue("license", "This disc has no R license");
    if (def->level.size() && e.hall != "rally" && !original) issue("level", "Difficulty labels only appear on rally tickets", true);
    if (def->prize_cars.size() > def->prize_room()) issue("prize_cars", "Too many prize cars for this event");
    for (const auto& p : def->prize_cars)
        if (car(p.car, "prize_cars")) paint(p.car, p.paint, "prize_cars");
    if (!def->allowed.empty()) {
        const auto* allowed = db.table("ALLOW_ENTRY");
        if (!allowed || def->allowed.size() > allowed->row_size() / 8) issue("allowed", "Too many allowed cars for this disc");
        for (const auto& l : def->allowed) car(l, "allowed");
    }
    for (const auto& t : def->tunes)
        if (car(t.car, "tune:" + t.name))
            for (const auto& item : t.parts)
                if (!db::mod_tune_item_fits(db, t.car, item)) issue("tune:" + t.name, t.car + " cannot use " + item);
    auto pool = [&](const std::string& where, const auto& entries) {
        if (entries.size() > 32) issue(where, "At most 32 opponents in a pool");
        for (const auto& opponent : entries) {
            std::string model = opponent.label;
            if (model.starts_with("tune:")) {
                const auto it = std::find_if(def->tunes.begin(), def->tunes.end(), [&](const auto& t) { return t.name == model.substr(5); });
                if (it == def->tunes.end()) {
                    issue(where, "Unknown " + model);
                    continue;
                }
                model = it->car;
            } else if (const auto* labels = db.labels("ENEMY_CARS"); labels && labels->id(model)) {
                if (db.mod_events().adds_opponent(model)) {
                    issue(where, "Use a car, tune or disc opponent instead of the generated opponent " + model);
                    continue;
                }
                const auto o = db::RaceEvents(db, {}).opponent(*labels->id(model));
                if (o) model = o->car;
            }
            car(model, where);
            if (const auto* ref = def->paint(opponent.color)) {
                paint(model, ref->finish, where);
                if (model != ref->car) issue(where, "Livery " + ref->id + " is for another car");
                else if (ref->pick() < 0) {
                    const auto& required = out.manifest.liveries;
                    issue(where, "Missing " + ref->id + " for " + model + ". Using factory color " + std::to_string(ref->finish + 1),
                          std::find(required.begin(), required.end(), ref->id) == required.end());
                }
            } else if (opponent.color != 0xFFFFFFFFu && !db::installed_event_paint(model, int(opponent.color)))
                paint(model, int(opponent.color), where);
        }
    };
    pool("field", def->field);
    std::set<std::string> ids;
    for (size_t i = 0; i < e.rounds.size(); ++i) {
        auto& r = def->races[i];
        auto section = race_section(i);
        const auto& key = e.rounds[i].id;
        if (!valid_id(key) || !ids.insert(key).second) issue(section, "Invalid or duplicate round ID " + key);
        if (!label("COURSE", r.course)) issue(key, "Missing course " + r.course);
        for (const auto& mod : db.mod_courses())
            if (mod.id && mod.label == r.course) provider(mod.mod, key + " course");
        if (auto v = definition.get(section, "prizes")) e.changes.set(section, "prizes", *v);
        if (auto v = definition.get(section, "laps")) number(*v, key + " laps", 1, 99);
        if (auto v = definition.get(section, "cars")) number(*v, key + " cars", 0, db::mod_race_opponent_room(def->championship));
        if (r.catch_up == 1) issue(key + " catch_up", "GT Mode does not support catch-up", true);
        if (r.skill == 3) issue(key + " skill", "The hardest drivers on this disc are Arcade Hard", true);
        if (def->championship && !r.opponents.empty()) issue(key, "Set championship opponents in [field]");
        if (r.section) issue(key, "Section races are unavailable in GT Mode");
        if (auto v = definition.get(section, "place"); v && gt3r::to_lower(*v) != "last")
            number(*v, key + " place", 1, db::mod_race_opponent_room(def->championship) + 1);
        if (auto v = definition.get(section, "time_limit"); v && *v != "0" && e.overrides(section, "laps") && e.overrides(section, "time_limit"))
            issue(key, "Choose laps or a time limit");
        pool(key, r.opponents);
    }
    auto payout = [&](const std::string& text, const std::string& field, int max, bool from_pack) {
        if (number(text, field, 0, max) % 100)
            issue(field, "Use whole hundreds of credits. The disc rounds this amount down.", from_pack);
    };
    if (auto v = definition.get("event", "bonus")) payout(*v, "bonus", 3276700, type == "mod" && !ini.get("event", "bonus"));
    for (const auto& s : definition.sections())
        if (auto v = definition.get(s.name, "prizes")) {
            const auto payouts = values(*v);
            if (payouts.size() > 6) issue(s.name, "At most 6 payouts");
            for (const auto& n : payouts) payout(n, s.name + " prizes", 6553500, type == "mod" && !ini.get(s.name, "prizes"));
        }
    for (auto* key : {"picture", "icon"}) {
        const auto rel = get(definition, "event", key);
        if (rel.empty()) continue;
        if (inherited && !ini.get("event", key)) {
            if (std::string_view(key) == "picture") def->picture = e.def.picture;
            else def->icon = e.def.icon;
            continue;
        }
        const auto& root = ini.get("event", key) ? out.manifest.root : e.assets;
        const auto file = root + "/" + rel;
        const auto png = in_package(root, rel) && gt3r::to_lower(rel).ends_with(".png") ? host::read(file) : std::nullopt;
        // Use the same decoder and dimensions as the GT Mode picture loader.
        // A truncated PNG with a valid header must fail before export or play.
        if (!png) {
            issue(key, "Missing or unsafe PNG " + rel);
            continue;
        }
        try {
            (void)gt3r::decode_png(*png, 2048);
        } catch (const FormatError& ex) {
            issue(key, "Invalid PNG " + rel + " (" + ex.what() + ")");
            continue;
        }
        if (std::string_view(key) == "picture") def->picture = file;
        else def->icon = file;
    }
    if (original && !e.overrides("event", "title")) def->title.clear();
    e.def = std::move(*def);
    assign_codes(e, original, *out.catalog);
    const auto collision = [&](const auto& p) { return p.series == e.series && !(e.uses_original_codes() && p.item == e.item); };
    if (std::any_of(out.events.begin(), out.events.end(), collision)) return issue("id", "Series name collision " + e.series);
    if (!e.uses_original_codes() && label("RACE", e.rounds.front().code)) return issue("id", "Disc race name collision " + e.rounds.front().code);
    if (original) {
        out.originals[e.series] = e.original.substr(0, e.original.size() - 5);
        out.originals[e.item] = e.original;
    }
    if (original)
        for (const auto& r : e.rounds) out.originals[r.code] = r.original;
    out.events.push_back(std::move(e));
}

} // namespace gt4r::campaign::detail
