// Developer tools' Car wheel texture choice: the cars whose showroom wheels keep their own texture in races, kept in the save
// folder so it can be shared (settings/wheel_choice.h); every other car's showroom wheel takes its race wheel's colors
// (race/rim_texture_transfer.h). Add a car opens the car list; a car on the list, chosen, comes off it. Read as a race loads.

#include "gt4r/app/app.h"
#include "gt4r/app/car_picker.h"
#include "gt4r/app/page.h"
#include "gt4r/settings/wheel_choice.h"

#include "base/config.h"

#include <algorithm>

namespace gt4r {

namespace {

class WheelChoiceScreen : public Screen {
public:
    void update(App& app, double) override {
        if (!loaded_) list_ = settings::load_wheel_choice(app.save_dir()), loaded_ = true;
        if (built_ != changes_) build(app); // (first, and after the list changed here or in the car picker)
        if (app.menu().pressed(PadButton::Triangle)) return app.pop();
        rows_.update(app);
        if (built_ != changes_) build(app);
    }

    void render(App& app, Ui& ui) override {
        page_header(app, ui, "CAR WHEEL TEXTURE CHOICE", "");
        float y = 30;
        for (const std::string& line : Ui::wrap(kTitle, 600)) ui.text(20, y, line, colors::kText), y += 12;
        ui.text(20, y + 2, Ui::elide(error_.empty() ? "Kept in the save folder: " + std::string(settings::kWheelChoiceFile) : error_, 600),
                error_.empty() ? colors::kDim : colors::kBad);
        y += 14;
        rows_.render(ui, {20, y + 8, 600, gt3r::Ui::kHeight - (y + 8) - 30});
        ui.footer(rows_.hint() + "  {Triangle}: back");
    }

private:
    static constexpr const char* kTitle =
        "The cars on this list keep their showroom wheels' own texture in races. Choose a car on the list to take it off.";

    void build(App& app) {
        App* a = &app;
        const auto change = [this, a](const std::function<void(std::vector<std::string>&)>& f) {
            list_ = settings::load_wheel_choice(a->save_dir()); // (as the file is now)
            f(list_);
            ++changes_;
            std::shared_ptr<CarCatalog> cars = a->vfs() ? CarCatalog::of(*a) : nullptr;
            error_ = settings::save_wheel_choice(a->save_dir(), list_, [&cars](const std::string& l) { return cars ? cars->name(l) : std::string(); })
                         ? std::string()
                         : "Could not write " + std::string(settings::kWheelChoiceFile) + " in the save folder";
        };
        built_ = changes_;
        rows_.rows.clear();
        PageRow& add = rows_.action("Add a car", list_.empty() ? "" : std::to_string(list_.size()) + " on the list",
                                    "choose a car from the car list", [a, change] {
                                        CarPickerOptions o;
                                        o.title = "A car that keeps its showroom wheel texture";
                                        o.colors = false;
                                        a->push(make_car_picker(*a, CarCatalog::of(*a), o, [change](const PickedCar& c) {
                                            change([&](std::vector<std::string>& list) {
                                                const std::string l = gt3r::to_lower(c.label);
                                                if (!std::binary_search(list.begin(), list.end(), l)) list.insert(std::lower_bound(list.begin(), list.end(), l), l);
                                            });
                                        }));
                                    });
        add.enabled = app.vfs() != nullptr;
        std::shared_ptr<CarCatalog> cars = app.vfs() ? CarCatalog::of(app) : nullptr;
        for (const std::string& label : list_)
            rows_.action(cars ? cars->name(label) : label, label, "remove it from the list", [change, label] {
                change([&](std::vector<std::string>& list) { std::erase(list, label); });
            });
        if (!app.video().showroom_wheels) rows_.info("Showroom wheels in races are off (Settings, Display): this list is used when they are on.", "");
    }

    PageRows rows_;
    std::vector<std::string> list_;
    bool loaded_ = false;
    size_t changes_ = 1, built_ = 0; // (the list's changes, and the one the rows were built from)
    std::string error_;
};

} // namespace

std::unique_ptr<Screen> make_wheel_choice_screen() { return std::make_unique<WheelChoiceScreen>(); }

} // namespace gt4r
