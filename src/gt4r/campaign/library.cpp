#include "gt4r/campaign/library.h"

#include "gt4r/save/campaign_files.h"
#include "gt4r/save/host_files.h"

#include <algorithm>

namespace gt4r::campaign {

Libraries::Libraries(std::string root, DiscInfo disc) : disc_(std::move(disc)), root_(std::move(root)) {
    if (root_.empty()) return;
    if (root_.back() != '/' && root_.back() != '\\') root_ += '/';
    if (disc_.game == Game::GT4 && !disc_.key.empty() && relative_asset(disc_.key) && disc_.key.find('/') == std::string::npos) {
        dir_ = root_ + "campaigns/" + disc_.key;
        marker_ = root_ + "campaigns/current-" + disc_.key;
    }
}

std::string Libraries::folder(const std::string& id) const {
    if (!id.empty()) return dir_.empty() || !valid_id(id) ? "" : dir_ + "/" + id;
    std::string path = root_ + own_games_folder(disc_);
    while (path.size() > 1 && (path.back() == '/' || path.back() == '\\')) path.pop_back();
    return path;
}

save::SaveLibrary Libraries::library(const std::string& id) const {
    return {folder(id), disc_.product.empty() ? "BASCUS-97328" : disc_.product};
}

std::string Libraries::active() const {
    if (marker_.empty()) return {};
    return std::string(gt3r::trim(host::read_text(marker_).value_or("")));
}

bool Libraries::remember(const std::string& id) const {
    if (id.empty()) return marker_.empty() || !host::exists(marker_) || host::remove(marker_);
    if (folder(id).empty() || !host::make_dirs(dir_)) return false;
    if (active() == id) return true;
    const auto line = id + "\n";
    return host::write_safely(marker_, ByteSpan(reinterpret_cast<const u8*>(line.data()), line.size()));
}

bool Libraries::select(const std::string& id, const std::string& card) const {
    auto lib = library(id);
    const auto saved = lib.cards();
    if (std::find(saved.begin(), saved.end(), card) == saved.end()) return false;
    const auto old = lib.current();
    if (card != old && !lib.set_current(card)) return false;
    if (remember(id)) return true;
    if (card != old) lib.set_current(old);
    return false;
}

std::vector<Slot> Libraries::games(save::Codes codes) const {
    const auto now = active();
    std::vector<Slot> out;
    codes.campaign.reset();
    for (const auto& game : library("").games(codes)) {
        Slot s{game, "", "Original"};
        s.current &= now.empty();
        out.push_back(std::move(s));
    }
    // Listing a removed or disabled campaign must not need its package.
    if (dir_.empty()) return out;
    for (const auto& folder : host::entries(dir_)) {
        if (!folder.dir || !valid_id(folder.name)) continue;
        const auto lib = library(folder.name);
        const auto current = lib.current();
        for (const auto& card : lib.cards()) {
            Slot s;
            s.card = card, s.current = now == folder.name && card == current;
            s.campaign_id = s.campaign_name = folder.name;
            const auto file = lib.game_file(card);
            if (const auto stamp = save::campaign_stamp(file); stamp && stamp->disc == disc_.key && stamp->id == folder.name) {
                s.campaign_name = stamp->name;
                auto identity = std::make_shared<Resolved>();
                auto catalog = std::make_shared<Catalog>();
                catalog->disc = disc_;
                identity->catalog = catalog, identity->manifest.id = stamp->id;
                identity->manifest.save_version = stamp->version, identity->fingerprint = stamp->fingerprint;
                codes.campaign = identity;
                menu::GameState state;
                s.readable = lib.open(card, codes).load(state) == save::Result::Ok;
                if (s.readable) {
                    s.name = state.username, s.money = state.money, s.cars = state.garage_count();
                    s.day = int(state.today) - int(menu::GameState::kFirstDay) + 1;
                }
            }
            s.when = host::mtime(file).value_or(0);
            out.push_back(std::move(s));
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.when > b.when; });
    return out;
}

std::string Libraries::check(const std::string& card, save::Codes codes) const {
    const std::string id = codes.campaign ? codes.campaign->manifest.id : "";
    const auto lib = library(id);
    const auto slots = lib.cards();
    if (std::find(slots.begin(), slots.end(), card) == slots.end()) return "Save slot missing. Choose another saved game.";
    if (codes.campaign) {
        const auto stamp = save::campaign_stamp(lib.game_file(card));
        if (!stamp) return "Campaign data missing or damaged. Restore the complete slot before playing.";
        if (const auto problem = stamp->problem(*codes.campaign); !problem.empty()) return problem;
    }
    menu::GameState probe;
    if (lib.open(card, codes).load(probe) != save::Result::Ok) return "The save and its garage could not be read together. Restore the complete slot.";
    return {};
}

std::string card_prefix(const Resolved& c) {
    return "campaign/" + c.manifest.id + "/" + c.fingerprint + "/";
}

} // namespace gt4r::campaign
