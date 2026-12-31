// The online lobby's cars (lobby_cars.h).

#include "gt4r/app/lobby_cars.h"

#include "gt4r/app/app.h"
#include "gt4r/formats/db/mod_cars.h"

#include "base/log.h"

#include <SDL3/SDL_timer.h>

#include <algorithm>

namespace gt4r {

void LobbyCars::read(App& app, std::shared_ptr<CarCatalog> catalog, std::vector<menu::GarageChoice> garage, std::vector<std::string> favorites,
                     const net::CarBuilder* builder) {
    list_.clear(), known_.clear();
    warmed_ = 0;
    garage_ = std::move(garage), favorites_ = std::move(favorites), builder_ = builder;
    catalog_ = catalog;
    if (!catalog) return;
    db::SpecDb* db = app.db();
    auto entry = [&](const CarCatalog::Car& c) {
        gt3r::PickerCar e;
        e.label = e.model = c.label, e.name = c.name, e.maker = c.maker;
        e.mod = db && db->mod_cars().def(c.label) != nullptr;
        return e;
    };
    for (size_t k = 0; k < garage_.size(); ++k)
        if (const CarCatalog::Car* c = catalog->find(garage_[k].choice.label)) {
            gt3r::PickerCar e = entry(*c);
            e.name = "Garage: " + e.name, e.garage = int(k), e.paint = garage_[k].choice.paint;
            e.wheel = garage_[k].wheel;
            list_.push_back(std::move(e));
        }
    const size_t disc = list_.size();
    for (const CarCatalog::Car& c : catalog->cars()) {
        gt3r::PickerCar e = entry(c);
        if (e.mod) e.name += " (mod)";
        list_.push_back(std::move(e));
    }
    std::stable_sort(list_.begin() + ptrdiff_t(disc), list_.end(), [](const gt3r::PickerCar& a, const gt3r::PickerCar& b) { return a.name < b.name; });
    known_.resize(list_.size());
}

std::string LobbyCars::key(int i) const {
    if (!has(i)) return {};
    const gt3r::PickerCar& e = list_[size_t(i)];
    return e.garage >= 0 ? "garage" + std::to_string(garage_[size_t(e.garage)].slot) + "." + e.label : e.label;
}

int LobbyCars::find(const std::string& k) const {
    for (int i = 0; i < count(); ++i)
        if (key(i) == k) return i;
    return -1;
}

int LobbyCars::find_disc(const std::string& label) const {
    for (int i = 0; i < count(); ++i)
        if (list_[size_t(i)].garage < 0 && list_[size_t(i)].label == label) return i;
    return -1;
}

net::CarChoice LobbyCars::choice(int i, int paint) const {
    net::CarChoice c;
    if (!has(i)) return c;
    const gt3r::PickerCar& e = list_[size_t(i)];
    if (e.garage >= 0) return garage_[size_t(e.garage)].choice;
    c.label = e.label, c.paint = u8(std::clamp(catalog_->pick(e.label, paint), 0, 127));
    return c;
}

const net::CarFacts& LobbyCars::facts(int i) const {
    std::optional<net::CarFacts>& f = known_[size_t(i)].facts;
    if (!f) f = builder_ ? builder_->facts(choice(i, 0)) : net::CarFacts{};
    return *f;
}
const std::pair<int, int>& LobbyCars::figures(int i) const {
    std::optional<std::pair<int, int>>& f = known_[size_t(i)].figures;
    if (!f) {
        const net::CarChoice c = choice(i, 0);
        f = builder_ ? std::pair{builder_->power(c), builder_->weight(c)} : std::pair{0, 0};
    }
    return *f;
}
int LobbyCars::power(int i) const { return figures(i).first; }
int LobbyCars::weight(int i) const { return figures(i).second; }

const std::vector<int>& LobbyCars::tires(int i) const {
    std::optional<std::vector<int>>& t = known_[size_t(i)].tires;
    if (!t) t = builder_ ? builder_->tire_choices(choice(i, 0)) : std::vector<int>{};
    return *t;
}
std::vector<int> LobbyCars::tires(int i, u16 mask) const {
    std::vector<int> out;
    if (has(i))
        for (int k : tires(i))
            if ((mask >> k) & 1) out.push_back(k);
    return out;
}

bool LobbyCars::favorite(const std::string& label) const { return std::find(favorites_.begin(), favorites_.end(), label) != favorites_.end(); }

std::string LobbyCars::problem(int i, const net::LobbyLimits& rules, float unit, const std::string& unit_name) const {
    if (!has(i)) return "no such car";
    const gt3r::PickerCar& e = list_[size_t(i)];
    if (!rules.any_car && e.garage < 0 && !favorite(e.label)) return "favorite cars only";
    if (rules.tires != net::kAllTires && tires(i, rules.tires).empty()) return "none of its tires are allowed";
    net::LobbyLimits r = rules;
    r.tires = net::kAllTires;
    if (std::string why = net::facts_problem(facts(i), r); !why.empty()) return why;
    return r.max_power ? net::power_problem(power(i), r, unit, unit_name) : std::string();
}

void LobbyCars::warm(double ms) {
    const Uint64 until = SDL_GetTicksNS() + Uint64(ms * 1e6);
    for (; warmed_ < count() && SDL_GetTicksNS() < until; ++warmed_) facts(warmed_), tires(warmed_), figures(warmed_);
}

// ---- The settings page's sheet

menu::SaveEditor& LobbyTuning::editor() {
    if (!editor_) {
        gt3r::Vfs* vfs = app_.vfs();
        editor_ = std::make_unique<menu::SaveEditor>([vfs](const std::string& path) { return vfs->read(path); }, menus_config(app_, "boot"));
        editor_->start(menu::GameState{});
    }
    return *editor_;
}

bool LobbyTuning::open(const std::string& label, const sim::Equipment& equipment) {
    settings_.clear();
    try {
        menu::SaveEditor& e = editor();
        if (slot_ < 0 || label != label_) {
            if (slot_ >= 0) e.remove_car(slot_);
            slot_ = e.add_car(label, 0), label_ = label;
        }
        if (slot_ < 0) return false;
        e.set_sheet_bytes(slot_, equipment.bytes);
        settings_ = e.settings(slot_);
    } catch (const std::exception& err) {
        LOG_WARN("Online: the settings of %s: %s", label.c_str(), err.what());
        clear();
        return false;
    }
    return true;
}

bool LobbyTuning::change(size_t k, int steps) {
    if (slot_ < 0 || k >= settings_.size()) return false;
    const menu::SaveEditor::Setting s = settings_[k];
    const s32 v = std::clamp(s.value + steps, s.lo, s.hi);
    if (v == s.value) return false;
    editor_->set_setting(slot_, s, v);
    settings_ = editor_->settings(slot_);
    return true;
}

std::optional<sim::Equipment> LobbyTuning::equipment() {
    if (slot_ < 0) return std::nullopt;
    const std::vector<u8> b = editor_->sheet_bytes(slot_);
    sim::Equipment eq;
    if (b.size() != eq.bytes.size()) return std::nullopt;
    std::copy(b.begin(), b.end(), eq.bytes.begin());
    return eq;
}

} // namespace gt4r
