#include "gt4r/app/campaign_creator.h"

#include "gt4r/formats/db/mod_makers.h"
#include "gt4r/formats/db/specdb.h"

#include <algorithm>

namespace gt4r::campaign {

std::string Creator::counter_name(const std::string& maker, const std::string& page) const {
    const auto it = makers_.find(maker);
    return (it == makers_.end() ? display_name(maker) : it->second) + "  /  " + display_name(page) + " cars";
}

namespace {

std::vector<std::string> labels(const Dealer& d) {
    std::vector<std::string> list;
    for (const auto& o : d.cars) list.push_back(o.car);
    return list;
}

std::string asking_price(const CarCatalog& cars, const Offer& o) {
    if (o.price) return credits(*o.price);
    const auto* car = cars.find(o.car);
    return car ? credits(car->price) + " (list)" : "List price";
}

std::string week_name(int n) {
    return "Week " + std::to_string(n + 1) + "    Days " + std::to_string(7 * n + 1) + " to " + std::to_string(7 * n + 7);
}

std::string week_path(const Rules& rules, int n) {
    const auto it = rules.weeks.find(n);
    if (it != rules.weeks.end() && !it->second.file.empty()) return it->second.file;
    return "used/" + std::to_string(n) + ".ini";
}

const std::vector<std::string> lots{"Historic", "Early 1990s", "Late 1990s"};

} // namespace

void Creator::add_dealer(std::string maker, std::string page, std::string source) {
    for (const auto& d : career_->dealers)
        if (d.maker == maker && d.page == page) return say("This dealer already has that stock list.", true);
    const auto id = unique_id(*draft_, "dealers", maker + "_" + page);
    const auto file = "dealers/" + id + ".ini";
    if (apply({{file, dealer_reference(id, source, maker, page)}})) open(Page::Dealer, counter_name(maker, page), id);
}

void Creator::list_cars(const Dealer& d, std::vector<std::string> cars) {
    auto doc = draft_->open(d.file);
    set_stock(doc, d, cars);
    write(d.file, doc);
}

void Creator::dealer(PageRows& r, const Dealer& d) {
    const auto file = d.file, id = d.id;
    auto& p = pages_.back();
    r.heading("Dealer settings");
    button(r, "Add car", "", "choose a car", [this, id] {
        car("Add car", {}, [this, id](const PickedCar& c) {
            const auto* d = career_->dealer(id);
            if (!d) return;
            auto list = labels(*d);
            if (std::find(list.begin(), list.end(), c.label) != list.end()) return say("That car is on this list.", true);
            list.push_back(c.label);
            list_cars(*d, std::move(list));
            if (refresh_) pages_.back().focus_id = c.label;
        });
    });
    condition(r, "Stock requirements", file, "dealer", d.gate);
    button(r, "Reset stock", "", "restore source cars, prices and unlocks", [this, file] {
        auto doc = draft_->open(file);
        for (const auto* key : {"cars", "add", "remove"}) doc.remove("dealer", key);
        std::erase_if(doc.sections(), [](const auto& s) { return s.name.starts_with("offer:"); });
        write(file, doc);
    });
    button(r, "Remove stock list", "", "Stop selling these cars", [this, file, title = counter_name(d.maker, d.page)] {
        question_.ask("Remove stock list?", {title, "Owned cars stay in the garage."}, "Remove", "Cancel", [this, file] {
            if (apply({{file, std::nullopt}})) back();
        });
    });
    r.heading("Cars for sale");
    if (d.cars.empty()) r.info("No cars", "Hidden in GT Mode");
    for (const auto& o : d.cars) {
        const auto title = cars_->name(o.car);
        button(r, title, asking_price(*cars_, o), "Edit price, position and availability", [this, id, title, label = o.car] {
            open(Page::Offer, title, id, label);
        });
        if (r.selected < 0 || p.focus_id == o.car) p.focus_last();
        if (focused(r)) preview_ = {Page::Offer, id, o.car};
    }
    undo(r);
}

void Creator::dealer_pages(Panel& p) {
    auto& r = p.rows;
    const auto& rules = career_->rules;
    if (p.page == Page::Dealers) {
        button(r, "Weekly used cars", std::to_string(rules.weeks.size()) + " custom weeks", "schedule sales in the three lots", [this] {
            open(Page::Used, "Weekly used cars");
        });
        if (focused(r)) preview_ = {Page::Used};
        button(r, "Add stock list", "", "Choose a dealer and type of stock", [this] {
            std::map<std::string, std::set<std::string>> available;
            for (const auto& d : catalog_->stock) {
                if (d.page == "complete") available[d.maker].insert("complete");
                else available[d.maker].insert({"new", "legendary"});
            }
            for (const auto& h : catalog_->halls)
                if (h.id.starts_with("dealer:") && !available.count(h.id.substr(7))) available[h.id.substr(7)] = {"new", "legendary"};
            for (const auto& m : app_.db()->mod_makers().makers()) available[m.key] = {"new", "legendary"};
            for (const auto& d : career_->dealers) available[d.maker].erase(d.page);
            Options choices;
            for (const auto& [maker, pages] : available)
                for (const auto& page : pages) choices.emplace_back(maker + "." + page, counter_name(maker, page));
            choose("Add stock list", std::move(choices), [this](const auto& key) {
                const auto split = key.rfind('.');
                add_dealer(key.substr(0, split), key.substr(split + 1), catalog_->dealer(key) ? "disc:" + key : "none");
            });
        });
        r.heading("Dealer stock");
        for (const auto& d : career_->dealers) {
            const auto name = counter_name(d.maker, d.page);
            button(r, name, std::to_string(d.cars.size()) + (d.cars.size() == 1 ? " car" : " cars"), "edit stock", [this, id = d.id, name] { open(Page::Dealer, name, id); });
            if (focused(r)) preview_ = {Page::Dealer, d.id};
        }
        undo(r);
        return;
    }
    if (p.page == Page::Used) {
        r.choice("Default stock", {"Empty lots", "Disc schedule"}, size_t(rules.used), [this](size_t i) {
            set(kProgress, "progression", "used", i ? "disc" : "none");
        });
        undo(r);
        r.heading("100-week cycle");
        for (int n = 0; n < 100; ++n) {
            const auto it = rules.weeks.find(n);
            const auto value = it == rules.weeks.end() ? (rules.used ? "Disc" : "Empty") :
                (it->second.file.empty() ? "Parent    " : "") + std::to_string(it->second.offers.size()) + (it->second.offers.size() == 1 ? " car" : " cars");
            button(r, week_name(n), value, "edit week", [this, n] {
                week_stock(n);
                open(Page::Week, week_name(n), std::to_string(n));
            });
            if (focused(r)) preview_ = {Page::Week, std::to_string(n)};
        }
        return;
    }
    if (p.page == Page::Week) return week(r, std::atoi(p.id.c_str()));
    if (p.page == Page::UsedOffer) return used_offer(r, std::atoi(p.id.c_str()), std::atoi(p.key.c_str()));
    const auto* d = career_->dealer(p.id);
    if (!d) {
        r.info("Stock list removed", p.id);
        return undo(r);
    }
    if (p.page == Page::Dealer) {
        p.title = counter_name(d->maker, d->page);
        return dealer(r, *d);
    }
    const auto o = std::find_if(d->cars.begin(), d->cars.end(), [&](const auto& entry) { return entry.car == p.key; });
    if (o == d->cars.end()) {
        r.info("Car removed", p.key);
        return undo(r);
    }
    const auto id = d->id, file = d->file, section = "offer:" + o->car;
    const auto index = size_t(o - d->cars.begin());
    r.heading("Sale details");
    const auto* model = cars_->find(o->car);
    const int price = int(o->price.value_or(model ? model->price : 0));
    button(r, "Price", asking_price(*cars_, *o), "set price", [this, file, section, price] {
        number("Price in credits", price, 0, 999999999, [this, file, section](int n) { set(file, section, "price", std::to_string(n)); });
    });
    if (o->price) button(r, "Use list price", "", "charge the normal price", [this, file, section] { set(file, section, "price", "disc"); });
    condition(r, "Purchase requirements", file, section, o->gate);
    if (d->cars.size() > 1) {
        std::vector<std::string> positions;
        for (size_t i = 1; i <= d->cars.size(); ++i) positions.push_back(std::to_string(i));
        r.choice("Position", positions, index, [this, id, index](size_t i) {
            const auto* d = career_->dealer(id);
            if (!d || i == index || i >= d->cars.size()) return;
            auto list = labels(*d);
            auto moved = list[index];
            list.erase(list.begin() + long(index));
            list.insert(list.begin() + long(i), moved);
            list_cars(*d, std::move(list));
        });
    }
    if (document(file).find(section)) button(r, "Reset offer", "", "restore price and unlock", [this, file, section] {
        auto doc = draft_->open(file);
        remove_section(doc, section);
        write(file, doc);
    });
    button(r, "Remove from stock", "", "stop selling this car here", [this, id, index] {
        const auto* d = career_->dealer(id);
        if (!d) return;
        auto list = labels(*d);
        list.erase(list.begin() + long(index));
        list_cars(*d, std::move(list));
        if (refresh_) back();
    });
    undo(r);
}

const std::vector<UsedOffer>& Creator::week_stock(int n) {
    const auto& rules = career_->rules;
    const auto it = rules.weeks.find(n);
    if (it != rules.weeks.end()) return it->second.offers;
    static const std::vector<UsedOffer> empty;
    if (!rules.used || !catalog_->used_week) return empty;
    if (!stock_.count(n)) stock_.emplace(n, catalog_->used_week(n));
    return stock_.at(n);
}

Ini Creator::week_file(int n) {
    const auto& rules = career_->rules;
    auto doc = draft_->open(week_path(rules, n));
    if (!doc.get("week", "source")) {
        const auto it = rules.weeks.find(n);
        const auto source = it != rules.weeks.end() && it->second.file.empty() ? "parent" : rules.used ? "disc" : "none";
        doc.set("week", "source", source);
    }
    return doc;
}

void Creator::week(PageRows& r, int n) {
    const auto& rules = career_->rules;
    const auto path = week_path(rules, n);
    const auto& stock = week_stock(n);
    const auto local = rules.weeks.find(n);
    const auto source = local != rules.weeks.end() && local->second.file.empty() ? "parent" :
        document(path).get("week", "source").value_or(rules.used ? "disc" : "none");
    r.info("Starting stock", source == "parent" ? "Parent campaign" : source == "disc" ? "Disc" : "Empty");
    button(r, "Add used car", "", "choose a lot, car and color", [this, n, path] {
        choose("Used car lot", {{"0", lots[0]}, {"1", lots[1]}, {"2", lots[2]}}, [this, n, path](const auto& which) {
            const int lot = std::atoi(which.c_str());
            const auto& stock = week_stock(n);
            if (std::count_if(stock.begin(), stock.end(), [&](const auto& o) { return o.lot == lot; }) >= (lot == 2 ? 96 : 80))
                return say("This lot is full.", true);
            // Reuse a removed slot only when all previously unused ones are taken.
            std::set<int> taken;
            for (const auto& o : stock) taken.insert(o.slot);
            const auto& doc = document(path);
            int slot = -1;
            for (int i = 0; i < 256; ++i) {
                const int candidate = (lot * 80 + i) % 256;
                if (taken.count(candidate)) continue;
                if (slot < 0) slot = candidate;
                if (!doc.find("offer:" + std::to_string(candidate))) { slot = candidate; break; }
            }
            if (slot < 0) return say("This week has no free slots.", true);
            car("Used car", {}, [this, n, slot, path, lot](const auto& c) {
                const auto section = "offer:" + std::to_string(slot);
                const auto* model = cars_->find(c.label);
                auto doc = week_file(n);
                remove_section(doc, section);
                doc.set(section, "lot", std::to_string(lot));
                doc.set(section, "car", c.label);
                doc.set(section, "paint", std::to_string(c.paint));
                doc.set(section, "price", std::to_string(model ? model->price : 0));
                if (write(path, doc)) open(Page::UsedOffer, "Used car", std::to_string(n), std::to_string(slot));
            }, true);
        });
    });
    button(r, "Replace week", "", "start from an empty week or the disc", [this, path] {
        choose("Replace this week's stock", {{"none", "Empty all three lots"}, {"disc", "Use disc stock"}, {"reset", "Reset to schedule"}},
               [this, path](const auto& action) {
            if (action == "reset") apply({{path, std::nullopt}});
            else {
                Ini doc;
                doc.set("week", "source", action);
                write(path, doc);
            }
        });
    });
    undo(r);
    for (size_t lot = 0; lot < lots.size(); ++lot) {
        r.heading(lots[lot]);
        for (const auto& o : stock) {
            if (o.lot != int(lot)) continue;
            button(r, cars_->name(o.car), o.price ? credits(*o.price) : "Disc price", "edit used car", [this, n, slot = o.slot] {
                open(Page::UsedOffer, "Used car", std::to_string(n), std::to_string(slot));
            });
            if (focused(r)) preview_ = {Page::UsedOffer, std::to_string(n), std::to_string(o.slot)};
        }
    }
}

void Creator::used_offer(PageRows& r, int n, int slot) {
    const auto& rules = career_->rules;
    const auto path = week_path(rules, n);
    const auto& stock = week_stock(n);
    const auto o = std::find_if(stock.begin(), stock.end(), [&](const auto& row) { return row.slot == slot; });
    if (o == stock.end()) {
        r.info("Offer removed", std::to_string(slot));
        return undo(r);
    }
    pages_.back().title = cars_->name(o->car);
    const auto section = "offer:" + std::to_string(slot);
    const auto week = rules.weeks.find(n);
    const bool inherited = week == rules.weeks.end() || week->second.source_slots.count(slot);
    const auto change = [this, n, path, section](const std::string& key, const std::string& value) {
        auto doc = week_file(n);
        doc.set(section, key, value);
        write(path, doc);
    };
    r.info("Permanent slot", std::to_string(slot));
    button(r, "Car", cars_->name(o->car), "change car or color", [this, n, section, path, label = o->car] {
        car("Used car", label, [this, n, path, section](const auto& c) {
            auto doc = week_file(n);
            doc.set(section, "car", c.label);
            doc.set(section, "paint", std::to_string(c.paint));
            write(path, doc);
        }, true);
    });
    const int paint = o->paint < 0 ? -1 : cars_->place(o->car, o->paint);
    r.info("Color", o->paint < 0 ? "Random" : paint < 0 ? "Color " + std::to_string(o->paint + 1) : cars_->paints(o->car)[size_t(paint)].name);
    r.choice("Lot", lots, size_t(o->lot), [change](size_t i) { change("lot", std::to_string(i)); });
    button(r, "Price", o->price ? credits(*o->price) : "Disc price", "set price", [this, change, price = o->price] {
        number("Price in credits", price.value_or(-1), 0, 999999999, [change](int x) { change("price", std::to_string(x)); });
    });
    if (o->price && inherited) button(r, "Use disc price", "", "recalculate price", [change] { change("price", "disc"); });
    button(r, "Mileage", o->km ? std::to_string(*o->km) + " km" : "Disc mileage", "set odometer", [this, change, km = o->km] {
        number("Kilometers", km.value_or(-1), 0, 100000, [change](int x) { change("mileage", std::to_string(x)); });
    });
    if (o->km) button(r, "Use disc mileage", "", "recalculate mileage", [change] { change("mileage", "disc"); });
    condition(r, "Purchase requirements", path, section, o->gate, cars_->name(o->car));
    if (inherited && document(path).find(section)) button(r, "Reset offer", "", "restore the original car and price", [this, n, path, section] {
        auto doc = week_file(n);
        remove_section(doc, section);
        write(path, doc);
    });
    button(r, "Remove offer", "", "remove from this week", [this, n, path, section, inherited] {
        auto doc = week_file(n);
        remove_section(doc, section);
        if (inherited) doc.set(section, "remove", "yes");
        if (write(path, doc)) back();
    });
    undo(r);
}

} // namespace gt4r::campaign
