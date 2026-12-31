#pragma once

#include "gt4r/campaign/campaign.h"
#include "gt4r/save/save_library.h"

namespace gt4r::campaign {

struct Slot : save::SavedGame {
    std::string campaign_id, campaign_name;
};

// A product can be shared by two distinct game discs. The empty ID is
// always the original career, with its original location and product.
class Libraries {
public:
    Libraries(std::string root, DiscInfo disc);
    const DiscInfo& disc() const { return disc_; }
    std::string folder(const std::string& id) const;
    save::SaveLibrary library(const std::string& id) const;
    std::string active() const;
    bool remember(const std::string& id) const;
    bool select(const std::string& id, const std::string& card) const;
    std::vector<Slot> games(save::Codes codes) const;
    std::string check(const std::string& card, save::Codes codes) const;
private:
    DiscInfo disc_;
    std::string root_, dir_, marker_;
};

std::string card_prefix(const Resolved& campaign);

} // namespace gt4r::campaign
