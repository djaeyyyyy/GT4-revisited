#pragma once

// Gran Turismo 4's music streams on two SPU2 voices (docs/formats/sound.md "Streams"): the IOP's
// stream module plays a PS-ADPCM ".ads" piece on core 1's voices 22 and 23, one side each, at the
// SPU2 pitch rate x 4096 / 48000 (3763 for 44.1 kHz), the voices' envelope 0x000F / 0x0000, no
// reverb send, each voice's level the stream's level x 16384 on its own side (4416 for the menus'
// 0.3 x 115 / 128 in the saved states). The SPU2's Gaussian interpolation is what the original
// sounds like: its pieces lose 1 to 6 dB from 4 kHz up against a plain resampling.
//
// Here the two voices are the shared mixer's, on its music bus. A piece is read from the VFS
// (mods included) into one buffer per side: the first two seconds at once, the rest on a thread
// of its own, a few seconds ahead of the voices (it waits while the piece is paused), so the disc
// is read a little at a time as the piece plays. play() refuses what is not PS-ADPCM (the caller
// plays it another way). With set_async_start() the first two seconds are read on that thread
// too, and the voices start once they are (a few frames later), so play() reads only the header
// on the caller's thread. A stopped piece's loader is not waited for: it ends on its own (after
// the read it is in) and is joined later.

#include "audio/voice_mixer.h"
#include "gt4r/base/types.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace gt3r {
class Vfs;
} // namespace gt3r

namespace gt4r::audio {

class StreamVoices {
public:
    StreamVoices(gt3r::VoiceMixer& mixer, gt3r::Vfs& vfs);
    ~StreamVoices();
    StreamVoices(const StreamVoices&) = delete;
    StreamVoices& operator=(const StreamVoices&) = delete;

    // Starts `path` (an .ads) from its start, stopping the piece playing; `repeat`: from the start
    // again at its end. False (and nothing playing) when the file is missing or not PS-ADPCM.
    bool play(const std::string& path, bool repeat, float level);
    void stop();
    // The race's pause: the voices hold where they are, silent.
    void pause(bool paused);
    // True from play() on while the piece sounds (with set_async_start(), also while its start is read).
    bool playing() const;
    // Ours: the first seconds read on the loader's thread (the app; the tests render the voices by hand
    // from play() on).
    void set_async_start(bool on) { async_start_ = on; }
    // The tests': called on the loader's thread of an async start once the first seconds are read,
    // before the voices are keyed; applies from the next play().
    void set_start_hook(std::function<void()> hook) { start_hook_ = std::move(hook); }

    // How far ahead of the voices the loader reads, in seconds.
    static constexpr double kAhead = 4.0;
    // The clock the loader keeps ahead of, in seconds: the steady clock when none is given (a mixer
    // rendering in real time); a mixer rendered by hand, or faster than real time, gives the time it
    // has rendered. Sampled when the voices start, pause and resume, and by the loader.
    // The callback must be safe on both threads. Applies from the next play().
    void set_clock(std::function<double()> seconds) { clock_ = std::move(seconds); }
    // Seconds of the playing piece read so far (0 when it was read whole at its start, or after
    // stop()).
    double read_seconds() const;

    // The SPU2 level of a stream's voice at `level` (the saved states' 4416 for 0.26953125).
    static s16 voice_level(float level);

private:
    // One piece, shared with its loader.
    struct Piece {
        std::mutex m; // the voices; the loader waits on cv with it
        std::condition_variable cv;
        std::atomic<bool> cancel{false};   // stopped: the loader ends, and keys no voices
        // Protected by m. Count only the intervals in which the voices run, even if
        // a whole pause or an entire playing interval fits between two loader polls.
        std::function<double()> clock;
        double played = 0, started = 0;
        bool held = false;
        double elapsed() const { return held ? played : played + (clock() - started); }
        std::atomic<bool> starting{false}; // its start being read (async)
        std::atomic<bool> ended{false};    // its loader returned
        std::atomic<size_t> read{0};       // blocks read
        bool streamed = false;             // read in parts (read_seconds)
        gt3r::VoiceId voice[2];            // (m)
        s16 level[2] = {0, 0};             // each voice's level on its side
        u16 pitch = 0x1000;
        int sides = 0;
        bool mono = false; // a one-sided piece: one voice on both sides
        double blocks_per_second = 0;
    };
    void reap(bool all);

    gt3r::VoiceMixer& mixer_;
    gt3r::Vfs& vfs_;
    std::shared_ptr<Piece> piece_;
    bool async_start_ = false;
    std::thread loader_;
    struct Retired {
        std::thread loader;
        std::shared_ptr<Piece> piece;
    };
    std::vector<Retired> retired_; // stopped pieces' loaders, joined once they end
    std::function<double()> clock_;
    std::function<void()> start_hook_;
};

} // namespace gt4r::audio
