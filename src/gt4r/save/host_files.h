#pragma once

// The save folder's files (App::save_dir: the memory cards, games/, replays/, photos/, the options), read and written through
// the engine's host file functions (base/file.h), which also take the paths of a folder picked on Android: the folder's tree
// URI, then "/" and the names in it (platform/document_tree.h), read and written through its documents provider (a sync app's
// folder, as in GT3 Revisited). Elsewhere these are plain paths, with SDL's file functions (UTF-8 on every platform).

#include "base/file.h"
#include "gt4r/base/types.h"

#include <ctime>
#include <optional>
#include <string>
#include <vector>

namespace gt4r::host {

using gt3r::HostDirEntry;

std::optional<Bytes> read(const std::string& path);
std::optional<std::string> read_text(const std::string& path);
// Written whole (created, or emptied first); the folder must be there.
bool write(const std::string& path, ByteSpan data);
bool write_text(const std::string& path, const std::string& text);
// Written beside as `path`.new, then put in its place: an interrupted write leaves the file as it was.
bool write_safely(const std::string& path, ByteSpan data);

bool exists(const std::string& path);
bool is_dir(const std::string& path);
bool is_file(const std::string& path);
// A file's modification time and size; nullopt when it is not there (or is a folder).
std::optional<std::time_t> mtime(const std::string& path);
std::optional<u64> size(const std::string& path);

// A folder's files and folders (not what is inside those), sorted by name; empty when it cannot be read.
std::vector<HostDirEntry> entries(const std::string& dir);
// Makes the folder and the missing ones above it; true when it is there.
bool make_dirs(const std::string& dir);
// Removes a file, or a folder with everything in it; true when it is gone (or was not there).
bool remove_all(const std::string& path);
// Removes a file or an empty folder.
bool remove(const std::string& path);
// Renames a file within its folder, replacing `to`.
bool rename(const std::string& from, const std::string& to);
// Copies a file, or a folder with everything in it, to `to` (which must not be there yet).
bool copy_all(const std::string& from, const std::string& to);

} // namespace gt4r::host
