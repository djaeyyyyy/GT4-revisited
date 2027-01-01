#include "gt4r/formats/db/mod_events.h"

#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/db/shop_parts.h"
#include "gt4r/campaign/campaign.h"
#include "gt4r/formats/db/mod_makers.h"
#include "gt4r/race/start_rule.h"

#include "base/config.h"
#include "base/file.h"
#include "formats/png_reader.h"
#include "formats/png_writer.h"
#include "game/data/mod_events.h"
#include "vfs/mod_archive.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <set>

namespace gt4r::db {

namespace {

constexpr u32 kCourseTable = 0x22, kEnemyTable = 0x26;
constexpr size_t kMaxSeriesStem = 26; // `suspended_racecode` is 0x20 bytes (`<stem>_CCRR\0` <= 32)

void put16(Bytes& b, size_t o, u32 v) {
    if (o + 2 <= b.size()) b[o] = u8(v), b[o + 1] = u8(v >> 8);
}
void put32(Bytes& b, size_t o, u32 v) {
    if (o + 4 <= b.size())
        for (size_t i = 0; i < 4; ++i) b[o + i] = u8(v >> (8 * i));
}
u32 get32(ByteSpan b, size_t o) { return o + 4 <= b.size() ? u32(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | u32(b[o + 3]) << 24) : 0; }

// The file's entry rules (GT3 Revisited's numbering) in the RACE row's (getNeedDrivetrain: 1 FR, 2 FF, 3 4WD, 4 MR, 5 RR;
// getNeedLicense: 1 B, 2 A, 3 IB, 4 IA, 5 S).
int gt4_drivetrain(int file) {
    static constexpr int kGt4[6] = {0, 2, 1, 3, 4, 5}; // the file's any, FF, FR, 4WD, MR, RR
    return file >= 0 && file < 6 ? kGt4[file] : 0;
}
int gt4_license(int file) { return std::clamp(file, 0, 5); } // the file's R (6): the S license, the highest there is

// The part of `type` and `category` a car's CARS file lists (u64 count, then {u64 code = type << 32 | row, u8 category} each).
std::optional<u32> fitting_part(const std::optional<Bytes>& fits, int type, int category) {
    if (!fits || fits->size() < 8) return std::nullopt;
    const u32 n = get32(*fits, 0);
    for (size_t i = 0; i < n && 8 + (i + 1) * 16 <= fits->size(); ++i) {
        const size_t o = 8 + i * 16;
        if (int(get32(*fits, o + 4)) == type && (*fits)[o + 8] == category) return get32(*fits, o);
    }
    return std::nullopt;
}
constexpr u32 kDefaultPartsTable = 0x24;
constexpr size_t kMaxPool = 32;

// The base race of an event that names none (or one this disc lacks): the Clubman Cup's first race in Professional, the GT All
// Stars' in Extreme, the Sunday Cup's elsewhere (Endurance and Rally: first_laps_race first).
const char* hall_base(ModEventHall h) {
    return h == ModEventHall::Professional ? "pr_clubman_0001" : h == ModEventHall::Extreme ? "ex_gtallstar_1001" : "am_sunday_0001";
}

// A hall's base drawn from its own races (Endurance's `en_`, Rally's `rh_` codes): the disc's first (the lowest RACE row of the
// codes) that runs a number of laps rather than a time (+0x18 `getLimitTime` 0, +0x43 laps), so a file's laps set the race's
// length; none: the Sunday Cup's.
std::optional<u32> first_laps_race(const Labels& races, const Table& table, std::string_view prefix) {
    std::optional<u32> best;
    for (const auto& [label, id] : races.entries) {
        if (label.rfind(prefix, 0) != 0 || (best && id >= *best)) continue;
        const ByteSpan row = table.row(id);
        if (row.size() > 0x43 && (row[0x18] | row[0x19] << 8) == 0 && row[0x43] > 0) best = id;
    }
    return best;
}

std::string slug(std::string s) {
    for (char& c : s) c = std::isalnum(static_cast<unsigned char>(c)) ? char(std::tolower(static_cast<unsigned char>(c))) : '_';
    return s;
}

// EventCourseRoot chooses the layout by prefix, not the dealer's nationality.
struct Hall {
    const char *league, *title, *list, *prefix;
};
constexpr Hall halls[] = {
    {"r/beginner/beginner", "Beginner Hall", "BeginnerHallEvents", "am"},
    {"professional", "Professional Hall", "ProfessionalHallEvents", "pr"},
    {"extreme", "Extreme Hall", "ExtremeHallEvents", "ex"},
    {"japanese", "Japanese Events", "JapaneseRaceEvents", "jp"},
    {"american", "American Events", "AmericanRaceEvents", "us"},
    {"european", "European Events", "EuropeanRaceEvents", "eu"},
    {"endurance", "Endurance", "EnduranceEvents", "en"},
    {"rally", "Rally", "RallyEvents", "rh"},
    {"dealer:", "One-make", "", "jp"},
};
static_assert(std::size(halls) == size_t(ModEventHall::Dealer) + 1);

std::string dealer_key(const std::string& league) {
    std::string key = league.substr(7);
    for (char& c : key) c = char(std::tolower(static_cast<unsigned char>(c)));
    return key;
}

const char* league_standin_flyer(const std::string& league) {
    const ModEventHall h = mod_event_hall(league);
    if (h >= ModEventHall::Japanese) return "piece/event_flyer/ts_jp_nissan_gtr.img";
    return h == ModEventHall::Professional ? "piece/event_flyer/pr_clubman.img"
           : h == ModEventHall::Extreme    ? "piece/event_flyer/ex_gtallstar.img"
                                           : "piece/event_flyer/am_sunday.img";
}

std::string resolve_mod_asset(const std::string& ini_file, const std::string& rel) {
    if (rel.empty()) return {};
    if (rel[0] == '/' || (rel.size() > 1 && rel[1] == ':')) return rel;
    return mod_folder_of(ini_file, "events") + rel;
}

// Preserve every byte of the referenced row except fields actually named in
// the placement. The ordinary builder supplies conversions and bounds.
void overlay_prizes(Bytes& row, const campaign::Event& entry, size_t round) {
    if (const auto prizes = entry.changes.get("race" + std::to_string(round + 1), "prizes")) {
        const auto by_place = campaign::values(*prizes);
        for (size_t k = 0; k < 6; ++k) put16(row, 0x20 + 2 * k, k < by_place.size() ? u32(std::atoi(by_place[k].c_str()) / 100) : 0);
    }
}

void overlay_race(Bytes& row, const Bytes& changed, const campaign::Event& entry, std::optional<size_t> round) {
    auto copy = [&](size_t at, size_t n = 1) {
        if (at + n <= row.size() && at + n <= changed.size()) std::copy_n(changed.begin() + at, n, row.begin() + at);
    };
    if (entry.overrides("event", "prizes")) copy(0x20, 12);
    if (entry.overrides("event", "bonus")) copy(0x2C, 2);
    if (entry.overrides("entry", "allowed")) copy(0x08, 8);
    if (entry.overrides("entry", "years")) copy(0x38, 4);
    for (const auto& [key, at] : {std::pair{"license", 0x45}, {"drivetrain", 0x46}, {"aspiration", 0x48}, {"cars", 0x49},
                                  {"tires", 0x4A}, {"min_power", 0x92}, {"max_weight", 0x94}, {"max_length", 0x95}, {"country", 0x96}})
        if (entry.overrides("entry", key)) copy(size_t(at));
    if (!round) return;
    const auto section = "race" + std::to_string(*round + 1);
    if (entry.sets(section, "course")) copy(0x00, 8);
    if (entry.sets(section, "laps") || entry.sets(section, "time_limit")) copy(0x18, 2), copy(0x43);
    if (entry.sets(section, "cars")) copy(0x3E);
    if (entry.sets(section, "tire_wear")) copy(0x4F);
    if (entry.sets(section, "skill")) copy(0x57, 12);
    if (entry.sets(section, "catch_up")) copy(0x65, 6);
    overlay_prizes(row, entry, *round);
}

const char* level_suffix(const std::string& level) {
    if (level == "easy") return "_e";
    if (level == "normal") return "_n";
    if (level == "hard") return "_h";
    return "";
}

} // namespace

std::string series_stem(const std::string& league, const std::string& mod, const std::string& id, const std::string& level) {
    std::string s = std::string(halls[size_t(mod_event_hall(league))].prefix) + "_x_" + slug(mod) + "_" + slug(id);
    if (level.empty()) {
        if (s.size() > kMaxSeriesStem) {
            char tail[16];
            std::snprintf(tail, sizeof tail, "_%07x", mod_row_id(s, "SERIES", 0) & 0x0FFFFFFFu);
            s = s.substr(0, kMaxSeriesStem - 8) + tail;
        }
        // Avoid trailing "_e", "_n", "_h" which getEventNameByRaceCodeForTitle strips.
        if (s.size() >= 2 && s[s.size() - 2] == '_' && (s.back() == 'e' || s.back() == 'n' || s.back() == 'h')) s.back() = 'x';
        return s;
    }
    const char* suffix = level_suffix(level);
    if (!*suffix) return series_stem(league, mod, id);
    if (s.size() >= 2 && s[s.size() - 2] == '_' && (s.back() == 'e' || s.back() == 'n' || s.back() == 'h')) s.resize(s.size() - 2);
    constexpr size_t kMaxBase = kMaxSeriesStem - 2;
    if (s.size() > kMaxBase) {
        char tail[16];
        std::snprintf(tail, sizeof tail, "_%07x", mod_row_id(s, "SERIES", 0) & 0x0FFFFFFFu);
        s = s.substr(0, kMaxBase - 8) + tail;
    }
    return s + suffix;
}

int mod_race_opponent_room(bool championship) { (void)championship; return kMaxOpponents; }
int mod_race_opponent_count(const gt3r::data::ModEventRace& r, bool championship) {
    const int room = mod_race_opponent_room(championship);
    return r.cars < 0 ? std::min(room, gt3r::data::ModEventDef::kDefaultOpponents) : std::clamp(r.cars, 0, room);
}

ModEventHall mod_event_hall(const std::string& league) {
    std::string l = league;
    for (char& c : l) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (l.rfind("dealer:", 0) == 0) return ModEventHall::Dealer;
    for (size_t i = 0; i < std::size(halls); ++i)
        if (l == halls[i].league) return ModEventHall(i);
    if (l.find("extreme") != std::string::npos) return ModEventHall::Extreme;
    if (l.find("pro") != std::string::npos) return ModEventHall::Professional; // "professional", or a GT3 file's "r/pro/pro"
    return ModEventHall::Beginner;
}

ModEvents ModEvents::build(SpecDb& db, std::string_view list) {
    ModEvents out;
    std::map<std::string, std::string> codes, title_names; // series and levelled title names -> the file that has them
    const Labels* races = db.labels("RACE");
    const Labels* courses = db.labels("COURSE");
    const Labels* cars = db.labels("GENERIC_CAR");
    const Labels* enemy_labels = db.labels("ENEMY_CARS");
    const Table* race_table = db.table("RACE");
    const Table* course_table = db.table("COURSE");
    const Table* allow_table = db.table("ALLOW_ENTRY");
    const Table* enemies = db.table("ENEMY_CARS");
    const Table* car_table = db.table("GENERIC_CAR");
    const Table* parts_table = db.table("DEFAULT_PARTS");
    if (!races || !courses || !race_table) return out;
    std::set<u32> taken, allow_taken, enemy_taken, parts_taken;
    auto free_id = [](u32 id, std::set<u32>& used, const Table* t) {
        while (used.count(id) || (t && !t->row(id).empty())) id = 0x40000000u | ((id + 1) & 0x3FFFFFFFu);
        used.insert(id);
        return id;
    };

    // The rows the races' driving copies: the Arcade races of each difficulty (a car's ARCADEINFO_NORMAL entries 0 .. 2, Easy,
    // Normal, Hard), and the tire wear of the first race that has it.
    std::array<ByteSpan, 3> skill_rows{};
    if (const Table* arcade = db.table("ARCADEINFO_NORMAL"))
        for (size_t i = 0; i < arcade->size() && skill_rows[0].empty(); ++i) {
            const ByteSpan a = arcade->row_at(i);
            for (size_t e = 0; e < 3; ++e) skill_rows[e] = race_table->row(get32(a, 8 * e));
            if (std::any_of(skill_rows.begin(), skill_rows.end(), [](ByteSpan r) { return r.size() < 0x63; })) skill_rows = {};
        }
    // (The online public test has no car with all three: the Formula Gran Turismo's, the one the other releases have, by their names.)
    if (const Labels* races = db.labels("RACE"); races && skill_rows[0].empty()) {
        const char* const names[3] = {"formula", "formula_n", "formula_h"};
        for (size_t e = 0; e < 3; ++e)
            if (const std::optional<u32> id = races->id(names[e])) skill_rows[e] = race_table->row(*id);
        if (std::any_of(skill_rows.begin(), skill_rows.end(), [](ByteSpan r) { return r.size() < 0x63; })) skill_rows = {};
    }
    u8 wear_on = 0;
    for (size_t i = 0; i < race_table->size() && !wear_on; ++i)
        if (race_table->row_at(i).size() > 0x4F) wear_on = race_table->row_at(i)[0x4F];

    // The opponents' ENEMY_CARS rows: a car as sold (one a car, shared by the events), a tune (its own parts set).
    std::map<u32, u32> as_sold; // GENERIC_CAR row -> ENEMY_CARS row
    auto car_set = [&](u32 car) -> std::optional<u32> {
        const ByteSpan r = car_table ? car_table->row(car) : ByteSpan();
        if (r.size() < 8 || get32(r, 4) != kDefaultPartsTable) return std::nullopt;
        return get32(r, 0);
    };
    auto add_enemy = [&](const std::string& label, u32 car, u32 set) {
        Bytes row(enemies ? enemies->row_size() : 24, 0xFF);
        put32(row, 0, car), put32(row, 4, 0), put32(row, 8, set), put32(row, 12, kDefaultPartsTable);
        const u32 id = free_id(mod_row_id(label, "ENEMY_CARS", 0), enemy_taken, enemies);
        out.enemy_rows_.emplace_back(id, std::move(row));
        out.enemy_labels_.emplace_back(label, id);
        return id;
    };
    auto sold = [&](u32 car, const std::string& label) -> std::optional<u32> {
        if (const auto it = as_sold.find(car); it != as_sold.end()) return it->second;
        const std::optional<u32> set = car_set(car);
        if (!set) return std::nullopt;
        return as_sold[car] = add_enemy("x_" + label, car, *set);
    };

    // The stand-in flyer: the base race's own, piece/event_flyer/<series>.img or ts_<series>.img (the series its code less the
    // race's number: am_sunday_0001's am_sunday.img, rh_assisi_e_0001's ts_rh_assisi_e.img); none when the disc has neither.
    std::map<std::string, std::string> flyers; // series -> flyer ("": none)
    auto base_flyer = [&](const std::string* code) -> std::string {
        if (!code) return {};
        const size_t cut = code->rfind('_');
        const std::string series = code->substr(0, cut == std::string::npos ? code->size() : cut);
        const auto known = flyers.find(series);
        if (known != flyers.end()) return known->second;
        std::string& flyer = flyers[series];
        for (const char* form : {"", "ts_"})
            if (const std::string path = "piece/event_flyer/" + std::string(form) + series + ".img"; db.has_file(path)) return flyer = path;
        return flyer;
    };

    struct Source {
        std::string mod, file;
        const campaign::Event* entry = nullptr;
    };
    std::vector<Source> sources;
    if (const auto& c = db.campaign()) {
        // The unchanged disc entries keep their existing rows and artwork.
        for (const auto& e : c->events)
            if (!e.uses_original_codes()) sources.push_back({c->manifest.mod, e.file, &e});
    } else {
        for (const auto line : gt3r::split(list, '\n')) {
            const auto tab = line.find('\t');
            if (tab == line.npos) continue;
            std::string file(line.substr(tab + 1));
            if (mod_file_in(file, "events")) sources.push_back({std::string(line.substr(0, tab)), std::move(file)});
        }
    }
    for (const auto& [mod, file, entry] : sources) {
        ModEventStatus st;
        st.mod = mod, st.file = file;
        const size_t slash = mod_file_name_at(file), dot = file.rfind(".ini");
        const std::string id = file.substr(slash, dot == std::string::npos || dot < slash ? std::string::npos : dot - slash);
        auto fail = [&](const std::string& why) {
            st.error = why;
            out.statuses_.push_back(st);
        };
        std::optional<EventDefinition> parsed;
        std::vector<std::string> prize_paints; // (a campaign's round names its prizes' paints by number)
        if (!entry) {
            const auto text = gt3r::read_host_file(file);
            if (!text) {
                fail("the file is not read");
                continue;
            }
            std::string error;
            const std::string_view ini(reinterpret_cast<const char*>(text->data()), text->size());
            parsed = parse_event(ini, id, &error, &st.warnings);
            prize_paints = mod_event_prize_paints(ini);
            if (!parsed) {
                fail(error);
                continue;
            }
        }
        const auto* def = entry ? &entry->def : &*parsed;
        const bool reference = entry && entry->from_disc();
        if (!def->game.empty() && def->game != "gt4") continue;
        // The difficulty label is a rally ticket's: another hall's page has none to show.
        std::string event_level = def->level;
        if (!event_level.empty() && mod_event_hall(def->league) != ModEventHall::Rally) {
            st.warnings.push_back("[event] level: only Rally events show a difficulty level; left out");
            event_level.clear();
        }
        if (mod_event_hall(def->league) == ModEventHall::Dealer) {
            const std::string key = dealer_key(def->league);
            if (key.empty() || key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos) {
                fail("league = dealer:<key> needs a dealer key");
                continue;
            }
            // A one-make event is listed on its maker's dealer page: a maker no car has has no page to list it on.
            if (!db.makers().empty() && !db.mod_makers().by_key(key)) {
                bool sold = false;
                for (const auto& [number, name] : db.makers())
                    if (gt3r::to_lower(name) == key && car_table)
                        for (size_t i = 0; i < car_table->size() && !sold; ++i)
                            sold = car_table->row_at(i).size() > 0x0F && car_table->row_at(i)[0x0F] == u32(number);
                if (!sold)
                    st.warnings.push_back("league = dealer:" + key + ": no car of this game is of that maker; no dealer lists the event");
            }
        }
        st.series = entry ? entry->series : series_stem(def->league, mod, id, event_level);
        // The codes (and a levelled event's title name, its series less the level) are the event's in the save and the
        // menus' texts: a later file that comes out the same is refused, the first keeping them. Levelled events of one
        // base (`edge_e`, `edge_h`) share its title name.
        const std::string title_name = event_level.empty() ? std::string() : st.series.substr(0, st.series.size() - 2);
        if (const auto taken = codes.find(st.series); taken != codes.end()) {
            fail("its race codes (" + st.series + ") are those of " + taken->second + " already: rename one of the files");
            continue;
        }
        if (const auto taken = title_names.find(st.series); taken != title_names.end()) {
            fail("its race codes (" + st.series + ") are the title name of " + taken->second + ": rename one of the files");
            continue;
        }
        if (const auto taken = codes.find(title_name); !title_name.empty() && taken != codes.end()) {
            fail("its title name (" + title_name + ") is the race codes of " + taken->second + ": rename one of the files");
            continue;
        }
        if (def->license > 5) st.warnings.push_back("this game has no R license: the event asks for the S license");
        // The base race: the file's, else the default template.
        std::optional<u32> base = races->id(def->base);
        if (!base && entry && !def->base.empty()) throw FormatError(file + " missing base race " + def->base);
        if (!base) {
            if (!def->base.empty()) st.warnings.push_back("this disc has no race " + def->base + ": using the default base race");
            if (const ModEventHall h = mod_event_hall(def->league); h == ModEventHall::Endurance || h == ModEventHall::Rally)
                base = first_laps_race(*races, *race_table, h == ModEventHall::Endurance ? "en_" : "rh_");
            if (!base) base = races->id(hall_base(mod_event_hall(def->league)));
        }
        if (!base) base = races->id("am_sunday_0001");
        const ByteSpan base_row = base ? race_table->row(*base) : ByteSpan();
        if (base_row.size() < 0x6B) {
            fail("this disc has no base race to copy");
            continue;
        }
        const size_t entries_before[4] = {out.enemy_rows_.size(), out.enemy_labels_.size(), out.parts_rows_.size(), out.parts_labels_.size()};
        const std::map<u32, u32> sold_before = as_sold;

        // The tunes: each a parts set of its car's own, the named parts in place of the car's.
        std::map<std::string, u32> tunes; // name -> ENEMY_CARS row
        for (const gt3r::data::ModEventTune& t : def->tunes) {
            const std::optional<u32> car = cars ? cars->id(t.car) : std::nullopt;
            const std::optional<u32> set = car ? car_set(*car) : std::nullopt;
            const ByteSpan set_row = set && parts_table ? parts_table->row(*set) : ByteSpan();
            if (set_row.size() < 26 * 8) {
                st.warnings.push_back("tune:" + t.name + ": no car " + t.car);
                continue;
            }
            Bytes row(set_row.begin(), set_row.end());
            const std::optional<Bytes> fits = db.car_file(*car);
            for (const std::string& item : t.parts) {
                const TunePart* p = tune_part(item);
                if (!p) {
                    st.warnings.push_back("tune:" + t.name + ": this game has no part " + item);
                    continue;
                }
                for (int type = p->type; type <= (p->type == 25 ? 26 : p->type); ++type) {
                    const std::optional<u32> part = fitting_part(fits, type, p->category);
                    if (!part) {
                        st.warnings.push_back("tune:" + t.name + ": " + item + " does not fit " + t.car);
                        break;
                    }
                    put32(row, 8 * size_t(type - 1), *part), put32(row, 8 * size_t(type - 1) + 4, u32(type));
                }
            }
            const std::string label = st.series + "_" + slug(t.name);
            const u32 set_id = free_id(mod_row_id(label, "DEFAULT_PARTS", 0), parts_taken, parts_table);
            out.parts_rows_.emplace_back(set_id, std::move(row));
            out.parts_labels_.emplace_back("df_pt_" + label, set_id);
            tunes[t.name] = add_enemy(label, *car, set_id);
        }

        // A lineup's pool: u32 count, u32 0, then {ENEMY_CARS row, table 38, paint + 1, -1} each; none of its cars: empty.
        struct Pool {
            Bytes bytes;
            std::map<u32, EventPaint> paints;
        };
        auto pool_of = [&](const std::vector<gt3r::data::ModEventCar>& lineup) {
            Pool result;
            std::vector<std::pair<u32, u32>> entries; // ENEMY_CARS row, paint + 1
            for (const gt3r::data::ModEventCar& c : lineup) {
                if (entries.size() >= kMaxPool) break;
                std::optional<u32> enemy;
                if (c.label.rfind("tune:", 0) == 0) {
                    if (const auto it = tunes.find(c.label.substr(5)); it != tunes.end()) enemy = it->second;
                } else if (enemy_labels && enemy_labels->id(c.label)) {
                    enemy = enemy_labels->id(c.label);
                } else if (const std::optional<u32> car = cars ? cars->id(c.label) : std::nullopt) {
                    enemy = sold(*car, c.label);
                }
                if (!enemy) {
                    st.warnings.push_back("opponent not found: " + c.label);
                    continue;
                }
                const EventPaint* ref = def->paint(c.color);
                if (ref) result.paints.emplace(u32(entries.size()), *ref);
                const u32 color = ref ? u32(ref->finish) : c.color;
                entries.emplace_back(*enemy, color == 0xFFFFFFFFu ? 0xFFFFFFFFu : color + 1);
            }
            Bytes& pool = result.bytes;
            if (entries.empty()) return result;
            pool.assign(8 + 16 * entries.size(), 0);
            put32(pool, 0, u32(entries.size()));
            for (size_t i = 0; i < entries.size(); ++i) {
                put32(pool, 8 + 16 * i, entries[i].first), put32(pool, 12 + 16 * i, kEnemyTable);
                put32(pool, 16 + 16 * i, entries[i].second), put32(pool, 20 + 16 * i, 0xFFFFFFFFu);
            }
            return result;
        };
        Pool base_pool;
        if (const std::optional<Bytes> f = db.race_file(*base)) base_pool.bytes = *f;
        Pool field_pool = pool_of(def->field);
        const auto* source_event = reference ? db.campaign()->catalog->event(entry->original) : nullptr;
        // A championship converted from single races needs one shared lineup and a new title row.
        if (source_event && def->championship && !source_event->championship && def->field.empty())
            if (const auto first = races->id(source_event->rounds.front().code))
                if (auto f = db.race_file(*first)) field_pool.bytes = std::move(*f);
        if (field_pool.bytes.empty() && !def->field.empty()) st.warnings.push_back("none of its [field] cars is found: the base race's opponents race");

        ModEventSeries s;
        s.series = st.series, s.mod = mod, s.title = def->title.empty() ? id : def->title, s.description = def->description;
        s.titles = def->titles, s.descriptions = def->descriptions, s.level = event_level;
        s.league = def->league, s.championship = def->championship;
        s.picture = entry ? def->picture : resolve_mod_asset(file, def->picture);
        s.icon = entry ? def->icon : resolve_mod_asset(file, def->icon);
        if (reference) {
            s.original = entry->original.substr(0, entry->original.size() - 5);
            s.title = def->title;
        }
        s.flyer_disc = base_flyer(races->label(*base));
        if (s.flyer_disc.empty()) s.flyer_disc = league_standin_flyer(def->league);
        if (s.championship) s.points = def->points;
        else if (!def->points.empty()) st.warnings.push_back("points: only a championship scores points");
        for (size_t i = 0; i < def->prize_cars.size(); ++i) {
            const gt3r::data::ModEventPrize& p = def->prize_cars[i];
            if (!cars || !cars->id(p.car)) {
                st.warnings.push_back("prize car not found: " + p.car);
                continue;
            }
            s.prize_cars.emplace_back(p.car, p.paint);
            s.prize_paints.push_back(i < prize_paints.size() ? prize_paints[i] : std::string());
        }
        if (s.prize_cars.size() > def->prize_room()) {
            st.warnings.push_back("single races of more than one race give one prize car: " + s.prize_cars.front().first);
            s.prize_cars.resize(def->prize_room()), s.prize_paints.resize(def->prize_room());
        }
        // Optional [entry] allowed = car1, car2, ... -> ALLOW_ENTRY row.
        u32 allow_id = 0xFFFFFFFFu;
        if (!def->allowed.empty() && allow_table && cars) {
            Bytes arow(allow_table->row_size(), 0xFF);
            size_t n = 0;
            for (const std::string& label : def->allowed) {
                if ((n + 1) * 8 > arow.size()) break;
                const std::optional<u32> cid = cars->id(label);
                if (!cid) {
                    st.warnings.push_back("allowed car not found: " + label);
                    continue;
                }
                put32(arow, n * 8, *cid);
                put32(arow, n * 8 + 4, 0);
                ++n;
            }
            if (n > 0) {
                allow_id = free_id(mod_row_id(st.series, "ALLOW_ENTRY", 0), allow_taken, allow_table);
                out.allow_rows_.emplace_back(allow_id, std::move(arow));
            }
        }
        auto make_row = [&](const gt3r::data::ModEventRace& r, std::string* why) -> std::optional<Bytes> {
            const std::optional<u32> course = courses->id(r.course);
            if (!course) {
                *why = "this disc has no course " + r.course;
                return std::nullopt;
            }
            Bytes row(base_row.begin(), base_row.end());
            put32(row, 0x00, *course), put32(row, 0x04, kCourseTable);
            put32(row, 0x08, allow_id), put32(row, 0x0C, allow_id == 0xFFFFFFFFu ? 0xFFFFFFFFu : 0);
            for (size_t k = 0; k < 6; ++k) put16(row, 0x20 + 2 * k, std::min<u32>(def->prizes[k] / 100, 0xFFFF));
            put16(row, 0x2C, s.championship ? std::min<u32>(def->bonus / 100, 0x7FFF) : 0);
            row[0x3E] = u8(mod_race_opponent_count(r, s.championship) + 1); // (cars = 0: the player alone)
            row[0x43] = u8(std::clamp(r.laps, 1, 99));
            row[0x45] = u8(gt4_license(def->license));
            row[0x46] = u8(gt4_drivetrain(def->drivetrain));
            row[0x48] = u8(std::clamp(def->aspiration, 0, 2));
            row[0x49] = def->car_class == 3 ? 1 : def->car_class == 1 ? 2 : 0;
            // This game's own limits (ModEventLimits), in the row's units; the race's length: its minutes with no laps (as the
            // disc's timed races), else its laps.
            const gt3r::data::ModEventLimits& l = def->limits;
            // The tires: the file's, else the course's (COURSE +0x10, the surface: 2 dirt, 3 snow).
            int tires = l.tires;
            if (tires < 0) {
                const ByteSpan c = course_table ? course_table->row(*course) : ByteSpan();
                const u8 surface = c.size() > 0x10 ? c[0x10] : 0;
                tires = surface == 2 ? 3 : surface == 3 ? 4 : 0;
            }
            row[0x4A] = u8(tires);
            put16(row, 0x38, u32(u16(l.year_from))), put16(row, 0x3A, u32(u16(l.year_to)));
            if (row.size() > 0x96)
                row[0x92] = u8(l.min_power / 10), row[0x94] = u8(l.max_weight / 10), row[0x95] = u8(l.max_length / 100), row[0x96] = u8(l.country);
            const int minutes = l.time_limit(size_t(&r - def->races.data()));
            put16(row, 0x18, u32(minutes));
            if (minutes) row[0x43] = 0;
            // The drivers' pace (+0x57 .. +0x62: the arcs' speed, braking and throttle percents): the Arcade race's of the
            // difficulty (Professional: Hard's, the highest).
            if (r.skill >= 0 && !skill_rows[0].empty()) {
                const ByteSpan from = skill_rows[size_t(std::min(r.skill, 2))];
                std::copy(from.begin() + 0x57, from.begin() + 0x63, row.begin() + 0x57);
            }
            if (def->race_tire_wear(size_t(&r - def->races.data())) == TireWearSetting::Default) {
                if (r.wear >= 0) row[0x4F] = r.wear ? wear_on : 0;
                if (r.wear == 0 && row.size() >= 0x74) std::fill(row.begin() + 0x6B, row.begin() + 0x74, u8(0));
                if (r.wear == 1) race::force_wear_curve(row);
            }
            if (r.catch_up == 0) std::fill(row.begin() + 0x65, row.begin() + 0x6B, u8(0));
            return row;
        };
        // What a race asks that the files' fields have no word for here.
        for (size_t k = 0; k < def->races.size(); ++k) {
            const gt3r::data::ModEventRace& r = def->races[k];
            const std::string at = "race " + std::to_string(k + 1) + ": ";
            const int room = mod_race_opponent_room(s.championship);
            if (r.cars > room)
                st.warnings.push_back(at + "a race has at most " + std::to_string(kMaxOpponents) + " opponents");
            if (r.skill == 3) st.warnings.push_back(at + "skill 3: this game's hardest drivers are Arcade's Hard");
            if (r.catch_up == 1) st.warnings.push_back(at + "catch_up: no race of this game has catch-up; none");
            if (s.championship && !r.opponents.empty()) st.warnings.push_back(at + "a championship's races all race the [field]");
        }
        std::string why;
        bool ok = true;
        std::vector<Bytes> built;
        std::vector<Pool> pools;
        auto original_row = [&](const std::string& label) {
            const auto id = races->id(label);
            const auto raw = id ? race_table->row(*id) : ByteSpan{};
            if (raw.size() != base_row.size()) throw FormatError(file + " missing race " + label);
            return Bytes(raw.begin(), raw.end());
        };
        for (size_t i = 0; i < def->races.size(); ++i) {
            const auto& r = def->races[i];
            std::optional<Bytes> row = make_row(r, &why);
            if (!row) {
                ok = false;
                break;
            }
            Pool own = s.championship || r.opponents.empty() ? Pool() : pool_of(r.opponents);
            if (reference) {
                const auto& source = entry->rounds.at(i).original;
                Bytes inherited = original_row(source);
                overlay_race(inherited, *row, *entry, i);
                built.push_back(std::move(inherited));
                if (own.bytes.empty() && field_pool.bytes.empty()) {
                    if (const auto f = db.race_file(*races->id(source))) own.bytes = *f;
                    pools.push_back(std::move(own));
                    continue;
                }
            } else {
                if (entry) overlay_prizes(*row, *entry, i);
                built.push_back(std::move(*row));
            }
            pools.push_back(!own.bytes.empty() ? std::move(own) : !field_pool.bytes.empty() ? field_pool : base_pool);
        }
        if (!ok) {
            out.enemy_rows_.resize(entries_before[0]), out.enemy_labels_.resize(entries_before[1]);
            out.parts_rows_.resize(entries_before[2]), out.parts_labels_.resize(entries_before[3]);
            as_sold = sold_before;
            fail(why);
            continue;
        }
        auto add = [&](const std::string& code, const Bytes& row, const Pool& pool, const gt3r::data::ModEventRace& r, size_t race) {
            const u32 race_id = free_id(mod_row_id(code, "RACE", 0), taken, race_table);
            out.rows_.emplace_back(race_id, row);
            out.labels_.emplace_back(code, race_id);
            if (!pool.bytes.empty()) out.pools_[race_id] = pool.bytes;
            for (const auto& [slot, paint] : pool.paints) out.liveries_[{race_id, slot}] = paint;
            out.rules_[code] = ModRaceRules{std::clamp(r.start, -1, 1), r.grid ? 1 : 0, r.place,
                                            def->race_tire_wear(race), def->race_fuel_usage(race), r.rules};
        };
        char code[96];
        const size_t count = std::min<size_t>(built.size(), 99);
        const size_t prefix = s.championship ? count : 0;
        if (s.championship) {
            std::snprintf(code, sizeof code, "%s_%02zu00", s.series.c_str(), count);
            if (source_event && source_event->championship) {
                Bytes title = original_row(entry->original);
                // A championship has a row of its own, distinct from round one.
                overlay_race(title, built.front(), *entry, std::nullopt);
                Pool title_pool = pools.front();
                if (field_pool.bytes.empty())
                    if (auto f = db.race_file(*races->id(entry->original))) title_pool.bytes = std::move(*f);
                add(code, title, title_pool, def->races.front(), 0);
            } else add(code, built.front(), pools.front(), def->races.front(), 0);
            s.item = code;
        }
        for (size_t k = 0; k < count; ++k) {
            std::snprintf(code, sizeof code, "%s_%02zu%02zu", s.series.c_str(), prefix, k + 1);
            add(code, built[k], pools[k], def->races[k], k);
            s.races.push_back(code);
        }
        if (!s.championship) {
            std::snprintf(code, sizeof code, "%s_0000", s.series.c_str());
            s.item = count > 1 ? std::string(code) : s.races.front();
        }
        if (entry) s.item = entry->item;
        codes.emplace(s.series, file);
        if (!title_name.empty()) title_names.emplace(title_name, file);
        out.series_.push_back(std::move(s));
        out.statuses_.push_back(std::move(st));
    }
    return out;
}

void ModEvents::extend(const std::string& table, Table& t) const {
    const auto* src = table == "RACE"            ? &rows_
                      : table == "ALLOW_ENTRY"   ? &allow_rows_
                      : table == "ENEMY_CARS"    ? &enemy_rows_
                      : table == "DEFAULT_PARTS" ? &parts_rows_
                                                 : nullptr;
    if (!src || src->empty()) return;
    std::vector<std::pair<u32, Bytes>> add;
    for (const auto& [id, row] : *src)
        if (row.size() == t.row_size() && t.row(id).empty()) add.emplace_back(id, row);
    if (!add.empty()) t.add_rows(std::move(add));
}

void ModEvents::extend(const std::string& table, Labels& l) const {
    const auto* src = table == "RACE" ? &labels_ : table == "ENEMY_CARS" ? &enemy_labels_ : table == "DEFAULT_PARTS" ? &parts_labels_ : nullptr;
    if (!src) return;
    for (const auto& [label, id] : *src)
        if (!l.id(label) && !l.label(id)) l.entries.emplace_back(label, id);
}

// Both the menu and the race can build their database before the app has loaded the
// paint packs. Resolve a reference when the pool is drawn, with the actual model.
bool ModEvents::adds_opponent(const std::string& label) const {
    return std::any_of(enemy_labels_.begin(), enemy_labels_.end(), [&](const auto& entry) { return entry.first == label; });
}

int ModEvents::opponent_paint(u32 row, u32 place, const std::string& car, int fallback) const {
    const auto it = liveries_.find({row, place});
    if (it == liveries_.end() || car != it->second.car) return fallback;
    const int pick = it->second.pick();
    return pick < 0 ? fallback : pick;
}

std::optional<Bytes> ModEvents::race_file(u32 race_row) const {
    const auto it = pools_.find(race_row);
    if (it == pools_.end()) return std::nullopt;
    return it->second;
}

const ModEventSeries* ModEvents::series_of(const std::string& code) const {
    for (const ModEventSeries& s : series_)
        if (code == s.item || (code.size() == s.series.size() + 5 && code.compare(0, s.series.size(), s.series) == 0 && code[s.series.size()] == '_'))
            return &s;
    return nullptr;
}

const ModRaceRules* ModEvents::rules(const std::string& race) const {
    const auto it = rules_.find(race);
    return it == rules_.end() ? nullptr : &it->second;
}

std::optional<ModPicture> ModEvents::picture(std::string_view path) const {
    while (!path.empty() && path.front() == '/') path.remove_prefix(1);
    for (const ModEventSeries& s : series_) {
        if (path == "piece/event_flyer/" + s.series + ".img" || path == "piece/event_flyer/ts_" + s.series + ".img")
            return ModPicture{s.flyer_disc, s.picture};
        if (!s.icon.empty() || !s.original.empty())
            for (const std::string prefix : {"image/gtmode/event/ticket/", "image/gtmode/event/ticket/ts_"})
                if (path == prefix + s.series + ".png") return ModPicture{s.original.empty() ? "" : prefix + s.original + ".png", s.icon};
    }
    return std::nullopt;
}

const char* mod_event_league(ModEventHall h) {
    return halls[size_t(h)].league;
}

std::string mod_event_destination(const std::string& league, const std::string& maker) {
    const auto h = mod_event_hall(league);
    return h == ModEventHall::Dealer ? "One-make: " + (maker.empty() ? dealer_key(league) : maker) : halls[size_t(h)].title;
}

std::string mod_event_dealer(const std::string& league) {
    return mod_event_hall(league) == ModEventHall::Dealer ? dealer_key(league) : std::string();
}

std::string mod_event_list(const std::string& league) {
    const auto h = mod_event_hall(league);
    return h == ModEventHall::Dealer ? dealer_key(league) + "Events" : halls[size_t(h)].list;
}

std::string mod_event_id(const std::string& title) {
    std::string id;
    for (char c : title) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x80 && std::isalnum(u)) id += char(std::tolower(u));
        else if (!id.empty() && id.back() != '_') id += '_';
    }
    if (id.size() > 32) id.resize(32);
    while (!id.empty() && id.back() == '_') id.pop_back();
    return id.empty() ? "event" : id;
}

const std::vector<ModTuneCategory>& mod_tune_categories() {
    static const std::vector<ModTuneCategory> cats = [] {
        // The shops' categories (a part type each; the tires' front and rear as one), in the order the reader's table has them.
        static const std::pair<int, const char*> kNames[] = {
            {1, "Brakes"}, {2, "Brake controller"}, {3, "Suspension"}, {4, "ASM"}, {5, "Traction control"},
            {8, "Weight reduction"}, {11, "Transmission"}, {13, "NA tuning"}, {14, "Turbo kit"}, {15, "Port polishing"},
            {16, "Engine balancing"}, {17, "Displacement"}, {18, "Computer"}, {19, "Intercooler"}, {20, "Muffler"},
            {21, "Clutch"}, {22, "Flywheel"}, {23, "Propeller shaft"}, {24, "Limited slip"}, {25, "Tires"}};
        static const char* const kTires[] = {"Comfort N1", "Comfort N2", "Comfort N3", "Sports S1", "Sports S2", "Sports S3",
                                             "Racing R1", "Racing R2", "Racing R3", "Racing R4", "Racing R5", "Dirt", "Snow"};
        static const std::pair<const char*, const char*> kStages[] = {
            {"on", "Fitted"}, {"racing", "Racing"}, {"sports", "Sports"}, {"semi_racing", "Semi-racing"}, {"close", "Close"},
            {"super_close", "Super close"}, {"variable", "Full custom"}, {"racing_big", "Racing"}, {"high", "Single"},
            {"twin", "Twin"}, {"triple", "Triple"}, {"light", "Lightweight"}, {"cr_mo", "Cr-Mo"}, {"light_cr_mo", "Lightweight Cr-Mo"},
            {"1", "1-way"}, {"15", "1.5-way"}, {"2", "2-way"}};
        std::vector<ModTuneCategory> out;
        for (const auto& [type, name] : kNames) {
            ModTuneCategory c{name, {}};
            for (const TunePart& p : kTuneParts) {
                if (p.type != type) continue;
                const std::string item = p.item, rest = item.substr(item.find('_') + 1);
                std::string stage;
                if (type == 25) {
                    if (rest.size() != 2 && rest != "snow" && rest != "dirt") continue; // (GT3 Revisited's grade names: read, not offered)
                    stage = kTires[p.category];
                } else if (type == 8 || type == 13 || type == 14) {
                    stage = "Stage " + rest;
                } else {
                    for (const auto& [k, v] : kStages)
                        if (rest == k) stage = v;
                }
                c.items.emplace_back(item, stage.empty() ? rest : stage);
            }
            if (type == 25) // (the grades in order: Comfort N1 .. Racing R5, dirt, snow)
                std::stable_sort(c.items.begin(), c.items.end(), [](const auto& a, const auto& b) {
                    const auto at = [](const std::string& s) { return size_t(std::find(std::begin(kTires), std::end(kTires), s) - std::begin(kTires)); };
                    return at(a.second) < at(b.second);
                });
            out.push_back(std::move(c));
        }
        return out;
    }();
    return cats;
}

bool mod_tune_item_fits(SpecDb& db, const std::string& car, const std::string& item) {
    const TunePart* p = tune_part(item);
    const Labels* cars = db.labels("GENERIC_CAR");
    const std::optional<u32> id = cars ? cars->id(car) : std::nullopt;
    if (!p || !id) return false;
    const std::optional<Bytes> fits = db.car_file(*id);
    for (int type = p->type; type <= (p->type == 25 ? 26 : p->type); ++type)
        if (!fitting_part(fits, type, p->category)) return false;
    return true;
}

std::optional<Bytes> mod_event_picture(ByteSpan png, int w, int h, std::string* error) {
    gt3r::PngImage src;
    try {
        src = gt3r::decode_png(png, 8192);
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return std::nullopt;
    }
    if (src.width < 16 || src.height < 16) {
        if (error) *error = "too small";
        return std::nullopt;
    }
    std::vector<u32> out(size_t(w) * size_t(h));
    const double sa = double(src.width) / double(src.height), da = double(w) / double(h);
    double cw = src.width, ch = src.height;
    if (sa > da) cw = ch * da;
    else ch = cw / da;
    const double x0 = (src.width - cw) * 0.5, y0 = (src.height - ch) * 0.5, sx = cw / w, sy = ch / h;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) { // (box filtered)
            const int ax = int(x0 + x * sx), bx = std::max(ax + 1, int(x0 + (x + 1) * sx));
            const int ay = int(y0 + y * sy), by = std::max(ay + 1, int(y0 + (y + 1) * sy));
            u32 sum[4] = {0, 0, 0, 0}, n = 0;
            for (int yy = ay; yy < by && yy < int(src.height); ++yy)
                for (int xx = ax; xx < bx && xx < int(src.width); ++xx) {
                    const u32 px = src.rgba[size_t(yy) * src.width + size_t(xx)];
                    for (int c = 0; c < 4; ++c) sum[c] += (px >> (8 * c)) & 0xFF;
                    ++n;
                }
            u32 px = 0;
            for (int c = 0; c < 4; ++c) px |= (n ? sum[c] / n : 0) << (8 * c);
            out[size_t(y) * size_t(w) + size_t(x)] = px;
        }
    return gt3r::encode_png(u32(w), u32(h), out);
}

std::vector<std::string> mod_event_prize_paints(std::string_view ini) {
    std::vector<std::string> out;
    gt3r::IniDocument doc = gt3r::IniDocument::parse(ini);
    doc.drop_value_comments();
    const std::string cars = doc.get("event", "prize_cars").value_or("");
    for (std::string_view part : gt3r::split(cars, ',')) {
        const std::vector<std::string_view> f = gt3r::split(gt3r::trim(part), ':');
        if (f.empty() || gt3r::trim(f[0]).empty()) continue;
        std::string name = f.size() > 1 ? std::string(gt3r::trim(f[1])) : std::string();
        if (name.find_first_not_of("+-0123456789") == std::string::npos) name.clear();
        out.push_back(std::move(name));
    }
    return out;
}

std::string mod_event_text(EventDefinition def, const PaintName& name) {
    if (name)
        for (gt3r::data::ModEventPrize& p : def.prize_cars)
            if (const std::string n = p.paint >= 0 ? name(p.car, p.paint) : std::string(); !n.empty()) p.car += ":" + n, p.paint = -1;
    return format_event(def);
}

Bytes mod_event_zip(EventDefinition def, const std::string& id, const std::optional<Bytes>& picture,
                    const std::optional<Bytes>& icon, const PaintName& name) {
    std::vector<std::pair<std::string, Bytes>> files;
    const auto text = [](const std::string& s) { return Bytes(s.begin(), s.end()); };
    def.picture = picture ? "pictures/" + id + ".png" : std::string();
    def.icon = icon ? "pictures/" + id + "_icon.png" : std::string();
    if (picture) files.emplace_back(id + "/" + def.picture, *picture);
    if (icon) files.emplace_back(id + "/" + def.icon, *icon);
    std::string mod = "[mod]\nname = " + (def.title.empty() ? id : def.title) + "\n";
    if (!def.description.empty()) mod += "description = " + def.description + "\n";
    files.emplace_back(id + "/mod.ini", text(mod));
    files.emplace_back(id + "/events/" + id + ".ini", text(mod_event_text(def, name)));
    return gt3r::write_zip(files);
}

std::vector<EventDefinition> read_mod_event_folder(const std::string& dir, std::vector<std::string>* failed, const PaintNamed& named) {
    std::vector<EventDefinition> out;
    for (const gt3r::HostDirEntry& e : gt3r::host_dir_entries(dir + "/events")) {
        const std::string& name = e.name;
        if (e.dir || name.size() < 5) continue;
        std::string ext = name.substr(name.size() - 4);
        for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (ext != ".ini") continue;
        const std::optional<Bytes> b = gt3r::read_host_file(dir + "/events/" + name);
        if (!b) continue;
        std::string error;
        std::optional<EventDefinition> def = parse_event(
            std::string_view(reinterpret_cast<const char*>(b->data()), b->size()), name.substr(0, name.size() - 4), &error);
        if (def && named) {
            const std::vector<std::string> names = mod_event_prize_paints(std::string_view(reinterpret_cast<const char*>(b->data()), b->size()));
            for (size_t i = 0; i < std::min(names.size(), def->prize_cars.size()); ++i)
                if (!names[i].empty()) def->prize_cars[i].paint = named(def->prize_cars[i].car, names[i]);
        }
        if (def && !def->game.empty() && def->game != "gt4") continue;
        if (def) out.push_back(std::move(*def));
        else if (failed) failed->push_back(name + ": " + error);
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.title < b.title; });
    return out;
}

} // namespace gt4r::db
