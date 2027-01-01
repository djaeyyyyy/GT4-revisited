#pragma once
#include "gt4r/campaign/authoring.h"

namespace gt4r::campaign {

// A disc placement stores its own round order and only the changed fields.
// Keep the display baseline aligned as the author moves the rounds.
struct EventEdit {
    std::shared_ptr<Draft> draft;
    std::string id, hall, placement, definition;
    std::string original; // disc event code for the editor's artwork preview
    int order = 0;
    bool create = false;
    std::vector<std::string> rounds;
    db::EventDefinition opened;
    bool disc_source = false;
    std::vector<std::string> initial_rounds;
    gt3r::data::ModEventRace new_race;
    bool can_restructure() const { return !reference() || disc_source; }
    void add_round(db::EventDefinition& event, gt3r::data::ModEventRace race);
    void remove_round(db::EventDefinition& event, size_t index);
    void move_round(db::EventDefinition& event, size_t index, size_t to);
    void set_championship(db::EventDefinition& event, bool championship);
    bool reference() const { return definition.empty(); }

    static EventEdit existing(const std::shared_ptr<Draft>& draft, const Event& entry, const Resolved& campaign,
                              db::SpecDb& db, bool edit_definition);
    static EventEdit fresh(const std::shared_ptr<Draft>& draft, std::string hall, int order);
    bool save(db::EventDefinition event, const std::optional<Bytes>& banner, const std::optional<Bytes>& ticket, std::string& error) const;
};

// Use canonical input and compare formatted values so the defaults filled
// in by the ordinary event loader never turn into explicit overrides.
gt3r::IniDocument changed_fields(gt3r::IniDocument placement, const EventEdit& edit, const db::EventDefinition& event);
std::string unique_id(const Draft& draft, const std::string& folder, const std::string& suggested);

} // namespace gt4r::campaign
