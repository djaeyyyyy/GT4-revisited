#pragma once

// The standalone race and editor catalog uses the same maker, model,
// search and paint controls as the lobby. A hard eligibility restriction
// applies before building any group, including the all-makers list.
#include "gt4r/app/app.h"
#include "gt4r/app/car_picker.h"
#include "app/lobby_pickers.h"

#include <algorithm>

namespace gt4r {

class CatalogPicker final : public Screen {
public:
    CatalogPicker(std::unique_ptr<gt3r::PickerSide> side, CarCatalog& catalog, CarPickerOptions options,
                  std::function<void(const PickedCar&)> chosen, bool bikes = false)
        : catalog_(catalog), side_(std::move(side)), pages_({std::move(options.title), bikes, options.colors, options.filter}),
          keep_open_(std::move(options.keep_open)), chosen_(std::move(chosen)), colors_(options.colors) {
        if (colors_ && !options.now.label.empty()) options.now.paint = catalog.place(options.now.label, options.now.paint);
        for (const auto& c : catalog.cars()) {
            if (options.allowed && !options.allowed(c)) continue;
            auto& car = cars_.emplace_back();
            car.label = car.model = c.label;
            car.maker = c.maker;
            car.name = c.name;
            car.paint = c.label == options.now.label ? std::max(0, options.now.paint) : 0;
        }
        std::stable_sort(cars_.begin(), cars_.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
        const auto current = std::find_if(cars_.begin(), cars_.end(), [&](const auto& c) { return c.label == options.now.label; });
        const bool found = current != cars_.end();
        pages_.open(*side_, cars_, found ? int(current - cars_.begin()) : -1, options.now.paint, {});
    }

    bool landscape_ui() const override { return true; }
    void on_event(App&, const SDL_Event& e) override { pages_.event(e); }
    void cancel_contact() override { pages_.cancel_contact(); }
    void render(App&, Ui& ui) override { pages_.render(ui); }
    void update(App& app, double) override {
        if (keep_open_ && !keep_open_(app)) return app.pop();
        const auto result = pages_.update();
        if (result == gt3r::CarPages::Result::None) return;
        if (result == gt3r::CarPages::Result::Chosen) {
            const auto& c = cars_[size_t(pages_.car())];
            chosen_({c.label, colors_ ? catalog_.pick(c.label, pages_.paint()) : c.paint});
        }
        app.pop();
    }

private:
    CarCatalog& catalog_;
    std::unique_ptr<gt3r::PickerSide> side_;
    std::vector<gt3r::PickerCar> cars_;
    gt3r::CarPages pages_;
    std::function<bool(App&)> keep_open_;
    std::function<void(const PickedCar&)> chosen_;
    bool colors_;
};

} // namespace gt4r
