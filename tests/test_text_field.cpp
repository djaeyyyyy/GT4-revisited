// The text fields of the app's own pages (src/gt4r/app/text_field.h): the game's keyboard tapped key by key, the system's
// screen keyboard kept closed, a real keyboard's typing. No game data.

#include "test_framework.h"

#include "gt4r/app/text_field.h"

#include <SDL3/SDL_hints.h>

#include <string>
#include <vector>

using gt4r::TextField;
using Action = gt3r::PointerInput::Action;
using Result = TextField::Result;

namespace {
// A page drawn in memory, for where the keyboard's keys are.
struct Page {
    SDL_Surface* surface = SDL_CreateSurface(640, 360, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    ~Page() {
        if (renderer) SDL_DestroyRenderer(renderer);
        if (surface) SDL_DestroySurface(surface);
    }
};

// The first key from the top left, as drawn: the 1 of either layout.
bool first_key(const TextField& f, float& x, float& y) {
    for (y = 0; y < 360; y += 2)
        for (x = 0; x < 640; x += 2)
            if (f.keyboard().clickable(x, y)) return true;
    return false;
}
// The last one: the finishing key.
bool last_key(const TextField& f, float& x, float& y) {
    for (y = 358; y >= 0; y -= 2)
        for (x = 638; x >= 0; x -= 2)
            if (f.keyboard().clickable(x, y)) return true;
    return false;
}
} // namespace

TEST(text_field_types_by_taps) {
    Page page;
    CHECK(page.renderer != nullptr);
    if (!page.renderer) return;
    gt3r::Ui ui(page.renderer);
    const gt3r::MenuInput none;
    for (const TextField::Layout layout : {TextField::Layout::Text, TextField::Layout::Number}) {
        TextField f;
        f.open("Title", "Done", "20", false, layout, true);
        CHECK(f.active() && f.keyboard_open());
        CHECK(f.update(nullptr, none, {}) == Result::None); // (the press that opened it)
        f.draw(ui);
        float x = 0, y = 0;
        CHECK(first_key(f, x, y));
        CHECK(f.update(nullptr, none, {{Action::Kind::Click, x, y}}) == Result::None);
        CHECK(f.update(nullptr, none, {{Action::Kind::Click, x, y}}) == Result::None);
        CHECK(f.text == "2011");
        CHECK(last_key(f, x, y));
        CHECK(f.update(nullptr, none, {{Action::Kind::Click, x, y}}) == Result::Done);
        CHECK(!f.active() && !f.keyboard_open());
    }
}

TEST(text_field_back_cancels) {
    TextField f;
    const gt3r::MenuInput none;
    f.open("Title", "Done", "", false, TextField::Layout::Text, true);
    f.update(nullptr, none, {});
    CHECK(f.update(nullptr, none, {{Action::Kind::Back, 10, 10}}) == Result::Cancel);
    CHECK(!f.active());
}

TEST(text_field_real_keyboard_closes_the_games) {
    TextField f;
    const gt3r::MenuInput none;
    f.open("Title", "Done", "My ", false, TextField::Layout::Text, true);
    f.update(nullptr, none, {});
    SDL_Event e{};
    e.type = SDL_EVENT_TEXT_INPUT, e.text.text = "race";
    f.event(e);
    CHECK(f.active() && !f.keyboard_open());
    CHECK(f.text == "My race");
    e = {};
    e.type = SDL_EVENT_KEY_DOWN, e.key.key = SDLK_RETURN;
    f.event(e);
    CHECK(f.update(nullptr, none, {}) == Result::Done);
    CHECK(!f.active());
}

TEST(text_field_keeps_the_systems_keyboard_closed) {
    const bool video = SDL_WasInit(SDL_INIT_VIDEO) != 0;
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    if (!video && !SDL_InitSubSystem(SDL_INIT_VIDEO)) SKIP("no video");
    SDL_Window* window = SDL_CreateWindow("", 64, 64, SDL_WINDOW_HIDDEN);
    CHECK(window != nullptr);
    if (window) {
        SDL_ResetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD);
        TextField f;
        const gt3r::MenuInput none;
        f.open("Title", "Done", "", false, TextField::Layout::Text, true);
        f.update(window, none, {});
        CHECK(SDL_TextInputActive(window));
        CHECK(!SDL_GetHintBoolean(SDL_HINT_ENABLE_SCREEN_KEYBOARD, true));
        f.update(window, none, {{Action::Kind::Back, 0, 0}});
        CHECK(!SDL_TextInputActive(window));
        SDL_DestroyWindow(window);
    }
    if (!video) SDL_QuitSubSystem(SDL_INIT_VIDEO);
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
}
