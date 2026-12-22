#pragma once

// GT Mode career contract for GT4R suspend/resume (GLCH career fields, docs/formats/suspend.md):
// - Layout-normalized canonical SHA-256 projection (both Layout::Us and Layout::Japan normalize to 0x3A080 Layout::Us
//   before hashing) covering career progress, money (from garage header), garage slot identity + the suspended race's
//   own garage_slot CarRecord, race_units + matching mod_race_units entry, license/machine records, non-zero B-spec
//   course marks, and championship state.
// - Arcade-only state is excluded (available cars/courses, favorites, presents, used-car week/sold, options/controllers/
//   LAN/network/menu context, garage_serial, other garage cars' records/odometers, and course_record arcade rankings).
// - Transactional capture/restore: capture proves the scoped delta reconstructs the live career hash from disk base;
//   restore validates disk base hash, applies the delta onto a temporary GameState, proves the capture-time live hash,
//   and only then swaps into `live` (retaining arcade-only progress from the current disk save).

#include "gt4r/base/types.h"
#include "gt4r/menu/game.h"
#include "gt4r/save/game_data.h"
#include "gt4r/save/memory_card.h"
#include "gt4r/sim/suspend_chunks.h"

#include <array>
#include <optional>
#include <string>

namespace gt4r::race::suspend {

// True for GT Mode sequences (everything resumable except non-garage arcade single_race/time_trial and empty debug runs).
bool is_gt_mode_sequence(const std::string& sequence);

// True when launching `r` ties the suspended race to the saved career: any GT Mode sequence, or an arcade race driven
// in a garage car (`r.garage_slot >= 0`).
bool career_launch(const menu::RaceRequest& r);

// True when running `r` would advance the career past the suspended race (any GT Mode launch, or an arcade race in
// the suspended race's own garage car). Always false when `!launch.career_linked`.
bool moves_career_on(const sim::suspend::LaunchShell& launch, const menu::RaceRequest& r);

// Canonical SHA-256 over the scoped career projection of a normalized Layout::Us (0x3A080) payload plus garage money,
// the suspended race's garage_slot CarRecord (when `garage_slot >= 0`), and its matching mod_race_units entry.
// Throws FormatError if `normalized_payload` is not valid Layout::Us game data.
std::array<u8, 32> career_sha256(ByteSpan normalized_payload, s64 money, int garage_slot,
                                 const std::optional<menu::CarRecord>& garage_record, const std::string& mod_race_code,
                                 std::optional<u32> mod_race_unit);

// Populates LaunchShell's championship, RaceSession, and B-spec starting snapshot fields from `live`.
void fill_career_launch_fields(sim::suspend::LaunchShell& launch, const menu::GameState& live, const save::Codes& codes);

// Fills `launch`'s career hashes, delta, and shell fields for capture. For non-career launches clears career state and
// returns true. For career launches refuses missing/no-save cards, Prologue/invalid saves, mismatched garage_key, or
// any unsaved divergence outside the scoped delta (leaving `error` populated).
bool fill_career_capture(sim::suspend::LaunchShell& launch, const menu::RaceRequest& request, const save::GameSave& save,
                         const menu::GameState& live, const save::Codes& codes, std::string* error = nullptr);

// True when the suspended race can still resume against `save` (always true for non-career checkpoints; ignores
// arcade-only changes made since the suspend).
bool career_unchanged(const sim::suspend::LaunchShell& launch, const save::GameSave& save, const save::Codes& codes,
                      std::string* error = nullptr);

// Validates `save` against `launch.base_career_sha256`, reconstructs the capture-time career state onto a temporary
// GameState (retaining current arcade-only state from disk), proves `launch.capture_live_career_sha256`, and only then
// replaces `live`.
bool restore_career(const sim::suspend::LaunchShell& launch, const save::GameSave& save, const save::Codes& codes,
                    menu::GameState& live, std::string* error = nullptr);

// Test-visible strict delta codec (magic "GT4CDLT1", version 1). Applies scoped career changes onto `state`; throws
// FormatError on malformed, truncated, out-of-range, or unknown-tag delta bytes.
void apply_career_delta(menu::GameState& state, ByteSpan delta);

} // namespace gt4r::race::suspend
