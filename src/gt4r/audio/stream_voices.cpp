#include "gt4r/audio/stream_voices.h"

#include "base/log.h"
#include "formats/ads.h"
#include "gt4r/audio/sound_driver.h"
#include "gt4r/formats/sound/inst_bank.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <optional>


namespace gt4r::audio {

namespace {

constexpr u32 kAdpcm = 0x10;
constexpr u8 kLoopStart = 0x04, kEnd = 0x01, kEndRepeat = 0x03;
constexpr u16 kAdsr1 = 0x000F, kAdsr2 = 0x0000; // (the stream's two voices in the saved states)
constexpr double kAtOnce = 2.0;                 // seconds read before the voices start
constexpr size_t kChunk = 64;                   // blocks the loader reads at a time

} // namespace

StreamVoices::StreamVoices(gt3r::VoiceMixer& mixer, gt3r::Vfs& vfs) : mixer_(mixer), vfs_(vfs) {}

StreamVoices::~StreamVoices() {
    stop();
    reap(true);
}

s16 StreamVoices::voice_level(float level) { return s16(std::clamp(int(std::max(level, 0.0f) * 16384.0f), 0, 0x3FFF)); }

void StreamVoices::reap(bool all) {
    for (size_t i = 0; i < retired_.size();) {
        if (all || retired_[i].piece->ended.load()) {
            if (retired_[i].loader.joinable()) retired_[i].loader.join();
            retired_.erase(retired_.begin() + std::ptrdiff_t(i));
        } else {
            ++i;
        }
    }
}

void StreamVoices::stop() {
    if (const std::shared_ptr<Piece> p = std::move(piece_)) {
        {
            std::lock_guard<std::mutex> lock(p->m);
            p->cancel = true;
            for (gt3r::VoiceId& v : p->voice) {
                if (v.valid()) mixer_.stop(v);
                v = {};
            }
        }
        p->cv.notify_all(); // (a loader waiting ahead of the voices ends at once; one reading ends after its read)
        if (loader_.joinable()) retired_.push_back({std::move(loader_), p});
    }
    reap(false);
}

namespace {

// A piece opened: its stream, one buffer a side (block k of side c is the body's block k x sides + c) and how to fill them.
struct Opened {
    std::shared_ptr<gt3r::Vfs::Stream> stream;
    std::array<std::shared_ptr<Bytes>, 2> side;
    std::function<void(size_t k0, size_t k1)> load; // blocks [k0, k1) of each side
    size_t sides = 0, blocks = 0, first = 0;          // first: the blocks read before the voices start
    u16 pitch = 0;
    double blocks_per_second = 0;
};

// Opens `path` (an .ads): the file, its header, the buffers. None when it is missing or not PS-ADPCM.
std::optional<Opened> open_piece(gt3r::Vfs& vfs, const std::string& path, bool repeat) {
    std::optional<gt3r::Vfs::Stream> s = vfs.open_stream(path);
    if (!s || s->size < gt3r::AdsHeader::kHeaderBytes) return std::nullopt;
    gt3r::AdsHeader h;
    try {
        Bytes head(gt3r::AdsHeader::kHeaderBytes);
        s->read(0, head.data(), head.size());
        h = gt3r::AdsHeader::parse(head);
    } catch (const std::exception&) {
        return std::nullopt;
    }
    if (h.codec != kAdpcm || h.channels < 1 || h.channels > 2 || h.interleave == 0 || h.interleave % 16 || h.sample_rate == 0) return std::nullopt;
    if (h.body_offset >= s->size) return std::nullopt;
    const u64 size = std::min<u64>(h.body_size, s->size - h.body_offset);
    Opened o;
    const size_t il = h.interleave, sides = h.channels;
    o.sides = sides;
    o.blocks = size_t(size / (il * sides));
    if (o.blocks == 0) return std::nullopt;
    o.stream = std::make_shared<gt3r::Vfs::Stream>(std::move(*s));
    for (size_t c = 0; c < sides; ++c) o.side[c] = std::make_shared<Bytes>(o.blocks * il, u8(0));
    o.load = [from = o.stream, side = o.side, sides, il, blocks = o.blocks, body = h.body_offset, repeat](size_t k0, size_t k1) {
        for (size_t k = k0; k < k1; ++k)
            for (size_t c = 0; c < sides; ++c) {
                u8* to = side[c]->data() + k * il;
                from->read(body + (k * sides + c) * il, to, il);
                for (size_t f = 0; f < il; f += 16) to[f + 1] = 0; // (the IOP's ring buffer's flags: none here)
                if (k == 0 && repeat) to[1] = kLoopStart;
                if (k + 1 == blocks) to[il - 16 + 1] = repeat ? kEndRepeat : kEnd;
            }
    };
    const double per_second = double(h.sample_rate) / 28.0 * 16.0; // bytes a side
    o.first = std::min(o.blocks, size_t(std::ceil(kAtOnce * per_second / double(il))) + 1);
    o.blocks_per_second = per_second / double(il);
    // The voices: the SPU2 pitch rate x 4096 / 48000.
    o.pitch = sound::game_pitch_for_spu(u16(std::min<u32>(u32(u64(h.sample_rate) * 4096 / 48000), 0x3FFF)));
    return o;
}

} // namespace

bool StreamVoices::play(const std::string& path, bool repeat, float level) {
    stop();
    const std::shared_ptr<Piece> piece = std::make_shared<Piece>();
    piece->clock = clock_ ? clock_ : [] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    };
    const s16 v = voice_level(level);
    piece->level[0] = piece->level[1] = v;
    // Takes the opened piece's shape (with the piece's lock held).
    const auto shape = [](Piece& p, const Opened& o) {
        p.pitch = o.pitch;
        p.mono = o.sides == 1;
        p.sides = int(o.sides);
        p.blocks_per_second = o.blocks_per_second;
        p.streamed = o.first < o.blocks;
    };
    // Keys the voices (with the piece's lock held), each side's level on its side, silent and still while the piece is held.
    const auto key = [this](Piece& p, const Opened& o) {
        const bool held = p.held;
        for (int c = 0; c < p.sides; ++c) {
            gt3r::VoiceParams vp;
            vp.data = o.side[size_t(c)];
            vp.start = 0;
            vp.pitch = held ? 0 : p.pitch;
            vp.vol_l = held ? 0 : p.mono || c == 0 ? p.level[c] : 0;
            vp.vol_r = held ? 0 : p.mono || c == 1 ? p.level[c] : 0;
            vp.adsr1 = kAdsr1, vp.adsr2 = kAdsr2;
            vp.reverb = false;
            vp.priority = 0; // (the stream's voices are its own, never another sound's)
            vp.bus = gt3r::VoiceBus::Music;
            p.voice[c] = key_stream_voice(mixer_, c, vp);
        }
        p.started = p.clock();
        return p.voice[0].valid();
    };

    // An async start of the disc's own piece: everything on the loader, the file's opening too (the disc's pieces are all
    // PS-ADPCM; a mod's file, which may not be, is opened here, so that the caller can play it another way).
    const bool whole_async = async_start_ && vfs_.source_of(path) == "disc";
    std::optional<Opened> opened;
    if (!whole_async) {
        opened = open_piece(vfs_, path, repeat);
        if (!opened) return false;
    }
    const bool async = async_start_;
    if (!async) {
        try {
            opened->load(0, opened->first);
        } catch (const std::exception& e) {
            LOG_WARN("Sound: cannot read %s: %s", path.c_str(), e.what());
            return false;
        }
        std::lock_guard<std::mutex> lock(piece->m);
        shape(*piece, *opened);
        if (!key(*piece, *opened)) {
            for (gt3r::VoiceId& vo : piece->voice)
                if (vo.valid()) mixer_.stop(vo);
            return false;
        }
        piece->read = opened->first;
    } else {
        piece->starting = true;
    }
    piece_ = piece;
    if (!async && opened->first >= opened->blocks) return true;

    // The rest ahead of the voices (with an async start, the start too, then the voices; the disc's piece opened there
    // first). Each chunk is handed over through the mixer's lock (playing()), which the mixer takes before it renders a block.
    loader_ = std::thread([this, opened, key, shape, async, repeat, hook = start_hook_, piece, path]() mutable {
        try {
            gt3r::VoiceId voice;
            if (async) {
                if (!opened) opened = open_piece(vfs_, path, repeat);
                if (!opened) {
                    LOG_WARN("Sound: %s: missing, or not PS-ADPCM", path.c_str());
                    piece->starting = false;
                    piece->ended = true;
                    return;
                }
                opened->load(0, opened->first);
                if (hook) hook();
                bool keyed = false;
                {
                    std::lock_guard<std::mutex> lock(piece->m);
                    shape(*piece, *opened);
                    if (!piece->cancel.load()) keyed = key(*piece, *opened), voice = piece->voice[0];
                }
                piece->read = opened->first;
                piece->starting = false;
                if (!keyed) {
                    piece->ended = true;
                    return;
                }
            } else {
                std::lock_guard<std::mutex> lock(piece->m);
                voice = piece->voice[0];
            }
            const size_t blocks = opened->blocks;
            const double blocks_per_second = opened->blocks_per_second;
            for (size_t k = opened->first; k < blocks && !piece->cancel.load();) {
                std::unique_lock<std::mutex> lock(piece->m);
                const size_t due = size_t(std::ceil((piece->elapsed() + kAhead) * blocks_per_second));
                if (k >= due) {
                    piece->cv.wait_for(lock, std::chrono::milliseconds(100), [&piece] { return piece->cancel.load(); });
                    continue;
                }
                lock.unlock();
                const size_t k1 = std::min({blocks, k + kChunk, due});
                opened->load(k, k1);
                (void)mixer_.playing(voice);
                k = k1;
                piece->read = k;
            }
        } catch (const std::exception& e) {
            LOG_WARN("Sound: cannot read %s: %s", path.c_str(), e.what());
        }
        piece->starting = false;
        piece->ended = true;
    });
    return true;
}

void StreamVoices::pause(bool paused) {
    if (!piece_) return;
    Piece& p = *piece_;
    std::lock_guard<std::mutex> lock(p.m);
    if (paused == p.held) return;
    if (p.voice[0].valid()) {
        if (paused) p.played = p.elapsed();
        else p.started = p.clock();
    }
    p.held = paused; // A pending async start keys the voices in this state.
    for (int c = 0; c < p.sides; ++c) {
        if (!p.voice[c].valid()) continue;
        if (paused) {
            mixer_.set_volume(p.voice[c], 0, 0);
            mixer_.set_pitch(p.voice[c], 0);
        } else {
            mixer_.set_pitch(p.voice[c], p.pitch);
            mixer_.set_volume(p.voice[c], p.mono || c == 0 ? p.level[c] : 0, p.mono || c == 1 ? p.level[c] : 0);
        }
    }
}

double StreamVoices::read_seconds() const {
    if (!piece_) return 0.0;
    std::lock_guard<std::mutex> lock(piece_->m);
    return piece_->streamed ? double(piece_->read.load()) / piece_->blocks_per_second : 0.0;
}

bool StreamVoices::playing() const {
    if (!piece_) return false;
    if (piece_->starting.load()) return true;
    std::lock_guard<std::mutex> lock(piece_->m);
    for (int c = 0; c < piece_->sides; ++c)
        if (piece_->voice[c].valid() && mixer_.playing(piece_->voice[c])) return true;
    return false;
}

} // namespace gt4r::audio
