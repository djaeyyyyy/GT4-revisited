#pragma once

// Gran Turismo 4's suspended races on disk, mirroring the shared engine's race/suspend_saves.h over GT4's GT4SUSP1
// probe (race/suspend_checkpoint.h). Manual ("Suspend & exit") and background (app close / mobile backgrounding) saves
// live in separate slots per disc so a background save never replaces the player's own. A run keeps its id across every
// suspend and resume (GRTX::run_id), so its newest save is offered once and ending/deleting the run clears all of its
// saves. The caller sets WriteMetadata::generation to *store(kind).next_generation() before writing.

#include "gt4r/base/types.h"
#include "race/suspend_saves.h"
#include "race/suspend_store.h"

#include <string>
#include <vector>

namespace gt4r::race::suspend {

using SaveKind = gt3r::race::suspend::SaveKind;
using SlotPaths = gt3r::race::suspend::SlotPaths;
using SlotSource = gt3r::race::suspend::SlotSource;
using FileOps = gt3r::race::suspend::FileOps;
using CheckpointProbe = gt3r::race::suspend::CheckpointProbe;
using CheckpointStore = gt3r::race::suspend::CheckpointStore;

// The files of one slot: `<user data>/suspend/[<disc key>/]race.gt4suspend` or `background.gt4suspend` (with `.bak`
// and `.tmp`). Empty when `user_data_dir` is empty or `disc_key` contains path separators or dot segments.
SlotPaths suspend_slot_paths(const std::string& user_data_dir, const std::string& disc_key, SaveKind kind);

// Formats a run id as GRTX's 16 lowercase hex characters (zero yields "0000000000000000").
std::string format_run_id(u64 run_id);

struct SuspendedRun {
    SaveKind kind = SaveKind::Manual;
    SlotSource source = SlotSource::Main;
    CheckpointProbe probe; // structurally valid: identity, context, and resume (with run_id)
};

class SuspendSaves {
public:
    SuspendSaves(const std::string& user_data_dir, const std::string& disc_key,
                 FileOps ops = gt3r::race::suspend::host_file_ops());

    const CheckpointStore& store(SaveKind kind) const { return kind == SaveKind::Manual ? manual_ : background_; }
    // The races that can be offered, newest first: one per non-zero run id (its newest save; manual wins on a tie).
    std::vector<SuspendedRun> runs() const;
    // Whether the manual slot holds another race than `run_id` (0: any race), which a new manual save would replace.
    bool manual_holds_other(u64 run_id) const;
    // Removes a run's saves (and each slot's backup/temp files). Saves of other runs stay. True when none stayed.
    bool remove_run(u64 run_id) const;
    // After a manual save of the run: its older background save goes.
    void remove_background_of(u64 run_id) const;
    // Changes whenever a file of either save does (presence and mtime), without reading checkpoint bytes.
    std::string stamp() const;

private:
    CheckpointStore manual_, background_;
};

} // namespace gt4r::race::suspend
