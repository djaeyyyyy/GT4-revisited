#include "gt4r/menu/prize_roulette.h"

#include "base/game_random.h"
#include "base/log.h"
#include "gt4r/formats/db/mod_events.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/logger.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/menu/runtime_internal.h"
#include "gt4r/race/car_liveries.h"
#include "gt4r/race/car_spec.h"

#include <algorithm>
#include <cmath>

namespace gt4r::menu {

using script::Value;
using gt3r::game::CarGetRoulette;

namespace {

constexpr const char* kExtra = "prize_roulette";
constexpr int kLoadPictures = 20 * 60; // the longest its cars are waited for

const db::ModEventSeries* roulette_series(GameNatives& n, const std::string& item) {
    if (!n.db().db) return nullptr;
    for (const db::ModEventSeries& s : n.db().db->mod_events().series())
        if (s.item == item && s.prize_cars.size() > 1) return &s;
    return nullptr;
}

// Gran Turismo 4 Spec II's prize car randomizer (docs/formats/spec_ii.md "Gran Turismo mode"), on: its get_car puts a car drawn
// from all of them in the place of the one it is given, a mod's event's too. The same test as the script's.
bool cars_randomized(script::Vm& vm) {
    if (vm.lookup("GTmodeProject::PresentData::allcars_carlist").is_nil()) return false;
    const Value flag = vm.lookup("GTmodeProject::randomizer_flag");
    return !flag.is_nil() && (vm.integer(flag) & 1) != 0;
}

// getColorNum's count of a car's paints (Database::paint_count), at least one.
int paint_count(GameNatives& n, const std::string& car) { return std::max(n.db().paint_count(car), 1); }

std::shared_ptr<PrizeRoulette> draw(GameNatives& n, Runtime& rt, const db::ModEventSeries& s) {
    ProgramRandom& random = n.random;
    // The program's generator starts the same at every start: moved on by the pictures shown so far (the player's own
    // timing), as Gran Turismo 3 stirs its own when its prize page opens.
    for (u64 k = rt.frame() % 13 + 1; k > 0; --k) random.step();
    auto r = std::make_shared<PrizeRoulette>();
    std::array<CarGetRoulette::Size, CarGetRoulette::kMaxCars> sizes{};
    for (size_t i = 0; i < std::min(s.prize_cars.size(), sizes.size()); ++i) {
        const std::string& car = s.prize_cars[i].first;
        const int paint = prize_paint(n, s, i);
        const int paints = paint_count(n, car);
        CarGetRoulette::Size& z = sizes[r->cars.size()];
        z = {4500, 1400};
        if (const auto box = race::car_box(*n.db().db, car)) {
            const float length = (*box)[2] + (*box)[3], height = (*box)[0];
            if (length > 1 && length < 12) z.length_mm = int(length * 1000);
            if (height > 0.5f && height < 4) z.height_mm = int(height * 1000);
        }
        // (without a paint, any of those shown or of the car's installed liveries, whose choices follow every paint of its own)
        const int own = std::max(int(n.db().spec(car).paints.size()), 1);
        // Count only choices that fit in the signed paint byte. Clamping the draw
        // instead would give the last paint a ticket for every extra livery.
        const int choices = paints + std::min(int(race::listed_liveries(*n.db().db, car).size()), std::max(0, 128 - own));
        int drawn = paint < 0 ? std::min(int(random.next01() * float(choices)), choices - 1) : paint;
        if (paint < 0 && drawn >= paints) drawn += own - paints;
        r->cars.push_back({car, race::livery_of_pick(*n.db().db, car, drawn) ? drawn : std::min(drawn, paints - 1)});
    }
    const int count = int(r->cars.size());
    r->won = std::min(int(random.next01() * float(count)), count - 1);
    gt3r::GameRandom headings{random.step()};
    r->wheel.start(count, r->won, sizes, headings);
    return r;
}

// How much of its way the light has gone after a part `t` of its time: at one speed at first, then slowing evenly.
float turn_part(float t) {
    constexpr float kEven = 0.3f, kLast = 0.15f; // the part at full speed; the speed it stops from
    t = std::clamp(t, 0.0f, 1.0f);
    const float s = std::max(t - kEven, 0.0f);
    auto way = [](float even, float slow) { return even + slow - slow * slow * (1 - kLast) / (2 * (1 - kEven)); };
    return way(std::min(t, kEven), s) / way(kEven, 1 - kEven);
}

} // namespace

PrizeRoulette::PrizeRoulette() : Object("PrizeRoulette") {}

void PrizeRoulette::step() {
    if (over) return;
    if (!ready) {
        over = ++waited_ > kLoadPictures;
        return;
    }
    // The wheel's own steps, with the times and the travel of ours (kRevealAt).
    if (wheel.state == 2) {
        ++turned_;
        const float n = float(wheel.n), travel = float(wheel.target) + 0.5f + n * std::ceil(8 / n);
        wheel.pos = gt3r::ee::F(std::fmod(travel * turn_part(float(turned_) / kTurnPictures), n));
        wheel.speed = gt3r::ee::F(0.0f), wheel.timer = 2;
        if (turned_ >= kTurnPictures) wheel.roll = 0, wheel.state = 3;
    }
    // (The camera takes some four seconds to come down over the cars: it has most of them behind it.)
    if (wheel.state == 0)
        for (int i = 0; i < kCameraAhead; ++i) wheel.step(), wheel.timer = kHoldPictures + 1;
    wheel.step();
    if (wheel.state >= 5) over = ++revealed_ >= kRevealPictures;
}

float PrizeRoulette::blend() const {
    const float t = std::clamp(float(revealed_) / kRevealPictures, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float PrizeRoulette::shade() const { return std::clamp(float(revealed_) / kLightPictures, 0.0f, 1.0f); }

int prize_paint(GameNatives& n, const db::ModEventSeries& s, size_t i) {
    const auto& [car, paint] = s.prize_cars[i];
    int pick = paint;
    if (i < s.prize_paints.size() && !s.prize_paints[i].empty()) {
        std::vector<std::string> own;
        for (const Database::Paint& p : n.db().spec(car).paints) own.push_back(p.name);
        pick = race::pick_named(car, own, s.prize_paints[i]);
        if (pick < 0) LOG_WARN("Mod event %s: its prize car %s has no paint or livery \"%s\": a random one", s.series.c_str(), car.c_str(), s.prize_paints[i].c_str());
    }
    if (pick > 127)
        if (const auto* livery = race::livery_of_pick(*n.db().db, car, pick)) return livery->finish;
    return pick;
}

std::shared_ptr<PrizeRoulette> prize_roulette_of(const LiveWidget& face) { return face_value(face, kExtra).as<PrizeRoulette>(); }

void end_prize_roulette(LiveWidget& face) { face.extras.erase(kExtra); }

void add_prize_roulette(GameNatives& n, Runtime& rt) {
    const auto& series = n.db().db->mod_events().series();
    if (std::none_of(series.begin(), series.end(), [](const db::ModEventSeries& s) { return s.prize_cars.size() > 1; })) return;
    GameNatives* g = &n;
    Runtime* r = &rt;
    // A function of the page put in the place of the script's, which it is given (a native already there: done before).
    auto wrap = [&](const char* module, const char* name, auto make) {
        const Value m = rt.vm().lookup(module);
        if (m.is_nil() || rt.vm().lookup(std::string(module) + "::" + name).is_nil()) return;
        const std::shared_ptr<script::Reference> cell = rt.vm().member(m, name);
        const Value was = cell ? cell->get(rt.vm()) : Value{};
        const std::shared_ptr<script::Function> f = was.as<script::Function>();
        if (f && !f->native) cell->set(rt.vm(), script::Vm::native(name, make(was)));
    };

    // PresentRoot::win(id, column). A championship's prize car comes with every win of it; an event of single races gives its
    // own once, when its last race is first won. Gran Turismo 3's roulette runs on every win of a one-race event too: the
    // race's place as the map last showed it is forgotten when it has just been won again. (With Spec II's prize cars randomized
    // the player's choice goes first: no roulette, and the event gives its car as one with a single prize car does.)
    wrap("GTmodeProject::PresentRoot", "win", [g](const Value& was) {
        return [g, was](script::Vm& vm, const Value&, script::Args a) {
            const std::vector<Value>* column = a.size() > 1 ? a[1].items() : nullptr;
            const db::ModEventSeries* s = column && column->size() > 1 && !cars_randomized(vm) ? roulette_series(*g, (*column)[1].to_string()) : nullptr;
            if (s && !s->championship && s->races.size() == 1)
                if (const auto it = g->state().mod_race_units.find(s->races[0]); it != g->state().mod_race_units.end() && (it->second & 0xF00u) == 0)
                    it->second |= 0xF000u;
            vm.then_call(was, std::vector<Value>(a.begin(), a.end()));
            return Value{};
        };
    });

    // CarPane::get_car(context, kind, event, type, car, paint): its first wait, with the page empty but for its background, lasts
    // until the roulette is over; the car it then shows and gives is the one drawn. Once get_car is over nothing of the roulette
    // is left: the next sync is not held, the music plays, and the face draws as it does for any other car. A get_car stopped
    // before its end leaves that to the next one.
    wrap("GTmodeProject::PresentRoot::CarPane", "get_car", [g, r](const Value& was) {
        return [g, r, was](script::Vm& vm, const Value&, script::Args a) {
            std::vector<Value> args(a.begin(), a.end());
            const std::shared_ptr<LiveWidget> face = vm.lookup("GTmodeProject::PresentRoot::CarPane::CarFace").as<LiveWidget>();
            const std::weak_ptr<LiveWidget> weak = face;
            const auto settle = [r, weak] {
                r->end_holds();
                if (const auto w = weak.lock()) end_prize_roulette(*w);
            };
            settle();
            const db::ModEventSeries* s = args.size() > 5 && args[1].to_string() == "win" && !cars_randomized(vm) ? roulette_series(*g, args[2].to_string()) : nullptr;
            if (s) {
                const std::shared_ptr<PrizeRoulette> roulette = draw(*g, *r, *s);
                const PrizeRoulette::Car& won = roulette->cars[size_t(roulette->won)];
                args[4] = Value::string(won.car), args[5] = Value::string(std::to_string(won.paint + 1));
                r->note("prize roulette: " + won.car + ", " + std::to_string(roulette->won + 1) + " of " + std::to_string(roulette->cars.size()));
                if (face) {
                    face->extras[kExtra] = std::make_shared<script::Variable>(object_value(roulette));
                    // Its music waits for its cars.
                    std::shared_ptr<void> quiet = std::make_shared<int>(0);
                    r->hold_streams(quiet);
                    r->hold_next_sync([r, roulette, weak, quiet, last = r->frame(), start = r->frame()]() mutable {
                        // (Only its own hold of the music: a later roulette's is its own.)
                        const auto unquiet = [&] {
                            if (quiet && r->streams_held_by(quiet)) r->release_stream();
                            quiet.reset();
                        };
                        if (quiet && (roulette->ready || roulette->over)) unquiet();
                        // (Its page gone: nothing to wait for.)
                        if (weak.expired()) return unquiet(), true;
                        for (; last < r->frame(); ++last)
                            if (roulette->drawn) roulette->step();
                        // (No drawer in the first second: nobody sees it.)
                        if (!roulette->over && (roulette->drawn || r->frame() - start < 60)) return false;
                        unquiet();
                        // (Drawn, it stays until the script shows its car: the drawer hands it over then.)
                        if (const auto w = weak.lock(); w && !roulette->pose) w->extras.erase(kExtra);
                        return true;
                    });
                    vm.then_call(was, std::move(args), [settle](script::Vm&, const Value& v) { return settle(), v; });
                    return Value{};
                }
            }
            vm.then_call(was, std::move(args));
            return Value{};
        };
    });
}

} // namespace gt4r::menu
