#pragma once

// Pure, App-free application policy and presentation helpers for GT4R mid-race suspend/resume (codec policy,
// background-capture episode gating, UTF-8 display text conversion, run summary labels, non-technical error wording,
// and launch-context sanity checks). Strict container/chunk validation stays in race/suspend_checkpoint.h; career
// verification stays in race/suspend_career.h.

#include "gt4r/base/types.h"
#include "gt4r/race/suspend_saves.h"
#include "gt4r/sim/suspend_chunks.h"
#include "sim/exact/suspend_container.h"

#include <array>
#include <string>
#include <string_view>

namespace gt3r::text {
class JisTable;
}

namespace gt4r::race::suspend {

enum class ManualCaptureResultAction { StayPaused, ExitWithoutResult };
inline ManualCaptureResultAction manual_capture_result_action(bool checkpoint_written) {
    return checkpoint_written ? ManualCaptureResultAction::ExitWithoutResult : ManualCaptureResultAction::StayPaused;
}
inline const char* manual_capture_menu_item() { return "SUSPEND & EXIT"; }

// Writer codec policy, matching GT3R #766 (zstd-3 for manual/diagnostic, zlib-1 for background/close).
inline gt3r::sim::exact::suspend::Compression manual_compression_codec() {
    return gt3r::sim::exact::suspend::Compression::Zstd;
}
inline int manual_compression_level() { return 3; }
inline gt3r::sim::exact::suspend::Compression background_compression_codec() {
    return gt3r::sim::exact::suspend::Compression::Zlib;
}
inline int background_compression_level() { return 1; }

struct BackgroundCaptureFacts {
    bool eligible = false;        // RaceScreen::suspend_capture_eligible()
    bool exit_transition = false; // leaving the race explicitly
    bool writing = false;         // a capture is already running
};

// One best-effort capture attempt per backgrounding episode, consulted on both WILL and DID enter background and reset
// on foreground. An ineligible check does not consume the episode; a started attempt does, even if writing fails.
struct BackgroundSuspendEpisode {
    bool attempted = false;
    bool take_capture(const BackgroundCaptureFacts& f) {
        if (attempted || f.writing || f.exit_transition || !f.eligible) return false;
        attempted = true;
        return true;
    }
    void foreground() { attempted = false; }
};

// Converts game-encoded text (ASCII, ISO-8859-N escapes, EUC-JP) to valid UTF-8 for GRTX display strings.
// Unmapped or truncated sequences deterministically become U+FFFD.
std::string suspend_display_text(std::string_view game_text, const gt3r::text::JisTable* jis = nullptr);

// Formats a tick count at `hz` (50 or 60) as "M:SS" or "H:MM:SS".
std::string elapsed_text(u64 steps, u32 hz);
// Formats a UTC Unix timestamp as "YYYY-MM-DD HH:MM" (empty if 0).
std::string clock_text_u64(u64 unix_seconds);
// Decodes a 64-char hex SHA-256 string into 32 bytes (zero-filled on short/invalid tail).
std::array<u8, 32> sha256_array(const std::string& hex);
// Parses a 16-hex-char run_id (0 on malformed or empty input).
u64 parse_run_id_hex(std::string_view hex);

// Short human-readable summary lines for the Home "Resume race" page and title discovery button.
std::string run_title(const SuspendedRun& run);
std::string run_detail(const SuspendedRun& run);

// Non-technical player-facing error copy for suspend/resume failures.
enum class FailureKind {
    SaveWriteFailed,
    SaveDiskFull,
    UnsupportedMode,
    CareerMovedOn,
    SaveMissing,
    IncompatibleBuild,
    IncompatibleDisc,
    IncompatibleMods,
    CorruptCheckpoint,
    RestoreFailed,
};
const char* failure_message(FailureKind kind);

// Validates that a parsed GLCH sequence is supported for live resume and agrees with the checkpoint context's car
// count / course / race fields. Returns false and fills `error` with a non-technical message on mismatch.
bool valid_launch_context(const gt3r::sim::exact::suspend::Context& context, const sim::suspend::LaunchShell& launch,
                          std::string* error = nullptr);

} // namespace gt4r::race::suspend
