#include "gt4r/save/save_library.h"

#include "gt4r/save/card_image.h"
#include "gt4r/save/campaign_files.h"
#include "gt4r/save/host_files.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <sstream>

namespace gt4r::save {

namespace fs = std::filesystem;

namespace {

std::time_t file_time(const fs::path& p) { return host::mtime(p.string()).value_or(0); }

} // namespace

SaveLibrary::SaveLibrary(std::string data_dir, std::string product) : dir_(std::move(data_dir)), product_(std::move(product)) {
    const bool region = product_.size() > 2 && product_[0] == 'B' && (product_[1] == 'A' || product_[1] == 'I' || product_[1] == 'E' || product_[1] == 'K' || product_[1] == 'C');
    game_ = (region ? product_ : "BA" + product_) + "GAMEDATA";
}

std::string SaveLibrary::marker() const { return (fs::path(dir_) / "games" / ("current-" + product_)).string(); }

std::string SaveLibrary::game_file(const std::string& card) const { return (fs::path(card) / game_ / game_).string(); }

bool SaveLibrary::holds_game(const std::string& card) const {
    if (card.empty()) return false;
    const auto file = game_file(card);
    return host::is_file(file) || has_campaign_files(file);
}

std::string SaveLibrary::current() const {
    if (dir_.empty()) return {};
    const std::string first = (fs::path(dir_) / "memorycard").string();
    const std::optional<std::string> text = host::read_text(marker());
    std::istringstream in(text.value_or(""));
    std::string name;
    if (text && std::getline(in, name)) {
        if (!name.empty() && name.back() == '\r') name.pop_back();
        const fs::path p = fs::path(name).make_preferred(); // (written with '/': Windows' own separator, as cards() names them)
        // (Inside the data folder: "memorycard" or "games/<number>".)
        if (!name.empty() && p.is_relative() && name.find("..") == std::string::npos) {
            const std::string card = (fs::path(dir_) / p).string();
            if (card == first || holds_game(card) || cards().empty()) return card;
        }
    }
    if (holds_game(first)) return first;
    const std::vector<std::string> all = cards();
    return all.empty() ? first : all[0];
}

bool SaveLibrary::set_current(const std::string& card) {
    if (dir_.empty()) return false;
    host::make_dirs((fs::path(dir_) / "games").string());
    const auto name = fs::path(card).lexically_relative(dir_).generic_string();
    if (name.empty() || name.find("..") != name.npos) return false;
    const auto text = name + "\n";
    return host::write_safely(marker(), ByteSpan(reinterpret_cast<const u8*>(text.data()), text.size()));
}

std::vector<std::string> SaveLibrary::cards() const {
    std::vector<std::string> out;
    if (dir_.empty()) return out;
    const std::string first = (fs::path(dir_) / "memorycard").string();
    if (holds_game(first)) out.push_back(first);
    const fs::path games = fs::path(dir_) / "games";
    for (const host::HostDirEntry& e : host::entries(games.string()))
        if (e.dir && holds_game((games / e.name).string())) out.push_back((games / e.name).string());
    // Newest first, each card's time read once.
    std::vector<std::pair<std::time_t, std::string>> timed;
    for (std::string& card : out) timed.emplace_back(file_time(fs::path(card) / game_ / game_), std::move(card));
    std::sort(timed.begin(), timed.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    out.clear();
    for (auto& t : timed) out.push_back(std::move(t.second));
    return out;
}

std::string SaveLibrary::new_card() const {
    if (dir_.empty()) return {};
    const std::string first = (fs::path(dir_) / "memorycard").string();
    if (!host::exists((fs::path(first) / game_).string())) return first;
    for (int i = 2;; ++i) {
        char number[16];
        std::snprintf(number, sizeof number, "%04d", i);
        const fs::path p = fs::path(dir_) / "games" / number;
        if (!host::exists((p / game_).string())) return p.string();
    }
}

bool SaveLibrary::remove(const std::string& card) {
    if (!holds_game(card)) return false;
    if (!host::remove_all((fs::path(card) / game_).string())) return false;
    if (!host::remove_all((fs::path(card) / (game_ + ".modevents")).string())) return false;
    if (fs::path(card).parent_path().filename() == "games" && host::entries(card).empty()) host::remove(card);
    return true;
}

u64 SaveLibrary::change_mark(const std::string& card) const {
    if (!holds_game(card)) return 0;
    u64 mark = 0xCBF29CE484222325ull;
    const auto base = game_file(card);
    for (const std::string& p : {base, (fs::path(card) / game_ / "garage").string(), base + ".campaign", base + ".pending",
                                 (fs::path(card) / (game_ + ".modevents")).string()}) {
        const std::optional<std::time_t> t = host::mtime(p);
        const u64 size = host::size(p).value_or(0);
        for (const u64 v : {t ? u64(*t) : u64(0), size}) mark = (mark ^ v) * 0x100000001B3ull;
        // And the contents: a file's time can be as coarse as a second or two (FAT file systems, some C libraries'), so
        // two saves of the same size in that time would mark the same.
        if (const std::optional<Bytes> b = host::read(p))
            for (const u8 c : *b) mark = (mark ^ c) * 0x100000001B3ull;
    }
    return mark ? mark : 1;
}

SavedGame SaveLibrary::describe(const std::string& card, bool current, const Codes& codes) const {
    SavedGame g;
    g.card = card, g.current = current, g.when = file_time(fs::path(card) / game_ / game_);
    menu::GameState s;
    g.readable = GameSave(card, codes, {}, product_).load_summary(s) == Result::Ok;
    if (g.readable) g.name = s.username, g.money = s.money, g.day = int(s.today) - int(menu::GameState::kFirstDay) + 1, g.cars = s.garage_count();
    return g;
}

std::vector<SavedGame> SaveLibrary::games(const Codes& codes) const {
    std::vector<SavedGame> out;
    const std::string now = current();
    for (const std::string& card : cards()) out.push_back(describe(card, card == now, codes));
    return out;
}

std::optional<SavedGame> SaveLibrary::current_game(const Codes& codes) const {
    const std::string now = current();
    if (!holds_game(now)) return std::nullopt;
    return describe(now, true, codes);
}

} // namespace gt4r::save
