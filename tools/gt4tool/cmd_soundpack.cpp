// Disc-free sound tools. The editor and command line both use the race's bank reader and layer player.
#include "gt4r/audio/car_sound.h"
#include "gt4r/audio/render.h"
#include "gt4r/audio/sound_pack.h"
#include "base/file.h"
#include "formats/ps_adpcm.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <string_view>

namespace gt4r::tool {
namespace {

int number(std::string_view s, int low, int high) {
    int n = 0;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), n);
    if (r.ec != std::errc{} || r.ptr != s.data() + s.size() || n < low || n > high)
        throw FormatError("Expected " + std::to_string(low) + " to " + std::to_string(high) + ", got " + std::string(s));
    return n;
}

void save(const std::string& path, const Bytes& bytes) {
    if (!gt3r::write_host_file(path, bytes)) throw FormatError("Could not save " + path);
    std::printf("%s (%zu bytes)\n", path.c_str(), bytes.size());
}

void unpack(const gt3r::sound::EngineBank& bank, const std::string& folder) {
    std::filesystem::create_directories(std::u8string(folder.begin(), folder.end()));
    size_t index = 0;
    for (const auto& l : bank.layers) {
        const u32 rate = u32((u64(l.pitch) * 48000 + 2048) / 4096);
        if (rate < 8000 || rate > 192000) throw FormatError("Layer sample rate out of range");
        gt3r::PsAdpcmDecoder decoder;
        std::vector<s16> stereo;
        for (size_t i = 0; i + 16 <= l.size; i += 16) {
            s16 frame[28];
            const auto flags = decoder.decode_frame(bank.adpcm->data() + l.offset + i, frame);
            if (flags & 4) stereo.clear(); // leave out the lead-in before the loop marker
            for (auto v : frame) stereo.push_back(v), stereo.push_back(v);
            if (flags & 1) break;
        }
        if (stereo.empty()) throw FormatError("Layer has no complete frames");
        save(folder + "/layer" + std::to_string(++index) + "_" + std::to_string(l.base_rpm) + ".wav", audio::wav_file(stereo, rate));
    }
}

void preview(std::shared_ptr<const gt3r::sound::EngineBank> bank, const std::string& file, int from, int to, int seconds) {
    audio::OfflineSound out(false);
    audio::LayerPlayer player;
    player.set_bank(std::move(bank));
    player.input().left = player.input().right = 0x2000;
    player.input().dry = true;
    const int steps = seconds * audio::SoundDriver::kUpdateRate;
    out.advance(steps, [&](int i) {
        player.input().rpm = from + (to - from) * i / (steps - 1);
        player.step(&out.mixer());
    });
    player.stop(out.mixer());
    out.advance(4);
    const auto level = audio::measure(out.pcm);
    std::printf("%d to %d RPM, peak %d/32768, %zu clipped samples\n", from, to, level.peak, level.clipped);
    save(file, audio::wav_file(out.pcm));
}

} // namespace

int soundpack_main(int argc, char** argv) {
    if (argc < 2 || std::string_view(argv[1]) != "soundpack") return -1;
    const std::string_view cmd = argc > 2 ? argv[2] : "";
    try {
        if (cmd == "bank" && (argc == 5 || (argc == 7 && std::string_view(argv[5]) == "--fade"))) {
            const auto layers = audio::record_folder(argv[3], argc == 7 ? number(argv[6], 0, 1000) : 20);
            const auto data = audio::make_sound_bank(layers);
            for (const auto& l : layers) std::printf("%5d RPM  %s\n", l.rpm, l.name.c_str());
            save(argv[4], data);
            return 0;
        }
        if ((cmd == "info" && argc == 4) || (cmd == "unpack" && argc == 5) ||
            (cmd == "preview" && (argc == 5 || argc == 7 || argc == 8))) {
            auto bank = audio::read_mod_bank(argv[3]);
            if (!bank) throw FormatError("Cannot read GT4 bank");
            if (cmd == "unpack") unpack(*bank, argv[4]);
            else if (cmd == "preview") {
                const int from = argc >= 7 ? number(argv[5], 200, 32767) : bank->layers.front().base_rpm;
                const int to = argc >= 7 ? number(argv[6], 200, 32767) : bank->layers.back().base_rpm;
                preview(bank, argv[4], from, to, argc == 8 ? number(argv[7], 1, 60) : 8);
            } else {
                for (auto& l : bank->layers)
                    std::printf("%5d RPM  solo %5d-%5d  level %5d  pitch %5u  %u bytes\n",
                                l.base_rpm, l.lo_rpm, l.hi_rpm, l.volume, l.pitch, l.size);
            }
            return 0;
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "soundpack: %s\n", e.what());
        return 1;
    }
    std::fprintf(stderr, "gt4tool soundpack bank <folder> <out.engn> [--fade ms]\n"
                         "gt4tool soundpack info <bank>\n"
                         "gt4tool soundpack preview <bank> <out.wav> [from_rpm to_rpm [seconds]]\n"
                         "gt4tool soundpack unpack <bank> <folder>\n");
    return 2;
}

} // namespace gt4r::tool
