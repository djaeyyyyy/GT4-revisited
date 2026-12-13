#include "gt4r/save/host_files.h"

#include "platform/document_tree.h"

#include <SDL3/SDL_filesystem.h>

namespace gt4r::host {

namespace {

std::string with_sep(std::string d) {
    if (!d.empty() && d.back() != '/' && d.back() != '\\') d += '/';
    return d;
}

struct Info {
    bool dir = false;
    s64 mtime = 0;
    u64 size = 0;
};

std::optional<Info> info(const std::string& path) {
    if (path.empty()) return std::nullopt;
#if defined(SDL_PLATFORM_ANDROID)
    if (gt3r::platform::is_document_tree_path(path)) {
        const std::optional<gt3r::platform::DocumentInfo> i = gt3r::platform::document_info(path);
        if (!i) return std::nullopt;
        return Info{i->dir, i->mtime, i->size};
    }
#endif
    SDL_PathInfo i;
    if (!SDL_GetPathInfo(path.c_str(), &i) || i.type == SDL_PATHTYPE_NONE) return std::nullopt;
    return Info{i.type == SDL_PATHTYPE_DIRECTORY, s64(i.modify_time / 1000000000), u64(i.size)}; // (SDL_Time: nanoseconds)
}

} // namespace

std::optional<Bytes> read(const std::string& path) {
    if (path.empty() || is_dir(path)) return std::nullopt; // (a file picker's document URI on Android has no info: read as it is)
    return gt3r::read_host_file(path);
}

std::optional<std::string> read_text(const std::string& path) {
    const std::optional<Bytes> b = read(path);
    if (!b) return std::nullopt;
    return std::string(b->begin(), b->end());
}

bool write(const std::string& path, ByteSpan data) { return !path.empty() && gt3r::write_host_file(path, data); }

bool write_text(const std::string& path, const std::string& text) {
    return write(path, ByteSpan(reinterpret_cast<const u8*>(text.data()), text.size()));
}

bool write_safely(const std::string& path, ByteSpan data) {
    const std::string tmp = path + ".new";
    if (!write(tmp, data)) {
        gt3r::host_remove(tmp);
        return false;
    }
    if (rename(tmp, path)) return true;
    gt3r::host_remove(tmp);
    return false;
}

bool exists(const std::string& path) { return info(path).has_value(); }

bool is_dir(const std::string& path) {
    const std::optional<Info> i = info(path);
    return i && i->dir;
}

bool is_file(const std::string& path) {
    const std::optional<Info> i = info(path);
    return i && !i->dir;
}

std::optional<std::time_t> mtime(const std::string& path) {
    const std::optional<Info> i = info(path);
    if (!i || i->dir) return std::nullopt;
    return std::time_t(i->mtime);
}

std::optional<u64> size(const std::string& path) {
    const std::optional<Info> i = info(path);
    if (!i || i->dir) return std::nullopt;
    return i->size;
}

std::vector<HostDirEntry> entries(const std::string& dir) {
    if (dir.empty()) return {};
    return gt3r::host_dir_entries(dir);
}

bool make_dirs(const std::string& dir) { return !dir.empty() && (is_dir(dir) || gt3r::host_make_dir(dir)); }

bool remove(const std::string& path) { return !path.empty() && gt3r::host_remove(path); }

bool remove_all(const std::string& path) {
    const std::optional<Info> i = info(path);
    if (!i) return true;
    if (i->dir)
        for (const HostDirEntry& e : entries(path)) remove_all(with_sep(path) + e.name);
    return gt3r::host_remove(path);
}

bool rename(const std::string& from, const std::string& to) { return gt3r::host_rename(from, to); }

bool copy_all(const std::string& from, const std::string& to) {
    const std::optional<Info> i = info(from);
    if (!i) return false;
    if (!i->dir) return gt3r::host_copy_file(from, to);
    if (!make_dirs(to)) return false;
    for (const HostDirEntry& e : entries(from))
        if (!copy_all(with_sep(from) + e.name, with_sep(to) + e.name)) return false;
    return true;
}

} // namespace gt4r::host
