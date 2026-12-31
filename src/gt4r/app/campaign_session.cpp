#include "gt4r/app/campaign_session.h"

#include "gt4r/save/host_files.h"
#include "gt4r/menu/program_tables.h"
#include "gt4r/menu/game.h"
#include "vfs/vfs.h"

#include <chrono>
#include <filesystem>

namespace gt4r {

campaign::Session& App::campaigns() {
    if (!campaigns_) campaigns_ = std::make_shared<campaign::Session>(*this);
    return *campaigns_;
}

void App::play_campaign(std::shared_ptr<const campaign::Resolved> campaign) {
    if (playing_campaign_ == campaign) return;
    // A campaign can change progression, prizes and even ordinary disc
    // events. Detach before its first menu tick, including tests and resumes.
    // Keep the account and let earlier stock awards finish syncing in idle().
    if (campaign && !playing_campaign_) achievements.close_disc();
    playing_campaign_ = std::move(campaign);
    load_achievements_ = !playing_campaign_;
    db_.reset(), db_tried_ = false;
}

namespace campaign {

Libraries Session::libraries() const { return {app.save_dir(), app.disc() ? app.disc()->info() : DiscInfo{}}; }

std::vector<Manifest> Session::installed() const {
    if (!app.disc() || app.disc()->info().game != Game::GT4 || !app.vfs()) return {};
    return discover(app.vfs()->mods(), app.disc()->info());
}

std::shared_ptr<const Catalog> Session::catalog() {
    if (!app.disc()) throw FormatError("Open a GT Mode disc first.");
    if (!catalog_) catalog_ = Catalog::read(*app.disc());
    return catalog_;
}

std::shared_ptr<const Resolved> Session::read(const Manifest& m) {
    auto* db = app.db();
    if (!db || !app.vfs()) throw FormatError("The car database could not be read.");
    if (!app.playing_campaign()) return resolve(m, catalog(), app.vfs()->mods(), *db);
    // Validating a different slot (or rechecking after a mod change) must
    // not see aliases injected by the currently running career.
    auto* files = app.vfs();
    db::SpecDb base([files](const auto& path) { return files->read(path); }, [files](const auto& path) { return files->list_dir(path); });
    const auto names = menu::ProgramTables::of(app.disc()->program_image());
    base.set_names(names.makers, names.tuners, names.countries);
    base.set_dealer_lists(menu::dealer_lists_file(app.disc()->info().region));
    return resolve(m, catalog(), files->mods(), base);
}

std::shared_ptr<const Resolved> Session::find(const std::string& id, std::string& error) try {
    error.clear();
    if (id.empty()) return {};
    std::string why;
    for (const auto& m : installed()) {
        if (m.id != id) continue;
        if (!m.problem.empty()) {
            why = m.problem;
            continue;
        }
        auto c = read(m);
        error = c->error();
        return c->playable() ? c : nullptr;
    }
    error = why.empty() ? "Install or enable campaign " + id + " in Mods to open this save." : why;
    return {};
} catch (const std::exception& ex) {
    error = ex.what();
    return {};
}

std::optional<Launch> Session::prepare(const std::string& id, const std::string& card, bool fresh, std::string& error, bool test) try {
    Launch launch;
    launch.campaign = find(id, error);
    if (!error.empty()) return {};
    const auto libs = libraries();
    launch.dir = libs.folder(id);
    launch.fresh = fresh, launch.test = test;
    if (test) {
        if (!launch.campaign || !fresh) throw FormatError("Choose a campaign to test.");
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        launch.dir = app.data_dir() + "campaign-tests/" + std::to_string(now);
        if (host::exists(launch.dir) || !host::make_dirs(launch.dir)) throw FormatError("Cannot create a temporary game.");
    }
    if (launch.dir.empty()) throw FormatError("No save folder is available.");
    const save::SaveLibrary lib(launch.dir, libs.library(id).product());
    launch.card = fresh ? lib.new_card() : card.empty() ? lib.current() : card;
    if (!fresh && (launch.campaign || !card.empty())) {
        if (!app.db()) throw FormatError("The car database could not be read.");
        auto codes = save::database_codes(*app.db());
        codes.campaign = launch.campaign;
        error = libs.check(launch.card, codes);
        if (!error.empty()) return {};
    }
    return launch;
} catch (const std::exception& ex) {
    error = ex.what();
    return {};
}

std::optional<Launch> Session::resume(const std::string& card_id, std::string& error) {
    if (!card_id.starts_with("campaign/")) return prepare("", "", false, error);
    const auto end = card_id.find('/', 9);
    const auto id = card_id.substr(9, end - 9);
    auto c = find(id, error);
    if (!c) return {};
    const auto prefix = card_prefix(*c);
    if (!card_id.starts_with(prefix)) {
        error = "This race needs the campaign version used to suspend it.";
        return {};
    }
    const auto lib = libraries().library(id);
    for (const auto& card : lib.cards())
        if (prefix + std::filesystem::path(card).lexically_relative(libraries().folder(id)).generic_string() == card_id)
            return prepare(id, card, false, error);
    error = "This campaign's saved game is missing.";
    return {};
}

} // namespace campaign
} // namespace gt4r
