#include "gt4r/settings/pcsx2_pack.h"

#include "base/file.h"
#include "base/log.h"
#include "formats/pcsx2_textures.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace gt4r::settings {

namespace tp = gt3r::texture_pack;

namespace {

// The file a texture's name is of: "<path>/paint03" is of <path>.
std::string file_of(const std::string& name) {
    const size_t slash = name.find_last_of('/');
    if (slash != std::string::npos && name.size() - slash == 8 && name.compare(slash, 6, "/paint") == 0 && std::isdigit(u8(name[slash + 6])) && std::isdigit(u8(name[slash + 7])))
        return name.substr(0, slash);
    return name;
}

bool write_text(const std::string& path, const std::string& text) { return gt3r::write_host_file(path, gt3r::ByteSpan(reinterpret_cast<const u8*>(text.data()), text.size())); }

} // namespace

void add_to_pcsx2_index(tp::Pcsx2Index& index, const std::string& path, ByteSpan data, const FileReader& read) {
    for_each_texture(path, data, read, [&](const std::string& name, const tp::FileTexture& t) { index.add_texture(name, t); });
}

void textures_named(const std::string& name, const FileReader& read, const std::function<void(const tp::FileTexture&)>& each) {
    const std::string path = file_of(name);
    const std::optional<Bytes> data = read(path);
    if (!data) return;
    for_each_texture(path, *data, read, [&](const std::string& n, const tp::FileTexture& t) {
        if (n == name) each(t);
    });
}

std::string pcsx2_pack_folder(const std::string& picked, const std::string& serial) {
    std::string at = picked;
    while (at.size() > 1 && (at.back() == '/' || at.back() == '\\')) at.pop_back();
    if (gt3r::host_is_directory(at + "/replacements")) return at;
    if (serial.empty()) return {};
    for (const std::string& in : {at + "/" + serial, at + "/textures/" + serial})
        if (gt3r::host_is_directory(in + "/replacements")) return in;
    return {};
}

std::string pcsx2_mod_id(const std::string& pack) {
    const size_t slash = pack.find_last_of("/\\");
    std::string id = "pcsx2_";
    for (char c : pack.substr(slash == std::string::npos ? 0 : slash + 1)) id += std::isalnum(u8(c)) ? char(std::tolower(u8(c))) : '_';
    return id == "pcsx2_" ? "pcsx2_pack" : id;
}

Pcsx2Conversion convert_pcsx2_pack(const std::vector<std::string>& paths, const FileReader& read, const std::string& pack, const std::string& mod_dir, const std::string& mod_name,
                                   const std::atomic<bool>* cancel, const std::function<void(float)>& progress) {
    Pcsx2Conversion out;
    // The game's textures, each under the name PCSX2 gives it and as PCSX2 would dump it (most of the time: every file read).
    tp::Pcsx2Index index;
    for (size_t i = 0; i < paths.size(); ++i) {
        if (cancel && *cancel) return {false, "Stopped converting the pack."};
        if (progress) progress(0.8f * float(double(i) / double(paths.size())));
        try {
            if (const std::optional<Bytes> data = read(paths[i])) add_to_pcsx2_index(index, paths[i], *data, read);
        } catch (const std::exception& e) {
            LOG_WARN("PCSX2 pack: %s: %s", paths[i].c_str(), e.what());
        }
    }
    const tp::Pcsx2Import r = tp::import_pcsx2_pack(
        pack, index, mod_dir + "/textures", [&read](const std::string& name, const std::function<void(const tp::FileTexture&)>& each) { textures_named(name, read, each); },
        [&progress](size_t done, size_t total) {
            if (progress) progress(0.8f + 0.2f * float(double(done) / double(total ? total : 1)));
        });
    if (!gt3r::host_path_exists(mod_dir + "/mod.ini")) write_text(mod_dir + "/mod.ini", "[mod]\nname = " + mod_name + "\ndescription = Converted from a PCSX2 texture pack.\n");
    // What was left out and why, for the pack's maker.
    std::string report = "# PCSX2 texture pack conversion (docs/PLAYING.md, \"PCSX2 texture packs\")\n# from " + pack + "\n";
    const auto list = [&report](const char* title, const std::vector<std::string>& names) {
        if (names.empty()) return;
        report += std::string("\n") + title + "\n";
        for (const std::string& n : names) report += n + "\n";
    };
    list("# Not recognized (pictures the game makes while it runs, like text, the menus' pictures, or another release's):", r.unmatched);
    list("# Not the disc's textures by name, and no dump of the same name in dumps/:", r.no_dump);
    list("# Failed:", r.failed);
    write_text(mod_dir + "/pcsx2-import.txt", report);
    out.ok = r.converted > 0;
    out.message = "Converted " + std::to_string(r.converted) + " of " + std::to_string(r.pictures) + " pictures into " + mod_name + ".";
    if (!r.unmatched.empty()) out.message += " " + std::to_string(r.unmatched.size()) + " were not recognized.";
    if (!r.no_dump.empty()) out.message += " " + std::to_string(r.no_dump.size()) + " are not the disc's textures by name and have no dump.";
    if (!r.failed.empty()) out.message += " " + std::to_string(r.failed.size()) + " failed.";
    if (!r.unmatched.empty() || !r.no_dump.empty() || !r.failed.empty()) out.message += " The mod's pcsx2-import.txt lists them.";
    return out;
}

bool squeezed_for_16_9(const std::vector<std::pair<std::string, std::string>>& pictures) {
    // "<texels>[-<palette>]-r<w>x<h>-<format>": the disc's texture size.
    struct Sized {
        const std::string* path;
        unsigned w, h;
    };
    std::vector<Sized> named;
    for (const auto& [name, path] : pictures) {
        unsigned w = 0, h = 0;
        for (size_t at = name.find("-r"); at != std::string::npos; at = name.find("-r", at + 2))
            if (std::sscanf(name.c_str() + at, "-r%ux%u-", &w, &h) == 2) break;
        if (w && h) named.push_back({&path, w, h});
    }
    // At most kRead of them, spread over the list: each is a file opened (a pack can hold tens of thousands, and a folder
    // picked on Android opens each through its documents provider).
    constexpr size_t kRead = 400;
    const size_t step = std::max<size_t>(1, (named.size() + kRead - 1) / kRead);
    size_t sized = 0, squeezed = 0;
    for (size_t i = 0; i < named.size(); i += step) {
        u8 head[24];
        try {
            const auto f = gt3r::File::open(*named[i].path);
            if (!f || f->size() < sizeof head) continue;
            f->read_at(0, head, sizeof head);
        } catch (const std::exception&) {
            continue;
        }
        if (std::memcmp(head + 12, "IHDR", 4) != 0) continue;
        const auto be = [&](int at) { return u32(head[at]) << 24 | u32(head[at + 1]) << 16 | u32(head[at + 2]) << 8 | u32(head[at + 3]); };
        const double pw = be(16), ph = be(20);
        if (pw <= 0 || ph <= 0) continue;
        ++sized;
        const double r = (pw / named[i].w) / (ph / named[i].h);
        if (r > 1.2 && r < 1.45) ++squeezed;
    }
    // (20 of those read, scaled to the whole list when it was sampled)
    return squeezed * step >= 20 && squeezed * 10 >= sized;
}

bool mod_squeezed_for_16_9(const gt3r::ModInfo& mod) {
    if (mod.pcsx2_folder == mod.root + "/replacements") return squeezed_for_16_9(mod.pcsx2_pictures); // (its own folder)
    // "<list's FNV-1a 64 in hex> <0 or 1>"
    u64 h = 0xcbf29ce484222325ull;
    const auto add = [&](const std::string& s) {
        for (const char c : s) h = (h ^ u8(c)) * 0x100000001b3ull;
        h = (h ^ u8('\n')) * 0x100000001b3ull;
    };
    for (const auto& [name, path] : mod.pcsx2_pictures) add(name), add(path);
    char list[17];
    std::snprintf(list, sizeof list, "%016llx", static_cast<unsigned long long>(h));
    const std::string path = mod.root + "/" + kSqueezedFile;
    if (const auto kept = gt3r::read_host_file(path)) {
        const std::string text(kept->begin(), kept->end());
        if (text.size() >= 18 && text.compare(0, 16, list) == 0 && text[16] == ' ' && (text[17] == '0' || text[17] == '1')) return text[17] == '1';
    }
    const bool squeezed = squeezed_for_16_9(mod.pcsx2_pictures);
    if (!write_text(path, std::string(list) + (squeezed ? " 1\n" : " 0\n"))) LOG_WARN("Could not save %s", path.c_str());
    return squeezed;
}

} // namespace gt4r::settings
