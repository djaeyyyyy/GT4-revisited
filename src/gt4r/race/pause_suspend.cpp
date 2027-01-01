#include "gt4r/race/pause_suspend.h"

#include "gt4r/menu/text_table.h"

#include <algorithm>
#include <initializer_list>
#include <string_view>

namespace gt4r::race {
namespace {

using Movie = StrobeMovie;
constexpr float kRowStep = 30; // the menu's rows' distance

// AVM1: strings and whole numbers pushed in order; a call's result dropped.
struct Script {
    Bytes code;
    void text(std::string_view s) {
        const size_t n = s.size() + 2;
        code.insert(code.end(), {0x96, u8(n), u8(n >> 8), 0});
        code.insert(code.end(), s.begin(), s.end());
        code.push_back(0);
    }
    void number(u32 v) { code.insert(code.end(), {0x96, 5, 0, 7, u8(v), u8(v >> 8), u8(v >> 16), u8(v >> 24)}); }
    void ops(std::initializer_list<u8> o) { code.insert(code.end(), o); }
};
// EXIT_MENU(result); stop
Bytes exit_menu(std::string_view result) {
    Script s;
    s.text(result), s.number(1), s.text("EXIT_MENU"), s.ops({0x3D, 0x17, 0x07, 0});
    return s.code;
}
// _root.gotoAndPlay(label), or of the root's variable `topMenu` (the menu this pause opened with); stop
Bytes go_to(std::string_view label) {
    Script s;
    if (label.empty()) s.text("_root"), s.ops({0x1C}), s.text("topMenu"), s.ops({0x4E});
    else s.text(label);
    s.number(1), s.text("_root"), s.ops({0x1C}), s.text("gotoAndPlay"), s.ops({0x52, 0x17, 0x07, 0});
    return s.code;
}

bool script_has(const Movie& m, int block, std::string_view word) {
    if (block < 0 || size_t(block) >= m.actions.size()) return false;
    const Bytes& a = m.actions[size_t(block)];
    std::string w(word);
    w.push_back('\0');
    return std::search(a.begin(), a.end(), w.begin(), w.end(), [](u8 x, char y) { return x == u8(y); }) != a.end();
}
// The script a row runs once its press has played: EXIT_MENU(result). Its place in the sprite's frame actions; -1 none.
int row_action(const Movie& m, size_t sprite, std::string_view result) {
    if (sprite >= m.sprites.size()) return -1;
    const auto& actions = m.sprites[sprite].frame_actions;
    for (size_t i = 0; i < actions.size(); ++i)
        if (script_has(m, actions[i].second, "EXIT_MENU") && script_has(m, actions[i].second, result)) return int(i);
    return -1;
}

bool has_text(const Movie& m, size_t sprite, int deep = 0) {
    if (sprite >= m.sprites.size() || deep > 8) return false;
    for (const Movie::Track& t : m.sprites[sprite].tracks) {
        if (t.kind == Movie::kText && t.index < m.texts.size()) return true;
        if (t.kind == Movie::kSprite && has_text(m, t.index, deep + 1)) return true;
        if (t.kind == Movie::kButton && t.index < m.buttons.size())
            for (u16 s : m.buttons[t.index].states)
                if (has_text(m, s, deep + 1)) return true;
    }
    return false;
}

// A sprite again with other words: what holds no text is shared with the first.
u16 reworded(Movie& m, u16 sprite, const std::string& words, int deep = 0) {
    if (!has_text(m, sprite, deep)) return sprite;
    Movie::Sprite copy = m.sprites[sprite];
    for (Movie::Track& t : copy.tracks) {
        if (t.kind == Movie::kText && t.index < m.texts.size()) {
            Movie::TextField f = m.texts[t.index];
            f.text = words;
            m.texts.push_back(std::move(f));
            t.index = u16(m.texts.size() - 1);
        } else if (t.kind == Movie::kSprite) {
            t.index = reworded(m, t.index, words, deep + 1);
        } else if (t.kind == Movie::kButton && t.index < m.buttons.size()) {
            Movie::Button b = m.buttons[t.index];
            for (u16& s : b.states) s = reworded(m, s, words, deep + 1);
            m.buttons.push_back(std::move(b));
            t.index = u16(m.buttons.size() - 1);
        }
    }
    m.sprites.push_back(std::move(copy));
    return u16(m.sprites.size() - 1);
}
std::optional<u16> new_row(Movie& m, u16 sprite, int action, const std::string& words, Bytes script) {
    const u16 row = reworded(m, sprite, words);
    // A graphical label cannot be reworded. Never redirect the original button's action.
    if (row == sprite) return std::nullopt;
    m.actions.push_back(std::move(script));
    m.sprites[row].frame_actions[size_t(action)].second = int(m.actions.size() - 1);
    return row;
}

} // namespace

const char* suspend_word(std::string_view language, std::string_view key) {
    // (the discs' own turns and words: "Exit Sure?" is 本当に終了しますか？ in raceJP.rt2, 確定要結束嗎？ in raceTW.rt2,
    // 确定要结束吗? in raceCN.rt2; キャンセル, 上書き, 取消 and 覆寫 are their menus')
    struct Words {
        std::string_view language;
        const char *suspend, *cancel, *question, *replace;
    };
    static constexpr Words kWords[] = {
        {"JP", "中断セーブ", "キャンセル", "中断セーブして終了？", "中断データを上書き？"},
        {"TW", "存檔點", "取消", "建立存檔點並結束嗎？", "確定要覆寫存檔點嗎？"},
        {"CN", "存档点", "取消", "建立存档点并结束吗?", "确定要覆盖存档点吗?"},
        // (beside their race<language>.rt2's EXIT and "Exit Sure?": SALIR, QUITTER, VERLASSEN, ESCI)
        // Fallbacks for discs with incomplete localized text tables. Prefer the disc when available.
        {"ES", "SUSPENDER", "CANCELAR", "¿Suspender y salir?", "¿Sobrescribir datos?"},
        {"FR", "SUSPENDRE", "ANNULER", "Suspendre et quitter ?", "Écraser sauvegarde ?"},
        {"DE", "UNTERBRECHEN", "ABBRECHEN", "Rennen unterbrechen?", "Überschreiben?"},
        {"IT", "SOSPENDI", "ANNULLA", "Sospendere e uscire?", "Sovrascrivi?"},
    };
    for (const Words& w : kWords) {
        if (w.language != language) continue;
        if (key == "SUSPEND") return w.suspend;
        if (key == "CANCEL") return w.cancel;
        if (key == kSuspendQuestion) return w.question;
        if (key == kReplaceQuestion) return w.replace;
    }
    return nullptr;
}

DiscWords read_disc_words(const std::function<std::optional<Bytes>(const std::string&)>& read, const std::string& language) {
    DiscWords w;
    const auto find = [&](const char* project, const char* page, const char* key) -> std::string {
        const std::optional<Bytes> file = read("projects/" + std::string(project) + "/" + language + "/rtext.rt2");
        if (!file || !menu::TextTable::is_table(*file)) return {};
        const menu::TextTable table = menu::TextTable::parse(*file);
        const std::string* t = table.find(page, key);
        return t && *t != key ? *t : std::string(); // (a key for its own text: not translated)
    };
    if (language != "ES" && language != "FR" && language != "DE" && language != "IT") return w;
    w.cancel = find("cursor", "CursorProject::ProgressDialog", "CANCEL");
    // "Overwrite save" as a question, by the language's own marks.
    if (std::string t = find("memcard", "MemcardProject::StoreHouse", "over write"); !t.empty())
        w.replace = language == "ES" ? "¿" + t + "?" : language == "FR" ? t + " ?" : t + "?";
    return w;
}

std::optional<StrobeMovie> with_suspend_row(const StrobeMovie& pause, const std::string& question, std::string_view language, const DiscWords& disc) {
    const auto label_text = [language, &disc](const std::string& key) -> std::string {
        if (key == "CANCEL" && !disc.cancel.empty()) return disc.cancel;
        if (key == kReplaceQuestion && !disc.replace.empty()) return disc.replace;
        if (const char* translated = suspend_word(language, key)) return translated;
        return key;
    };
    Movie m = pause;
    if (m.sprites.empty()) return std::nullopt;
    const int confirm = m.sprites[0].label("CONFIRM");
    if (confirm < 0) return std::nullopt;

    // The menus: the row in EXIT's place, EXIT and what is under it a row down, the panel and its corners with them.
    std::optional<u16> suspend;
    for (const char* label : {"MENU_NORMAL", "MENU_RETRY", "MENU_NO_SCREEN", "MENU_NO_SCREEN_NO_RETRY"}) {
        const int from = m.sprites[0].label(label);
        if (from < 0) return std::nullopt;
        int exit = -1, action = -1, panel = -1;
        for (size_t i = 0; i < m.sprites[0].tracks.size(); ++i) {
            const Movie::Track& t = m.sprites[0].tracks[i];
            if (t.kind == Movie::kSprite && t.first >= from && t.first <= from + 1 && !t.keys.empty())
                if (const int a = row_action(m, t.index, "exit"); a >= 0) exit = int(i), action = a;
        }
        if (exit < 0) return std::nullopt;
        const int end = m.sprites[0].tracks[size_t(exit)].end;
        for (size_t i = 0; i < m.sprites[0].tracks.size(); ++i) {
            const Movie::Track& t = m.sprites[0].tracks[i];
            if (t.kind == 0 && t.first == from && t.end == end && t.index < m.shapes.size()) panel = int(i);
        }
        if (panel < 0) return std::nullopt;
        if (!suspend) {
            suspend = new_row(m, m.sprites[0].tracks[size_t(exit)].index, action, label_text("SUSPEND"), go_to(kSuspendPage));
            if (!suspend) return std::nullopt;
        }

        std::vector<Movie::Track>& tracks = m.sprites[0].tracks;
        Movie::Track row = tracks[size_t(exit)];
        row.index = *suspend, ++row.depth;
        const float top = row.keys.back().y - 1;
        Movie::Shape tall = m.shapes[tracks[size_t(panel)].index];
        const float bottom = tall.y1;
        for (Movie::Shape::Group& g : tall.groups)
            for (Movie::Point& p : g.triangles)
                if (p.y > bottom / 2) p.y += kRowStep; // (its lower corners are notched)
        tall.y1 += kRowStep;
        m.shapes.push_back(std::move(tall));
        tracks[size_t(panel)].index = u16(m.shapes.size() - 1);
        for (Movie::Track& t : tracks) {
            // (the corners' keys run on through every menu: only this one's)
            for (size_t k = 0; k < t.keys.size(); ++k)
                if (const int frame = t.first + int(k); t.first < end && t.end > from && frame >= from && frame < end && t.keys[k].y >= top)
                    t.keys[k].y += kRowStep;
        }
        tracks.push_back(std::move(row));
    }

    // The question's page: "Exit Sure?" again on frames of its own after the last.
    Movie::Sprite root = m.sprites[0];
    const int last = root.frames, move = last - confirm;
    std::vector<Movie::Track> page;
    int asked = -1, ok = -1, cancel = -1, ok_action = -1, cancel_action = -1;
    for (Movie::Track& t : root.tracks) {
        if (t.end != last) continue;
        if (t.first < confirm) { // the title bar and the corners, there throughout
            t.end += move;
            continue;
        }
        const int i = int(page.size());
        if (t.kind == Movie::kText && !t.keys.empty() && t.index < m.texts.size() && (asked < 0 || t.keys.back().y > page[size_t(asked)].keys.back().y)) asked = i;
        if (t.kind == Movie::kSprite) {
            if (const int a = row_action(m, t.index, "continue"); a >= 0) cancel = i, cancel_action = a;
            else if (const int b = row_action(m, t.index, "exit"); b >= 0) ok = i, ok_action = b;
        }
        page.push_back(t);
        page.back().first += move, page.back().end += move;
    }
    if (asked < 0 || ok < 0 || cancel < 0) return std::nullopt;
    Movie::TextField text = m.texts[page[size_t(asked)].index];
    text.text = label_text(question);
    text.x0 -= 30, text.x1 += 30; // (the panel's width)
    m.texts.push_back(std::move(text));
    page[size_t(asked)].index = u16(m.texts.size() - 1);
    // OK first, with the focus; CANCEL under it.
    Movie::Track &yes = page[size_t(ok)], &no = page[size_t(cancel)];
    const auto accept = new_row(m, yes.index, ok_action, "OK", exit_menu("suspend"));
    const auto back = new_row(m, no.index, cancel_action, label_text("CANCEL"), go_to(""));
    if (!accept || !back) return std::nullopt;
    yes.index = *accept;
    no.index = *back;
    std::swap(yes.keys, no.keys), std::swap(yes.name, no.name);
    root.tracks.insert(root.tracks.end(), page.begin(), page.end());
    for (size_t i = 0, n = root.frame_actions.size(); i < n; ++i)
        if (const auto [frame, block] = root.frame_actions[i]; frame >= confirm) root.frame_actions.push_back({frame + move, block});
    root.labels.push_back({confirm + move, kSuspendPage});
    root.frames += move;
    std::stable_sort(root.tracks.begin(), root.tracks.end(), [](const Movie::Track& a, const Movie::Track& b) { return a.depth < b.depth; });
    m.sprites[0] = std::move(root);
    return m;
}

} // namespace gt4r::race
