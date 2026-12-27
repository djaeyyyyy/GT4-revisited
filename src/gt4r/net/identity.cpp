#include "gt4r/net/identity.h"

#include <algorithm>
#include <cctype>
#include <string_view>

namespace gt4r::net {

namespace {

// The releases' groups: the releases of one group build every car they share alike (`gt4tool car-digests`), those of two
// groups do not. The name is what a refusal calls the group; the player's words for it, in refusal_text.
struct RegionGroup {
    const char* region; // DiscInfo::region
    const char* id;
    const char* name;
    const char* words;
};
// The online public test builds every car it shares with the US release differently: a group of its own in the same region.
constexpr const char* kTestSerial = "SCUS_974.36";
constexpr RegionGroup kTestGroup = {"us", "gt4-test", "another game (online test)", "the US online public test"};
// Gran Turismo 4 Spec II 1.10, on the online public test's serial: its cars and courses are its own.
constexpr RegionGroup kSpecIIGroup = {"us", "gt4-spec-ii-1.10", "another game (Spec II)", "Gran Turismo 4 Spec II"};
constexpr RegionGroup kGroups[] = {
    {"us", "gt4", "another game", "the US or Korean release"},
    {"kr", "gt4", "another game", "the US or Korean release"},
    {"uk", "gt4-eu", "another game (Europe)", "the European release"},
    {"jp", "gt4-jp", "another game (Japan)", "the Japanese release"},
    {"cn", "gt4-cn", "another game (China)", "the Simplified Chinese release"},
    {"tw", "gt4-tw", "another game (Asia)", "the Traditional Chinese release"},
};
constexpr const char* kCopyName = "a copy of another game";

// A release's group; null for a region without one.
const RegionGroup* group_of(const DiscInfo& info) {
    if (info.mod == DiscMod::SpecII) return &kSpecIIGroup;
    if (info.serial == kTestSerial) return &kTestGroup;
    for (const RegionGroup& g : kGroups)
        if (info.region == g.region) return &g;
    return nullptr;
}

// The player's words for a disc a refusal names; empty for a name that is not ours.
std::string words_of(const std::string& name) {
    if (name == kCopyName) return "a modified or untested copy";
    if (name == kTestGroup.name) return kTestGroup.words;
    if (name == kSpecIIGroup.name) return kSpecIIGroup.words;
    for (const RegionGroup& g : kGroups)
        if (name == g.name) return g.words;
    return {};
}

} // namespace

std::optional<gt3r::net::OnlineDisc> online_disc(const DiscInfo& info) {
    if (info.game != Game::GT4) return std::nullopt;
    gt3r::net::OnlineDisc d;
    if (info.verified && !info.modified)
        if (const RegionGroup* g = group_of(info)) {
            d.id = g->id, d.name = g->name;
            return d;
        }
    d.id = "gt4:" + info.digest, d.name = kCopyName;
    return d;
}

std::string refusal_text(const std::string& text, bool update_required) {
    if (update_required) return "This copy of the game is out of date: it must be updated to play online.";
    if (text.find("Please update") != std::string::npos) return "The host has a newer version of the game: this copy must be updated.";
    if (text.find("another version of a") != std::string::npos) return "The host plays another copy of the disc: both must be the same.";
    // "the host plays <its disc>, you <ours>; discs must match" (gt3r::net::disc_mismatch), both discs ours.
    static constexpr std::string_view kPlays = "the host plays ", kYou = ", you ", kMatch = "; discs must match";
    if (text.starts_with(kPlays) && text.ends_with(kMatch))
        if (const size_t you = text.find(kYou); you != std::string::npos) {
            const std::string host = words_of(text.substr(kPlays.size(), you - kPlays.size()));
            const std::string ours = words_of(text.substr(you + kYou.size(), text.size() - kMatch.size() - you - kYou.size()));
            if (!host.empty() && !ours.empty())
                return "The host's disc is " + host + ", this one " + ours +
                       (host == kSpecIIGroup.words || ours == kSpecIIGroup.words ? ": Spec II races only Spec II."
                        : host == kTestGroup.words || ours == kTestGroup.words ? ": the online public test races only its own discs."
                                                                                 : ": only discs of one region race each other.");
        }
    // The engine's texts as the pages write theirs.
    std::string t = text;
    for (size_t at = 0; (at = t.find("session", at)) != std::string::npos; at += 5) t.replace(at, 7, "lobby");
    if (!t.empty()) t[0] = char(std::toupper(static_cast<unsigned char>(t[0])));
    if (!t.empty() && t.back() != '.') t += '.';
    return t;
}

std::string online_name(const std::optional<std::string>& configured) {
    if (!configured) return kDefaultOnlineName;
    const std::string& t = *configured;
    size_t from = 0, to = t.size();
    while (from < to && std::isspace(static_cast<unsigned char>(t[from]))) ++from;
    while (to > from && std::isspace(static_cast<unsigned char>(t[to - 1]))) --to;
    size_t n = std::min(to - from, kOnlineNameBytes);
    // (Not through a letter of several bytes: a cut before one of its continuation bytes drops the letter.)
    if (n < to - from)
        while (n > 0 && (static_cast<unsigned char>(t[from + n]) & 0xC0) == 0x80) --n;
    const std::string name = t.substr(from, n);
    return name.empty() ? std::string(kDefaultOnlineName) : name;
}

} // namespace gt4r::net
