#pragma once

#include "gt4r/campaign/progress.h"
#include "gt4r/menu/game_internal.h"

namespace gt4r::menu {

struct CampaignPrize {
    std::string key;
    const campaign::Event* event = nullptr;
    const campaign::Reward* reward = nullptr;
    bool inherited = false;
};

struct CampaignMenus {
    std::weak_ptr<script::Module> events, presents;
    std::vector<CampaignPrize> prizes;
    std::weak_ptr<LiveWidget> page, focus;
    const campaign::Event* ending_prize = nullptr;
    bool ending_pending = false;
    // The sold-out bits are keyed by the original offer, even after filtering.
    std::map<int, int> used_slots;
    std::map<int, const campaign::UsedOffer*> used;
};

CampaignMenus& campaign_menus(GameNatives& n);
campaign::Progress campaign_progress(GameNatives& n);
void campaign_lists(GameNatives& n);
void campaign_dealers(GameNatives& n, const std::shared_ptr<script::Module>& into);
void campaign_used_week(GameNatives& n, const std::string& name, const std::shared_ptr<script::Module>& into);
int campaign_used_slot(GameNatives& n, int index);
std::optional<int> campaign_make_used(GameNatives& n, s32& seed, s32& paint, s32& meters);
std::optional<u32> campaign_price(GameNatives& n, const std::string& car);
std::string campaign_dealer_lock(GameNatives& n, LiveWidget& page, LiveWidget& w);
void campaign_presents(GameNatives& n);
void campaign_result(GameNatives& n, const RaceResult& result);
void campaign_page(Runtime& rt);
bool campaign_blocked(Runtime& rt, LiveWidget& page, LiveWidget& focus);
std::string campaign_lock(GameNatives& n, const campaign::Event& event);

} // namespace gt4r::menu
