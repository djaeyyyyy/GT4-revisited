#include "gt4r/script/float_text.h"

#include <algorithm>
#include <bit>
#include <cstdint>

namespace gt4r::script {

namespace {

constexpr int kOne = 324;                       // the table's index of 10^0
constexpr std::uint64_t kFraction = (std::uint64_t(1) << 52) - 1; // a double's 52 fraction bits
constexpr std::uint64_t kLead = std::uint64_t(1) << 52;           // the leading bit a normal double leaves out

std::uint64_t bits_of(double d) { return std::bit_cast<std::uint64_t>(d); }

} // namespace

const std::array<double, 633>& program_powers_of_ten() {
    static const std::array<double, 633> table = [] {
        std::array<double, 633> t{};
        volatile double p = 1.0; // each step rounded on its own
        t[kOne] = p;
        for (int k = 1; k <= 308; ++k) p = p * 10.0, t[size_t(kOne + k)] = p;
        p = 1.0;
        for (int k = 1; k <= 324; ++k) p = p / 10.0, t[size_t(kOne - k)] = p;
        return t;
    }();
    return table;
}

std::string print_double(std::string_view spec, char conversion, double value) {
    // The conversion: flags, then a width, then a point and a precision (none given: -1; a point alone: 0).
    bool left = false, plus = false, space = false, alt = false, zero = false;
    size_t i = spec.empty() || spec[0] != '%' ? 0 : 1;
    for (; i < spec.size(); ++i) {
        const char c = spec[i];
        if (c == '-') left = true;
        else if (c == '+') plus = true;
        else if (c == ' ') space = true;
        else if (c == '#') alt = true;
        else if (c == '0') zero = true;
        else break;
    }
    int width = 0, precision = -1;
    while (i < spec.size() && spec[i] >= '0' && spec[i] <= '9') width = width * 10 + (spec[i++] - '0');
    if (i < spec.size() && spec[i] == '.') {
        precision = 0;
        for (++i; i < spec.size() && spec[i] >= '0' && spec[i] <= '9'; ++i) precision = precision * 10 + (spec[i] - '0');
    }

    // The style: 0 for a whole part, a point and the fraction; else the exponent's letter. %g decides below.
    const bool general = conversion == 'g' || conversion == 'G';
    char style = conversion == 'e' || conversion == 'E' ? conversion : 0;
    if (general) precision = precision > 0 ? precision : 1;
    else if (precision < 0) precision = 6;

    std::uint64_t bits = bits_of(value);
    char sign = 0;
    if (bits >> 63) sign = '-', bits &= ~(std::uint64_t(1) << 63);
    else if (plus) sign = '+';
    else if (space) sign = ' ';

    // The power of ten the first digit stands for: the table's largest entry not above the value, by halving the table
    // (the doubles' bits compared as whole numbers). Zero: 10^0.
    const auto& table = program_powers_of_ten();
    int exponent = 0;
    if (bits != 0) {
        int low = 0, high = int(table.size()), middle = int(table.size()) / 2;
        if (bits != bits_of(table[size_t(middle)]))
            for (;;) {
                (bits < bits_of(table[size_t(middle)]) ? high : low) = middle;
                middle = (low + high) >> 1;
                if (bits == bits_of(table[size_t(middle)]) || low == middle) break;
            }
        exponent = middle - kOne;
    }
    if (general) style = exponent < -4 || exponent >= precision ? char(conversion - 2) : 0;

    int point = 1, digits = precision + 1;
    if (!style) {
        exponent = std::max(exponent, 0);
        point = exponent + 1;
        digits += exponent;
    }
    const int first = exponent + kOne;
    digits = std::min(digits, first);

    // The digits: each the times the power goes into what is left, the value and the powers kept as 53-bit whole numbers
    // with their binary exponents, so what is left stays exact.
    std::uint64_t rest = bits & kFraction;
    int rest_exponent = int(bits >> 52);
    if (rest_exponent) rest |= kLead;
    std::string text;
    size_t kept = 0; // the text up to the last digit that is not 0 (or up to the point)
    for (int n = 0, index = first; n < digits; ++n, --index) {
        const std::uint64_t power_bits = bits_of(table[size_t(index)]);
        const int power_exponent = int(power_bits >> 52);
        const std::uint64_t power = (power_bits & kFraction) | (power_exponent ? kLead : 0);
        int digit = 0;
        const int shift = rest_exponent - power_exponent;
        if (shift >= 0) {
            rest <<= (shift & 63);
            rest_exponent -= shift;
            while (rest >= power) rest -= power, ++digit;
            if (rest != 0 && rest <= kFraction)
                do rest <<= 1, --rest_exponent;
                while (rest <= kFraction);
        }
        if (int(text.size()) == point) kept = text.size(), text += '.';
        text += char('0' + digit);
        if (digit) kept = text.size();
    }

    // Zeros after the digits: as many as fill the precision. The %g of an exponent keeps none.
    int zeros = 0, exponent_width = 0;
    if (!style) {
        if ((precision != 0 || alt) && int(kept) == point) kept = size_t(point) + 1;
        zeros = exponent + precision + 2 - int(kept);
    } else {
        if (!general) zeros = precision + 2 - int(kept);
        else if (alt && kept == 1) kept = 2;
        exponent_width = unsigned(exponent + 99) < 199u ? 4 : 5;
    }
    if (text.size() < kept) text.resize(kept, '.');
    const int length = (sign ? 1 : 0) + exponent_width + zeros + int(kept);
    const int pad = length < width ? width - length : 0;

    std::string out;
    if (!zero && !left) out.append(size_t(pad), ' ');
    if (sign) out += sign;
    if (zero) out.append(size_t(pad), '0');
    out.append(text, 0, kept);
    if (zeros > 0) out.append(size_t(zeros), '0');
    if (style) {
        int e = exponent;
        out += style;
        out += e < 0 ? '-' : '+';
        if (e < 0) e = -e;
        if (e / 100) out += char('0' + e / 100);
        e %= 100;
        out += char('0' + e / 10);
        out += char('0' + e % 10);
    }
    if (!zero && left) out.append(size_t(pad), ' ');
    return out;
}

} // namespace gt4r::script
