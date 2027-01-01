#pragma once

// The saved game on a memory card, kept as the card's folder under the data folder
// (docs/formats/save.md): <card>/BASCUS-97328GAMEDATA/ with the game data file of the same
// name, the garage file, icon.sys and icon0.ico, each as the game writes it, so a folder taken
// from a real card reads here and the other way round. Prologue's folder (BISCPS-15055GAMEDATA)
// holds its game data file, icon.sys and icon0.ico.

#include "gt4r/save/codec.h"
#include "gt4r/save/game_data.h"

#include <functional>
#include <optional>
#include <string>

namespace gt4r::save {

// Whether a card product ("BISCPS-15055", or without its region's letters) is Gran Turismo 4 Prologue's (Japan SCPS-15055,
// Asia SCAJ-20066, Europe SCES-52438, Korea SCKA-20022), whose save is its own payload; the Japanese Gran Turismo 4's BISCPS-17001 is not.
bool is_prologue_product(const std::string& product);
// Whether a game data file of the Japanese Gran Turismo 4 (BISCPS-17001) is in Prologue's format: builds before the
// release's own layout (save/game_data.h Layout) wrote it so, with the profile's name and no garage file. It holds
// nothing else of the game: GameSave reads the name and writes the release's save in its place at the next save.
bool is_earlier_japan_save(const std::string& product, ByteSpan file);

// The card manager's results (0x1CBF40): what the scripts compare.
enum class Result { Ok, DeviceError, InvalidFile, FileNotFound, DifferentMemoryCard, NoCard, NoOperation };
const char* result_name(Result r);

// Companion records shared by in-game saves and the folder editor.
std::string mod_records(const menu::GameState& state, const Codes& codes);
bool restore_mod_records(menu::GameState& state, const Codes& codes, const std::string& data);

class GameSave {
public:
    using Reader = std::function<std::optional<Bytes>(const std::string& path)>;
    // `card`: the card's folder ("" : no card). `disc`: the disc's files (the icons).
    GameSave(std::string card, Codes codes, Reader disc = {}, std::string product = "BASCUS-97328");

    bool connected() const { return !card_.empty(); }
    const std::string& folder() const { return folder_; } // the save's folder, with its slash
    const std::string& card() const { return card_; }     // the card's
    // 0 the game's data is there, 1 not, -1 the card cannot be read (the program's isExist).
    int exists() const;
    // KB the save uses on the card (readSize), -1 none; KB a new one needs (the file's `size`).
    int used_kb() const;
    int needed_kb() const;
    // saveNew: a new garage key, the garage file, the game data, the icons. `title`: the
    // save's second line in icon.sys.
    Result save_new(menu::GameState& s, const std::string& title);
    // save: the garage header (money, serials) and the game data; the cars' records to their
    // slots.
    Result save(menu::GameState& s);
    // load: the game data into the state, the garage header (money) and the cars' records.
    Result load(menu::GameState& s);
    // load without decoding the garage file's car slots, for a list of saves: the same result and the same state, but only the
    // car driven has its record. (A slot that does not decode never refuses a load, so the result does not need them. It does
    // refuse a campaign's, whose slots are all decoded here too.)
    Result load_summary(menu::GameState& s);
    // The game data alone (loadInstance): into `into`, without the garage file.
    Result load_instance(menu::GameState& into) const;
    Result remove();
    // The game data a save of the state would hold, unscrambled (in the release's layout).
    Bytes payload(const menu::GameState& s) const;
    Layout layout() const { return layout_; }
    // Read a complete career and remember its garage stamp. Refuse a missing or unreadable parked car record
    // before the resumed race can overwrite the save. The state includes the canonical payload in saved_image.
    Result load_for_resume(menu::GameState& into);
    std::optional<Bytes> read_normalized_game() const; // canonical Layout::Us (0x3A080); nullopt if missing/invalid/Prologue
    std::optional<menu::CarRecord> read_garage_record(int slot, u32 garage_key) const;

private:
    std::string card_, folder_, name_;
    // Gran Turismo 4 Prologue's save ("BI" product): its own payload (save/prologue_data.h) as
    // the file, no garage file, its disc's icon.
    bool prologue_ = false;
    Layout layout_ = Layout::Us; // the release's game data (game_data.h)
    Coding coding_ = Coding::Retail; // the release's generator (codec.h)
    Codes codes_;
    Reader disc_;
    u32 stamp_ = 0; // the garage header's stamp last seen (0: none yet)

    enum class Load { Full, Summary, Resume };
    Result load_game(menu::GameState& into, Load what);
    std::optional<Bytes> read(const std::string& file) const;
    // The mods' events' records (GameState::mod_race_units) and a kept championship's extra data: a text file beside the
    // save's folder on the card ("<folder>.modevents"), outside it so the folder stays as the game writes it; with the save's
    // garage key, read back only into the game of that key. A kept championship of more than six entrants writes its label
    // (`@entrants`) and entrants 6..N (`@entrant`: index, code, paint, points); its entrants' liveries are `@livery` lines.
    // @garage_livery binds the ID to the save serial, slot, car code, purchase day and factory finish.
    std::string mod_records_file() const;
    // The mods' courses' records (GameState::course_record past the save's 128 units), in the same way: "<folder>.modcourses".
    std::string mod_courses_file() const;
    void write_mod_courses(const menu::GameState& s) const;
    void read_mod_courses(menu::GameState& s) const;
    bool restore_records(menu::GameState& s, ByteSpan game, ByteSpan garage) const;
    Result save_files(menu::GameState& s, Bytes garage);
    std::string icon_path() const; // the disc's icon for the save
    Result save_prologue(menu::GameState& s, const std::string* title); // a new save with a title, else written over
    bool write(const std::string& file, ByteSpan data) const;
    Result update_header(const menu::GameState& s, u32 serial, Bytes& garage, u32& stamp) const;
    // The Japanese release's data file in Prologue's format (is_earlier_japan_save), with no garage file.
    bool earlier_japan() const;
};

} // namespace gt4r::save
