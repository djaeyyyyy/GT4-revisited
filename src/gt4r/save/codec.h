#pragma once

// How Gran Turismo 4 scrambles its saved game's files on a memory card (docs/formats/save.md
// "Scrambling"): the game data file (an 8-byte head, a body enciphered with a Mersenne Twister
// and a small generator, two 4-byte swaps), the garage file's header (byte masks and a bit
// shuffle) and its car slots. No compression, no library cipher.

#include "gt4r/base/types.h"

#include <array>
#include <optional>
#include <string>

namespace gt4r::save {

// The standard reflected CRC-32 (polynomial 0xEDB88320, start and end inverted).
u32 crc32(ByteSpan data);

// How the program's float products (the shuffles' draws times a count, a file's head swaps) are made: on the console's EE
// multiplier (what is written), or as the exact product chopped, as an emulator without the EE's multiplier makes them
// (tried when reading, after the console's way fails a file's check).
enum class Product : u8 { Console, Exact };

// A 32-bit draw as the program's float in [0, 1) times n, whole: the top 24 significant bits
// of the draw over 2^32 (single precision, toward zero), times n on the EE's multiplier (the
// chopped product or, now and then, one below it), then truncated.
u32 draw_below(u32 draw, u32 n, Product how = Product::Console);

// MT19937, 32 bit, seeded as the standard init_genrand.
class Mt19937 {
public:
    explicit Mt19937(u32 seed);
    u32 next();
    // The next draw as a number below n (draw_below).
    u32 below(u32 n, Product how = Product::Console);

private:
    std::array<u32, 624> mt_{};
    u32 at_ = 624;
};

// Which release's small generator a file is coded with. Reading takes either (a file's check tells which); writing takes the
// release's own, so its program reads the file.
enum class Coding : u8 { Retail, OnlineTest };
bool online_test_product(const std::string& product);  // "BASCUS-97436" or "SCUS-97436"
Coding coding_of_product(const std::string& product); // the online public test's; any other Retail

// The program's small generator: s = s * 17 + 17; it gives s with its halves swapped, XORed
// with s. The online public test's (0x52E318) has the same steps and gives them otherwise: v, s with the bits of each
// byte in reverse order, XORed with v * 257 + 257, its halves swapped.
struct Lcg {
    u32 s;
    Coding coding;
    explicit Lcg(u32 seed, Coding c = Coding::Retail) : s(seed), coding(c) {}
    u32 next() {
        s = s * 17 + 17;
        if (coding == Coding::Retail) return s ^ ((s << 16) | (s >> 16));
        u32 v = s;
        v = (v >> 1 & 0x55555555u) | (v & 0x55555555u) << 1;
        v = (v >> 2 & 0x33333333u) | (v & 0x33333333u) << 2;
        v = (v >> 4 & 0x0F0F0F0Fu) | (v & 0x0F0F0F0Fu) << 4;
        const u32 w = v * 257 + 257;
        return v ^ ((w << 16) | (w >> 16));
    }
};

// A data file's size for a payload of n bytes: 8 bytes of head, rounded up to 64.
constexpr size_t scrambled_size(size_t n) { return (n + 0x47) & ~size_t(0x3F); }
// The file of a payload (the game data: key 0). `random`: the head's first word (any value).
// (Which the two 4-byte swaps' places follow; a film's and a record's bytes past the first four are shuffled too.)
enum class FileKind { GameData, Replay, Photo, Film, Info };
Bytes scramble(ByteSpan payload, u32 key, u32 random, FileKind kind = FileKind::GameData, Coding coding = Coding::Retail);
// The payload back (with the zero padding up to the file's end); none when the CRC fails. `found`: the coding it was in.
std::optional<Bytes> unscramble(ByteSpan file, u32 key, FileKind kind = FileKind::GameData, Coding* found = nullptr);

// The bits of `data` shuffled / put back by a generator seeded with `seed` (the garage file's
// header and slots).
void shuffle_bits(u8* data, size_t bytes, u32 seed, Product how = Product::Console);
void unshuffle_bits(u8* data, size_t bytes, u32 seed, Product how = Product::Console);

// The garage file's 64-byte header, in place.
void encode_header(u8* h, u32 key, Coding coding = Coding::Retail);
void decode_header(u8* h, u32 key); // (each coding and product tried until the key is at +0x38)

// A garage file slot (0x500 bytes) holding a car's record (0x4B8 bytes; 0x4C0 are checked). The online public test's records
// are 0x500 bytes, its slots 0x540 (slot_size): encode_slot makes the slot of the record's size, decode_slot reads the slot
// it is given whole.
constexpr size_t kSlotSize = 0x500, kSlotChecked = 0x4C0;
constexpr size_t slot_size(size_t record) { return scrambled_size((record + 15) & ~size_t(15)); }
Bytes encode_slot(ByteSpan record, u32 key, u32 index, u32 stamp, Coding coding = Coding::Retail);
std::optional<Bytes> decode_slot(ByteSpan slot, u32 key, u32 index); // the bytes checked (the slot's less 0x40)

// A new garage file's bytes after the header: noise from the key (no slot holds a car).
void fill_new_garage(u8* body, size_t bytes, u32 key, Coding coding = Coding::Retail);

} // namespace gt4r::save
