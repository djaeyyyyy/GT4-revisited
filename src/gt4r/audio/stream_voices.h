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
// plays it another way).

#include "audio/voice_mixer.h"
#include "gt4r/base/types.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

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
    bool playing() const;

    // How far ahead of the voices the loader reads, in seconds.
    static constexpr double kAhead = 4.0;
    // The clock the loader keeps ahead of, in seconds: the steady clock when none is given (a mixer
    // rendering in real time); a mixer rendered by hand, or faster than real time, gives the time it
    // has rendered. Called on the loader's thread; applies from the next play().
    void set_clock(std::function<double()> seconds) { clock_ = std::move(seconds); }
    // Seconds of the playing piece read so far (0 when it was read whole at its start, or after
    // stop()).
    double read_seconds() const;

    // The SPU2 level of a stream's voice at `level` (the saved states' 4416 for 0.26953125).
    static s16 voice_level(float level);

private:
    void join();

    gt3r::VoiceMixer& mixer_;
    gt3r::Vfs& vfs_;
    gt3r::VoiceId voice_[2];
    s16 level_[2] = {0, 0}; // each voice's level on its side
    u16 pitch_ = 0x1000;
    int sides_ = 0;
    bool mono_ = false; // a one-sided piece: one voice on both sides
    bool paused_ = false;
    std::thread loader_;
    struct Cancel { // the loader's end, waking it where it waits ahead of the voices
        std::mutex m;
        std::condition_variable cv;
        std::atomic<bool> on{false};
    };
    std::shared_ptr<Cancel> cancel_;
    std::shared_ptr<std::atomic<bool>> held_; // paused: the loader's clock of the voices stops too
    std::shared_ptr<std::atomic<size_t>> read_; // blocks read
    double blocks_per_second_ = 0;
    std::function<double()> clock_;
};

} // namespace gt4r::audio
