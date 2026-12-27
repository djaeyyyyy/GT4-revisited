// The options taking effect: the title's demo after the option's seconds without a key, the
// options given to the rest of the game (Runtime::on_options) when the scripts apply them.

#include "menu_run_flow.h"

#include "gt4r/menu/game_settings.h"
#include "gt4r/script/vm.h"

#include <cstdio>

using script::Value;

// The title waits timeout_count_to_autodemo seconds after the last key, then asks for the demo.
TEST(disc_menu_title_demo_after_option) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    for (const int seconds : {20, 5}) {
        Flow f(*disc);
        CHECK(f.boot_to_title());
        f.rt->game().options["timeout_count_to_autodemo"] = seconds;
        f.press({menu::Key::Down, menu::Key::Up});
        const u64 start = f.rt->frame();
        int frames = 0;
        for (; frames < 60 * 40 && !f.rt->finished(); ++frames) f.rt->update();
        const float waited = float(f.rt->frame() - start) / 60.0f;
        std::printf("  option %d s: the title waited %.2f s, next sequence %s\n", seconds, double(waited), f.rt->game().next_sequence.c_str());
        CHECK(f.rt->finished() && f.rt->game().next_sequence == "autodemo" && waited > float(seconds) && waited < float(seconds) + 1.5f);
    }
}

// The options' apply hands the settings to whoever reads them; a game loaded does too.
TEST(disc_menu_options_given_on_apply) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Flow f(*disc);
    int calls = 0;
    menu::GameSettings last;
    f.rt->on_options = [&](const menu::GameSettings& s) { ++calls, last = s; };
    CHECK(f.boot_to_title());
    CHECK(calls == (test::spec_ii(*disc) ? 2 : 1) && last.menu.music > 0.8f); // (Spec II's language page applies them first)
    calls = 0;
    script::Vm& vm = f.rt->vm();
    const Value option = vm.attribute(vm.lookup("game"), "option");
    // The Picture Quality page's arrays and the volume as the option pages write them.
    auto set = [&](const char* name, const Value& v) { option.p->member(vm, option, name)->set(vm, v); };
    set("race_color_correction", Value::array({Value::integer(-1), Value::integer(2), Value::integer(0), Value::integer(5)}));
    set("menu_bgm_volume_raw", Value::integer(32));
    const Value back = vm.attribute(option, "race_color_correction");
    CHECK(back.items() && back.items()->size() == 4 && (*back.items())[3].i == 5);
    vm.call(vm.attribute(option, "apply"), {});
    CHECK(calls == 1 && last.menu.music == 0.25f && last.race_picture == (std::array<int, 4>{-1, 2, 0, 5}));
}

// The options' Arcade page shows the stored laps: the page's script puts the option into the
// slider's index (`slider.index = option.race_laps`), then writes the slider's label from it.
TEST(disc_menu_options_arcade_laps_shown) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Flow f(*disc);
    CHECK(f.boot_to_title());
    // A mass is in kilograms whatever the units of speed and power (docs/formats/menu.md, Units).
    for (const char* speed : {"MPH", "km/h"}) {
        f.rt->game().options["unit_velocity"] = 0;
        for (int i = 0; i < 2 && f.rt->game().option_text("unit_velocity") != speed; ++i) f.rt->game().options["unit_velocity"] = i;
        CHECK(f.rt->vm().call(f.rt->vm().lookup("main::menu::MUnit::GetUnitOfMass"), {}).to_string() == "kg");
    }
    // A course's length and height in the program's own miles and feet: the Nordschleife's 300 m are 984.2 ft (3.2808).
    f.rt->game().options["unit_velocity"] = std::string("MPH");
    const auto unit_text = [&](const char* fn, double m) {
        const Value a[1] = {Value::number(float(m))};
        return f.rt->vm().call(f.rt->vm().lookup(std::string("main::menu::MUnit::") + fn), a).to_string();
    };
    std::printf("  %s, %s\n", unit_text("GetCourseLengthString", 20832).c_str(), unit_text("GetCourseHeightString", 300).c_str());
    CHECK(unit_text("GetCourseLengthString", 20832) == "12.94miles" && unit_text("GetCourseHeightString", 300) == "984.2ft");
    f.rt->game().options["race_laps"] = 3;
    CHECK(test::title_item(*f.rt, "Option"));
    f.press({menu::Key::Accept});
    CHECK(f.rt->finished() && f.rt->advance());
    f.rt->settle();
    f.press({menu::Key::Down, menu::Key::Accept});
    CHECK(f.page() == "ArcadeRoot");
    std::shared_ptr<menu::LiveWidget> slider = f.rt->focused() ? f.rt->focused()->self() : nullptr;
    CHECK(slider && slider->is("SliderBar"));
    if (!slider) return;
    std::printf("  laps slider: index %g, min %g, max %g, label %s\n", double(slider->data.number("index")), double(slider->data.number("min")),
                double(slider->data.number("max")), slider->child("label")->data.text("text").c_str());
    CHECK(slider->child("label")->data.text("text") == "3" && slider->data.number("min") == 1 && slider->data.number("max") == (test::spec_ii(*disc) ? 99 : 50));
}

// The online public test's Network page is made of copies of the options' shared panels (docs/formats/menu.md): each copy has its
// part's class, looks and functions, the panel's onLoad tells the parts apart by `__prototype__` and gives the rows the two shades
// of the disc's named colors in turn. (In the app the page shows our Online Battle button: menu/app_button.h.)
static void on_disc_menu_options_shared_panels(Disc* beta) {
    Flow f(*beta);
    CHECK(f.boot_to_title());
    f.rt->start_project("option");
    f.rt->settle();
    const std::shared_ptr<menu::LiveWidget> root = f.rt->vm().lookup("OptionProject").as<menu::LiveWidget>();
    CHECK(root != nullptr);
    if (!root) return;
    const std::shared_ptr<menu::LiveWidget> page = root->child("NetRoot"), shared = root->child("MComponent");
    CHECK(page && shared);
    if (!page || !shared) return;
    f.rt->open_page(page, true);
    f.rt->settle();
    CHECK(f.page() == "NetRoot" && f.focus() == "OptionMenu");
    const std::shared_ptr<menu::LiveWidget> pane = page->child("Pane"), panel = shared->child("SetupPanel");
    CHECK(pane && panel && pane->is("VBox"));
    if (!pane || !panel) return;
    CHECK(pane->prototype.lock() == panel->child("SetupWindow"));
    script::Vm& vm = f.rt->vm();
    int rows = 0;
    std::vector<menu::Rgba> shades;
    for (const auto& c : pane->children) {
        CHECK(c->data.type.find('\'') == std::string::npos);
        const auto of = c->prototype.lock();
        if (of) CHECK(vm.attribute(Value::of(script::Kind::Module, c), "__prototype__").p == of);
        if (!of || !c->visible() || (of->name != "Pulldown" && of->name != "Slider" && of->name != "TextInput" && of->name != "NumberInput")) continue;
        ++rows;
        const std::vector<menu::Rgba> bg = c->child("bg") ? c->child("bg")->data.colors("color") : std::vector<menu::Rgba>{};
        CHECK(bg.size() == 1);
        if (!bg.empty()) shades.push_back(bg[0]);
    }
    const std::optional<menu::Rgba> dark = f.rt->basic_color(f.rt->basic_color_index("basic_color_panel_item_dark")),
                                    light = f.rt->basic_color(f.rt->basic_color_index("basic_color_panel_item_light"));
    CHECK(rows == 8 && dark && light && !f.rt->basic_color(-1) && f.rt->basic_color_index("no color") == -1);
    for (size_t i = 0; dark && light && i < shades.size(); ++i) {
        const menu::Rgba& want = i % 2 ? *dark : *light;
        CHECK(shades[i].r == want.r && shades[i].g == want.g && shades[i].b == want.b && shades[i].a == want.a);
    }
    // Its first pull-down works: opened, Yes chosen.
    f.press({menu::Key::Accept, menu::Key::Up, menu::Key::Accept});
    const auto menu = pane->child("AutoConnect") ? pane->child("AutoConnect")->child("OptionMenu") : nullptr;
    CHECK(menu && menu->index() == 0);
    CHECK(f.clean());
}
TEST(disc_menu_options_shared_panels) { test::each_online_test_disc(on_disc_menu_options_shared_panels); }
