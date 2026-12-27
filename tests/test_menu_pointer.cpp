// The mouse and fingers on the game's pages (menu/pointer.h): a tap focuses and a second chooses, a hover focuses, a
// list's rows by tap, wheel and drag, an open option list, the right button as Cancel, and Spec II's zoom. The boxes
// are the widgets' own rectangles in drawing order (the app's come from its drawer).

#include "menu_run_flow.h"

#include "gt4r/app/menu_pointer.h"
#include "gt4r/menu/faces_car.h"
#include "gt4r/menu/native.h"
#include "gt4r/menu/pointer.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/menu/runtime_internal.h"

#include <string>

using namespace gt4r;
using script::Value;

namespace {

menu::FileReader no_files() {
    return [](const std::string&) -> std::optional<Bytes> { return std::nullopt; };
}

void add_boxes(const std::shared_ptr<menu::LiveWidget>& w, std::vector<menu::DrawnBox>& out) {
    if (!w->visible()) return;
    out.push_back({w.get(), w->screen_rect(), w->weak_from_this()});
    for (const auto& c : w->children) add_boxes(c, out);
}
std::vector<menu::DrawnBox> boxes_of(const std::shared_ptr<menu::LiveWidget>& page) {
    std::vector<menu::DrawnBox> out;
    add_boxes(page, out);
    return out;
}

// A counter of a widget's event function.
void count(const std::shared_ptr<menu::LiveWidget>& w, const char* event, int& n) {
    w->define(event, script::Vm::native("test", [&n](script::Vm&, const Value&, script::Args) {
                  ++n;
                  return Value::integer(1);
              }));
}

const char* kButtons = R"(Project {
	name string {"TestProject"}
	children [1] {
		RootWindow {
			name string {"Top"}
			children [3] {
				ColorFace { name string {"bg"} geometry rectangle {0 0 640 480} }
				Button { name string {"A"} geometry rectangle {100 100 100 30} children [1] { TextFace { name string {"label"} geometry rectangle {4 4 60 20} } } }
				Button { name string {"B"} geometry rectangle {100 200 100 30} }
			}
		}
	}
})";

} // namespace

TEST(menu_pointer_tap_focuses_then_chooses) {
    menu::Runtime rt(no_files());
    const std::shared_ptr<menu::LiveWidget> top = rt.start_layout(menu::parse_layout(std::string_view(kButtons)))->child("Top");
    rt.open_page(top, true);
    rt.settle();
    const std::shared_ptr<menu::LiveWidget> a = top->child("A"), b = top->child("B");
    int a_on = 0, b_on = 0, cancel = 0;
    count(a, "onActivate", a_on), count(b, "onActivate", b_on), count(top, "onCancel", cancel);
    CHECK(rt.focused() == a.get());
    // A tap on B: the focus goes there and nothing is chosen; a second tap chooses it.
    std::vector<menu::DrawnBox> boxes = boxes_of(top);
    CHECK(menu::pointer_hit(rt, boxes, 150, 215).widget == b);
    CHECK(menu::pointer_tap(rt, boxes, 150, 215));
    rt.settle();
    CHECK(rt.focused() == b.get() && b_on == 0);
    CHECK(menu::pointer_tap(rt, boxes, 150, 215));
    rt.settle();
    CHECK(b_on == 1 && a_on == 0);
    // A face inside a button is the button's; a hover focuses it; the background is nothing.
    CHECK(menu::pointer_hit(rt, boxes, 110, 110).widget == a);
    CHECK(menu::pointer_hover(rt, boxes, 110, 110));
    rt.settle();
    CHECK(rt.focused() == a.get() && a_on == 0);
    CHECK(!menu::pointer_tap(rt, boxes, 400, 400));
    rt.settle();
    CHECK(rt.focused() == a.get() && a_on == 0 && b_on == 1);
    // The right button: Cancel.
    menu::pointer_back(rt);
    rt.settle();
    CHECK(cancel == 1);
    // A widget no longer there is no target; an insensitive one is none either.
    b->set_state(menu::kInsensitive, true);
    CHECK(menu::pointer_hit(rt, boxes, 150, 215).kind == menu::PointerHit::Kind::None);
    b->set_state(menu::kInsensitive, false);
    // The context's default mask is 0x7fffffff. Keys and taps agree on every nonzero mask.
    const auto context = rt.context().as<menu::Object>();
    CHECK(context != nullptr);
    if (!context) return;
    for (const Value& mask : {Value::integer(0), Value::number(0.0f)}) {
        context->set("event_mask", mask);
        CHECK(!rt.key(menu::Key::Down));
        CHECK(!menu::pointer_tap(rt, boxes, 150, 215));
    }
    rt.settle();
    CHECK(rt.focused() == a.get());
    for (const Value& mask : {Value::integer(0x7fffffff), Value::number(0.5f)}) {
        context->set("event_mask", mask);
        CHECK(rt.key(menu::Key::Down));
        CHECK(rt.take_key(menu::Key::Down));
        CHECK(menu::pointer_hit(rt, boxes, 150, 215).widget == b);
    }
}

namespace {

const char* kList = R"(Project {
	name string {"TestProject"}
	children [1] {
		RootWindow {
			name string {"Top"}
			children [2] {
				ListBox { name string {"List"} can_focus digit {1} geometry rectangle {100 100 200 100} direction digit {1} }
				Composite { name string {"Row"} geometry rectangle {0 0 200 20} visible digit {0} }
			}
		}
	}
})";

Value call(script::Vm& vm, const Value& of, const char* method, std::vector<Value> args = {}) { return vm.call(vm.attribute(of, method), args); }
int focus_index(script::Vm& vm, const std::shared_ptr<menu::LiveWidget>& list) { return int(vm.attribute(menu::widget_value(list), "focus_index").as_float()); }

} // namespace

TEST(menu_pointer_list_rows_tap_wheel_drag) {
    menu::Runtime rt(no_files());
    const std::shared_ptr<menu::LiveWidget> top = rt.start_layout(menu::parse_layout(std::string_view(kList)))->child("Top");
    script::Vm& vm = rt.vm();
    rt.open_page(top, true);
    const std::shared_ptr<menu::LiveWidget> list = top->child("List");
    const Value lv = menu::widget_value(list);
    call(vm, lv, "setItemTemplate", {rt.context(), menu::widget_value(top->child("Row"))});
    call(vm, lv, "setItemCount", {Value::integer(20)});
    rt.set_focus(*top, list);
    rt.settle();
    rt.update();
    int chosen = 0;
    count(list, "onActivate", chosen);
    // Rows 0..4 shown, 20 high from y 100: a tap on the third row puts the focus there; a second chooses.
    std::vector<menu::DrawnBox> boxes = boxes_of(top);
    const menu::PointerHit h = menu::pointer_hit(rt, boxes, 150, 145);
    CHECK(h.kind == menu::PointerHit::Kind::ListRow && h.box == list && h.row == 2);
    CHECK(menu::pointer_tap(rt, boxes, 150, 145));
    rt.settle();
    CHECK(focus_index(vm, list) == 2 && chosen == 0);
    CHECK(menu::pointer_tap(rt, boxes, 150, 145));
    rt.settle();
    CHECK(chosen == 1);
    // An insensitive row is no target.
    call(vm, lv, "setItemInsensitive", {Value::integer(3), Value::integer(1)});
    CHECK(menu::pointer_hit(rt, boxes, 150, 165).kind == menu::PointerHit::Kind::None);
    call(vm, lv, "setItemInsensitive", {Value::integer(3), Value::integer(0)});
    // The wheel: a notch down is a row on, two up two back (as the list's keys).
    CHECK(menu::pointer_wheel(rt, boxes, 150, 145, -1));
    rt.settle();
    CHECK(focus_index(vm, list) == 3);
    CHECK(menu::pointer_wheel(rt, boxes, 150, 145, 2));
    rt.settle();
    CHECK(focus_index(vm, list) == 1);
    // A drag up by two rows and a half: two rows on; let go, the next drag starts afresh.
    menu::PointerDrag drag;
    CHECK(menu::pointer_drag(rt, boxes, drag, 150, 180, 150, 160, false));
    CHECK(menu::pointer_drag(rt, boxes, drag, 150, 180, 150, 130, true));
    rt.settle();
    CHECK(focus_index(vm, list) == 3 && !drag.started);
    // A drag that starts off the list moves nothing.
    CHECK(!menu::pointer_drag(rt, boxes, drag, 500, 400, 500, 300, true));
}

TEST(menu_pointer_car_zoom) {
    menu::Runtime rt(no_files());
    const auto project = rt.start_layout(menu::parse_layout(std::string_view(R"(Project {
        name string {"TestProject"}
        children [2] {
            RootWindow { name string {"Showroom"} children [2] {
                CarFace { name string {"CarFace"} geometry rectangle {0 0 640 480} }
                Button { name string {"Buy"} geometry rectangle {250 350 140 50} }
            } }
            RootWindow { name string {"Dialog"} }
        }
    })")));
    const auto page = project->child("Showroom");
    rt.open_page(page, true);
    rt.settle();
    const auto boxes = boxes_of(page);
    CHECK(!menu::pointer_car_view(rt, boxes, 320, 200)); // an ordinary car face
    page->define("zoom_range", Value::number(0.4f));
    int ticks = 0;
    count(page, "onTick", ticks);
    CHECK(menu::pointer_car_view(rt, boxes, 320, 200));
    CHECK(!menu::pointer_car_view(rt, boxes, 320, 370));
    MenuCarZoom zoom;
    menu::PointerDrag drag;
    // UI units, with the page drawn at half size starting at x = 80.
    const auto finger = [&](SDL_EventType type, int id, float x, float y = 100) {
        SDL_Event e{};
        e.type = type;
        e.tfinger.fingerID = id, e.tfinger.x = x, e.tfinger.y = y;
        zoom.event(e, rt, boxes, 80, 0.5f);
    };
    finger(SDL_EVENT_FINGER_DOWN, 1, 190);
    finger(SDL_EVENT_FINGER_DOWN, 2, 290);
    finger(SDL_EVENT_FINGER_MOTION, 2, 390);
    CHECK(zoom.pad(rt, {}).sticks[1] == -1);
    finger(SDL_EVENT_FINGER_MOTION, 2, 240);
    CHECK(zoom.pad(rt, {}).sticks[1] == 1);
    finger(SDL_EVENT_FINGER_UP, 1, 190);
    finger(SDL_EVENT_FINGER_UP, 2, 240);
    int bought = 0;
    count(page->child("Buy"), "onActivate", bought);
    using Action = gt3r::PointerInput::Action;
    const Action tap{Action::Kind::Click, 240, 185, 0, 0, 0, true};
    menu_pointer_actions({tap}, rt, boxes, drag, 80, 0.5f, &zoom);
    rt.settle();
    CHECK(bought == 0); // the pinch's release
    menu_pointer_actions({tap}, rt, boxes, drag, 80, 0.5f, &zoom);
    rt.settle();
    CHECK(bought == 1);
    CHECK(zoom.pad(rt, {}).sticks[1] == 1);
    menu::Runtime::Pad stick;
    stick.sticks[1] = -0.5f;
    CHECK(zoom.pad(rt, stick).sticks[1] == -0.5f);
    CHECK(zoom.pad(rt, {}).sticks[1] == 0);
    finger(SDL_EVENT_FINGER_DOWN, 1, 240, 185); // the Buy button
    finger(SDL_EVENT_FINGER_DOWN, 2, 190);
    finger(SDL_EVENT_FINGER_MOTION, 2, 300);
    CHECK(!zoom.take_pinch() && zoom.pad(rt, {}).sticks[1] == 0);
    finger(SDL_EVENT_FINGER_CANCELED, 2, 300);
    menu_pointer_actions({{Action::Kind::Wheel, 240, 100, 0, 0, 8}}, rt, boxes, drag, 80, 0.5f, &zoom);
    CHECK(zoom.pad(rt, {}).sticks[1] == -1);
    rt.open_page(project->child("Dialog"), false);
    CHECK(zoom.pad(rt, {}).sticks[1] == 0);
}

namespace {

void check_showroom(Disc& disc, bool spec_ii) {
    auto zoom = MenuCarZoom::for_disc(&disc);
    CHECK(bool(zoom) == spec_ii);
    Flow f(disc);
    menu::Runtime& rt = *f.rt;
    rt.game().card.has_game_data = true;
    rt.boot();
    rt.start_project("gtmode");
    rt.settle();
    CHECK(f.page() == "TopRoot");
    if (f.page() != "TopRoot") return;
    f.map_focus("DealerJapan");
    f.press({menu::Key::Accept});
    CHECK(f.focus_on("toyota"));
    f.press({menu::Key::Accept});
    CHECK(f.focus_on("New"));
    f.press({menu::Key::Accept});
    CHECK(f.page() == "BuyCarRoot");
    if (f.page() != "BuyCarRoot") return;
    const auto page = rt.current_page()->self(), face = page->child("CarFace"), list = page->child("CarScroll");
    CHECK(face && list && list->child("SelectBox"));
    if (!face || !list || !list->child("SelectBox")) return;
    const auto cars = list->child("SelectBox");
    const int first = cars->index();
    menu::PointerDrag drag;
    const auto wheel = [&](float turns, float y) {
        using Action = gt3r::PointerInput::Action;
        menu_pointer_actions({{Action::Kind::Wheel, 320, y, 0, 0, turns}}, rt, boxes_of(page), drag, 0, 1, zoom.get());
        for (int i = 0; i < 30; ++i) rt.set_pad(zoom ? zoom->pad(rt, {}) : menu::Runtime::Pad{}), rt.update();
        return menu::car_face_settings(face->data).view.view_angle;
    };
    const float normal = menu::car_face_settings(face->data).view.view_angle;
    if (spec_ii) {
        CHECK(wheel(4, 200) < normal);
        CHECK(wheel(-8, 200) > normal);
    } else {
        // Stock: even over the car the wheel still steps the focused list.
        CHECK(wheel(-1, 200) == normal);
        CHECK(cars->index() == first + 1);
        CHECK(wheel(1, 200) == normal);
    }
    CHECK(cars->index() == first);
    wheel(-1, list->screen_rect().y + 20);
    CHECK(cars->index() == first + 1 && f.clean());
}

} // namespace

TEST(disc_spec_ii_showroom_zoom) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    check_showroom(*disc, true);
}

TEST(disc_stock_showroom_scroll) {
    bool checked = false;
    for (const auto& disc : test::discs()) {
        if (test::spec_ii(*disc) || (disc->info().serial != "SCUS_973.28" && !test::online_test(*disc))) continue;
        check_showroom(*disc, false);
        checked = true;
    }
    if (!checked) SKIP("needs US Gran Turismo 4 or the unmodified Online Public Test (GT4R_DISC)");
}

namespace {

std::string option_rows(int n) {
    std::string out;
    for (int i = 0; i < n; ++i) out += "Composite { name string {\"r" + std::to_string(i) + "\"} geometry rectangle {0 0 150 24} }\n";
    return out;
}

std::string option_layout() {
    return "Project { name string {\"TestProject\"} children [1] { RootWindow { name string {\"Top\"} children [2] {\n"
           "Button { name string {\"Other\"} geometry rectangle {400 100 100 30} }\n"
           "OptionMenu { name string {\"Menu\"} has_script digit {1} can_focus digit {1} geometry rectangle {200 200 150 24}\n"
           " children [1] { Composite { name string {\"popup\"} geometry rectangle {0 0 150 24}\n"
           " children [2] { ColorFace { name string {\"shadow\"} geometry rectangle {2 2 150 24} }\n"
           " VBox { name string {\"vbox\"} geometry rectangle {0 0 150 24} children [5] { ColorFace { name string {\"bg\"} }\n" +
           option_rows(4) + "} } } } } }\n} } } }";
}

} // namespace

TEST(menu_pointer_open_option_list) {
    menu::Runtime rt(no_files());
    const std::shared_ptr<menu::LiveWidget> top = rt.start_layout(menu::parse_layout(option_layout()))->child("Top");
    rt.open_page(top, true);
    rt.settle();
    const std::shared_ptr<menu::LiveWidget> m = top->child("Menu"), other = top->child("Other");
    int changed = -1;
    m->define("onValueChanged", script::Vm::native("test", [&](script::Vm&, const Value&, script::Args a) {
                  changed = a.size() > 1 ? int(a[1].as_float()) : -2;
                  return Value{};
              }));
    // Tap the menu (focus), tap again (Accept opens its list over the menu: row 0 on it).
    CHECK(rt.focused() == other.get());
    CHECK(menu::pointer_tap(rt, boxes_of(top), 250, 210));
    rt.settle();
    CHECK(rt.focused() == m.get());
    CHECK(menu::pointer_tap(rt, boxes_of(top), 250, 210));
    rt.settle();
    CHECK(m->data.number("is_popuped") != 0);
    // Open, only its rows: the third row (y 248..272) takes the choice and the focus; a tap on it keeps it.
    std::vector<menu::DrawnBox> boxes = boxes_of(top);
    const menu::PointerHit h = menu::pointer_hit(rt, boxes, 250, 260);
    CHECK(h.kind == menu::PointerHit::Kind::OptionRow && h.row == 2);
    CHECK(menu::pointer_hit(rt, boxes, 450, 110).kind == menu::PointerHit::Kind::None); // (the button under it: no)
    CHECK(menu::pointer_tap(rt, boxes, 250, 260));
    rt.settle();
    CHECK(m->index() == 2 && m->data.number("is_popuped") != 0);
    CHECK(menu::pointer_tap(rt, boxes_of(top), 250, 260));
    rt.settle();
    CHECK(m->data.number("is_popuped") == 0 && changed == 2 && rt.focused() == m.get());
    // Open again, a tap off the list closes it as Cancel: the index as it was.
    CHECK(menu::pointer_tap(rt, boxes_of(top), 250, 210));
    rt.settle();
    CHECK(m->data.number("is_popuped") != 0);
    boxes = boxes_of(top);
    menu::pointer_hover(rt, boxes, 250, 180); // (row 2 on the menu: row 1 above it)
    rt.settle();
    CHECK(m->index() == 1);
    CHECK(menu::pointer_tap(rt, boxes, 20, 20));
    rt.settle();
    CHECK(m->data.number("is_popuped") == 0 && m->index() == 2 && changed == 2);
}

namespace {

const char* kScrollBox = R"(Project {
	name string {"TestProject"}
	children [1] {
		RootWindow {
			name string {"Top"}
			children [2] {
				ScrollBox { name string {"Scroll"} geometry rectangle {100 300 300 60} children [3] {
					ListBox { name string {"List"} can_focus digit {1} geometry rectangle {20 0 260 60} direction digit {0} }
					Composite { name string {"dec_arrow"} geometry rectangle {0 20 15 20} }
					Composite { name string {"inc_arrow"} geometry rectangle {285 20 15 20} }
				} }
				Composite { name string {"Row"} geometry rectangle {0 0 50 60} visible digit {0} }
			}
		}
	}
})";

} // namespace

TEST(menu_pointer_scroll_box_arrows) {
    menu::Runtime rt(no_files());
    const std::shared_ptr<menu::LiveWidget> top = rt.start_layout(menu::parse_layout(std::string_view(kScrollBox)))->child("Top");
    script::Vm& vm = rt.vm();
    rt.open_page(top, true);
    const std::shared_ptr<menu::LiveWidget> list = top->child("Scroll")->child("List");
    const Value lv = menu::widget_value(list);
    call(vm, lv, "setItemTemplate", {rt.context(), menu::widget_value(top->child("Row"))});
    call(vm, lv, "setItemCount", {Value::integer(10)});
    rt.settle();
    rt.update();
    // The arrows beside a list across: right is a row on, left a row back (the focus taken by the list first).
    const std::vector<menu::DrawnBox> boxes = boxes_of(top);
    CHECK(menu::pointer_hit(rt, boxes, 392, 330).kind == menu::PointerHit::Kind::Arrow);
    CHECK(menu::pointer_tap(rt, boxes, 392, 330));
    CHECK(menu::pointer_tap(rt, boxes, 392, 330));
    rt.settle();
    CHECK(focus_index(vm, list) == 2 && rt.focused() == list.get());
    CHECK(menu::pointer_tap(rt, boxes, 105, 330));
    rt.settle();
    CHECK(focus_index(vm, list) == 1);
}

namespace {

const char* kMap = R"(Project {
	name string {"TestProject"}
	children [1] {
		RootWindow {
			name string {"Top"}
			children [1] {
				ScrollWindow { name string {"Map"} geometry rectangle {0 0 640 480} children [1] {
					Composite { name string {"clip"} geometry rectangle {0 0 640 480} children [1] {
						Composite { name string {"space"} geometry rectangle {0 0 1280 480} children [2] {
							Button { name string {"West"} geometry rectangle {300 220 40 40} }
							Button { name string {"East"} geometry rectangle {1000 220 40 40} }
						} }
					} }
				} }
			}
		}
	}
})";

} // namespace

TEST(menu_pointer_drags_the_map) {
    menu::Runtime rt(no_files());
    const std::shared_ptr<menu::LiveWidget> top = rt.start_layout(menu::parse_layout(std::string_view(kMap)))->child("Top");
    rt.open_page(top, true);
    rt.settle();
    const std::shared_ptr<menu::LiveWidget> map = top->child("Map"), space = map->child("clip")->child("space");
    CHECK(rt.focused() == space->child("West").get());
    // A drag left by 500: the space follows, held (the window does not pull it back to the focus) and kept in the clip.
    menu::PointerDrag drag;
    CHECK(menu::pointer_drag(rt, boxes_of(top), drag, 600, 100, 300, 100, false));
    CHECK(space->get("x").as_float() == -300);
    rt.update();
    CHECK(space->get("x").as_float() == -300);
    CHECK(menu::pointer_drag(rt, boxes_of(top), drag, 600, 100, -300, 100, true));
    CHECK(space->get("x").as_float() == -640);
    // Let go: the place nearest the middle has the focus.
    rt.settle();
    CHECK(rt.focused() == space->child("East").get() && map->data.number("pointer_pan") == 0);
}

namespace {

const char* kBars = R"(Project {
	name string {"TestProject"}
	children [1] {
		RootWindow {
			name string {"Top"}
			children [2] {
				SliderBar { name string {"Slider"} has_script digit {1} step digit {2} geometry rectangle {100 100 200 20}
					children [1] { Composite { name string {"pinch"} geometry rectangle {0 0 20 20} } } }
				ScaleBar { name string {"Scale"} geometry rectangle {100 200 200 20}
					children [1] { Composite { name string {"pinch"} geometry rectangle {0 0 20 20} } } }
			}
		}
	}
})";

void assign(script::Vm& vm, const std::shared_ptr<menu::LiveWidget>& w, const char* member, const Value& v) {
    vm.member(menu::widget_value(w), member)->set(vm, v);
}
float number(script::Vm& vm, const std::shared_ptr<menu::LiveWidget>& w, const char* member) {
    return vm.attribute(menu::widget_value(w), member).as_float();
}

} // namespace

// A bar without a popup: a tap beside the pinch is its key toward the tap; a drag sets the value under the point, on a value the
// keys land on (a slider's index on its step from min, or max; a scale bar's value on its step), told as a key tells it.
TEST(menu_pointer_bars_tap_and_drag) {
    menu::Runtime rt(no_files());
    const std::shared_ptr<menu::LiveWidget> top = rt.start_layout(menu::parse_layout(std::string_view(kBars)))->child("Top");
    script::Vm& vm = rt.vm();
    rt.open_page(top, true);
    const std::shared_ptr<menu::LiveWidget> slider = top->child("Slider"), scale = top->child("Scale");
    int slider_told = 0, scale_told = 0;
    count(slider, "onValueChanged", slider_told), count(scale, "onValueChanged", scale_told);
    assign(vm, slider, "range", Value::array({Value::integer(0), Value::integer(9)}));
    rt.settle();
    CHECK(rt.focused() == slider.get() && slider->index() == 0);
    // The slider, 200 across with a 20-wide pinch: index 0 to 9 over 180 units from x 110. A tap right of the pinch: a step on.
    const std::vector<menu::DrawnBox> boxes = boxes_of(top);
    CHECK(menu::pointer_tap(rt, boxes, 250, 110));
    rt.settle();
    CHECK(slider->index() == 2 && slider_told == 1);
    // A drag: 1.35 under the point lands on 2 (the step from 0), 5.5 on 6, 8.9 on 9 (max); off the end, max.
    menu::PointerDrag drag;
    CHECK(menu::pointer_drag(rt, boxes, drag, 115, 110, 137, 110, false));
    CHECK(slider->index() == 2 && slider_told == 1); // (no change: not told)
    CHECK(menu::pointer_drag(rt, boxes, drag, 115, 110, 220, 110, false));
    CHECK(slider->index() == 6 && slider_told == 2);
    CHECK(menu::pointer_drag(rt, boxes, drag, 115, 110, 288, 110, false));
    CHECK(slider->index() == 9);
    CHECK(menu::pointer_drag(rt, boxes, drag, 115, 110, 400, 110, true));
    CHECK(slider->index() == 9 && !drag.started);
    // The scale bar: a drag from it takes the focus; 0 to 100 over 180 units, on its step of 10.
    CHECK(menu::pointer_drag(rt, boxes, drag, 115, 210, 205, 210, false));
    rt.settle();
    CHECK(rt.focused() == scale.get());
    assign(vm, scale, "step", Value::number(10));
    CHECK(menu::pointer_drag(rt, boxes, drag, 115, 210, 211, 210, true));
    rt.settle();
    CHECK(number(vm, scale, "value") == 60 && scale_told == 2);
    // A tap left of its pinch (at 60 once it has slid there): a step back, by its own key.
    for (int i = 0; i < 120; ++i) rt.update();
    CHECK(menu::pointer_tap(rt, boxes_of(top), 112, 210));
    rt.settle();
    CHECK(number(vm, scale, "value") == 50 && scale_told == 3);
}

namespace {

const char* kPopupBars = R"(Project {
	name string {"TestProject"}
	children [1] {
		RootWindow {
			name string {"Top"}
			children [2] {
				ScrollWindow { name string {"Map"} geometry rectangle {0 0 640 240} children [1] {
					Composite { name string {"clip"} geometry rectangle {0 0 640 240} children [1] {
						Composite { name string {"space"} geometry rectangle {0 0 1280 240} children [1] {
							SliderBar { name string {"Slider"} popup digit {1} geometry rectangle {100 100 200 20}
								children [1] { Composite { name string {"popup"} geometry rectangle {0 0 200 20}
									children [1] { Composite { name string {"pinch"} geometry rectangle {0 0 20 20} } } } } }
						} }
					} }
				} }
				ScaleBar { name string {"Scale"} geometry rectangle {100 300 200 20}
					children [1] { Composite { name string {"popup"} geometry rectangle {0 0 200 20}
						children [1] { Composite { name string {"pinch"} geometry rectangle {0 0 20 20} } } } } }
			}
		}
	}
})";

} // namespace

// A bar with a popup: closed, a drag that starts on it is what is under it (the scroll window's, else nothing) and the value
// stays; open, the drag sets the value over the popup. A tap off the open bar closes it, keeping the value.
TEST(menu_pointer_popup_bars_drag_only_while_open) {
    menu::Runtime rt(no_files());
    const std::shared_ptr<menu::LiveWidget> top = rt.start_layout(menu::parse_layout(std::string_view(kPopupBars)))->child("Top");
    script::Vm& vm = rt.vm();
    rt.open_page(top, true);
    const std::shared_ptr<menu::LiveWidget> space = top->child("Map")->child("clip")->child("space");
    const std::shared_ptr<menu::LiveWidget> slider = space->child("Slider"), scale = top->child("Scale");
    assign(vm, slider, "range", Value::array({Value::integer(0), Value::integer(9)}));
    rt.settle();
    CHECK(rt.focused() == slider.get());
    // Closed: the drag pans the window under it.
    menu::PointerDrag drag;
    CHECK(menu::pointer_drag(rt, boxes_of(top), drag, 150, 110, 100, 110, false));
    CHECK(space->get("x").as_float() == -50 && slider->index() == 0);
    CHECK(menu::pointer_drag(rt, boxes_of(top), drag, 150, 110, 100, 110, true));
    rt.settle();
    // Open: the drag sets the index over the popup (where the window holds it now), the space staying: 5 at 100 units on.
    CHECK(rt.focused() == slider.get());
    rt.key(menu::Key::Accept);
    rt.settle();
    CHECK(slider->data.number("is_popuped") != 0);
    const float x = slider->screen_rect().x, at = space->get("x").as_float();
    CHECK(menu::pointer_drag(rt, boxes_of(top), drag, x + 10, 110, x + 110, 110, true));
    CHECK(slider->index() == 5 && space->get("x").as_float() == at);
    // A tap off the open slider: Accept closes it, the index kept.
    CHECK(menu::pointer_tap(rt, boxes_of(top), 400, 400));
    rt.settle();
    CHECK(slider->data.number("is_popuped") == 0 && slider->index() == 5);
    // The scale bar closed: a drag on it moves nothing (nothing under it takes drags).
    rt.set_focus(*top, scale);
    rt.settle();
    CHECK(!menu::pointer_drag(rt, boxes_of(top), drag, 150, 310, 200, 310, true));
    CHECK(number(vm, scale, "value") == 0);
    // Open: 0 to 100 over 180 units from x 110.
    rt.key(menu::Key::Accept);
    rt.settle();
    CHECK(menu::pointer_drag(rt, boxes_of(top), drag, 115, 310, 200, 310, true));
    CHECK(number(vm, scale, "value") == 50 && scale->data.number("is_popuped") != 0);
}
