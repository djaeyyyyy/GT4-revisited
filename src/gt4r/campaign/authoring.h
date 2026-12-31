#pragma once

#include "gt4r/campaign/campaign.h"

namespace gt4r::campaign {

enum class Template { Disc, Empty, Campaign };

// A new mod, created under mods_dir. The manifest is published last. These
// helpers only write INI references and author-owned definitions and pictures.
std::optional<Manifest> create(const std::string& mods_dir, const std::string& id, const std::string& name,
                               const Catalog& catalog, Template kind, const Resolved* parent, std::string& error);
std::string event_reference(const std::string& id, const std::string& source, const std::string& hall, int order);
std::string dealer_reference(const std::string& id, const std::string& source, const std::string& maker, const std::string& page);
// Keep additions and removals relative to the source inventory. Only a
// custom counter or a deliberate reorder needs an explicit list of cars.
void set_stock(gt3r::IniDocument& doc, const Dealer& before, const std::vector<std::string>& cars);
void clear_pool_paints(gt3r::IniDocument& doc, const std::string& pool);
// nullptr restores the source. An explicitly empty gate clears its conditions.
void set_gate(gt3r::IniDocument& doc, const std::string& section, const Gate* gate);
std::string percentage(int permille);
Bytes export_zip(const Resolved& campaign, std::string& error);

// Edits are relative to a single campaign. A multi-file edit has one undo.
class Draft {
public:
    explicit Draft(Manifest m) : manifest(std::move(m)) {}
    Manifest manifest;
    using Edit = std::map<std::string, std::optional<std::string>>;
    bool apply(const Edit& edit, std::string& error);
    // After resolving an edit, link newly referenced packs as part of
    // that edit's undo. Never rewrite a manifest on opening a draft.
    bool link_mods(const Resolved& campaign, std::string& error, bool requested = false);
    bool undo(std::string& error);
    bool can_undo() const { return !undo_.empty(); }
    gt3r::IniDocument open(const std::string& path) const;
    bool put(const std::string& path, const gt3r::IniDocument& ini, std::string& error) { return apply({{path, ini.serialize()}}, error); }
    bool remove(const std::string& path, std::string& error) { return apply({{path, std::nullopt}}, error); }
private:
    bool write(const Edit& edit, Edit& before, std::string& error);
    std::vector<Edit> undo_;
    bool link_after_edit_ = false;
};

// No links out of the mod and no absolute paths, including for imported art.
bool in_package(const std::string& root, const std::string& relative);
bool put_text(const std::string& path, const std::string& text);

} // namespace gt4r::campaign
