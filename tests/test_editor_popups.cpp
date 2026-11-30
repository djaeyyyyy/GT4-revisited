// The save editor's list to choose from (src/gt4r/app/editor_popups.h): lists opened one from another, and Triangle going back
// through them. No game data.

#include "test_framework.h"

#include "gt4r/app/editor_popups.h"

#include <string>
#include <vector>

using gt4r::ChoicePopup;

namespace {
std::vector<ChoicePopup::Item> items(int n) {
    std::vector<ChoicePopup::Item> v;
    for (int i = 0; i < n; ++i) v.push_back({"Item " + std::to_string(i), ""});
    return v;
}

// A maker, a car of it, a paint (the save editor's "Add a car"), each list going back to the one before on the one chosen there.
struct Steps {
    ChoicePopup p;
    std::string added;
    void makers(int at = 0) {
        p.open("whose?", items(5), at, [this](int i) { cars(i); });
    }
    void cars(int maker, int at = 0) {
        p.open("which?", items(8), at, [this, maker](int i) {
            p.open("paint?", items(3), 0, [this, maker, i](int paint) { added = std::to_string(maker) + "/" + std::to_string(i) + "/" + std::to_string(paint); });
            p.back = [this, maker, i] { cars(maker, i); };
        });
        p.back = [this, maker] { makers(maker); };
    }
};
} // namespace

TEST(editor_popup_cancel_goes_back_a_list) {
    Steps s;
    s.makers();
    s.p.choose(3); // the fourth maker
    CHECK(s.p.active && s.p.title == "which?");
    s.p.choose(6); // its seventh car
    CHECK(s.p.active && s.p.title == "paint?");
    // Triangle in the paints: the cars again, on the one chosen.
    s.p.cancel();
    CHECK(s.p.active && s.p.title == "which?" && s.p.sel == 6);
    // And in the cars: the makers, on the one chosen.
    s.p.cancel();
    CHECK(s.p.active && s.p.title == "whose?" && s.p.sel == 3);
    // The first list: closed.
    s.p.cancel();
    CHECK(!s.p.active);
    CHECK(s.added.empty());
}

TEST(editor_popup_choose_and_close_forget_the_list_before) {
    Steps s;
    s.makers();
    s.p.choose(1);
    s.p.choose(2);
    s.p.choose(0); // a paint: the car is added, nothing is open
    CHECK(s.added == "1/2/0");
    CHECK(!s.p.active);
    s.p.cancel(); // (nothing to go back to)
    CHECK(!s.p.active);
    // Closed beside the list: no list before it opens again.
    s.makers();
    s.p.choose(4);
    s.p.close();
    CHECK(!s.p.active);
    s.p.cancel();
    CHECK(!s.p.active);
}
