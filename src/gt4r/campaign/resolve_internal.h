#pragma once
#include "gt4r/campaign/campaign.h"

namespace gt4r::campaign::detail {

using Ini = gt3r::IniDocument;
using Parents = std::map<std::string, std::shared_ptr<const Resolved>>;

// One resolver per campaign. Nested references inherit values from complete,
// already-checked parents. No path in a reference is interpreted as a host path.
struct Resolver {
    Resolved& out;
    db::SpecDb& db;
    const std::vector<gt3r::ModInfo>& mods;
    Parents parents;
    std::string path, signature;

    std::map<std::string, int> paint_counts;
    void schema(const Ini& ini, const std::string& file, bool definition);
    void paint(const std::string& id, int color, const std::string& field);
    void issue(const std::string& field, const std::string& message, bool warning = false);
    std::optional<Ini> read(const std::string& relative, const std::string& root = {});
    std::vector<std::string> files(const std::string& dir);
    const gt3r::ModInfo* mod(const std::string& id);
    const Resolved* parent(const std::string& id);
    bool label(const std::string& table, const std::string& id) const;
    void provider(const std::string& pack, const std::string& field);
    bool maker(const std::string& id, const std::string& field);
    bool car(const std::string& id, const std::string& field);
    int number(const std::string& value, const std::string& field, int lo, int hi);
    bool flag(const std::string& value, const std::string& field);
    Gate gate(const Ini& ini, const std::string& section, const Gate& inherited = {});
    void event(const Ini& ini);
    void dealer(const Ini& ini);
    void used(const Ini& ini, int week);
    void rules(const Ini& ini);
    void race_defaults(const Ini& ini);
    void apply_race_defaults(Event& e, const DiscEvent* original, Ini& definition);
    void build();
};

std::string get(const Ini& ini, const std::string& section, const std::string& key, const std::string& fallback = {});
void merge(Ini& dest, const Ini& from);
std::pair<std::string, std::string> parts(const std::string& source, char sep = ':');

} // namespace gt4r::campaign::detail
