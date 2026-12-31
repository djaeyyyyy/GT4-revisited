#include "gt4r/campaign/campaign.h"

#include "gt4r/formats/db/mod_events.h"
#include "gt4r/formats/db/race_events.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/save_editor.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cstdio>

namespace gt4r::campaign {
using script::Module;
using script::Value;

std::string license_id(std::string_view category) {
    const auto s = gt3r::to_lower(category);
    for (const auto& [id, label] : {std::pair{"b", "l0b"}, {"a", "l0a"}, {"ib", "lib"}, {"ia", "lia"}, {"s", "l0s"}, {"coffee", "l0c"}})
        if (s == id || s == label) return id;
    return {};
}

std::string mission_label(int n) {
    char s[20];
    std::snprintf(s, sizeof s, "l0m%04d", n);
    return s;
}

std::string list_name(const std::string& hall) {
    if (hall.starts_with("dealer:")) return db::mod_event_list(hall);
    for (int i = 0; i < int(db::ModEventHall::Dealer); ++i) {
        const auto id = i == 0 ? "beginner" : db::mod_event_league(db::ModEventHall(i));
        if (hall == id) return db::mod_event_list(id);
    }
    return {};
}

std::string page_module(const std::string& page) {
    if (page == "new") return "NewCarData";
    if (page == "legendary") return "LegendCarData";
    if (page == "complete") return "CompleteCarData";
    return {};
}

const DiscEvent* Catalog::event(const std::string& code) const {
    for (const auto& e : events)
        if (e.code == code) return &e;
    return nullptr;
}

const Stock* Catalog::dealer(const std::string& id) const {
    for (const auto& s : stock)
        if (s.id() == id) return &s;
    return nullptr;
}

const Hall* Catalog::hall(const std::string& id) const {
    for (const auto& h : halls)
        if (h.id == id) return &h;
    return nullptr;
}

namespace {

std::vector<UsedOffer> read_week(Disc& disc, const std::string& zone, int week) {
    gt3r::Vfs files(&disc.volume());
    script::Vm vm([&](const std::string& path) { return files.read(path + ".adc"); });
    char file[64];
    std::snprintf(file, sizeof file, "usedcar/%s_used%04d", zone.c_str(), week);
    vm.require(file);
    const auto data = vm.lookup("UsedCarData").as<Module>();
    if (!data) throw FormatError("This disc has no used car lists for week " + std::to_string(week));
    std::vector<UsedOffer> result;
    for (int lot = 0; lot < 3; ++lot) {
        const auto suffix = "_0" + std::to_string(lot) + "_carlist";
        const auto cars = data->find("usedcar" + suffix), colors = data->find("color" + suffix);
        const auto* labels = cars ? cars->value.items() : nullptr;
        const auto* paints = colors ? colors->value.items() : nullptr;
        if (!labels || !paints || labels->size() != paints->size()) throw FormatError("Invalid used car list for week " + std::to_string(week));
        for (size_t i = 0; i < labels->size(); ++i) {
            UsedOffer o;
            o.car = labels->at(i).to_string();
            o.paint = std::atoi(paints->at(i).to_string().c_str());
            o.lot = lot, o.slot = lot * 80 + int(i);
            result.push_back(std::move(o));
        }
    }
    return result;
}

} // namespace

std::shared_ptr<const Catalog> Catalog::read(Disc& disc, const std::string& zone) {
    if (disc.info().game != Game::GT4) throw FormatError("Campaigns require a GT Mode disc.");
    // No scan_mods and no data directory. Never consult or update the player's garage.
    gt3r::Vfs files(&disc.volume());
    auto read = [&files](const std::string& path) { return files.read(path); };
    menu::RuntimeConfig config;
    config.list = [&files](const std::string& dir) { return files.list_dir(dir); };
    config.program_image = [&disc] { return disc.program_image(); };
    config.region = disc.info().region, config.product = disc.info().product;
    const auto languages = menu::project_languages(config.list, "boot");
    config.language = disc.info().language;
    if (!languages.empty() && std::find(languages.begin(), languages.end(), config.language) == languages.end()) config.language = languages.front();
    menu::SaveEditor editor(read, config);
    menu::GameState fresh;
    if (!zone.empty()) fresh.options["game_zone"] = zone;
    editor.start(fresh);
    auto out = std::make_shared<Catalog>();
    out->disc = disc.info();
    out->used_week = [&disc, area = zone.empty() ? menu::game_zone_of(config.region) : zone](int week) {
        return read_week(disc, area, week);
    };
    auto& vm = editor.runtime().vm();
    auto natives = menu::natives_of(editor.runtime());
    if (!natives || !natives->db().db) throw FormatError("The GT Mode database could not be read.");
    const db::RaceEvents rows(*natives->db().db, read);
    auto module = [&](const std::string& name) { return vm.lookup("GTmodeProject::" + name).as<Module>(); };
    auto data = module("EventData");
    if (!data) throw FormatError("The disc has no GT Mode event lists.");
    // The Japanese disc lists the same Speedster cup at two dealers.
    // Match the untranslated headers, including when an array is a copy.
    std::map<std::string, Hall> by_header;
    for (const auto& [name, member] : data->members) {
        if (!member || !name.ends_with("Events") || name == "AllEvents" || name == "CourseEvents" || name == "PowerAndSpeedEvents") continue;
        const auto* items = member->value.items();
        if (!items || items->size() < 2) continue;
        std::string id = "dealer:" + name.substr(0, name.size() - 6);
        for (int i = 0; i < int(db::ModEventHall::Dealer); ++i) {
            const auto league = db::mod_event_league(db::ModEventHall(i));
            if (name == db::mod_event_list(league)) id = i == 0 ? "beginner" : league;
        }
        by_header[items->front().to_string()] = {id, name, items->front().to_string(), {}};
    }
    const auto all = data->find("AllEvents");
    const auto* lists = all ? all->value.items() : nullptr;
    size_t next = 0;
    std::set<std::string> placed;
    for (const auto& list : editor.events()) {
        auto it = by_header.end();
        while (lists && next < lists->size()) {
            const auto* items = lists->at(next++).items();
            if (!items || items->size() < 2 || vm.attribute((*items)[1], "race_code").to_string() != list.events.front().code) continue;
            it = by_header.find(items->front().to_string());
            break;
        }
        if (it == by_header.end()) throw FormatError("Unknown GT Mode list for " + list.events.front().code);
        Hall hall = it->second;
        hall.title = list.title;
        out->halls.push_back(hall);
        for (const auto& item : list.events) {
            DiscEvent e;
            e.code = item.code, e.title = item.name, e.hall = hall.id, e.championship = item.championship;
            e.placement = e.code;
            if (!placed.insert(e.code).second) e.placement += "_" + hall.list.substr(0, hall.list.size() - 6);
            if (item.prize_ending || e.code.starts_with("pr_gtworld_")) out->world = e.code;
            const auto stem = e.code.substr(0, e.code.size() - 5);
            if (e.hall == "rally") e.level = stem.ends_with("_e") ? "easy" : stem.ends_with("_n") ? "normal" : stem.ends_with("_h") ? "hard" : "";
            for (const auto& r : item.races) {
                const auto row = db::find_event(rows, r.label, config.region);
                if (!row) throw FormatError("Could not read round " + r.label + " of " + e.code);
                DiscRound round;
                round.code = row->label, round.course = row->course, round.title = r.name;
                round.laps = row->laps, round.minutes = row->time_limit, round.grid = row->grid, round.license = row->need_license;
                round.prizes.assign(row->prize.begin(), row->prize.end());
                e.rounds.push_back(std::move(round));
            }
            out->events.push_back(std::move(e));
        }
    }
    for (const std::string page : {"new", "legendary", "complete"}) {
        const auto lists = module(page_module(page));
        if (!lists) continue;
        for (const auto& [key, var] : lists->members) {
            if (!var || !key.ends_with("_carlist")) continue;
            const auto* cars = var->value.items();
            if (!cars) continue;
            Stock counter;
            counter.maker = key.substr(0, key.size() - 8), counter.page = page;
            for (const auto& car : *cars)
                if (car.kind == script::Kind::String) counter.cars.push_back(car.as_string());
            out->stock.push_back(std::move(counter));
        }
    }
    for (const auto& car : editor.cars()) out->cars[car.label] = car.name, out->prices[car.label] = car.price;
    for (const auto& course : natives->db().courses) out->courses[course.label] = course.name.empty() ? course.label : course.name;
    for (const auto& course : editor.courses())
        if (!course.name.empty()) out->courses[course.label] = course.name;
    for (const auto& license : editor.licenses())
        for (const auto& t : license.tests) out->licenses[license_id(license.category)].push_back(t.label);
    for (const auto& mission : editor.missions()) out->missions[mission.label] = mission.name;
    const Value conditions = vm.lookup("GTmodeProject::PresentData::condition_carlist");
    if (const auto* list = conditions.items()) {
        const Value make = vm.lookup("GTmodeProject::PresentRoot::makeColumn");
        for (size_t i = 0; i < list->size(); ++i) {
            const Value arg[] = {Value::integer(s32(i))};
            vm.instructions = 0;
            const auto col = vm.call(make, arg);
            const auto* fields = col.items();
            if (!fields || fields->size() < 5) continue;
            auto str = [&](size_t k) { return (*fields)[k].is_nil() ? std::string() : (*fields)[k].to_string(); };
            Award award{str(0) + "." + str(1) + "." + str(2), str(0), str(1), str(2), str(3), str(4)};
            std::replace(award.id.begin(), award.id.end(), ',', '-');
            out->awards.push_back(std::move(award));
        }
    }
    if (out->events.empty() || out->stock.empty()) throw FormatError("The disc's GT Mode lists are incomplete.");
    return out;
}

} // namespace gt4r::campaign
