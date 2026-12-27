#include "gt4r/disc/program_cipher.h"

#include "base/gzip.h"

#include <cstring>

namespace gt4r {

namespace {

constexpr size_t kNonce = 8, kCheck = 4;
constexpr u8 kKeyMask = 0x55;
// The retail packing's header: u16 0x0101, u32 unpacked size.
constexpr u16 kPlainMagic = 0x0101;
constexpr u32 kMaxUnpacked = 64u << 20;

u32 rotl(u32 v, int c) { return (v << c) | (v >> (32 - c)); }

void quarter(u32* x, int a, int b, int c, int d) {
    x[b] ^= rotl(x[a] + x[d], 7);
    x[c] ^= rotl(x[b] + x[a], 9);
    x[d] ^= rotl(x[c] + x[b], 13);
    x[a] ^= rotl(x[d] + x[c], 18);
}

u32 le32(const u8* p) { return u32(p[0]) | u32(p[1]) << 8 | u32(p[2]) << 16 | u32(p[3]) << 24; }

// One 64-byte block of the stream (Salsa20's "expand 16-byte k" layout).
void block(const ProgramKey& key, const u8 nonce[8], u64 counter, u8 out[64]) {
    static constexpr char kTau[] = "expand 16-byte k";
    const u8* tau = reinterpret_cast<const u8*>(kTau);
    u32 s[16];
    s[0] = le32(tau), s[5] = le32(tau + 4), s[10] = le32(tau + 8), s[15] = le32(tau + 12);
    for (int i = 0; i < 4; ++i) s[1 + i] = s[11 + i] = le32(key.data() + 4 * i);
    s[6] = le32(nonce), s[7] = le32(nonce + 4);
    s[8] = u32(counter), s[9] = u32(counter >> 32);
    u32 x[16];
    std::memcpy(x, s, sizeof x);
    for (int r = 0; r < 10; ++r) {
        quarter(x, 0, 4, 8, 12), quarter(x, 5, 9, 13, 1), quarter(x, 10, 14, 2, 6), quarter(x, 15, 3, 7, 11);
        quarter(x, 0, 1, 2, 3), quarter(x, 5, 6, 7, 4), quarter(x, 10, 11, 8, 9), quarter(x, 15, 12, 13, 14);
    }
    for (int i = 0; i < 16; ++i) {
        const u32 v = x[i] + s[i];
        out[4 * i] = u8(v), out[4 * i + 1] = u8(v >> 8), out[4 * i + 2] = u8(v >> 16), out[4 * i + 3] = u8(v >> 24);
    }
}

} // namespace

bool program_is_plain(ByteSpan core) { return core.size() >= 6 && rd16(core, 0) == kPlainMagic; }

void salsa20_xor(const ProgramKey& key, const u8 nonce[8], u64 counter, u8* data, size_t size) {
    u8 ks[64];
    for (size_t at = 0; at < size; at += 64, ++counter) {
        block(key, nonce, counter, ks);
        const size_t n = std::min<size_t>(64, size - at);
        for (size_t i = 0; i < n; ++i) data[at + i] ^= ks[i];
    }
}

Bytes decipher_program(ByteSpan core, const ProgramKey& key) {
    if (core.size() < kNonce + kCheck + 6) throw FormatError("CORE.GT4: too small to be enciphered");
    Bytes plain(core.begin() + kNonce, core.end() - kCheck);
    salsa20_xor(key, core.data(), 0, plain.data(), plain.size());
    return plain;
}

std::optional<ProgramKey> find_program_key(ByteSpan boot, ByteSpan core) {
    if (core.size() < kNonce + kCheck + 64) return std::nullopt;
    const size_t body = core.size() - kNonce - kCheck;
    for (size_t at = 0; at + 16 <= boot.size(); at += 4) {
        ProgramKey key;
        for (size_t i = 0; i < 16; ++i) key[i] = boot[at + i] ^ kKeyMask;
        u8 head[64];
        std::memcpy(head, core.data() + kNonce, sizeof head);
        salsa20_xor(key, core.data(), 0, head, sizeof head);
        if (rd16(ByteSpan(head, sizeof head), 0) != kPlainMagic) continue;
        const u32 unpacked = rd32(ByteSpan(head, sizeof head), 2);
        if (unpacked < body || unpacked > kMaxUnpacked) continue;
        try { // the whole stream, to its stated size
            const Bytes plain = decipher_program(core, key);
            gt3r::inflate_raw(ByteSpan(plain).subspan(6), unpacked);
            return key;
        } catch (const std::exception&) {
        }
    }
    return std::nullopt;
}

} // namespace gt4r
