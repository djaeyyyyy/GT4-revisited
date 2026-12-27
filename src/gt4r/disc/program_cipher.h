#pragma once

#include "gt4r/base/types.h"

#include <array>
#include <optional>

namespace gt4r {

// The online public test's program (SCUS-97436): CORE.GT4 is enciphered around the retail packing (docs/FORMATS.md
// "The program"):
//
//   0x00      8 bytes   the nonce
//   0x08      ...       the retail CORE packing (u16 0x0101, u32 unpacked size, raw DEFLATE), Salsa20/20 with a
//                       128-bit key, the block counter from 0
//   end - 4   4 bytes   a check word (not read)
//
// The key is a 16-byte table of the boot program, each byte XOR 0x55.

using ProgramKey = std::array<u8, 16>;

// A plain CORE (the retail packing) is used as it is.
bool program_is_plain(ByteSpan core);

// Salsa20/20 with a 128-bit key and 64-bit nonce, from block `counter`, over `data` in place.
void salsa20_xor(const ProgramKey& key, const u8 nonce[8], u64 counter, u8* data, size_t size);

// The key from the boot program: the 16 bytes at a 4-byte boundary that, each XOR 0x55, open `core` to the retail packing
// whose stream unpacks to its stated size. None when no window does.
std::optional<ProgramKey> find_program_key(ByteSpan boot, ByteSpan core);

// `core` opened with `key`: the retail packing.
Bytes decipher_program(ByteSpan core, const ProgramKey& key);

} // namespace gt4r
