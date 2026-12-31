#pragma once

#include "gt4r/app/app.h"
#include "gt4r/campaign/library.h"

namespace gt4r::campaign {

// Prepared while the outgoing runtime is still intact. Once started,
// the app and the menus hold the same immutable definition.
struct Launch {
    std::shared_ptr<const Resolved> campaign;
    std::string dir, card;
    bool fresh = false, test = false;
    std::string id() const { return campaign ? campaign->manifest.id : ""; }
};

struct Session {
    explicit Session(App& a) : app(a) {}
    App& app;
    Libraries libraries() const;
    std::vector<Manifest> installed() const;
    std::shared_ptr<const Catalog> catalog();
    std::shared_ptr<const Resolved> read(const Manifest& m);
    std::shared_ptr<const Resolved> find(const std::string& id, std::string& error);
    std::optional<Launch> prepare(const std::string& id, const std::string& card, bool fresh, std::string& error, bool test = false);
    std::optional<Launch> resume(const std::string& card_id, std::string& error);
private:
    std::shared_ptr<const Catalog> catalog_;
};

} // namespace gt4r::campaign

namespace gt4r {
std::unique_ptr<Screen> make_career_screen(App& app, campaign::Launch launch);
}
