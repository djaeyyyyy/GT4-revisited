#include "gt4r/formats/replay/demonstration.h"

#include "base/ee_float.h"
#include "gt4r/save/codec.h"
#include "gt4r/sim/online_layout.h"
#include "gt4r/sim/program.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace gt4r::replay {

namespace {

// The cipher's tables in the program: a byte permutation (the bits of each byte reversed) and 256 factors.
constexpr u32 kCipherPerm = 0x655C90, kCipherFactors = 0x655888;
// The delta's bases (0x620218).
constexpr u32 kDeltaBases = 0x620218;
// The race header's entries' place and room (the header's size and an entry's: Layout).
constexpr size_t kEntries = 0x960;
constexpr Layout kLayout4{4, 0x40000, 0x1AA4, 0x228, 0x178, 0x178, 0x178, 0x198, 0x19C, 0x1A0, 0x1AA0, 0x14F4};
constexpr Layout kLayout5{5, 0x40010, 0x1A24, 0x218, 0x190, 0x169, 0x190, 0x1B0, 0x1C0, 0x1B4, 0x1A20, 0x4994};

// The cipher's step on PCSX2's arithmetic, as that emulator runs the EE's multiply and divide by default: the multiply
// rounded toward zero, the divide to nearest (ties to even), a result past the largest float held at the largest float
// (0x7F7FFFFF), one below the least normal 0. Positive floats only (every operand of the cipher's is).
u32 emulator_float(int e, u64 m) { return e >= 255 ? 0x7F7FFFFFu : e <= 0 ? 0u : u32(e) << 23 | u32(m & 0x7FFFFF); }
u32 emulator_mul(u32 x, u32 y) {
    if (!(x >> 23) || !(y >> 23)) return 0;
    u64 m = ((x & 0x7FFFFF) | 0x800000ull) * ((y & 0x7FFFFF) | 0x800000ull);
    int e = int(x >> 23) + int(y >> 23) - 127;
    if (m >> 47) m >>= 24, ++e;
    else m >>= 23;
    return emulator_float(e, m);
}
u32 emulator_div(u32 x, u32 y) {
    if (!(x >> 23)) return 0;
    u64 mx = (x & 0x7FFFFF) | 0x800000ull;
    const u64 my = (y & 0x7FFFFF) | 0x800000ull;
    int e = int(x >> 23) - int(y >> 23) + 127;
    if (mx < my) mx <<= 1, --e;
    u64 q = (mx << 23) / my;
    const u64 rem = (mx << 23) % my;
    if (rem * 2 > my || (rem * 2 == my && (q & 1))) ++q;
    if (q >> 24) q >>= 1, ++e;
    return emulator_float(e, q);
}
u32 cipher_step(u32 factor, u32 a, u32 g, CipherMath math) {
    return math == CipherMath::Console ? gt3r::ee::div(gt3r::ee::mul(factor, a), g) : emulator_div(emulator_mul(factor, a), g);
}

// The recorder's bit reader (PDISTD::BitStreamBuffer 0x57AD58): most significant bit first, zeros past the end.
class BitReader {
public:
    explicit BitReader(ByteSpan d) : d_(d) {}
    u32 read(int n) {
        u32 v = 0;
        for (int i = 0; i < n; ++i) {
            const size_t byte = pos_ >> 3;
            const u32 bit = byte < d_.size() ? (d_[byte] >> (7 - (pos_ & 7))) & 1 : 0;
            v = (v << 1) | bit;
            ++pos_;
        }
        return v;
    }
    // 0x345C90: k one bits, a zero, k bits: 2^k + those bits.
    u32 gamma() {
        int k = 0;
        while (read(1) && k < 31) ++k;
        return (1u << k) + read(k);
    }
    // 0x345CF0: a 3-bit class k, a sign, 2k + 1 bits added to the class's base.
    s32 delta(const std::array<s32, 8>& base) {
        const u32 k = read(3);
        const bool neg = read(1) != 0;
        const s32 v = base[k] + s32(read(int(2 * k + 1)));
        return neg ? -v : v;
    }
    size_t bits() const { return pos_; }

private:
    ByteSpan d_;
    size_t pos_ = 0;
};

void add8(PadRecord& r, size_t o, s32 v) { r.bytes[o] = u8(r.bytes[o] + v); }
void add16(PadRecord& r, size_t o, s32 v) {
    const u16 x = u16(u16(r.bytes[o] | (r.bytes[o + 1] << 8)) + v);
    r.bytes[o] = u8(x), r.bytes[o + 1] = u8(x >> 8);
}

// The recorder's bit writer (0x57ADE0): most significant bit first; a byte is kept once it is whole.
class BitWriter {
public:
    void write(u32 v, int n) {
        for (int i = n - 1; i >= 0; --i) {
            byte_ = u8(byte_ << 1 | ((v >> i) & 1));
            if (++have_ == 8) out_.push_back(byte_), byte_ = 0, have_ = 0;
        }
    }
    // 0x345FD0: k one bits, a zero, the rest in k bits.
    void gamma(u32 v) {
        u32 rest = v ? v - 1 : 0;
        int k = 0;
        while (rest >= (1u << k)) rest -= 1u << k, ++k;
        for (int i = 0; i < k; ++i) write(1, 1);
        write(0, 1);
        write(rest, k);
    }
    // 0x346080: a class of 3 bits, a sign, 2k + 1 bits.
    void delta(s32 d) {
        const u32 neg = d < 0;
        u32 v = u32(neg ? -d : d);
        int bits = 1;
        while (v >= (1u << bits)) v -= 1u << bits, bits += 2;
        write(u32(bits >> 1), 3), write(neg, 1), write(v, bits);
    }
    // The whole bytes (a last part one is not in the file: its bits are the run's closing code, which no playback reads).
    const Bytes& bytes() const { return out_; }

private:
    Bytes out_;
    u8 byte_ = 0;
    int have_ = 0;
};

// One recorder's stream at `d` (u32 T, u32 the length with these 8 bytes, the bits) played as 0x345D70 plays it.
std::optional<ControlStream> read_stream(ByteSpan d, const std::array<s32, 8>& base, size_t* used) {
    if (d.size() < 8) return std::nullopt;
    ControlStream s;
    s.frame_count = rd32(d, 0);
    const u32 len = rd32(d, 4);
    if (len < 8 || len > d.size() || s.frame_count > 0x100000) return std::nullopt;
    *used = (size_t(len) + 3) & ~size_t(3);
    BitReader bits(d.subspan(8, len - 8));
    PadRecord rec;
    s32 prev = 0; // the steering before (recorder +0x14)
    u32 run = 0;
    s.frames.reserve(s.frame_count);
    for (u32 f = 1; f <= s.frame_count; ++f) {
        // 0x345C38: the steering carried on as 2x - the one before, within +-4096, while |x| >= 16.
        const s16 x = rec.steer();
        const s32 next = 2 * s32(x) - prev;
        prev = x;
        if (std::abs(s32(x)) >= 16) {
            const s16 c = s16(std::clamp(next, -0x1000, 0x1000));
            rec.bytes[4] = u8(c), rec.bytes[5] = u8(u16(c) >> 8);
        }
        if (run) {
            --run;
        } else {
            const u32 mask = bits.gamma() - 1;
            if (mask & 0x100) add8(rec, 0, bits.delta(base));
            if (mask & 0x080) add8(rec, 1, bits.delta(base));
            if (mask & 0x010) add8(rec, 2, bits.delta(base));
            if (mask & 0x002) add16(rec, 4, bits.delta(base));
            if (mask & 0x001) add8(rec, 7, bits.delta(base));
            if (mask & 0x004) add16(rec, 8, bits.delta(base));
            if (mask & 0x008) add16(rec, 0xA, bits.delta(base));
            if (mask & 0x040) add16(rec, 0xC, bits.delta(base));
            if (mask & 0x020) add16(rec, 0xE, bits.delta(base));
            if (mask & 0x200) {
                const u32 n = bits.gamma() - 1;
                rec.bytes[3] = u8(n);
                for (u32 i = 0; i < n && 0x10 + i < rec.bytes.size(); ++i) add8(rec, 0x10 + i, bits.delta(base));
            }
            run = bits.gamma() - 1;
        }
        if (f < s.frame_count) s.frames.push_back(rec);
        else if (bits.bits() <= size_t(len - 8) * 8) s.last = rec; // (its bits may be in the part byte the file leaves out)
    }
    return s;
}

} // namespace

Bytes encode_stream(const std::vector<PadRecord>& frames, const std::optional<PadRecord>& last) {
    BitWriter w;
    PadRecord state;
    s32 prev = 0;
    u32 count = 0, run = 0;
    auto step = [&](const PadRecord& r) {
        const s16 x = state.steer();
        const s32 next = 2 * s32(x) - prev;
        prev = x;
        if (std::abs(s32(x)) >= 16) {
            const s16 c = s16(std::clamp(next, -0x1000, 0x1000));
            state.bytes[4] = u8(c), state.bytes[5] = u8(u16(c) >> 8);
        }
        const std::array<u8, 0x20>&a = state.bytes, &b = r.bytes;
        auto h = [](const std::array<u8, 0x20>& v, size_t o) { return s32(s16(v[o] | v[o + 1] << 8)); };
        u32 mask = 0;
        if (a[0] != b[0]) mask |= 0x100;
        if (a[1] != b[1]) mask |= 0x80;
        if (a[2] != b[2]) mask |= 0x10;
        if (h(a, 4) != h(b, 4)) mask |= 2;
        if (a[7] != b[7]) mask |= 1;
        if (h(a, 8) != h(b, 8)) mask |= 4;
        if (h(a, 0xA) != h(b, 0xA)) mask |= 8;
        if (h(a, 0xC) != h(b, 0xC)) mask |= 0x40;
        if (h(a, 0xE) != h(b, 0xE)) mask |= 0x20;
        if (a[3] != b[3]) mask |= 0x200;
        else
            for (size_t i = 0; i < b[3] && 0x10 + i < b.size(); ++i)
                if (a[0x10 + i] != b[0x10 + i]) mask |= 0x200;
        ++count;
        if (count == 1 || mask != 0) {
            if (run != 0) w.gamma(run);
            w.gamma(mask + 1);
            if (mask & 0x100) w.delta(s32(b[0]) - s32(a[0]));
            if (mask & 0x080) w.delta(s32(b[1]) - s32(a[1]));
            if (mask & 0x010) w.delta(s32(s8(b[2])) - s32(s8(a[2])));
            if (mask & 0x002) w.delta(h(b, 4) - h(a, 4));
            if (mask & 0x001) w.delta(s32(b[7]) - s32(a[7]));
            if (mask & 0x004) w.delta(h(b, 8) - h(a, 8));
            if (mask & 0x008) w.delta(h(b, 0xA) - h(a, 0xA));
            if (mask & 0x040) w.delta(h(b, 0xC) - h(a, 0xC));
            if (mask & 0x020) w.delta(h(b, 0xE) - h(a, 0xE));
            if (mask & 0x200) {
                w.gamma(u32(b[3]) + 1);
                for (size_t i = 0; i < b[3] && 0x10 + i < b.size(); ++i) w.delta(s32(b[0x10 + i]) - s32(a[0x10 + i]));
            }
            run = 0;
        }
        ++run;
        state = r;
    };
    for (const PadRecord& r : frames) step(r);
    if (last) step(*last);
    else if (!frames.empty()) step(frames.back());
    if (count != 0) w.gamma(run), w.gamma(1);
    const u32 len = u32(w.bytes().size()) + 8;
    Bytes out(8);
    for (int k = 0; k < 4; ++k) out[size_t(k)] = u8(count >> (8 * k)), out[size_t(4 + k)] = u8(len >> (8 * k));
    out.insert(out.end(), w.bytes().begin(), w.bytes().end());
    out.resize(size_t(len + 3) & ~size_t(3));
    return out;
}

Bytes encipher_body(ByteSpan plain, u32& key, const sim::Program& program, CipherMath math) {
    key = 0;
    if (!program.known()) return {}; // (the cipher's tables are Gran Turismo 4's)
    key = (save::crc32(plain) & 0xFFFFFFu) | (plain.empty() ? 0u : u32(plain[0]) << 24);
    Bytes out(plain.size());
    u32 a = (key & 0xFFFFFFu) | 0x3F000000u;
    for (size_t i = 0; i < plain.size(); ++i) {
        const u8 c = u8(plain[i] ^ (a >> 8) ^ (a ^ (a >> 16)));
        out[i] = c;
        const u32 g = 0x3F000000u | (u32(program.b(kCipherPerm + (a & 0xFF))) << 16) | (u32(program.b(kCipherPerm + ((a >> 8) & 0xFF))) << 8) | program.b(kCipherPerm + ((a >> 16) & 0xFF));
        a = cipher_step(program.w(kCipherFactors + 4 * u32(c)), a, g, math);
    }
    return out;
}

Bytes Demonstration::encode(const sim::Program& program) const {
    if (!program.known()) return {};
    if (entries.size() > kMaxEntries) throw std::runtime_error("a GT4 recording holds at most 8 entries");
    const Layout& L = layout_of(layout);
    Bytes b = header;
    b.resize(L.header);
    auto w32 = [](Bytes& to, size_t at, u32 v) {
        for (int k = 0; k < 4; ++k) to[at + size_t(k)] = u8(v >> (8 * k));
    };
    std::memcpy(&b[4], "GT4M", 4);
    w32(b, 8, version ? version : L.race_version), w32(b, 0xC, race_mode);
    std::fill(b.begin() + 0x10, b.begin() + 0x50, u8(0));
    std::copy_n(race_class.begin(), std::min<size_t>(race_class.size(), 0x3F), b.begin() + 0x10);
    std::copy(information.begin(), information.end(), b.begin() + 0x50);
    w32(b, 0xB0, u32(code_b0)), w32(b, 0xB4, u32(code_b0 >> 32)), w32(b, 0xB8, u32(code_b8)), w32(b, 0xBC, u32(code_b8 >> 32));
    w32(b, 0xC0, u32(time_ms)), w32(b, 0xC4, u32(time2_ms));
    w32(b, 0x958, u32(entries.size()));
    for (size_t i = 0; i < entries.size() && i < kMaxEntries; ++i) {

        const DemoEntry& en = entries[i];
        const size_t e = kEntries + L.entry_size * i;
        if (en.raw.size() == L.entry_size) std::copy(en.raw.begin(), en.raw.end(), b.begin() + std::ptrdiff_t(e));
        else std::fill_n(b.begin() + std::ptrdiff_t(e), L.entry_size, u8(0));
        std::copy_n(en.equipment.bytes.begin(), L.shared, b.begin() + std::ptrdiff_t(e));
        if (en.raw.size() != L.entry_size && L.shared < L.equipment) b[e + L.shared] = 0xFF; // (version 5's own part: none, as reset)
        std::copy(en.condition.begin(), en.condition.end(), b.begin() + std::ptrdiff_t(e + L.condition));
        w32(b, e + L.after, en.x198);
        if (L.version == 4) w32(b, e + L.grid, u32(en.grid_place));
        else b[e + L.grid] = u8(en.grid_place), b[e + L.grid + 1] = u8(u32(en.grid_place) >> 8);
        b[e + L.pedal] = en.pedal_style, b[e + L.pedal + 1] = en.driver_kind;
        std::copy(en.aids.begin(), en.aids.end(), b.begin() + std::ptrdiff_t(e + L.pedal + 2));
    }
    w32(b, L.controls_flag, 1);
    const bool several = !streams.empty() && !streams[0].state.empty();
    b.resize(L.header + 4);
    w32(b, L.header, several ? u32(streams.size()) : 0);
    for (const ControlStream& s : streams) {
        if (several) b.insert(b.end(), s.state.begin(), s.state.end());
        const Bytes bits = encode_stream(s.frames, s.last);
        b.insert(b.end(), bits.begin(), bits.end());
    }
    w32(b, 0, u32(b.size()));
    u32 k = 0;
    const Bytes cipher = encipher_body(b, k, program, cipher_math);
    Bytes out(0x40);
    w32(out, 0, 0x40), w32(out, 4, u32(b.size())), out[0xA] = u8(L.version), w32(out, 0xC, k);
    std::memcpy(&out[0x10], "Base", 4);
    out.insert(out.end(), cipher.begin(), cipher.end());
    return out;
}

std::optional<Bytes> decipher_body(ByteSpan cipher, u32 key, const sim::Program& program, CipherMath* used) {
    if (!program.known()) return std::nullopt;
    std::array<u8, 256> perm{};
    std::array<u32, 256> factor{};
    for (u32 i = 0; i < 256; ++i) perm[i] = program.b(kCipherPerm + i), factor[i] = program.w(kCipherFactors + 4 * i);
    Bytes out(cipher.size());
    // The state: a float, its bits (key & 0xFFFFFF) | 0x3F000000 at first; each byte is the cipher's byte XOR its bits
    // 8..15 XOR (bits 0..7 XOR bits 16..23); then the state x the factor of the cipher's byte, over the float made of 0x3F
    // and the permuted bytes of the state. The console's multiply and divide first, then PCSX2's.
    for (const CipherMath math : {CipherMath::Console, CipherMath::Emulator}) {
        u32 a = (key & 0xFFFFFFu) | 0x3F000000u;
        for (size_t i = 0; i < cipher.size(); ++i) {
            const u8 c = cipher[i];
            out[i] = u8(c ^ (a >> 8) ^ (a ^ (a >> 16)));
            const u32 g = 0x3F000000u | (u32(perm[a & 0xFF]) << 16) | (u32(perm[(a >> 8) & 0xFF]) << 8) | perm[(a >> 16) & 0xFF];
            a = cipher_step(factor[c], a, g, math);
        }
        const u32 crc = save::crc32(out);
        const u32 check = (crc & 0xFFFFFFu) | (out.empty() ? 0u : u32(out[0]) << 24);
        if (out.empty() || check == key) {
            if (used) *used = math;
            return out;
        }
    }
    return std::nullopt;
}

std::optional<Demonstration> Demonstration::parse(ByteSpan file, const sim::Program& program, std::string* error) {
    auto fail = [&](const char* m) -> std::optional<Demonstration> {
        if (error) *error = m;
        return std::nullopt;
    };
    if (file.size() < 0x40) return fail("too small");
    const u32 hdr = rd32(file, 0), len = rd32(file, 4);
    if (hdr < 0x10 || hdr > file.size() || len > file.size() - hdr) return fail("bad Serialize header");
    // (each program reads its own version only, 0x44D140 / 0x2E3BB0; ours reads both)
    const u16 ver = rd16(file, 0xA);
    if (ver != 4 && ver != 5) return fail("not a ReplayData of version 4 or 5");
    const Layout& L = layout_of(ver);
    if (!program.known()) return fail("the cipher's tables need the mapped program");
    Demonstration d;
    d.layout = ver;
    d.key = rd32(file, 0xC);
    const std::optional<Bytes> body = decipher_body(file.subspan(hdr, len), d.key, program, &d.cipher_math);
    if (!body) return fail("the body does not decipher to its key");
    const Bytes& b = *body;
    if (b.size() < L.header + 4 || std::memcmp(&b[4], "GT4M", 4) != 0) return fail("not a race header (GT4M)");
    d.version = rd32(b, 8);
    d.header.assign(b.begin(), b.begin() + std::ptrdiff_t(L.header));
    d.race_mode = rd32(b, 0xC);
    d.race_class.assign(reinterpret_cast<const char*>(&b[0x10]), strnlen(reinterpret_cast<const char*>(&b[0x10]), 0x40));
    std::memcpy(d.information.data(), &b[0x50], d.information.size());
    d.code_b0 = u64(rd32(b, 0xB0)) | (u64(rd32(b, 0xB4)) << 32);
    d.code_b8 = u64(rd32(b, 0xB8)) | (u64(rd32(b, 0xBC)) << 32);
    d.time_ms = s32(rd32(b, 0xC0));
    d.time2_ms = s32(rd32(b, 0xC4));
    const u32 count = rd32(b, 0x958);
    if (count > Demonstration::kMaxEntries) return fail("bad entry count");
    for (u32 i = 0; i < count; ++i) {
        const size_t e = kEntries + L.entry_size * i;
        DemoEntry en;
        en.raw.assign(b.begin() + std::ptrdiff_t(e), b.begin() + std::ptrdiff_t(e + L.entry_size));
        std::memcpy(en.equipment.bytes.data(), &b[e], L.shared);
        std::memcpy(en.condition.data(), &b[e + L.condition], en.condition.size());
        en.x198 = rd32(b, e + L.after);
        en.grid_place = L.version == 4 ? s32(rd32(b, e + L.grid)) : s32(s16(rd16(b, e + L.grid)));
        en.pedal_style = b[e + L.pedal], en.driver_kind = b[e + L.pedal + 1];
        std::memcpy(en.aids.data(), &b[e + L.pedal + 2], 4);
        d.entries.push_back(en);
    }
    d.controls_flag = rd32(b, L.controls_flag);
    std::array<s32, 8> base{};
    for (u32 k = 0; k < 8; ++k) base[k] = s32(program.w(kDeltaBases + 4 * k));
    // The controls (0x346BB8): u32 n; 0: one stream (recorder 0); else n recorders, each its own header then its stream. The
    // writer (0x346DA0) puts the count only when its manager is in none of its three modes (0 one stream, 1 every recorder, 2
    // one): a body that ends after the count holds no stream (the program's reader would take one from past it).
    const u32 n = rd32(b, L.header);
    size_t at = L.header + 4;
    if (n == 0 && at == b.size()) return d;
    const ByteSpan bs(b);
    for (u32 i = 0; i < std::max<u32>(n, 1); ++i) {
        const size_t header = at;
        if (n != 0) at += L.recorder;
        if (at > b.size()) return fail("a recorder past the body's end");
        size_t used = 0;
        std::optional<ControlStream> s = read_stream(bs.subspan(at), base, &used);
        if (!s) return fail("bad control stream");
        if (n != 0) s->state.assign(b.begin() + std::ptrdiff_t(header), b.begin() + std::ptrdiff_t(at));
        d.streams.push_back(std::move(*s));
        at += used;
    }
    return d;
}

std::optional<RecorderState> recorder_state(const ControlStream& s) {
    const bool online = s.state.size() >= kLayout5.recorder;
    if (s.state.size() < kLayout4.recorder) return std::nullopt;
    RecorderState r;
    r.units = s.state[2], r.remainder = s.state[3];
    r.frame = rd32(s.state, 4), r.share = rd32(s.state, 0xC);
    const auto at = [&](size_t o, size_t n) { return std::span<const u8>(s.state).subspan(o, n); };
    if (online) r.car = sim::online_test_car_as_ours(at(0x54, sim::kOnlineTestCarSize)), r.body.assign(at(0x4594, 0x400).begin(), at(0x4594, 0x400).end());
    else r.car.assign(at(0x54, 0x10A0).begin(), at(0x54, 0x10A0).end()), r.body.assign(at(0x10F4, 0x400).begin(), at(0x10F4, 0x400).end());
    return r;
}

const Layout& layout_of(u16 version) { return version == 5 ? kLayout5 : kLayout4; }

u16 replay_version(const sim::Program& program) { return program.release() == sim::Release::OnlineTest ? 5 : 4; }

std::string demonstration_path(const std::string& event_label) { return "replay/license/" + event_label; }

} // namespace gt4r::replay
