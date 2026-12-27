#include "gt4r/menu/keyboard_typing.h"

#include <cctype>

namespace gt4r::menu {

namespace {

LiveWidget* find_named(LiveWidget& w, const std::string& name, bool shown_only) {
    for (const std::shared_ptr<LiveWidget>& c : w.children) {
        if (!c) continue;
        if (c->name == name && (!shown_only || (c->shown() && !c->insensitive()))) return c.get();
        if (LiveWidget* f = find_named(*c, name, shown_only)) return f;
    }
    return nullptr;
}

// A board's key with the label `ch`.
LiveWidget* key_labeled(LiveWidget& board, char ch) {
    for (const std::shared_ptr<LiveWidget>& c : board.children) {
        const std::shared_ptr<LiveWidget> label = c && c->name.rfind("key_", 0) == 0 ? c->child("label") : nullptr;
        if (label && label->data.text("text") == std::string(1, ch)) return c.get();
    }
    return nullptr;
}

// Spec II's boards: the key to press for `ch` next (the character's own, or the one that turns the boards toward it); null when no
// board has it. `there`: the key is the character's.
LiveWidget* board_key(LiveWidget& keyboard, char ch, bool& there) {
    int shown = -1, with = -1;
    LiveWidget* found = nullptr;
    for (int i = 0; i < 4; ++i) {
        const std::shared_ptr<LiveWidget> board = keyboard.child("board_" + std::to_string(i));
        if (!board) continue;
        if (board->visible()) shown = i;
        if (LiveWidget* key = key_labeled(*board, ch); key && (with < 0 || shown == i)) with = i, found = key;
    }
    there = with >= 0 && with == shown;
    if (there || with < 0 || shown < 0) return found;
    return find_named(keyboard, with / 2 != shown / 2 ? "key_sym" : "key_shift", true);
}

} // namespace

LiveWidget* KeyboardTyping::keyboard_of(LiveWidget* page) {
    if (!page) return nullptr;
    // (The box of the InputTextFace whose keys include key_enter.)
    LiveWidget* enter = find_named(*page, "key_enter", false);
    for (LiveWidget* w = enter ? enter->parent_widget() : nullptr; w && w != page; w = w->parent_widget())
        for (const std::shared_ptr<LiveWidget>& c : w->children)
            if (c && c->data.type == "InputTextFace") return w;
    return nullptr;
}

void KeyboardTyping::type(const std::string& text) {
    for (const char ch : text) {
        if ((ch >= ' ' && ch <= '~') || ch == '\b' || ch == '\n') queue_.push_back(ch);
    }
}

bool KeyboardTyping::step(Runtime& rt) {
    if (queue_.empty()) return false;
    LiveWidget* page = rt.current_page();
    LiveWidget* keyboard = keyboard_of(page);
    if (!keyboard || !rt.idle()) return keyboard != nullptr; // (the page's script still busy with the last key: wait)
    const char ch = queue_.front();
    LiveWidget* key = nullptr;
    bool there = true;
    if (ch == '\b' || ch == '\n') key = find_named(*keyboard, ch == '\b' ? "key_backspace" : "key_enter", true);
    else if (keyboard->child("board_0")) key = board_key(*keyboard, ch, there);
    else if (std::isalpha(static_cast<unsigned char>(ch))) key = find_named(*keyboard, std::string("key_") + char(std::tolower(static_cast<unsigned char>(ch))), true);
    if (there || !key || ++boards_turned_ > 2) queue_.pop_front(), boards_turned_ = 0;
    if (!key) return true;
    rt.set_focus(*page, key->self());
    rt.key(Key::Accept);
    return true;
}

} // namespace gt4r::menu
