#pragma once

// A text field of the app's own pages (an event's title, a race's or a camera's name, a sum): typed on the game's own keyboard
// (engine app/text_keyboard.h) with the pad, the mouse or a finger, or on a real keyboard. The system's screen keyboard stays
// closed: the game's is the one a phone types on.

#include "gt4r/app/app.h"

#include "app/text_keyboard.h"

#include <SDL3/SDL_keyboard.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>
#include <vector>

namespace gt4r {

// SDL's text input on for a real keyboard's letters, the system's screen keyboard closed (gt3r::stop_text_input ends it).
inline void start_typing(SDL_Window* window) {
#if defined(SDL_PLATFORM_IOS)
    // (iOS opens its screen keyboard with any text input, whatever the hint: only with a keyboard connected, whose keys then type)
    if (!SDL_HasKeyboard()) return;
#endif
    gt3r::start_text_input(window, true);
}

class TextField {
public:
    using Result = gt3r::TextKeyboard::Result;
    using Layout = gt3r::TextKeyboard::Layout;

    std::string text;

    // `game_keyboard`: the game's own keyboard is shown; without it a real keyboard types in place.
    void open(std::string title, std::string done, std::string now, bool upper, Layout layout, bool game_keyboard) {
        text = std::move(now), layout_ = layout, typed_ = Result::None;
        active_ = true, started_ = false;
        if (game_keyboard) keys_.open(std::move(title), std::move(done), upper, layout);
        else keys_.close();
    }
    // Shown unless a real keyboard was the last input; always on a phone or tablet.
    void open(const App& app, std::string title, std::string done, std::string now, bool upper = false, Layout layout = Layout::Text) {
        open(std::move(title), std::move(done), std::move(now), upper, layout, !Ui::prompts_keyboard() || app.touch_ui());
    }
    bool active() const { return active_; }
    bool keyboard_open() const { return active_ && keys_.is_open(); }
    const gt3r::TextKeyboard& keyboard() const { return keys_; }

    // Screen::on_event, while active.
    void event(const SDL_Event& e) {
        if (!active_) return;
        if (e.type == SDL_EVENT_TEXT_INPUT) keys_.close(); // (a real keyboard types: ours is not needed)
        if (const Result r = gt3r::text_field_event(e, text, !keys_.is_open()); r != Result::None) typed_ = r;
    }
    // Once per update while active; Done or Cancel as it closes.
    Result update(SDL_Window* window, const MenuInput& menu, const std::vector<gt3r::PointerInput::Action>& pointer) {
        if (!active_) return Result::None;
        if (!started_) {
            started_ = true, window_ = window;
            start_typing(window_);
            return Result::None; // (the press that opened it is not its first key)
        }
        Result r = std::exchange(typed_, Result::None);
        if (keys_.is_open())
            if (const Result pressed = keys_.update(menu, pointer, text); pressed != Result::None) r = pressed;
        if (layout_ == Layout::Number) std::erase_if(text, [](char c) { return !std::isdigit(static_cast<unsigned char>(c)); });
        if (r == Result::None) return r;
        active_ = false;
        keys_.close();
        gt3r::stop_text_input(std::exchange(window_, nullptr));
        return r;
    }
    Result update(App& app) { return update(SDL_GetRenderWindow(app.renderer()), app.menu(), app.pointer()); }
    void draw(Ui& ui) { keys_.draw(ui, text); }

private:
    gt3r::TextKeyboard keys_;
    Layout layout_ = Layout::Text;
    Result typed_ = Result::None; // what a real keyboard's Enter or Esc said
    bool active_ = false, started_ = false;
    SDL_Window* window_ = nullptr;
};

} // namespace gt4r
