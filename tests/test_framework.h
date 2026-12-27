#pragma once

// A small test runner: TEST(name) { CHECK(...); }. Tests that need game data read the discs
// named by GT4R_DISC (paths separated by ';') and skip without it.

#include "gt4r/disc/disc.h"

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

// setenv / unsetenv for the tests that set a variable around a run: Windows' C library has
// _putenv_s instead (an empty value removes the variable).
#if defined(_WIN32)
inline int setenv(const char* name, const char* value, int) { return _putenv_s(name, value); }
inline int unsetenv(const char* name) { return _putenv_s(name, ""); }
#endif

namespace gt4r::test {

struct TestCase {
    const char* name;
    std::function<void()> fn;
};
std::vector<TestCase>& registry();
int& failures();
// The discs of GT4R_DISC that open (opened once); empty without the variable.
const std::vector<std::unique_ptr<Disc>>& discs();
// The same less the other releases of Gran Turismo 4 than SCUS-97328 (Europe's SCES-51719, Japan's SCPS-17001): the discs whose
// data and program addresses the tests that pin them were written for (the US disc and Prologue). Tests of every release
// use discs().
const std::vector<Disc*>& reference_discs();

// The online public test's disc (SCUS-97436): its program's tables are its own stretches (test
// disc_program_tables_online_test), its race display another build's (test disc_race_display_online_test), its saved games longer
// (docs/formats/save.md "The online public test's game data"), and its license demonstrations are under cn, eu and kr (85 each) and
// none under its own region's us, so the tests of each release's places leave it out (docs/specs/physics.md "The releases").
inline bool online_test(const Disc& d) { return d.info().serial == "SCUS_974.36"; }
// Gran Turismo 4 Spec II, made from the online public test: its program and saved games, with a module, pages and data of its own
// (docs/formats/spec_ii.md). online_test() answers true for it too.
inline bool spec_ii(const Disc& d) { return d.info().mod == DiscMod::SpecII; }
// The first disc of Gran Turismo 4 Spec II, wherever it stands in GT4R_DISC; none without it.
inline Disc* spec_ii_disc() {
    for (const auto& d : discs())
        if (spec_ii(*d)) return d.get();
    return nullptr;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};
struct Skip {
    const char* reason;
};

} // namespace gt4r::test

#define TEST(name)                                                      \
    static void test_##name();                                          \
    static ::gt4r::test::Registrar test_reg_##name(#name, test_##name); \
    static void test_##name()

#define CHECK(cond)                                                   \
    do {                                                              \
        if (!(cond)) {                                                \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++::gt4r::test::failures();                               \
        }                                                             \
    } while (0)

#define SKIP(reason) throw ::gt4r::test::Skip{reason}

namespace gt4r::test {
// `body` on the online public test's disc and on Spec II's, each of GT4R_DISC's; skipped without one.
template <typename Body>
void each_online_test_disc(Body body) {
    bool any = false;
    for (const auto& d : discs())
        if (online_test(*d)) any = true, body(d.get());
    if (!any) SKIP("needs the online public test's disc (GT4R_DISC)");
}
} // namespace gt4r::test
