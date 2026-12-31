#include "gt4r/menu/program_tables.h"

#include "disc/core_image.h"
#include "gt4r/base/find_bytes.h"

#include <algorithm>
#include <mutex>
#include <vector>

namespace gt4r::menu {

namespace {

// A list in the program: entries of {u32 number, u32 address of a NUL-ended name}.
struct Finder {
    ByteSpan image;
    u32 base;

    u32 word(size_t at) const { return u32(image[at]) | u32(image[at + 1]) << 8 | u32(image[at + 2]) << 16 | u32(image[at + 3]) << 24; }
    // The name an address points to: 1 to 31 printable characters; empty when it is not one.
    std::string name_at(u32 address) const {
        if (address < base || address - base >= image.size()) return {};
        size_t at = address - base;
        std::string s;
        for (; at < image.size() && image[at] != 0; ++at) {
            if (image[at] < 0x20 || image[at] > 0x7E || s.size() >= 31) return {};
            s += char(image[at]);
        }
        return at < image.size() ? s : std::string();
    }
    bool entry(size_t at, int& number, std::string& name) const {
        if (at + 8 > image.size()) return false;
        const u32 n = word(at);
        if (n >= 4096) return false;
        name = name_at(word(at + 4));
        number = int(n);
        return !name.empty();
    }
    // The first word at or after `p` (a multiple of 4) that is `value`; the image's size when there is none. A run of words is
    // compared without a branch in it, which compilers do several words at a time.
    size_t next_word(size_t p, u32 value) const {
        constexpr size_t kRun = 4 * 256;
        for (; p + kRun <= image.size(); p += kRun) {
            u32 same = 0;
            for (size_t k = 0; k < kRun; k += 4) same |= u32(word(p + k) == value);
            if (same) break;
        }
        for (; p + 4 <= image.size(); p += 4)
            if (word(p) == value) return p;
        return image.size();
    }
    // What a list must name, and what it must not ("": nothing).
    struct Want {
        std::string must_have, must_not_have;
    };
    // For each want, the whole list (4 entries or more) around the first entry that names `anchor` in a list that names its
    // must_have and not its must_not_have; empty when none does. One walk over the program for all of them.
    std::vector<std::map<int, std::string>> lists_with(const std::string& anchor, const std::vector<Want>& wants) const {
        std::vector<std::map<int, std::string>> found(wants.size());
        size_t left = wants.size();
        const std::string needle = anchor + '\0';
        for (size_t s = find_bytes(image, needle, 1); left && s != std::string_view::npos; s = find_bytes(image, needle, s + 1)) {
            if (image[s - 1] != 0) continue;
            const u32 address = base + u32(s);
            for (size_t p = next_word(4, address); left && p < image.size(); p = next_word(p + 4, address)) {
                size_t first = p - 4;
                int number;
                std::string name;
                if (!entry(first, number, name)) continue;
                while (first >= 8 && entry(first - 8, number, name)) first -= 8;
                std::map<int, std::string> list;
                std::vector<std::string> names; // (every entry's, also a number given twice)
                for (size_t at = first; entry(at, number, name); at += 8) list.emplace(number, name), names.push_back(name);
                if (list.size() < 4) continue;
                for (size_t i = 0; i < wants.size(); ++i) {
                    if (!found[i].empty()) continue;
                    const Want& w = wants[i];
                    const bool has = w.must_have.empty() || std::find(names.begin(), names.end(), w.must_have) != names.end();
                    const bool has_not = !w.must_not_have.empty() && std::find(names.begin(), names.end(), w.must_not_have) != names.end();
                    if (has && !has_not) found[i] = list, --left;
                }
            }
        }
        return found;
    }
    std::map<int, std::string> list_with(const std::string& anchor, const std::string& must_have, const std::string& must_not_have) const {
        return std::move(lists_with(anchor, {{must_have, must_not_have}})[0]);
    }
};

} // namespace

ProgramTables ProgramTables::find(ByteSpan image, u32 load_address) {
    const Finder f{image, load_address};
    ProgramTables t;
    // Both the makers' and the tuners' lists name the car makers; only the tuners' has the
    // tuning shops. Both are found in one walk.
    std::vector<std::map<int, std::string>> lists = f.lists_with("renault", {{"hks", {}}, {"polyphony", "hks"}});
    t.tuners = std::move(lists[0]), t.makers = std::move(lists[1]);
    t.countries = f.list_with("JP", "US", {});
    for (auto it = t.countries.begin(); it != t.countries.end();) it = it->second.size() == 2 ? std::next(it) : t.countries.erase(it);
    t.categories = f.list_with("CONCEPT", "TUNING", {}); // another list has NORMAL and RACING too (with DIRT and SNOW)
    return t;
}

ProgramTables ProgramTables::of(const std::shared_ptr<const gt3r::CoreImage>& image) {
    // The last image searched, held weakly: the lists of an image let go are not returned for another image.
    static std::mutex mutex;
    static std::weak_ptr<const gt3r::CoreImage> searched;
    static ProgramTables found;
    std::lock_guard lock(mutex);
    if (searched.lock() != image) found = find(image->program, image->load_address), searched = image;
    return found;
}

ProgramTables ProgramTables::from_core(ByteSpan core_file) {
    try {
        const gt3r::CoreImage core = gt3r::CoreImage::decode(core_file);
        return find(core.program, core.load_address);
    } catch (const std::exception&) {
        return {};
    }
}

} // namespace gt4r::menu
