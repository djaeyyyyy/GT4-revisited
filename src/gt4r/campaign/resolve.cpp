#include "gt4r/campaign/resolve_internal.h"
#include "gt4r/campaign/authoring.h"
#include "gt4r/campaign/progress.h"

#include "gt4r/formats/db/specdb.h"
#include "gt4r/formats/db/mod_makers.h"
#include "gt4r/save/host_files.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <charconv>

namespace gt4r::campaign {
namespace detail {

std::string get(const Ini& ini, const std::string& section, const std::string& key, const std::string& fallback) {
    return ini.get(section, key).value_or(fallback);
}

void merge(Ini& dest, const Ini& from) {
    for (const auto& s : from.sections())
        for (const auto& [k, v] : s.entries) dest.set(s.name, k, v);
}

std::pair<std::string, std::string> parts(const std::string& value, char separator) {
    const auto sep = value.find(separator);
    return {value.substr(0, sep), sep == value.npos ? "" : value.substr(sep + 1)};
}

void Resolver::issue(const std::string& field, const std::string& message, bool warning) {
    out.notices.push_back({path, field, message, warning});
}

std::optional<Ini> Resolver::read(const std::string& relative, const std::string& root) {
    const auto& dir = root.empty() ? out.manifest.root : root;
    const auto text = in_package(dir, relative) ? host::read_text(dir + "/" + relative) : std::nullopt;
    if (!text) {
        issue(relative, "Missing or unsafe file");
        return {};
    }
    // IniDocument is deliberately permissive for legacy settings. A
    // malformed line in a campaign could silently remove an unlock.
    const auto saved = path;
    path = relative;
    size_t line = 0;
    for (auto s : gt3r::split(*text, '\n')) {
        ++line;
        s = gt3r::trim(s);
        if (s.empty() || s.front() == ';' || s.front() == '#') continue;
        const auto end = s.find(']');
        const auto rest = end != s.npos ? gt3r::trim(s.substr(end + 1)) : s;
        const bool section = s.front() == '[' && end != s.npos && !gt3r::trim(s.substr(1, end - 1)).empty() &&
                             (rest.empty() || rest.front() == ';' || rest.front() == '#');
        const auto eq = s.find('=');
        const bool field = s.front() != '[' && eq != s.npos && !gt3r::trim(s.substr(0, eq)).empty();
        if ((!section && !field) || s.find('\0') != s.npos)
            issue("line " + std::to_string(line), "Expected a section or key = value");
    }
    auto ini = Ini::parse(*text);
    ini.drop_value_comments();
    for (const auto& section : ini.sections()) {
        std::set<std::string> keys;
        for (const auto& [k, v] : section.entries)
            if (!keys.insert(k).second) issue("[" + section.name + "] " + k, "Duplicate field");
    }
    schema(ini, relative, !root.empty());
    path = saved;
    signature += relative + "/" + hash_text(ini.serialize());
    return ini;
}

std::vector<std::string> Resolver::files(const std::string& dir) {
    std::vector<std::string> out_paths;
    if (in_package(out.manifest.root, dir))
        for (const auto& f : host::entries(out.manifest.root + "/" + dir))
            if (!f.dir && !f.name.starts_with(".") && gt3r::to_lower(f.name).ends_with(".ini")) out_paths.push_back(dir + "/" + f.name);
    std::sort(out_paths.begin(), out_paths.end());
    return out_paths;
}

const gt3r::ModInfo* Resolver::mod(const std::string& id) {
    for (const auto& m : mods)
        if (m.id == id && m.active()) return &m;
    issue("requires_mods", "Install and enable " + id + " for this disc");
    return nullptr;
}

const Resolved* Resolver::parent(const std::string& id) {
    const auto it = parents.find(id);
    if (it != parents.end() && it->second->playable()) return it->second.get();
    issue("source", "Missing campaign " + id + ". Declare it in requires_campaigns and enable it.");
    return nullptr;
}

bool Resolver::label(const std::string& table, const std::string& id) const {
    const auto* labels = db.labels(table);
    return labels && labels->id(id).has_value();
}

void Resolver::provider(const std::string& pack, const std::string& field) {
    if (pack.empty() || out.providers.count(pack)) return;
    if (out.undeclared.insert(pack).second) issue(field, "Declare " + pack + " in requires_mods");
}

bool Resolver::maker(const std::string& id, const std::string& field) {
    if (const auto* m = db.mod_makers().by_key(id)) {
        provider(m->mod, field);
        return true;
    }
    if (std::any_of(out.catalog->stock.begin(), out.catalog->stock.end(), [&](const auto& list) { return list.maker == id; }) ||
        out.catalog->hall("dealer:" + id)) return true;
    issue(field, "Unknown dealer " + id);
    return false;
}

bool Resolver::car(const std::string& id, const std::string& field) {
    if (label("GENERIC_CAR", id)) {
        if (const auto* c = db.mod_cars().def(id)) provider(c->mod, field);
        return true;
    }
    issue(field, "Missing car " + id);
    return false;
}

int Resolver::number(const std::string& value, const std::string& field, int lo, int hi) {
    int n = 0;
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, n);
    if (parsed.ec == std::errc{} && parsed.ptr == end && n >= lo && n <= hi) return n;
    issue(field, "Expected " + std::to_string(lo) + " to " + std::to_string(hi) + ", got '" + value + "'");
    return lo;
}

bool Resolver::flag(const std::string& value, const std::string& field) {
    const auto s = gt3r::to_lower(value);
    if (s == "yes" || s == "true" || s == "1" || s == "on") return true;
    if (s != "no" && s != "false" && s != "0" && s != "off") issue(field, "Expected yes or no, got '" + value + "'");
    return false;
}

void Resolver::build() {
    const auto& m = out.manifest;
    path = "campaign.ini";
    if (!read(path)) return;
    signature += out.catalog->disc.key + "@" + out.catalog->disc.version + "/" + out.catalog->disc.digest;
    out.providers.insert(m.mods.begin(), m.mods.end());
    for (const auto& [id, p] : parents) out.providers.insert(p->providers.begin(), p->providers.end());
    for (const auto& id : m.mods)
        if (const auto* pack = mod(id)) signature += "/" + id + "@" + pack->version;
    for (const auto& id : m.liveries) {
        bool found = false;
        for (const auto& [car, name] : out.catalog->cars)
            if (db::EventPaint{car, id}.pick() >= 0) {
                found = true;
                break;
            }
        if (!found)
            for (const auto& entry : db.cars())
                if (db::EventPaint{entry.label, id}.pick() >= 0) {
                    found = true;
                    break;
                }
        if (!found) issue("requires_liveries", "Install livery " + id);
    }
    for (const auto& [id, p] : parents) signature += "/" + id + "@" + p->fingerprint;
    // The race settings for every event come before the events that take them.
    path = "progression.ini";
    const Ini progression = host::exists(m.root + "/" + path) ? read(path).value_or(Ini{}) : Ini{};
    race_defaults(progression);
    for (const auto& name : files("events")) {
        path = name;
        if (const auto ini = read(path)) event(*ini);
    }
    for (const auto& e : out.events) {
        const auto& owner = out.record_owner(e);
        if (e.def.championship) out.records[e.item] = "title:" + owner;
        for (const auto& r : e.rounds) out.records[r.code] = "round:" + owner + "/" + r.id;
    }
    std::map<std::string, size_t> order;
    for (const auto& h : out.catalog->halls) order[h.id] = order.size();
    std::sort(out.events.begin(), out.events.end(), [&](const Event& a, const Event& b) {
        auto rank = [&](const auto& e) { return std::tuple{order.count(e.hall) ? order.at(e.hall) : order.size(), e.hall, e.order, e.id}; };
        return rank(a) < rank(b);
    });
    for (const auto& name : files("dealers")) {
        path = name;
        if (const auto ini = read(path)) dealer(*ini);
    }
    path = "progression.ini";
    rules(progression);
    std::set<int> weeks;
    for (const auto& name : files("used")) {
        path = name;
        const int week = number(path.substr(5, path.size() - 9), "week", 0, 99);
        if (!weeks.insert(week).second) issue("week", "Duplicate week " + std::to_string(week));
        if (const auto ini = read(path)) used(*ini, week);
    }
    check_progression(out);
    out.fingerprint = hash_text(signature);
}

} // namespace detail

std::shared_ptr<const Resolved> resolve(const Manifest& selected, std::shared_ptr<const Catalog> catalog,
                                        const std::vector<gt3r::ModInfo>& mods, db::SpecDb& db) {
    auto manifests = discover(mods, catalog->disc);
    std::set<std::string> stack;
    detail::Parents cache;
    const auto visit = [&](auto&& self, const Manifest& m) -> std::shared_ptr<const Resolved> {
        auto result = std::make_shared<Resolved>();
        result->manifest = m, result->catalog = catalog;
        if (!m.problem.empty()) return result;
        if (!m.enabled || !valid_id(m.id) || !m.matches(catalog->disc)) {
            result->manifest.problem = "Campaign " + m.id + " cannot be used on " + catalog->disc.key;
            return result;
        }
        if (stack.count(m.id) || stack.size() >= 32) {
            result->manifest.problem = "Campaign dependency cycle or excessive nesting at " + m.id;
            return result;
        }
        if (auto it = cache.find(m.id); it != cache.end()) return it->second;
        stack.insert(m.id);
        detail::Resolver r{*result, db, mods, {}, "campaign.ini", {}, {}};
        for (const auto& id : m.parents) {
            const auto it = std::find_if(manifests.begin(), manifests.end(), [&](const auto& p) { return p.id == id && p.problem.empty(); });
            if (it == manifests.end()) r.issue("requires_campaigns", "Install and enable compatible campaign " + id);
            else {
                auto p = self(self, *it);
                if (!p->playable()) r.issue("requires_campaigns", id + " - " + p->error());
                r.parents[id] = std::move(p);
            }
        }
        r.build();
        stack.erase(m.id);
        return cache[m.id] = std::move(result);
    };
    return visit(visit, selected);
}

} // namespace gt4r::campaign
