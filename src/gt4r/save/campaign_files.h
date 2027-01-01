#pragma once

// A campaign adds one companion to a normal game and garage. A complete
// pending generation can be replayed after an interruption, including on
// document providers without directory-level atomic replacement.
#include "gt4r/base/types.h"

#include <optional>
#include <string>

namespace gt3r::ps2 { struct McDir; }
namespace gt4r::campaign { struct Resolved; }
namespace gt4r::save {

struct CampaignStamp {
    std::string disc, id, name, fingerprint;
    int version = 0;
    u32 key = 0, serial = 0;
    bool championship = false;
    std::string problem(const campaign::Resolved& campaign) const;
};

// 'base' names the game file itself. The companion and journal are in
// the same product folder, so removing the slot removes all generations.
// Ordinary save tools must leave even an interrupted generation intact.
bool has_campaign_files(const std::string& base);
bool has_campaign_files(const gt3r::ps2::McDir& folder);
std::optional<CampaignStamp> campaign_stamp(const std::string& base);
bool recover_campaign(const std::string& base);
// Build and verify a generation in memory before committing it to the journal.
std::string campaign_companion(const CampaignStamp& stamp, ByteSpan game, ByteSpan garage, const std::string& records);
std::optional<std::string> decode_campaign(const std::string& companion, const campaign::Resolved& c,
                                           ByteSpan game, ByteSpan garage, u32 key, u32 serial, std::string* why);
bool commit_campaign(const std::string& base, ByteSpan game, ByteSpan garage, const std::string& companion);
bool write_campaign(const std::string& base, const CampaignStamp& stamp, ByteSpan game, ByteSpan garage, const std::string& records);
std::optional<std::string> campaign_records(const std::string& base, const campaign::Resolved& c,
                                            ByteSpan game, ByteSpan garage, u32 key, u32 serial);

} // namespace gt4r::save
