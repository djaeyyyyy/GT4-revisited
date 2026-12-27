#include "gt4r/save/best_lap_card.h"

#include "gt4r/save/codec.h"
#include "gt4r/save/host_files.h"
#include "gt4r/save/photo_file.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <random>

namespace gt4r::save {

namespace fs = std::filesystem;

namespace {

u32 chance() {
    static std::mt19937 random(u32(std::chrono::steady_clock::now().time_since_epoch().count()) ^ std::random_device{}());
    return random();
}

bool write_file(const fs::path& p, ByteSpan data) { return host::write(p.string(), data); }

} // namespace

bool is_best_lap_folder(const std::string& folder) {
    // (BASCUS-97328B..., BESCES-51719B..., BISCPS-17001B...: two letters, the product's ten, then the kind)
    return folder.size() == 20 && folder[12] == 'B';
}

const char* best_lap_icon(bool license) { return license ? "icon/GT4_Rep_to_license.ico" : "icon/GT4_Rep_tt1.ico"; }

Result write_best_lap(const std::string& card, const std::string& product, const GameSave::Reader& disc, ByteSpan data, const ReplayParticulars& p, size_t course_row,
                      const std::vector<u32>& picture, const std::string& title, const std::string& over, std::string* folder_out) {
    if (card.empty()) return Result::NoCard;
    if (data.empty() || product.size() != 12 || product.find_first_of("/\\") != std::string::npos) return Result::InvalidFile;
    const std::string prefix = product + 'B';
    if (!over.empty() && (!is_best_lap_folder(over) || !over.starts_with(prefix) || !folder_id(over.substr(prefix.size()))))
        return Result::InvalidFile;

    // The original filters folders before it reads their thumbnails (FileGT4Replay::vf7, 0x1CFD50).
    const u64 fields = (course_row & 0x1FF) | u64(p.mode & 63) << 9 | u64(u8(p.submode)) << 15 |
                       u64(p.license) << 23 | u64(p.spectator) << 24;
    std::array<bool, 999> used{};
    for (const auto& e : host::entries(card)) {
        if (!e.name.starts_with(prefix)) continue;
        if (const auto id = folder_id(e.name.substr(prefix.size())); id && (*id >> 32) < used.size()) used[*id >> 32] = true;
    }
    const auto free = std::find(used.begin(), used.end(), false);
    if (free == used.end()) return Result::DeviceError;
    const std::string folder = prefix + folder_letters(u64(free - used.begin()) << 32 | fields);
    const fs::path dir = fs::path(card) / folder;
    if (host::exists(dir.string()) || !host::make_dirs(dir.string())) return Result::DeviceError;
    const auto failed = [&] {
        host::remove_all(dir.string());
        return Result::DeviceError;
    };
    const Coding coding = coding_of_product(product);
    if (!write_file(dir / folder, scramble(data, 0, chance(), FileKind::Replay, coding)) ||
        !write_file(dir / "thumbnail", encode_particulars(p, chance(), coding))) return failed();
    if (const std::optional<Bytes> ico = disc ? disc(best_lap_icon(p.license)) : std::nullopt) {
        std::vector<u16> small;
        small.reserve(picture.size());
        for (u32 c : picture) small.push_back(u16(0x8000 | (c >> 3 & 31) | (c >> 11 & 31) << 5 | (c >> 19 & 31) << 10));
        const Bytes own = icon_with_picture(*ico, small);
        if (!write_file(dir / "icon0.ico", own.empty() ? *ico : own)) return failed();
    }
    // icon.sys: the disc's, titled "GRAN TURISMO 4" and the second line, its three icons icon0.ico (as the photos').
    if (std::optional<Bytes> sys = disc ? disc("icon/icon.sys") : std::nullopt; sys && sys->size() >= 0x1C4) {
        Bytes& d = *sys;
        Bytes text = full_width_title("GRAN TURISMO 4");
        const Bytes second = full_width_title(title);
        d[6] = u8(text.size()), d[7] = 0;
        text.insert(text.end(), second.begin(), second.end());
        if (text.size() > 0x43) text.resize(0x42);
        std::fill(d.begin() + 0xC0, d.begin() + 0x104, u8(0));
        std::copy(text.begin(), text.end(), d.begin() + 0xC0);
        for (size_t at : {size_t(0x104), size_t(0x144), size_t(0x184)}) {
            std::fill(d.begin() + std::ptrdiff_t(at), d.begin() + std::ptrdiff_t(at + 0x40), u8(0));
            std::memcpy(d.data() + at, "icon0.ico", 9);
        }
        d.resize(964);
        if (!write_file(dir / "icon.sys", d)) return failed();
    }
    if (!over.empty() && !host::remove_all((fs::path(card) / over).string())) return Result::DeviceError;
    if (folder_out) *folder_out = folder;
    return Result::Ok;
}

} // namespace gt4r::save
