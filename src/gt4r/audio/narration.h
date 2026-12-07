#pragma once

// The cars' narrations of Japan's disc (docs/formats/sound.md "The car narrations (Japan's disc)"): one spoken clip per car
// description, narration/<region>/%08d.xsp by the car's description number (db::SpecDb::description_id), Speex frames in a
// "PXSP" file. They play only when narration/<region>/narration.inf counts any (the US disc has none).
//
// A clip plays on one voice of the shared mixer (the Music bus, as the disc's other narrations): its frames are decoded
// and turned into the voice's PS-ADPCM as it plays, the first two seconds before the voice starts and the rest on a
// thread of its own ahead of it. It plays at 48,000 Hz, at its level x 0.6, and pauses and resumes where it is.
//
//   audio::Narration& n = app_sound.narration();
//   if (n.available()) n.start(db.description_id(car_label));
//   n.pause(); n.resume();         // the race's pause
//   race_sound.set_free_run_duck(n.playing());

#include "gt4r/base/types.h"

#include "audio/voice_mixer.h"

#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace gt3r {
class Vfs;
} // namespace gt3r

namespace gt4r::audio {

// narration/<region>/narration.inf: 16 bytes, "NARR", u32 1, u32 0, u32 the clips' count. nullopt when it is not one
// (Prologue's file of that name goes on with a table of its own narrations: none here).
std::optional<u32> parse_narration_count(ByteSpan file);
// A clip's file: "narration/jp/00000001.xsp".
std::string narration_clip_path(const std::string& region, u32 number);

// A "PXSP" clip: a 44-byte header ("PXSP", u32 the size after it; "form", u32 0x14 and 20 bytes; "bstm", u32 the
// stream's size) and the stream: packets of a u16 length and that many bytes, one Speex frame each.
struct SpeexClip {
    static constexpr size_t kHeaderBytes = 44;
    static constexpr int kFrameSamples = 640; // a frame of Speex's ultra-wideband mode
    static constexpr u32 kPlayRate = 48000;   // the rate the clips play at

    u32 rate = 0;                         // the form's first word (48000)
    u16 form[6] = {};                     // its six u16s (16, 1, 2, 9, 10, 3)
    u32 form_last = 0;                    // and its last word (2)
    std::vector<std::pair<u32, u16>> packets; // each frame's offset in the file and length

    // Throws FormatError when `file` is not one; a packet cut off at the end is left out.
    static SpeexClip parse(ByteSpan file);
    u64 samples() const { return u64(packets.size()) * kFrameSamples; }
};

// Speex's decoder in its ultra-wideband mode, perceptual enhancement on: one packet to 640 samples.
class SpeexFrames {
public:
    SpeexFrames();
    ~SpeexFrames();
    SpeexFrames(const SpeexFrames&) = delete;
    SpeexFrames& operator=(const SpeexFrames&) = delete;
    // Decodes one packet into `out` (kFrameSamples); false (and silence) when the packet does not decode.
    bool decode(ByteSpan packet, s16* out);

private:
    void* state_ = nullptr;
    struct Bits;
    std::unique_ptr<Bits> bits_;
};

// A whole clip decoded (mono, kFrameSamples a packet): for the tests and the tools.
std::vector<s16> decode_clip(ByteSpan file);

class Narration {
public:
    // `region`: the sound region (sound_library.h sound_region: "jp").
    Narration(gt3r::VoiceMixer& mixer, gt3r::Vfs& vfs, std::string region);
    ~Narration();
    Narration(const Narration&) = delete;
    Narration& operator=(const Narration&) = delete;

    // The index's count of clips (read once); 0 without the index. Clips play only when it is not 0.
    u32 count();
    bool available() { return count() != 0; }
    // Starts clip `number` (a car's description number) from its start, stopping the one playing. False (nothing
    // playing) when clips do not play, `number` is 0 or its clip is missing or unreadable.
    bool start(u32 number);
    void stop();
    // Holds the clip where it is, silent; resume() goes on from there.
    void pause();
    void resume();
    // A clip is sounding: started, not paused and not at its end.
    bool playing() const;
    // A clip is started and paused (not at its end).
    bool paused() const;
    // The clip played: started (number) and not stopped; 0 when none.
    u32 clip() const { return clip_; }
    // The level (1 by default); the voice plays at level x 0.6. Lands at once, a paused clip's on resuming.
    void set_level(float level);
    float level() const { return level_; }

    static constexpr float kLevel = 0.6f; // the clips' level factor

private:
    struct Job;
    bool active() const;
    void join();
    s16 voice_level() const;

    gt3r::VoiceMixer& mixer_;
    gt3r::Vfs& vfs_;
    std::string region_;
    std::optional<u32> count_;
    gt3r::VoiceId voice_;
    u32 clip_ = 0;
    float level_ = 1.0f;
    bool paused_ = false;
    std::thread decoder_;
    std::shared_ptr<std::atomic<bool>> cancel_;
};

} // namespace gt4r::audio
