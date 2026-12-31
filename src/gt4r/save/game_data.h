#pragma once

// The game data file's payload (docs/formats/save.md "The game data"): the program's Status
// object written as fixed blocks, read back into the menus' GameState. Codes of the car
// database ({u32 row, u32 table}) stand for the cars, courses, wheels and wings the state keeps
// by label; the caller turns them back and forth.

#include "gt4r/menu/game.h"

#include "gt4r/formats/db/specdb.h"

#include <functional>
#include <optional>
#include <string>

namespace gt4r::save {

constexpr size_t kPayloadSize = 0x3A080;
constexpr u32 kPayloadMagic = 0xFF60BAD3;
// Places of the payload the memory card needs.
constexpr size_t kGarageKeyAt = 0x135E4, kGarageSerialAt = 0x135F8;
constexpr size_t kTestGarageShift = 0x40; // (how much later the online public test's payload has the calendar and the garage's list)

struct Codes {
    std::function<u64(u32 table, const std::string& label)> code; // ~0: none
    std::function<std::string(u64 code)> label;                    // "": none
    std::shared_ptr<const campaign::Resolved> campaign{}; // the identity required by this library
};

// The codes of a disc's car database (labels by the table a code names).
Codes database_codes(db::SpecDb& db);

// A new game's payload: what the program's constructors make (the blocks the state does not
// name are taken from here when no saved game was loaded).
Bytes new_game_payload();
// A play list as the options keep it (0x810 bytes; a saved replay's header has the races' music's).
Bytes playlist_block(const menu::GameState::PlayList& list);
// The state as a payload (its header's length and CRC filled in).
Bytes write_game(const menu::GameState& state, const Codes& codes);
// Whether a payload is this program's game data: the magic, the length, the CRC (0x43AA68).
bool valid_game(ByteSpan payload);

// The releases' payloads (docs/formats/save.md "Japan's game data"): the US and European programs' (the layout above) and
// the Japanese program's (SCPS-17001 v1.05, and the Traditional Chinese SCAJ-30007 v1.01's), whose options block is 0x11D8 bytes (0x11C0 here): the screen settings at
// Option +0x1180 and +0x1190 and the slide show's transition time at +0x11A0 (here +0x1184, +0x1194, +0x1180), and the
// blocks after it 0x20 bytes later (a payload of 0x3A0A0). The state is read and written in the layout above and turned
// into the release's at the file.
// The online public test's (SCUS-97436, docs/formats/save.md "The online public test's game data") has a longer profile, car
// record and options block (a payload of 0x3A170).
enum class Layout : u8 { Us = 0, Japan = 1, OnlineTest = 2 }; // also the stable layout IDs in GLCH
Layout layout_of_product(const std::string& product); // "BISCPS-17001", "BISCAJ-30007": Japan; "BASCUS-97436": the online public test; any other the US layout
size_t payload_size(Layout l);
// A payload of the layout above as the release's program writes it (its header's length and CRC filled in).
// `before`: that release's payload the game was read from, whose bytes the layout above has no place for are kept (empty: a new game's).
Bytes to_layout(ByteSpan payload, Layout l, ByteSpan before = {});
// For the online public test, in a payload of the layout above (its header left as it is): a garage row's last word has the car's
// racing number above the order of driving (bits 10 .. 16; 0x7F none): none for a place never used and for a car got since
// the game was read.
void put_racing_numbers(Bytes& payload, const menu::GameState& state);
// A release's payload in the layout above; none when it is not that release's whole game data (valid_game's checks).
std::optional<Bytes> from_layout(ByteSpan payload, Layout l);
// A garage car's record (the layout above's 0x4B8 bytes) as the slots of a garage file of `file_size` bytes hold it, and back:
// the online public test's slots are 0x540 bytes, every other release's kSlotSize. `before`: the record the slot held.
size_t garage_slot(size_t file_size);
size_t garage_slot(Layout l);
size_t garage_file_size(Layout l);
// Before a resume or write, require space for every slot. Older Online saves may have
// a complete retail garage with shorter slots.
bool complete_garage(size_t file_size, Layout l);
Bytes slot_record(const menu::CarRecord& record, size_t slot, ByteSpan before = {});
menu::CarRecord record_of_slot(ByteSpan record);
// The payload into the state. The cars' records other than the one driven are not in it (the
// garage file's slots); their entries keep their "has a record" mark for the caller to fill.
// False (the state untouched) when it is not valid.
bool read_game(ByteSpan payload, menu::GameState& state, const Codes& codes, std::vector<int>* records_wanted = nullptr);

// The state as the release's program writes it, and a release's payload into the state (write_game and read_game through the
// layout, and what only that release's profile keeps). write_release reads `state.release_image`, read_release fills it.
Bytes write_release(const menu::GameState& state, const Codes& codes, Layout l);
bool read_release(ByteSpan payload, menu::GameState& state, const Codes& codes, Layout l, std::vector<int>* records_wanted = nullptr);

} // namespace gt4r::save
