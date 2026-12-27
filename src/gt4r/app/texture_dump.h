#pragma once

// Save the disc textures on a background thread while the Mods screen waits; with them, the images of the mods' cars' bodies
// of their own under mods/<label>/, named by their keys as a livery's pictures are (race/car_liveries.h).

#include "gt4r/app/app.h"
#include "gt4r/settings/texture_files.h"

#include "base/file.h"
#include "base/log.h"
#include "formats/model/gltf.h"
#include "formats/png_writer.h"
#include "formats/texture_pack.h"
#include "gt4r/disc/disc.h"
#include "gt4r/formats/db/mod_cars.h"

#include <atomic>
#include <cctype>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace gt4r {

class TextureDump {
public:
    ~TextureDump() {
        cancel_ = true;
        if (thread_.joinable()) thread_.join();
    }
    void start(App& app, std::string dir) {
        if (thread_.joinable() || !app.vfs() || !app.disc()) return;
        done_ = cancel_ = false, saved_ = 0, progress_ = 0;
        Disc* disc = app.disc();
        // (the mods' cars' bodies of their own: read here, where the database is)
        std::vector<std::pair<std::string, std::string>> bodies; // label, .glb path
        if (db::SpecDb* sdb = app.db())
            for (const db::ModCarStatus& st : sdb->mod_cars().statuses())
                if (const db::ModCarDef* d = st.loaded() ? sdb->mod_cars().def(st.label) : nullptr) {
                    std::set<std::string> files;
                    for (const bool menu : {false, true})
                        for (int t = 0; t < 3; ++t)
                            if (std::string path = d->model_path(menu, t); !path.empty()) files.insert(std::move(path));
                    for (const std::string& f : files) bodies.emplace_back(st.label, f);
                }
        thread_ = std::thread([this, disc, dir = std::move(dir), bodies = std::move(bodies)] {
            run(*disc, dir, bodies);
            done_.store(true, std::memory_order_release);
        });
    }
    bool running() const { return thread_.joinable(); }
    bool finished() const { return thread_.joinable() && done_.load(std::memory_order_acquire); }
    void cancel() { cancel_ = true; }
    void close(App&) { thread_.join(); }
    float progress() const { return progress_; }
    size_t saved() const { return saved_; }
    const std::string& message() const { return message_; } // once finished
    bool ok() const { return ok_; }

private:
    void run(Disc& disc, const std::string& dir, const std::vector<std::pair<std::string, std::string>>& bodies) {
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
        // The mods' cars' bodies: each image as the car shows it (times its material's color), once per car.
        std::set<std::pair<std::string, u64>> kept;
        size_t mods = 0;
        for (const auto& [label, path] : bodies) {
            if (cancel_) break;
            const std::optional<Bytes> file = gt3r::read_host_file(path);
            if (!file) continue;
            try {
                for (const gt3r::GlbLiveryTexture& t : gt3r::glb_livery_textures(*file, std::nullopt)) {
                    if (t.blank || !kept.insert({label, t.key}).second) continue;
                    const std::string folder = dir + "/mods/" + label;
                    std::string name = t.name.empty() ? std::string("image") : t.name;
                    for (char& c : name)
                        if (!std::isalnum(u8(c)) && c != '_' && c != '-') c = '_';
                    gt3r::host_make_dir(folder);
                    if (gt3r::write_host_file(folder + "/" + name + "-" + gt3r::texture_pack::key_name(t.key) + ".png", gt3r::encode_png(t.width, t.height, t.rgba))) ++mods;
                    else written = false;
                }
            } catch (const std::exception& e) {
                LOG_WARN("Textures: %s: %s", path.c_str(), e.what());
            }
        }
        saved_ = dump.saved() + mods;
        written = dump.finish() && written;
        ok_ = written;
        message_ = (cancel_ ? "Stopped. " : "") + std::to_string(dump.saved() + mods) + " textures saved in " + dir + (written ? "" : " (some could not be written)");
    }

    std::thread thread_;
    std::atomic<bool> done_{false}, cancel_{false};
    std::atomic<float> progress_{0};
    std::atomic<size_t> saved_{0};
    std::string message_;
    bool ok_ = false;
};

} // namespace gt4r
