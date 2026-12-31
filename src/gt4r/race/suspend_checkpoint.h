#pragma once

// A Gran Turismo 4 suspend checkpoint as a whole: the GT4SUSP1 container's chunks assembled, validated and read back
// (docs/formats/suspend.md). This is the format layer: it assembles and strictly parses the container and its chunks,
// checks their consistency (the identity, the context's race hash against the snapshot's, the canonical record's frame
// count against the tick), and hands the caller the decoded parts. Building a live race from them — the canonical
// reconstruction, the snapshot's install, the hash verification — is the race layer's (app/race_world.cpp).
//
// The container mechanics (compression, CRCs, directory, caps) are the shared engine's; the probe is Gran Turismo 4's
// own because the fast summary sits in GT4's GLCH.

#include "gt4r/base/types.h"
#include "gt4r/sim/suspend_chunks.h"
#include "gt4r/sim/suspend_snapshot.h"
#include "race/suspend_store.h"
#include "sim/exact/suspend_container.h"

#include <optional>
#include <string>

namespace gt4r::race::suspend {

namespace xs = gt3r::sim::exact::suspend;

// What a capture writes beside the race's own bytes. `creation_reason`: 1 a manual suspend, 2 a background (app
// close / mobile) capture, 3 a diagnostic. `run_id` groups the captures of one run (a replacement supersedes, never
// adds). The display text is the slot's line for the resume menu, valid UTF-8.
struct WriteMetadata {
    xs::Identity identity; // the execution environment's (app/race_world.cpp fills it: versions, platform, data fingerprints)
    u32 creation_reason = 1;
    u32 feature_flags = 0; // GSNP feature flags (sim::suspend::kFeature*)
    u64 generation = 0;   // the slot store's (suspend_saves.cpp)
    u64 step_count = 0;   // the canonical prefix's steps at the capture
    std::string run_id;   // the run's own id (a fresh race's random draw at its launch)
    std::string display;  // GRTX: what the resume menu shows
    Bytes best_run, ghost; // the visit's best run / ghost as they stand (empty: none)
    std::optional<xs::PaintMetadata> paint; // GPNT (absent: none in v1)
    sim::suspend::LaunchShell launch;
};

// The checkpoint's parts, decoded and validated. `record` is GRCP's payload (the WorldRecord encoding,
// app/world_record.h), unparsed here: the race layer owns it.
struct Checkpoint {
    xs::Identity identity;
    xs::Context context;
    xs::ResumeMetadata resume;
    std::optional<xs::PaintMetadata> paint;
    sim::suspend::LaunchShell launch;
    Bytes record; // GRCP
    sim::suspend::SnapshotPackage snapshot;
    Bytes best_run, ghost;
    std::string display;
    std::string run_id;
};

// Assembles the container from the parts. Validates what must agree before the write is worth anything: the
// record is not empty, the snapshot's tick is the prefix's step count, the creation reason, run id and tick rate,
// GBRN and GGHO against the launch shell (GLCH), the feature flags known. The context and the snapshot carry one race
// hash. `compression_level` by the caller (manual zstd-3, background zlib-1: docs/formats/suspend.md).
Bytes write_checkpoint(const sim::suspend::RaceSnapshot& snapshot_state, u64 checkpoint_tick, ByteSpan record,
                       const WriteMetadata& meta, int compression_level, xs::Compression compression);
// An encoded record passed by value can go straight into GRCP.
Bytes write_checkpoint(const sim::suspend::RaceSnapshot& snapshot_state, u64 checkpoint_tick, Bytes record,
                       const WriteMetadata& meta, int compression_level, xs::Compression compression);

// Strictly parses and validates a checkpoint file. Throws FormatError on any corruption or inconsistency. Does not
// build a race; that is the restore path's (app/race_world.cpp), which verifies the snapshot against the canonical prefix's hash.
Checkpoint parse_checkpoint(ByteSpan file);

// The probe for the slot store (race/suspend_saves.cpp): the summary a directory scan needs without decompressing the
// large chunks — identity, context, resume metadata, the display line and the launch's mode facts from GLCH.
// An older launch may have a checked display summary (resume) with state Invalid. Never restore from that summary.
gt3r::race::suspend::CheckpointProbe probe_checkpoint(ByteSpan file);

// Reads only GLCH from a checkpoint container without inflating GRCP/GSNP/GBRN/GGHO (nullopt on any error).
std::optional<sim::suspend::LaunchShell> read_launch_shell(ByteSpan file);

} // namespace gt4r::race::suspend
