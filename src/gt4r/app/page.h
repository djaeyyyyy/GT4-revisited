#pragma once
#include <optional>

// The app's own pages share value rows, scrolling and confirmation dialogs.
// The same actions are available by touch, mouse, keyboard and controller.

#include "app/landscape.h"
#include "gt4r/app/drag_scroll.h"

#include <SDL3/SDL_dialog.h>

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gt4r {

class App;

// The header of an app page with a "< Back" button at its left, then the title (as GT3 Revisited's pages have it): a click or a
// tap on the button is the page's Triangle (App::set_back_button). `back`: "< Back", or "< Back to game" when Triangle goes back
// to the game's page the page was opened from.
void page_header(App& app, gt3r::Ui& ui, std::string_view title, std::string_view hint, std::string_view back = "< Back");

// The place of a list's first shown row: kept while it can be, moved only so far that the selected row shows.
struct ListScroll {
    int first = 0;
    int keep(int selected, int count, int shown);      // after a key moved the selection
};

// The rows of a list page for the mouse: render() says where they are, update() what the mouse did with them.
class RowPointer {
public:
    struct Hit {
        int list = 0, row = -1;
        bool click = false; // else the mouse moved onto it
    };
    void begin() { areas_.clear(); }
    // Rows first .. first + count - 1 of `list`, each `h` tall, from (x, y).
    void rows(int list, int first, int count, float x, float y, float w, float h);
    // A single place (a button): row `row` of `list`.
    void place(int list, int row, const gt3r::UiRect& r);
    // What the mouse did this frame, in order.
    std::vector<Hit> read(App& app) const;
    // The wheel's turns over a list (0 when the mouse is not on it), with the rows a drag started on it moved the list.
    float wheel(App& app, int list) const;
    // For a list that keeps its selection in the middle: a click selects a row (true: the row that was selected already, to open
    // it), the wheel moves the selection among `count`. The row the mouse is on, -1: none.
    bool pick(App& app, int list, int& selected, int count) const;
    int over(App& app, int list) const;

private:
    struct Area {
        gt3r::UiRect r;
        int list, first, count; // (count rows of r.h / count)
    };
    std::vector<Area> areas_;
    mutable std::vector<std::pair<int, DragScroll>> drags_; // (a list's)
};

struct PageRow {
    enum class Kind { Action, Choice, Slider, Info, Heading };
    Kind kind = Kind::Info;
    std::string label, value;
    bool enabled = true, bad = false; // bad: the value in red
    std::string tag;                  // a word beside the value ("after a restart")
    float fraction = 0;               // a slider's
    std::function<void(int)> change;  // a choice's or slider's step, -1 or 1
    std::function<void(float)> slide; // a slider's place, 0 .. 1
    std::function<void()> press;      // Cross
    std::function<void()> other;      // Square
    std::function<void()> clear;      // Select on a binding
    std::vector<std::string> options;
    size_t current = 0;
    std::function<void(size_t)> choose;
    std::string press_hint, other_hint; // what they do, for the footer ("{Cross}: " and "{Square}: " come before)
    gt3r::Color swatch{0, 0, 0, 0};
    bool options_on_tap = false; // editors retain Cross to cycle and allow tapping anywhere to choose
    std::optional<std::string> keys; // binding rows split controller (value) and keyboard (keys)
    bool selectable() const { return kind != Kind::Info && kind != Kind::Heading && enabled; }
};

// The rows of one page. Built anew each frame (clear(), then what is there now); the selection and the scrolling stay.
class PageRows {
public:
    std::vector<PageRow> rows;
    bool keyboard_column = false;

    PageRow& heading(std::string label);
    PageRow& info(std::string label, std::string value);
    PageRow& action(std::string label, std::string value, std::string hint, std::function<void()> press);
    PageRow& choice(std::string label, const std::vector<std::string>& names, size_t now, std::function<void(size_t)> set);
    // The same over (value, name) pairs.
    PageRow& pick(std::string label, const std::vector<std::pair<std::string, std::string>>& options, const std::string& now, std::function<void(const std::string&)> set);
    PageRow& slider(std::string label, float now, float lo, float hi, float step, const std::function<std::string(float)>& text, std::function<void(float)> set);

    // The pad, the keyboard and the mouse on the rows. `above`: Up on the first row (a tab bar takes the focus).
    struct Done {
        bool changed = false, above = false, consumed = false;
    };
    Done update(App& app);
    Done update(const gt3r::MenuInput& menu, std::span<const gt3r::MenuAction> pointer, double dt);
    // A pinned row (e.g. Start) keeps its original place in pad navigation.
    void render(gt3r::Ui& ui, const gt3r::UiRect& area, bool focused = true, int pinned = -1, gt3r::UiRect button = {},
                std::string_view shortcut = {});
    bool choosing() const { return choices_.active(); }
    void close_choices() { choices_.close(); }
    void overlay(gt3r::Ui& ui) { choices_.draw(ui); }
    void reveal() { follow_ = true; }
    std::string hint() const; // the selected row's keys

    int selected = -1;
    ListScroll scroll;

private:
    void normalize();
    void move(int d);
    void choose(PageRow& r, bool more);
    gt3r::MenuChoices choices_;
    std::string choosing_label_;
    gt3r::MenuFields fields_;
    std::vector<float> tops_;
    gt3r::MenuScroll list_;
    int pinned_ = -1;
    int first_ = 0, last_ = -1;
    bool more_ = false, follow_ = true;
    float height_ = 0;
};

// A question over a page: two answers, the mouse, the pad and the keyboard.
class PageQuestion {
public:
    void ask(std::string title, std::vector<std::string> lines, std::string yes, std::string no,
             std::function<void()> on_yes, std::function<void()> on_no = {});
    bool open() const { return open_; }
    void update(App& app);
    void update(const gt3r::MenuInput& menu, std::span<const gt3r::MenuAction> pointer, double dt);
    void render(gt3r::Ui& ui);

private:
    bool open_ = false, on_yes_button_ = false;
    std::string title_, yes_, no_;
    std::vector<std::string> lines_;
    std::function<void()> yes_action_, no_action_;
    gt3r::UiRect yes_r_{}, no_r_{};
    gt3r::MenuScroll text_;
};

// The system's window that chooses a file or a folder. Its answer waits here until the page takes it (the window may outlive it). A
// scripted run answers by the environment: GT4R_DIALOG=<path>. A folder on Android: the system's folder picker (SDL has no folder
// window there), its answer the folder's tree URI, read and written through its provider (save/host_files.h).
class FileWindow {
public:
    void open_file(App& app, const SDL_DialogFileFilter* filters, int count); // (the filters must live on)
    void open_folder(App& app);
    void save_file(App& app, const SDL_DialogFileFilter* filters, int count, const std::string& name); // a file to write
    bool waiting() const { return slot_ != nullptr; }
    // True once, when the player has answered: `path` empty when they chose none (`error`: why it could not open).
    bool take(std::string& path, std::string& error);

private:
    struct Slot;
    bool scripted(App& app);
    std::shared_ptr<Slot> slot_;
    bool folder_pick_ = false; // (Android: the engine's folder picker answers, platform/music_folder.h)
};

} // namespace gt4r
