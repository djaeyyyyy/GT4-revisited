// The save folder's file functions (save/host_files.h), on a plain folder: what Android's picked folders go through as well.

#include "test_framework.h"

#include "gt4r/save/host_files.h"

#include <filesystem>
#include <string>

namespace fs = std::filesystem;
using namespace gt4r;

namespace {

std::string fresh(const char* name) {
    const fs::path dir = fs::temp_directory_path() / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir.generic_string() + "/";
}

Bytes bytes(const std::string& s) { return Bytes(s.begin(), s.end()); }

} // namespace

TEST(host_files_read_write_and_look) {
    const std::string dir = fresh("gt4r_host_files_rw");
    CHECK(!host::exists(dir + "a.txt") && !host::read(dir + "a.txt"));
    CHECK(host::write_text(dir + "a.txt", "one\n"));
    CHECK(host::read_text(dir + "a.txt") == std::string("one\n"));
    CHECK(host::is_file(dir + "a.txt") && !host::is_dir(dir + "a.txt") && host::size(dir + "a.txt") == u64(4));
    CHECK(host::mtime(dir + "a.txt").has_value() && !host::mtime(dir).has_value());
    CHECK(host::write_safely(dir + "a.txt", bytes("two")));
    CHECK(host::read_text(dir + "a.txt") == std::string("two") && !host::exists(dir + "a.txt.new"));
    CHECK(!host::read(dir)); // (a folder is no file)
}

TEST(host_files_folders_copied_and_removed_whole) {
    const std::string dir = fresh("gt4r_host_files_tree");
    CHECK(host::make_dirs(dir + "from/card/BASCUS-97328GAMEDATA"));
    CHECK(host::make_dirs(dir + "from/card/BASCUS-97328GAMEDATA")); // (there already)
    CHECK(host::write(dir + "from/card/BASCUS-97328GAMEDATA/garage", bytes("g")));
    CHECK(host::write(dir + "from/card/top", bytes("t")));
    const std::vector<host::HostDirEntry> e = host::entries(dir + "from/card");
    CHECK(e.size() == 2 && e[0].name == "BASCUS-97328GAMEDATA" && e[0].dir && e[1].name == "top" && !e[1].dir && e[1].size == 1);
    CHECK(host::copy_all(dir + "from/card", dir + "to/card"));
    CHECK(host::read_text(dir + "to/card/BASCUS-97328GAMEDATA/garage") == std::string("g") && host::read_text(dir + "to/card/top") == std::string("t"));
    CHECK(host::remove_all(dir + "from/card"));
    CHECK(!host::exists(dir + "from/card") && host::exists(dir + "to/card/top"));
    CHECK(host::remove_all(dir + "gone")); // (nothing there: done)
    CHECK(!host::copy_all(dir + "gone", dir + "to/gone"));
    fs::remove_all(fs::path(dir));
}
