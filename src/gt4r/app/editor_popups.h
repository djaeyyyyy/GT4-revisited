#pragma once

// The fields the save editor opens over its pages: a list to choose from, a number, a short text, a question. Each takes the
// pad (update), typed keys (key) and clicks on what it drew (click, with the area's id and argument of its HitList).

#include "gt4r/app/app.h"
#include "app/landscape.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace gt4r {

// The areas' ids (a page's own are below them).
enum PopupHit { kPopupItem = 100, kPopupKey, kPopupAnswer, kPopupPanel, kPopupCancel };

inline gt3r::UiRect popup_panel(Ui& ui, gt3r::HitList& hits, float w, float h, const std::string& title) {
    using namespace gt3r;
    hits.clear();
    const UiRect s = ui.safe();
    w = std::min(w, s.w - 12);
    h = std::min(h, s.h - ui.footer_height() - 6);
    const UiRect r{s.x + (s.w - w) / 2, s.y + (s.h - ui.footer_height() - h) / 2, w, h};
    const auto& p = ui.palette();
    ui.fill(0, 0, ui.width(), ui.height(), Color{0, 0, 0, 173});
    ui.fill(r.x, r.y, w, h, p.dark);
    hits.add(r, kPopupPanel);
    if (!title.empty()) {
        ui.gradient({r.x, r.y, r.w, 46}, p.chrome, p.panel);
        ui.label({r.x + 12, r.y, w - 110, 46}, title, 19, p.ink, 0, FontFace::Title);
        const UiRect cancel{r.right() - 94, r.y, 90, 46};
        menu_button(ui, cancel, "Cancel");
        hits.add(cancel, kPopupCancel);
    }
    return r;
}

struct ChoicePopup {
    struct Item {
        std::string label{}, note{};
        bool swatch = false, mark = false; // `mark`: the one now
        u8 rgb[3] = {};
        std::string picture{}; // what the page shows beside the list for it (a car's label)
    };
    int page_size = 10;
    gt3r::MenuScroll scroll;
    bool follow = true;
    bool active = false;
    std::string title;
    std::vector<Item> items;
    int sel = 0, held = -1;
    std::function<void(int)> done;
    std::function<void()> back; // the list before this one, opened again on cancel (set after open; none: cancel closes)
    std::string typed;

    void open(std::string t, std::vector<Item> list, int now, std::function<void(int)> f) {
        title = std::move(t), items = std::move(list), sel = std::clamp(now, 0, std::max(0, int(items.size()) - 1)), done = std::move(f), active = !items.empty();
        back = nullptr;
        scroll = {};
        follow = true;
        held = -1;
        typed.clear();
    }
    void choose(int i) {
        active = false;
        back = nullptr;
        if (const auto f = std::move(done); f && i >= 0 && i < int(items.size())) f(i);
    }
    // Triangle: back to the list before, or closed when there is none.
    void cancel() {
        active = false;
        const auto f = std::move(back);
        back = nullptr;
        if (f) f();
    }
    // Closed, whatever list came before.
    void close() { active = false, back = nullptr; }
    void move(int d) { sel = std::clamp(sel + d, 0, int(items.size()) - 1), follow = true; }
    void update(const MenuInput& m) {
        if (const int v = m.vertical()) move(v), typed.clear();
        if (m.pressed(PadButton::L1) || (m.horizontal() < 0)) move(-page_size);
        if (m.pressed(PadButton::R1) || (m.horizontal() > 0)) move(page_size);
        if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) cancel();
        else if (m.pressed(PadButton::Cross)) choose(sel);
    }
    // Letters typed go to the first item that has them.
    void key(const SDL_KeyboardEvent& k) {
        if (k.scancode == SDL_SCANCODE_ESCAPE) cancel();
        else if (k.scancode == SDL_SCANCODE_RETURN || k.scancode == SDL_SCANCODE_KP_ENTER) choose(sel);
        else if (k.scancode == SDL_SCANCODE_UP) move(-1);
        else if (k.scancode == SDL_SCANCODE_DOWN) move(1);
        else if (k.scancode == SDL_SCANCODE_PAGEUP) move(-page_size);
        else if (k.scancode == SDL_SCANCODE_PAGEDOWN) move(page_size);
        else if (k.scancode == SDL_SCANCODE_BACKSPACE) typed.clear();
        else if (k.key >= 32 && k.key < 127) {
            typed += char(std::tolower(int(k.key)));
            for (size_t i = 0; i < items.size(); ++i) {
                std::string s = items[i].label;
                for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
                if (s.find(typed) != std::string::npos) {
                    sel = int(i), follow = true;
                    return;
                }
            }
            typed = typed.substr(0, typed.size() - 1);
        }
    }
    gt3r::UiRect picture{};
    void render(Ui& ui, gt3r::HitList& hits) {
        using namespace gt3r;
        const auto& p = ui.palette();
        const float pitch = ui.touch() ? 46.0f : 32.0f;
        const bool pictures = !items.empty() && !items.front().picture.empty();
        const auto r = popup_panel(ui, hits, 570, 46 + float(items.size()) * pitch, title + (typed.empty() ? "" : "   / " + typed));
        const UiRect view{r.x, r.y + 46, r.w - (pictures ? 78 : 0), r.h - 46};
        picture = {view.right() + 7, view.y + 2, pictures ? 60.0f : 0.0f, 36};
        page_size = std::max(1, int(view.h / pitch));
        scroll.layout(view, float(items.size()) * pitch, pitch);
        if (std::exchange(follow, false)) scroll.show_row(sel);
        {
            MenuClip clip(ui, view);
            for (int i = scroll.first(); i < std::min(int(items.size()), scroll.end()); ++i) {
                const Item& it = items[size_t(i)];
                const UiRect line = scroll.row(i);
                UiRect text = line;
                if (it.swatch) text.x += 30, text.w -= 30;
                menu_row(ui, text, it.label, it.note, i == sel, false, true, i == held);
                if (it.swatch) {
                    const float y = line.y + line.h / 2 - 8;
                    ui.fill(line.x + 7, y, 23, 16, Color{it.rgb[0], it.rgb[1], it.rgb[2]});
                    ui.frame(line.x + 7, y, 23, 16, p.muted);
                }
                if (it.mark) ui.fill(line.x, line.y, 4, line.h, p.edge);
                hits.add(intersect(view, line), kPopupItem, i);
            }
            scroll.draw(ui);
        }
        ui.footer("{Up/Down} Select   {Left/Right} Page   {Cross} Choose   {Triangle} Cancel");
    }
};

// A number, or a time of minutes, seconds and thousandths.
struct NumberPopup {
    bool active = false, time = false;
    std::string title, digits;
    s64 lo = 0, hi = 0;
    int focus = 0; // 0 .. 11: 7 8 9, 4 5 6, 1 2 3, Del 0 OK
    std::function<void(s64)> done;

    static constexpr const char* kKeys[12] = {"7", "8", "9", "4", "5", "6", "1", "2", "3", "Delete", "0", "OK"};

    void open(std::string t, s64 now, s64 l, s64 h, bool is_time, std::function<void(s64)> f) {
        title = std::move(t), lo = l, hi = h, time = is_time, done = std::move(f), active = true, focus = 11;
        digits.clear(); // (empty: the value as it is)
        now_ = now;
    }
    s64 value() const {
        if (digits.empty()) return now_;
        const s64 v = std::atoll(digits.c_str());
        if (!time) return v;
        return v / 100'000 * 60'000 + std::min<s64>(v / 1'000 % 100, 59) * 1'000 + v % 1'000;
    }
    std::string text(s64 v) const {
        if (!time) return std::to_string(v);
        char b[32];
        std::snprintf(b, sizeof b, "%d'%02d.%03d", int(v / 60'000), int(v / 1'000 % 60), int(v % 1'000));
        return b;
    }
    bool fits() const { return value() >= lo && value() <= hi; }
    void add(char c) {
        if (digits.size() < (time ? 7u : 10u) && !(digits.empty() && c == '0' && time)) digits += c;
    }
    void erase() {
        if (!digits.empty()) digits.pop_back();
    }
    void finish() {
        const s64 v = std::clamp(value(), lo, hi);
        active = false;
        if (const auto f = std::move(done)) f(v);
    }
    void press(int k) {
        if (k == 9) erase();
        else if (k == 11) finish();
        else add(kKeys[k][0]);
    }
    void update(const MenuInput& m) {
        int r = focus / 3, c = focus % 3;
        r = std::clamp(r + m.vertical(), 0, 3), c = std::clamp(c + m.horizontal(), 0, 2);
        focus = r * 3 + c;
        if (m.pressed(PadButton::Cross)) press(focus);
        else if (m.pressed(PadButton::Square)) erase();
        else if (m.pressed(PadButton::Start)) finish();
        else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) active = false;
    }
    void key(const SDL_KeyboardEvent& k) {
        if (k.scancode == SDL_SCANCODE_ESCAPE) active = false;
        else if (k.scancode == SDL_SCANCODE_RETURN || k.scancode == SDL_SCANCODE_KP_ENTER) finish();
        else if (k.scancode == SDL_SCANCODE_BACKSPACE || k.scancode == SDL_SCANCODE_DELETE) erase();
        else if (k.key >= SDLK_0 && k.key <= SDLK_9) add(char(k.key));
        else if (k.scancode >= SDL_SCANCODE_KP_1 && k.scancode <= SDL_SCANCODE_KP_9) add(char('1' + (k.scancode - SDL_SCANCODE_KP_1)));
        else if (k.scancode == SDL_SCANCODE_KP_0) add('0');
    }
    void render(Ui& ui, gt3r::HitList& hits) {
        using namespace gt3r;
        const auto& p = ui.palette();
        const UiRect r = popup_panel(ui, hits, 364, ui.touch() ? 292 : 258, title);
        const float pitch = std::min(ui.touch() ? 49.0f : 40.0f, (r.h - 80) / 4);
        const float key = (r.w - 12) / 3;
        ui.label({r.x + 10, r.y + 46, r.w * .58f, 32}, text(lo) + " to " + text(hi), 14, p.muted);
        ui.label({r.x + r.w * .59f, r.y + 46, r.w * .41f - 10, 32}, text(value()), 19,
                 fits() ? digits.empty() ? p.muted : p.ink : Color{255,150,137}, 1);
        for (int i = 0; i < 12; ++i) {
            const UiRect b{r.x + 6 + float(i % 3) * key, r.y + 78 + float(i / 3) * pitch, key, pitch};
            menu_button(ui, b, kKeys[i], i == focus);
            hits.add(b, kPopupKey, i);
        }
        ui.footer("{Cross} Press   {Square} Delete   {Start} OK   {Triangle} Cancel");
    }

private:
    s64 now_ = 0;
};

// Letters, as a name page's.
struct TextPopup {
    bool active = false, upper = true;
    std::string title, value;
    size_t most = 10;
    int focus = 0; // 26 letters, then case, Delete, OK and digits
    std::function<void(const std::string&)> done;

    static constexpr int kColumns = 10;
    static std::string key_name(int i, bool up) { return i < 26 ? std::string(1, char((up ? 'A' : 'a') + i)) : i == 26 ? std::string(up ? "a-z" : "A-Z") : i == 27 ? "Del" : i == 28 ? "OK" : std::to_string(i - 29); }
    static constexpr int kCount = 39;

    void open(std::string t, std::string now, size_t n, std::function<void(const std::string&)> f) {
        title = std::move(t), value = std::move(now), most = n, done = std::move(f), active = true, focus = 0, upper = value.empty();
    }
    void add(char c) {
        if (value.size() < most) value += c;
        upper = value.empty();
    }
    void erase() {
        if (!value.empty()) value.pop_back();
        upper = value.empty();
    }
    void finish() {
        if (value.empty()) return; // (a name has a letter)
        active = false;
        if (const auto f = std::move(done)) f(value);
    }
    void press(int k) {
        if (k < 26) add(char((upper ? 'A' : 'a') + k));
        else if (k == 26) upper = !upper;
        else if (k == 27) erase();
        else if (k == 28) finish();
        else add(char('0' + k - 29));
    }
    void update(const MenuInput& m) {
        const int cell = focus + (focus >= 29); // OK spans two columns.
        const int r = std::clamp(cell / kColumns + m.vertical(), 0, 3);
        const int c = std::clamp(cell % kColumns + m.horizontal(), 0, kColumns - 1);
        focus = r == 2 ? std::min(28, 20 + c) : r * kColumns + c - (r == 3);
        if (m.pressed(PadButton::Cross)) press(focus);
        else if (m.pressed(PadButton::Square)) erase();
        else if (m.pressed(PadButton::Start)) finish();
        else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) active = false;
    }
    void key(const SDL_KeyboardEvent& k) {
        if (k.scancode == SDL_SCANCODE_ESCAPE) active = false;
        else if (k.scancode == SDL_SCANCODE_RETURN || k.scancode == SDL_SCANCODE_KP_ENTER) finish();
        else if (k.scancode == SDL_SCANCODE_BACKSPACE || k.scancode == SDL_SCANCODE_DELETE) erase();
        else if (k.key >= SDLK_0 && k.key <= SDLK_9 && !(k.mod & SDL_KMOD_SHIFT)) add(char(k.key));
        else if (k.key >= SDLK_A && k.key <= SDLK_Z) add(char((k.mod & SDL_KMOD_SHIFT ? 'A' : 'a') + (k.key - SDLK_A)));
    }
    void render(Ui& ui, gt3r::HitList& hits) {
        using namespace gt3r;
        const UiRect r = popup_panel(ui, hits, 568, ui.touch() ? 276 : 252, title);
        const float pitch = std::min(ui.touch() ? 47.0f : 41.0f, (r.h - 78) / 4);
        const float key = (r.w - 12) / kColumns;
        ui.label({r.x + 12, r.y + 46, r.w - 24, 30}, value + "_", 19, ui.palette().ink);
        for (int i = 0; i < kCount; ++i) {
            const int cell = i + (i >= 29);
            const UiRect b{r.x + 6 + float(cell % kColumns) * key, r.y + 76 + float(cell / kColumns) * pitch, i == 28 ? 2 * key : key, pitch};
            menu_button(ui, b, key_name(i, upper), i == focus);
            hits.add(b, kPopupKey, i);
        }
        ui.footer("{Cross} Press   {Square} Delete   {Start} OK   {Triangle} Cancel");
    }
};

struct QuestionPopup {
    bool active = false;
    std::string text;
    std::vector<std::pair<std::string, std::function<void()>>> answers;
    int focus = 0;

    void open(std::string t, std::vector<std::pair<std::string, std::function<void()>>> a, int initial = 0) {
        text = std::move(t);
        answers = std::move(a);
        focus = std::clamp(initial, 0, std::max(0, int(answers.size()) - 1));
        active = !answers.empty();
    }
    void answer(int i) {
        active = false;
        if (i >= 0 && i < int(answers.size()))
            if (const auto f = answers[size_t(i)].second) f();
    }
    void update(const MenuInput& m) {
        focus = std::clamp(focus + m.vertical() + m.horizontal(), 0, int(answers.size()) - 1);
        if (m.pressed(PadButton::Cross)) answer(focus);
        else if (m.pressed(PadButton::Triangle) || m.pressed(PadButton::Circle)) active = false;
    }
    void render(Ui& ui, gt3r::HitList& hits) {
        using namespace gt3r;
        const float w = std::min(535.0f, ui.safe().w - 12);
        const auto lines = Ui::wrap(text, (w - 28) * Ui::kBodyEm / 16);
        const float actions = ui.touch() ? 47.0f : 38.0f;
        const float height = 26 + float(lines.size()) * 19 + float(answers.size()) * actions;
        const UiRect r = popup_panel(ui, hits, w, height, "");
        const float y = r.bottom() - 6 - float(answers.size()) * actions;
        const float pitch = std::min(19.0f, (y - r.y - 12) / float(std::max<size_t>(lines.size(), 1)));
        for (size_t i = 0; i < lines.size(); ++i)
            ui.label({r.x + 14, r.y + 7 + float(i) * pitch, r.w - 28, pitch}, lines[i], std::min(pitch, 16.0f), ui.palette().ink);
        for (int i = 0; i < int(answers.size()); ++i) {
            const UiRect b{r.x + 7, y + float(i) * actions, r.w - 14, actions};
            menu_button(ui, b, answers[size_t(i)].first, i == focus);
            hits.add(b, kPopupAnswer, i);
        }
        ui.footer("{Up/Down} Select   {Cross} Choose   {Triangle} Cancel");
    }
};

} // namespace gt4r
