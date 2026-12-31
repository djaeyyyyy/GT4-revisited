#include "gt4r/campaign/resolve_internal.h"

#include <algorithm>
#include <utility>

namespace gt4r::campaign::detail {

void Resolver::dealer(const Ini& ini) {
    const auto id = get(ini, "dealer", "id"), source = get(ini, "dealer", "source");
    if (!valid_id(id) || out.dealer(id)) return issue("id", "Invalid or duplicate dealer ID " + id);
    Dealer d;
    if (!source.empty() && source != "none") {
        const auto [type, key] = parts(source);
        if (type == "disc") {
            const auto* stock = out.catalog->dealer(key);
            if (!stock) return issue("source", "Missing disc inventory " + key);
            d.maker = stock->maker, d.page = stock->page;
            for (const auto& label : stock->cars) d.cars.push_back({label, {}, {}});
        } else if (type == "campaign") {
            const auto [pack, entry] = parts(key, '/');
            const auto* base = parent(pack);
            if (!base) return;
            const auto* page = base->dealer(entry);
            if (!page) return issue("source", "Missing dealer " + source);
            d = *page;
        } else return issue("source", "Expected disc:maker.page, campaign:id/dealer or none");
    }
    d.id = id, d.file = path, d.source = source;
    d.maker = get(ini, "dealer", "maker", d.maker), d.page = get(ini, "dealer", "page", d.page);
    if (!valid_id(d.maker) || page_module(d.page).empty()) return issue("dealer", "Expected a maker and a new, legendary or complete page");
    maker(d.maker, "maker");
    for (const auto& placed : out.dealers)
        if (placed.key() == d.key()) return issue("dealer", "Duplicate " + d.key() + " in " + placed.file);
    d.gate = gate(ini, "dealer", d.gate);
    auto find = [&](const std::string& label) {
        return std::find_if(d.cars.begin(), d.cars.end(), [&](const auto& o) { return o.car == label; });
    };
    auto listed = [&](const std::string& text) {
        for (const auto& label : values(text)) {
            if (find(label) != d.cars.end()) issue("cars", "Duplicate offer " + label);
            else d.cars.push_back({label, {}, {}});
        }
    };
    if (const auto cars = ini.get("dealer", "cars")) {
        const auto inherited = std::exchange(d.cars, {});
        listed(*cars);
        for (auto& o : d.cars) {
            const auto it = std::find_if(inherited.begin(), inherited.end(), [&](const auto& src) { return src.car == o.car; });
            if (it != inherited.end()) o = *it;
        }
    }
    for (const auto& label : values(get(ini, "dealer", "remove"))) {
        const auto it = find(label);
        if (it == d.cars.end()) issue("remove", "No offer for " + label);
        else d.cars.erase(it);
    }
    listed(get(ini, "dealer", "add"));
    for (auto& o : d.cars) car(o.car, "cars");
    for (const auto& section : ini.sections()) {
        if (section.name.empty() || section.name == "dealer") continue;
        const auto [type, name] = parts(section.name);
        const auto it = find(name);
        if (type != "offer" || it == d.cars.end()) {
            issue(section.name, "Choose a car listed by this dealer");
            continue;
        }
        if (auto price = ini.get(section.name, "price")) {
            if (*price == "disc" || price->empty()) it->price.reset();
            else it->price = u32(number(*price, section.name + " price", 0, 999999999));
        }
        it->gate = gate(ini, section.name, it->gate);
    }
    out.dealers.push_back(std::move(d));
}

void Resolver::used(const Ini& ini, int week) {
    const bool has_parent = out.rules.weeks.count(week);
    auto& dest = out.rules.weeks[week];
    const auto source = get(ini, "week", "source", has_parent ? "parent" : out.rules.used ? "disc" : "none");
    if (source != "disc" && source != "none" && source != "parent") issue("source", "Expected disc, parent or none");
    dest.file = path;
    std::map<int, UsedOffer> rows;
    if (source == "parent") {
        if (!has_parent) issue("source", "This week has no parent schedule");
        for (auto& o : dest.offers) rows[o.slot] = std::move(o);
    } else dest.inherit = source == "disc";
    dest.offers.clear();
    if (source == "disc" && out.catalog->used_week) {
        try {
            for (auto& o : out.catalog->used_week(week)) rows[o.slot] = std::move(o);
        } catch (const std::exception& ex) {
            issue("source", ex.what());
        }
    }
    dest.source_slots.clear();
    for (const auto& [id, o] : rows) dest.source_slots.insert(id);
    std::set<int> seen;
    for (const auto& section : ini.sections()) {
        const auto& key = section.name;
        if (key.empty() || key == "week") continue;
        auto [type, slot] = parts(key);
        if (type != "offer") {
            issue(key, "Expected [offer:slot]");
            continue;
        }
        const int id = number(slot, key, 0, 255);
        if (!seen.insert(id).second) issue(key, "Duplicate used lot slot");
        if (flag(get(ini, key, "remove", "no"), key)) {
            if (!rows.erase(id)) issue(key, "There is no offer to remove at this slot");
            continue;
        }
        const bool added = !rows.count(id);
        auto& o = rows[id];
        o.slot = id;
        const auto label = get(ini, key, "car", o.car);
        if (o.car != label) o.paint = -1;
        o.car = label;
        if (!o.car.empty()) car(o.car, key);
        auto field = [&](const char* k, int hi, std::optional<int> inherited) -> std::optional<int> {
            if (const auto text = ini.get(key, k)) {
                if (*text == "disc") return {};
                return number(*text, key + " " + k, 0, hi);
            }
            return inherited;
        };
        const auto lot = ini.get(key, "lot");
        if (lot) o.lot = number(*lot, key + " lot", 0, 2);
        o.km = field("mileage", 100000, o.km), o.price = field("price", 999999999, o.price);
        if (const auto color = ini.get(key, "paint")) {
            o.paint = number(*color, key + " paint", -1, 254);
            paint(o.car, o.paint, key + " paint");
        }
        if (o.car.empty() || (added && (!lot || !o.price))) issue(key, "A new offer needs car, lot and price");
        o.gate = gate(ini, key, o.gate);
    }
    int counts[3]{};
    for (auto& [id, o] : rows) {
        if (++counts[o.lot] > (o.lot == 2 ? 96 : 80)) issue("lot", "Too many cars for used lot " + std::to_string(o.lot));
        dest.offers.push_back(std::move(o));
    }
}

} // namespace gt4r::campaign::detail
