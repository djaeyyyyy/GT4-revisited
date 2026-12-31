#include "gt4r/app/sound_editor.h"

#include "gt4r/app/app.h"
#include "gt4r/audio/car_sound.h"
#include "base/file.h"
#include "base/config.h"
#include "platform/user_files.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace gt4r {
namespace {
constexpr SDL_DialogFileFilter kAudio[] = {{"Recordings", "wav;wave;flac;ogg;oga;mp3"}};
constexpr SDL_DialogFileFilter kBank[] = {{"GT4 sound bank", "engn"}};
const std::vector<std::string> kTargets{"Engine", "Exhaust", "Sports exhaust", "Semi-racing exhaust", "Racing exhaust"};
constexpr const char* kKeys[] = {"engine", "exhaust", "exhaust_1", "exhaust_2", "exhaust_3"};
std::string revs(float v) { return std::to_string(int(v)) + " RPM"; }
} // namespace

void SoundEditor::stop() {
    player_.stop(mixer_);
    player_.set_bank(nullptr);
    preview_.reset();
    sweeping_ = false;
}

void SoundEditor::report(std::string message, bool bad) {
    message_ = std::move(message);
    bad_ = bad;
}

void SoundEditor::play(bool sweep) {
    stop();
    try {
        const auto data = audio::make_sound_bank(layers_);
        preview_ = std::make_shared<gt3r::sound::EngineBank>(audio::parse_engine_bank(data));
        player_.set_bank(preview_);
        player_.input().left = player_.input().right = 0x2000;
        player_.input().dry = true;
        sweeping_ = sweep;
        time_ = 0;
        report("");
    } catch (const std::exception& e) {
        report(e.what(), true);
    }
}

void SoundEditor::update(double seconds) {
    std::string path, error;
    try {
        if (picker_.take(path, error)) {
            if (!error.empty()) report(error, true);
            else if (!path.empty() && action_ == Action::Save) {
                if (!gt3r::platform::is_mobile() && !gt3r::to_lower(path).ends_with(".engn")) {
                    path += ".engn";
                    // The save dialog has not confirmed an overwrite of this new name.
                    if (gt3r::host_path_exists(path)) return report("File exists. Choose the .engn file to replace it.", true);
                }
                const auto data = audio::make_sound_bank(layers_);
                if (gt3r::write_host_file(path, data)) {
                    saved_name_ = gt3r::platform::picked_file_name(path);
                    report("Saved " + saved_name_ + " (" + std::to_string(data.size()) + " bytes)");
                } else report("Could not write the sound bank.", true);
            } else if (!path.empty()) {
                const auto name = gt3r::platform::picked_file_name(path);
                importing_ = std::async(std::launch::async, [path, name, folder = action_ == Action::Folder, fade = fade_] {
                    if (folder) return audio::record_folder(path, fade);
                    const int rpm = audio::recording_rpm(name);
                    std::vector<audio::SoundLayer> one;
                    one.push_back(audio::record_layer(path, rpm ? rpm : 1000, fade));
                    one.back().name = name;
                    return one;
                });
            }
        }
        if (importing_.valid() && importing_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            auto added = importing_.get();
            if (added.size() + layers_.size() > 64) throw FormatError("A bank takes at most 64 layers");
            const auto bytes = [](const auto& layers) {
                size_t n = 0;
                for (const auto& l : layers) n += 16 + l.adpcm.size();
                return n;
            };
            if (48 + bytes(layers_) + bytes(added) > audio::kBankBytes) throw FormatError("Bank exceeds 16 MiB");
            selected_ = layers_.size();
            for (auto& layer : added) layers_.push_back(std::move(layer));
            rpm_ = layers_[selected_].rpm;
            report("");
        }
    } catch (const std::exception& e) {
        report(e.what(), true);
    }
    if (!player_.loaded()) return;
    if (sweeping_) {
        time_ += seconds;
        const auto& layers = player_.bank()->layers;
        const double low = layers.front().base_rpm, high = layers.back().base_rpm;
        const double phase = std::abs(std::fmod(time_, 12.0) - 6.0) / 6;
        rpm_ = int(std::lround(high + (low - high) * phase));
    }
    player_.input().rpm = rpm_;
    player_.step(&mixer_);
}

void SoundEditor::build(App& app, PageRows& rows, PageQuestion& question) {
    const bool ready = !busy();
    rows.action("Add recording", "WAV, FLAC, Ogg Vorbis or MP3", "choose file", [this, &app] {
        stop();
        action_ = Action::File;
        picker_.open_file(app, kAudio, 1);
    }).enabled = ready;
    if (!gt3r::platform::is_mobile())
        rows.action("Add folder", "One recording per RPM", "choose folder", [this, &app] {
            stop();
            action_ = Action::Folder;
            picker_.open_folder(app);
        }).enabled = ready;
    rows.slider("Loop fade on import", float(fade_), 0, 200, 5, [](float f) { return std::to_string(int(f)) + " ms"; },
                [this](float f) { fade_ = int(f); });
    if (importing_.valid()) rows.info("Encoding", "Converting recordings to PS-ADPCM");
    if (layers_.empty()) {
        rows.heading("Recording tips");
        rows.info("Hold a steady speed", "Up to 20 seconds and 8 MiB per clip");
        rows.info("End each name with its RPM", "engine_900.wav, engine_3000.wav");
        return;
    }
    rows.heading("Preview");
    std::string active;
    if (preview_) {
        for (const auto& slot : player_.slots()) {
            if (slot.layer < 0 || !slot.sounding) continue;
            if (!active.empty()) active += " + ";
            active += revs(preview_->layers[size_t(slot.layer)].base_rpm);
        }
    }
    rows.action(player_.loaded() ? "Stop" : "Play", active.empty() ? "Listen at the selected RPM" : active,
                player_.loaded() ? "stop" : "play", [this] {
        if (player_.loaded()) stop();
        else play(false);
    }).enabled = ready;
    rows.action("Sweep through layers", sweeping_ ? "Playing" : "Idle to redline and back", "sweep",
                [this] { play(true); }).enabled = ready && layers_.size() > 1;
    int top = 10000;
    for (const auto& layer : layers_) top = std::max(top, layer.rpm);
    rows.slider("Preview RPM", float(rpm_), 200, float(std::max(top, rpm_)), 50, revs,
                [this](float v) { sweeping_ = false; rpm_ = int(v); });

    rows.heading("Layers (" + std::to_string(layers_.size()) + " of 64)");
    std::vector<std::string> names;
    for (const auto& l : layers_) names.push_back(l.name);
    rows.choice("Recording", names, selected_, [this](size_t i) {
        selected_ = i;
        sweeping_ = false;
        rpm_ = layers_[i].rpm;
    });
    const auto& layer = layers_[selected_];
    rows.slider("Recorded RPM", float(layer.rpm), 200, 32000, 25, revs, [this](float v) {
        const bool playing = player_.loaded();
        layers_[selected_].rpm = rpm_ = int(v);
        report("");
        if (playing) play(false);
    });
    rows.slider("Layer volume", float(layer.volume) * 100 / 16383, 0, 100, 1,
                [](float v) { return std::to_string(int(std::lround(v))) + "%"; }, [this](float v) {
        auto& current = layers_[selected_];
        current.volume = int(std::lround(v * 16383 / 100));
        // Only the layer player reads this table. The mixer keeps the shared
        // sample data, so live gain adjustments never restart a loop.
        if (preview_)
            for (auto& sample : preview_->layers)
                if (sample.base_rpm == current.rpm) sample.volume = s16(current.volume);
        report("");
    });
    rows.action("Remove recording", layer.name, "remove", [this] {
        stop();
        layers_.erase(layers_.begin() + selected_);
        if (selected_) --selected_;
        if (!layers_.empty()) rpm_ = layers_[selected_].rpm;
        report("");
    }).enabled = ready;
    rows.heading("Export");
    rows.choice("Sound", kTargets, target_, [this](size_t i) { target_ = i; saved_name_.clear(); });
    const std::string key = kKeys[target_];
    rows.action("Save GT4 bank", key + ".engn", "save", [this, &app, key] {
        stop();
        try {
            audio::make_sound_bank(layers_);
            action_ = Action::Save;
            picker_.save_file(app, kBank, 1, key + ".engn");
        } catch (const std::exception& e) {
            report(e.what(), true);
        }
    }).enabled = ready;
    rows.info("Car file   [sounds]", key + " = sounds/" + (saved_name_.empty() ? key + ".engn" : saved_name_));
    rows.action("New bank", "Clear the editor", "clear", [this, &question] {
        question.ask("Start a new bank?", {"Unsaved changes will be lost. Your recordings and saved banks will stay on disk."},
                     "Clear", "Cancel", [this] {
            stop();
            layers_.clear();
            saved_name_.clear();
            selected_ = 0;
            report("");
        });
    }).enabled = ready;
}

} // namespace gt4r
