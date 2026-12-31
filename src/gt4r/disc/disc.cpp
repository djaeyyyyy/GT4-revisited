#include "gt4r/disc/disc.h"

#include "base/config.h"
#include "base/file.h"
#include "base/gzip.h"
#include "base/log.h"
#include "base/sha256.h"
#include "disc/chd_image.h"
#include "disc/disc.h"
#include "disc/timed_disc.h"
#include "gt4r/disc/archive_index.h"
#include "gt4r/disc/program_cipher.h"
#include "gt4r/disc/release_layout.h"

#include <algorithm>

namespace gt4r {

namespace {

// A boot program that holds the whole game (an ELF whose loaded segments start at 0x100000 and reach past 1 MB), as the
// plain program CORE.GT4 holds (0x0101, its unpacked size, then deflated: 0x104 the segment count, 0x108 the entry,
// from 0x10C each segment's load address, size and bytes). Empty for a boot program that only starts the game.
Bytes whole_program_of(ByteSpan elf) {
    if (elf.size() < 0x34 || rd32(elf, 0) != 0x464C457F) return {};
    const u32 entry = rd32(elf, 0x18), phoff = rd32(elf, 0x1C);
    const u16 count = rd16(elf, 0x2C);
    Bytes raw(0x10C, 0);
    u32 lo = ~0u, hi = 0, segments = 0;
    for (u32 k = 0; k < count; ++k) {
        const size_t at = size_t(phoff) + 32 * k;
        if (at + 32 > elf.size()) return {};
        const u32 type = rd32(elf, at), off = rd32(elf, at + 4), load = rd32(elf, at + 8), size = rd32(elf, at + 16);
        if (type != 1 || size == 0) continue;
        if (size_t(off) + size > elf.size()) return {};
        lo = std::min(lo, load), hi = std::max(hi, load + size), ++segments;
        for (int b = 0; b < 4; ++b) raw.push_back(u8(load >> (8 * b)));
        for (int b = 0; b < 4; ++b) raw.push_back(u8(size >> (8 * b)));
        raw.insert(raw.end(), elf.begin() + off, elf.begin() + off + size);
    }
    if (segments == 0 || lo != 0x100000 || hi - lo < 0x100000) return {};
    for (int b = 0; b < 4; ++b) raw[0x104 + b] = u8(segments >> (8 * b)), raw[0x108 + b] = u8(entry >> (8 * b));
    const Bytes z = gt3r::deflate_zlib(raw, 1); // (a zlib stream: its 2-byte head and 4-byte check around the raw deflate)
    Bytes out{0x01, 0x01};
    for (int b = 0; b < 4; ++b) out.push_back(u8(raw.size() >> (8 * b)));
    out.insert(out.end(), z.begin() + 2, z.end() - 4);
    return out;
}

// Spec II's program module, by the script calls it adds (docs/formats/spec_ii.md).
bool holds_spec_ii(ByteSpan program) {
    static constexpr std::string_view kCall("\0toggleMultiCategoryAI\0", 23);
    static constexpr std::string_view kEarly("\0toggleBonnetCam\0", 17); // (the releases before 1.09 have no toggleMultiCategoryAI)
    const std::string_view text(reinterpret_cast<const char*>(program.data()), program.size());
    return text.find(kCall) != std::string_view::npos || text.find(kEarly) != std::string_view::npos;
}

struct KnownDisc {
    const char* serial;
    const char* version;
    Game game;
    const char* description;
    const char* digest; // DiscInfo::digest of the release's own files
    DiscMod mod = DiscMod::None;
};

// Discs this project has been tested against. Add entries as they are verified.
constexpr KnownDisc kKnownDiscs[] = {
    {"SCUS_973.28", "1.01", Game::GT4, "Gran Turismo 4 (NTSC-U/C)", "878407142121eb90"},
    {"SCUS_973.28", "2.00", Game::GT4, "Gran Turismo 4 (NTSC-U/C)", "fbbcf3700a4a78f2"}, // v1.01's program (docs/FORMATS.md)
    {"SCPS_150.55", "1.01", Game::Prologue, "Gran Turismo 4 Prologue (NTSC-J)", "5f9c96f1934fd29e"},
    {"SCAJ_200.66", "1.00", Game::Prologue, "Gran Turismo 4 Prologue (Asia, Traditional Chinese)", "6e8b6efd49a1aca8"},
    {"SCES_517.19", "1.00", Game::GT4, "Gran Turismo 4 (PAL)", "a8714c908d9e4490"},
    {"SCPS_170.01", "1.05", Game::GT4, "Gran Turismo 4 (NTSC-J)", "27122d15e9ba6dd7"},
    {"SCUS_974.36", "1.00", Game::GT4, "Gran Turismo 4 online public test (NTSC-U/C)", "6d08df955935b97e"}, // docs/FORMATS.md
    {"SCUS_974.36", "1.00", Game::GT4, "Gran Turismo 4 Spec II 1.10", "20cef37740c50897", DiscMod::SpecII}, // docs/formats/spec_ii.md
    {"SCKA_300.01", "1.00", Game::GT4, "Gran Turismo 4 (Korea)", "e399cfcfafd7431d"},
    {"SCCS_600.02", "1.00", Game::GT4, "Gran Turismo 4 (China, Simplified Chinese)", "facdb710614fab34"},
    {"SCAJ_300.07", "1.01", Game::GT4, "Gran Turismo 4 (Asia, Traditional Chinese)", "75a1eb8db010e435"},
};

} // namespace

std::string own_games_folder(const DiscInfo& info) { return info.mod == DiscMod::SpecII ? "spec-ii/" : ""; }

const char* game_name(Game g) { return g == Game::Prologue ? "Gran Turismo 4 Prologue" : "Gran Turismo 4"; }

namespace {

// The player's messages for a file that cannot be played: what it is and what to do.
struct DiscMessage : FormatError {
    using FormatError::FormatError;
};
std::string missing_file_message(const std::string& path) {
    return gt3r::host_path_exists(path) ? "Cannot read " + path + ". Check the file permissions and try again."
                                        : "File not found. Check whether " + path + " was moved or renamed, or reconnect the drive.";
}
const char* const kNotADiscImage = "This file is not a disc image. Choose an .iso or .chd image made from your Gran Turismo 4 disc.";
const char* const kOtherGame = "This is not a Gran Turismo 4 disc image. Choose an image made from your Gran Turismo 4 or Gran Turismo 4 Prologue disc.";
const char* const kGt3Disc = "Open Gran Turismo 3 A-Spec or Gran Turismo Concept in GT3 Revisited. Here, choose a Gran Turismo 4 or Gran Turismo 4 Prologue image.";
const char* const kUnreadable = "Cannot read this Gran Turismo 4 image. It may be damaged. Create a new image from your disc.";

} // namespace

// An image whose files cannot be read because it is cut short says that; a file that is no disc
// image, or another game's, says so in the player's words (the reason itself goes to the log).
std::unique_ptr<Disc> Disc::open(const std::string& path) {
    std::string problem;
    try {
        return open_image(path, problem);
    } catch (const DiscMessage&) {
        throw;
    } catch (const std::exception& e) {
        LOG_WARN("%s: %s", path.c_str(), e.what());
        throw FormatError(problem.empty() ? kUnreadable : problem);
    }
}

std::unique_ptr<Disc> Disc::open_image(const std::string& path, std::string& problem) {
    std::unique_ptr<Disc> disc(new Disc());
    auto file = gt3r::File::open(path);
    if (!file) throw DiscMessage(missing_file_message(path));
    try {
        // By content: a picked file's path often has no extension.
        if (gt3r::ChdImage::is_chd(*file)) disc->file_ = gt3r::ChdImage::open(std::move(file));
        else disc->file_ = std::move(file);
        disc->file_ = std::make_unique<gt3r::TimedDisc>(std::move(disc->file_));
        disc->layers_ = gt3r::iso_layers(*disc->file_); // one file system, or one per layer
    } catch (const std::exception& e) {
        LOG_WARN("%s: %s", path.c_str(), e.what());
        throw DiscMessage(kNotADiscImage);
    }
    gt3r::Reader& image = *disc->file_;

    DiscInfo& info = disc->info_;
    info.volume_id = disc->layers_[0]->volume_id();
    u64 volume_end = 0;
    for (const auto& l : disc->layers_) volume_end = std::max(volume_end, l->base_sector() * gt3r::kSectorSize + l->volume_bytes());
    problem = info.problem = gt3r::incomplete_image(image.size(), volume_end);
    if (!info.problem.empty()) LOG_WARN("%s (%s)", info.problem.c_str(), path.c_str());
    if (auto cnf = disc->find_file("SYSTEM.CNF")) {
        const Bytes b = cnf->first->read(cnf->second);
        const gt3r::IniDocument doc = gt3r::IniDocument::parse(std::string_view(reinterpret_cast<const char*>(b.data()), b.size()));
        std::string boot = doc.get("", "BOOT2").value_or(""); // "cdrom0:\SCUS_973.28;1"
        if (auto bs = boot.find_last_of("\\/:"); bs != std::string::npos) boot = boot.substr(bs + 1);
        if (auto semi = boot.find(';'); semi != std::string::npos) boot.resize(semi);
        info.serial = boot;
        info.version = doc.get("", "VER").value_or("");
        info.video = doc.get("", "VMODE").value_or("");
    }

    // The volumes: every *.VOL in the layers' roots with the volume magic, in layer order.
    const auto core = disc->find_file("CORE.GT4");
    gt3r::Sha256 hash;
    if (core) {
        Bytes b = core->first->read(core->second);
        // Unpacked on a thread meanwhile: it says where the volumes' index is.
        disc->unpack_program(b);
        hash.update(b);
    }
    // (a disc whose boot program holds the whole game, with no CORE.GT4: that program read in its place)
    bool whole_boot = false;
    if (!core && !info.serial.empty())
        if (const auto boot = disc->find_file(info.serial)) {
            const Bytes b = boot->first->read(boot->second);
            if (Bytes whole = whole_program_of(b); !whole.empty()) {
                disc->unpack_program(std::move(whole));
                whole_boot = true, hash.update(b);
                if (holds_spec_ii(b)) info.mod = DiscMod::SpecII;
            }
        }
    const std::optional<u32> index_page = disc->index_page();
    std::vector<ImageFile> files;
    for (gt3r::Iso9660* fs : disc->file_systems())
        for (const gt3r::Iso9660::Entry& e : fs->list("")) {
            const std::string name = gt3r::to_lower(e.name);
            if (e.is_dir || name.size() < 4 || name.compare(name.size() - 4, 4, ".vol") != 0 || e.size < 0x14) continue;
            const u64 base = fs->offset(e);
            const u64 length = std::min<u64>(e.size, image.size() > base ? image.size() - base : 0);
            if (rd32(image.read_at(base, 4), 0) != ArchiveIndex::kMagic) continue;
            VolumeInfo v;
            v.name = e.name, v.offset = base, v.size = length;
            std::vector<ArchiveFile> listed;
            // (a program that reads the front table, over a volume that table fits, has no index to search for)
            const bool front = index_page == 0u && front_table_fits(image, base, length);
            if (auto index = front ? std::nullopt : ArchiveIndex::read_if_present(image, base, length, index_page.value_or(0))) {
                hash.update(image.read_at(base + index->offset, index->size));
                v.paged = true;
                if (front_table_size(image, base, length)) {
                    try {
                        v.unused_entries = read_front_table(image, base, length, false).size();
                    } catch (const FormatError&) { // a table the game never reads need not be whole
                    }
                }
                listed = std::move(index->files);
            } else {
                hash.update(image.read_at(base, front_table_size(image, base, length)));
                listed = read_front_table(image, base, length);
            }
            // Build the lookup as we go. The first volume to list a path owns it.
            disc->by_path_.reserve(files.size() + listed.size());
            for (ArchiveFile& f : listed) {
                if (!disc->by_path_.try_emplace(f.path, files.size()).second) continue;
                files.push_back({std::move(f.path), base + f.offset, f.size, f.stored_size, f.packed, u8(disc->volumes_.size())});
                ++v.files;
            }
            LOG_INFO("%s: %zu files (%s)", v.name.c_str(), v.files, v.paged ? "paged index" : "front table");
            disc->volumes_.push_back(std::move(v));
        }
    if ((!core && !whole_boot) || disc->volumes_.empty()) {
        LOG_WARN("%s: no CORE.GT4 and GT4.VOL (%s)", path.c_str(), info.serial.empty() ? "no SYSTEM.CNF" : info.serial.c_str());
        throw DiscMessage(disc->find_file("CORE.GT3") ? kGt3Disc : kOtherGame);
    }
    {
        const std::array<u8, 32> d = hash.finish();
        static constexpr char kHex[] = "0123456789abcdef";
        for (size_t i = 0; i < 8; ++i) info.digest += kHex[d[i] >> 4], info.digest += kHex[d[i] & 15];
    }

    // The game: Gran Turismo 4's volumes have a paged index, Prologue's are read from their front table.
    info.game = disc->volumes_[0].paged ? Game::GT4 : Game::Prologue;
    info.description = std::string("Unverified ") + game_name(info.game) + " disc";
    for (const KnownDisc& k : kKnownDiscs)
        if (info.serial == k.serial && info.version == k.version && info.mod == k.mod) {
            info.game = k.game;
            info.description = k.description;
            info.modified = info.digest != k.digest;
            info.verified = !info.modified;
        }
    if (info.modified && info.mod == DiscMod::SpecII) info.description = "Gran Turismo 4 Spec II (not 1.10)";
    if (info.modified) LOG_WARN("Disc %s v%s: files differ from the release's (a modified copy)", info.serial.c_str(), info.version.c_str());
    else if (!info.verified) LOG_WARN("Disc %s v%s has not been verified; continuing", info.serial.c_str(), info.version.c_str());
    info.key = gt3r::short_serial(info.serial);
    if (info.key.empty()) info.key = "disc-" + info.digest.substr(0, 8);
    if (info.mod == DiscMod::SpecII) info.key += "-SPEC-II"; // (its serial is the online public test's)
    // The region by the serial's letters (each program names its own: "us" 0x68BB20 in SCUS-97328, "uk" in SCES-51719, "jp"
    // in SCPS-17001, "kr" 0x68BAA0 in SCKA-30001, "cn" 0x68E9A0 in SCCS-60002, "tw" 0x682420
    // in SCAJ-30007, 0x475400 in SCAJ-20066), the card folder's letters likewise (0x1CC958: "BA", "BE", "BI", both SCAJ releases' too; Korea's
    // "BK" 0x68BA78, the Simplified Chinese release's "BC" 0x68E978).
    const std::string letters = info.serial.substr(0, 4);
    const bool traditional_chinese = letters == "SCAJ";
    const bool europe = letters == "SCES" || letters == "SLES", japan = letters == "SCPS" || letters == "SLPS" || traditional_chinese;
    const bool korea = letters == "SCKA" || letters == "SLKA", simplified_chinese = letters == "SCCS";
    info.region = europe ? "uk" : traditional_chinese ? "tw" : japan ? "jp" : korea ? "kr" : simplified_chinese ? "cn" : "us";
    info.language = europe ? "GB" : traditional_chinese ? "TW" : japan ? "JP" : korea ? "KR" : simplified_chinese ? "CN" : "US";
    info.product = std::string(europe ? "BE" : japan ? "BI" : korea ? "BK" : simplified_chinese ? "BC" : "BA") + (gt3r::short_serial(info.serial).empty() ? "SCUS-97328" : gt3r::short_serial(info.serial));

    if (const size_t moved = present_retail_paths(files)) {
        LOG_INFO("%zu sound files presented at the retail paths", moved);
        disc->by_path_.clear();
        for (size_t i = 0; i < files.size(); ++i) disc->by_path_.emplace(files[i].path, i);
    }
    disc->image_ = std::make_unique<ArchiveImage>(image, std::move(files));
    disc->volume_ = std::make_unique<gt3r::Volume>(*disc->image_, 0, disc->image_->size(), "The disc's volumes"); // (its name in the engine's log lines and errors)
    Disc* d = disc.get();
    disc->volume_->set_program_reader([d] { return d->read_program(); });
    disc->volume_->set_identity(info.key, info.serial);
    LOG_INFO("Opened %s (%s, %s v%s, %s, files %s)", path.c_str(), info.description.c_str(), info.serial.c_str(),
             info.version.c_str(), info.video.c_str(), info.digest.c_str());
    return disc;
}

const ImageFile* Disc::file(const std::string& path) const {
    const auto it = by_path_.find(path);
    return it == by_path_.end() ? nullptr : &image_->files()[it->second];
}

Bytes Disc::read_program() {
    const auto core = find_file("CORE.GT4");
    if (!core) {
        if (const auto boot = find_file(info_.serial)) {
            Bytes whole = whole_program_of(boot->first->read(boot->second));
            if (!whole.empty()) return whole;
        }
        throw FormatError("CORE.GT4 missing");
    }
    return open_program(core->first->read(core->second));
}

Bytes Disc::open_program(Bytes bytes) {
    if (program_is_plain(bytes)) return bytes;
    // Enciphered (program_cipher.h): the key is a table of the boot program SYSTEM.CNF names, found once.
    std::lock_guard lock(key_mutex_);
    if (!program_key_) {
        const auto boot = find_file(info_.serial);
        if (!boot) throw FormatError("CORE.GT4 is enciphered and the boot program " + info_.serial + " is missing");
        program_key_ = find_program_key(boot->first->read(boot->second), bytes);
        if (!program_key_) throw FormatError("CORE.GT4 is enciphered and " + info_.serial + " holds no key that opens it");
    }
    return decipher_program(bytes, *program_key_);
}

namespace {

std::shared_ptr<const gt3r::CoreImage> unpack(const Bytes& core) { return std::make_shared<const gt3r::CoreImage>(gt3r::CoreImage::decode(core)); }

} // namespace

void Disc::prepare_program() {
    std::lock_guard lock(program_mutex_);
    if (program_.valid()) return;
    try {
        program_ = std::async(std::launch::async, [core = read_program()] { return unpack(core); }).share();
    } catch (const std::exception&) {
        // (no program, or no thread: program_image() says so, or does it)
    }
}

void Disc::unpack_program(Bytes core) {
    std::lock_guard lock(program_mutex_);
    try {
        program_ = std::async(std::launch::async, [core = open_program(std::move(core))] { return unpack(core); }).share();
    } catch (const std::exception&) { // (as in prepare_program)
    }
}

std::optional<u32> Disc::index_page() {
    try {
        if (program_.valid()) return program_index_page(program_.get()->program, gt3r::short_serial(info_.serial));
    } catch (const std::exception&) { // a damaged program: the volumes are searched
    }
    return std::nullopt;
}

std::shared_ptr<const gt3r::CoreImage> Disc::program_image() {
    std::shared_future<std::shared_ptr<const gt3r::CoreImage>> work;
    {
        std::lock_guard lock(program_mutex_);
        if (!program_.valid()) program_ = std::async(std::launch::deferred, [core = read_program()] { return unpack(core); }).share();
        work = program_;
    }
    return work.get();
}

std::vector<gt3r::Iso9660*> Disc::file_systems() const {
    std::vector<gt3r::Iso9660*> v;
    for (const auto& l : layers_) v.push_back(l.get());
    return v;
}

std::optional<std::pair<gt3r::Iso9660*, gt3r::Iso9660::Entry>> Disc::find_file(const std::string& path) const {
    for (gt3r::Iso9660* fs : file_systems())
        if (auto e = fs->find(path)) return std::make_pair(fs, *e);
    return std::nullopt;
}

} // namespace gt4r
