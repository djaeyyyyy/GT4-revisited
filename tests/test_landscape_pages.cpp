// Exercise the same row geometry and input as the Revisited pages with no disc or window.
#include "test_framework.h"
#include "gt4r/app/page.h"

namespace {
using Action = gt3r::MenuAction;
using K = Action::Kind;
using gt3r::PadButton;
constexpr double step = 1.0 / 60;

struct Canvas {
    SDL_Surface* surface = SDL_CreateSurface(800, 360, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    ~Canvas() {
        if (renderer) SDL_DestroyRenderer(renderer);
        if (surface) SDL_DestroySurface(surface);
    }
};

gt3r::MenuInput press(PadButton button) {
    gt3r::PadState pad;
    pad.connected = true;
    pad.buttons = gt3r::u16(1u << unsigned(button));
    gt3r::MenuInput input;
    input.update(pad, step);
    return input;
}

gt4r::PageRows::Done tap(gt4r::PageRows& page, float x, float y) {
    const Action actions[]{{K::Press, x, y}, {K::Click, x, y}};
    return page.update({}, actions, step);
}
} // namespace

TEST(landscape_page_viewport_and_pinned_action) {
    Canvas canvas;
    CHECK(canvas.renderer);
    if (!canvas.renderer) return;
    gt3r::Ui ui(canvas.renderer, gt3r::MenuTitle::GT4);
    ui.landscape_layout(800, 360, 800, 360, {32, 6, 756, 340}, gt3r::MenuDevice::Touch, 1);
    gt4r::PageRows page;
    int choice = -1, starts = 0;
    page.heading("Grid");
    page.info("Limit", "6");
    page.action("Unavailable", "", "", [&] { choice = 100; }).enabled = false;
    for (int i = 0; i < 18; ++i) page.action("Entry", std::to_string(i), "Open", [&, i] { choice = i; });
    page.action("Start", "", "Start", [&] { ++starts; });
    const auto draw = [&] { page.render(ui, {32, 54, 540, 184}, true, int(page.rows.size()) - 1, {676, 6, 112, 48}); };
    draw();
    CHECK(page.selected == 3);
    CHECK(!tap(page, 220, 66).changed);
    CHECK(!tap(page, 220, 95).changed);
    CHECK(!tap(page, 220, 117).changed);
    CHECK(!tap(page, 220, 241).changed); // the undrawn part of a partial row
    CHECK(choice == -1);
    CHECK(tap(page, 220, 155).changed && choice == 0);
    const Action drag[]{{K::Press, 200, 204}, {K::Drag, 210, 74, 200, 204}, {K::DragEnd, 210, 74, 200, 204}};
    CHECK(!page.update({}, drag, step).changed);
    draw();
    CHECK(page.scroll.first > 0 && choice == 0);
    CHECK(!tap(page, 210, 50).changed);
    CHECK(tap(page, 210, 85).changed && choice > 0);
    CHECK(tap(page, 710, 30).changed && starts == 1);
    draw();
    CHECK(page.selected == int(page.rows.size()) - 1);
    page.rows.back().enabled = false;
    draw();
    CHECK(!tap(page, 710, 30).changed && starts == 1);
    CHECK(page.selected == int(page.rows.size()) - 2);
    CHECK(page.update(press(PadButton::Cross), {}, step).changed && choice == 17);
}

TEST(landscape_page_choices_and_secondary_actions) {
    Canvas canvas;
    CHECK(canvas.renderer);
    if (!canvas.renderer) return;
    gt3r::Ui ui(canvas.renderer, gt3r::MenuTitle::GT4);
    ui.set_layout(800, 360, {0, 0, 800, 360}, true);
    gt4r::PageRows page;
    int primary = 0, secondary = 0, clearing = 0, value = 0;
    page.choice("Vibration", {"Off", "On"}, 0, [&](size_t v) { value = int(v); });
    auto& row = page.choice("Paint", {"Black", "Silver", "Green"}, 0, [&](size_t v) { value = int(v); });
    row.press = [&] { ++primary; };
    row.options_on_tap = true;
    auto& bind = page.action("Accelerate", "Cross", "Replace", [&] { ++primary; });
    bind.other = [&] { ++secondary; };
    bind.other_hint = "Add binding";
    bind.clear = [&] { ++clearing; };
    const auto draw = [&] {
        page.render(ui, {60, 48, 560, 265});
        page.overlay(ui);
    };
    draw();
    CHECK(tap(page, 120, 75).changed && value == 1 && !page.choosing());
    CHECK(tap(page, 155, 125).consumed && page.choosing());
    draw();
    CHECK(tap(page, 372, 248).consumed && value == 2 && !page.choosing());
    CHECK(primary == 0);
    CHECK(page.update(press(PadButton::Cross), {}, step).changed && primary == 1);
    CHECK(tap(page, 589, 165).consumed && page.choosing());
    draw();
    CHECK(tap(page, 110, 162).consumed && !page.choosing()); // outside cancels without rebinding
    CHECK(primary == 1 && secondary == 0 && clearing == 0);
    CHECK(tap(page, 589, 165).consumed);
    draw();
    CHECK(page.update(press(PadButton::Down), {}, step).consumed);
    CHECK(page.update(press(PadButton::Cross), {}, step).consumed);
    CHECK(clearing == 1 && secondary == 0);
    CHECK(page.update(press(PadButton::Square), {}, step).changed && secondary == 1);
    CHECK(tap(page, 589, 165).consumed);
    page.rows.back().label = "Brake"; // a different binding now occupies the same slot
    CHECK(!page.update(press(PadButton::Cross), {}, step).changed && secondary == 1);
}

TEST(landscape_page_confirm_requires_a_new_action) {
    Canvas canvas;
    CHECK(canvas.renderer);
    if (!canvas.renderer) return;
    gt3r::Ui ui(canvas.renderer, gt3r::MenuTitle::GT4);
    ui.landscape_layout(800, 360, 800, 360, {0, 0, 800, 360}, gt3r::MenuDevice::Touch, 1);
    int deleted = 0, canceled = 0;
    gt4r::PageQuestion question;
    const auto ask = [&] {
        question.ask("Delete setup?", {"Weekend"}, "Delete", "Cancel", [&] { ++deleted; }, [&] { ++canceled; });
    };
    const Action yes[]{{K::Click, 541, 222}};
    ask();
    question.update({}, yes, step); // no buttons before first draw
    CHECK(question.open() && deleted == 0);
    question.render(ui);
    question.update(press(PadButton::Cross), {}, step);
    CHECK(!question.open() && deleted == 0 && canceled == 1);
    ask();
    question.render(ui);
    const Action swipe[]{{K::Press, 450, 173}, {K::Drag, 541, 222, 450, 173}, {K::DragEnd, 541, 222, 450, 173}};
    question.update({}, swipe, step);
    CHECK(question.open() && deleted == 0);
    question.update({}, yes, step);
    CHECK(!question.open() && deleted == 1);
    question.update({}, yes, step);
    CHECK(deleted == 1);
}

TEST(landscape_binding_columns) {
    Canvas canvas;
    CHECK(canvas.renderer);
    if (!canvas.renderer) return;
    gt3r::Ui ui(canvas.renderer, gt3r::MenuTitle::GT4);
    ui.set_layout(800, 360, {0, 0, 800, 360}, true);
    gt4r::PageRows page;
    auto& row = page.action("Steer left (digital)", "D-pad left", "Bind", [] {});
    row.keys = "Key Left";
    row.other = [] {};
    bool cleared_keys = false;
    row.clear = [&] { cleared_keys = page.keyboard_column; };
    page.render(ui, {60, 48, 560, 265});
    CHECK(tap(page, 495, 75).changed && page.keyboard_column);
    CHECK(tap(page, 310, 75).changed && !page.keyboard_column);
    CHECK(page.update(press(PadButton::Right), {}, step).consumed && page.keyboard_column);
    CHECK(page.update(press(PadButton::Left), {}, step).consumed && !page.keyboard_column);
    CHECK(tap(page, 590, 75).consumed && page.choosing());
    page.overlay(ui);
    page.update(press(PadButton::Down), {}, step);
    page.update(press(PadButton::Down), {}, step);
    page.update(press(PadButton::Cross), {}, step);
    CHECK(cleared_keys && !page.choosing());
}
