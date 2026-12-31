#include "gt4r/save/codec.h"

#include "base/ee_float.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <utility>
#include <vector>

namespace gt4r::save {

namespace {

u32 get32(const u8* p) { return u32(p[0]) | u32(p[1]) << 8 | u32(p[2]) << 16 | u32(p[3]) << 24; }
void put32(u8* p, u32 v) { p[0] = u8(v), p[1] = u8(v >> 8), p[2] = u8(v >> 16), p[3] = u8(v >> 24); }

// An unsigned word as the program makes it a float: cvt.s.w (chopped to 24 bits), a word with the top bit set halved first
// (its low bit kept) and doubled after.
u32 word_to_float(u32 v) {
    namespace ee = gt3r::ee;
    if (v < 0x80000000u) return ee::from_int(s32(v));
    const u32 half = ee::from_int(s32(v >> 1 | (v & 1)));
    return ee::add(half, half);
}
// trunc(f x float(n)) on the EE: mul.s with f first (its multiplier gives the chopped product or, now and then, one below it,
// which depends on the operands' order), then cvt.w.s.
u32 ee_times(u32 n, u32 f) { return u32(gt3r::ee::to_int(gt3r::ee::mul(f, word_to_float(n)))); }
// The same on a chopping multiplier (the exact product, whole), as an emulator that does not model the EE's multiplier
// computes it: files written there are read that way when the console's way fails their check.
u32 exact_times(u32 n, u32 f) {
    if (!(f & 0x7F800000)) return 0; // (exponent 0 reads as zero: a draw of 0)
    const u64 mantissa = (f & 0x7FFFFF) | 0x800000;
    const int exponent = int((f >> 23) & 0xFF) - 150;
    const u64 p = u64(gt3r::ee::to_int(word_to_float(n))) * mantissa;
    return u32(exponent >= 0 ? p << exponent : p >> -exponent);
}
u32 times(u32 n, u32 f, Product how) { return how == Product::Console ? ee_times(n, f) : exact_times(n, f); }

// The two places a file's head words are swapped to: the body's length times these single
// precision constants (0.135790..., 0.654860...), whole.
// The two fractions (float bits) a kind of file's head swaps take: the game data's (0x1CDAC8), the replays' (0x1CFE68, 0x1CFFF8).
// (A photo's 0.6809 and 0.404, 0x1D0B28; a film's 0.654321 and 0.345678, 0x1D0698; a photo's or a replay's record's 0.314159 and
// 0.468643, 0x1CF400.)
u32 swap_head(FileKind k) {
    switch (k) {
    case FileKind::Replay: return 0x3E6B3EF8u;
    case FileKind::Photo: return 0x3F2E4F76u;
    case FileKind::Film: return 0x3F278194u;
    case FileKind::Info: return 0x3EA0D979u;
    default: return 0x3E0B0C88u;
    }
}
u32 swap_random(FileKind k) {
    switch (k) {
    case FileKind::Replay: return 0x3F322311u;
    case FileKind::Photo: return 0x3ECED916u;
    case FileKind::Film: return 0x3EB0FCB4u;
    case FileKind::Info: return 0x3EEFF200u;
    default: return 0x3F27A4E7u;
    }
}
bool shuffled(FileKind k) { return k == FileKind::Film || k == FileKind::Info; }
// The bytes of a run shuffled (0x1D4BC8: the bit shuffle's order, over bytes) or put back (0x1D4C18).
void shuffle_bytes(u8* data, size_t n, u32 seed, bool back, Product how) {
    Mt19937 mt(seed);
    std::vector<std::pair<size_t, u32>> list;
    for (size_t i = n; i-- > 1;) list.push_back({i, mt.below(u32(i + 1), how)});
    if (back) std::reverse(list.begin(), list.end());
    for (const auto& [i, j] : list) std::swap(data[i], data[j]);
}

void swap4(u8* buf, size_t a, size_t b) {
    u8 t[4];
    std::memcpy(t, buf + a, 4), std::memcpy(buf + a, buf + b, 4), std::memcpy(buf + b, t, 4);
}

// Each 32-bit word: w' = (w ^ mt) - lcg; back: w = (w' + lcg) ^ mt (the twister drawn first).
void cipher(u8* p, size_t n, Mt19937 mt, Lcg lcg, bool encipher) {
    for (size_t o = 0; o + 4 <= n; o += 4) {
        const u32 a = mt.next(), b = lcg.next(), w = get32(p + o);
        put32(p + o, encipher ? (w ^ a) - b : (w + b) ^ a);
    }
}

// (No branch on the bits: they are random.)
void swap_bits(u8* d, u32 i, u32 j) {
    const u32 differ = (u32(d[i >> 3]) >> (i & 7) ^ u32(d[j >> 3]) >> (j & 7)) & 1;
    d[i >> 3] ^= u8(differ << (i & 7)), d[j >> 3] ^= u8(differ << (j & 7));
}

// The ways a file is read, the likeliest first.
struct Way {
    Product how;
    Coding coding;
};
constexpr Way kWays[] = {{Product::Console, Coding::Retail}, {Product::Console, Coding::OnlineTest}, {Product::Exact, Coding::Retail}, {Product::Exact, Coding::OnlineTest}};

} // namespace

bool online_test_product(const std::string& product) { return product == "BASCUS-97436" || product == "SCUS-97436"; }

Coding coding_of_product(const std::string& product) { return online_test_product(product) ? Coding::OnlineTest : Coding::Retail; }

u32 crc32(ByteSpan data) {
    static const std::array<u32, 256> table = [] {
        std::array<u32, 256> t{};
        for (u32 i = 0; i < 256; ++i) {
            u32 c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    u32 c = 0xFFFFFFFFu;
    for (u8 b : data) c = table[(c ^ b) & 0xFF] ^ (c >> 8);
    return ~c;
}

Mt19937::Mt19937(u32 seed) {
    mt_[0] = seed;
    for (u32 i = 1; i < 624; ++i) mt_[i] = 1812433253u * (mt_[i - 1] ^ (mt_[i - 1] >> 30)) + i;
}

u32 Mt19937::next() {
    if (at_ >= 624) {
        const auto twist = [this](u32 k, u32 after, u32 from) {
            const u32 y = (mt_[k] & 0x80000000u) | (mt_[after] & 0x7FFFFFFFu);
            mt_[k] = mt_[from] ^ (y >> 1) ^ ((0u - (y & 1)) & 0x9908B0DFu);
        };
        for (u32 k = 0; k < 227; ++k) twist(k, k + 1, k + 397);
        for (u32 k = 227; k < 623; ++k) twist(k, k + 1, k - 227);
        twist(623, 0, 396);
        at_ = 0;
    }
    u32 y = mt_[at_++];
    y ^= y >> 11;
    y ^= (y << 7) & 0x9D2C5680u;
    y ^= (y << 15) & 0xEFC60000u;
    y ^= y >> 18;
    return y;
}

u32 draw_below(u32 draw, u32 n, Product how) {
    // In whole numbers: the draw's top 24 significant bits times n, over 2^32. The floats give the same unless the product's
    // last place reaches down to a whole number, where the EE's multiplier can give one less. That place is at most n 2^-23,
    // so only a fraction under it needs the floats (about one draw in 1,600 of a garage slot's).
    const int low = std::max(0, 8 - std::countl_zero(draw | 1));
    const u64 product = u64(draw >> low << low) * n;
    if (n < 1u << 23 && (how == Product::Exact || u32(product) >= n << 9)) return u32(product >> 32);
    // 0x579548: the draw as a float times 2^-32; then times n (0x5D2818 and the byte shuffle's 0x5D2370).
    return times(n, gt3r::ee::mul(word_to_float(draw), 0x2F800000u), how);
}

u32 Mt19937::below(u32 n, Product how) { return draw_below(next(), n, how); }

Bytes scramble(ByteSpan payload, u32 key, u32 random, FileKind kind, Coding coding) {
    const size_t size = scrambled_size(payload.size());
    Bytes buf(size, 0);
    std::memcpy(buf.data() + 8, payload.data(), payload.size());
    const u32 check = crc32(ByteSpan(buf.data() + 8, size - 8)) ^ key;
    put32(buf.data(), random), put32(buf.data() + 4, check);
    cipher(buf.data() + 8, size - 8, Mt19937(check + random), Lcg(check ^ random, coding), true);
    swap4(buf.data(), 4, 4 + times(u32(size - 8), swap_head(kind), Product::Console));
    if (shuffled(kind)) shuffle_bytes(buf.data() + 4, size - 4, random ^ key, false, Product::Console);
    swap4(buf.data(), 0, times(u32(size - 4), swap_random(kind), Product::Console));
    return buf;
}

std::optional<Bytes> unscramble(ByteSpan file, u32 key, FileKind kind, Coding* found) {
    const size_t size = file.size();
    if (size < 0x40 || size % 0x40) return std::nullopt;
    for (const auto [how, coding] : kWays) {
        Bytes buf(file.begin(), file.end());
        swap4(buf.data(), 0, times(u32(size - 4), swap_random(kind), how));
        if (shuffled(kind)) shuffle_bytes(buf.data() + 4, size - 4, get32(buf.data()) ^ key, true, how);
        swap4(buf.data(), 4, 4 + times(u32(size - 8), swap_head(kind), how));
        const u32 random = get32(buf.data()), check = get32(buf.data() + 4);
        cipher(buf.data() + 8, size - 8, Mt19937(check + random), Lcg(check ^ random, coding), false);
        if ((crc32(ByteSpan(buf.data() + 8, size - 8)) ^ key) == check) {
            if (found) *found = coding;
            return Bytes(buf.begin() + 8, buf.end());
        }
    }
    return std::nullopt;
}

void shuffle_bits(u8* data, size_t bytes, u32 seed, Product how) {
    Mt19937 mt(seed);
    for (u32 i = u32(bytes * 8); i-- > 1;) swap_bits(data, i, mt.below(i + 1, how));
}

void unshuffle_bits(u8* data, size_t bytes, u32 seed, Product how) {
    Mt19937 mt(seed);
    std::vector<u32> with(bytes * 8);
    for (u32 i = u32(with.size()); i-- > 1;) with[i] = mt.below(i + 1, how);
    for (u32 i = 1; i < with.size(); ++i) swap_bits(data, i, with[i]);
}

void encode_header(u8* h, u32 key, Coding coding) {
    const u32 stamp = get32(h + 0x3C);
    Mt19937 mt(key + stamp);
    for (int i = 0; i < 0x3C; ++i) h[i] ^= u8(mt.next());
    Lcg lcg(key, coding);
    put32(h + 0x3C, stamp ^ lcg.next());
    shuffle_bits(h, 0x40, lcg.next());
}

void decode_header(u8* h, u32 key) {
    u8 coded[0x40], first[0x40];
    std::memcpy(coded, h, 0x40);
    for (const Way& way : kWays) {
        std::memcpy(h, coded, 0x40);
        Lcg lcg(key, way.coding);
        const u32 a = lcg.next(), b = lcg.next();
        unshuffle_bits(h, 0x40, b, way.how);
        const u32 stamp = get32(h + 0x3C) ^ a;
        put32(h + 0x3C, stamp);
        Mt19937 mt(key + stamp);
        for (int i = 0; i < 0x3C; ++i) h[i] ^= u8(mt.next());
        if (get32(h + 0x38) == key) return; // (the header holds its key: read right)
        if (&way == kWays) std::memcpy(first, h, 0x40);
    }
    std::memcpy(h, first, 0x40); // (no key in it: another garage's, as the likeliest way reads it)
}

Bytes encode_slot(ByteSpan record, u32 key, u32 index, u32 stamp, Coding coding) {
    const size_t size = slot_size(record.size());
    Bytes buf(size, 0);
    std::memcpy(buf.data() + 8, record.data(), record.size());
    const u32 check = crc32(ByteSpan(buf.data() + 8, size - 0x40));
    put32(buf.data(), stamp), put32(buf.data() + 4, check);
    cipher(buf.data() + 8, size - 8, Mt19937(key ^ stamp), Lcg(check, coding), true);
    shuffle_bits(buf.data(), size, key + index);
    return buf;
}

std::optional<Bytes> decode_slot(ByteSpan slot, u32 key, u32 index) {
    const size_t size = slot.size();
    if (size < 0x80 || size % 0x40) return std::nullopt;
    for (const auto [how, coding] : kWays) {
        Bytes buf(slot.begin(), slot.end());
        unshuffle_bits(buf.data(), size, key + index, how);
        const u32 stamp = get32(buf.data()), check = get32(buf.data() + 4);
        cipher(buf.data() + 8, size - 8, Mt19937(key ^ stamp), Lcg(check, coding), false);
        if (crc32(ByteSpan(buf.data() + 8, size - 0x40)) == check) return Bytes(buf.begin() + 8, buf.begin() + std::ptrdiff_t(size - 0x38));
    }
    return std::nullopt;
}

void fill_new_garage(u8* body, size_t bytes, u32 key, Coding coding) {
    Lcg lcg(key, coding);
    Mt19937 mt(key);
    for (size_t i = 0; i < bytes; ++i) {
        const u32 a = mt.next();
        body[i] = u8(lcg.next() ^ a);
    }
}

} // namespace gt4r::save
