// A float written as text the way the program's own printf writes one (docs/formats/script.md, "A float as text"): the
// digits are taken off one by one against a table of powers of ten, cut and never rounded, so the scripts' texts of
// numbers ("%f" of 0.5 is "0.499999") are the original's.
#pragma once

#include "gt4r/base/types.h"

#include <array>
#include <string>
#include <string_view>

namespace gt4r::script {

// The program's powers of ten: index i is 10^(i - 324). 10^k for k >= 0 is 10^(k-1) times 10 and 10^-k is 10^-(k-1)
// divided by 10, each rounded to the nearest double, so most of them are not the nearest double to the power.
const std::array<double, 633>& program_powers_of_ten();

// `spec` is the conversion before its letter ("%", "%.2", "%-8.3"): flags (- + space # 0), a width, a precision.
// `conversion` is one of f F e E g G.
std::string print_double(std::string_view spec, char conversion, double value);

} // namespace gt4r::script
