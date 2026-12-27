#pragma once

// gt4r_diff: the whole race step from the program's state (whole_step.cpp): at a chosen step every car's record and
// collision body of the program's race are loaded into our session, both step once with the same drivers' outputs, and
// every placed field is compared. GT4R_AI_WHOLEFREE: the state loaded at the first step only, ours then running free on the
// drivers' outputs of the program's steps with our time scales. =2 uses our session and drivers, each output
// compared with the program's race's drivers' outputs. GT4R_WHOLE_KICK throws the cars at each other, at the walls and into
// the air; GT4R_WHOLE_COUNT runs the race's countdown; GT4R_WHOLE_ALL also lists the fields our session does not keep.
// GT4R_WHOLE_SENSE=<step>[,<car>[,<steps>]] asks which parts of a car's record without a field of ours the program's step
// reads: at that step each is changed in turn, the program steps, and every placed field of every car is compared with what
// it gives unchanged.

#include "orig.h"
#include "gt4r/race/race_flow.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace gt4r::sim {
class Session;
namespace ai {
class Field;
struct Pace;
}
} // namespace gt4r::sim

namespace gt4r::diff {

class WholeStep {
public:
    WholeStep(Ee& ee, const OrigRace& race, Disc& disc, const std::string& course, const std::vector<std::string>& cars,
              const sim::ai::Field& field, const sim::ai::Pace& pace, bool whole_race);
    ~WholeStep();
    // Before the program's step: the state into ours. After it: ours stepped with the drivers' outputs of the program's
    // step, then compared.
    void command(size_t car, int pace, int overtake);
    void before();
    void after();
    void print() const;
    u64 steps() const { return steps_; }
    bool equal() const { return steps_ > 0 && clean_ == steps_ && inputs_.empty(); }

private:
    struct Stat {
        u64 off = 0;
        double worst = 0;
        std::string example, first;
    };
    void kick();
    void sense();
    void note(const std::string& name, int car, double theirs, double ours, bool real);
    Ee& ee_;
    const OrigRace& race_;
    int only_ = -1;
    int sense_at_ = -1, sense_car_ = 0, sense_steps_ = 2;
    std::unique_ptr<sim::Session> session_;
    race::RaceFlow flow_;
    std::map<std::string, Stat> fields_;
    u64 steps_ = 0, clean_ = 0;
    bool free_ = false, loaded_ = false;
    bool online_ = false, drives_ = false;
    std::unique_ptr<sim::ai::Field> own_; // (our drivers on our session: their aids, and with GT4R_AI_WHOLEFREE=2 their outputs)
    std::function<void()> open_drivers_;
    std::vector<u32> applied_scale_;
    std::map<std::string, Stat> inputs_;
    int kick_every_ = 0;
    float kick_speed_ = 0, kick_yaw_ = 0;
    u64 kicks_ = 0;
    u32 count_ = 0;
    // What the steps compared had in them, counted per car and step.
    u64 walls_met_ = 0, cars_met_ = 0, air_ = 0, turned_ = 0, still_ = 0, pit_ = 0;
    std::map<int, u64> surfaces_;
};

} // namespace gt4r::diff
