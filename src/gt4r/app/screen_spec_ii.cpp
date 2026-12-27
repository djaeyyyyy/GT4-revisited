// The full Spec II acknowledgment appears once per profile.

#include "gt4r/app/app.h"
#include "gt4r/app/page.h"

#include "app/ui.h"

#include <memory>
#include <string>

namespace gt4r {

namespace {

constexpr char kAgreed[] = "agreed";
constexpr const char* kNotice[] = {
    "Gran Turismo 4 Spec II was originally created by TheAdmiester and the Spec II Mod contributors.",
    "Spec II in GT4 Revisited is an independent implementation of the game, not an emulator. "
    "It runs an adaptation of the original mod, not the original code on the disc.",
    "If you encounter a bug while playing Spec II in GT4 Revisited, please report it to matt-pulsipher/GT4-Revisited on GitHub. "
    "Please do not send these reports to TheAdmiester or the Spec II maintainers.",
    "Your Spec II saves, replays and photos are kept separate from your other GT4 games.",
};

class SpecIINotice : public Screen {
public:
    bool landscape_ui() const override { return true; }
    bool menu_input_any_device() const override { return true; }

    void update(App& app, double dt) override {
        if (!shown_) return; // The input that selected the disc must not also agree.
        bool agree = app.menu().pressed(PadButton::Cross);
        scroll_.tick(dt);
        if (int d = app.menu().vertical()) scroll_.jump(scroll_.offset() + 28 * float(d));
        for (const auto& a : app.pointer()) {
            if (scroll_.input(a)) continue;
            if (a.kind == gt3r::MenuAction::Kind::Click && button_.contains(a.x, a.y)) agree = true;
        }
        if (!agree) return;
        app.config().set("game", "spec_ii_notice", kAgreed);
        app.save_config();
        app.pop();
    }

    void render(App&, Ui& ui) override {
        using namespace gt3r;
        menu_header(ui, "Gran Turismo 4 Spec II", "");
        UiRect body = menu_body(ui);
        body = inset(body, std::max(10.0f, (body.w - 760) / 2));
        button_ = {body.right() - 150, body.bottom() - 48, 150, 48};
        body.h -= 48;
        const float pitch = 19;
        std::vector<std::string> lines;
        for (const char* paragraph : kNotice) {
            const auto text = Ui::wrap(paragraph, (body.w - 32) * Ui::kBodyEm / 16);
            lines.insert(lines.end(), text.begin(), text.end());
            lines.emplace_back();
        }
        scroll_.layout(body, 20 + (float(lines.size()) - 1) * pitch, pitch);
        {
            MenuClip clip(ui, body);
            float y = body.y + 10 - scroll_.offset();
            for (const auto& line : lines) {
                ui.label({body.x + 12, y, body.w - 32, pitch}, line, 16, ui.palette().ink);
                y += pitch;
            }
            scroll_.draw(ui);
        }
        menu_button(ui, button_, "I agree", true);
        ui.footer(scroll_.limit() > 0 ? "{Up/Down} Scroll   {Cross} I agree" : "{Cross} I agree");
        shown_ = true;
    }

private:
    bool shown_ = false;
    gt3r::UiRect button_{};
    gt3r::MenuScroll scroll_;
};

} // namespace

// Over the first screen of Spec II, once (scripted runs: GT4R_DISC_NOTICE=1 alone).
void App::show_disc_notice() {
    const char* asked = SDL_getenv("GT4R_DISC_NOTICE");
    if (scripted_ && !(asked && *asked == '1')) return;
    if (!disc_ || disc_->info().mod != DiscMod::SpecII) return;
    // Earlier builds recorded "seen" for an informational page without this acknowledgment.
    if (config_.get("game", "spec_ii_notice") != kAgreed) push(std::make_unique<SpecIINotice>());
}

} // namespace gt4r
