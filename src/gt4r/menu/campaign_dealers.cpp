#include "gt4r/menu/campaign_menus.h"

#include "gt4r/menu/runtime_internal.h"

#include <algorithm>
#include <charconv>

namespace gt4r::menu {
using script::Module;
using script::Value;

namespace {

const campaign::Dealer* counter(const GameNatives& n, const std::string& maker, std::string page) {
    if (page == "legend") page = "legendary";
    if (page == "tuner") page = "complete";
    for (const auto& d : n.config.campaign->dealers)
        if (d.maker == maker && d.page == page) return &d;
    return nullptr;
}

const campaign::Offer* find_offer(const campaign::Dealer& d, const std::string& label) {
    for (const auto& o : d.cars)
        if (o.car == label) return &o;
    return nullptr;
}

std::string current(GameNatives& n, const char* field) {
    const auto v = n.rt.vm().lookup(std::string("GTmodeProject::BuyCarRoot::current_") + field);
    return v.kind == script::Kind::String ? v.to_string() : "";
}

void replace(const std::shared_ptr<Module>& data, const std::string& key, std::vector<Value> cars) {
    auto put = [&](const std::string& field, const Value& value) {
        if (const auto slot = data->find(key + field)) slot->value = value;
        else data->define(key + field, value);
    };
    put("_carnum", Value::integer(s32(cars.size())));
    put("_carlist", Value::array(std::move(cars)));
}

std::string used_lock(GameNatives& n, int row) {
    const auto& stock = campaign_menus(n).used;
    if (const auto it = stock.find(row); it != stock.end() && !it->second->gate.empty())
        return campaign_progress(n).explain(it->second->gate, *n.config.campaign);
    return {};
}

} // namespace

void campaign_dealers(GameNatives& n, const std::shared_ptr<Module>& into) {
    for (const std::string page : {"new", "legendary", "complete"}) {
        const auto var = into->find(campaign::page_module(page));
        const auto data = var ? var->value.as<Module>() : nullptr;
        if (!data) continue;
        // The script checks both the count and the list. Close counters absent
        // from this career, including dealers added by unrelated car packs.
        for (auto& [key, slot] : data->members) {
            if (!slot) continue;
            if (key.ends_with("_carlist")) slot->value = Value::array({});
            else if (key.ends_with("_carnum")) slot->value = Value::integer(0);
        }
        for (const auto& d : n.config.campaign->dealers) {
            if (page != d.page) continue;
            std::vector<Value> cars;
            for (const auto& o : d.cars) cars.push_back(Value::string(o.car));
            replace(data, d.maker, std::move(cars));
        }
    }
}

// Only the dealer's purchase flow sees the asking price. Regulations, the
// garage, GT Auto, prizes and the tune shop keep the original car value.
std::optional<u32> campaign_price(GameNatives& n, const std::string& label) {
    const auto* page = n.rt.current_page();
    if (!page || n.rt.project_name() != "gtmode" ||
        (page->name != "BuyCarRoot" && page->name != "BuyCarDialog" && page->name != "DealerRoot")) return {};
    const auto* d = counter(n, current(n, "gpb"), current(n, "type"));
    if (d)
        if (const auto* o = find_offer(*d, label)) return o->price;
    return {};
}

std::string campaign_dealer_lock(GameNatives& n, LiveWidget& page, LiveWidget& w) {
    const auto& c = *n.config.campaign;
    const campaign::Dealer* d = nullptr;
    if (page.name == "TopRoot") {
        const int lot = w.name == "UsedCarAsia" ? 0 : w.name == "UsedCarUSA" ? 1 : w.name == "UsedCarEU" ? 2 : -1;
        if (lot < 0) return {};
        const auto it = c.rules.weeks.find(int((n.state().today - GameState::kFirstDay) / 7 % 100));
        if (it == c.rules.weeks.end() ? c.rules.used : std::any_of(it->second.offers.begin(), it->second.offers.end(),
                                                                [lot](const auto& o) { return o.lot == lot; })) return {};
        return "There are no cars for sale here this week.";
    }
    if (page.name == "UsedCarRoot") {
        const auto i = w.find("idx");
        return i ? used_lock(n, n.rt.vm().integer(i->value)) : "";
    }
    if (page.name == "DealerRoot") {
        const auto& stack = n.state().menu_stack;
        if (stack.empty()) return {};
        if (w.name == "New") d = counter(n, stack.back(), "new");
        else if (w.name == "Legend") d = counter(n, stack.back(), "legendary");
        else if (w.name == "Complete") d = counter(n, stack.back(), "complete");
    } else {
        if (w.name == "Cancel" || w.name == "Exit" || w.name == "Back") return {};
        const auto type = current(n, "type");
        if (type == "used") return used_lock(n, n.rt.vm().integer(n.rt.vm().lookup("GTmodeProject::BuyCarRoot::current_idx")));
        d = counter(n, current(n, "gpb"), type);
    }
    if (!d) return {};
    if (!d->gate.empty())
        if (const auto why = campaign_progress(n).explain(d->gate, c); !why.empty()) return why;
    if (page.name != "DealerRoot")
        if (const auto* o = find_offer(*d, current(n, "car")); o && !o->gate.empty()) return campaign_progress(n).explain(o->gate, c);
    return {};
}

void campaign_used_week(GameNatives& n, const std::string& name, const std::shared_ptr<Module>& into) {
    const auto var = into ? into->find("UsedCarData") : nullptr;
    const auto data = var ? var->value.as<Module>() : nullptr;
    if (!data || name.size() < 4) return;
    auto& menus = campaign_menus(n);
    menus.used.clear(), menus.used_slots.clear();
    int week = 0;
    const auto end = name.data() + name.size();
    if (std::from_chars(end - 4, end, week).ptr != end) return;
    const auto& rules = n.config.campaign->rules;
    const auto it = rules.weeks.find(week);
    if (it == rules.weeks.end() && rules.used) return;
    for (int lot = 0; lot < 3; ++lot) {
        std::vector<Value> cars, paints;
        if (it != rules.weeks.end()) {
            for (const auto& o : it->second.offers) {
                if (o.lot != lot) continue;
                const int row = lot * 80 + int(cars.size());
                menus.used_slots[row] = o.slot;
                menus.used[row] = &o;
                cars.push_back(Value::string(o.car));
                // makeUsed receives the row's color as text. Use the range
                // below -1 (random) to pass a private row index to that native.
                // This works with repeated labels and arbitrary display order.
                paints.push_back(Value::string(std::to_string(-2 - row)));
            }
        }
        const auto suffix = "_0" + std::to_string(lot);
        replace(data, "usedcar" + suffix, std::move(cars));
        replace(data, "color" + suffix, std::move(paints));
    }
}

int campaign_used_slot(GameNatives& n, int index) {
    const auto& slots = campaign_menus(n).used_slots;
    const auto it = slots.find(index);
    return it == slots.end() ? index : it->second;
}

std::optional<int> campaign_make_used(GameNatives& n, s32& seed, s32& paint, s32& meters) {
    if (paint >= -1 || paint < -257) return {};
    const int row = -2 - paint;
    const auto& offers = campaign_menus(n).used;
    const auto it = offers.find(row);
    if (it == offers.end()) return {};
    const auto& o = *it->second;
    // The scripts advance the random seed once per list row. Keep the
    // unfiltered position so closing a gap won't change later odometers.
    const int step = n.config.campaign->catalog->disc.mod == DiscMod::SpecII ? 311 : 111;
    seed = s32(u32(seed) + u32(step * (o.slot - row)));
    paint = o.paint;
    if (o.km) meters = *o.km * 1000;
    return o.price;
}

} // namespace gt4r::menu
