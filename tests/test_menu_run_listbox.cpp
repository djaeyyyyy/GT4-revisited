// The list box as the program runs it (mListBox, docs/formats/menu.md "ListBox"): rows from a
// template, the scroll by `alignment`, the rows in range told to visible_callback, the focus to
// focus_callback(new, old), the update countdown, the keys after the script. Layouts made up here.

#include "test_framework.h"
#include "menu_script.h"

#include "gt4r/menu/runtime.h"
#include "gt4r/menu/runtime_internal.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>

using namespace gt4r;
using script::Value;

namespace {

const char* kLayout = R"(Project {
	name string {"TestProject"}
	children [1] {
		RootWindow {
			name string {"Top"}
			children [2] {
				ListBox { name string {"List"} can_focus digit {1} geometry rectangle {100 100 200 100} direction digit {1} }
				Composite { name string {"Row"} geometry rectangle {0 0 200 20} }
			}
		}
	}
})";

std::string indexes(const Value& v) {
    std::string out;
    if (const std::vector<Value>* items = v.items())
        for (const Value& i : *items) out += (out.empty() ? "" : ",") + std::to_string(int(i.as_float()));
    return out;
}

} // namespace

TEST(menu_list_box_rows_scroll_and_callbacks) {
    menu::Runtime rt(no_files());
    const std::shared_ptr<menu::LiveWidget> top = rt.start_layout(menu::parse_layout(std::string_view(kLayout)))->child("Top");
    script::Vm& vm = rt.vm();
    rt.open_page(top, true);
    const std::shared_ptr<menu::LiveWidget> list = top->child("List");
    const Value lv = menu::widget_value(list);
    std::vector<std::string> told;
    assign(vm, lv, "visible_callback", native([&](script::Vm&, script::Args a) {
               told.push_back("visible " + indexes(a.size() > 1 ? a[1] : Value{}));
               return Value{};
           }));
    assign(vm, lv, "focus_callback", native([&](script::Vm&, script::Args a) {
               told.push_back("focus " + std::to_string(int(a[1].as_float())) + " " + std::to_string(int(a[2].as_float())));
               return Value{};
           }));
    assign(vm, lv, "update_callback", native([&](script::Vm&, script::Args a) {
               told.push_back("update " + indexes(a.size() > 1 ? a[1] : Value{}));
               return Value{};
           }));
    call(vm, lv, "setItemTemplate", {rt.context(), menu::widget_value(top->child("Row"))});
    CHECK(list->item_h == 20 && list->item_w == 200);
    // A new list's focus is -1; rows made puts it on the first.
    CHECK(vm.attribute(lv, "focus_index").i == -1);
    call(vm, lv, "setItemCount", {Value::integer(20)});
    CHECK(vm.attribute(lv, "focus_index").i == 0 && call(vm, lv, "getItemCount").i == 20);
    rt.set_focus(*top, list);
    rt.update();
    rt.settle();
    // Rows of 20 in a box of 100, alignment 0.5: the focused row's middle wants the box's
    // middle but the list is held at its start; the range is 2 rows each side of the focused
    // one ((100 - 20) x 0.5 = 40), moved to start at row 0: rows 0..4, all told.
    CHECK(list->list_first == 0 && list->list_last == 4);
    CHECK(!told.empty() && told[0] == "visible 0,1,2,3,4");
    CHECK(told.size() >= 2 && told[1] == "focus 0 -1");
    CHECK(list->list_items[0].active && !list->list_items[1].active);
    // The cursor points at the focused row's widget (a copy of the template).
    CHECK(rt.cursor_widget() && rt.cursor_widget()->name == "Row" && rt.cursor_widget()->data.rect("geometry")->y == 0);
    // getItemWidget(i) is nil until made with the context; then it is the row drawn.
    CHECK(call(vm, lv, "getItemWidget", {Value::integer(2)}).kind == script::Kind::Nil);
    const Value made = call(vm, lv, "getItemWidget", {Value::integer(2), rt.context()});
    CHECK(made.as<menu::LiveWidget>() != nullptr);
    // Down 10 rows: the focused row is put in the middle (scroll 50 - (10 x 20 + 10) = -160).
    told.clear();
    for (int i = 0; i < 10; ++i) rt.key(menu::Key::Down);
    rt.settle();
    for (int i = 0; i < 120; ++i) rt.update();
    CHECK(vm.attribute(lv, "focus_index").i == 10 && std::fabs(list->scroll + 160) < 0.01f);
    CHECK(list->list_first == 8 && list->list_last == 12);
    std::vector<std::string> focus_told;
    for (const std::string& t : told)
        if (t.rfind("focus ", 0) == 0) focus_told.push_back(t);
    CHECK(focus_told == std::vector<std::string>{"focus 10 0"}); // keys taken in one picture are told once
    // An insensitive row is passed; the end holds without `repeat` and the key goes on.
    call(vm, lv, "setItemInsensitive", {Value::integer(11), Value::integer(1)});
    rt.key(menu::Key::Down);
    rt.settle();
    CHECK(vm.attribute(lv, "focus_index").i == 12);
    assign(vm, lv, "focus_index", Value::integer(19));
    rt.key(menu::Key::Down);
    rt.settle();
    CHECK(vm.attribute(lv, "focus_index").i == 19);
    // setItemUpdate(i, 2): update_callback hears it two pictures on, once.
    for (int i = 0; i < 60; ++i) rt.update();
    told.clear();
    const auto countdown = [&] { return call(vm, lv, "getItemUpdate", {Value::integer(18)}).i; };
    const auto updates = [&] { return std::count(told.begin(), told.end(), std::string("update 18")); };
    call(vm, lv, "setItemUpdate", {Value::integer(18), Value::integer(2)});
    CHECK(countdown() == 2);
    rt.update();
    CHECK(countdown() == 1 && updates() == 0);
    rt.update();
    rt.settle();
    CHECK(countdown() == 0 && updates() == 1);
    for (int i = 0; i < 10; ++i) rt.update();
    CHECK(updates() == 1);
}

// Event queue priority (0x28EB38) and widget-removal event purging (mWidget::vf65, 0x263428 -> 0x250BF8):
// a default-priority (0) script event pushed while update_callback (priority 20) is queued runs first,
// and removing the list widget or closing its page drops any pending list callbacks before they run.
TEST(menu_list_box_callback_priority_and_purge) {
    // 1. Default-priority (0) event preempts an already-queued update_callback (priority 20) and,
    //    when it removes the list via removeChild, the stale update_callback never runs.
    {
        menu::Runtime rt(no_files());
        const std::shared_ptr<menu::LiveWidget> top = rt.start_layout(menu::parse_layout(std::string_view(kLayout)))->child("Top");
        script::Vm& vm = rt.vm();
        rt.open_page(top, true);
        const std::shared_ptr<menu::LiveWidget> list = top->child("List");
        const Value lv = menu::widget_value(list);
        std::vector<std::string> order;
        assign(vm, lv, "update_callback", native([&](script::Vm&, script::Args) {
                   order.push_back("update");
                   return Value{};
               }));
        call(vm, lv, "setItemTemplate", {rt.context(), menu::widget_value(top->child("Row"))});
        call(vm, lv, "setItemCount", {Value::integer(3)});
        rt.settle();
        // Queue update_callback (priority 20) before a normal-priority (0) event, and test order.
        rt.queue_function(vm.attribute(lv, "update_callback"), {rt.context(), Value::array({Value::integer(0)})}, "update", 20, list);
        rt.queue_function(native([&](script::Vm&, script::Args) {
                              order.push_back("high-1");
                              return Value{};
                          }),
                          {}, "high-1");
        rt.queue_function(native([&](script::Vm&, script::Args) {
                              order.push_back("high-2");
                              return Value{};
                          }),
                          {}, "high-2");
        rt.settle();
        CHECK(order.size() == 3 && order[0] == "high-1" && order[1] == "high-2" && order[2] == "update");

        // Same setup, except the priority-0 event removes the list widget before update_callback runs.
        order.clear();
        rt.queue_function(vm.attribute(lv, "update_callback"), {rt.context(), Value::array({Value::integer(0)})}, "update", 20, list);
        rt.queue_function(native([&](script::Vm& v, script::Args) {
                              order.push_back("remove");
                              call(v, menu::widget_value(top), "removeChild", {rt.context(), lv});
                              return Value{};
                          }),
                          {}, "remove");
        rt.settle();
        CHECK(order.size() == 1 && order[0] == "remove");
    }
    // 2. Closing a page (close_page) drops pending list callbacks targeting widgets on that page.
    {
        menu::Runtime rt(no_files());
        const std::shared_ptr<menu::LiveWidget> top = rt.start_layout(menu::parse_layout(std::string_view(kLayout)))->child("Top");
        script::Vm& vm = rt.vm();
        rt.open_page(top, true);
        const std::shared_ptr<menu::LiveWidget> list = top->child("List");
        const Value lv = menu::widget_value(list);
        bool ran = false;
        assign(vm, lv, "update_callback", native([&](script::Vm&, script::Args) {
                   ran = true;
                   return Value{};
               }));
        call(vm, lv, "setItemTemplate", {rt.context(), menu::widget_value(top->child("Row"))});
        call(vm, lv, "setItemCount", {Value::integer(3)});
        rt.settle();
        rt.queue_function(vm.attribute(lv, "update_callback"), {rt.context(), Value::array({Value::integer(0)})}, "update", 20, list);
        rt.close_page(top);
        rt.settle();
        CHECK(!ran);
    }
}
