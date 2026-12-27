#pragma once
// The Options' top page (the project option's OptionRoot) as GT4 Revisited has it, wherever it runs: the menus
// (app/screen_menu_viewer.cpp) and a race's own menus before and after it (app/screen_race.cpp).
//   - Screen asks with the game's own question (Cancel and OK) over the page in place of opening the Screen page: OK opens
//     Settings > Display, which decides the picture's shape and size. Spec II's Monitor keeps the camera controls.
//   - The ten controller tiles are one, Settings (the Vibration tile), which asks the same way: OK opens Controller Settings.
//     The other nine (each port's DUALSHOCK 2 and wheels, Steering) are hidden, and the tiles under them move up.
//   - Both have help lines of their own under the page.
// The tiles (Item, Item0, ...) are told apart by their pictures, the same on every disc's language.

#include "gt4r/menu/runtime.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gt4r {

class OptionsTiles {
public:
    enum class Tile { None, Screen, Controller };

    // Each picture, before the keys reach the page and before it is drawn: the tiles as ours.
    void tidy(menu::Runtime& rt) {
        menu::LiveWidget* page = options_page(rt);
        if (page && page->name == "MonitorRoot") return tidy_monitor(rt, *page);
        const std::shared_ptr<menu::LiveWidget> scroll = page ? page->child("ScrollWindow") : nullptr;
        const std::shared_ptr<menu::LiveWidget> clip = scroll ? scroll->child("clip") : nullptr;
        const std::shared_ptr<menu::LiveWidget> space = clip ? clip->child("space") : nullptr;
        if (!space) return;
        const auto set = [](menu::LiveWidget& w, const char* what, float v) {
            const std::optional<menu::Rect> r = w.data.rect("geometry");
            const float now = !r ? -1e9f : what[0] == 'x' ? r->x : what[0] == 'y' ? r->y : r->h;
            if (now != v) w.set_property(what, script::Value::number(v));
        };
        // (the page as it laid itself out: its grid, and how far the space reaches past its last tile)
        if (tidied_page_ != page) tidied_page_ = page, grid_ = grid_of(*space);
        if (!grid_) return;
        const Grid& g = *grid_;
        // The page lays its sections out once (a header, then rows of tiles under it), each widget in its own place: they are
        // placed again the same way, the hidden ones left out.
        float y = g.top, row = -1; // the next header's place; the row being filled (-1: none yet in this section)
        int column = 0;
        for (const std::shared_ptr<menu::LiveWidget>& w : space->children) {
            const std::string picture = picture_of(*w);
            if (folded(picture) && w->visible()) w->set_property("visible", script::Value::integer(0));
            if (tile_of(picture) == Tile::Controller)
                if (const std::shared_ptr<menu::LiveWidget> label = w->child("label"); label && label->data.text("text") != "Settings")
                    label->set_property("text", script::Value::string("Settings"));
            if (!w->visible()) continue;
            const std::optional<menu::Rect> r = w->data.rect("geometry");
            if (!r) continue;
            if (picture.empty()) { // a section's header (Group, Group0, ...)
                set(*w, "y", y);
                y += r->h, row = -1;
            } else {
                if (row < 0) row = y, column = 0;
                else if (column == g.columns) row += g.row_step, column = 0;
                set(*w, "x", g.left + float(column++) * g.column_step), set(*w, "y", row);
                y = row + g.row_step;
            }
        }
        // The space as far past its last tile as before.
        if (g.space_h > 0) set(*space, "h", g.space_h - (g.end - y));
        // Our tiles' help lines under the page (the page's script puts the game's there as a tile takes the focus).
        const Tile focused = focused_tile(rt);
        const std::shared_ptr<menu::LiveWidget> tips = focused != Tile::None ? page->child("ToolTip") : nullptr;
        if (const std::shared_ptr<menu::LiveWidget> tip = tips ? tips->child("tip") : nullptr) {
            const std::string help = focused == Tile::Screen ? "Screen Settings: Configure the display's aspect ratio and various options"
                                                             : "Controller Settings: Set up controllers, wheels and vibration";
            if (tip->data.text("value") != help) tip->set_property("value", script::Value::string(help));
        }
    }

    // After the keys and the pointer reach the page, before its update: Accept (a press, a click or a tap) on one of ours is
    // taken back and the question asked (the project's openConfirmDialog, type 1: Cancel and OK, OK's answer 1).
    void take_accept(menu::Runtime& rt) {
        const Tile tile = focused_tile(rt);
        if (tile == Tile::None || !rt.take_key(menu::Key::Accept)) return;
        script::Vm& vm = rt.vm();
        const script::Value open = vm.attribute(rt.project_value(), "openConfirmDialog");
        if (open.kind != script::Kind::Function) return;
        const std::string text = tile == Tile::Screen ? "The picture's shape and size are set in Display Settings.\nOpen Display Settings?"
                                                      : "Controllers, wheels and vibration are set in Controller Settings.\nOpen Controller Settings?";
        const std::weak_ptr<Tile> answer = wanted_;
        menu::Runtime* runtime = &rt;
        const script::Value ask = script::Vm::native("OptionsTiles.ask", [runtime, open, answer, tile, text](script::Vm& vm, const script::Value&, script::Args) {
            const std::vector<script::Value> args{runtime->context(), script::Value::integer(1), script::Value::string(text)};
            vm.then_call(open, args, [answer, tile](script::Vm&, const script::Value& ok) {
                if (const std::shared_ptr<Tile> wanted = answer.lock(); wanted && ok.truthy()) *wanted = tile;
                return script::Value{};
            });
            return script::Value{};
        });
        rt.queue_function(ask, {}, "the question over the Options");
    }

    // The question answered OK: what to open (once).
    Tile take_wanted() { return std::exchange(*wanted_, Tile::None); }

private:
    // The tiles' grid as the page laid it out: the first header's place, the first tile's left, the tiles across a row and
    // their steps across and down (a section's next header a row's step under its last row), the space's height and where
    // its last row ends.
    struct Grid {
        float top = 0, left = 0, column_step = 0, row_step = 0, space_h = 0, end = 0;
        int columns = 0;
    };
    static std::optional<Grid> grid_of(const menu::LiveWidget& space) {
        Grid g;
        if (const std::optional<menu::Rect> r = space.data.rect("geometry")) g.space_h = r->h;
        bool any = false, header_seen = false, section_tiles = false;
        float first_y = 0, row_y = 0, last_row = -1;
        int in_row = 0;
        for (const std::shared_ptr<menu::LiveWidget>& w : space.children) {
            const std::optional<menu::Rect> r = w->data.rect("geometry");
            if (!r || !w->visible()) continue;
            if (picture_of(*w).empty()) { // a header: the gap from the row above it is a row's step
                if (!header_seen) g.top = r->y, header_seen = true;
                if (section_tiles && g.row_step <= 0) g.row_step = r->y - last_row;
                section_tiles = false;
                continue;
            }
            if (!any) any = true, g.left = r->x, first_y = row_y = r->y;
            if (r->y == first_y) {
                ++in_row;
                if (in_row == 2) g.column_step = r->x - g.left;
            } else if (r->y != row_y && g.row_step <= 0) {
                g.row_step = r->y - row_y;
            }
            row_y = r->y, last_row = r->y, section_tiles = true;
        }
        g.columns = in_row;
        if (!any || g.columns < 2 || g.column_step <= 0 || g.row_step <= 0) return std::nullopt;
        g.end = last_row + g.row_step;
        return g;
    }

    static menu::LiveWidget* options_page(menu::Runtime& rt) {
        if (rt.finished() || !rt.project() || rt.project()->name() != "option") return nullptr;
        menu::LiveWidget* page = rt.current_page();
        return page && (page->name == "OptionRoot" || page->name == "MonitorRoot") ? page : nullptr;
    }
    // Keep the other rows in the page for its scripts. The VBox packs only the visible rows.
    static void tidy_monitor(menu::Runtime& rt, menu::LiveWidget& page) {
        const auto pane = page.child("Pane");
        const auto zoom = pane ? pane->child("Zoom") : nullptr;
        if (!zoom || !pane->child("Distance")) return;
        float removed = 0;
        for (const auto& row : pane->children) {
            if (!row->is("Composite") || row == zoom || row->name == "Title" || row->name == "Distance" || row->name == "Buttons") continue;
            if (rt.focused() && rt.focused()->parent_widget() == row.get()) rt.set_focus(page, zoom->child("slider"));
            if (!row->visible()) continue;
            removed += row->get("h").as_float();
            row->set_property("visible", script::Value::integer(0));
        }
        if (removed > 0) {
            pane->set("h", script::Value::number(pane->get("h").as_float() - removed));
            pane->set("y", script::Value::number(pane->get("y").as_float() + removed / 2));
        }
    }
    // A tile's picture ("image/option/Screen.png"); "" for a section's header.
    static std::string picture_of(const menu::LiveWidget& tile) {
        const std::shared_ptr<menu::LiveWidget> picture = tile.child("bg");
        return picture ? picture->data.text("image_path") : std::string();
    }
    static Tile tile_of(std::string_view picture) {
        if (picture == "image/option/Screen.png") return Tile::Screen;
        constexpr std::string_view kController = "/Controller.png"; // (image/option/JP/Controller.png)
        if (picture.size() >= kController.size() && picture.substr(picture.size() - kController.size()) == kController) return Tile::Controller;
        return Tile::None;
    }
    // The tiles Settings stands for: each port's DUALSHOCK 2 and wheels (Driving Force Pro, GT FORCE, Driving Force), Steering.
    static bool folded(std::string_view picture) {
        const std::string_view name = picture.substr(picture.rfind('/') + 1);
        for (const std::string_view start : {"DS2_port", "CTR_port", "CGR_port", "JGR_port"})
            if (name.substr(0, start.size()) == start) return true;
        return name == "Steering.png";
    }
    static Tile focused_tile(menu::Runtime& rt) {
        const menu::LiveWidget* f = options_page(rt) ? rt.focused() : nullptr;
        return f ? tile_of(picture_of(*f)) : Tile::None;
    }

    std::shared_ptr<Tile> wanted_ = std::make_shared<Tile>(Tile::None); // (shared with the question's answer, which may outlive this)
    const menu::LiveWidget* tidied_page_ = nullptr;
    std::optional<Grid> grid_; // (tidied_page_'s)
};

} // namespace gt4r
