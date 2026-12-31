#pragma once

// What Gran Turismo 4 Spec II's program module changes in a race (docs/formats/spec_ii.md "The program's module: races"): the
// switches its script calls set (menu/spec_ii.h), as a race reads them. A race on another disc has none.

#include <vector>

namespace gt4r::race {

struct SpecIISwitches {
    // The views the view button reaches after the bumper and the chase one, in its order: bonnet, roof, interior, raised.
    bool bonnet_view = true, roof_view = true, interior_view = true, raised_view = false;
    bool loose_chase = false;      // the chase view swings wide of the car's heading (toggleGT3Cam, "Loose Chase Camera")
    bool trigger_pressure = false; // toggleTriggerSensitivity: kept for the scripts; the triggers read their whole travel anyway
    enum class Gauges : signed char { ByView = -1, Analog = 0, Digital = 1 };
    Gauges gauges = Gauges::ByView; // toggleGaugeMode
    int transmission_volume = 2;    // 0 .. 3 (setTransmissionVolume)
    int laps = -1;                  // overrideLaps: the race's laps when above 0
    bool any_category = false;      // toggleMultiCategoryAI: the opponents of every category

    // The view button's round (0x68ADB4), as DriveCamera's views.
    std::vector<int> views() const;
    // Whether the driver's panel with its dials shows in a view (else the small digital one): the gauge mode's, by the view the
    // dials in the car's first view alone.
    bool dials(int view) const;
    // The view a race starts in for the options' one: the options' third is the bonnet view, the first view while its switch is off.
    int start_view(int view) const;
    // A race's number of laps: the override's when above 0, else `given`.
    int race_laps(int given) const { return laps > 0 ? laps : given; }
};

} // namespace gt4r::race
