#pragma once

// App-level glue for GT4R mid-race suspend/resume: build/disc/mod identity assembly, per-disc slot access,
// Home "Resume race" screen, title-screen modal prompt, and replacement-shell launch into GT Mode when resuming a
// career-linked checkpoint.

#include "gt4r/app/app.h"
#include "gt4r/race/suspend_checkpoint.h"
#include "gt4r/race/suspend_saves.h"
#include "sim/exact/suspend_chunks.h"

#include <memory>
#include <string>

namespace gt4r {

gt3r::sim::exact::suspend::Identity build_suspend_identity(App& app, u32 tick_hz);
bool check_suspend_identity(App& app, const gt3r::sim::exact::suspend::Identity& saved, std::string* error = nullptr);

race::suspend::SuspendSaves suspend_saves_of(App& app);
bool has_suspended_run(App& app);
void end_suspended_run(App& app, u64 run_id);

// Home's "Resume race" screen (lists valid runs per disc with Resume / Delete and non-technical error feedback).
std::unique_ptr<Screen> make_suspended_screen(App& app);

// Opens the game menus positioned to resume a career-linked checkpoint (implemented in screen_menu_viewer.cpp):
// restores career state transactionally onto Runtime::game() without reloading disk over it, then covers with
// make_suspended_race_screen().
std::unique_ptr<Screen> make_resumed_game_screen(App& app, race::suspend::Checkpoint&& cp);

// Reusable modal prompt drawn over MenuViewer when launching a career-advancing race while a resumable suspended
// race exists.
struct SuspendPrompt {
    enum class Choice { None, Resume, StartAnyway, Cancel };
    bool active = false;
    int selected = 0; // 0 Resume, 1 Start new race (deletes it), 2 Cancel
    std::string title;
    std::string detail;
    u64 run_id = 0;
    mutable gt3r::HitList hits;
    bool released = false;

    void open(const race::suspend::SuspendedRun& run);
    void close() { active = false; }
    Choice update(App& app, const MenuInput& m);
    void render(App& app, Ui& ui) const;
};

} // namespace gt4r
