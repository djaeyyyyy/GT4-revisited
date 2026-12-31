#include "gt4r/menu/grid_rows.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace gt4r::menu {

namespace {

constexpr float kBelow = 480;                // under the screen
constexpr double kSlide = 0.25, kLate = 0.03; // a row's way in, each after the one above it (seconds)

std::shared_ptr<LiveWidget> row_of(const LiveWidget& page, int k) { return page.child("Grid" + std::to_string(k)); }

void place(LiveWidget& row, const char* what, float now, float v) {
    if (now != v) row.set_property(what, script::Value::number(v));
}

// Arcade normally starts the player last. In just the two Quick Tune functions, read playerGridNumber
// in place of numberOfEntries - 1. Retail reads an attribute in two steps, the online test in one.
// Keep the instruction positions so jumps still land in the same places.
void use_player_grid_number(const std::shared_ptr<script::Function>& fn) {
    using script::Op;
    if (!fn || !fn->code) return;
    const auto& ops = fn->code->instructions;
    for (size_t i = 0; i < ops.size(); ++i) {
        if (ops[i].text != "numberOfEntries") continue;
        size_t next = i + 1;
        if (ops[i].op == Op::AttributePush && next < ops.size() && ops[next].op == Op::Eval) ++next;
        else if (ops[i].op != Op::AttributeEval) continue;
        if (next + 1 >= ops.size() || ops[next].op != Op::IntConst || ops[next].value != 1 ||
            ops[next + 1].op != Op::BinaryOperator || ops[next + 1].text != "-") continue;
        auto code = std::make_shared<script::Code>(*fn->code);
        code->instructions[i].text = "playerGridNumber";
        code->instructions[next].op = code->instructions[next + 1].op = Op::Nop;
        fn->code = std::move(code);
        return;
    }
}

} // namespace

void set_quick_tune_row(script::Vm& vm, const QuickWork& work) {
    const int player = work.get("playerGridNumber");
    const int count = std::min(work.get("numberOfEntries"), work.page_rows);
    if (count <= 1 || player < 0 || player >= count - 1) return;
    use_player_grid_number(vm.lookup("QuickArcadeProject::ArcadeRoot::updateMyCarInfo").as<script::Function>());
    use_player_grid_number(vm.lookup("QuickArcadeProject::QuickTunePopup::store").as<script::Function>());
}

void add_grid_rows(LiveWidget& project, QuickWork& work) {
    const int cars = int(work.rows.size());
    work.page_rows = kGridRows;
    if (cars <= kGridRows) return;
    for (const std::shared_ptr<LiveWidget>& page : project.children) {
        const std::shared_ptr<LiveWidget> last = row_of(*page, kGridRows);
        if (!last || !last->data.rect("geometry") || !page->child("ColumnBack")) continue;
        // (before the widget after the rows: the layout's order of drawing)
        const auto at = std::find(page->children.begin(), page->children.end(), last);
        const std::shared_ptr<LiveWidget> after = at + 1 != page->children.end() ? *(at + 1) : nullptr;
        for (int k = kGridRows + 1; k <= cars; ++k) {
            const std::shared_ptr<LiveWidget> row = last->copy();
            row->name = "Grid" + std::to_string(k);
            row->set_property("name", script::Value::string(row->name));
            row->set_property("y", script::Value::number(kBelow));
            if (const std::shared_ptr<LiveWidget> number = row->child("GridNumber")) {
                number->set_property("text", script::Value::string(std::to_string(k)));
                if (k > 9) // (two digits in the column's width)
                    for (const char* scale : {"scale_x", "scale_y"}) number->set_property(scale, script::Value::number(number->data.number(scale, 1) * 0.75f));
            }
            page->append(row, after.get());
        }
        work.page_rows = cars;
    }
}

void turn_grid_rows(Runtime& rt, double seconds) {
    for (const std::shared_ptr<LiveWidget>& page : rt.open_pages()) {
        if (!row_of(*page, kGridRows + 1)) continue;
        int cars = kGridRows + 1;
        while (row_of(*page, cars + 1)) ++cars;
        const int turns = (cars + kGridRows - 1) / kGridRows;
        const double wait = turns > 2 ? kGridTurnShort : kGridTurn, since = std::fmod(seconds, wait);
        const int turn = int(seconds / wait) % turns;
        // The rows stand under the columns' titles (ColumnBack), one under the other.
        const std::shared_ptr<LiveWidget> titles = page->child("ColumnBack");
        const std::optional<Rect> top = titles ? titles->data.rect("geometry") : std::nullopt;
        for (int k = 1; k <= cars; ++k) {
            const std::shared_ptr<LiveWidget> row = row_of(*page, k);
            const std::optional<Rect> r = row->data.rect("geometry");
            if (!r || !top) continue;
            if (seconds < wait && k <= kGridRows) continue; // (the page's opening slides its first six in itself)
            const int line = (k - 1) % kGridRows;
            const bool shown = (k - 1) / kGridRows == turn;
            const double left = std::clamp(1 - (since - kLate * line) / kSlide, 0.0, 1.0);
            place(*row, "y", r->y, shown ? top->y + top->h + r->h * float(line) : kBelow);
            place(*row, "x", r->x, top->x + (shown ? 640.0f * float(left * left) : 0.0f));
        }
    }
}

} // namespace gt4r::menu
