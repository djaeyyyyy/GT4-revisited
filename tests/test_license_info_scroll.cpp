// The license test's page before the run (quick-license's LicenseRoot): its information text,
// taller than its window, scrolls with up and down.

#include "menu_run_flow.h"

#include "gt4r/menu/runtime_internal.h"

#include <cmath>

namespace {

// The page's text space: Composite_title_bar::ScrollWindow::clip::space.
std::shared_ptr<menu::LiveWidget> info_space(menu::Runtime& rt) {
    menu::LiveWidget* page = rt.current_page();
    std::shared_ptr<menu::LiveWidget> w = page ? page->child("Composite_title_bar") : nullptr;
    for (const char* n : {"ScrollWindow", "clip", "space"}) w = w ? w->child(n) : nullptr;
    return w;
}

float y_of(const menu::LiveWidget& w) { return w.data.rect("geometry") ? w.data.rect("geometry")->y : 0.0f; }
bool near(float a, float b) { return std::fabs(a - b) < 0.5f; }

} // namespace

// A face's size is a share of its parent's, read as it is now: a script that sizes a box reads
// its face's new size on the next line.
TEST(menu_face_follows_size_set) {
    menu::Runtime rt([](const std::string&) -> std::optional<Bytes> { return std::nullopt; });
    const std::shared_ptr<menu::LiveWidget> top = rt.start_layout(menu::parse_layout(std::string_view(R"(Project {
	name string {"TestProject"}
	children [1] {
		RootWindow {
			name string {"Top"}
			children [1] {
				Composite { name string {"Info"} geometry rectangle {0 0 228 172} children [1] {
					TextFace { name string {"label"} geometry rectangle {0 0 230 172} }
				} }
			}
		}
	}
})")))->child("Top");
    rt.open_page(top, true);
    const std::shared_ptr<menu::LiveWidget> info = top->child("Info"), label = info->child("label");
    info->set("h", script::Value::number(344));
    CHECK(near(label->get("h").as_float(), 344));
    CHECK(near(label->get("w").as_float(), 230));
    info->set("w", script::Value::number(114));
    CHECK(near(label->get("w").as_float(), 115));
}

TEST(disc_menu_license_info_scrolls) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    if (disc->info().game != Game::GT4) SKIP("a Gran Turismo 4 disc");
    // The text 344 high (the runtime has no font; the app measures with its own): the page makes
    // its box 1.5 times that, so it scrolls 344 x 1.5 less the window's 172.
    const auto before = menu::text_measure().measure;
    menu::text_measure().measure = [](const menu::LiveWidget& face, float& w, float& h) {
        w = face.data.rect("geometry") ? face.data.rect("geometry")->w : 0.0f;
        h = 344;
    };
    const float end = -(344.0f * 1.5f - 172.0f);
    Flow f(*disc);
    f.rt->boot();
    menu::RaceRequest q;
    q.sequence = "license", q.race = "l0b0006";
    menu::complete_race_request(*f.rt, q);
    menu::start_quick_work(*f.rt, q);
    Sequence s(f, q);
    s.fill(1);
    f.rt->game().during_quick_menu = true;
    f.rt->start_project(s.project);
    f.rt->settle();
    CHECK(f.page() == "LicenseRoot");
    const std::shared_ptr<menu::LiveWidget> space = info_space(*f.rt);
    CHECK(space != nullptr);
    if (space) {
        auto run = [&](int frames) {
            for (int i = 0; i < frames; ++i) f.rt->update();
        };
        run(30);
        CHECK(near(y_of(*space), 0));
        // Down: 24 a press.
        f.press({menu::Key::Down, menu::Key::Down});
        run(60);
        CHECK(near(y_of(*space), -48));
        // As far as the text's end, and no further.
        for (int i = 0; i < 30; ++i) f.press({menu::Key::Down});
        run(90);
        CHECK(near(y_of(*space), end));
        // Up: back to the start, and no further.
        for (int i = 0; i < 30; ++i) f.press({menu::Key::Up});
        run(90);
        CHECK(near(y_of(*space), 0));
        CHECK(f.focus() == "Start"); // (the keys leave the icons' focus where it was)
    }
    CHECK(f.clean());
    menu::text_measure().measure = before;
}
