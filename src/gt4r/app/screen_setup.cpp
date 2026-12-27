// The first screen without a disc: asks for the player's own disc image, and offers the ones opened before.

#include "gt4r/app/app.h"
#include "app/launcher.h"

#include "base/file.h"
#include "platform/render_scale.h"
#include "gt4r_version.h"

namespace gt4r {

namespace {

// iOS apps do not quit themselves (the app switcher closes them): Triangle does nothing on this page there.
#if defined(SDL_PLATFORM_IOS)
constexpr bool kCanQuit = false;
#else
constexpr bool kCanQuit = true;
#endif

class SetupScreen : public Screen {
public:
    SetupScreen() {
        chooser_.can_quit = kCanQuit;
        chooser_.title = "GT4 Revisited";
        chooser_.game = "Gran Turismo 4";
        chooser_.version = "v" GT4R_VERSION;
    }

    bool landscape_ui() const override { return true; }
    bool menu_input_any_device() const override { return true; }

    void update(App& app, double dt) override {
        if (!known_) {
            known_ = true;
            for (const std::string& p : app.recent_discs()) {
                if (p.find("://") == std::string::npos && !gt3r::host_path_exists(p)) continue;
                const auto record = app.disc_record(p);
                chooser_.discs.push_back({p, gt3r::platform::disc_file_name(p), record ? gt3r::platform::disc_record_label(*record) : ""});
            }
        }
        const int i = chooser_.update(app.menu(), app.pointer(), dt);
        if (i == gt3r::DiscChooser::kQuit) app.quit();
        else if (i == gt3r::DiscChooser::kBrowse) app.show_open_dialog();
        else if (i >= 0) app.request_disc(chooser_.discs[size_t(i)].path);
    }

    void render(App& app, Ui& ui) override {
        chooser_.error = app.last_error();
        chooser_.render(ui);
    }

private:
    gt3r::DiscChooser chooser_;
    bool known_ = false;
};

} // namespace

std::unique_ptr<Screen> make_setup_screen() { return std::make_unique<SetupScreen>(); }

} // namespace gt4r
