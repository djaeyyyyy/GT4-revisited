#include "gt4r/app/suspend_resume.h"

#include "base/build_info.h"
#include "base/log.h"
#include "gt4r/app/page.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/race/suspend_ux.h"
#include "gt4r_version.h"
#include "vfs/mod_manifest.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <ctime>

namespace gt4r {

namespace {

namespace rs = race::suspend;
namespace xs = gt3r::sim::exact::suspend;

u64 fnv1a_mix(u64 h, std::string_view s) {
    for (unsigned char c : s) h = (h ^ c) * 1099511628211ull;
    return h;
}

std::string region_code_of(const std::string& r) { return r; }

void fill_disc_digest(std::array<u8, 8>& out, const std::string& hex) {
    for (size_t i = 0; i < out.size(); ++i) {
        const size_t at = i * 2;
        if (at + 1 >= hex.size()) break;
        auto nib = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        const int hi = nib(hex[at]), lo = nib(hex[at + 1]);
        if (hi < 0 || lo < 0) return;
        out[i] = u8(hi * 16 + lo);
    }
}

class SuspendedScreen : public Screen {
public:
    explicit SuspendedScreen(App& app) { refresh(app, true); }

    bool menu_input_any_device() const override { return true; }

    void update(App& app, double) override {
        refresh(app, false);
        const MenuInput& m = app.menu();
        if (m.pressed(PadButton::Triangle)) {
            if (confirm_delete_) confirm_delete_ = false;
            else app.pop();
            return;
        }
        if (runs_.empty()) return;
        const int prev = sel_;
        sel_ = std::clamp(sel_ + m.vertical(), 0, int(runs_.size()) - 1);
        if (sel_ != prev) confirm_delete_ = false, error_.clear();

        if (m.horizontal() != 0 && !confirm_delete_) action_ = action_ == 0 ? 1 : 0;

        bool activate = m.pressed(PadButton::Cross);
        for (const RowPointer::Hit& h : mouse_.read(app)) {
            if (h.row >= 0 && h.row < int(runs_.size())) {
                if (sel_ != h.row) confirm_delete_ = false, error_.clear();
                sel_ = h.row;
                if (h.click) activate = true;
            }
        }
        if (!activate) return;
        const rs::SuspendedRun& run = runs_[size_t(sel_)];
        const u64 run_id = run.probe.resume ? run.probe.resume->run_id : 0;
        if (action_ == 1 || confirm_delete_) {
            if (!confirm_delete_) {
                confirm_delete_ = true;
                return;
            }
            confirm_delete_ = false;
            suspend_saves_of(app).remove_run(run_id);
            error_.clear();
            refresh(app, true);
            return;
        }
        resume_selected(app, run);
    }

    void render(App& app, Ui& ui) override {
        page_header(app, ui, "RESUME RACE", GT4R_VERSION);
        mouse_.begin();
        if (runs_.empty()) {
            ui.text_center(140, "No suspended races.", colors::kText);
            ui.text_center(160, "Pause a race and choose Exit, then SUSPEND & EXIT.", colors::kDim);
            ui.footer("{Triangle}: back");
            return;
        }
        const float row_h = 38.0f;
        for (size_t i = 0; i < runs_.size(); ++i) {
            const float y = 52.0f + float(i) * row_h;
            const bool on = int(i) == sel_;
            ui.fill_round(20, y, 360, row_h - 4, 4, on ? colors::kHighlight : colors::kPanel);
            ui.text(30, y + 6, Ui::elide(rs::run_title(runs_[i]), 340), on ? colors::kText : colors::kDim);
            ui.text(30, y + 20, Ui::elide(rs::run_detail(runs_[i]), 340), colors::kDim);
        }
        mouse_.rows(0, 0, int(runs_.size()), 20, 52, 360, row_h);

        const rs::SuspendedRun& cur = runs_[size_t(sel_)];
        const float rx = 400.0f;
        float y = 58.0f;
        ui.text(rx, y, Ui::elide(rs::run_title(cur), 216), colors::kAccent);
        y += 18.0f;
        for (const std::string& line : Ui::wrap(rs::run_detail(cur), 216)) {
            ui.text(rx, y, line, colors::kDim);
            y += 12.0f;
        }
        y += 12.0f;
        const gt3r::UiRect b_resume{rx, y, 98, 22};
        const gt3r::UiRect b_delete{rx + 108, y, 108, 22};
        ui.button(b_resume, "Resume", action_ == 0 && !confirm_delete_, false, action_ == 0 && !confirm_delete_);
        ui.button(b_delete, confirm_delete_ ? "Confirm delete" : "Delete", action_ == 1 || confirm_delete_, false,
                  action_ == 1 || confirm_delete_);
        y += 34.0f;
        if (!error_.empty()) {
            for (const std::string& line : Ui::wrap(error_, 216)) {
                ui.text(rx, y, line, colors::kBad);
                y += 12.0f;
            }
        }
        ui.footer("{Up/Down}: select  {Left/Right}: action  {Cross}: confirm  {Triangle}: back");
    }

private:
    void refresh(App& app, bool force) {
        const rs::SuspendSaves saves = suspend_saves_of(app);
        const std::string now = saves.stamp();
        if (!force && now == stamp_) return;
        stamp_ = now;
        runs_ = saves.runs();
        sel_ = runs_.empty() ? 0 : std::clamp(sel_, 0, int(runs_.size()) - 1);
    }

    void resume_selected(App& app, const rs::SuspendedRun& run) {
        error_.clear();
        if (!app.disc() || app.disc()->info().game == Game::Prologue) {
            error_ = rs::failure_message(rs::FailureKind::UnsupportedMode);
            return;
        }
        const rs::SuspendSaves saves = suspend_saves_of(app);
        std::string io_err;
        const std::optional<gt3r::race::suspend::RecoveredCheckpoint> rec = saves.store(run.kind).read(&io_err);
        if (!rec) {
            LOG_WARN("Resume: read failed: %s", io_err.c_str());
            error_ = rs::failure_message(rs::FailureKind::CorruptCheckpoint);
            return;
        }
        rs::Checkpoint cp;
        try {
            cp = rs::parse_checkpoint(rec->bytes);
        } catch (const std::exception& e) {
            LOG_WARN("Resume: parse failed: %s", e.what());
            error_ = rs::failure_message(rs::FailureKind::CorruptCheckpoint);
            return;
        }
        if (!check_suspend_identity(app, cp.identity, &error_)) return;
        if (!rs::valid_launch_context(cp.context, cp.launch, &error_)) return;

        if (cp.launch.career_linked) {
            app.push(make_resumed_game_screen(app, std::move(cp)));
            return;
        }
        try {
            std::unique_ptr<Screen> race = make_suspended_race_screen(app, std::move(cp));
            if (!race) {
                error_ = rs::failure_message(rs::FailureKind::RestoreFailed);
                return;
            }
            app.push(std::move(race));
        } catch (const std::exception& e) {
            LOG_WARN("Resume: failed to build race: %s", e.what());
            error_ = rs::failure_message(rs::FailureKind::RestoreFailed);
        }
    }

    std::vector<rs::SuspendedRun> runs_;
    std::string stamp_;
    int sel_ = 0;
    int action_ = 0;
    bool confirm_delete_ = false;
    std::string error_;
    RowPointer mouse_;
};

} // namespace

xs::Identity build_suspend_identity(App& app, u32 tick_hz) {
    xs::Identity id;
    const gt3r::BuildInfo& bi = gt3r::build_info();
    id.app_version = GT4R_VERSION;
    id.git_commit = bi.source.revision;
    id.git_dirty = bi.source.state == gt3r::TreeState::Clean ? 0 : bi.source.state == gt3r::TreeState::Modified ? 1 : 2;
    id.platform = bi.platform.empty() ? std::string(SDL_GetPlatform()) : bi.platform;
    id.created_unix_seconds = u64(std::time(nullptr));
    id.tick_hz = tick_hz;
    if (const Disc* disc = app.disc()) {
        const DiscInfo& d = disc->info();
        id.disc_key = d.key;
        fill_disc_digest(id.disc_digest, d.digest);
        id.disc_serial = d.serial;
        id.disc_version = d.version;
        id.video_mode = d.video.find("PAL") != std::string::npos ? 2 : d.video.find("NTSC") != std::string::npos ? 1 : 0;
        id.region_key = region_code_of(d.region);
        id.disc_modified = d.modified;
        id.program_fingerprint = fnv1a_mix(14695981039346656037ull, d.serial + ":" + d.version + ":" + d.digest);
    }
    if (const gt3r::Vfs* vfs = app.vfs()) {
        const gt3r::vfs::StructuralModManifest manifest = gt3r::vfs::structural_mod_manifest(vfs->mods());
        id.mod_manifest_kind = gt3r::vfs::StructuralModManifest::kKind;
        id.mod_manifest_sha256 = rs::sha256_array(manifest.sha256);
        for (const gt3r::vfs::StructuralModManifestEntry& m : manifest.active)
            id.mods.push_back({m.id, m.version, m.priority});
    }
    return id;
}

bool check_suspend_identity(App& app, const xs::Identity& saved, std::string* error) {
    const xs::Identity cur = build_suspend_identity(app, saved.tick_hz);
    if (saved.app_version != cur.app_version ||
        (!saved.git_commit.empty() && !cur.git_commit.empty() && saved.git_commit != cur.git_commit)) {
        if (error) *error = rs::failure_message(rs::FailureKind::IncompatibleBuild);
        return false;
    }
    if (saved.disc_key != cur.disc_key || saved.disc_digest != cur.disc_digest) {
        if (error) *error = rs::failure_message(rs::FailureKind::IncompatibleDisc);
        return false;
    }
    if (saved.mod_manifest_sha256 != cur.mod_manifest_sha256) {
        if (error) *error = rs::failure_message(rs::FailureKind::IncompatibleMods);
        return false;
    }
    return true;
}

rs::SuspendSaves suspend_saves_of(App& app) {
    return rs::SuspendSaves(app.data_dir(), app.disc() ? app.disc()->info().key : std::string());
}

bool has_suspended_run(App& app) { return !suspend_saves_of(app).runs().empty(); }

void end_suspended_run(App& app, u64 run_id) {
    if (run_id != 0) suspend_saves_of(app).remove_run(run_id);
}

std::unique_ptr<Screen> make_suspended_screen(App& app) { return std::make_unique<SuspendedScreen>(app); }

void SuspendPrompt::open(const rs::SuspendedRun& run) {
    active = true;
    selected = 0;
    title = rs::run_title(run);
    detail = rs::run_detail(run);
    run_id = run.probe.resume ? run.probe.resume->run_id : 0;
}

SuspendPrompt::Choice SuspendPrompt::update(App& app, const MenuInput& m) {
    if (!active) return Choice::None;
    if (m.pressed(PadButton::Triangle)) {
        active = false;
        return Choice::Cancel;
    }
    selected = std::clamp(selected + m.vertical(), 0, 2);
    bool press = m.pressed(PadButton::Cross);
    const float px = (ui_w - 320.0f) * 0.5f;
    for (const gt3r::PointerInput::Action& a : app.pointer()) {
        if (a.kind != gt3r::PointerInput::Action::Kind::Click) continue;
        for (int i = 0; i < 3; ++i) {
            const gt3r::UiRect r{px + 20.0f, 178.0f + float(i) * 26.0f, 280.0f, 22.0f};
            if (r.contains(a.x, a.y)) {
                selected = i;
                press = true;
            }
        }
    }
    if (!press) return Choice::None;
    active = false;
    return selected == 0 ? Choice::Resume : selected == 1 ? Choice::StartAnyway : Choice::Cancel;
}

void SuspendPrompt::render(App&, Ui& ui) const {
    if (!active) return;
    ui_w = ui.width();
    ui.fill(0, 0, ui.width(), Ui::kHeight, Color{0, 0, 0, 180});
    const float pw = 320, ph = 162, px = (ui.width() - pw) * 0.5f, py = 104;
    ui.fill_round(px, py, pw, ph, 6, colors::kPanel);
    ui.frame_round(px, py, pw, ph, 6, 1, Color{255, 255, 255, 60});
    ui.text_center_in(px, pw, py + 12, "You have a suspended race", colors::kAccent);
    ui.text_center_in(px + 10, pw - 20, py + 30, Ui::elide(title, pw - 20), colors::kText);
    ui.text_center_in(px + 10, pw - 20, py + 44, Ui::elide(detail, pw - 20), colors::kDim);
    ui.text_center_in(px + 10, pw - 20, py + 58, "Starting a new race deletes it.", colors::kDim);
    const char* labels[3] = {"Resume", "Start new race", "Cancel"};
    for (int i = 0; i < 3; ++i) {
        const gt3r::UiRect r{px + 20, py + 74 + float(i) * 26, pw - 40, 22};
        ui.button(r, labels[i], selected == i, false, selected == i);
    }
}

} // namespace gt4r
