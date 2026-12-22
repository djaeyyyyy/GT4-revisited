#include "gt4r/sim/step_rate.h"

namespace gt4r::sim {

thread_local StepRate StepRate::current_{};

} // namespace gt4r::sim
