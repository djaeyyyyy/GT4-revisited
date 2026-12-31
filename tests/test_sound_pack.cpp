#include "test_framework.h"

#include "gt4r/audio/car_sound.h"
#include "gt4r/audio/render.h"
#include "gt4r/audio/sound_pack.h"
#include "base/file.h"

#include <algorithm>
#include <filesystem>

using namespace gt4r;

namespace {
template <class F> bool refused(F f) {
    try {
        f();
    } catch (const FormatError&) {
        return true;
    }
    return false;
}

Bytes pulse() {
    std::vector<s16> stereo;
    for (int i = 0; i < 4410; ++i) {
        const auto x = s16((i % 60 - 30) * 400);
        stereo.push_back(x);
        stereo.push_back(x);
    }
    return audio::wav_file(stereo, 44100);
}
} // namespace

TEST(sound_pack_effects) {
    using namespace audio;
    const auto wav = std::make_shared<const Bytes>(pulse());
    const auto samples = decode_recording("spool.WAV", wav, 44100);
    CHECK(samples.size() == 4410);
    CHECK(refused([&] { decode_recording("bad.mp3", wav, 44100); }));
    CHECK(refused([&] { decode_recording("empty.wav", std::make_shared<Bytes>(), 44100); }));
    CHECK(refused([&] { decode_recording("huge.wav", std::make_shared<Bytes>(kRecordingBytes + 1), 44100); }));
    const auto long_wav = std::make_shared<const Bytes>(wav_file(std::vector<s16>(2 * (8000 * 20 + 1)), 8000));
    CHECK(refused([&] { decode_recording("long.wav", long_wav, 44100); }));
    for (bool loop : {true, false}) {
        OfflineSound out(false);
        const auto bank = make_car_effect(samples, loop);
        auto id = out.driver().note_on(bank, 0, {});
        CHECK(id != 0);
        out.advance(18);
        CHECK(std::any_of(out.pcm.begin(), out.pcm.begin() + 8000, [](s16 v) { return v != 0; }));
        CHECK(std::any_of(out.pcm.end() - 8000, out.pcm.end(), [](s16 v) { return v != 0; }) == loop);
        CHECK(out.driver().note_playing(id) == loop);
        out.driver().note_off(id);
        out.advance(10);
        CHECK(!out.driver().note_playing(id));
    }
}

TEST(sound_pack_editor) {
    using namespace audio;
    namespace fs = std::filesystem;
    CHECK(recording_rpm("/work/car2/loop_00900.WAV") == 900);
    CHECK(!recording_rpm("/work/car2/loop.wav"));
    const auto dir = fs::temp_directory_path() / "gt4r-sound-pack";
    fs::create_directories(dir);
    for (auto name : {"a_4000.wav", "b_800.wav"}) CHECK(gt3r::write_host_file((dir / name).string(), pulse()));
    auto layers = record_folder(dir.string(), 5);
    fs::remove_all(dir);
    CHECK(layers.size() == 2 && layers.front().rpm == 800);
    layers.front().volume = 12000;
    const Bytes data = make_sound_bank(layers);
    CHECK(refused([&] { make_sound_bank({layers[0], layers[0]}); }));
    CHECK(refused([&] { make_sound_bank({}); }));
    const auto bank = std::make_shared<gt3r::sound::EngineBank>(gt3r::sound::EngineBank::parse(data));
    CHECK(bank->layers.front().volume == 12000 && bank->layers.front().pitch == 4096);
    CHECK(bank->layers.back().base_rpm == 4000 && bank->layers.back().hi_rpm == 32767);
    CHECK((*bank->adpcm)[17] == 4 && (*bank->adpcm)[bank->adpcm->size() - 15] == 3);
    OfflineSound out(false);
    LayerPlayer player;
    player.set_bank(bank);
    player.input().left = player.input().right = 8000;
    player.input().rpm = 2000;
    out.advance(30, [&](int) { player.step(&out.mixer()); });
    CHECK(out.max_voices == 2);
    CHECK(std::any_of(out.pcm.end() - 4000, out.pcm.end(), [](s16 v) { return v != 0; }));
    player.stop(out.mixer());
}
