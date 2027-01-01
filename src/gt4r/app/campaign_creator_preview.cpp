#include "gt4r/app/campaign_creator.h"
#include "vfs/vfs.h"

#include <algorithm>

namespace gt4r::campaign {
namespace {

std::string count(size_t n, const char* singular, const char* plural) {
    return std::to_string(n) + " " + (n == 1 ? singular : plural);
}

} // namespace

std::string Creator::page_title(const Panel& p, const Ui& ui) const {
    if (!draft_ || pages_.size() < 2) return p.title;
    const auto& previous = pages_[pages_.size() - 2];
    if (p.page == Page::Overview || previous.page == Page::Overview) return p.title;
    // Leave the current page readable even when the parent is a long car name.
    const auto& parent = p.page == Page::Gate && !p.id.empty() ? p.id : previous.title;
    const float room = ui.safe().w - 140 - Ui::measure(p.title, 21, gt3r::FontFace::Title);
    if (room < 100) return p.title;
    return Ui::elide(parent, std::min(room, ui.safe().w * .32f) * Ui::kBodyEm / 21) + "  /  " + p.title;
}

std::string Creator::source_name(const std::string& source) const {
    if (source.starts_with("disc:")) return "Disc  " + catalog_->disc.key;
    if (source.starts_with("local:")) return "This campaign";
    const auto start = source.find(':');
    if (start == source.npos) return "Custom";
    const auto id = source.substr(start + 1, source.find('/') - start - 1);
    if (source.starts_with("campaign:")) {
        for (const auto& m : installed_) if (m.id == id && m.problem.empty()) return m.name;
    } else if (source.starts_with("mod:")) {
        for (const auto& m : app_.vfs()->mods()) if (m.id == id && !m.name.empty()) return m.name;
    }
    return id;
}

std::string Creator::course_name(const std::string& course) const {
    const auto it = catalog_->courses.find(course);
    return it != catalog_->courses.end() && !it->second.empty() ? it->second : course;
}

// The detail pane is read-only. Keep the facts aligned, but let long names,
// descriptions and requirements wrap and scroll independently of the controls.
struct Creator::Details {
    Creator& editor;
    const Panel& panel;
    const Preview& view;
    Ui& ui;
    const gt3r::MenuPalette& colors;
    const float x, width, height, top;
    float y;
    Details(Creator& editor, const Panel& panel, Ui& ui, gt3r::UiRect box)
        : editor(editor), panel(panel), view(editor.preview_), ui(ui), colors(ui.palette()),
          x(box.x + 16), width(box.w - 32), height(box.h), top(box.y + 12 - panel.details.offset()), y(top) {}

    void text(const std::string& value, float size, Color color, gt3r::FontFace face = gt3r::FontFace::Body) {
        for (const auto& line : Ui::wrap(value, width * Ui::kBodyEm / size)) {
            ui.label({x, y, width, size + 5}, line, size, color, 0, face);
            y += size + 5;
        }
        y += 5;
    }
    void title(const std::string& value) { text(value, 22, colors.ink, gt3r::FontFace::Title); }
    void heading(const std::string& value) { text(value, 17, colors.bright, gt3r::FontFace::Title); }
    void note(const std::string& value) { text(value, 15, colors.muted); }
    void rule() {
        ui.fill(x, y + 7, width, 1, Color{172, 199, 227, 66});
        y += 18;
    }
    void fact(const std::string& label, const std::string& value) {
        const float space = width - Ui::measure(label, 15) - 12;
        if (space < Ui::measure(value, 15)) {
            ui.label({x, y, width, 21}, label, 15, colors.muted);
            y += 21;
            text(value, 15, colors.ink);
        } else {
            ui.label({x, y, width - space, 25}, label, 15, colors.muted);
            ui.label({x + width - space, y, space, 25}, value, 15, colors.ink, 1);
            y += 25;
        }
    }
    void requirements(const Manifest& m) {
        fact("Disc", join(m.discs, " or "));
        if (!m.parents.empty()) fact("Campaigns", join(m.parents));
        if (!m.mods.empty()) fact("Mods", join(m.mods));
        if (!m.liveries.empty()) fact("Liveries", join(m.liveries));
    }
    void conditions(const Gate& gate) {
        if (gate.empty()) return;
        if (gate.conditions.size() > 1) heading(gate.any ? "Meet any condition" : "Meet all conditions");
        for (const auto& g : gate.conditions) text(editor.describe(g), 16, colors.ink);
    }
    void show_course(const std::string& course) {
        if (course.empty()) return;
        if (!editor.course_) editor.course_ = std::make_unique<CoursePicker>(editor.app_);
        const float h = std::min(width * .46f, height * (view.page == Page::Round ? .36f : .29f));
        if (editor.course_->draw_preview(course, {x, y, width, h})) y += h + 10;
    }
    void show_car(const std::string& label, int paint) {
        if (!editor.cars_->find(label)) return;
        if (!editor.car_preview_) editor.car_preview_ = std::make_unique<TurningCar>();
        gt3r::PickerCar car;
        car.label = label;
        const float h = std::min(width * .55f, height * .4f);
        editor.car_preview_->draw(editor.app_, {x, y, width, h}, car, paint);
        y += h + 6;
        title(editor.cars_->name(label));
    }

    void setup();
    void hall();
    void event();
    void stock();
    void campaign();
};

void Creator::Details::setup() {
    const auto& disc = editor.catalog_->disc;
    const auto disc_name = disc.description.empty() ? disc.key : disc.description;
    if (panel.page == Page::List) {
        for (const auto& m : editor.installed_) {
            if (m.root != view.id) continue;
            title(m.name);
            if (!m.description.empty()) note(m.description);
            if (!m.author.empty()) fact("Author", m.author);
            if (!m.version.empty()) fact("Version", m.version);
            rule();
            heading("Requirements");
            requirements(m);
            rule();
            if (!m.problem.empty()) text(m.problem, 15, colors::kBad);
            else note("Open this campaign to edit it in place. To make a separate version, choose New campaign and use this one as the starting point.");
            return;
        }
        title("New campaign");
        note("Choose a starting point and give your campaign a name. Each campaign has its own GT Mode saves.");
        rule();
        heading("Current disc");
    }
    if (panel.page == Page::Create && editor.source_ == Template::Campaign) {
        title(editor.source_name("campaign:" + editor.parent_));
        note("Link to this campaign's events, dealer stock and progression. Your edits stay in the new campaign.");
        note("Players need both campaigns installed.");
    } else if (panel.page == Page::Create && editor.source_ == Template::Empty) {
        title("Empty campaign");
        note("No events, dealers, licenses or missions. Players start with an empty garage and the disc's starting credits.");
        note("Add a race and a car the player can afford.");
    } else {
        title(disc_name);
        fact("Events", std::to_string(editor.catalog_->events.size()));
        fact("Dealer stock lists", std::to_string(editor.catalog_->stock.size()));
        fact("License categories", std::to_string(editor.catalog_->licenses.size()));
        fact("Driving missions", std::to_string(editor.catalog_->missions.size()));
        if (panel.page == Page::Create) {
            rule();
            note("Start with the disc's GT Mode events, dealer stock, progression and prizes. The mod stores links to the originals and any changes you make.");
        }
    }
    if (panel.page == Page::Create) {
        rule();
        heading(editor.name_);
        note("You can rename the campaign later. Its ID stays the same so the game can find your saves.");
    }
}

void Creator::Details::hall() {
    const auto& c = *editor.career_;
    const auto& rules = c.rules;
    const bool all = view.page == Page::Halls;
    title(all ? "Events" : editor.hall_name(view.id));
    if (!all) {
        const auto found = rules.halls.find(view.id);
        if (found != rules.halls.end()) conditions(found->second);
    }
    size_t races = 0, total = 0;
    for (const auto& e : c.events) if (all || e.hall == view.id) ++total, races += e.rounds.size();
    if (!total) {
        note("Add an existing event or create a new one. Empty halls are hidden in GT Mode.");
        return;
    }
    fact("Events", std::to_string(total));
    fact("Races", std::to_string(races));
    rule();
    if (all) {
        std::map<std::string, int> counts;
        int dealers = 0;
        for (const auto& e : c.events) {
            if (e.hall.starts_with("dealer:")) ++dealers;
            else ++counts[e.hall];
        }
        for (const auto& hall : editor.catalog_->halls)
            if (const auto it = counts.find(hall.id); it != counts.end()) fact(editor.hall_name(hall.id), std::to_string(it->second));
        if (dealers) fact("One-make races", std::to_string(dealers));
    } else {
        for (const auto& e : c.events) if (e.hall == view.id) fact(e.title(*editor.catalog_), count(e.rounds.size(), "race", "races"));
    }
}

void Creator::Details::event() {
    const auto* e = editor.career_->event(view.id);
    if (!e) return;
    if (view.page == Page::Event && view.key == "prizes") {
        const auto cars = editor.career_->prize_cars(*e);
        title(e->title(*editor.catalog_));
        if (cars.empty()) note(panel.page == Page::Overrides ? "Reset the prize car to use the original reward." :
                               "No prize car. Select Prizes to add one or change the payouts.");
        else {
            show_car(cars.front().car, cars.front().paint);
            if (cars.size() > 1) {
                heading("One car drawn per award");
                for (size_t i = 1; i < cars.size(); ++i) note(editor.cars_->name(cars[i].car));
            }
            rule();
            heading("Prize requirements");
            note(e->def.championship ? "Win the championship." : e->rounds.size() == 1 ? "Win the race." : "Win every race in this event.");
            conditions(e->prize_gate);
        }
        return;
    }
    const auto* base = editor.catalog_->event(e->original);
    const auto it = std::find_if(e->rounds.begin(), e->rounds.end(), [&](const auto& r) { return r.id == view.key; });
    if (view.page == Page::Round && it == e->rounds.end()) return;
    const size_t i = it == e->rounds.end() ? 0 : size_t(it - e->rounds.begin());
    if (i >= e->def.races.size()) return;
    const auto& race = e->def.races[i];
    show_course(race.course);
    if (view.page == Page::Round) {
        title(editor.course_name(race.course));
        fact("Event", e->title(*editor.catalog_));
        fact("Race", std::to_string(i + 1) + " of " + std::to_string(e->rounds.size()));
        if (panel.page != Page::Round) {
            const auto length = race_length(*e, base, i);
            fact("Campaign", length.minutes ? std::to_string(length.minutes) + " min" : count(length.laps, "lap", "laps"));
        }
        if (const auto* row = base ? base->round(it->original) : nullptr) {
            const auto& original = *row;
            rule();
            heading("Disc settings");
            if (original.course != race.course) fact("Course", editor.course_name(original.course));
            if (original.minutes) fact("Time limit", std::to_string(original.minutes) + " min");
            else fact("Laps", std::to_string(original.laps));
            if (!original.prizes.empty()) fact("First place", credits(100 * original.prizes.front()));
        }
        if (panel.page == Page::Overrides) {
            rule();
            note("Select a change to restore its original value.");
        }
    } else {
        title(e->title(*editor.catalog_));
        fact("Format", e->def.championship ? "Championship" : "Single races");
        fact("Source", editor.source_name(e->source));
        fact("Event ID", e->id);
        rule();
        if (view.page == Page::Overrides) {
            heading("Restore original settings");
            note("Select a change to restore its original value. Resetting event settings keeps the event in its hall with the same unlock requirements.");
        } else {
            heading("Race order");
            for (size_t j = 0; j < e->def.races.size(); ++j) {
                const auto& r = e->def.races[j];
                const auto [laps, minutes] = race_length(*e, base, j);
                fact(std::to_string(j + 1) + ". " + editor.course_name(r.course), minutes ? std::to_string(minutes) + " min" : count(laps, "lap", "laps"));
            }
        }
    }
}

void Creator::Details::stock() {
    const auto& c = *editor.career_;
    const auto& rules = c.rules;
    switch (view.page) {
    case Page::Dealers: {
        title("Dealer stock");
        std::map<std::string, size_t> totals;
        for (const auto& dealer : c.dealers) totals[dealer.page] += dealer.cars.size();
        fact("New cars", std::to_string(totals["new"]));
        fact("Legendary cars", std::to_string(totals["legendary"]));
        fact("Complete cars", std::to_string(totals["complete"]));
        rule();
        heading("Used cars");
        fact("Default stock", rules.used ? "Disc schedule" : "Empty lots");
        fact("Custom weeks", std::to_string(rules.weeks.size()));
        break;
    }
    case Page::Dealer:
    case Page::Offer: {
        const auto* dealer = c.dealer(view.id);
        if (!dealer) break;
        const auto offer = std::find_if(dealer->cars.begin(), dealer->cars.end(), [&](const auto& o) { return o.car == view.key; });
        if (offer != dealer->cars.end()) {
            show_car(offer->car, 0);
            fact("Dealer", editor.counter_name(dealer->maker, dealer->page));
            if (const auto* car = editor.cars_->find(offer->car)) fact("List price", credits(car->price));
            if (offer->price) fact("Campaign price", credits(*offer->price));
            conditions(offer->gate);
        } else {
            title(editor.counter_name(dealer->maker, dealer->page));
            fact("Source", editor.source_name(dealer->source));
            fact("Cars for sale", std::to_string(dealer->cars.size()));
            conditions(dealer->gate);
            rule();
            for (const auto& o : dealer->cars) note(editor.cars_->name(o.car));
        }
        break;
    }
    case Page::Used:
    case Page::Week:
    case Page::UsedOffer: {
        if (view.page == Page::Used) {
            title("Weekly used cars");
            note("Stock changes every seven days. After week 100, the schedule starts again.");
            fact("Custom weeks", std::to_string(rules.weeks.size()));
            break;
        }
        const int week = std::atoi(view.id.c_str());
        if (panel.page == Page::Used && rules.used && !rules.weeks.count(week) && !editor.stock_.count(week)) {
            // Load the disc's weekly script on open, never during rendering.
            title("Week " + std::to_string(week + 1));
            note("This week uses the disc schedule. Open it to edit the cars in each lot.");
            break;
        }
        const auto& stock = editor.week_stock(week);
        if (!view.key.empty()) {
            const int slot = std::atoi(view.key.c_str());
            const auto offer = std::find_if(stock.begin(), stock.end(), [&](const auto& o) { return o.slot == slot; });
            if (offer != stock.end()) {
                show_car(offer->car, offer->paint);
                fact("Week", std::to_string(week + 1));
                fact("Price", offer->price ? credits(*offer->price) : "Disc price");
                fact("Mileage", offer->km ? std::to_string(*offer->km) + " km" : "Disc mileage");
                conditions(offer->gate);
            }
        } else {
            title("Week " + std::to_string(week + 1));
            int lot = 0;
            for (const auto* name : {"Historic", "Early 1990s", "Late 1990s"}) {
                fact(name, count(std::count_if(stock.begin(), stock.end(), [lot](const auto& o) { return o.lot == lot; }), "car", "cars"));
                ++lot;
            }
        }
        break;
    }
    default: break;
    }
}

void Creator::Details::campaign() {
    const auto& c = *editor.career_;
    const auto& rules = c.rules;
    const auto& m = c.manifest;
    switch (view.page) {
    case Page::Progression:
    case Page::Licenses:
    case Page::Missions: {
        if (panel.page == Page::Overview) {
            title("New game");
            fact("Starting credits", rules.credits ? credits(*rules.credits) : "Disc amount");
            fact("Garage", rules.disc_garage ? "Disc cars" : "Empty");
            rule();
        } else if (panel.page == Page::Progression) {
            title(rules.disc ? "Disc rules" : "Open progression");
            note(rules.disc ? "GT Mode uses the disc's unlock requirements unless you change them." :
                                "Halls start unlocked. Set requirements on a hall or event to restrict entry.");
            rule();
        }
        size_t races = 0, titles = 0;
        for (const auto& e : c.events) if (!e.optional) races += e.rounds.size(), titles += e.def.championship;
        title("Required for completion");
        fact("Race wins", std::to_string(races));
        fact("Championship titles", std::to_string(titles));
        fact("License categories", std::to_string(rules.required_licenses.size()));
        fact("Driving missions", std::to_string(rules.required_missions.size()));
        if (panel.page == Page::Overview) {
            rule();
            fact("Milestone rewards", editor.milestone_count());
        }
        if (panel.page == Page::Licenses || panel.page == Page::Missions)
            note("Optional activities are available in GT Mode but do not count toward 100% completion.");
        if (rules.ending) {
            rule();
            heading("Ending");
            if (rules.finish.empty()) note("Reach 100% completion.");
            else conditions(rules.finish);
        }
        break;
    }
    case Page::Reward: {
        const auto reward = std::find_if(rules.rewards.begin(), rules.rewards.end(), [&](const auto& r) { return r.id == view.id; });
        if (reward != rules.rewards.end()) {
            show_car(reward->car, reward->paint);
            if (c.bonus_event(*reward)) note("The winner receives this car in addition to the event prize.");
            fact("Frequency", reward->repeat ? "Repeat" : "Once");
            if (reward->gate.empty()) note("Choose Requirements to set the goal for this car.");
            else conditions(reward->gate);
        }
        break;
    }
    case Page::Milestones: {
        const auto& awards = c.catalog->awards;
        const auto source = std::find_if(awards.begin(), awards.end(), [&](const auto& a) { return a.id == view.id; });
        if (source != awards.end()) {
            const auto a = rules.apply_changes(*source);
            if (!a.removed()) show_car(a.content, a.paint());
            heading(view.key);
            if (a.removed()) note("This reward has been removed.");
            else if (!rules.includes(a)) {
                if (a.kind.starts_with("mission_")) note("Enable every mission in this group to offer this reward.");
                else if (a.kind == "license" || a.kind == "all_gold" || a.kind == "all_silver") note("Enable this license to offer this reward.");
                else note("Open progression leaves this reward off. Choose a car to enable it.");
            }
            if (rules.award_changes.count(a.id)) fact("Disc car", editor.cars_->name(source->content));
        } else {
            title("Milestone rewards");
            note("Award cars for licenses, driving missions and campaign progress.");
            const auto counts = c.milestone_counts();
            fact("Disc rewards changed", std::to_string(counts.changed));
            fact("Custom rewards", std::to_string(counts.custom));
            rule();
            heading("Event prizes");
            note("For race payouts and prize cars, open an event under Events and select Prizes.");
        }
        break;
    }
    case Page::Gate:
        title(panel.id.empty() ? editor.pages_[editor.pages_.size() - 2].title : panel.id);
        heading(panel.title);
        if (editor.gate_.empty()) note(editor.gate_section_ == "ending" ? "The campaign ends at 100% completion." :
                                     editor.gate_section_.starts_with("reward:") ? "Add a condition to earn this car." : "No extra requirements.");
        else conditions(editor.gate_);
        break;
    case Page::Pick:
    case Page::Sources:
        title(editor.pages_[editor.pages_.size() - 2].title);
        heading(panel.title);
        if (panel.page == Page::Sources) note("Changes to an event here only affect this campaign.");
        else if (panel.rows.selected >= 0 && size_t(panel.rows.selected) < panel.rows.rows.size()) note(panel.rows.rows[size_t(panel.rows.selected)].label);
        break;
    case Page::Check:
        title(c.playable() ? "Ready to play" : "Campaign needs attention");
        if (!c.notices.empty()) note(c.notices.front().message);
        else note("The check looks for missing events, cars and requirements that players cannot meet.");
        break;
    case Page::Summary:
        title("Changes from the disc");
        note("Choose an event or dealer to edit it. Select a removed item to restore it.");
        fact("Original events", std::to_string(editor.catalog_->events.size()));
        fact("Campaign events", std::to_string(c.events.size()));
        fact("Original stock lists", std::to_string(editor.catalog_->stock.size()));
        fact("Campaign stock lists", std::to_string(c.dealers.size()));
        break;
    default:
        title(m.name);
        if (view.id == "test") note("Start GT Mode with a temporary save. Exit the game to return to the editor. Your regular saves stay unchanged.");
        else if (view.id == "export") note("The ZIP contains this campaign. Players install required mods and campaigns separately.");
        else {
            if (!m.description.empty()) note(m.description);
            fact("Campaign ID", m.id);
            fact("Save version", std::to_string(m.save_version));
        }
        rule();
        heading("Requirements");
        requirements(m);
        break;
    }
}

void Creator::draw_details(Panel& p, Ui& ui, gt3r::UiRect area) {
    gt3r::MenuClip clip(ui, area);
    ui.fill(area.x, area.y, area.w, area.h, ui.palette().dark);
    Details d(*this, p, ui, area);
    switch (preview_.page) {
    case Page::List: case Page::Create: d.setup(); break;
    case Page::Hall: case Page::Halls: d.hall(); break;
    case Page::Event: case Page::Round: case Page::Overrides: d.event(); break;
    case Page::Dealers: case Page::Dealer: case Page::Offer:
    case Page::Used: case Page::Week: case Page::UsedOffer: d.stock(); break;
    default: d.campaign(); break;
    }
    p.details.layout(area, d.y - d.top + 24, 25);
    p.details.draw(ui);
}

} // namespace gt4r::campaign
