#include "gt4r/campaign/resolve_internal.h"
#include "game/data/mod_events.h"
#include "gt4r/formats/db/specdb.h"

#include <algorithm>

namespace gt4r::campaign::detail {

void Resolver::paint(const std::string& id, int color, const std::string& field) {
    if (color == -1 || id.empty()) return;
    if (paint_counts.empty())
        for (const auto& c : db.cars()) paint_counts[c.label] = int(c.paints);
    const auto it = paint_counts.find(id);
    if (color < 0 || color > 254 || (it != paint_counts.end() && it->second && color >= it->second))
        issue(field, id + " has no factory color " + std::to_string(color));
}

// The ordinary add-on event reader accepts unknown fields and substitutes
// defaults. For a career, point out typos before they can change progression.
void Resolver::schema(const Ini& ini, const std::string& file, bool definition) {
    for (const auto& s : ini.sections()) {
        const auto& section = s.name;
        const auto [kind, id] = parts(section);
        auto check = [&](std::initializer_list<std::string_view> keys, bool unlock = false, bool translations = false) {
            for (const auto& [k, v] : s.entries) {
                if (std::find(keys.begin(), keys.end(), k) != keys.end()) continue;
                if (unlock && (k == "require" || k == "requires_win" || k == "requires_hall" ||
                    k == "requires_license" || k == "requires_mission" || k == "requires_completion")) continue;
                if (translations && (k.starts_with("title.") || k.starts_with("description."))) continue;
                issue("[" + section + "] " + k, "Unknown field");
            }
        };
        if (section.empty()) {
            if (!s.entries.empty()) issue(s.entries.front().first, "Put this field inside a section");
            continue;
        }
        if (file == "campaign.ini") {
            if (section != "campaign") issue(section, "Expected [campaign]");
            else check({"format", "id", "name", "author", "version", "description", "save_version", "discs",
                        "requires_mods", "requires_campaigns", "requires_liveries"});
        } else if (file == "progression.ini") {
            if (section == "progression")
                check({"source", "preset", "used", "garage", "transfer", "starting_credits", "missions", "licenses", "required_missions",
                       "required_licenses", "world", "ending"});
            else if (kind == "reward") check({"car", "paint", "repeat", "remove"}, true);
            else if (section == "races") check({"cars", "place", "laps_scale", "tire_wear_scale", "fuel_usage_scale"});
            else if (section != "awards") {
                check({}, true);
                if (kind == "license" && !out.catalog->licenses.count(id)) issue(section, "Unknown license category");
                if (kind == "mission") {
                    const auto n = number(id, section, 1, 99);
                    if (id != std::to_string(n) || !out.catalog->missions.count(mission_label(n))) issue(section, "Unknown mission");
                }
            }
        } else if (file.starts_with("used/")) {
            if (section == "week") check({"source"});
            else if (kind == "offer") check({"lot", "car", "mileage", "price", "paint", "remove"}, true);
        } else if (file.starts_with("dealers/")) {
            if (section == "dealer") check({"source", "id", "maker", "page", "cars", "add", "remove"}, true);
            else if (kind == "offer") check({"price"}, true);
        } else if (section == "event") {
            if (definition) {
                check({"game", "title", "description", "level", "picture", "icon", "league", "base", "championship",
                       "prize_car", "prize_cars", "prize_paint", "prizes", "bonus", "points"}, false, true);
                if (const auto value = ini.get(section, "championship")) flag(*value, "championship");
            } else {
                check({"title", "description", "level", "picture", "icon", "prize_car", "prize_cars", "prize_paint", "prizes",
                       "bonus", "points", "id", "source", "hall", "order", "optional", "repeat", "rounds", "championship"}, true, true);
                if (const auto value = ini.get(section, "championship")) flag(*value, "championship");
            }
            if (const auto list = ini.get(section, "points"))
                for (const auto& n : values(*list)) number(n, "points", 0, db::EventDefinition::kMaxPointsValue);
            if (const auto cars = ini.get(section, "prize_cars")) {
                if (ini.get(section, "prize_car") || ini.get(section, "prize_paint"))
                    issue("prize_cars", "Choose a list or a single prize car");
                for (const auto& car : values(*cars)) {
                    const auto sep = car.find(':');
                    if (sep != car.npos) number(std::string(gt3r::trim(car.substr(sep + 1))), "prize_cars", -1, 254);
                }
            }
            if (const auto value = ini.get(section, "prize_paint")) number(*value, "prize_paint", -1, 254);
        } else if (section == "entry") {
            check({"license", "drivetrain", "aspiration", "cars", "tires", "years", "min_power", "max_weight",
                   "max_length", "country", "allowed"});
        } else if (section == "field") check({"opponents"});
        else if (!definition && section == "prize") check({}, true);
        else if (kind == "tune") check({"car", "parts"});
        else if (section.starts_with("race")) {
            if (definition) {
                // The shared event reader checks the full rule section against its numbered round.
                if (gt3r::data::mod_event_rule_section(section)) continue;
                const auto n = number(section.substr(4), section, 1, 99);
                if (section != "race" + std::to_string(n) || (n > 1 && !ini.find("race" + std::to_string(n - 1))))
                    issue(section, "Number rounds consecutively from race1");
            }
            check({"id", "course", "laps", "time_limit", "opponents", "cars", "skill", "start", "grid", "place",
                   "tire_wear", "tire_wear_scale", "fuel_usage_scale", "catch_up", "section", "section_start",
                   "section_finish", "prizes"});
            if (!definition && ini.get(section, "id")) issue(section, "A placement keeps the source's round IDs");
            if (const auto value = ini.get(section, "section")) flag(*value, section + " section");
            if (const auto value = ini.get(section, "time_limit"); value && *value == "0")
                issue(section, "Use laps to replace a time limit");
        } else if (section != "liveries" && definition) issue(section, "Unknown event section");
        if (const auto lineup = ini.get(section, "opponents")) {
            for (const auto& opponent : values(*lineup)) {
                const auto start = opponent.starts_with("tune:") ? 5 : 0;
                const auto colon = opponent.find(':', start);
                if (colon != opponent.npos)
                    number(std::string(gt3r::trim(opponent.substr(colon + 1))), section + " opponents", 0, 254);
            }
        }
    }
}

} // namespace gt4r::campaign::detail
