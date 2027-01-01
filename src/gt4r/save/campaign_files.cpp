#include "gt4r/save/campaign_files.h"

#include "gt4r/campaign/campaign.h"
#include "gt4r/save/codec.h"
#include "gt4r/save/host_files.h"
#include "formats/ps2/memcard.h"

#include <iomanip>
#include <sstream>

namespace gt4r::save {

namespace {

std::string garage_file(const std::string& base) { return base.substr(0, base.find_last_of("/\\") + 1) + "garage"; }
ByteSpan bytes(std::string_view s) { return {reinterpret_cast<const u8*>(s.data()), s.size()}; }

struct Companion {
    CampaignStamp stamp;
    u32 game = 0, garage = 0;
    std::string records;
};

std::optional<Companion> parse(std::string_view data) {
    const auto start = data.find('\n');
    if (start == data.npos) return {};
    const auto body = data.substr(start + 1);
    if (data.substr(0, start) != "GT4R campaign 1 " + std::to_string(crc32(bytes(body)))) return {};
    const auto at = body.find('\n');
    if (at == body.npos) return {};
    Companion file;
    auto& s = file.stamp;
    std::istringstream in{std::string(body.substr(0, at))};
    if (!(in >> s.disc >> s.id >> s.version >> s.key >> s.serial >> s.championship >> std::quoted(s.fingerprint)
             >> file.game >> file.garage >> std::quoted(s.name)) || !campaign::valid_id(s.id)) return {};
    file.records = body.substr(at + 1);
    return file;
}

bool publish(const std::string& base, ByteSpan game, ByteSpan garage, ByteSpan companion) {
    return host::write_safely(garage_file(base), garage) && host::write_safely(base, game) &&
           host::write_safely(base + ".campaign", companion) && host::remove(base + ".pending");
}

} // namespace

bool has_campaign_files(const std::string& base) {
    return host::exists(base + ".campaign") || host::exists(base + ".pending");
}

bool has_campaign_files(const gt3r::ps2::McDir& folder) {
    for (const auto& f : folder.files)
        if (f.name == folder.name + ".campaign" || f.name == folder.name + ".pending") return true;
    return false;
}

std::string CampaignStamp::problem(const campaign::Resolved& c) const {
    if (id != c.manifest.id || !c.catalog || disc != c.catalog->disc.key) return "This save needs " + name + " on " + disc + ".";
    if (version != c.manifest.save_version) return name + " needs compatible save version " + std::to_string(version) + ".";
    if (championship && fingerprint != c.fingerprint) return "Finish the championship with the previous version of " + name + " first.";
    return {};
}

bool recover_campaign(const std::string& base) {
    if (!host::exists(base + ".pending")) return true;
    const auto raw = host::read(base + ".pending");
    if (!raw) return false;
    const std::string_view data(reinterpret_cast<const char*>(raw->data()), raw->size());
    const size_t start = data.find('\n');
    if (start == data.npos) return false;
    size_t a = 0, b = 0;
    std::istringstream in{std::string(data.substr(0, start))};
    const auto body = data.substr(start + 1);
    if (!(in >> a >> b) || !a || !b || a > body.size() || b > body.size() - a) return false;
    const auto game = bytes(body.substr(0, a)), garage = bytes(body.substr(a, b));
    const auto text = body.substr(a + b);
    const auto f = parse(text);
    return f && crc32(game) == f->game && crc32(garage) == f->garage && publish(base, game, garage, bytes(text));
}

std::optional<CampaignStamp> campaign_stamp(const std::string& base) {
    if (!recover_campaign(base)) return {};
    const auto f = parse(host::read_text(base + ".campaign").value_or(""));
    if (!f) return {};
    return f->stamp;
}

std::optional<std::string> campaign_records(const std::string& base, const campaign::Resolved& c,
                                            ByteSpan game, ByteSpan garage, u32 key, u32 serial) {
    return decode_campaign(host::read_text(base + ".campaign").value_or(""), c, game, garage, key, serial, nullptr);
}

std::optional<std::string> decode_campaign(const std::string& companion, const campaign::Resolved& c,
                                           ByteSpan game, ByteSpan garage, u32 key, u32 serial, std::string* why) {
    const auto f = parse(companion);
    if (f) {
        const auto problem = f->stamp.problem(c);
        if (!problem.empty()) {
            if (why) *why = problem;
            return {};
        }
        if (f->stamp.key == key && f->stamp.serial == serial && f->game == crc32(game) && f->garage == crc32(garage))
            return f->records;
    }
    if (why) *why = "Campaign progress does not match this game and garage. Restore the complete save folder.";
    return {};
}

bool write_campaign(const std::string& base, const CampaignStamp& s, ByteSpan game, ByteSpan garage, const std::string& records) {
    return commit_campaign(base, game, garage, campaign_companion(s, game, garage, records));
}

std::string campaign_companion(const CampaignStamp& s, ByteSpan game, ByteSpan garage, const std::string& records) {
    std::ostringstream header;
    header << s.disc << ' ' << s.id << ' ' << s.version << ' ' << s.key << ' ' << s.serial << ' ' << s.championship
           << ' ' << std::quoted(s.fingerprint) << ' ' << crc32(game) << ' ' << crc32(garage) << ' ' << std::quoted(s.name) << '\n';
    const auto body = header.str() + records;
    return "GT4R campaign 1 " + std::to_string(crc32(bytes(body))) + "\n" + body;
}

bool commit_campaign(const std::string& base, ByteSpan game, ByteSpan garage, const std::string& companion) {
    if (!parse(companion)) return false;
    const auto sizes = std::to_string(game.size()) + " " + std::to_string(garage.size()) + "\n";
    Bytes data(sizes.begin(), sizes.end());
    data.reserve(sizes.size() + game.size() + garage.size() + companion.size());
    data.insert(data.end(), game.begin(), game.end());
    data.insert(data.end(), garage.begin(), garage.end());
    data.insert(data.end(), companion.begin(), companion.end());
    return host::write_safely(base + ".pending", data) && publish(base, game, garage, bytes(companion));
}

} // namespace gt4r::save
