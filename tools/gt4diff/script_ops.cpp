// gt4r_diff: the script interpreter's operators on values of two kinds (docs/formats/script.md "Values of two kinds"): the
// program's own value classes' operator slots run in the interpreter on values made here (an int, a float, a text), against
// our Vm::binary; and each class's integer and float (the tests JUMP_ZERO, && and || make) against value_int / value_float.
// The US and Japanese programs share operator slots. The online public test (also used by Spec II) orders them
// differently. Each program supplies its own value classes. Only addresses are kept here.

#include "orig.h"

#include "gt4r/script/float_text.h"
#include "gt4r/script/vm.h"
#include "gt4r/sim/program.h"
#include "base/ee_float.h"

#include <bit>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace gt4r::diff {

namespace {

using script::Kind;
using script::Value;

// The value classes' vtables (each slot 8 bytes: delta, index, function) and the operators' slots (v1.01: the table
// 0x619CA8 the loader reads an operator's name into; the online public test's: 0x67A628, each operator's index there
// one past its slot, mBinaryOperator 0x4FE560).
constexpr u32 kAlloc = 0x326750, kFree = 0x326798; // the program's heap (size, ...) and its release (v1.01's addresses)
constexpr u32 kSprintf = 0x57DA20, kToDouble = 0x57FB50; // sprintf (buffer, format, ...); a float made a double
constexpr u32 kPowers = 0x6CCBD8; // sprintf's 633 powers of ten, 10^-324 to 10^308
struct OpSlot {
    const char* op;
    int slot;
};
struct ValueClasses {
    int integer, number; // the slots of a value's integer and float
    std::vector<OpSlot> ops;
};
const ValueClasses kRetail = {11, 12,
                          {{"+", 22}, {"-", 23}, {"*", 24}, {"/", 25}, {"%", 26}, {"==", 28}, {"!=", 29}, {">", 30}, {">=", 31},
                           {"<", 32}, {"<=", 33}, {"&", 43}, {"|", 44}, {"^", 45}, {"<<", 46}, {">>", 47}}};
const ValueClasses kOnlineTest = {13, 14,
                                  {{"+", 25}, {"-", 50}, {"*", 39}, {"/", 29}, {"%", 38}, {"==", 31}, {"!=", 40}, {">", 33}, {">=", 32},
                                   {"<", 37}, {"<=", 35}, {"&", 26}, {"|", 42}, {"^", 53}, {"<<", 36}, {">>", 49}}};
u32 kIntVt = 0, kFloatVt = 0, kStringVt = 0; // the running program's

u32 slot_fn(Ee& ee, u32 vt, int slot) { return ee.r32(vt + 8 * u32(slot) + 4); }

// A value as the program's object: the vtable at +4, the value at +0x10 (a text's characters with their length 0x10
// before them).
u32 make(Ee& ee, const Value& v) {
    const u32 o = ee.alloc(0x20, 16);
    std::memset(ee.host_ptr(o, 0x20), 0, 0x20);
    if (v.kind == Kind::Int) ee.w32(o + 4, kIntVt), ee.w32(o + 0x10, u32(v.i));
    else if (v.kind == Kind::Float) ee.w32(o + 4, kFloatVt), ee.w32(o + 0x10, std::bit_cast<u32>(v.f));
    else {
        const std::string& s = v.as_string();
        const u32 rep = ee.alloc(0x10 + u32(s.size()) + 1, 16);
        std::memset(ee.host_ptr(rep, 0x10 + u32(s.size()) + 1), 0, 0x10 + s.size() + 1);
        ee.w32(rep, u32(s.size())), ee.w32(rep + 4, u32(s.size()));
        if (!s.empty()) std::memcpy(ee.host_ptr(rep + 0x10, u32(s.size())), s.data(), s.size());
        ee.w32(o + 4, kStringVt), ee.w32(o + 0x10, rep + 0x10);
    }
    return o;
}

std::string show(const Value& v) {
    char b[64];
    if (v.kind == Kind::Int) std::snprintf(b, sizeof b, "%d", v.i);
    else if (v.kind == Kind::Float) std::snprintf(b, sizeof b, "%.9g (%08X)", double(v.f), std::bit_cast<u32>(v.f));
    else if (v.kind == Kind::String) return "\"" + v.as_string() + "\"";
    else return v.kind == Kind::Nil ? "nil" : "?";
    return b;
}

bool same(const Value& a, const Value& b) {
    if (a.kind != b.kind) return false;
    if (a.kind == Kind::Int) return a.i == b.i;
    if (a.kind == Kind::Float) return std::bit_cast<u32>(a.f) == std::bit_cast<u32>(b.f);
    return a.kind == Kind::String && a.as_string() == b.as_string();
}

} // namespace

bool run_script_ops(Disc& disc) {
    db::SpecDb sdb = open_db(disc);
    Ee ee;
    boot(ee, disc, sdb);
    const sim::Release release = running_release();
    const ValueClasses& classes = release == sim::Release::OnlineTest ? kOnlineTest : kRetail;
    kIntVt = pa(0x674188), kFloatVt = pa(0x673D60), kStringVt = pa(0x675268);
    ee.hle(pa(kAlloc), [](Ee& e) { e.set_v0(e.alloc(u32(e.a(0)) + 16, 16)); }, "heap");
    ee.hle(pa(kFree), [](Ee&) {}, "heap release");

    const std::vector<Value> ints = {Value::integer(0), Value::integer(1), Value::integer(-1), Value::integer(7), Value::integer(-7), Value::integer(3400),
                                     Value::integer(33), Value::integer(INT32_MIN), Value::integer(INT32_MAX)};
    const std::vector<Value> floats = {Value::number(0.5f), Value::number(-0.5f), Value::number(2.9f), Value::number(-2.9f), Value::number(0.1f),
                                       Value::number(3.0e9f), Value::number(-3.0e9f), Value::number(1.0e-30f), Value::number(0.0f), Value::number(-0.0f),
                                       Value::number(std::bit_cast<float>(0x7FFFFFFFu))};
    const std::vector<Value> texts = {Value::string("3395"), Value::string("12abc"), Value::string(""), Value::string(" 42"), Value::string("-7"),
                                      Value::string("0x10"), Value::string("1e3"), Value::string("1.75"), Value::string("abc"),
                                      Value::string("99999999999"), Value::string("0.1"), Value::string("3.14159265"), Value::string("1e-40"),
                                      Value::string("123456789.123"), Value::string("inf"), Value::string("nan"), Value::string("  +.5"),
                                      Value::string("5."), Value::string("."), Value::string("-"), Value::string("1e"), Value::string("1e+"),
                                      Value::string("4e38"), Value::string("2.5e-3x"), Value::string("0X1p3"), Value::string("\t-0012"),
                                      Value::string("0x"), Value::string("0xg1"), Value::string("0xFFFFFFFF"), Value::string("0x1234567890"),
                                      Value::string("0x7fffffff1"), Value::string("-0x10"), Value::string("0x1Fz"), Value::string("-0"),
                                      Value::string("-0.0"), Value::string("-0e5"), Value::string("-.0"), Value::string("-0abc"), Value::string("-1e-50")};
    std::vector<Value> all = ints;
    all.insert(all.end(), floats.begin(), floats.end());
    all.insert(all.end(), texts.begin(), texts.end());

    script::Vm vm;
    vm.hex_texts = release == sim::Release::OnlineTest;
    int runs = 0, equal = 0, shown = 0, unrun = 0;
    // The integer and the float of every value (vtable slots 11 and 12).
    for (const Value& v : all) {
        const u32 o = make(ee, v), vt = ee.r32(o + 4);
        const s32 pi = ee.call(slot_fn(ee, vt, classes.integer), {Arg::ptr(o)}).v0_s32();
        const u32 pf = ee.call(slot_fn(ee, vt, classes.number), {Arg::ptr(o)}).f0;
        const bool ok = pi == vm.integer(v) && pf == std::bit_cast<u32>(script::value_float(v));
        ++runs, equal += ok;
        if (!ok && shown++ < 4000)
            std::printf("  of %s: program %d / %08X, ours %d / %08X\n", show(v).c_str(), pi, pf, vm.integer(v), std::bit_cast<u32>(script::value_float(v)));
    }
    // Each operator of an int's and a float's on every value.
    for (const std::vector<Value>* lefts : {&ints, &floats, &texts})
        for (const Value& a : *lefts)
            for (const Value& b : all)
                for (const OpSlot& op : classes.ops) {
                    const u32 vt = a.kind == Kind::Int ? kIntVt : a.kind == Kind::Float ? kFloatVt : kStringVt;
                    const u32 fn = slot_fn(ee, vt, op.slot);
                    const std::string o = op.op;
                    const bool bits = o == "&" || o == "|" || o == "^" || o == "<<" || o == ">>";
                    if (a.kind == Kind::Float && bits) continue; // a float has none of its own: none here either
                    if (a.kind == Kind::String && (bits || o == "*" || o == "/" || o == "%")) continue; // nor a text
                    if (a.kind == Kind::String && b.kind == Kind::Float) continue; // a float as text: the float texts below
                    const bool divide = o == "/" || o == "%";
                    Value ours;
                    bool ours_threw = false;
                    try {
                        ours = vm.binary(op.op, a, b);
                    } catch (const script::ScriptError&) {
                        ours_threw = true;
                    }
                    const u32 left = make(ee, a), right = make(ee, b), lh = ee.alloc(16), rh = ee.alloc(16), out = ee.alloc(16);
                    ee.w32(lh, left), ee.w32(rh, right), ee.w32(out, 0);
                    bool trapped = false;
                    try {
                        ee.call(fn, {Arg::ptr(left), Arg::ptr(out), Arg::ptr(lh), Arg::integer(1), Arg::ptr(rh)});
                    } catch (const gt3r::diff::EeTrap& t) {
                        trapped = t.kind == gt3r::diff::TrapKind::Break;
                        if (!trapped) {
                            if (unrun++ < 10) std::printf("  %s %s %s: not run here (%s)\n", show(a).c_str(), op.op, show(b).c_str(), t.what());
                            continue;
                        }
                    }
                    Value program;
                    if (!trapped) {
                        const u32 r = ee.r32(out), rvt = r ? ee.r32(r + 4) : 0;
                        if (rvt == kIntVt) program = Value::integer(s32(ee.r32(r + 0x10)));
                        else if (rvt == kFloatVt) program = Value::number(std::bit_cast<float>(ee.r32(r + 0x10)));
                        else if (rvt == kStringVt) {
                            const u32 chars = ee.r32(r + 0x10), n = ee.r32(chars - 0x10);
                            program = Value::string(n ? std::string(reinterpret_cast<const char*>(ee.host_ptr(chars, n)), n) : std::string());
                        }
                    }
                    const bool ok = trapped ? ours_threw && divide : !ours_threw && same(program, ours);
                    ++runs, equal += ok;
                    if (!ok && shown++ < 4000)
                        std::printf("  %s %s %s: program %s, ours %s\n", show(a).c_str(), op.op, show(b).c_str(), trapped ? "traps" : show(program).c_str(),
                                    ours_threw ? "stops" : show(ours).c_str());
                }
    std::printf("script operators: %d of %d equal (%d the interpreter could not run)\n", equal, runs, unrun);
    // The program's sprintf (0x57DA20) of a float made a double (0x57FB50), as hFloat's toString and the scripts' formats
    // print it, against ours (script::print_double); and the program's powers of ten (0x6CCBD8) against ours.
    const auto& powers = script::program_powers_of_ten();
    int powers_equal = 0;
    for (size_t i = 0; i < powers.size(); ++i) {
        const u64 program = u64(ee.r32(pa(kPowers) + 8 * u32(i))) | u64(ee.r32(pa(kPowers) + 8 * u32(i) + 4)) << 32;
        const bool same_power = program == std::bit_cast<u64>(powers[i]);
        powers_equal += same_power;
        if (!same_power) std::printf("  10^%d: program %016llX, ours %016llX\n", int(i) - 324, (unsigned long long)program, (unsigned long long)std::bit_cast<u64>(powers[i]));
    }
    std::printf("powers of ten: %d of %zu equal\n", powers_equal, powers.size());
    int printed_equal = 0, printed = 0, doubles_equal = 0, doubles = 0;
    std::vector<u32> float_bits;
    for (float x : {0.5f, 1.0f, 0.75f, 1.25f, 0.1f, 0.95f, 1.05f, 2.9f, -0.5f, 100.0f, 0.005f, 1234.5678f, 1.0e-7f, 1.4f, 3.2f, 22.0f, 2.8f, 5.6f,
                    0.3f, 0.7f, 0.35f, 0.25f, 0.125f, 1.5f, 2.5f, 0.0f, -0.0f, 9.5f, 99.99f, 999999.9f, 123456789.0f, 1.0e10f, 3.0e38f,
                    1.0e-30f, 1.2e-38f, 0.0001f, 0.00001f, -3.75f, 7.0f, 65536.0f, 0.999999f, 1.0e-5f, 12.5f, 1.0e15f})
        float_bits.push_back(std::bit_cast<u32>(x));
    for (u32 b : {0x7F800000u, 0x7FFFFFFFu, 0xFF7FFFFFu, 0x00000001u, 0x00800000u}) float_bits.push_back(b); // exponent 255, the smallest
    u32 seed = 12345;
    for (int n = 0; n < 400; ++n) {
        seed = seed * 1103515245u + 12345u;
        const u32 exponent = 100 + (seed >> 16) % 60; // about 1e-8 to 1e10
        seed = seed * 1103515245u + 12345u;
        float_bits.push_back((seed & 0x80000000u) | exponent << 23 | (seed >> 4 & 0x7FFFFF));
    }
    static constexpr const char* kFormats[] = {"%f", "%.2f", "%.1f", "%.0f", "%.3f", "%g", "%.3g", "%.6g", "%G", "%e", "%.2e", "%E", "%.0e",
                                               "%#g", "%+f", "% .2f", "%10.2f", "%-10.2f|", "%010.2f", "%+08.1f", "%12e", "%-12.3g|",
                                               "%.10f", "%.f"};
    const u32 text_buffer = ee.alloc(1024);
    std::vector<u32> format_texts;
    for (const char* format : kFormats) format_texts.push_back(ee.alloc_cstr(format));
    for (u32 b : float_bits) {
        const double program_double = std::bit_cast<double>(ee.call(pa(kToDouble), {Arg::fbits(b)}).v0.lo);
        const double ours_double = gt3r::ee::F::raw(b).value();
        ++doubles, doubles_equal += std::bit_cast<u64>(program_double) == std::bit_cast<u64>(ours_double);
        if (std::bit_cast<u64>(program_double) != std::bit_cast<u64>(ours_double))
            std::printf("  double of %08X: program %.17g, ours %.17g\n", b, program_double, ours_double);
        for (size_t k = 0; k < std::size(kFormats); ++k) {
            const char* format = kFormats[k];
            const u32 buf = text_buffer, fmt = format_texts[k];
            ee.call(pa(kSprintf), {Arg::ptr(buf), Arg::ptr(fmt), Arg::integer(s64(std::bit_cast<u64>(program_double)))});
            const std::string program = ee.read_cstr(buf, 1024);
            const std::string_view f(format);
            const size_t letter = f.find_first_of("fFeEgG");
            const std::string ours = script::print_double(f.substr(0, letter), f[letter], ours_double) + std::string(f.substr(letter + 1));
            ++printed, printed_equal += program == ours;
            if (program != ours) std::printf("  \"%s\" of %08X (%.9g): program \"%s\", ours \"%s\"\n", format, b, ours_double, program.c_str(), ours.c_str());
        }
    }
    std::printf("float as double: %d of %d equal\n", doubles_equal, doubles);
    std::printf("float texts: %d of %d equal\n", printed_equal, printed);
    return !unrun && equal == runs && powers_equal == int(powers.size()) && doubles_equal == doubles && printed_equal == printed;
}

} // namespace gt4r::diff
