#pragma once

#include "gt4r/net/lobby.h"
#include "net/gamebanana.h"

namespace gt3r {
class Vfs;
class Volume;
namespace gb {
struct Preview;
}
}

namespace gt4r::net {

// Multiplayer installs contain one item from a ZIP. Keep their source hints
// separate from the browser's ownership and update records for full submissions.
class GameBananaSources {
public:
    explicit GameBananaSources(const std::string& data);
    void installed(PackageKind, const std::string& hash, const std::string& label, gt3r::gb::Source,
                   db::SpecDb&, const gt3r::Vfs&);
    ModSources describe(const Member&, db::SpecDb&, const gt3r::Vfs&, const std::string& course_hash) const;

private:
    std::string directory_;
    gt3r::gb::Sources browser_;
    struct Download {
        std::string hash;
        gt3r::gb::Source source;
    };
    std::map<std::string, Download> downloads_;
};

struct GameBananaRequest {
    using Kind = PackageKind;
    Kind kind;
    gt3r::gb::Source source;
    bool peer;
    struct Item {
        std::string label, hash;
        u32 size;
        bool operator==(const Item&) const = default;
    };
    std::vector<Item> items;
    bool operator==(const GameBananaRequest&) const = default;
};

GameBananaRequest gamebanana_request(const Lobby::Offer& offer);
GameBananaRequest gamebanana_course(const gt3r::net::Session&, const Member& host);

// Run on a worker. Only return complete, byte-identical lobby packages in request order.
// Reuse the last staged archive for other items in the same pack. The archive
// and its other contents never enter the player's Mods folder.
std::vector<Bytes> download_packages(gt3r::gb::Job&, gt3r::gb::Client&, const std::string& data,
                                     gt3r::Volume& disc, const GameBananaRequest&, std::shared_ptr<gt3r::gb::Preview>& archive,
                                     const std::optional<Bytes>& local_cars = {});

} // namespace gt4r::net
