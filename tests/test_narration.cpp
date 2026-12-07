// The cars' narrations of Japan's disc (audio/narration.h): the index and the PXSP clips on made-up files, then the discs of
// GT4R_DISC: Japan's clips by the cars' description numbers, one decoded and played on a mixer; none on the other discs.

#include "test_framework.h"

#include "gt4r/audio/narration.h"
#include "gt4r/formats/db/specdb.h"
#include "vfs/vfs.h"

#include <cmath>
#include <cstring>
#include <set>

using namespace gt4r;

namespace {

void put(Bytes& b, const void* p, size_t n) { b.insert(b.end(), static_cast<const u8*>(p), static_cast<const u8*>(p) + n); }
void put32(Bytes& b, u32 v) { put(b, &v, 4); }
void put16(Bytes& b, u16 v) { put(b, &v, 2); }

// A clip of `packets` (each that many bytes of `fill`), the last `cut` bytes of the stream left out.
Bytes make_clip(const std::vector<u16>& packets, size_t cut = 0) {
    Bytes stream;
    for (u16 n : packets) {
        put16(stream, n);
        stream.insert(stream.end(), n, u8(0xA5));
    }
    stream.resize(stream.size() - cut);
    Bytes b;
    put(b, "PXSP", 4), put32(b, u32(36 + stream.size()));
    put(b, "form", 4), put32(b, 0x14), put32(b, 48000);
    for (u16 v : {16, 1, 2, 9, 10, 3}) put16(b, v);
    put32(b, 2);
    put(b, "bstm", 4), put32(b, u32(stream.size()));
    b.insert(b.end(), stream.begin(), stream.end());
    return b;
}

Disc* release_disc(const char* serial) {
    for (const std::unique_ptr<Disc>& d : test::discs())
        if (d->info().serial == serial) return d.get();
    return nullptr;
}

double rms(const s16* s, size_t n, size_t step = 1) {
    double e = 0;
    size_t count = 0;
    for (size_t i = 0; i < n; i += step, ++count) e += double(s[i]) * s[i];
    return count ? std::sqrt(e / double(count)) : 0.0;
}

} // namespace

TEST(narration_index_and_clip_header) {
    Bytes inf;
    put(inf, "NARR", 4), put32(inf, 1), put32(inf, 0), put32(inf, 493);
    CHECK(audio::parse_narration_count(inf) == 493u);
    Bytes longer = inf;
    put32(longer, 0x38); // (Prologue's file goes on with its own table)
    CHECK(!audio::parse_narration_count(longer));
    CHECK(!audio::parse_narration_count(Bytes(16, 0)));
    CHECK(audio::narration_clip_path("jp", 1) == "narration/jp/00000001.xsp");
    CHECK(audio::narration_clip_path("jp", 554) == "narration/jp/00000554.xsp");

    // The packets: a u16 length and that many bytes each; one cut off at the end is left out.
    const Bytes file = make_clip({110, 3, 76}, 10);
    const audio::SpeexClip c = audio::SpeexClip::parse(file);
    CHECK(c.rate == 48000);
    CHECK(c.form[0] == 16 && c.form[1] == 1 && c.form[2] == 2 && c.form[3] == 9 && c.form[4] == 10 && c.form[5] == 3);
    CHECK(c.form_last == 2);
    CHECK(c.packets.size() == 2);
    CHECK(c.packets[0] == std::make_pair(u32(46), u16(110)));
    CHECK(c.packets[1] == std::make_pair(u32(158), u16(3)));
    CHECK(c.samples() == 2u * 640u);
    CHECK(audio::SpeexClip::parse(make_clip({})).packets.empty());
    bool threw = false;
    try {
        Bytes bad = file;
        std::memcpy(bad.data(), "PXSQ", 4);
        audio::SpeexClip::parse(bad);
    } catch (const FormatError&) {
        threw = true;
    }
    CHECK(threw);
}

// Japan's disc: 493 clips, one for every non-zero description number of CAR_NAME_japanese (712 of 714 cars), clips 439,
// 535 and 554 no car's; clip 1 (the Audi S4 '98's) is 13,801 frames and plays on a voice, pausing and resuming in place.
TEST(disc_narration_japan) {
    Disc* disc = release_disc("SCPS_170.01");
    if (!disc) SKIP("needs Gran Turismo 4 (Japan), SCPS-17001 (GT4R_DISC)");
    gt3r::Vfs vfs(&disc->volume());
    gt3r::VoiceMixer mixer;
    audio::Narration n(mixer, vfs, "jp");
    CHECK(n.count() == 493);
    CHECK(n.available());

    std::set<u32> clips;
    for (const std::string& name : vfs.list_dir("narration/jp/"))
        if (name.size() == 12 && name.compare(8, 4, ".xsp") == 0) clips.insert(u32(std::stoul(name.substr(0, 8))));
    CHECK(clips.size() == 493);

    db::SpecDb db([&](const std::string& path) { return vfs.read(path); }, [&](const std::string& dir) { return vfs.list_dir(dir); },
                  "japanese");
    const db::Labels* cars = db.labels("CAR_NAME_japanese");
    CHECK(cars != nullptr);
    if (!cars) return;
    std::set<u32> used;
    std::vector<std::string> none;
    for (const auto& [label, id] : cars->entries) {
        const u32 number = db.description_id(label);
        if (number == 0) {
            none.push_back(label);
            continue;
        }
        used.insert(number);
        if (!clips.count(number)) std::printf("  no clip for %s (%u)\n", label.c_str(), unsigned(number));
        CHECK(clips.count(number) == 1);
    }
    CHECK(cars->entries.size() == 714);
    CHECK(none.size() == 2);
    CHECK(std::set<std::string>(none.begin(), none.end()) == std::set<std::string>({"pontiac_vibe_gt_02", "ford_gt_no_stripe_05"}));
    std::vector<u32> unused;
    for (u32 c : clips)
        if (!used.count(c)) unused.push_back(c);
    CHECK(unused == std::vector<u32>({439, 535, 554}));
    CHECK(db.description_id("s4_98") == 1);
    CHECK(db.description_id("no_such_car") == 0);

    // Every clip's header is the same.
    int same = 0;
    for (u32 c : clips) {
        const std::optional<gt3r::Vfs::Stream> s = vfs.open_stream(audio::narration_clip_path("jp", c));
        if (!s || s->size < audio::SpeexClip::kHeaderBytes) continue;
        Bytes head(audio::SpeexClip::kHeaderBytes);
        s->read(0, head.data(), head.size());
        const bool sized = rd32(head, 4) == s->size - 8 && rd32(head, 0x28) == s->size - audio::SpeexClip::kHeaderBytes;
        head.resize(0x24);
        const Bytes form = make_clip({});
        if (sized && std::memcmp(head.data() + 8, form.data() + 8, 0x1C) == 0 && std::memcmp(head.data(), "PXSP", 4) == 0) ++same;
    }
    CHECK(same == 493);

    // Clip 1 decoded: 13,801 frames of 640 samples, every packet whole and decoding, not silent.
    const std::optional<Bytes> file = vfs.read(audio::narration_clip_path("jp", 1));
    CHECK(file.has_value());
    if (!file) return;
    const audio::SpeexClip clip = audio::SpeexClip::parse(*file);
    CHECK(clip.packets.size() == 13801);
    CHECK(clip.packets.back().first + clip.packets.back().second == file->size());
    std::vector<s16> pcm(audio::SpeexClip::kFrameSamples);
    {
        audio::SpeexFrames speex;
        int bad = 0;
        for (const auto& [at, size] : clip.packets) bad += !speex.decode(ByteSpan(*file).subspan(at, size), pcm.data());
        CHECK(bad == 0);
    }
    const std::vector<s16> all = audio::decode_clip(*file);
    CHECK(all.size() == 13801u * 640u);
    const double loud = rms(all.data(), all.size());
    std::printf("  clip 1: %.1f s at 48 kHz, rms %.0f\n", double(all.size()) / 48000.0, loud);
    CHECK(loud > 1000);

    // Played: on the mixer at the level x 0.6 (and the mixer's own output trim, 0.5), close to the decoded samples.
    CHECK(!n.start(0));
    CHECK(n.start(1));
    CHECK(n.playing() && !n.paused() && n.clip() == 1);
    const size_t half = gt3r::VoiceMixer::kRate / 2;
    std::vector<s16> out(half * 2);
    mixer.mix(out.data(), half);
    const double gain = double(audio::Narration::kLevel) * gt3r::VoiceMixer::kOutputTrim;
    double best = 1e30, power = 0;
    for (size_t i = 0; i < half; ++i) power += std::pow(all[i] * gain, 2);
    for (int lag = 0; lag <= 8; ++lag) {
        double err = 0;
        for (size_t i = 64; i < half; ++i) err += std::pow(out[i * 2] - all[i - size_t(lag)] * gain, 2);
        best = std::min(best, err);
    }
    const double snr = 10 * std::log10(power / std::max(best, 1.0));
    std::printf("  played against decoded: %.1f dB\n", snr);
    CHECK(snr > 15);
    CHECK(rms(out.data(), out.size(), 2) > 0.2 * loud * gain);
    CHECK(out[0] == out[1] && out[1000] == out[1001]); // (one side as the other)

    // Paused: silent, held in place; resumed from there.
    n.pause();
    CHECK(!n.playing() && n.paused());
    std::vector<s16> quiet(4800 * 2);
    mixer.mix(quiet.data(), 4800);
    CHECK(rms(quiet.data() + 1024, quiet.size() - 1024) < 1.0);
    n.resume();
    CHECK(n.playing() && !n.paused());
    mixer.mix(out.data(), half);
    double err = 0, p2 = 0;
    for (size_t i = 64; i < half; ++i) {
        const double want = all[half + i] * gain;
        double e = 1e30;
        for (int lag = 0; lag <= 8; ++lag) e = std::min(e, std::pow(out[i * 2] - all[half + i - size_t(lag)] * gain, 2));
        err += e, p2 += want * want;
    }
    CHECK(10 * std::log10(p2 / std::max(err, 1.0)) > 15);

    // To its end: the voice stops there.
    std::vector<s16> rest(48000 * 2);
    for (int s = 0; s < 200 && n.playing(); ++s) mixer.mix(rest.data(), 48000);
    CHECK(!n.playing() && !n.paused());
    CHECK(n.start(1));
    n.stop();
    CHECK(!n.playing() && n.clip() == 0);
}

// The other discs: no clips play (the US disc's index counts none; Prologue's file is another index).
TEST(disc_narration_none) {
    int discs = 0;
    for (const std::unique_ptr<Disc>& d : test::discs()) {
        if (d->info().serial == "SCPS_170.01") continue;
        ++discs;
        gt3r::Vfs vfs(&d->volume());
        gt3r::VoiceMixer mixer;
        audio::Narration n(mixer, vfs, d->info().game == Game::GT4 && d->info().serial == "SCUS_973.28" ? "us" : "jp");
        CHECK(!n.available());
        CHECK(!n.start(1));
        if (d->info().serial == "SCUS_973.28") CHECK(vfs.exists("narration/us/narration.inf"));
    }
    if (!discs) SKIP("no disc");
}
