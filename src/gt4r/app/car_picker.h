#pragma once

// The app's car picker, shared by every page that lets the player choose any car (Quick race, Custom race, the online lobby): the
// disc's cars by maker, or every car by name, then the car's colors. Names, makers and colors are the disc's own (the menus'
// texts and the car database, read by the code the game uses: menu/save_editor.h), on Gran Turismo 4's discs and Prologue's.
//
//   std::shared_ptr<CarCatalog> cars = CarCatalog::of(app);            // once per disc; throws FormatError without one
//   app.push(make_car_picker(app, cars, {"Your car", now}, [](const PickedCar& c) { ... }));
//
// Open a maker to browse models. A single model lists its paints.
// Cross confirms model and paint together. Triangle returns to Makers,
// where Triangle cancels without changing the current vehicle.

#include "app/picker_stats.h"
#include "gt4r/base/types.h"
#include "gt4r/menu/runtime.h"

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace gt4r {

class App;
class Screen;

// Whether the app's pages can show the text: their font's Latin letters and the disc's own (disc_letters.h). The pages take the
// database's American names (which every disc has) or names made of labels for what they cannot show.
bool can_show(std::string_view text);

struct PickedCar {
    std::string label; // the car's label in the database ("ka_01")
    int paint = 0;     // its color by index, or -1 for a random color on entry
};

class CarCatalog {
public:
    struct Paint {
        std::string name;
        std::array<u8, 3> rgb{};
        int pick = 0; // full paint index, including dealer-reserved paints before installed liveries
        bool custom = false;
    };
    struct Car {
        std::string label, name, maker; // the maker as the menus name it ("Toyota"); "" when the disc names none
        std::string maker_key;          // its key ("toyota": Arcade's car lists' names)
        int year = 0;
        u32 price = 0;
    };
    // The catalog of the app's disc, read once and kept while that disc is open.
    static std::shared_ptr<CarCatalog> of(App& app);

    const std::vector<Car>& cars() const { return cars_; } // the disc's order
    const Car* find(const std::string& label) const;
    std::string name(const std::string& label) const; // the label itself when the disc has no such car
    const std::vector<Paint>& paints(const std::string& label); // read when first asked; at least one

    int pick(const std::string& label, int place);
    int place(const std::string& label, int pick); // -1 if not listed

    gt3r::PickerStats stock(const std::string& label) const;

    struct Impl;
    ~CarCatalog();

private:
    CarCatalog() = default;
    std::vector<Car> cars_;
    std::vector<std::vector<Paint>> paints_;
    std::vector<bool> paints_read_;
    std::unique_ptr<Impl> impl_;
};

struct CarPickerOptions {
    std::string title = "Choose a car"; // the page's
    PickedCar now;                       // pin this choice above Makers and focus its maker
    // Which cars may be chosen (null: all); the others are not listed.
    std::function<bool(const CarCatalog::Car&)> allowed;
    bool colors = true; // allow paint changes (else preserve the current paint or use 0)
    // Called every frame while the picker is shown (the page under it does not run then); false closes it without a choice.
    std::function<bool(App&)> keep_open;
    bool factory_only = false; // a garage prize or used offer must have a factory finish
    gt3r::PickerFilter* filter = nullptr; // editor-owned, outlives the picker
};

// The menus' configuration for reading the disc's projects without running them (no data folder: nothing is written), in
// the disc's language when `project` has it.
menu::RuntimeConfig menus_config(App& app, const std::string& project);

std::unique_ptr<Screen> make_car_picker(App& app, std::shared_ptr<CarCatalog> cars, CarPickerOptions options, std::function<void(const PickedCar&)> chosen);

} // namespace gt4r
