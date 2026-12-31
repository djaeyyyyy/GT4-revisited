#include "gt4r/race/replay_file.h"

#include "base/gzip.h"
#include "gt4r/base/inflate.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace gt4r::race {

namespace {

struct Writer {
    Bytes b;
    void u8v(u8 v) { b.push_back(v); }
    void u32v(u32 v) {
        for (int i = 0; i < 4; ++i) b.push_back(u8(v >> (8 * i)));
    }
    void str(const std::string& s) {
        u32v(u32(s.size()));
        b.insert(b.end(), s.begin(), s.end());
    }
};

struct Reader {
    ByteSpan d;
    size_t at = 0;
    void need(size_t n) {
        if (at + n > d.size()) throw FormatError("replay: the file ends early");
    }
    u8 u8v() {
        need(1);
        return d[at++];
    }
    u32 u32v() {
        need(4);
        const u32 v = rd32(d, at);
        at += 4;
        return v;
    }
    std::string str() {
        const u32 n = u32v();
        if (n > 4096) throw FormatError("replay: a bad text");
        need(n);
        std::string s(reinterpret_cast<const char*>(d.data() + at), n);
        at += n;
        return s;
    }
};

constexpr u32 tag_of(const char (&t)[5]) { return u32(u8(t[0])) | u32(u8(t[1])) << 8 | u32(u8(t[2])) << 16 | u32(u8(t[3])) << 24; }
constexpr u32 kInfo = tag_of("INFO"), kPicture = tag_of("PICT"), kGame = tag_of("GAME");
constexpr char kMagic[] = "GT4RRPL2", kMagicStates[] = "GT4RRPL1";

// The body's and its packed bytes' sizes, of a file of `file_size` bytes; throws as ReplayFile::decode does.
struct Sizes {
    u32 body = 0, packed = 0;
};
Sizes sizes_of(ByteSpan file, u64 file_size) {
    if (!ReplayFile::is_replay(file)) throw FormatError("not a replay of this game");
    if (std::memcmp(file.data(), kMagicStates, 8) == 0) throw ReplayTooOld(kReplayTooOld);
    const Sizes s{rd32(file, 8), rd32(file, 12)};
    if (s.body > (1u << 30) || 16 + u64(s.packed) > file_size || s.packed < 6) throw FormatError("replay: bad sizes");
    return s;
}

// The body's fixed part: what was run and its cars.
void read_race(Reader& r, ReplayFile& f) {
    f.course = r.str(), f.sequence = r.str(), f.race = r.str();
    f.laps = int(s32(r.u32v()));
    const u32 n = r.u32v();
    if (n > 64) throw FormatError("replay: too many cars");
    for (u32 i = 0; i < n; ++i) {
        ReplayFile::Car c;
        c.label = r.str(), c.paint = r.u32v();
        f.cars.push_back(c);
    }
}
void read_info(Reader& in, ReplayFile& f) {
    f.title = in.str(), f.mode = in.str(), f.submode = int(s32(in.u32v())), f.time_ms = in.u32v(), f.bspec = in.u8v() != 0;
}
} // namespace

bool ReplayFile::is_replay(ByteSpan d) {
    return d.size() >= 16 && (std::memcmp(d.data(), kMagic, 8) == 0 || std::memcmp(d.data(), kMagicStates, 8) == 0);
}

Bytes ReplayFile::encode() const {
    Writer body;
    body.str(course), body.str(sequence), body.str(race);
    body.u32v(u32(laps));
    body.u32v(u32(cars.size()));
    for (const Car& c : cars) body.str(c.label), body.u32v(c.paint);
    // The tagged sections: u32 tag, u32 size, the bytes, until the body ends.
    auto section = [&body](u32 tag, const Bytes& b) {
        body.u32v(tag), body.u32v(u32(b.size()));
        body.b.insert(body.b.end(), b.begin(), b.end());
    };
    if (!game.empty()) {
        Writer g;
        g.str(game);
        section(kGame, g.b);
    }
    if (!title.empty() || !mode.empty() || time_ms) {
        Writer info;
        info.str(title), info.str(mode), info.u32v(u32(submode)), info.u32v(time_ms), info.u8v(bspec);
        section(kInfo, info.b);
    }
    if (picture.size() == 64 * 64) {
        Writer pict;
        for (u32 c : picture) pict.u32v(c);
        section(kPicture, pict.b);
    }
    for (const auto& [tag, b] : other) section(tag, b);
    Writer out;
    for (const char* ch = kMagic; *ch; ++ch) out.u8v(u8(*ch));
    out.u32v(u32(body.b.size()));
    const Bytes packed = gt3r::deflate_zlib(body.b);
    out.u32v(u32(packed.size()));
    out.b.insert(out.b.end(), packed.begin(), packed.end());
    return out.b;
}

ReplayFile ReplayFile::decode(ByteSpan file) {
    const auto [size, packed] = sizes_of(file, file.size());
    // (zlib: a two-byte header, the raw stream, the checksum.)
    const Bytes body = gt3r::inflate_raw(file.subspan(18, packed - 2), size);
    Reader r{body};
    ReplayFile f;
    read_race(r, f);
    while (r.at + 8 <= body.size()) {
        const u32 tag = r.u32v(), bytes = r.u32v();
        if (r.at + u64(bytes) > body.size()) break;
        const Bytes b(body.begin() + std::ptrdiff_t(r.at), body.begin() + std::ptrdiff_t(r.at + bytes));
        r.at += bytes;
        Reader in{b};
        if (tag == kInfo) read_info(in, f);
        else if (tag == kGame) f.game = in.str();
        else if (tag == kPicture && bytes == 64 * 64 * 4) {
            for (int i = 0; i < 64 * 64; ++i) f.picture.push_back(in.u32v());
        } else f.other.emplace_back(tag, b);
    }
    return f;
}

std::optional<ReplayFile> ReplayFile::decode_start(ByteSpan first, u64 file_size) {
    const auto [size, packed] = sizes_of(first, file_size);
    constexpr size_t kBody = 2048; // (the texts of a full grid's race fit; its packed bytes in kStartBytes)
    try {
        const Bytes body = inflate_exact(first.subspan(18, std::min<size_t>(packed - 2, first.size() - 18)), std::min<size_t>(size, kBody));
        Reader r{body};
        ReplayFile f;
        read_race(r, f);
        while (r.at + 8 <= body.size()) {
            const u32 tag = r.u32v(), bytes = r.u32v();
            if (tag != kInfo && tag != kGame) {
                // (encode puts these after GAME and INFO; any other section may have them behind it.)
                if (tag != kPicture && tag != kWorldRecord && tag != kRecording) return std::nullopt;
                if (f.game.empty() && f.title.empty() && !f.mode.empty()) return std::nullopt; // (of_prologue asks for the recording)
                return f;
            }
            r.need(bytes);
            Reader in{ByteSpan(body).subspan(r.at, bytes)};
            r.at += bytes;
            if (tag == kInfo) read_info(in, f);
            else f.game = in.str();
        }
        if (body.size() == size) return f;
    } catch (const FormatError&) {
    }
    return std::nullopt;
}

} // namespace gt4r::race
