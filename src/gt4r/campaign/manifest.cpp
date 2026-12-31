#include "gt4r/campaign/campaign.h"
#include "gt4r/campaign/authoring.h"

#include "base/sha256.h"
#include "gt4r/save/host_files.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <charconv>
#include <cctype>

namespace gt4r::campaign {

std::string hash_text(std::string_view text) {
    return gt3r::sha256_hex(ByteSpan(reinterpret_cast<const u8*>(text.data()), text.size()));
}

bool valid_id(std::string_view s) {
    return !s.empty() && s.size() <= 96 && s.front() != '.' && s.back() != '.' && s.find("..") == s.npos &&
           s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.-") == s.npos;
}

bool relative_asset(std::string_view path) {
    if (path.empty() || path.find_first_of(":\\\r\n") != path.npos || path.find('\0') != path.npos) return false;
    for (auto name : gt3r::split(path, '/'))
        if (name.empty() || name == "." || name == ".." || name.back() == '.' || gt3r::trim(name) != name) return false;
    return path.front() != '/' && path.back() != '/';
}

std::vector<std::string> values(std::string_view text) {
    std::vector<std::string> out;
    for (auto value : gt3r::split(text, ','))
        if (!gt3r::trim(value).empty()) out.emplace_back(gt3r::trim(value));
    return out;
}

std::string join(const std::vector<std::string>& items, std::string_view separator) {
    std::string s;
    for (const auto& item : items) {
        if (!s.empty()) s += separator;
        s += item;
    }
    return s;
}

std::string Notice::text() const {
    return (file.empty() ? "" : file + "  ") + (field.empty() ? "" : field + "  ") + message;
}

bool Manifest::valid_targets() const {
    const auto bad_disc = [](const std::string& key) {
        const auto at = key.find('@');
        return !valid_id(gt3r::to_lower(key.substr(0, at))) || (at != key.npos && !valid_id(gt3r::to_lower(key.substr(at + 1))));
    };
    return !discs.empty() && std::none_of(discs.begin(), discs.end(), bad_disc);
}

bool Manifest::matches(const DiscInfo& disc) const {
    if (disc.game != Game::GT4 || disc.key.empty() || !valid_targets()) return false;
    for (const auto& key : discs) {
        const auto at = key.find('@');
        if (gt3r::to_lower(key.substr(0, at)) == gt3r::to_lower(disc.key) &&
            (at == key.npos || (at + 1 < key.size() && key.substr(at + 1) == disc.version))) return true;
    }
    return false;
}

std::string Manifest::requirement() const {
    std::vector<std::string> needs = discs;
    needs.insert(needs.end(), mods.begin(), mods.end());
    needs.insert(needs.end(), parents.begin(), parents.end());
    needs.insert(needs.end(), liveries.begin(), liveries.end());
    return join(needs);
}

Manifest read_manifest(const std::string& root, const gt3r::ModInfo& mod, const DiscInfo& disc) {
    Manifest m;
    m.root = root, m.mod = mod.id, m.mod_root = mod.root, m.enabled = mod.enabled;
    auto ini = in_package(root, "campaign.ini") ? gt3r::IniDocument::load(root + "/campaign.ini") : std::nullopt;
    if (!ini) {
        m.problem = "Could not read campaign.ini";
        return m;
    }
    ini->drop_value_comments();
    const auto get = [&](const char* k, const std::string& fallback = {}) { return ini->get("campaign", k).value_or(fallback); };
    m.id = get("id"), m.name = get("name", m.id), m.description = get("description", mod.description);
    m.version = get("version", mod.version), m.author = get("author", mod.author);
    m.discs = values(get("discs")), m.mods = values(get("requires_mods")), m.parents = values(get("requires_campaigns"));
    m.liveries = values(get("requires_liveries"));
    const auto v = get("save_version", "1");
    const auto end = v.data() + v.size();
    const auto parsed = std::from_chars(v.data(), end, m.save_version);
    if (get("format") != "1") m.problem = "campaign.ini needs format = 1";
    else if (!valid_id(m.id)) m.problem = "campaign.ini needs a safe lower-case id";
    else if (m.name.empty()) m.problem = "campaign.ini needs a name";
    else if (parsed.ec != std::errc{} || parsed.ptr != end || m.save_version < 1) m.problem = "Invalid save_version";
    else if (!m.valid_targets())
        m.problem = "campaign.ini needs exact disc keys with optional @revision";
    else if (!m.matches(disc)) m.problem = "Requires " + join(m.discs, " or ") + ". Open disc is " + disc.key + " " + disc.version;
    else if (!mod.enabled || !mod.for_disc) m.problem = "Enable " + mod.id + " for this disc in Mods";
    return m;
}

std::vector<Manifest> discover(const std::vector<gt3r::ModInfo>& mods, const DiscInfo& disc) {
    std::vector<Manifest> out;
    std::map<std::string, size_t> ids;
    for (const auto& mod : mods) {
        const auto base = mod.root + "/campaigns";
        if (!in_package(mod.root, "campaigns")) continue;
        for (const auto& entry : host::entries(base)) {
            if (!entry.dir || !in_package(base, entry.name)) continue;
            const auto root = base + "/" + entry.name;
            if (!host::is_file(root + "/campaign.ini")) continue;
            auto m = read_manifest(root, mod, disc);
            if (m.name.empty()) m.name = entry.name;
            if (m.problem.empty()) {
                auto [it, inserted] = ids.emplace(m.id, out.size());
                if (!inserted) out[it->second].problem = m.problem = "Duplicate campaign id " + m.id;
            }
            out.push_back(std::move(m));
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    return out;
}

bool Event::overrides(const std::string& section, const std::string& key) const {
    return changes.get(section, key).has_value();
}

bool Event::sets(const std::string& section, const std::string& key) const {
    return overrides(section, key) || defaults.get(section, key).has_value();
}

std::string Event::title(const Catalog& catalog) const {
    if (!def.title.empty()) return def.title;
    if (const auto* e = catalog.event(original)) return e->title;
    return id;
}

const Event* Resolved::event(const std::string& id) const {
    for (const auto& e : events)
        if (e.id == id) return &e;
    return nullptr;
}

const Event* Resolved::by_code(const std::string& code) const {
    for (const auto& e : events) {
        if (e.item == code) return &e;
        for (const auto& r : e.rounds)
            if (r.code == code) return &e;
    }
    return nullptr;
}

const Event* Resolved::automatic_picture(std::string_view path) const {
    while (path.starts_with('/')) path.remove_prefix(1);
    constexpr std::string_view ticket = "image/gtmode/event/ticket/", flyer = "piece/event_flyer/";
    const bool icon = path.starts_with(ticket) && path.ends_with(".png");
    if (!icon && !(path.starts_with(flyer) && path.ends_with(".img"))) return nullptr;
    path.remove_prefix(icon ? ticket.size() : flyer.size());
    path.remove_suffix(4);
    if (path.starts_with("ts_")) path.remove_prefix(3);
    for (const auto& e : events)
        if (!e.from_disc() && e.series == path && (icon ? e.def.icon : e.def.picture).empty()) return &e;
    return nullptr;
}

const Dealer* Resolved::dealer(const std::string& id) const {
    for (const auto& d : dealers)
        if (d.id == id) return &d;
    return nullptr;
}

// Two dealer tickets can lead to the very same race on the disc. Once
// one is edited it must have independent wins and claims, even if the
// other ticket still uses the original script code.
const std::string& Resolved::record_owner(const Event& e) const {
    if (e.uses_original_codes() && e.id != e.original) {
        const auto* main = event(e.original);
        if (!main || main->item == e.item) return e.original;
    }
    return e.id;
}

std::string Resolved::record(const std::string& code) const {
    auto it = records.find(code);
    if (it == records.end() && code.size() > 2 && (code.starts_with("jp") || (catalog && code.starts_with(catalog->disc.region))))
        it = records.find(code.substr(2));
    return it == records.end() ? code : it->second;
}

bool Resolved::playable() const { return error().empty(); }

std::string Resolved::error() const {
    if (!manifest.problem.empty()) return manifest.problem;
    for (const auto& notice : notices)
        if (!notice.warning) return notice.text();
    return {};
}

} // namespace gt4r::campaign
