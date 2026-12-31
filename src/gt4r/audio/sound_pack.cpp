#include "gt4r/audio/sound_pack.h"

#include "audio/music_file.h"
#include "base/file.h"
#include "formats/ps_adpcm.h"
#include "platform/user_files.h"

#include <SDL3/SDL_audio.h>
#include <algorithm>
#include <charconv>
#include <cmath>

namespace gt4r::audio {

bool recording_name(std::string_view name) {
    return gt3r::music_file_type(name) != gt3r::MusicFileType::None;
}

std::vector<s16> decode_recording(const std::string& name, std::shared_ptr<const Bytes> data, int rate) {
    if (!data || data->empty() || data->size() > kRecordingBytes) throw FormatError("Expected a recording up to 8 MiB");
    const auto type = gt3r::music_file_type(name);
    if (type == gt3r::MusicFileType::None) throw FormatError("Choose a WAV, FLAC, Ogg Vorbis or MP3 file");
    auto stream = gt3r::open_music_memory(std::move(data), type, false);
    if (!stream || !stream->channels() || stream->channels() > 8 || stream->sample_rate() < 8000 || stream->sample_rate() > 192000)
        throw FormatError("Cannot decode recording");
    const size_t limit = stream->sample_rate() * kRecordingSeconds;
    const size_t channels = stream->channels();
    std::vector<s16> mono;
    std::array<s16, 4096> block;
    while (const size_t frames = stream->read(block.data(), block.size() / channels)) {
        if (mono.size() + frames > limit) throw FormatError("Recording exceeds 20 seconds");
        for (size_t i = 0; i < frames; ++i) {
            int sum = 0;
            for (size_t c = 0; c < channels; ++c) sum += block[i * channels + c];
            mono.push_back(s16(sum / int(channels)));
        }
    }
    if (mono.empty()) throw FormatError("Empty recording");
    if (int(stream->sample_rate()) != rate) {
        const SDL_AudioSpec from{SDL_AUDIO_S16, 1, int(stream->sample_rate())}, to{SDL_AUDIO_S16, 1, rate};
        Uint8* bytes = nullptr;
        int size = 0;
        if (!SDL_ConvertAudioSamples(&from, reinterpret_cast<const Uint8*>(mono.data()), int(mono.size() * 2), &to, &bytes, &size))
            throw FormatError("Cannot convert recording");
        std::unique_ptr<Uint8, decltype(&SDL_free)> owner(bytes, SDL_free);
        if (size < 2) throw FormatError("Empty recording");
        const auto* pcm = reinterpret_cast<const s16*>(bytes);
        mono.assign(pcm, pcm + size / 2);
    }
    return mono;
}

std::vector<s16> read_recording(const std::string& path, int rate) {
    const auto file = gt3r::File::open(path);
    if (!file || file->size() > kRecordingBytes) throw FormatError("Cannot open recording or file exceeds 8 MiB");
    // A file picker's URI need not end in the file's extension.
    const auto name = path.starts_with("content://") ? gt3r::platform::picked_file_name(path) : path;
    return decode_recording(name, std::make_shared<const Bytes>(file->read_at(0, size_t(file->size()))), rate);
}

namespace {

// Overlap the start and end, then begin playback just after the overlap. End the
// loop on a complete SPU frame, so a short pad never clicks on every turn.
Bytes encode_loop(std::vector<s16> pcm, size_t fade) {
    constexpr size_t frame = gt3r::PsAdpcmDecoder::kFrameSamples;
    if (pcm.size() < frame * 2) throw FormatError("Recording too short to loop");
    fade = std::min(fade, pcm.size() / 3);
    const size_t length = (pcm.size() - fade) / frame * frame;
    // A loop with a prepared seam must keep its endpoint even when the
    // recording isn't a whole number of frames. Spread the trim over the loop.
    if (!fade && length != pcm.size()) {
        const double scale = double(pcm.size()) / double(length);
        for (size_t i = 0; i < length; ++i) {
            const double at = double(i) * scale;
            const size_t a = size_t(at);
            const double mix = at - double(a);
            pcm[i] = s16(std::lround((1 - mix) * pcm[a] + mix * pcm[a + 1]));
        }
    }
    for (size_t i = 0; i < fade; ++i) {
        const double t = (1 - std::cos(3.141592653589793 * double(i + 1) / double(fade + 1))) / 2;
        pcm[length + i] = s16(std::lround((1 - t) * pcm[length + i] + t * pcm[i]));
    }
    pcm.erase(pcm.begin(), pcm.begin() + fade);
    pcm.resize(length);
    pcm.insert(pcm.begin(), frame, 0);
    return gt3r::ps_adpcm_encode(pcm.data(), pcm.size(), [](size_t i, size_t n) -> u8 {
        return i == 1 ? 4 : i + 1 == n ? 3 : 0;
    });
}

} // namespace

EffectBank make_car_effect(std::vector<s16> samples, bool loop) {
    if (samples.empty()) throw FormatError("Empty effect");
    // The note driver keys at middle C (44.1 kHz). Use the regular driver so
    // priority, distance, Doppler and camera-specific mixing still apply.
    auto bank = std::make_shared<sound::InstBank>();
    sound::Program program;
    sound::Tone tone;
    tone.center = 60;
    tone.address = 0;
    tone.adsr1 = 0x0003;
    tone.adsr2 = 0x000A;
    tone.volume = 127;
    program.volume = 127;
    program.tones.push_back(tone);
    bank->programs.emplace_back(std::move(program));
    if (loop) bank->adpcm = std::make_shared<const Bytes>(encode_loop(std::move(samples), 0));
    else bank->adpcm = std::make_shared<const Bytes>(gt3r::ps_adpcm_encode(samples.data(), samples.size(),
        [](size_t i, size_t n) -> u8 { return i + 1 == n ? 1 : 0; }));
    return bank;
}

int recording_rpm(std::string_view name) {
    name.remove_prefix(name.find_last_of("/\\") + 1);
    name = name.substr(0, name.find_last_of('.'));
    const size_t end = name.find_last_of("0123456789");
    if (end == name.npos) return 0;
    const size_t start = name.find_last_not_of("0123456789", end) + 1;
    int rpm = 0;
    const auto result = std::from_chars(name.data() + start, name.data() + end + 1, rpm);
    return result.ec == std::errc{} && rpm >= 200 && rpm <= 32000 ? rpm : 0;
}

SoundLayer record_layer(const std::string& path, int rpm, int fade_ms) {
    if (fade_ms < 0 || fade_ms > 1000) throw FormatError("Loop fade must be 0 to 1000 ms");
    SoundLayer layer;
    layer.name = path.substr(path.find_last_of("/\\") + 1);
    layer.rpm = rpm;
    layer.adpcm = encode_loop(read_recording(path, 48000), size_t(fade_ms) * 48);
    return layer;
}

std::vector<SoundLayer> record_folder(const std::string& dir, int fade_ms) {
    std::vector<SoundLayer> layers;
    size_t bytes = 0;
    for (const auto& name : gt3r::list_host_dir(dir)) {
        if (!recording_name(name)) continue;
        if (layers.size() >= 64) throw FormatError("A bank takes at most 64 recordings");
        const int rpm = recording_rpm(name);
        if (!rpm) throw FormatError("Give " + name + " an RPM suffix, e.g. engine_3000.wav");
        try {
            layers.push_back(record_layer(dir + "/" + name, rpm, fade_ms));
        } catch (const std::exception& e) {
            throw FormatError(name + ": " + e.what());
        }
        bytes += layers.back().adpcm.size();
        if (bytes > kBankBytes) throw FormatError("Bank exceeds 16 MiB");
    }
    if (layers.empty()) throw FormatError("No recordings in this folder");
    std::sort(layers.begin(), layers.end(), [](const auto& a, const auto& b) { return a.rpm < b.rpm; });
    return layers;
}

Bytes make_sound_bank(const std::vector<SoundLayer>& layers) {
    if (layers.empty() || layers.size() > 64) throw FormatError("Choose 1 to 64 layers");
    std::map<int, const SoundLayer*> order;
    const size_t header = 0x30 + layers.size() * 16;
    size_t size = header;
    for (const auto& layer : layers) {
        if (layer.rpm < 200 || layer.rpm > 32000) throw FormatError(layer.name + " needs an RPM from 200 to 32000");
        if (!order.emplace(layer.rpm, &layer).second) throw FormatError("Two recordings at " + std::to_string(layer.rpm) + " RPM");
        if (layer.adpcm.empty() || layer.adpcm.size() % 16 || layer.volume < 0 || layer.volume > 16383)
            throw FormatError("Invalid sound layer");
        if (layer.adpcm.size() > kBankBytes - size) throw FormatError("Bank exceeds 16 MiB");
        size += layer.adpcm.size();
    }
    Bytes file(header, 0);
    file.reserve(size);
    std::copy_n("ENGN", 4, file.begin());
    gt3r::wr32(file, 8, u32(header));
    gt3r::wr32(file, 16, u32(size - header));
    gt3r::wr32(file, 20, u32(header));
    gt3r::wr32(file, 24, u32(layers.size()));
    gt3r::wr32(file, 28, 0x30);
    gt3r::wr32(file, 40, 127);
    gt3r::wr32(file, 44, 127);
    size_t at = 0x30;
    for (const auto& [rpm, layer] : order) {
        gt3r::wr16(file, at, rpm);
        gt3r::wr16(file, at + 2, at == 0x30 ? 0 : rpm);
        gt3r::wr16(file, at + 4, at + 16 == header ? 32767 : rpm);
        gt3r::wr16(file, at + 6, layer->volume);
        gt3r::wr32(file, at + 8, 0x1000); // GT4 layer pitch is in 48 kHz SPU units.
        gt3r::wr32(file, at + 12, u32(file.size() - header));
        file.insert(file.end(), layer->adpcm.begin(), layer->adpcm.end());
        at += 16;
    }
    return file;
}

} // namespace gt4r::audio
