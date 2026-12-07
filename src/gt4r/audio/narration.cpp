#include "gt4r/audio/narration.h"

#include "base/log.h"
#include "gt4r/formats/sound/inst_bank.h"
#include "vfs/vfs.h"

#include <speex/speex.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace gt4r::audio {

namespace {

constexpr u8 kEnd = 0x01;                  // a PS-ADPCM frame's end flag (no repeat: the voice stops there)
constexpr size_t kAdpcmSamples = 28;       // samples in a PS-ADPCM frame
constexpr size_t kAdpcmBytes = 16;
constexpr size_t kAtOnce = 150;            // packets decoded before the voice starts (2 s)
constexpr size_t kChunk = 75;              // packets the thread decodes at a time (1 s)
constexpr u16 kAdsr1 = 0x000F, kAdsr2 = 0x0000;

// PS-ADPCM's prediction filters (coefficients / 64).
constexpr s32 kFilters[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};

// One PS-ADPCM frame of `in`, the filter and shift that decode closest, from the decoder's history `h1`, `h2` (updated):
// a clip's frames are made a piece at a time, each from where the last left the decoder.
void encode_frame(const s16* in, u8* out, u8 flags, s32& h1, s32& h2) {
    s64 best_err = -1;
    u8 best[kAdpcmBytes] = {};
    s32 best_h1 = h1, best_h2 = h2;
    for (int filter = 0; filter < 5; ++filter)
        for (int shift = 0; shift <= 12; ++shift) {
            const s32 f0 = kFilters[filter][0], f1 = kFilters[filter][1];
            s32 a = h1, b = h2;
            u8 frame[kAdpcmBytes] = {};
            frame[0] = u8(filter << 4 | shift);
            s64 err = 0;
            bool worse = false;
            for (size_t i = 0; i < kAdpcmSamples; ++i) {
                const s32 pred = (a * f0 + b * f1 + 32) >> 6;
                // A nibble n decodes to (n << 12) >> shift: the nearest one.
                const s32 diff = s32(in[i]) - pred;
                const s32 step = 1 << (12 - shift);
                s32 n = diff >= 0 ? (diff + step / 2) / step : -((-diff + step / 2) / step);
                n = std::clamp(n, -8, 7);
                const s32 v = std::clamp((s32(s16(u16(n << 12))) >> shift) + pred, -32768, 32767);
                const s64 e = s64(v) - in[i];
                err += e * e;
                b = a;
                a = v;
                frame[2 + i / 2] |= u8((n & 0xF) << ((i & 1) * 4));
                if (best_err >= 0 && err >= best_err) {
                    worse = true;
                    break;
                }
            }
            if (!worse) {
                best_err = err;
                std::memcpy(best, frame, kAdpcmBytes);
                best_h1 = a, best_h2 = b;
            }
        }
    best[1] = flags;
    std::memcpy(out, best, kAdpcmBytes);
    h1 = best_h1, h2 = best_h2;
}

} // namespace

std::optional<u32> parse_narration_count(ByteSpan file) {
    if (file.size() != 16 || !gt3r::has_magic(file, "NARR") || rd32(file, 4) != 1 || rd32(file, 8) != 0) return std::nullopt;
    return rd32(file, 12);
}

std::string narration_clip_path(const std::string& region, u32 number) {
    char name[16];
    std::snprintf(name, sizeof name, "%08u", unsigned(number));
    return "narration/" + region + "/" + name + ".xsp";
}

SpeexClip SpeexClip::parse(ByteSpan file) {
    if (file.size() < kHeaderBytes || !gt3r::has_magic(file, "PXSP") || std::memcmp(file.data() + 8, "form", 4) != 0 ||
        rd32(file, 12) != 0x14 || std::memcmp(file.data() + 0x24, "bstm", 4) != 0)
        throw FormatError("not a PXSP clip");
    SpeexClip c;
    c.rate = rd32(file, 0x10);
    for (int i = 0; i < 6; ++i) c.form[i] = rd16(file, 0x14 + 2 * size_t(i));
    c.form_last = rd32(file, 0x20);
    const u64 end = std::min<u64>(kHeaderBytes + u64(rd32(file, 0x28)), file.size());
    for (u64 at = kHeaderBytes; at + 2 <= end;) {
        const u16 n = rd16(file, size_t(at));
        if (at + 2 + n > end) break;
        c.packets.emplace_back(u32(at + 2), n);
        at += 2 + u64(n);
    }
    return c;
}

struct SpeexFrames::Bits {
    SpeexBits bits;
};

SpeexFrames::SpeexFrames() : bits_(std::make_unique<Bits>()) {
    state_ = speex_decoder_init(speex_lib_get_mode(SPEEX_MODEID_UWB));
    int on = 1;
    speex_decoder_ctl(state_, SPEEX_SET_ENH, &on);
    speex_bits_init(&bits_->bits);
}

SpeexFrames::~SpeexFrames() {
    speex_bits_destroy(&bits_->bits);
    if (state_) speex_decoder_destroy(state_);
}

bool SpeexFrames::decode(ByteSpan packet, s16* out) {
    speex_bits_read_from(&bits_->bits, reinterpret_cast<const char*>(packet.data()), int(packet.size()));
    static_assert(sizeof(spx_int16_t) == sizeof(s16));
    if (speex_decode_int(state_, &bits_->bits, reinterpret_cast<spx_int16_t*>(out)) == 0) return true;
    std::fill(out, out + SpeexClip::kFrameSamples, s16(0));
    return false;
}

std::vector<s16> decode_clip(ByteSpan file) {
    const SpeexClip clip = SpeexClip::parse(file);
    std::vector<s16> out(clip.samples());
    SpeexFrames speex;
    for (size_t i = 0; i < clip.packets.size(); ++i)
        speex.decode(file.subspan(clip.packets[i].first, clip.packets[i].second), out.data() + i * SpeexClip::kFrameSamples);
    return out;
}

// A clip on its way to the voice: its packets decoded in order and made into the voice's frames.
struct Narration::Job {
    Bytes file;
    SpeexClip clip;
    std::shared_ptr<Bytes> adpcm;
    SpeexFrames speex;
    size_t packet = 0;       // the next packet to decode
    size_t frame = 0;        // the next PS-ADPCM frame to make
    size_t frames = 0;       // all of them
    s16 held[kAdpcmSamples]; // samples waiting for a whole frame
    size_t held_count = 0;
    s32 h1 = 0, h2 = 0;

    void put(const s16* pcm, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            held[held_count++] = pcm[i];
            if (held_count == kAdpcmSamples) flush();
        }
    }
    void flush() {
        if (frame >= frames) return;
        std::fill(held + held_count, held + kAdpcmSamples, s16(0));
        encode_frame(held, adpcm->data() + frame * kAdpcmBytes, frame + 1 == frames ? kEnd : 0, h1, h2);
        ++frame;
        held_count = 0;
    }
    // Decodes up to packet `until` (the end: the last frame made too).
    void run(size_t until) {
        s16 pcm[SpeexClip::kFrameSamples];
        until = std::min(until, clip.packets.size());
        for (; packet < until; ++packet) {
            speex.decode(ByteSpan(file).subspan(clip.packets[packet].first, clip.packets[packet].second), pcm);
            put(pcm, SpeexClip::kFrameSamples);
        }
        if (packet == clip.packets.size() && held_count) flush();
    }
};

Narration::Narration(gt3r::VoiceMixer& mixer, gt3r::Vfs& vfs, std::string region) : mixer_(mixer), vfs_(vfs), region_(std::move(region)) {}

Narration::~Narration() { stop(); }

u32 Narration::count() {
    if (!count_) {
        const std::optional<Bytes> inf = region_.empty() ? std::nullopt : vfs_.read("narration/" + region_ + "/narration.inf");
        count_ = inf ? parse_narration_count(*inf).value_or(0) : 0;
    }
    return *count_;
}

void Narration::join() {
    if (cancel_) cancel_->store(true);
    if (decoder_.joinable()) decoder_.join();
    cancel_.reset();
}

void Narration::stop() {
    join();
    if (voice_.valid()) mixer_.stop(voice_);
    voice_ = {};
    clip_ = 0;
    paused_ = false;
}

s16 Narration::voice_level() const { return s16(std::clamp(int(std::max(level_ * kLevel, 0.0f) * 16384.0f), 0, 0x3FFF)); }

bool Narration::start(u32 number) {
    stop();
    if (number == 0 || !available()) return false;
    const std::string path = narration_clip_path(region_, number);
    auto job = std::make_shared<Job>();
    try {
        std::optional<Bytes> file = vfs_.read(path);
        if (!file) return false;
        job->file = std::move(*file);
        job->clip = SpeexClip::parse(job->file);
    } catch (const std::exception& e) {
        LOG_WARN("Sound: cannot read %s: %s", path.c_str(), e.what());
        return false;
    }
    if (job->clip.packets.empty()) return false;
    job->frames = size_t((job->clip.samples() + kAdpcmSamples - 1) / kAdpcmSamples);
    job->adpcm = std::make_shared<Bytes>(job->frames * kAdpcmBytes, u8(0));
    (*job->adpcm)[(job->frames - 1) * kAdpcmBytes + 1] = kEnd;
    job->run(kAtOnce);

    gt3r::VoiceParams p;
    p.data = job->adpcm;
    p.pitch = sound::game_pitch_for_spu(u16(SpeexClip::kPlayRate * 4096 / 48000)); // (the SPU2's 0x1000: 48 kHz)
    p.vol_l = p.vol_r = voice_level();
    p.adsr1 = kAdsr1, p.adsr2 = kAdsr2;
    p.bus = gt3r::VoiceBus::Music;
    voice_ = mixer_.key_on(p);
    if (!voice_.valid()) return false;
    clip_ = number;

    // The rest ahead of the voice. Each piece is handed over through the mixer's lock (playing()), which the mixer takes
    // before it renders a block.
    if (job->packet < job->clip.packets.size()) {
        cancel_ = std::make_shared<std::atomic<bool>>(false);
        decoder_ = std::thread([this, job, cancel = cancel_, voice = voice_] {
            while (job->packet < job->clip.packets.size() && !cancel->load()) {
                job->run(job->packet + kChunk);
                (void)mixer_.playing(voice);
            }
        });
    }
    return true;
}

bool Narration::active() const { return voice_.valid() && mixer_.playing(voice_); }

void Narration::pause() {
    if (paused_ || !active()) return;
    paused_ = true;
    mixer_.set_volume(voice_, 0, 0);
    mixer_.set_pitch(voice_, 0);
}

void Narration::resume() {
    if (!paused_) return;
    paused_ = false;
    if (!active()) return;
    mixer_.set_pitch(voice_, sound::game_pitch_for_spu(u16(SpeexClip::kPlayRate * 4096 / 48000)));
    mixer_.set_volume(voice_, voice_level(), voice_level());
}

bool Narration::playing() const { return !paused_ && active(); }

bool Narration::paused() const { return paused_ && active(); }

void Narration::set_level(float level) {
    level_ = level;
    if (!paused_ && active()) mixer_.set_volume(voice_, voice_level(), voice_level());
}

} // namespace gt4r::audio
