#include "gt4r/save/replay_list.h"

#include "gt4r/save/host_files.h"
#include "gt4r/save/photo_file.h"

#include <algorithm>
#include <cstring>
#include <filesystem>

namespace gt4r::save {

namespace fs = std::filesystem;

namespace {

Bytes read_file(const fs::path& p) { return host::read(p.string()).value_or(Bytes{}); }
bool write_file(const fs::path& p, ByteSpan data) { return host::write(p.string(), data); }

} // namespace

Bytes encode_play_list(const std::vector<u64>& entries) {
    Bytes d(kPlayListBytes, 0);
    const size_t n = std::min(entries.size(), size_t(kPlayListSize));
    for (size_t i = 0; i < n; ++i) gt3r::wr64(d, i * 8, entries[i]);
    gt3r::wr32(d, 0xC80, u32(n));
    return d;
}

std::optional<std::vector<u64>> decode_play_list(ByteSpan d) {
    if (d.size() < 0xC84 || rd32(d, 0xC80) > u32(kPlayListSize)) return std::nullopt;
    std::vector<u64> out;
    for (u32 i = 0; i < rd32(d, 0xC80); ++i) out.push_back(gt3r::rd64(d, i * 8));
    return out;
}

std::optional<u64> folder_entry(const std::string& folder, const std::string& product) {
    if (folder.size() != product.size() + 8) return std::nullopt;
    const std::optional<u64> id = folder_id(folder.substr(product.size() + 1));
    if (!id) return std::nullopt;
    const u8 letter = folder.compare(0, product.size(), product) == 0 ? u8(folder[product.size()]) : 0;
    return *id | u64(letter) << 56;
}

ReplayList::ReplayList(std::string card, GameSave::Reader disc, std::string product)
    : card_(std::move(card)), product_(std::move(product)), disc_(std::move(disc)) {}

bool ReplayList::exists() const {
    return !card_.empty() && host::is_file((fs::path(card_) / folder() / folder()).string());
}

Result ReplayList::load(std::vector<u64>& out) const {
    out.clear();
    if (card_.empty()) return Result::NoCard;
    if (!exists()) return Result::FileNotFound;
    const std::optional<std::vector<u64>> list = decode_play_list(read_file(fs::path(card_) / folder() / folder()));
    if (!list) return Result::InvalidFile;
    out = *list;
    return Result::Ok;
}

Result ReplayList::save(const std::vector<u64>& entries, const std::string& title) const {
    if (card_.empty()) return Result::NoCard;
    const fs::path dir = fs::path(card_) / folder();
    if (!host::make_dirs(dir.string())) return Result::DeviceError;
    if (!write_file(dir / folder(), encode_play_list(entries))) return Result::DeviceError;
    if (disc_ && !host::exists((dir / "icon0.ico").string()))
        if (const std::optional<Bytes> icon = disc_("icon/GT4_Playlist_replay.ico")) write_file(dir / "icon0.ico", *icon);
    // icon.sys: the disc's, titled "GRAN TURISMO 4" and the second line, its three icons icon0.ico (as the photos').
    if (std::optional<Bytes> sys = disc_ && !host::exists((dir / "icon.sys").string()) ? disc_("icon/icon.sys") : std::nullopt; sys && sys->size() >= 0x1C4) {
        title_icon_sys(*sys, title);
        write_file(dir / "icon.sys", *sys);
    }
    return Result::Ok;
}

Result ReplayList::remove() const {
    if (card_.empty()) return Result::NoCard;
    return host::remove_all((fs::path(card_) / folder()).string()) ? Result::Ok : Result::DeviceError;
}

} // namespace gt4r::save
