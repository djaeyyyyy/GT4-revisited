#pragma once

// The game without a memory card to be missing: saves are folders of the data folder (save/save_library.h), so the scripts'
// questions and warnings about a card are answered here, before their page is opened; what a page must say about a card is said
// about the save; a write that really fails is told once, with its folder; and the game being played is saved by itself
// (docs/formats/save.md "Without a card"). Not with RuntimeConfig::console_card, which has a console's card and its dialogs.

#include "gt4r/menu/runtime.h"
#include "gt4r/save/memory_card.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gt4r::menu {

// What the common confirm dialog answers without being shown, or what it says instead.
struct GameNatives;

struct CardAnswer {
    int answer = 0;
    std::string shown; // "" : not shown; else this, as a notice with OK, and then `answer`
};
// For a message as a script made it (its text's template of the disc, whatever the numbers in it). None: the dialog as it is.
std::optional<CardAnswer> card_answer(Runtime& rt, const std::string& message);
// The disc's texts the answers are keyed on: a page's module ("BootProject::CheckRoot", "MemoryCard") and a message's key.
std::vector<std::pair<std::string, std::string>> card_answer_keys();
// Whether `text` is `pattern` with its %d and %s filled in.
bool matches_template(const std::string& text, const std::string& pattern);

// The texts of a project that speak of a card, in our words (the English ones; another language keeps its own).
void reword_card_texts(Project& project, const std::string& language);

// Our notices in the game's own dialog, in the menus' language (the original speaks of a memory card there); {} is the save's
// folder. English for a language without words.
enum class SaveNotice { NoGame, NoOtherGame, SaveFailed, LoadFailed };
std::string save_notice(SaveNotice what, const std::string& language, const std::string& folder = {});

// Saving by itself: when the game has changed since it was last saved or loaded (the options' autosave on). Called where no
// script is running: Prologue's pages as they change; Gran Turismo 4 when the player leaves the game or the app (its scripts
// save it where the program does).
// `tell_failure` false: the caller tells it. False: a save was due and failed.
bool autosave(Runtime& rt, bool tell_failure = true);
// Save a passed GT4 test with the map as the resume point. Keep the current test open for retries.
void autosave_license(Runtime& rt);
// The mark of the game as a save would write it: what tells autosave whether it has changed since (set when it is saved or
// loaded).
u32 game_print(GameNatives& n);
// The game being played read from its folder, as the boot does (Prologue, whose boot's project is not run). False: none there,
// or not readable (told once).
bool load_saved_game(Runtime& rt);
// The game saved now; "" or why not.
std::string save_game_now(Runtime& rt);

// The active save slot and code mapping (nullopt without a save folder / with console_card).
struct ActiveSaveHandle {
    std::shared_ptr<save::GameSave> save;
    save::Codes codes;
    std::string card_id; // relative to the runtime data folder, e.g. "games/0002"
};
// With a card ID, look up the named game in this library without changing which game is active.
std::optional<ActiveSaveHandle> active_save_handle(Runtime& rt, const std::string& card_id = {});

} // namespace gt4r::menu
