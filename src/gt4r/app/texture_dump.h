#pragma once

// Saving the game's textures, or converting a PCSX2 texture pack into a mod (Settings > Mods), on a thread of its own: both read
// every file of the disc whose textures a pack can replace (settings/texture_files.h, settings/pcsx2_pack.h). The mods must not
// change meanwhile; the page waits.

#include "gt4r/app/app.h"
#include "gt4r/settings/pcsx2_pack.h"
#include "gt4r/settings/texture_files.h"

#include "base/log.h"
#include "formats/texture_pack.h"
#include "gt4r/disc/disc.h"

#include <atomic>
#include <string>
#include <thread>

namespace gt4r {

class TextureDump {
public:
    ~TextureDump() {
        cancel_ = true;
        if (thread_.joinable()) thread_.join();
    }
    void start(App& app, std::string dir) {
        if (thread_.joinable() || !app.vfs() || !app.disc()) return;
        done_ = cancel_ = converting_ = false, saved_ = 0, progress_ = 0, converted_.clear();
        Disc* disc = app.disc();
        thread_ = std::thread([this, disc, dir = std::move(dir)] {
            run(*disc, dir);
            done_.store(true, std::memory_order_release);
        });
    }
    // The PCSX2 pack folder `pack` into the mod folder `mod_dir`.
    void convert(App& app, std::string pack, std::string mod_dir, std::string mod_name) {
        if (thread_.joinable() || !app.vfs() || !app.disc()) return;
        done_ = cancel_ = false, saved_ = 0, progress_ = 0, converted_.clear();
        converting_ = true;
        Disc* disc = app.disc();
        thread_ = std::thread([this, disc, pack = std::move(pack), mod_dir = std::move(mod_dir), mod_name = std::move(mod_name)] {
            gt3r::Volume& volume = disc->volume();
            const settings::FileReader read = [&volume](const std::string& path) -> std::optional<Bytes> {
                if (const auto* e = volume.find(path)) return volume.read(*e);
                return std::nullopt;
            };
            std::vector<std::string> paths;
            for (const ImageFile& f : disc->files())
                if (settings::has_pack_textures(f.path)) paths.push_back(f.path);
            const settings::Pcsx2Conversion r = settings::convert_pcsx2_pack(paths, read, pack, mod_dir, mod_name, &cancel_, [this](float v) { progress_ = v; });
            ok_ = r.ok, message_ = r.message;
            if (r.ok) converted_ = mod_dir.substr(mod_dir.find_last_of('/') + 1);
            done_.store(true, std::memory_order_release);
        });
    }
    bool running() const { return thread_.joinable(); }
    bool converting() const { return converting_; } // (a PCSX2 pack, not a save)
    bool finished() const { return thread_.joinable() && done_.load(std::memory_order_acquire); }
    void cancel() { cancel_ = true; }
    void close(App&) { thread_.join(); }
    float progress() const { return progress_; }
    size_t saved() const { return saved_; }
    const std::string& message() const { return message_; } // once finished
    bool ok() const { return ok_; }
    const std::string& converted() const { return converted_; } // once finished: the mod a pack became, if one did

private:
    void run(Disc& disc, const std::string& dir) {
        // (the disc's own files, not the mods': a pack replaces the game's textures)
        gt3r::Volume& volume = disc.volume();
        const settings::FileReader read = [&volume](const std::string& path) -> std::optional<Bytes> {
            if (const auto* e = volume.find(path)) return volume.read(*e);
            return std::nullopt;
        };
        gt3r::texture_pack::Dump dump(dir);
        bool written = true;
        const std::vector<ImageFile>& files = disc.files();
        for (size_t i = 0; i < files.size() && !cancel_; ++i) {
            progress_ = float(double(i) / double(files.size()));
            const std::string& path = files[i].path;
            if (!settings::has_pack_textures(path)) continue;
            try {
                if (const std::optional<Bytes> data = read(path)) settings::dump_file(dump, path, *data, read, &written);
            } catch (const std::exception& e) {
                LOG_WARN("Textures: %s: %s", path.c_str(), e.what());
            }
            saved_ = dump.saved();
        }
        written = dump.finish() && written;
        ok_ = written;
        message_ = (cancel_ ? "Stopped. " : "") + std::to_string(dump.saved()) + " textures saved in " + dir + (written ? "" : " (some could not be written)");
    }

    std::thread thread_;
    std::atomic<bool> done_{false}, cancel_{false};
    std::atomic<float> progress_{0};
    std::atomic<size_t> saved_{0};
    std::string message_, converted_;
    bool ok_ = false, converting_ = false;
};

} // namespace gt4r
