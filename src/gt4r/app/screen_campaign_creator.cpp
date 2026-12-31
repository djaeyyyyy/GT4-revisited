#include "gt4r/app/screen_campaign_creator.h"
#include "gt4r/app/campaign_creator.h"

#include "gt4r/formats/db/mod_events.h"
#include "gt4r/save/codec.h"
#include "gt4r/save/host_files.h"
#include "base/file.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <charconv>
#include <cctype>

namespace gt4r::campaign {

std::string credits(s64 value) {
    auto s = std::to_string(value);
    for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), ",");
    return s + " Cr.";
}

std::string display_name(std::string text) {
    std::replace(text.begin(), text.end(), '_', ' ');
    if (!text.empty()) text.front() = char(std::toupper((unsigned char)text.front()));
    return text;
}

void remove_section(Ini& ini, const std::string& section) {
    std::erase_if(ini.sections(), [&](const auto& s) { return s.name == section; });
}

Creator::Creator(App& app) : app_(app), catalog_(app.campaigns().catalog()) {
    if (!app.db()) throw FormatError("The car and race database could not be read.");
    reload();
    open(Page::List, "Campaign creator");
    if (installed_.empty()) new_campaign();
}

void Creator::say(std::string text, bool bad) {
    note_ = std::move(text), bad_ = bad;
}

const Ini& Creator::document(const std::string& path) {
    auto [it, fresh] = documents_.try_emplace(path);
    if (fresh) it->second = draft_->open(path);
    return it->second;
}

void Creator::reload() {
    documents_.clear();
    refresh_ = false;
    cars_ = CarCatalog::of(app_);
    if (mods_seen_ != app_.mods_generation() || makers_.empty()) {
        course_.reset();
        car_preview_.reset();
        makers_.clear();
        for (const auto& car : cars_->cars())
            if (!car.maker.empty()) makers_.try_emplace(car.maker_key, car.maker);
    }
    mods_seen_ = app_.mods_generation();
    installed_ = app_.campaigns().installed();
    if (!draft_) return;
    const auto it = std::find_if(installed_.begin(), installed_.end(), [this](const auto& m) { return m.root == draft_->manifest.root; });
    if (it == installed_.end() || it->id != draft_->manifest.id) {
        pages_.clear();
        typed_ = {}, picked_ = {}, question_ = {};
        draft_.reset(), career_.reset();
        open(Page::List, "Campaign creator");
        return say("Campaign removed or replaced. Check Mods.", true);
    }
    draft_->manifest = *it;
    career_ = app_.campaigns().read(*it);
    std::string error;
    if (draft_->link_mods(*career_, error)) {
        const auto packs = join({career_->undeclared.begin(), career_->undeclared.end()});
        reload();
        say("Added required mods. " + packs);
    } else if (!error.empty()) say(error, true);
}

void Creator::open(Page page, std::string title, std::string id, std::string key) {
    say({});
    pages_.emplace_back(page, std::move(title), std::move(id), std::move(key));
}

void Creator::back() {
    say({});
    if (pages_.size() <= 1 || (pages_.back().page == Page::Create && installed_.empty())) return app_.pop();
    auto& parent = pages_[pages_.size() - 2];
    if (pages_.back().page == Page::Overview) {
        parent.focus_id = draft_->manifest.root;
        draft_.reset(), career_.reset();
    } else if (parent.page == Page::Hall && pages_.back().page == Page::Event) {
        parent.focus_id = pages_.back().id;
    } else if (parent.page == Page::Dealer && pages_.back().page == Page::Offer) {
        parent.focus_id = pages_.back().key;
    }
    pages_.pop_back();
}

PageRow& Creator::button(PageRows& r, std::string label, std::string value, std::string hint, Action action) {
    // A row callback can leave the page that owns the row. Defer it until
    // PageRows has finished dispatching the input.
    return r.action(std::move(label), std::move(value), std::move(hint), [this, action = std::move(action)] { next_ = action; });
}

void Creator::choose(std::string title, Options options, Set set) {
    if (options.empty()) return say("No choices are available here.", true);
    choices_ = std::move(options), picked_ = std::move(set), filter_.clear();
    open(Page::Pick, std::move(title));
    pages_.back().rows.selected = 1;
}

void Creator::pick(PageRows& r) {
    button(r, "Search", filter_.empty() ? "All" : filter_, "filter by name or ID", [this] {
        type("Search", filter_, [this](auto value) { filter_ = std::move(value), pages_.back().rows.selected = 1; });
    });
    const auto query = gt3r::to_lower(filter_);
    for (const auto& [id, name] : choices_) {
        if (!query.empty() && gt3r::to_lower(name + " " + id).find(query) == std::string::npos) continue;
        button(r, name, "", "choose", [this, id] {
            auto done = std::exchange(picked_, {});
            back();
            done(id);
        });
    }
    if (r.rows.size() == 1) r.info("No matches", "Clear the search to see everything.");
}

void Creator::type(std::string title, std::string now, Set set, bool numeric) {
    label_ = std::move(title), typed_ = std::move(set);
    field_.open(app_, label_, "Done", std::move(now), false, numeric ? TextField::Layout::Number : TextField::Layout::Text);
}

void Creator::number(std::string title, int now, int lo, int hi, std::function<void(int)> set) {
    type(std::move(title), now < 0 ? "" : std::to_string(now), [this, lo, hi, set = std::move(set)](const auto& s) {
        int value = 0;
        const auto end = s.data() + s.size();
        const auto result = std::from_chars(s.data(), end, value);
        if (result.ec != std::errc{} || result.ptr != end || value < lo || value > hi)
            return say("Enter a number from " + std::to_string(lo) + " to " + std::to_string(hi) + ".", true);
        set(value);
    }, true);
}

void Creator::car(std::string title, std::string current, std::function<void(PickedCar)> chosen, bool paints) {
    CarPickerOptions options;
    options.filter = &car_filter_;
    options.title = std::move(title), options.colors = paints, options.now.label = std::move(current);
    options.factory_only = true;
    app_.push(make_car_picker(app_, cars_, std::move(options), std::move(chosen)));
}

bool Creator::apply(Draft::Edit edit) {
    std::string error;
    if (!draft_->apply(edit, error)) {
        say(error, true);
        return false;
    }
    refresh_ = true;
    say("Saved", false);
    return true;
}

bool Creator::write(const std::string& path, const Ini& doc) { return apply({{path, doc.serialize()}}); }

bool Creator::set(const std::string& path, const std::string& section, const std::string& key, const std::optional<std::string>& value) {
    auto doc = draft_->open(path);
    if (value) doc.set(section, key, *value);
    else {
        doc.remove(section, key);
        if (section == "awards" && doc.find(section) && doc.find(section)->entries.empty()) remove_section(doc, section);
    }
    return write(path, doc);
}

void Creator::undo(PageRows& rows) {
    if (draft_->can_undo()) button(rows, "Undo last change", "", "restore the previous files", [this] {
        std::string error;
        if (!draft_->undo(error)) return say(error, true);
        refresh_ = true;
        say("Previous change undone.");
    });
}

void Creator::text_row(PageRows& r, const std::string& title, const std::string& path, const std::string& section,
                       const std::string& key, const std::string& value, const std::string& fallback) {
    button(r, title, value.empty() ? fallback : value, "edit", [=, this] {
        type(title, value, [=, this](std::string text) {
            if (text.empty() && key == "name") return say("Choose a campaign name.", true);
            set(path, section, key, text.empty() ? std::nullopt : std::optional(text));
        });
    });
}

void Creator::update(App& app, double dt) try {
    // A ZIP dropped on a page opens Mods over the editor. Its choice lists
    // can refer to cars or sources that were removed or reordered there.
    const bool changed = mods_seen_ != app.mods_generation();
    if (changed) {
        if (pages_.back().page == Page::Pick) back();
        pages_.back().rows.close_choices();
        question_ = {};
    }
    if (std::exchange(returning_, false) || refresh_ || changed) reload();
    if (changed && source_ == Template::Campaign && std::none_of(installed_.begin(), installed_.end(), [this](const auto& m) {
            return m.id == parent_ && m.problem.empty();
        })) source_ = Template::Disc, parent_.clear();
    if (question_.open()) question_.update(app);
    else if (field_.active()) {
        const auto result = field_.update(app);
        if (result == TextField::Result::Done) {
            auto done = std::exchange(typed_, {});
            const std::string text(gt3r::trim(field_.text));
            if (text.find_first_of("\r\n") != text.npos) say("Enter one line.", true);
            else if (done) done(text);
        }
    } else if (export_.waiting()) {
        std::string path, error;
        if (export_.take(path, error)) {
            if (!error.empty()) say(error, true);
            else if (!path.empty()) export_file(path);
        }
    } else {
        auto& p = pages_.back();
        build(p);
        // A picker or event editor can return just before render. Keep the
        // selection until update has reloaded and built the new list.
        p.focus_id.clear();
        if (!p.rows.choosing()) {
            p.details.tick(dt);
            for (const auto& action : app.pointer()) p.details.input(action);
        }
        const auto selected = p.rows.selected;
        const auto done = p.rows.update(app);
        if (p.rows.selected != selected || done.changed) p.details.jump(0);
        if (next_) {
            auto run = std::exchange(next_, {});
            say({});
            run();
        } else if (!done.consumed && app.menu().pressed(PadButton::Triangle)) back();
    }
    if (refresh_) reload();
} catch (const std::exception& e) {
    next_ = {};
    say(e.what(), true);
}

void Creator::render(App& app, Ui& ui) {
    if (field_.keyboard_open()) {
        page_header(app, ui, "Campaign creator", label_);
        return field_.draw(ui);
    }
    auto& p = pages_.back();
    build(p);
    const std::string_view name = draft_ ? std::string_view(draft_->manifest.name) : p.page == Page::Create ? "Campaign creator" : std::string_view(catalog_->disc.key);
    page_header(app, ui, page_title(p, ui), name);
    auto area = gt3r::menu_body(ui);
    if (field_.active()) area = gt3r::menu_message(ui, area, label_ + "    " + field_.text + "_");
    else if (export_.waiting()) area = gt3r::menu_message(ui, area, "Choose where to save the ZIP.");
    else if (!note_.empty()) area = gt3r::menu_message(ui, area, note_, bad_);
    else if (p.page == Page::Overview && career_ && !career_->playable()) area = gt3r::menu_message(ui, area, career_->error(), true);
    const float width = area.w >= 600 ? std::min(area.w * .39f, 378.0f) : 0;
    area.w -= width;
    const gt3r::UiRect details{area.right(), area.y, width, area.h};
    if (p.page == Page::Create) {
        // Keep the primary action outside the scrolling form, with the same
        // selection and hit testing as the other controls.
        const float height = ui.touch() ? 48 : 42;
        const int submit = int(p.rows.rows.size()) - 1;
        ui.fill(area.x, area.y, area.w, area.h, ui.palette().paper);
        float content = 0;
        for (int i = 0; i < submit; ++i) content += p.rows.rows[size_t(i)].selectable() ? ui.row_height() : std::min(27.f, ui.row_height());
        area.h = std::max(0.f, std::min(area.h - height - 6, content));
        const gt3r::UiRect action{area.x + 10, area.bottom() + 6, area.w - 20, height};
        p.rows.render(ui, area, true, submit, action);
    } else p.rows.render(ui, area);
    if (width) draw_details(p, ui, details);
    ui.footer(p.rows.hint() + "   {Triangle} Back");
    p.rows.overlay(ui);
    if (question_.open()) question_.render(ui);
}

void Creator::build(Panel& p) {
    auto& r = p.rows;
    r.rows.clear();
    preview_ = {p.page, p.id, p.key};
    switch (p.page) {
    case Page::List: return list(r);
    case Page::Create: return setup(r);
    case Page::Overview: return overview(r);
    case Page::Settings: return settings(r);
    case Page::Summary: return summary(r);
    case Page::Check: return check(r);
    case Page::Pick: return pick(r);
    case Page::Gate: return build_gate(r);
    case Page::Halls: case Page::Hall: case Page::Event: case Page::Round: case Page::Overrides: case Page::Sources: return event_pages(p);
    case Page::Progression: case Page::Licenses: case Page::Missions: case Page::Milestones: case Page::Reward: return progression_pages(p);
    default: return dealer_pages(p);
    }
}

void Creator::new_campaign() {
    source_ = Template::Disc, name_ = "My campaign", id_ = "my_campaign", parent_.clear();
    custom_id_ = false;
    for (int n = 2; host::exists(app_.mods_dir() + "/" + id_); ++n) {
        name_ = "My campaign " + std::to_string(n);
        id_ = "my_campaign_" + std::to_string(n);
    }
    open(Page::Create, "New campaign");
}

void Creator::list(PageRows& r) {
    auto& p = pages_.back();
    button(r, "New campaign", "", "Choose a starting point", [this] { new_campaign(); });
    if (!installed_.empty()) r.heading("Edit an installed campaign");
    for (const auto& m : installed_) {
        auto& row = button(r, m.name, m.problem.empty() ? m.id : m.problem, "Open editor", [this, m] { select_draft(m); });
        row.bad = !m.problem.empty();
        if (p.focus_id == m.root) p.focus_last();
        if (focused(r)) preview_.id = m.root;
    }
}

void Creator::setup(PageRows& r) {
    std::vector<std::string> options{"Current disc", "Empty campaign"};
    if (std::any_of(installed_.begin(), installed_.end(), [](const auto& m) { return m.problem.empty(); })) options.push_back("Another campaign");
    const bool compact = app_.ui().safe().w < 600;
    if (compact && source_ == Template::Disc)
        r.heading("GT Mode    " + std::to_string(catalog_->events.size()) + " events, " + std::to_string(catalog_->stock.size()) + " dealer lists");
    else r.heading("GT Mode");
    r.choice("Starting point", options, size_t(source_), [this](size_t i) {
        source_ = Template(i);
        if (source_ == Template::Campaign && parent_.empty())
            for (const auto& m : installed_) if (m.problem.empty()) { parent_ = m.id; break; }
    });
    if (source_ == Template::Campaign) {
        Options bases;
        for (const auto& m : installed_) if (m.problem.empty()) bases.emplace_back(m.id, m.name);
        r.pick("Base campaign", bases, parent_, [this](const auto& id) { parent_ = id; });
    }
    r.info("Required disc", catalog_->disc.key);
    r.heading("Campaign details");
    button(r, "Name", name_, "Rename campaign", [this] {
        type("Campaign name", name_, [this](const auto& title) {
            if (title.empty()) return say("Choose a campaign name.", true);
            name_ = title;
            if (!custom_id_) id_ = db::mod_event_id(name_);
        });
    });
    button(r, "Campaign ID", id_, "Set the permanent ID for this mod and its saves", [this] {
        type("Campaign ID", id_, [this](const auto& id) {
            if (valid_id(id)) id_ = id, custom_id_ = true;
            else say("Use lower-case letters, numbers, dots, underscores or hyphens.", true);
        });
    });
    r.info("Mod folder", "mods/" + id_);
    if (compact && source_ == Template::Campaign) r.info("Required campaign", parent_);
    button(r, "Create and edit campaign", "", "Open the campaign editor", [this] { create_draft(); });
}

void Creator::create_draft() {
    std::string error;
    std::shared_ptr<const Resolved> base;
    if (source_ == Template::Campaign) {
        base = app_.campaigns().find(parent_, error);
        if (!base) return say(error, true);
    }
    for (const auto& m : installed_) if (m.id == id_) return say("That campaign ID is already in use.", true);
    const auto created = create(app_.mods_dir(), id_, name_, *catalog_, source_, base.get(), error);
    if (!created) return say(error, true);
    app_.rescan_mods();
    reload();
    auto it = std::find_if(installed_.begin(), installed_.end(), [&](const auto& m) { return m.id == created->id; });
    if (it == installed_.end()) return say("Campaign created. Enable " + id_ + " in Mods to edit it.", true);
    back();
    select_draft(*it);
}

void Creator::select_draft(const Manifest& m) {
    if (!m.problem.empty()) return say(m.problem, true);
    auto career = app_.campaigns().read(m);
    documents_.clear();
    draft_ = std::make_shared<Draft>(m);
    career_ = std::move(career);
    open(Page::Overview, "Edit campaign");
}

void Creator::overview(PageRows& r) {
    const auto& c = *career_;
    const auto section = [&](Page page, const std::string& label, const std::string& value, const std::string& hint) {
        button(r, label, value, hint, [this, page, label] { open(page, label); });
        if (focused(r)) preview_ = {page};
    };
    r.heading("GT Mode");
    section(Page::Halls, "Events", std::to_string(c.events.size()) + (c.events.size() == 1 ? " event" : " events"), "Edit halls, races, opponents and prizes");
    section(Page::Dealers, "Dealers", std::to_string(c.dealers.size()) + (c.dealers.size() == 1 ? " stock list" : " stock lists"), "Edit stock, prices and used cars");
    section(Page::Progression, "Progression", c.rules.disc ? "Disc rules" : "Open", "Edit new game settings, activities, milestone rewards and ending");
    r.heading("Campaign");
    section(Page::Settings, "Campaign details", c.manifest.id, "Edit name, version and requirements");
    section(Page::Summary, "Review changes", "Compared with disc", "Review additions, edits and removals");
    undo(r);
    r.heading("Test and export");
    button(r, "Check campaign", c.playable() ? (c.notices.empty() ? "Ready" : "Warnings") : "Needs attention", "Check events, cars and unlocks", [this] {
        refresh_ = true;
        open(Page::Check, "Campaign check");
    }).bad = !c.playable();
    if (focused(r)) preview_ = {Page::Check};
    button(r, "Test campaign", "Temporary save", "Start with RetroAchievements off", [this] { test(); });
    if (focused(r)) preview_ = {Page::Overview, "test"};
    button(r, "Export ZIP", c.manifest.id + ".zip", "Choose where to save the ZIP", [this] { share(); });
    if (focused(r)) preview_ = {Page::Overview, "export"};
}

void Creator::settings(PageRows& r) {
    const auto& m = draft_->manifest;
    r.info("Campaign ID", m.id);
    text_row(r, "Name", kManifest, "campaign", "name", m.name);
    text_row(r, "Author", kManifest, "campaign", "author", m.author, "None");
    text_row(r, "Description", kManifest, "campaign", "description", m.description, "None");
    text_row(r, "Campaign version", kManifest, "campaign", "version", m.version);
    button(r, "Save version", std::to_string(m.save_version), "change for incompatible updates", [this] {
        number("Save version", draft_->manifest.save_version, 1, 999999, [this](int v) {
            if (v == draft_->manifest.save_version) return;
            question_.ask("Change save version?", {"Existing saves need the previous version to play."}, "Change", "Cancel",
                          [this, v] { set(kManifest, "campaign", "save_version", std::to_string(v)); });
        });
    });
    r.heading("Requirements");
    button(r, "Supported discs", join(m.discs), "Enter disc IDs separated by commas", [this] {
        type("Supported discs", join(draft_->manifest.discs), [this](auto text) {
            auto probe = draft_->manifest;
            probe.discs = values(text);
            if (!probe.valid_targets()) return say("Use exact disc keys, optionally followed by @revision.", true);
            if (!probe.matches(catalog_->disc)) return say("Keep the current disc in the list while editing.", true);
            set(kManifest, "campaign", "discs", join(probe.discs));
        });
    });
    text_row(r, "Required mods", kManifest, "campaign", "requires_mods", join(m.mods), "None");
    text_row(r, "Required campaigns", kManifest, "campaign", "requires_campaigns", join(m.parents), "None");
    text_row(r, "Required liveries", kManifest, "campaign", "requires_liveries", join(m.liveries), "None");
    undo(r);
}

void Creator::summary(PageRows& r) {
    std::set<std::string> kept, counters;
    r.heading("Events");
    int changes = 0;
    std::set<std::string> bonuses;
    for (const auto& reward : career_->rules.rewards)
        if (const auto* e = career_->bonus_event(reward)) bonuses.insert(e->id);
    std::map<std::string, int> positions, original_order;
    std::map<std::string, const DiscEvent*> placements;
    for (const auto& e : catalog_->events) {
        placements[e.placement] = &e;
        original_order[e.placement] = positions[e.hall] += 10;
    }
    for (const auto& e : career_->events) {
        const auto it = placements.find(e.id);
        const bool added = it == placements.end();
        if (!added) kept.insert(e.id);
        const auto* prize = career_->disc_prize(e);
        if (!added && e.uses_original_codes() && e.original == it->second->code && e.hall == it->second->hall &&
            e.order == original_order.at(e.id) && !e.optional && !e.repeat_set && !e.gate_set && e.prize_gate.empty() &&
            !bonuses.count(e.id) && !(prize && career_->rules.award_changes.count(prize->id))) continue;
        ++changes;
        button(r, e.title(*catalog_), added ? "Added" : "Changed", "edit", [this, id = e.id] { open(Page::Event, id, id); });
        if (focused(r)) preview_ = {Page::Event, e.id};
    }
    for (const auto& e : catalog_->events) {
        if (kept.count(e.placement)) continue;
        ++changes;
        button(r, e.title, "Removed", "restore reference", [this, hall = e.hall, code = e.code, id = e.placement] { add_event(hall, "disc:" + code, id); });
    }
    if (!changes) r.info("Disc events", "All present");
    r.heading("Dealer stock");
    for (const auto& d : career_->dealers) {
        counters.insert(d.key());
        const auto* original = catalog_->dealer(d.key());
        if (original && d.gate.empty() && original->cars.size() == d.cars.size() &&
            std::equal(d.cars.begin(), d.cars.end(), original->cars.begin(),
                       [](const auto& o, const auto& label) { return !o.price && o.gate.empty() && o.car == label; })) continue;
        button(r, counter_name(d.maker, d.page), original ? "Changed" : "Added", "Edit stock", [this, id = d.id] { open(Page::Dealer, id, id); });
        if (focused(r)) preview_ = {Page::Dealer, d.id};
    }
    for (const auto& d : catalog_->stock)
        if (!counters.count(d.id())) button(r, counter_name(d.maker, d.page), "Removed", "Restore stock list", [this, d] { add_dealer(d.maker, d.page, "disc:" + d.id()); });
    const auto& rules = career_->rules;
    r.info("Used car schedule", rules.used ? "Disc" : "Empty");
    r.info("Custom weeks", std::to_string(rules.weeks.size()));
    r.heading("Progression");
    button(r, "Progression rules", rules.disc ? "Disc rules" : "Open", "Edit progression", [this] { open(Page::Progression, "Progression"); });
    if (rules.credits) r.info("Starting credits", credits(*rules.credits));
    if (!rules.disc_garage) r.info("Starting garage", "Empty");
    if (!rules.transfer && !save::online_test_product(catalog_->disc.product)) r.info("Earlier save transfer", "Off");
    const auto count = [](size_t shown, size_t total, size_t required) {
        return std::to_string(shown) + " of " + std::to_string(total) + " offered, " + std::to_string(required) + " required";
    };
    r.info("Licenses", count(rules.licenses.size(), catalog_->licenses.size(), rules.required_licenses.size()));
    r.info("Driving missions", count(rules.missions.size(), catalog_->missions.size(), rules.required_missions.size()));
    for (const auto& s : rules.settings.sections())
        if (s.name.starts_with("hall:") || s.name.starts_with("license:") || s.name.starts_with("mission:") || s.name == "world")
            r.info(display_name(s.name), "Custom unlock");
    r.info("Ending", !rules.ending ? "Off" : rules.settings.find("ending") ? "Custom" : rules.finish.empty() ? "100% completion" : "World Championship");
    milestone_link(r);
    undo(r);
}

void Creator::check(PageRows& r) {
    const auto& c = *career_;
    r.info("Status", c.playable() ? "Ready to play" : "Fix the issues below").bad = !c.playable();
    button(r, "Check again", "", "Reload and check the campaign", [this] { refresh_ = true; });
    if (!c.undeclared.empty())
        button(r, "Add required mods", join({c.undeclared.begin(), c.undeclared.end()}), "update campaign requirements", [this] {
            std::string error;
            if (draft_->link_mods(*career_, error, true)) refresh_ = true;
            else if (!error.empty()) say(error, true);
        });
    if (!c.manifest.problem.empty()) r.info("Campaign", c.manifest.problem).bad = true;
    std::set<std::string> links;
    for (const auto& issue : c.notices) {
        r.heading(issue.file + (issue.field.empty() ? "" : "    " + issue.field));
        r.info(issue.warning ? "Warning" : "Error", issue.message).bad = !issue.warning;
        if (issue.file == kProgress && issue.field.starts_with("reward:")) {
            const auto it = std::find_if(c.rules.rewards.begin(), c.rules.rewards.end(), [&](const auto& r) { return "reward:" + r.id == issue.field; });
            if (it != c.rules.rewards.end()) {
                if (links.insert(issue.field).second) reward_row(r, *it, c.bonus_event(*it) ? "Edit bonus car" : "Edit milestone reward");
                continue;
            }
        }
        if (!links.insert(issue.file).second) continue;
        if (issue.file == kManifest)
            button(r, "Campaign details", "", "edit requirements", [this] { open(Page::Settings, "Campaign details"); });
        else if (issue.file == kProgress && issue.field == "awards")
            milestone_link(r);
        else if (issue.file == kProgress)
            button(r, "Progression", "", "edit rules", [this] { open(Page::Progression, "Progression"); });
        else if (issue.file.starts_with("used/"))
            button(r, "Weekly used cars", "", "review the schedule", [this] { open(Page::Used, "Weekly used cars"); });
        else if (issue.file.starts_with("dealers/")) {
            for (const auto& d : c.dealers)
                if (d.file == issue.file)
                    button(r, "Edit stock", counter_name(d.maker, d.page), "Review this dealer's cars", [this, id = d.id] { open(Page::Dealer, id, id); });
        } else {
            for (const auto& e : c.events) {
                if (e.file != issue.file && !(e.source.starts_with("local:") && issue.file == "definitions/" + e.source.substr(6) + ".ini")) continue;
                button(r, "Edit event", e.title(*catalog_), "Review this event", [this, id = e.id] { open(Page::Event, id, id); });
                break;
            }
        }
    }
    if (c.playable() && c.notices.empty()) r.info("Checks", "No problems found");
    undo(r);
}

void Creator::test() {
    reload();
    if (!career_) return;
    if (!career_->playable()) return open(Page::Check, "Campaign check");
    std::string error;
    auto launch = app_.campaigns().prepare(career_->manifest.id, "", true, error, true);
    if (!launch) return say(error, true);
    app_.push(make_career_screen(app_, std::move(*launch)));
}

void Creator::share() {
    reload();
    if (!career_) return;
    if (!career_->playable()) return open(Page::Check, "Campaign check");
    static const SDL_DialogFileFilter filters[] = {{"Campaign ZIP", "zip"}};
    export_.save_file(app_, filters, 1, career_->manifest.id + ".zip");
}

void Creator::export_file(const std::string& path) {
    reload();
    if (!career_) return;
    std::string error;
    const auto data = export_zip(*career_, error);
    if (!error.empty()) return say(error, true);
    if (!gt3r::write_host_file(path, data)) return say("Could not save the ZIP.", true);
    say("Exported. Install the ZIP from Mods.");
}

} // namespace gt4r::campaign

namespace gt4r {
std::unique_ptr<Screen> make_campaign_creator_screen(App& app) { return std::make_unique<campaign::Creator>(app); }
} // namespace gt4r
