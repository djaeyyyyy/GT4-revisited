#include "gt4r/save/card_image.h"

#include "gt4r/save/campaign_files.h"
#include "gt4r/save/host_files.h"

#include "formats/ps2/memcard.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>

namespace gt4r::save {

namespace fs = std::filesystem;

namespace {

constexpr const char* kCampaign = "A campaign needs its complete save folder. PS2 card transfers are for original saves.";

// The order the game writes its files in (save.md "The folder"); others after them by name.
int file_order(const std::string& name, const std::string& folder) {
    if (name == "garage") return 0;
    if (name == folder) return 1;
    if (name == "icon0.ico") return 2;
    if (name == "icon.sys") return 3;
    return 4;
}

} // namespace

std::string game_folder_name(const std::string& product) { return product + "GAMEDATA"; }

bool is_card_image(ByteSpan image) { return gt3r::ps2::is_card_image(image); }

CardImageResult import_card(ByteSpan image, const std::string& card, const std::string& product) {
    CardImageResult r;
    if (!gt3r::ps2::is_card_image(image)) {
        r.message = "not a memory card image (a formatted card, with or without its spare bytes)";
        return r;
    }
    std::vector<gt3r::ps2::McDir> dirs;
    try {
        dirs = gt3r::ps2::read_card(image);
    } catch (const std::exception& e) {
        r.message = e.what();
        return r;
    }
    const std::string name = game_folder_name(product);
    const gt3r::ps2::McDir* game = nullptr;
    for (const gt3r::ps2::McDir& d : dirs) {
        r.folders.push_back(d.name);
        if (d.name == name) game = &d;
    }
    if (!game) {
        r.message = "the card holds no " + name + " folder";
        return r;
    }
    const fs::path to = fs::path(card) / name;
    if (has_campaign_files(*game) || has_campaign_files((to / name).string())) {
        r.message = kCampaign;
        return r;
    }
    host::remove_all(to.string());
    host::make_dirs(to.string());
    for (const gt3r::ps2::McFile& f : game->files) {
        if (!host::write((to / f.name).string(), f.data)) {
            r.message = "cannot write " + (to / f.name).string();
            return r;
        }
    }
    r.ok = true;
    r.message = std::to_string(game->files.size()) + " files of " + name + " copied to " + to.string();
    return r;
}

Bytes export_card(const std::string& card, std::optional<ByteSpan> base, std::string* why, const std::string& product) {
    auto fail = [why](std::string m) {
        if (why) *why = std::move(m);
        return Bytes{};
    };
    const std::string name = game_folder_name(product);
    const fs::path from = fs::path(card) / name;
    if (has_campaign_files((from / name).string())) return fail(kCampaign);
    if (!host::exists((from / name).string())) return fail("no saved game in " + from.string());
    gt3r::ps2::McDir dir;
    dir.name = name;
    for (const host::HostDirEntry& e : host::entries(from.string())) {
        if (e.dir) continue;
        gt3r::ps2::McFile f;
        f.name = e.name;
        f.data = host::read((from / e.name).string()).value_or(Bytes{});
        dir.files.push_back(std::move(f));
    }
    std::stable_sort(dir.files.begin(), dir.files.end(), [&name](const gt3r::ps2::McFile& a, const gt3r::ps2::McFile& b) {
        const int x = file_order(a.name, name), y = file_order(b.name, name);
        return x != y ? x < y : a.name < b.name;
    });
    // The folder's time: its game data file's.
    if (const std::optional<std::time_t> t = host::mtime((from / name).string())) dir.time = *t;
    std::vector<gt3r::ps2::McDir> dirs;
    try {
        if (base) {
            dirs = gt3r::ps2::read_card(*base);
            for (const auto& d : dirs)
                if (d.name == name && has_campaign_files(d)) return fail(kCampaign);
            dirs.erase(std::remove_if(dirs.begin(), dirs.end(), [&name](const gt3r::ps2::McDir& d) { return d.name == name; }), dirs.end());
        }
        dirs.push_back(std::move(dir));
        return gt3r::ps2::make_card(dirs);
    } catch (const std::exception& e) {
        return fail(e.what());
    }
}

CardImageResult import_dropped_card(const std::string& card, const std::string& product) {
    CardImageResult r;
    const std::string name = game_folder_name(product);
    if (card.empty() || host::exists((fs::path(card) / name / name).string())) return r;
    std::vector<fs::path> images;
    for (const host::HostDirEntry& e : host::entries(card)) {
        std::string ext = fs::path(e.name).extension().string();
        for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (!e.dir && (ext == ".ps2" || ext == ".mcd")) images.push_back(fs::path(card) / e.name);
    }
    std::sort(images.begin(), images.end());
    for (const fs::path& p : images) {
        const Bytes image = host::read(p.string()).value_or(Bytes{});
        r = import_card(image, card, product);
        if (r.ok) {
            r.message += " (from " + p.filename().string() + ")";
            return r;
        }
    }
    return CardImageResult{};
}

} // namespace gt4r::save
