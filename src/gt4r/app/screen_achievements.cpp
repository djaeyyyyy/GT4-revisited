#include "gt4r/app/app.h"

#include "app/achievements_ui.h"

namespace gt4r {
namespace {

class AchievementsScreen final : public Screen {
public:
    bool landscape_ui() const override { return true; }
    bool menu_input_any_device() const override { return true; }
    void cancel_contact() override { page_.cancel(); }
    void on_event(App&, const SDL_Event& e) override {
        page_.event(e);
    }
    void update(App& app, double dt) override {
        if (page_.update(app.achievements, app.window(), app.menu(), app.pointer(), dt, app.touch_ui()))
            app.pop();
    }
    void render(App& app, Ui& ui) override { page_.render(app.achievements, ui); }

private:
    gt3r::ra::Page page_;
};

} // namespace

std::unique_ptr<Screen> make_achievements_screen() { return std::make_unique<AchievementsScreen>(); }

} // namespace gt4r
