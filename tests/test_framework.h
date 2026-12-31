#pragma once

// A small test runner: TEST(name) { CHECK(...); }. Tests that need game data read the discs
// named by GT4R_DISC (paths separated by ';') and skip without it.

#include "gt4r/disc/disc.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <optional>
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
// An empty folder `name` in the system's temporary folder (emptied if there), errors ignored: its path.
std::string fresh_dir(const char* name);
// The same, throwing std::filesystem::filesystem_error when it cannot be emptied or made.
std::filesystem::path fresh(const char* name);
// Whether f() throws a FormatError (other exceptions pass on).
inline bool throws(const std::function<void()>& f) {
    try {
        f();
    } catch (const FormatError&) {
        return true;
    }
    return false;
}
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
// The first disc of Gran Turismo 4 of any release in GT4R_DISC; none without one.
inline Disc* gt4_disc() {
    for (const auto& d : discs())
        if (d->info().game == Game::GT4) return d.get();
    return nullptr;
}
// The first disc of Gran Turismo 4 of reference_discs(); none without one.
inline Disc* reference_gt4_disc() {
    for (Disc* d : reference_discs())
        if (d->info().game == Game::GT4) return d;
    return nullptr;
}
// The first or last disc of Gran Turismo 4 of reference_discs() whose program's tables are mapped; none without one.
Disc* known_gt4_disc();
Disc* last_known_gt4_disc();
// The first disc of Gran Turismo 4 Prologue in GT4R_DISC; none without one.
inline Disc* prologue_disc() {
    for (const auto& d : discs())
        if (d->info().game == Game::Prologue) return d.get();
    return nullptr;
}
// The first disc in GT4R_DISC with this serial; none without one.
inline Disc* release_disc(const char* serial) {
    for (const auto& d : discs())
        if (d->info().serial == serial) return d.get();
    return nullptr;
}

// A reader of the disc's files by path: none for a path the disc does not have (the disc keeps its volume while it is open).
inline std::function<std::optional<Bytes>(const std::string&)> reader(Disc& disc) {
    gt3r::Volume* vol = &disc.volume();
    return [vol](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = vol->find(path);
        return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
    };
}
// The names under a folder of the disc in the disc's own order, each once: a file's, and a folder's with its slash.
inline std::function<std::vector<std::string>(const std::string&)> lister(Disc& d) {
    return [&d](const std::string& folder) {
        std::vector<std::string> out;
        for (const gt3r::Volume::Entry& e : d.volume().entries()) {
            if (e.path.compare(0, folder.size(), folder) != 0) continue;
            const size_t slash = e.path.find('/', folder.size());
            std::string name = e.path.substr(folder.size(), slash == std::string::npos ? slash : slash + 1 - folder.size());
            if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(std::move(name));
        }
        return out;
    };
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
