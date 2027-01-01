#include "gt4r/app/page.h"

#include "gt4r/app/app.h"

#include "platform/file_window.h"
#include "platform/ios_files.h"
#include "platform/music_folder.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <mutex>

namespace gt4r {

using gt3r::UiRect;
using Pointer = gt3r::PointerInput::Action;

void page_header(App& app, gt3r::Ui& ui, std::string_view title, std::string_view hint, std::string_view back) {
    if (ui.landscape()) {
        UiRect button;
        gt3r::menu_header(ui, title, hint, &button, back);
        app.set_back_button(button);
        return;
    }
    const UiRect& S = ui.safe();
    ui.fill(0, 0, ui.width(), 20, gt3r::colors::kPanel);
    const UiRect b{S.x + 4, 2, std::max(app.touch_ui() ? 72.0f : 64.0f, ui.tab_width(back)), 16};
    float mx = 0, my = 0;
    ui.button(b, back, app.mouse_at(mx, my) && b.contains(mx, my), false);
    app.set_back_button(b);
    const float tx = b.right() + 10;
    ui.text(tx, 6, title, gt3r::colors::kAccent);
    const float room = S.right() - 8 - (tx + gt3r::Ui::text_width(title) + 16);
    if (room > 16) ui.text_right(S.right() - 8, 6, gt3r::Ui::elide(hint, room), gt3r::colors::kDim);
}

int ListScroll::keep(int selected, int count, int shown) {
    if (selected < first) first = selected;
    if (selected >= first + shown) first = selected - shown + 1;
    first = std::clamp(first, 0, std::max(0, count - shown));
    return first;
}

void RowPointer::rows(int list, int first, int count, float x, float y, float w, float h) {
    if (count > 0) areas_.push_back({{x, y, w, h * float(count)}, list, first, count});
}

void RowPointer::place(int list, int row, const UiRect& r) { areas_.push_back({r, list, row, 1}); }

std::vector<RowPointer::Hit> RowPointer::read(App& app) const {
    std::vector<Hit> out;
    for (const Pointer& a : app.pointer()) {
        if (a.kind != Pointer::Kind::Hover && a.kind != Pointer::Kind::Click) continue;
        for (auto it = areas_.rbegin(); it != areas_.rend(); ++it) {
            if (!it->r.contains(a.x, a.y)) continue;
            const int row = std::clamp(int((a.y - it->r.y) / (it->r.h / float(it->count))), 0, it->count - 1);
            out.push_back({it->list, it->first + row, a.kind == Pointer::Kind::Click});
            break;
        }
    }
    return out;
}

float RowPointer::wheel(App& app, int list) const {
    float turns = 0;
    DragScroll* drag = nullptr;
    for (auto& [l, d] : drags_)
        if (l == list) drag = &d;
    if (!drag) drag = &drags_.emplace_back(list, DragScroll{}).second;
    for (const Pointer& a : app.pointer()) {
        if (a.kind == Pointer::Kind::Drag || a.kind == Pointer::Kind::DragEnd) {
            const Area* from = nullptr; // (the rows the drag started on)
            for (const Area& area : areas_)
                if (!from && area.list == list && area.count > 1 && area.r.contains(a.sx, a.sy)) from = &area;
            turns += float(drag->feed(a, from != nullptr, from ? from->r.h / float(from->count) : 0));
            continue;
        }
        if (a.kind == Pointer::Kind::Wheel)
            for (const Area& area : areas_)
                if (area.list == list && area.r.contains(a.x, a.y)) {
                    turns += a.wheel;
                    break;
                }
    }
    return turns;
}

bool RowPointer::pick(App& app, int list, int& selected, int count) const {
    bool open = false;
    if (const float turns = wheel(app, list); turns != 0) selected -= turns > 0 ? std::max(1, int(std::lround(turns))) : std::min(-1, int(std::lround(turns)));
    for (const Hit& h : read(app))
        if (h.click && h.list == list) open = h.row == selected, selected = h.row;
    selected = std::clamp(selected, 0, std::max(0, count - 1));
    return open;
}

int RowPointer::over(App& app, int list) const {
    float x = 0, y = 0;
    if (!app.mouse_at(x, y)) return -1;
    for (const Area& a : areas_)
        if (a.list == list && a.r.contains(x, y)) return a.first + std::clamp(int((y - a.r.y) / (a.r.h / float(a.count))), 0, a.count - 1);
    return -1;
}

// --- rows ---

PageRow& PageRows::heading(std::string label) {
    PageRow r;
    r.kind = PageRow::Kind::Heading, r.label = std::move(label);
    return rows.emplace_back(std::move(r));
}

PageRow& PageRows::info(std::string label, std::string value) {
    PageRow r;
    r.label = std::move(label), r.value = std::move(value);
    return rows.emplace_back(std::move(r));
}

PageRow& PageRows::action(std::string label, std::string value, std::string hint, std::function<void()> press) {
    PageRow r;
    r.kind = PageRow::Kind::Action, r.label = std::move(label), r.value = std::move(value);
    r.press = std::move(press), r.press_hint = std::move(hint);
    return rows.emplace_back(std::move(r));
}

PageRow& PageRows::choice(std::string label, const std::vector<std::string>& names, size_t now, std::function<void(size_t)> set) {
    PageRow r;
    r.kind = PageRow::Kind::Choice, r.label = std::move(label);
    const size_t n = names.size();
    now = n ? std::min(now, n - 1) : 0;
    r.value = n ? names[now] : std::string();
    r.options = names;
    r.current = now;
    r.choose = set;
    r.change = [n, now, set = std::move(set)](int d) {
        if (n > 1) set(size_t((long(now) + d + long(n)) % long(n)));
    };
    return rows.emplace_back(std::move(r));
}

PageRow& PageRows::pick(std::string label, const std::vector<std::pair<std::string, std::string>>& options, const std::string& now, std::function<void(const std::string&)> set) {
    std::vector<std::string> names, values;
    size_t at = 0;
    for (const auto& [value, name] : options) {
        if (value == now) at = names.size();
        names.push_back(name), values.push_back(value);
    }
    return choice(std::move(label), names, at, [values, set = std::move(set)](size_t i) { set(values[i]); });
}

PageRow& PageRows::slider(std::string label, float now, float lo, float hi, float step, const std::function<std::string(float)>& text, std::function<void(float)> set) {
    PageRow r;
    r.kind = PageRow::Kind::Slider, r.label = std::move(label), r.value = text(now);
    r.fraction = hi > lo ? std::clamp((now - lo) / (hi - lo), 0.0f, 1.0f) : 0.0f;
    const auto stepped = [lo, hi, step](float v) { return std::clamp(lo + std::round((v - lo) / step) * step, lo, hi); };
    r.change = [now, step, stepped, set](int d) { set(stepped(now + float(d) * step)); };
    r.slide = [now, lo, hi, stepped, set](float f) {
        if (const float v = stepped(lo + (hi - lo) * std::clamp(f, 0.0f, 1.0f)); v != now) set(v);
    };
    return rows.emplace_back(std::move(r));
}

void PageRows::move(int d) {
    for (int i = selected + d; i >= 0 && i < int(rows.size()); i += d)
        if (rows[size_t(i)].selectable()) {
            selected = i;
            break;
        }
}

namespace {
bool is_switch(const PageRow& r) {
    return r.options.size() == 2 && r.change &&
           ((r.options[0] == "Off" && r.options[1] == "On") ||
            (r.options[0] == "Disabled" && r.options[1] == "Enabled"));
}
} // namespace

void PageRows::choose(PageRow& r, bool more) {
    choosing_label_ = r.label;
    more_ = more;
    if (more) {
        std::vector<std::string> options{r.other_hint.empty() ? "More" : r.other_hint};
        if (r.keys && r.clear) {
            options.emplace_back("Clear controller");
            options.emplace_back("Clear keyboard");
        } else if (r.clear) options.emplace_back("Clear binding");
        choices_.open(r.label, std::move(options));
    } else {
        choices_.open(r.label, r.options, int(r.current));
    }
    list_.stop();
}

void PageRows::normalize() {
    const int count = int(rows.size());
    selected = std::min(selected, count - 1);
    if (selected < 0 || !rows[size_t(selected)].selectable()) {
        const int was = std::max(0, selected);
        selected = -1;
        for (int i = was; i < count && selected < 0; ++i)
            if (rows[size_t(i)].selectable()) selected = i;
        for (int i = std::min(was, count) - 1; i >= 0 && selected < 0; --i)
            if (rows[size_t(i)].selectable()) selected = i;
    }
}

PageRows::Done PageRows::update(App& app) {
    return update(app.menu(), app.pointer(), app.menu_dt());
}

PageRows::Done PageRows::update(const MenuInput& m, std::span<const Pointer> pointer, double dt) {
    Done done;
    const int count = int(rows.size());
    if (choosing()) {
        done.consumed = true;
        const int result = choices_.update(m, pointer, dt);
        if (result < 0 || selected < 0 || selected >= count) return done;
        PageRow& r = rows[size_t(selected)];
        if (!r.selectable() || r.label != choosing_label_) return done;
        if (more_ && result == 0 && r.other) r.other();
        else if (more_ && r.clear && (result == 1 || (r.keys && result == 2))) {
            if (r.keys) keyboard_column = result == 2;
            r.clear();
        }
        else if (!more_ && r.choose && r.change && size_t(result) < r.options.size() && size_t(result) != r.current)
            r.choose(size_t(result));
        else return done;
        done.changed = true;
        return done;
    }
    list_.tick(dt);
    normalize();
    const auto press = [&](PageRow& r, bool value = false) {
        if (r.press && !(value && r.change && r.choose)) r.press();
        else if (r.choose && r.change && !is_switch(r)) {
            choose(r, false);
            done.consumed = true;
            return;
        } else if (r.change) r.change(1);
        else return;
        done.changed = true;
    };
    if (const int v = m.vertical()) {
        const int before = selected;
        move(v);
        done.above = selected == before && v < 0;
        follow_ = true;
    } else if (selected >= 0) {
        PageRow& r = rows[size_t(selected)];
        if (r.keys && m.horizontal()) keyboard_column = m.horizontal() > 0, done.consumed = true;
        else if (r.change && m.horizontal()) r.change(m.horizontal()), done.changed = true;
        else if (m.pressed(gt3r::PadButton::Cross)) press(r);
        else if (m.pressed(gt3r::PadButton::Square) && r.other) r.other(), done.changed = true;
    }
    if (done.changed || done.above || done.consumed) {
        follow_ = true;
        return done;
    }
    for (const auto& a : pointer) {
        using K = gt3r::MenuFields::Kind;
        const auto hit = fields_.input(a, list_, pinned_);
        if (hit.row < 0 || hit.row >= count) continue;
        PageRow& r = rows[size_t(hit.row)];
        if (!r.selectable()) continue;
        selected = last_ = hit.row;
        if (r.keys && (hit.kind == K::Hover || hit.kind == K::Activate)) {
            if (const auto* place = fields_.at(a.x, a.y, list_, pinned_)) keyboard_column = a.x >= place->value.x;
        }
        if (hit.kind == K::Hover) continue;
        if (hit.kind == K::Options && r.other) choose(r, true), done.consumed = true;
        else if (hit.kind == K::Less && r.change) r.change(-1), done.changed = true;
        else if (hit.kind == K::More && r.change) r.change(1), done.changed = true;
        else if (hit.kind == K::Slide && r.slide) {
            r.slide(hit.fraction);
            done.changed = true;
            continue;
        } else if (hit.kind == K::Activate) press(r, r.options_on_tap || hit.value);
        return done;
    }
    return done;
}

void PageRows::render(Ui& ui, const UiRect& area, bool focused, int pinned, UiRect button, std::string_view shortcut) {
    normalize();
    const bool pad = ui.menu_device() == gt3r::MenuDevice::Controller;
    using Field = gt3r::MenuField;
    using Style = Field::Style;
    const float pitch = ui.row_height();
    const int count = int(rows.size());
    fields_.places.clear();
    pinned_ = pinned >= 0 && pinned < count && button.w > 0 ? pinned : -1;
    if (pinned_ >= 0) {
        const auto& row = rows[size_t(pinned_)];
        if (row.selectable()) {
            const auto label = pad && !shortcut.empty() ? std::string(shortcut) + "  " + row.label : row.label;
            gt3r::menu_button(ui, button, label, fields_.pressed() == pinned_, true);
            if (selected == pinned_ && focused) ui.frame(button.x, button.y + 2, button.w, button.h - 4, ui.palette().edge);
            fields_.places.push_back({button, {}, {}, {}, {}, {}, pinned_});
        } else ui.label(button, row.label, 16, ui.palette().muted, .5f);
    }
    tops_.resize(rows.size() + 1);
    tops_[0] = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
        const bool compact = rows[i].kind == PageRow::Kind::Heading || rows[i].kind == PageRow::Kind::Info;
        tops_[i + 1] = tops_[i] + (int(i) == pinned_ ? 0.0f : compact ? std::min(27.0f, pitch) : pitch);
    }
    list_.layout(area, tops_.back(), pitch);
    // A page can also restore its position explicitly when leaving a subpage.
    if (scroll.first != first_) list_.jump(tops_[size_t(std::clamp(scroll.first, 0, count))]);
    if (follow_ || last_ != selected || height_ != area.h) {
        if (selected >= 0 && selected < count && selected != pinned_) {
            int first = selected;
            while (first > 0 && !rows[size_t(first - 1)].selectable() &&
                   tops_[size_t(selected + 1)] - tops_[size_t(first - 1)] <= area.h) --first;
            list_.show(tops_[size_t(first)], tops_[size_t(selected + 1)] - tops_[size_t(first)]);
        } else if (selected < 0 && last_ >= 0) list_.jump(0);
        last_ = selected;
        height_ = area.h;
        follow_ = false;
    }
    const float offset = list_.offset();
    first_ = scroll.first = std::max(0, int(std::upper_bound(tops_.begin(), tops_.end(), offset) - tops_.begin()) - 1);
    gt3r::MenuClip clip(ui, area);
    ui.fill(area.x, area.y, area.w, area.h, ui.palette().paper);
    for (int i = first_; i < count && tops_[size_t(i)] < offset + area.h; ++i) {
        const PageRow& r = rows[size_t(i)];
        if (i == pinned_) continue;
        const float top = tops_[size_t(i)];
        const UiRect box{area.x, area.y + top - offset, area.w, tops_[size_t(i + 1)] - top};
        if (r.keys) {
            const bool heading = r.kind == PageRow::Kind::Heading;
            const bool active = focused && i == selected;
            const auto& p = ui.palette();
            const float end = box.right() - (ui.touch() ? 50 : 38);
            const float x = box.x + (end - box.x) * .41f, k = box.x + (end - box.x) * .71f;
            const Field background{Style::Fact, {}, {}};
            if (heading) ui.fill(box.x, box.y, box.w, box.h, p.light);
            else if (active) ui.selection(box, i == fields_.pressed());
            else background.draw(ui, box, false, false, i);
            const auto ink = heading ? p.key : active ? p.ink : p.text;
            ui.label({box.x + 10, box.y, x - box.x - 14, box.h}, r.label, 15, ink);
            ui.label({x, box.y, k - x - 5, box.h}, heading ? "Controller" : r.value, 15, ink);
            ui.label({k + 5, box.y, end - k - 8, box.h}, heading ? "Keyboard" : *r.keys, 15, ink);
            if (heading) continue;
            ui.fill(k, box.y + 5, 1, box.h - 10, p.line);
            if (active) ui.fill(keyboard_column ? k + 5 : x, box.bottom() - 3, (keyboard_column ? end - k : k - x) - 10, 2, p.edge);
            Field::Place place{box, {}, {}, {}, {end, box.y, box.right() - end, box.h}, {k, box.y, end - k, box.h}, i};
            ui.label(place.more, "...", 20, ink, .5f);
            fields_.places.push_back(place);
            continue;
        }
        const Style style = r.kind == PageRow::Kind::Heading ? Style::Heading :
                            r.kind == PageRow::Kind::Info ? Style::Fact :
                            r.slide ? Style::Slider : is_switch(r) ? Style::Switch :
                            r.change && !(pad && r.press) ? Style::Choice : Style::Action;
        const bool steps = !pad && r.change && (!r.choose || (r.press && !is_switch(r)));
        const Field field{style, r.label, r.value, r.tag, r.enabled, r.bad, bool(r.other), steps,
                          style == Style::Switch ? float(r.current) : r.fraction};
        UiRect line = box;
        if (r.swatch.a) {
            ui.fill(box.x + 7, box.y + box.h / 2 - 8, 22, 16, r.swatch);
            ui.frame(box.x + 7, box.y + box.h / 2 - 8, 22, 16, ui.palette().faint);
            line.x += 32, line.w -= 32;
        }
        auto place = field.draw(ui, line, focused && i == selected, i == fields_.pressed(), i);
        place.r = box;
        fields_.places.push_back(place);
    }
    list_.draw(ui, true);
}

std::string PageRows::hint() const {
    if (selected < 0 || selected >= int(rows.size())) return {};
    const PageRow& r = rows[size_t(selected)];
    std::string out;
    if (r.keys) out = "{Left/Right} Device";
    if (r.change) out = r.slide ? "{Left/Right} Adjust" : "{Left/Right} Change";
    if (r.press && !r.press_hint.empty()) out += (out.empty() ? "" : "  ") + ("{Cross} " + r.press_hint);
    if (r.other && !r.other_hint.empty()) out += (out.empty() ? "" : "  ") + ("{Square} " + r.other_hint);
    return out;
}

// --- a question ---

void PageQuestion::ask(std::string title, std::vector<std::string> lines, std::string yes, std::string no,
                       std::function<void()> on_yes, std::function<void()> on_no) {
    open_ = true, on_yes_button_ = false;
    title_ = std::move(title), lines_ = std::move(lines), yes_ = std::move(yes), no_ = std::move(no);
    yes_action_ = std::move(on_yes), no_action_ = std::move(on_no);
    yes_r_ = no_r_ = {};
    text_ = {};
}

void PageQuestion::update(App& app) {
    update(app.menu(), app.pointer(), app.menu_dt());
}

void PageQuestion::update(const MenuInput& m, std::span<const Pointer> pointer, double dt) {
    if (!open_) return;
    int answer = 0; // 1 yes, -1 no, -2 cancel
    text_.tick(dt);
    if (m.vertical() && text_.limit() > 0) text_.jump(text_.offset() + float(m.vertical()) * 38);
    else if (m.horizontal() || m.vertical()) on_yes_button_ = !on_yes_button_;
    if (m.pressed(gt3r::PadButton::Cross)) answer = on_yes_button_ ? 1 : -1;
    if (m.pressed(gt3r::PadButton::Triangle) || m.pressed(gt3r::PadButton::Circle)) answer = -2;
    for (const Pointer& a : pointer) {
        if (text_.input(a)) continue;
        if (a.kind == Pointer::Kind::Back) answer = -2;
        if (a.kind == Pointer::Kind::Hover) on_yes_button_ = yes_r_.contains(a.x, a.y) || (on_yes_button_ && !no_r_.contains(a.x, a.y));
        if (a.kind == Pointer::Kind::Click) answer = yes_r_.contains(a.x, a.y) ? 1 : no_r_.contains(a.x, a.y) ? -1 : answer;
    }
    if (!answer) return;
    open_ = false;
    auto yes = std::exchange(yes_action_, {}), no = std::exchange(no_action_, {});
    if (answer == 1 && yes) yes();
    if (answer == -1 && no) no();
}

void PageQuestion::render(Ui& ui) {
    if (ui.landscape()) return gt3r::menu_dialog(ui, title_, lines_, no_, yes_, on_yes_button_, no_r_, yes_r_, &text_);
    const float w = 380, h = 70 + 12 * float(lines_.size()), x = (ui.width() - w) / 2, y = (ui.height() - h) / 2;
    ui.fill(0, 0, ui.width(), ui.height(), Color{0, 0, 0, 170});
    ui.fill_round(x, y, w, h, 6, colors::kPanel);
    ui.frame_round(x, y, w, h, 6, 1, colors::kOutline);
    ui.text(x + 16, y + 14, Ui::clip(title_, w - 32), colors::kAccent);
    for (size_t i = 0; i < lines_.size(); ++i) ui.text(x + 16, y + 32 + 12 * float(i), Ui::clip(lines_[i], w - 32), colors::kText);
    yes_r_ = {x + w - 16 - 110, y + h - 28, 110, 18}, no_r_ = {x + w - 16 - 110 - 8 - 110, y + h - 28, 110, 18};
    ui.button(no_r_, no_, !on_yes_button_, false);
    ui.button(yes_r_, yes_, on_yes_button_, false);
}

// --- the system's windows ---

struct FileWindow::Slot {
    std::mutex lock;
    bool answered = false;
    std::string path, error;
};

namespace {

// SDL's window or the game's own browser (the engine's platform/file_window.h). (The window may answer from another thread and
// after the page is gone: the answer holds its own reference.)
template <class Slot>
void show(App& app, const std::shared_ptr<Slot>& slot, gt3r::platform::FileWindowRequest::Kind kind, const SDL_DialogFileFilter* filters,
          int count, const std::string& name = {}) {
    gt3r::platform::FileWindowRequest request;
    request.kind = kind, request.name = name;
    request.extensions = gt3r::platform::filter_extensions(filters, count);
    gt3r::platform::show_file_window(app.window(), request, filters, count, [slot](std::string path, std::string error) {
        const std::lock_guard<std::mutex> lock(slot->lock);
        slot->path = std::move(path), slot->error = std::move(error), slot->answered = true;
    });
}

} // namespace

// A scripted run (and GT4R_DIALOG) answers by itself: no window opens over whoever is at the machine.
bool FileWindow::scripted(App& app) {
    slot_ = std::make_shared<Slot>();
    const char* path = std::getenv("GT4R_DIALOG");
    if (gt3r::platform::game_file_browser_first() || (!path && !app.scripted())) return false; // (GT4R_DIALOG=browser: the game's)
    slot_->path = path ? path : "", slot_->answered = true;
    return true;
}

#if defined(SDL_PLATFORM_IOS)
// iOS: the Files app's pickers (SDL has none there), the file or folder read where it is; a file to write goes into the data
// folder's exports (the Files app shows it there).
namespace {
template <class Slot> std::function<void(std::string)> answer_slot(const std::shared_ptr<Slot>& slot) {
    return [slot](std::string path) {
        const std::lock_guard<std::mutex> lock(slot->lock);
        slot->path = std::move(path), slot->answered = true;
    };
}
} // namespace
#endif

void FileWindow::open_file(App& app, const SDL_DialogFileFilter* filters, int count) {
    if (slot_ || scripted(app)) return;
#if defined(SDL_PLATFORM_IOS)
    if (gt3r::platform::show_document_picker(app.window(), filters, count, answer_slot(slot_))) return;
#endif
    show(app, slot_, gt3r::platform::FileWindowRequest::Kind::OpenFile, filters, count);
}

void FileWindow::open_folder(App& app) {
    if (slot_ || scripted(app)) return;
#if defined(SDL_PLATFORM_IOS)
    if (gt3r::platform::show_folder_picker(app.window(), answer_slot(slot_))) return;
#elif defined(SDL_PLATFORM_ANDROID)
    // (Any folder the picker offers, kept: FolderUse::Saves.)
    if (!gt3r::platform::start_folder_pick(app.window(), "", gt3r::platform::FolderUse::Saves))
        slot_->error = "A folder picker could not be shown", slot_->answered = true;
    else folder_pick_ = true;
    return;
#endif
    show(app, slot_, gt3r::platform::FileWindowRequest::Kind::OpenFolder, nullptr, 0);
}

void FileWindow::save_file(App& app, const SDL_DialogFileFilter* filters, int count, const std::string& name) {
    if (slot_ || scripted(app)) return;
#if defined(SDL_PLATFORM_IOS)
    const std::string dir = app.data_dir() + "exports/";
    SDL_CreateDirectory(dir.c_str());
    slot_->path = dir + name, slot_->answered = true;
    return;
#endif
    show(app, slot_, gt3r::platform::FileWindowRequest::Kind::SaveFile, filters, count, name);
}

bool FileWindow::take(std::string& path, std::string& error) {
    if (!slot_) return false;
    if (folder_pick_) {
        const std::optional<gt3r::platform::FolderAnswer> answer = gt3r::platform::take_folder_pick();
        if (!answer) return false;
        folder_pick_ = false;
        using Kind = gt3r::platform::FolderAnswer::Kind;
        const std::lock_guard<std::mutex> lock(slot_->lock);
        if (answer->kind == Kind::Picked) slot_->path = answer->path;
        else if (answer->kind == Kind::NotKept) slot_->error = "That folder's app doesn't let the game keep using it: choose another";
        else if (answer->kind != Kind::Cancelled) slot_->error = "A folder picker could not be shown";
        slot_->answered = true;
    }
    {
        const std::lock_guard<std::mutex> lock(slot_->lock);
        if (!slot_->answered) return false;
        path = slot_->path, error = slot_->error;
    }
    slot_.reset();
    return true;
}

} // namespace gt4r
