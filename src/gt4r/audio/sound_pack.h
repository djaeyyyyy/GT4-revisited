#pragma once

#include "gt4r/base/types.h"
#include "gt4r/formats/sound/inst_bank.h"

#include <array>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace gt4r::audio {

constexpr size_t kRecordingBytes = 8u << 20;
constexpr size_t kBankBytes = 16u << 20;
constexpr int kRecordingSeconds = 20;

enum class CarEffect : size_t { Turbo, BlowOff, Whine, Backfire, Backfire2, Count };
inline constexpr std::array<std::string_view, size_t(CarEffect::Count)> kEffectNames{
    "turbo", "blow_off", "gear_whine", "backfire", "backfire_2"};
using EffectPaths = std::array<std::string, kEffectNames.size()>;
using EffectBank = std::shared_ptr<const sound::InstBank>;
using EffectCache = std::map<std::pair<std::string, bool>, EffectBank>;

// The same bounded decoder for local mods, network packages and the sound editor.
bool recording_name(std::string_view name);
std::vector<s16> decode_recording(const std::string& name, std::shared_ptr<const Bytes> data, int rate);
std::vector<s16> read_recording(const std::string& path, int rate);
EffectBank make_car_effect(std::vector<s16> samples, bool loop);

// A layer ready to assemble. Changing RPM and gain doesn't re-encode the recording.
struct SoundLayer {
    std::string name;
    int rpm = 0;
    int volume = 0x3000;
    Bytes adpcm;
};
int recording_rpm(std::string_view name);
SoundLayer record_layer(const std::string& path, int rpm, int fade_ms);
std::vector<SoundLayer> record_folder(const std::string& dir, int fade_ms);
Bytes make_sound_bank(const std::vector<SoundLayer>& layers);

} // namespace gt4r::audio
