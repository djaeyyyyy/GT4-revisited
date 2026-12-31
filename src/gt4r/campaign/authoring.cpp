#include "gt4r/campaign/authoring.h"

#include "gt4r/save/host_files.h"
#include "formats/texture_pack.h"
#include "race/custom_paints.h"
#include "vfs/mod_archive.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <filesystem>
#include <utility>

namespace gt4r::campaign {

bool in_package(const std::string& root, const std::string& relative) {
    if (root.empty() || !relative_asset(relative)) return false;
    if (root.starts_with("content://")) return true; // the mobile document provider takes only child names
    std::string path = root;
    std::error_code ec;
    for (auto name : gt3r::split(relative, '/')) {
        path += "/" + std::string(name);
        if (std::filesystem::is_symlink(std::filesystem::path(std::u8string(path.begin(), path.end())), ec)) return false;
        if (ec && ec != std::errc::no_such_file_or_directory) return false;
    }
    return true;
}

bool put_text(const std::string& path, const std::string& text) {
    return host::write_safely(path, ByteSpan(reinterpret_cast<const u8*>(text.data()), text.size()));
}

std::string percentage(int permille) {
    return std::to_string(permille / 10) + (permille % 10 ? "." + std::to_string(permille % 10) : "");
}

void set_stock(gt3r::IniDocument& doc, const Dealer& before, const std::vector<std::string>& cars) {
    const auto contains = [&](const std::string& car) { return std::find(cars.begin(), cars.end(), car) != cars.end(); };
    std::erase_if(doc.sections(), [&](const auto& s) { return s.name.starts_with("offer:") && !contains(s.name.substr(6)); });

    std::vector<std::string> kept;
    auto add = values(doc.get("dealer", "add").value_or(""));
    auto remove = values(doc.get("dealer", "remove").value_or(""));
    for (const auto& offer : before.cars) {
        if (contains(offer.car)) kept.push_back(offer.car);
        else if (!std::erase(add, offer.car)) remove.push_back(offer.car);
    }
    if (!before.source.empty() && before.source != "none" && !doc.get("dealer", "cars") &&
        kept.size() <= cars.size() && std::equal(kept.begin(), kept.end(), cars.begin())) {
        // Reinstating an inherited car restores its original position and price.
        for (size_t i = kept.size(); i < cars.size(); ++i)
            if (!std::erase(remove, cars[i])) add.push_back(cars[i]);
        auto set = [&](const char* key, const auto& labels) {
            if (labels.empty()) doc.remove("dealer", key);
            else doc.set("dealer", key, join(labels));
        };
        set("add", add);
        set("remove", remove);
    } else {
        doc.remove("dealer", "add");
        doc.remove("dealer", "remove");
        doc.set("dealer", "cars", join(cars));
    }
}

void clear_pool_paints(gt3r::IniDocument& doc, const std::string& pool) {
    if (!doc.find("liveries")) return;
    auto& entries = doc.get_or_add("liveries").entries;
    std::erase_if(entries, [&](const auto& item) { return item.first.substr(0, item.first.rfind('.')) == pool; });
    if (entries.empty()) std::erase_if(doc.sections(), [](const auto& s) { return s.name == "liveries"; });
}

void set_gate(gt3r::IniDocument& doc, const std::string& section, const Gate* gate) {
    auto& entries = doc.get_or_add(section).entries;
    std::erase_if(entries, [](const auto& kv) { return kv.first == "require" || kv.first.starts_with("requires_"); });
    if (!gate) {
        if (entries.empty()) std::erase_if(doc.sections(), [&](const auto& s) { return s.name == section; });
        return;
    }
    doc.set(section, "require", gate->empty() ? "none" : gate->any ? "any" : "all");
    std::map<std::string, std::vector<std::string>> fields;
    for (const auto& goal : gate->conditions) {
        switch (goal.kind) {
        case Goal::Win: fields["win"].push_back(goal.id); break;
        case Goal::Hall: fields["hall"].push_back(goal.id + ":" + std::to_string(goal.count)); break;
        case Goal::License: fields["license"].push_back(goal.id); break;
        case Goal::Mission: fields["mission"].push_back(goal.id); break;
        case Goal::Completion: fields["completion"].push_back(percentage(goal.count)); break;
        }
    }
    for (const auto& [key, values] : fields) doc.set(section, "requires_" + key, join(values));
}

std::string event_reference(const std::string& id, const std::string& source, const std::string& hall, int order) {
    gt3r::IniDocument doc;
    doc.set("event", "id", id);
    doc.set("event", "source", source);
    doc.set("event", "hall", hall);
    doc.set("event", "order", std::to_string(order));
    return doc.serialize();
}

std::string dealer_reference(const std::string& id, const std::string& source, const std::string& maker, const std::string& page) {
    gt3r::IniDocument doc;
    doc.set("dealer", "id", id);
    doc.set("dealer", "maker", maker);
    doc.set("dealer", "page", page);
    if (!source.empty()) doc.set("dealer", "source", source);
    return doc.serialize();
}

std::optional<Manifest> create(const std::string& mods_dir, const std::string& id, const std::string& name,
                               const Catalog& catalog, Template kind, const Resolved* parent, std::string& error) {
    error.clear();
    if (!valid_id(id) || mods_dir.empty() || gt3r::trim(name).empty() || name.find_first_of("\r\n") != name.npos) {
        error = "Choose a name and a lower-case campaign ID.";
        return {};
    }
    if (catalog.disc.game != Game::GT4 || catalog.disc.key.empty()) {
        error = "Open the required GT Mode disc first.";
        return {};
    }
    if (kind == Template::Campaign && (!parent || !parent->playable() || id == parent->manifest.id || !parent->manifest.matches(catalog.disc))) {
        error = "Choose a working parent campaign and a new ID.";
        return {};
    }
    gt3r::ModInfo mod;
    mod.id = id, mod.name = name, mod.root = mods_dir + "/" + id;
    if (host::exists(mod.root) || !in_package(mods_dir, id)) {
        error = "A mod already uses " + id + ".";
        return {};
    }
    const auto root = mod.root + "/campaigns/" + id;
    auto fail = [&](const std::string& path) -> std::optional<Manifest> {
        error = "Could not create " + path;
        host::remove_all(mod.root);
        return {};
    };
    for (const auto* dir : {"events", "dealers", "definitions", "pictures", "used"})
        if (!host::make_dirs(root + "/" + dir)) return fail(dir);
    gt3r::IniDocument meta;
    meta.set("mod", "name", name);
    meta.set("mod", "version", "1.0");
    if (!put_text(mod.root + "/mod.ini", meta.serialize())) return fail("mod.ini");
    gt3r::IniDocument manifest, progression;
    manifest.set("campaign", "format", "1");
    manifest.set("campaign", "id", id);
    manifest.set("campaign", "name", name);
    manifest.set("campaign", "version", "1.0");
    manifest.set("campaign", "save_version", "1");
    manifest.set("campaign", "discs", catalog.disc.key);
    auto event = [&](const std::string& key, const std::string& src, const std::string& hall, int pos) {
        return valid_id(key) && put_text(root + "/events/" + key + ".ini", event_reference(key, src, hall, pos));
    };
    auto dealer = [&](const std::string& key, const std::string& src, const std::string& maker, const std::string& page) {
        return valid_id(key) && put_text(root + "/dealers/" + key + ".ini", dealer_reference(key, src, maker, page));
    };
    if (kind == Template::Disc) {
        std::map<std::string, int> order;
        for (const auto& e : catalog.events)
            if (!event(e.placement, "disc:" + e.code, e.hall, order[e.hall] += 10)) return fail(e.code);
        for (const auto& d : catalog.stock)
            if (!dealer(d.maker + "_" + d.page, "disc:" + d.id(), d.maker, d.page)) return fail(d.id());
        progression.set("progression", "preset", "disc");
    } else if (kind == Template::Campaign) {
        const std::string prefix = "campaign:" + parent->manifest.id;
        manifest.set("campaign", "requires_campaigns", parent->manifest.id);
        progression.set("progression", "source", prefix);
        for (const auto& e : parent->events)
            if (!event(e.id, prefix + "/" + e.id, e.hall, e.order)) return fail(e.id);
        for (const auto& d : parent->dealers)
            if (!dealer(d.id, prefix + "/" + d.id, d.maker, d.page)) return fail(d.id);
    } else {
        progression.set("progression", "preset", "open");
        progression.set("progression", "used", "none");
        progression.set("progression", "missions", "none");
        progression.set("progression", "licenses", "none");
    }
    if (!put_text(root + "/progression.ini", progression.serialize())) return fail("progression.ini");
    if (!put_text(root + "/campaign.ini", manifest.serialize())) return fail("campaign.ini");
    return read_manifest(root, mod, catalog.disc);
}

gt3r::IniDocument Draft::open(const std::string& path) const {
    if (!in_package(manifest.root, path)) return {};
    return gt3r::IniDocument::load(manifest.root + "/" + path).value_or(gt3r::IniDocument{});
}

bool Draft::write(const Edit& edit, Edit& before, std::string& error) {
    error.clear();
    const auto manifest_file = manifest.root + "/campaign.ini";
    auto meta = in_package(manifest.root, "campaign.ini") ? gt3r::IniDocument::load(manifest_file) : std::nullopt;
    if (meta) meta->drop_value_comments();
    if (!meta || meta->get("campaign", "id") != manifest.id) {
        error = "The campaign was removed or replaced. Reopen it from the campaign list.";
        return false;
    }
    auto save = [&](const std::string& path, const std::optional<std::string>& text) {
        const auto name = manifest.root + "/" + path;
        return text ? put_text(name, *text) : !host::exists(name) || host::remove(name);
    };
    for (const auto& [path, text] : edit) {
        if (!in_package(manifest.root, path) || (!path.ends_with(".ini") && !(path.starts_with("pictures/") && path.ends_with(".png")))) {
            error = "Invalid campaign file " + path;
            return false;
        }
        const auto name = manifest.root + "/" + path;
        before[path] = host::read_text(name);
        if (!before[path] && host::exists(name)) {
            error = "Could not read " + path;
            return false;
        }
    }
    for (const auto& [path, text] : edit) {
        if (path.find('/') != std::string::npos) host::make_dirs(manifest.root + "/" + path.substr(0, path.rfind('/')));
        if (!save(path, text)) {
            error = "Could not write " + path;
            for (const auto& [prior, old] : before) {
                if (prior == path) break;
                if (!save(prior, old)) error += ". Could not restore " + prior;
            }
            return false;
        }
    }
    return true;
}

bool Draft::apply(const Edit& edit, std::string& error) {
    Edit before;
    if (!write(edit, before, error)) return false;
    if (undo_.size() == 64) undo_.erase(undo_.begin());
    undo_.push_back(std::move(before));
    link_after_edit_ = !edit.empty() && !edit.count("campaign.ini");
    return true;
}

bool Draft::link_mods(const Resolved& campaign, std::string& error, bool requested) {
    const bool attach = std::exchange(link_after_edit_, false) && !undo_.empty();
    error.clear();
    if ((!attach && !requested) || campaign.undeclared.empty() || campaign.manifest.root != manifest.root) return false;
    auto dependencies = campaign.manifest.mods;
    dependencies.insert(dependencies.end(), campaign.undeclared.begin(), campaign.undeclared.end());
    auto doc = open("campaign.ini");
    doc.set("campaign", "requires_mods", join(dependencies));
    Edit edit{{"campaign.ini", doc.serialize()}};
    if (!attach) return apply(edit, error);
    Edit before;
    if (!write(edit, before, error)) return false;
    undo_.back().merge(before);
    return true;
}

bool Draft::undo(std::string& error) {
    Edit ignored;
    if (undo_.empty() || !write(undo_.back(), ignored, error)) return false;
    undo_.pop_back();
    link_after_edit_ = false;
    return true;
}

// Preserve only the designs referenced by this career and belonging to
// the exported mod itself. A pack installed under another ID stays a
// reference, even when the event using it belongs to this campaign.
static bool own_liveries(const Resolved& c, std::set<std::string>& paths, std::string& error) {
    const auto& m = c.manifest;
    std::set<std::string> ids(m.liveries.begin(), m.liveries.end());
    for (const auto& e : c.events)
        for (const auto& ref : e.def.liveries)
            if (ref.pick() >= 0) ids.insert(ref.id);
    for (const auto& id : ids) {
        if (!id.starts_with(m.id + "/")) continue;
        const auto name = id.substr(m.id.size() + 1);
        if (m.mod != m.id || !relative_asset(name) || name.find('/') != name.npos) {
            error = "Cannot package livery " + id + " under this campaign ID.";
            return false;
        }
        const auto dir = "liveries/" + name;
        const bool single = gt3r::to_lower(name).ends_with(".ini");
        const auto file = single ? dir : dir + "/livery.ini";
        const auto text = in_package(m.mod_root, file) ? host::read_text(m.mod_root + "/" + file) : std::nullopt;
        if (!text || !gt3r::race::parse_custom_paint(*text)) {
            error = "Could not package " + file + ". Check the livery and try again.";
            return false;
        }
        paths.insert(file);
        if (single) continue;
        // Use the loader's texture keys and precedence. Ignore source
        // projects, preview images and other files beside the design.
        std::set<u64> keys;
        for (const auto& [key, path] : gt3r::texture_pack::pictures_in(m.mod_root + "/" + dir))
            if (keys.insert(key).second) paths.insert(path.substr(m.mod_root.size() + 1));
    }
    return true;
}

Bytes export_zip(const Resolved& c, std::string& error) {
    error = c.error();
    if (!error.empty()) return {};
    const auto& m = c.manifest;
    const std::string prefix = m.id + "/campaigns/" + m.id + "/";
    gt3r::IniDocument mod;
    mod.set("mod", "name", m.name);
    for (const auto& [name, value] : {std::pair{"author", m.author}, {"description", m.description}, {"version", m.version}})
        if (!value.empty()) mod.set("mod", name, value);
    const auto ini = mod.serialize();
    std::vector<std::pair<std::string, Bytes>> files{{m.id + "/mod.ini", Bytes(ini.begin(), ini.end())}};
    auto add = [&](const std::string& root, const std::string& dest, const std::string& path) {
        auto bytes = in_package(root, path) ? host::read(root + "/" + path) : std::nullopt;
        if (!bytes) error = "Could not package " + path;
        else files.emplace_back(dest + path, std::move(*bytes));
    };
    // Only files reachable from this career belong in the published mod.
    // A draft can also hold unused events, replaced pictures and scratch work.
    std::set<std::string> paths{"campaign.ini"};
    if (host::exists(m.root + "/progression.ini")) paths.insert("progression.ini");
    for (const auto& e : c.events) {
        paths.insert(e.file);
        if (e.source.starts_with("local:")) paths.insert("definitions/" + e.source.substr(6) + ".ini");
        for (const auto* image : {&e.def.picture, &e.def.icon})
            if (image->starts_with(m.root + "/")) paths.insert(image->substr(m.root.size() + 1));
    }
    for (const auto& d : c.dealers) paths.insert(d.file);
    for (const auto& [week, w] : c.rules.weeks) if (!w.file.empty()) paths.insert(w.file);
    if (c.providers.count(m.id)) {
        error = "This campaign needs a mod with the same ID. Give the car, course or event pack its own ID before exporting.";
        return {};
    }
    for (const auto& path : paths) add(m.root, prefix, path);
    std::set<std::string> liveries;
    if (!own_liveries(c, liveries, error)) return {};
    for (const auto& path : liveries) add(m.mod_root, m.id + "/", path);
    if (!error.empty()) return {};
    auto zip = gt3r::write_zip(files);
    if (zip.empty()) error = "Could not create the campaign ZIP.";
    return zip;
}

} // namespace gt4r::campaign
