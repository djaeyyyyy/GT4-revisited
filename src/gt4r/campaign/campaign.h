#pragma once

// A GT Mode career is an explicit set of placements. The catalog holds the
// selected disc's identifiers and display values. Only identifiers and changes
// leave it when a template is written. Nothing here owns a VM or a save.
#include "base/config.h"
#include "gt4r/disc/disc.h"
#include "gt4r/formats/db/event_paints.h"

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace gt3r { struct ModInfo; }
namespace gt4r::db { class SpecDb; }

namespace gt4r::campaign {

struct Notice {
    std::string file, field, message;
    bool warning = false;
    std::string text() const;
};

struct Manifest {
    std::string root, mod, id, name, author, version, description;
    std::string mod_root; // the containing pack, which can also supply liveries
    int save_version = 1;
    std::vector<std::string> discs; // exact keys, optionally key@revision
    std::vector<std::string> mods, parents, liveries;
    bool enabled = true;
    std::string problem;
    bool valid_targets() const;
    bool matches(const DiscInfo& disc) const;
    std::string requirement() const;
};

bool valid_id(std::string_view id);
bool relative_asset(std::string_view path);
std::vector<std::string> values(std::string_view text);
std::string join(const std::vector<std::string>& items, std::string_view separator = ", ");
Manifest read_manifest(const std::string& root, const gt3r::ModInfo& mod, const DiscInfo& disc);
std::vector<Manifest> discover(const std::vector<gt3r::ModInfo>& mods, const DiscInfo& disc);

struct DiscRound {
    std::string code, course, title;
    int laps = 0, minutes = 0, license = 0, grid = 0;
    std::vector<u32> prizes;
};
struct DiscEvent {
    std::string code, title, hall, level;
    std::string placement; // one per ticket, even when two dealers share a disc event
    bool championship = false;
    std::vector<DiscRound> rounds;
    const DiscRound* round(const std::string& label) const {
        for (const auto& r : rounds)
            if (r.code == label) return &r;
        return nullptr;
    }
};
struct Hall {
    std::string id, list, header, title;
};
struct Stock {
    std::string maker, page;
    std::vector<std::string> cars;
    std::string id() const { return maker + "." + page; }
};
struct Award {
    std::string id, kind, detail, type, content, extra;
    bool milestone() const { return type == "car" && kind != "win"; }
    bool removed() const { return content.empty() || content == "none"; }
    int paint() const;
};
struct UsedOffer;
struct Catalog {
    DiscInfo disc;
    std::vector<Hall> halls;
    std::vector<DiscEvent> events;
    std::vector<Stock> stock;
    std::map<std::string, std::string> cars, courses, missions;
    std::map<std::string, u32> prices;
    std::map<std::string, std::vector<std::string>> licenses;
    std::vector<Award> awards;
    // Read a single stock week from the open disc on demand, with no running menu.
    std::function<std::vector<UsedOffer>(int)> used_week;
    std::string world; // disc event that carries the ending
    const DiscEvent* event(const std::string& code) const;
    const Stock* dealer(const std::string& id) const;
    const Hall* hall(const std::string& id) const;
    static std::shared_ptr<const Catalog> read(Disc& disc, const std::string& zone = {});
};

enum class Goal { Win, Hall, License, Mission, Completion };
struct Requirement {
    Goal kind = Goal::Win;
    std::string id;
    int count = 1; // hall wins, completion per mille
};
struct Gate {
    bool any = false;
    std::vector<Requirement> conditions;
    bool empty() const { return conditions.empty(); }
};

struct Round {
    std::string id, original, code; // persistent ID, disc row, script name
};
struct Event {
    std::string id, source, file, hall, original;
    std::string item, series;
    int order = 0;
    bool optional = false, repeat = false, repeat_set = false, gate_set = false;
    Gate gate, prize_gate;
    std::vector<Round> rounds;
    db::EventDefinition def; // local or external, or only the fields used by the disc overlay
    gt3r::IniDocument changes; // presence distinguishes inherited values from zero and clears
    // The campaign's race settings this placement takes ([races] in progression.ini) by race section and key, and the
    // values they replaced ("" none), so a child campaign starts again from the source.
    gt3r::IniDocument defaults, replaced;
    std::string assets;
    bool from_disc() const { return !original.empty(); }
    bool uses_original_codes() const { return from_disc() && item == original; }
    bool overrides(const std::string& section, const std::string& key) const;
    // A placement's own change, or a campaign race setting this event takes.
    bool sets(const std::string& section, const std::string& key) const;
    bool inherits_prize(const Award& award) const;
    std::string title(const Catalog& catalog) const;
};
struct Offer {
    std::string car;
    std::optional<u32> price;
    Gate gate;
};
struct Dealer {
    std::string id, source, file, maker, page;
    Gate gate;
    std::vector<Offer> cars;
    std::string key() const { return maker + "." + page; }
};
struct UsedOffer {
    int slot = 0; // stable sold bit within the week
    std::string car;
    int lot = 0; // 0: early, 1: first half of the 90s, 2: second half
    int paint = -1;
    std::optional<int> km, price;
    Gate gate;
};
struct Week {
    bool inherit = true;
    std::vector<UsedOffer> offers; // resolved stock, ordered by permanent slot
    std::string file; // empty for weeks from a parent
    std::set<int> source_slots; // distinguish removing a reference from deleting a new offer
};
struct Reward {
    std::string id, car;
    int paint = -1;
    bool repeat = false;
    Gate gate;
};
struct MilestoneCounts {
    size_t active = 0, changed = 0, custom = 0;
};
// The race settings for every event of the campaign ([races] in progression.ini). A round's own value in its placement
// comes first; a round that races alone keeps no opponents, and Endurance and timed races keep their length.
struct RaceDefaults {
    int cars = -1;      // opponents (at most 31); -1 each event's own
    int place = 0;      // the player's starting place, 1 pole; 0 each event's own
    int laps = 1;       // the laps multiplier, 1 to 8
    int tire_wear = 0;  // tire wear scale: 0 each event's own, 1, 2 or 4
    int fuel_usage = 0; // fuel usage scale: 0 each event's own, 1, 2 or 4
    bool any() const { return cars >= 0 || place > 0 || laps > 1 || tire_wear || fuel_usage; }
};
struct Rules {
    RaceDefaults races;
    bool disc = false, used = true, ending = false, disc_garage = true, transfer = false;
    std::optional<s64> credits;
    std::map<std::string, Gate> halls, licenses, missions;
    std::set<std::string> required_missions, required_licenses;
    Gate finish;
    std::map<int, Week> weeks;
    std::vector<Reward> rewards;
    std::map<std::string, std::string> award_changes;
    std::string world;
    gt3r::IniDocument settings; // for inheritance
    bool includes(const Award& award) const;
    Award apply_changes(const Award& award) const;
};

struct Resolved {
    Manifest manifest;
    std::shared_ptr<const Catalog> catalog;
    std::vector<Event> events;
    std::vector<Dealer> dealers;
    Rules rules;
    std::vector<Notice> notices;
    std::set<std::string> providers; // declared packs, including those of referenced campaigns
    std::set<std::string> undeclared; // used assets supplied by another installed mod
    std::string fingerprint;
    std::map<std::string, std::string> records; // script code -> stable key
    std::map<std::string, std::string> originals; // script code -> original, for art and special behavior
    const Event* event(const std::string& id) const;
    const Event* by_code(const std::string& code) const;
    const Award* disc_prize(const Event& event) const;
    std::vector<gt3r::data::ModEventPrize> prize_cars(const Event& event) const;
    const Event* bonus_event(const Reward& reward) const;
    MilestoneCounts milestone_counts() const;
    // A new event without its own ticket or banner gets a generated one.
    const Event* automatic_picture(std::string_view path) const;
    const Dealer* dealer(const std::string& id) const;
    const std::string& record_owner(const Event& e) const;
    std::string record(const std::string& code) const;
    bool playable() const;
    std::string error() const;
};

// 'db' includes enabled car and course packs. Its additive event lists are
// never used for membership. Catalog::read uses only the unmodified disc.
std::shared_ptr<const Resolved> resolve(const Manifest& selected, std::shared_ptr<const Catalog> catalog,
                                        const std::vector<gt3r::ModInfo>& mods, db::SpecDb& db);
std::string license_id(std::string_view category);
std::string mission_label(int n);
std::string list_name(const std::string& hall);
std::string page_module(const std::string& page);
std::string hash_text(std::string_view text);

} // namespace gt4r::campaign
