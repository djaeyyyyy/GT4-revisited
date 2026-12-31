#pragma once

// Gran Turismo 4's own part of a car's record (record.h: what the engine's mirror cannot hold) built from our spec over
// the engine's converter's mirror, as the program's converter (0x361908) and car set-up make it. A race's cars are built
// by sim::build_record; tools/gt4diff's run_params compares the two records field by field (GT4R_RECORD_CHECK).

#include "gt4r/sim/car_spec.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/record.h"

namespace gt4r::sim {

// The wheel layout's row: the spec's byte +0x02 (0x3594E0, into the parameter block's +0x30).
u8 wheel_layout_index(const Spec& s);

// Fills r.x (the tire records with their 24 surfaces, wear floors and kind bytes; the tire index per surface; the
// widths, axle grips and camber curves from the spec's bytes; the direct slip and lateral scales; the mass; the drive,
// body, aids and steering blocks) and r.layout. r.car.p must be built (exact_bridge.h) before.
void gt4_extras(const Spec& s, const Program& program, Record& r);

} // namespace gt4r::sim
