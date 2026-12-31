#pragma once

// The online lobby's cars (docs/specs/net.md "The app's lobby"): the list its car page offers (the saved game's garage first, then
// every car of the disc and of the mods by name), what the host's rules look at of each, and the settings page's sheet.
// What the disc says of a car is worked out once, when first asked or a little each frame (warm).

#include "gt4r/app/car_picker.h"
#include "gt4r/menu/game_network.h"
#include "gt4r/menu/save_editor.h"
#include "gt4r/net/car_choice.h"
#include "gt4r/net/lobby.h"

#include "app/lobby_pickers.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gt4r {

class App;

class LobbyCars {
public:
    // Reads the list again (a mod installed); `builder` (app/online.h online_builder) must outlive it.
    void read(App& app, std::shared_ptr<CarCatalog> catalog, std::vector<menu::GarageChoice> garage, std::vector<std::string> favorites,
              const net::CarBuilder* builder);
    const std::vector<gt3r::PickerCar>& list() const { return list_; } // PickerCar::garage: its place in the garage's cars here
    int count() const { return int(list_.size()); }
    bool has(int i) const { return i >= 0 && i < count(); }
    const gt3r::PickerCar& operator[](int i) const { return list_[size_t(i)]; }

    // The id a car is kept by in config.ini: "garage<slot>.<label>", else its label. -1: no such car.
    std::string key(int i) const;
    int find(const std::string& key) const;
    int find_disc(const std::string& label) const; // the car of the disc or a mod

    // Car `i` as it comes: a garage car with its parts, settings and paint, else the car as sold.
    net::CarChoice choice(int i, int paint) const;
    const net::CarFacts& facts(int i) const;
    int power(int i) const; // PS
    int weight(int i) const;
    const std::vector<int>& tires(int i) const; // the kinds it can be put on
    std::vector<int> tires(int i, u16 mask) const;
    // Why car `i` may not race by the rules on any tires it can have ("" : it may). `unit`, `unit_name`: the player's of power.
    std::string problem(int i, const net::LobbyLimits& rules, float unit, const std::string& unit_name) const;
    bool favorite(const std::string& label) const;
    // Works on what is not known yet for at most `ms`.
    void warm(double ms);

private:
    struct Known {
        std::optional<net::CarFacts> facts;
        std::optional<std::pair<int, int>> figures; // power, weight
        std::optional<std::vector<int>> tires;
    };
    const std::pair<int, int>& figures(int i) const;
    std::shared_ptr<CarCatalog> catalog_;
    std::vector<gt3r::PickerCar> list_;
    std::vector<menu::GarageChoice> garage_;
    std::vector<std::string> favorites_;
    const net::CarBuilder* builder_ = nullptr;
    mutable std::vector<Known> known_;
    int warmed_ = 0;
};

// The settings page's sheet: a car's settings as the game's own settings pages show and change them (menu/save_editor.h).
class LobbyTuning {
public:
    explicit LobbyTuning(App& app) : app_(app) {}
    void clear() { editor_.reset(), slot_ = -1, label_.clear(); } // (the mods changed)
    // The car of this equipment on the sheet. False: the game has no pages for it.
    bool open(const std::string& label, const sim::Equipment& equipment);
    const std::vector<menu::SaveEditor::Setting>& settings() const { return settings_; }
    std::string value(const menu::SaveEditor::Setting& s) const { return editor_ ? editor_->setting_text(s) : std::string(); }
    // Setting `k` by `steps`; false: it is at its end.
    bool change(size_t k, int steps);
    std::optional<sim::Equipment> equipment();
    menu::SaveEditor& editor(); // (made when first asked)

private:
    App& app_;
    std::unique_ptr<menu::SaveEditor> editor_;
    int slot_ = -1;
    std::string label_;
    std::vector<menu::SaveEditor::Setting> settings_;
};

} // namespace gt4r
