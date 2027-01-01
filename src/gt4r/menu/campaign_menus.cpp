#include "gt4r/menu/campaign_menus.h"

#include "gt4r/menu/prize_roulette.h"
#include "gt4r/menu/runtime_internal.h"

#include "base/config.h"

#include <algorithm>
#include <cmath>

namespace gt4r::menu {
using script::Kind;
using script::Module;
using script::Value;
using script::Vm;

CampaignMenus& campaign_menus(GameNatives& n) {
    if (!n.campaign_menus) n.campaign_menus = std::make_shared<CampaignMenus>();
    return *n.campaign_menus;
}

campaign::Progress campaign_progress(GameNatives& n) {
    const auto& c = *n.config.campaign;
    const auto& s = n.state();
    return campaign::progress(c, [&](const std::string& code) {
        if (const auto r = c.records.find(code); r != c.records.end()) {
            const auto it = s.mod_race_units.find(r->second);
            return it == s.mod_race_units.end() ? 0xFFF0u : it->second;
        }
        const auto unit = n.database->race_unit(code);
        return unit < 0 ? 0xFFF0u : s.race_units[size_t(unit)];
    });
}

std::string campaign_lock(GameNatives& n, const campaign::Event& e) {
    const auto& c = *n.config.campaign;
    const auto p = campaign_progress(n);
    if (const auto it = c.rules.halls.find(e.hall); it != c.rules.halls.end() && !p.allows(it->second)) return p.explain(it->second, c);
    // The editor can save the World Championship prerequisites as individual wins.
    // Count outstanding wins by hall for both forms, keeping the final event's name.
    if (e.id == c.rules.world && !e.gate.any) {
        std::set<std::string> left;
        for (const auto& g : e.gate.conditions) {
            if (p.meets(g)) continue;
            if (g.kind != campaign::Goal::Win) return p.explain(e.gate, c);
            left.insert(g.id);
        }
        if (left.size() > 1) {
            int beginner = 0, professional = 0;
            for (const auto& event : c.events) {
                if (!left.count(event.id)) continue;
                if (event.hall == "beginner") ++beginner;
                else if (event.hall == "professional") ++professional;
                else return p.explain(e.gate, c);
            }
            return "Required wins remaining\nBeginner  " + std::to_string(beginner) + "     Professional  " + std::to_string(professional);
        }
    }
    return p.explain(e.gate, c);
}

namespace {

std::string map_name(const campaign::Hall& h) {
    if (h.id == "rally") return "Rally";
    if (h.id == "endurance") return "Endurance";
    return h.header;
}

bool has_events(const campaign::Resolved& c, const std::string& hall) {
    return std::any_of(c.events.begin(), c.events.end(), [&](const auto& e) { return e.hall == hall; });
}

void install_statistics(GameNatives& n) {
    const auto m = n.rt.vm().lookup("GTmodeProject").as<Module>();
    if (!m) return;
    for (const std::string name : {"getRaceEventRecordStatistics", "canEntryEndurance", "canEntryExtreme", "canEntryGTWorldChamp"}) {
        const auto slot = m->find(name);
        const auto f = slot ? slot->value.as<script::Function>() : nullptr;
        if (!f || f->native) continue;
        slot->value = Vm::native(name, [&n, name](Vm&, const Value&, script::Args) {
            const auto& c = *n.config.campaign;
            const auto p = campaign_progress(n);
            if (name == "getRaceEventRecordStatistics") return Value::array({Value::integer(p.permille()), Value::integer(p.points)});
            if (name == "canEntryGTWorldChamp") {
                const auto* e = c.event(c.rules.world);
                // Spec II checks International B separately at the Extreme Hall entrance.
                if (c.catalog->disc.mod == DiscMod::SpecII) return Value::integer(e && p.allows(e->gate));
                return Value::integer(e && p.allows(*e, c.rules));
            }
            const std::string hall = name == "canEntryExtreme" ? "extreme" : "endurance";
            const auto it = c.rules.halls.find(hall);
            return Value::integer(has_events(c, hall) && (it == c.rules.halls.end() || p.allows(it->second)));
        });
    }
}

void titles(Runtime& rt, const campaign::Event& e, const campaign::Catalog& catalog) {
    if (e.uses_original_codes()) return;
    const auto page = rt.vm().lookup("GTmodeProject::EventHallRoot");
    const auto original = e.from_disc() ? e.original.substr(0, e.original.size() - 5) : "";
    const auto add = [&](const std::string& table, std::string value, const auto& localized) {
        if (value.empty() && !original.empty() && !e.overrides("event", table == "EventName" ? "title" : "description"))
            value = rt.translate(page, table, original);
        if (value == original) value.clear();
        if (value.empty() && table == "EventName") value = e.title(catalog);
        const auto set = [&](const std::string& name) {
            // The VM displays a missing translation's key literally.
            rt.add_text(table, name, value);
            for (const auto& [lang, text] : localized) rt.add_localized_text(table, name, lang, text);
        };
        set(e.series);
        if (!e.def.level.empty() && e.series.size() > 2) set(e.series.substr(0, e.series.size() - 2));
    };
    add("EventName", e.def.title, e.def.titles);
    add("EventInfo", e.def.description, e.def.descriptions);
}

// The hall looks up RecordUnit_<round count> and fills in the children
// Stage_1, Stage_2, ... from the actual results. Supply any missing sizes
// using its single-race medal. Keep the layouts already on this disc.
void championship_layouts(Runtime& rt, const campaign::Resolved& c) {
    const auto hidden = rt.vm().lookup("GTmodeProject::EventHallRoot::hidden").as<LiveWidget>();
    if (!hidden) return;
    const auto row = hidden->child("RecordUnit_5"), item = hidden->child("RecordItem"), stub = hidden->child("TicketStubShort");
    const auto records = stub ? stub->child("records") : nullptr;
    if (!row || !item || !records) return;
    const auto box = records->data.rect("geometry");
    if (!box || box->w <= 0 || box->h <= 0) return;
    for (const auto& e : c.events) {
        if (!e.def.championship || e.rounds.empty()) continue;
        const int count = int(e.rounds.size());
        const auto name = "RecordUnit_" + std::to_string(count);
        if (hidden->child(name)) continue;
        const int columns = std::max(5, int(std::ceil(std::sqrt(count * box->w / box->h))));
        const int rows = (count + columns - 1) / columns;
        const float size = std::min(box->w / columns, box->h / rows);
        auto layout = row->copy();
        layout->remove_children();
        layout->rename(name);
        layout->set_property("h", Value::number(rows * size));
        for (int i = 0; i < count; ++i) {
            auto stage = item->copy();
            stage->rename("Stage_" + std::to_string(i + 1));
            stage->set_property("x", Value::number((i % columns) * size));
            stage->set_property("y", Value::number((i / columns) * size));
            stage->set_property("w", Value::number(size));
            stage->set_property("h", Value::number(size));
            layout->append(stage);
        }
        hidden->append(layout);
    }
}

void replace_events(GameNatives& n, const std::shared_ptr<Module>& data, const Value& info) {
    auto& menus = campaign_menus(n);
    const auto& c = *n.config.campaign;
    const auto all = data->find("AllEvents");
    if (!all || !all->value.items() || data == menus.events.lock()) return;
    menus.events = data;
    championship_layouts(n.rt, c);
    std::vector<Value> pages;
    std::set<std::string> seen;
    auto build = [&](const std::string& id, const std::string& name, const std::string& header) {
        if (!seen.insert(id).second) return;
        std::vector<Value> items{Value::string(header)};
        for (const auto& e : c.events) {
            if (e.hall != id) continue;
            titles(n.rt, e, *c.catalog);
            const Value args[] = {Value::string(e.item)};
            items.push_back(n.rt.vm().call(info, args));
        }
        const bool empty = items.size() == 1;
        if (empty && id.starts_with("dealer:")) {
            data->members.erase(name); // the one-make button tests for the member
            return;
        }
        Value list = Value::array(std::move(items));
        if (const auto v = data->find(name)) v->value = list;
        else data->define(name, list);
        if (!empty) pages.push_back(list);
    };
    for (const auto& h : c.catalog->halls) build(h.id, h.list, h.header);
    for (const auto& e : c.events)
        if (e.hall.starts_with("dealer:")) build(e.hall, campaign::list_name(e.hall), "Race_" + e.hall.substr(7));
    all->value = Value::array(std::move(pages));
}

const campaign::Event* ticket_event(GameNatives& n, LiveWidget& w) {
    const auto info = w.find("event_info");
    if (!info) return nullptr;
    return n.config.campaign->by_code(n.rt.vm().attribute(info->value, "race_code").to_string());
}

// At 99 rounds the hall leaves the short ticket's records empty even
// with the layout present. Let the same per-round renderer fill it.
void missing_championship_records(GameNatives& n, LiveWidget& list) {
    auto& vm = n.rt.vm();
    for (const auto& item : list.children) {
        const auto stub = item->child("TicketStubShort");
        const auto records = stub ? stub->child("records") : nullptr;
        if (!records || !records->children.empty()) continue;
        const auto* e = ticket_event(n, *item);
        if (!e || !e->def.championship) continue;
        const auto layout = vm.lookup("GTmodeProject::EventHallRoot::hidden::RecordUnit_" +
                                      std::to_string(e->rounds.size())).as<LiveWidget>();
        const auto render = vm.lookup("GTmodeProject::EventHallRoot::set_record");
        if (!layout || render.kind != Kind::Function) continue;
        const auto row = layout->copy();
        row->set_property("y", Value::number((records->get("h").as_float() - row->get("h").as_float()) / 2));
        records->append(row);
        for (size_t i = 0; i < e->rounds.size(); ++i) {
            const auto stage = row->child("Stage_" + std::to_string(i + 1));
            if (!stage) continue;
            const Value args[] = {n.rt.context(), Value::of(Kind::Module, stage), Value::string(e->rounds[i].code)};
            vm.call(render, args);
        }
    }
}

std::string requirement(GameNatives& n, LiveWidget& page, LiveWidget& w) {
    const auto& c = *n.config.campaign;
    if (page.name == "EventHallRoot") {
        if (const auto* e = ticket_event(n, w)) return campaign_lock(n, *e);
    } else if (page.name == "TopRoot" || page.name == "EventHallPopup") {
        if (w.name.starts_with("UsedCar")) return campaign_dealer_lock(n, page, w);
        if (w.name == "Mission" && c.rules.missions.empty()) return "This campaign has no missions.";
        // Spec II's shortcut calls the map button directly, skipping the map's input checks.
        const auto shortcut = page.name == "EventHallPopup" ? gt3r::to_lower(w.name) : std::string();
        for (const auto& h : c.catalog->halls)
            if (shortcut.empty() ? map_name(h) == w.name : h.id == shortcut) {
                if (!has_events(c, h.id)) return "This campaign has no events here.";
                const auto it = c.rules.halls.find(h.id);
                if (it != c.rules.halls.end()) return campaign_progress(n).explain(it->second, c);
            }
    } else if (page.name == "DealerRoot" || page.name == "BuyCarRoot" || page.name == "BuyCarDialog" || page.name == "UsedCarRoot") {
        return campaign_dealer_lock(n, page, w);
    } else if (page.name == "MissionRoot") {
        const auto idx = w.find("idx");
        if (!idx) return {};
        const auto it = c.rules.missions.find(campaign::mission_label(n.rt.vm().integer(idx->value)));
        if (it == c.rules.missions.end()) return "This mission is unavailable.";
        return campaign_progress(n).explain(it->second, c);
    } else if (page.name == "LicenseRoot" || page.name == "LicenseDetailRoot") {
        const auto test = w.find("license");
        const auto id = campaign::license_id(test ? test->value.to_string().substr(0, 3) : w.name);
        if (id.empty()) return {};
        const auto it = c.rules.licenses.find(id);
        if (it == c.rules.licenses.end()) return "This license is unavailable.";
        return campaign_progress(n).explain(it->second, c);
    }
    return {};
}

void hide(LiveWidget& w) {
    w.set("visible", Value::integer(0));
    w.state |= kInsensitive;
}

// The mission page lays out two cards per column. Compact into the same
// positions, keeping the original mission number on each surviving widget.
// The page is reused when a driver returns from a mission.
void missions(Runtime& rt, LiveWidget& space, const campaign::Resolved& c) {
    if (space.find("campaign_layout")) return;
    std::vector<Rect> slots;
    std::vector<LiveWidget*> cards;
    for (const auto& w : space.children) {
        const auto idx = w->find("idx");
        const auto box = w->data.rect("geometry");
        if (!idx || !box) continue;
        slots.push_back(*box);
        const auto number = rt.vm().integer(idx->value);
        const auto id = campaign::mission_label(number);
        if (!c.rules.missions.count(id)) {
            hide(*w);
            continue;
        }
        cards.push_back(w.get());
        if (!c.rules.disc || c.rules.settings.find("mission:" + std::to_string(number))) {
            if (const auto need = w->find("need_license")) need->value = Value::string("");
            if (const auto badge = w->child("license")) hide(*badge);
        }
    }
    if (cards.empty() || slots.size() == cards.size()) return;
    space.define("campaign_layout", Value::integer(1));
    float width = 0;
    for (size_t i = 0; i < cards.size(); ++i) {
        cards[i]->set("x", Value::number(slots[i].x));
        cards[i]->set("y", Value::number(slots[i].y));
        width = std::max(width, slots[i].x + slots[i].w);
    }
    if (const auto* clip = space.parent_widget()) {
        space.set("w", Value::number(std::max(width, clip->get("w").as_float())));
        space.set("x", Value::integer(0));
    }
}

} // namespace

void campaign_lists(GameNatives& n) {
    auto& vm = n.rt.vm();
    const auto data = vm.lookup("GTmodeProject::EventData").as<Module>();
    const auto info = vm.lookup("GTmodeProject::EventInfo");
    if (!data || info.is_nil()) return;
    replace_events(n, data, info);
    install_statistics(n);
    campaign_presents(n);
    add_prize_roulette(n, n.rt);
}

// Some destinations are widgets made by the disc's scripts, including
// the individual missions. Apply omissions once they have been built.
void campaign_page(Runtime& rt) {
    if (rt.project_name() != "gtmode" || !rt.current_page()) return;
    const auto n = natives_of(rt);
    if (!n || !n->config.campaign) return;
    auto& menus = campaign_menus(*n);
    auto& page = *rt.current_page();
    auto* focus = rt.focused();
    if (!focus || (menus.page.lock().get() == &page && menus.focus.lock().get() == focus)) return;
    const auto& c = *n->config.campaign;
    // Wait until the post-race and prize screens have returned to the
    // map, so the completion message cannot interrupt either sequence.
    if (menus.ending_pending && page.name == "TopRoot" && menus.page.lock().get() != &page) {
        menus.ending_pending = false;
        const auto dialog = rt.vm().attribute(rt.project_value(), "openConfirmDialog");
        rt.queue_function(dialog, {rt.context(), Value::integer(2), Value::string("Campaign complete!\n" + c.manifest.name)}, "campaign ending");
    }
    menus.page = page.self(), menus.focus = focus->self();
    if (page.name == "TopRoot" && focus->parent_widget()) {
        for (const auto& w : focus->parent_widget()->children) {
            if (w->name == "Mission" && c.rules.missions.empty()) hide(*w);
            if (w->name == "License" && c.rules.licenses.empty()) hide(*w);
            for (const auto& h : c.catalog->halls)
                if (!h.id.starts_with("dealer:") && map_name(h) == w->name && !has_events(c, h.id)) hide(*w);
        }
    } else if (page.name == "MissionRoot" && focus->parent_widget()) {
        missions(rt, *focus->parent_widget(), c);
    } else if (page.name == "LicenseRoot" || page.name == "LicenseDetailRoot") {
        if (const auto* parent = focus->parent_widget())
            for (const auto& w : parent->children) {
                const auto test = w->find("license");
                const auto id = campaign::license_id(test ? test->value.to_string().substr(0, 3) : w->name);
                if (!id.empty() && !c.rules.licenses.count(id)) hide(*w);
            }
    } else if (page.name == "EventHallRoot") {
        // Leave the hall heading and ticket description to the disc. Entry
        // requirements belong in the dialog opened by campaign_blocked.
        if (auto* list = focus->parent_widget()) missing_championship_records(*n, *list);
    }
    if (!focus->shown() || focus->insensitive())
        if (const auto first = first_focus(page)) rt.set_focus(page, first);
}

bool campaign_blocked(Runtime& rt, LiveWidget& page, LiveWidget& w) {
    if (rt.project_name() != "gtmode") return false;
    const auto n = natives_of(rt);
    if (!n || !n->config.campaign) return false;
    const auto why = requirement(*n, page, w);
    if (why.empty()) return false;
    const auto dialog = rt.vm().attribute(rt.project_value(), "openConfirmDialog");
    rt.queue_function(dialog, {rt.context(), Value::integer(2), Value::string(why)}, "campaign requirement");
    return true;
}

} // namespace gt4r::menu
