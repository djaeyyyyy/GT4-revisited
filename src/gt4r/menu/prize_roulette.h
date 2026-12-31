#pragma once

// The roulette of an event's prize cars, as Gran Turismo 3 gives them (ours: this game's own events have one prize car
// each). A mod's event may name two to four; one is drawn as the present page gives it, a car named twice coming up twice as
// often. The page then shows Gran Turismo 3's roulette over them (game/car_get_roulette.h of the shared engine) in the wait
// this game's get_car makes before the car comes in, and get_car gives the car drawn.

#include "game/car_get_roulette.h"
#include "gt4r/menu/faces_car.h"
#include "gt4r/menu/native.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gt4r::db {
struct ModEventSeries;
}

namespace gt4r::menu {

struct LiveWidget;
class Runtime;
struct GameNatives;

// The paint choice of a mod event's prize car `i`: its number, or that of the paint or livery the file names (one the game does
// not have: -1, as without one).
int prize_paint(GameNatives& n, const db::ModEventSeries& s, size_t i);

// Kept on the present page's car face while it runs (LiveWidget::extras): the scripts' side steps it a picture at a time, the
// drawing (app/menu_cars.*) draws it and says when its cars are there.
struct PrizeRoulette : Object {
    PrizeRoulette();
    struct Car {
        std::string car;
        int paint = 0;
    };
    std::vector<Car> cars;
    int won = 0;
    gt3r::game::CarGetRoulette wheel;

    bool drawn = false; // a drawer shows it (none in a run without a screen: nothing is waited for)
    bool ready = false; // its cars are built, or can't be
    bool over = false;

    // One picture of the menus.
    void step();
    // Once the others are gone the car won is the page's own car (the face's, in its camera and lights), seen at first as the
    // roulette's camera sees it: that camera's flight to the car goes on into the face's own view while the car lights up,
    // and the page's script finds it there, turning.
    bool revealing() const { return revealed_ > 0; }
    float blend() const; // from the roulette's camera (0) to the face's (1)
    float shade() const; // the car's light: black (0) to its paint (1)
    // Where the car then stands, kept over the script's own placing of it (it would bring it in from beside the camera).
    std::optional<CarMotion> pose;

    // The page's music ("getacar", the same recording in both games) sets the pace, from the first picture with the cars: a
    // drum roll of 3.5 seconds, the brass running up, its chord at 4.75. The light stops within the roll, the car won is
    // alone and lights up as the roll ends, and the camera is there with the chord. (Gran Turismo 3's own times do so with
    // one car only; with several its light still goes round over the brass.)
    static constexpr int kHoldPictures = 20;     // the light rests on the first car
    static constexpr int kCameraAhead = 210;     // of the camera's opening, the pictures not shown
    static constexpr int kTurnPictures = 148;    // it goes round, and stops on the car won
    static constexpr int kRevealAt = 210;        // the end of the drum roll (the others' 41 pictures of fading before it)
    static constexpr int kRevealPictures = 75;   // the camera's way to the face's own view: to the chord
    static constexpr int kLightPictures = 36;    // of those, the car lighting up

private:
    int waited_ = 0;   // pictures without its cars
    int turned_ = 0;   // pictures of the light going round
    int revealed_ = 0; // pictures since the others went
};

// The roulette a car face shows now; null: none.
std::shared_ptr<PrizeRoulette> prize_roulette_of(const LiveWidget& face);

void end_prize_roulette(LiveWidget& face);

// The present page's functions for the mods' events with several prize cars (once a load of the script).
void add_prize_roulette(GameNatives& n, Runtime& rt);

} // namespace gt4r::menu
