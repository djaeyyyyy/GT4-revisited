#pragma once

// The disc's sound files by what the game calls them: the effect banks and their index
// (sound/gt4se.inf), the sequenced music's groups (music/<region>/mid.inf) and the streamed
// music's (bgm/<region>/ads.inf), read through the file layer when first asked for, or ahead
// on a thread of the library's own (preload(), load_music_bank()), so that a frame does not wait
// for the disc. The banks are read without the library's lock held: a caller asking for a bank
// another thread is reading waits for that read; other questions are answered meanwhile.

#include "gt4r/formats/sound/inst_bank.h"
#include "gt4r/formats/sound/sound_index.h"
#include "gt4r/formats/sound/sqt.h"

#include <array>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace gt3r {
class Vfs;
}

namespace gt4r::audio {

// GT4R_SOUND_LOG set: the streams and the race's single effects are logged as they start (a check of the app without sound).
bool sound_log();
// GT4R_SOUND_LOG=players: also every car's three layer players' inputs each step, one line a car ("Sound players: <step>
// <car> <revs> <left> <right> <Doppler> ..." for the engine, the exhaust and the wind, then the car's distance from the
// camera), to set beside the original's players read while it runs.
bool sound_log_players();


// The folder of the disc's region under music/, bgm/ and narration/ ("us", "jp"): the one that
// holds a music index. Empty when the disc has none.
std::string sound_region(gt3r::Vfs& vfs);

// A bank of the sequenced music with its sequences.
struct MusicBank {
    std::shared_ptr<const sound::InstBank> bank;
    std::shared_ptr<const sound::SqtBank> sequences;
    explicit operator bool() const { return bank && sequences; }
};

// One piece of the sequenced music as the index names it.
struct MusicPiece {
    std::string group;  // "map"
    std::string file;   // the bank's path without its extension: "music/us/map"
    int number = 0;     // the sequence in the bank
    std::string title;  // the index's source name ("gt4mn-02.mid")
    std::string artist;
};

class SoundLibrary {
public:
    // `region`: sound_region()'s answer; empty to look for it.
    explicit SoundLibrary(gt3r::Vfs& vfs, std::string region = {});
    ~SoundLibrary();
    SoundLibrary(const SoundLibrary&) = delete;
    SoundLibrary& operator=(const SoundLibrary&) = delete;

    const std::string& region() const { return region_; }
    // Reads the indexes, the mix levels and the effect banks on the library's thread (the app, as a
    // disc opens): the menus' first sounds then find them in memory.
    void preload();
    // The tests': called with each file's path before it is read (on the thread reading it).
    void set_read_hook(std::function<void(const std::string&)> hook) { read_hook_ = std::move(hook); }

    // --- effects ---
    const sound::EffectIndex& effects();
    float effect_gain(const std::string& name) const;
    // An effect bank by its number in the index; null when the disc has none. The shutter
    // bank (4) is the one chosen with set_shutter().
    std::shared_ptr<const sound::InstBank> effect_bank(int bank);
    // The camera whose shutter sound bank 4 holds: "" for sound/gt4shutter.ins, else the
    // type's letter or name as the game appends it ("typea": sound/gt4shuttertypea.ins).
    void set_shutter(const std::string& type);
    // The mix levels (sound/sdvol.dat); every level 1 without the file.
    const sound::VolumeTable& levels();

    // --- sequenced music ---
    // The groups' names in the index's order ("home", "powerspeed", "race", ...). A disc with
    // the earlier index (bgmmid.inf: one bank for every piece) has one group per name.
    const std::vector<std::string>& music_groups();
    int music_group(const std::string& name); // any case; -1 when there is none
    // The pieces of a group, in order.
    std::vector<MusicPiece> music_pieces(int group);
    // The bank a group's pieces are in (each bank read is kept).
    MusicBank music_bank(int group);
    MusicBank music_bank(const std::string& file);
    // A bank read already (none: not read yet, or not on the disc).
    std::optional<MusicBank> loaded_music_bank(const std::string& file);
    // Reads a bank on the library's thread, ahead of the effect banks preload() has waiting, then
    // calls `done` there with it (empty: not on the disc).
    void load_music_bank(const std::string& file, std::function<void(MusicBank)> done);

    // --- streamed music ---
    // The streamed index's groups (sound_index.h stream_group_name) and their pieces.
    const sound::MusicIndex& streams();
    // The file of piece `number` of a group ("bgm/us/photo_01.ads"); `intro`: its short
    // version ("bgm/us/i_photo_01.ads"). The number wraps at the group's count; empty for a missing or
    // empty group or a negative number.
    std::string stream_file(int group, int number, bool intro = false);
    // A narration's file: the one narration/<region>/narration.inf names for the code (Prologue's "l0p0001":
    // "narration/jp/l0p0001p.ads"), else the code's own ("narration/us/l0p0001e.ads").
    std::string narration_file(const std::string& code);

private:
    void load_music_index();
    std::optional<Bytes> read(const std::string& path) const;
    // Work for the library's thread (started with the first); `first`: ahead of the work waiting.
    void post(std::function<void()> job, bool first = false);

    gt3r::Vfs& vfs_;
    std::string region_;
    std::mutex mutex_;
    std::optional<sound::EffectIndex> effects_;
    std::array<std::shared_ptr<const sound::InstBank>, sound::kEffectBanks> banks_{};
    enum class Load : u8 { No, Reading, Done };
    std::array<Load, sound::kEffectBanks> bank_load_{};
    std::array<u32, sound::kEffectBanks> bank_generation_{}; // (set_shutter: a read of the bank before it is dropped)
    std::condition_variable loaded_;                         // a bank's read ended
    std::string shutter_;
    std::optional<sound::VolumeTable> levels_;
    bool music_tried_ = false;
    std::vector<std::string> groups_;
    std::vector<std::vector<MusicPiece>> pieces_;
    std::map<std::string, std::optional<MusicBank>> music_banks_; // by file; empty while being read
    std::thread worker_;
    std::deque<std::function<void()>> jobs_;
    std::condition_variable work_;
    bool closing_ = false;
    std::function<void(const std::string&)> read_hook_;
    std::optional<sound::MusicIndex> streams_;
    std::optional<sound::MusicIndex> narrations_;
};

} // namespace gt4r::audio
