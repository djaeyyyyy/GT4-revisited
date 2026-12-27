#pragma once

// The title page's items reached by their names: each release orders them in its own way (the online public test's page starts on
// Online, above Arcade).

#include "test_framework.h"

#include "gt4r/menu/runtime.h"

#include <string>

namespace gt4r::test {

// Down until the title's item `name` has the focus; false when none does.
inline bool title_item(menu::Runtime& rt, const std::string& name) {
    const auto there = [&] { return rt.focused() && rt.focused()->name == name; };
    for (int i = 0; i < 8 && !there(); ++i) rt.key(menu::Key::Down), rt.settle();
    return there();
}

// A new game's credits and cars: the online public test's boot gives 110,000,000 credits and every car it lists; Spec II's does not.
inline s64 starting_money(const Disc& d) { return online_test(d) && !spec_ii(d) ? 110'000'000 : 10'000; }
inline int starting_cars(const Disc& d) { return online_test(d) && !spec_ii(d) ? 721 : 0; }

} // namespace gt4r::test
