#pragma once

// Gran Turismo 4's side of the shared car page (the engine's app/lobby_pickers.h) and of the lobby's cards
// (docs/specs/net.md "The app's lobby"): the disc's pictures (piece/car_mini, tuner_logo, crs_pict, crs_mini, crs_map,
// crs_logo), the cars' showroom models, the catalog's paints.

#include "gt4r/app/app.h"
#include "gt4r/app/car_picker.h"

#include "app/lobby_pickers.h"

#include <SDL3/SDL_render.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace gt4r {

// The disc's Tex1 pictures by path, uploaded when first drawn.
class DiscPictures {
public:
    DiscPictures() = default;
    DiscPictures(const DiscPictures&) = delete;
    DiscPictures& operator=(const DiscPictures&) = delete;
    ~DiscPictures();
    // Fitted into `dst` and centered. False: no such picture.
    bool draw(App& app, const std::string& path, const SDL_FRect& dst, float alpha = 1, float bright = 1);
    void clear(); // (the mods changed)

private:
    struct Picture {
        SDL_Texture* texture = nullptr;
        float aspect = 1;
    };
    std::map<std::string, Picture> pictures_;
};

// A car turning on a floor, drawn into a rectangle of the page. Its model is read and built on a worker once the choice has
// rested; until it is ready draw() gives false.
class TurningCar {
public:
    TurningCar();
    ~TurningCar();
    bool draw(App& app, const SDL_FRect& dst, const gt3r::PickerCar& car, int paint);

private:
    struct State;
    std::unique_ptr<State> s_;
};

class LobbySide : public gt3r::PickerSide {
public:
    LobbySide(App& app, std::shared_ptr<CarCatalog> cars) : app_(app), cars_(std::move(cars)) {}
    void set_cars(std::shared_ptr<CarCatalog> cars) { cars_ = std::move(cars), pictures_.clear(); }
    bool factory_only = false;
    // The car page's facts (the lobby's: net::CarBuilder's figures).
    std::function<std::vector<std::pair<std::string, std::string>>(const gt3r::PickerCar&)> facts;
    // The game's favorite cars (its own list, changed in the game's menus): marked on the car page.
    std::function<bool(const gt3r::PickerCar&)> is_favorite;

    SDL_Renderer* renderer() override { return app_.renderer(); }
    const gt3r::MenuInput& menu() override { return app_.menu(); }
    void sound(const char* name) override;
    std::vector<gt3r::PaintInfo> paints(const gt3r::PickerCar& c) override;
    bool car_icon(const gt3r::PickerCar& c, const SDL_FRect& dst, float alpha = 1, float bright = 1) override;
    bool draw_car(gt3r::Ui&, const SDL_FRect& dst, const gt3r::PickerCar& c, int paint) override { return page_car_.draw(app_, dst, c, c.garage >= 0 ? c.paint : cars_ ? cars_->pick(c.label, paint) : paint); }
    std::vector<std::pair<std::string, std::string>> specs(const gt3r::PickerCar& c) override;
    gt3r::PickerStats stock(const gt3r::PickerCar& c) override { return cars_->stock(c.label); }
    std::string maker_title(const std::string& maker) override { return maker; }
    bool maker_logo(const std::string& maker, const SDL_FRect& dst, float alpha = 1) override;
    std::string garage_of() const override { return "GT Mode"; }
    bool favorite(const gt3r::PickerCar& c) override { return c.garage < 0 && is_favorite && is_favorite(c); }

    // The lobby's card of our car: the model turning, its icon until it is ready.
    void draw_card(const SDL_FRect& dst, const gt3r::PickerCar& c, int paint);

private:
    App& app_;
    std::shared_ptr<CarCatalog> cars_;
    DiscPictures pictures_;
    TurningCar page_car_, card_car_;
};

// A named menu sound of the disc ("cursor", "ok", "cancel", "disable").
void page_sound(App& app, const char* name);

} // namespace gt4r
