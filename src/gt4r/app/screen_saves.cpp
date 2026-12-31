// The saved games: every game in the data folder (save/save_library.h) with its name and date; load one, start a new one, save the
// one being played, export one to a PlayStation 2 memory card image and import one, take one away. From the home screen, from the
// title's Save Game, and from Prologue's save and load items.

#include "gt4r/app/app.h"
#include "gt4r/app/page.h"
#include "gt4r/app/screen_saves.h"

#include "base/file.h"
#include "base/log.h"
#include "gt4r/save/card_image.h"
#include "gt4r/save/save_library.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <ctime>
#include <memory>
#include <utility>

namespace gt4r {

namespace {

constexpr SDL_DialogFileFilter kCards[] = {{"PlayStation 2 memory card", "ps2;mcd;bin"}, {"All files", "*"}};

std::string date_text(std::time_t t) {
    char out[32] = "";
    if (const std::tm* tm = t ? std::localtime(&t) : nullptr) std::strftime(out, sizeof out, "%Y-%m-%d %H:%M", tm);
    return out;
}
std::string grouped(s64 v) {
    std::string s = std::to_string(v);
    for (int at = int(s.size()) - 3; at > 0; at -= 3) s.insert(size_t(at), ",");
    return s;
}

class SavesScreen : public Screen {
public:
    SavesScreen(App& app, SavesHooks hooks) : hooks_(std::move(hooks)) {
        prologue_ = app.disc() && app.disc()->info().game == Game::Prologue;
        libraries_ = std::make_unique<campaign::Libraries>(app.campaigns().libraries());
        library_ = std::make_unique<save::SaveLibrary>(libraries_->library(""));
        refresh_campaigns(app);
        list(app);
        if (!hooks_.message.empty()) say(hooks_.message, true);
    }

    bool landscape_ui() const override { return true; }
    void update(App& app, double) override {
        if (mods_seen_ != app.mods_generation()) refresh_campaigns(app);
        if (question_.open()) return question_.update(app);
        if (std::exchange(stale_, false)) list(app); // (back from the editor)
        if (window_.waiting()) {
            std::string path, error;
            if (!window_.take(path, error)) return;
            if (!path.empty()) take_file(app, path);
            else if (!error.empty()) say(error, true);
            return;
        }
        build(app);
        rows_.update(app);
        if (go_) {
            const std::function<void()> go = std::exchange(go_, {});
            note_.clear();
            go();
        }
        if (app.menu().pressed(PadButton::Triangle)) {
            note_.clear();
            if (campaign_ >= 0) rows_.selected = campaign_ + 1, campaign_ = -1;
            else if (picking_) picking_ = false, rows_.selected = first_game() - 2;
            else if (chosen_ >= 0) rows_.selected = first_game() + chosen_, chosen_ = -1;
            else app.pop();
        }
        if (closing_) app.pop();
    }

    void render(App& app, Ui& ui) override {
        build(app);
        const bool detail = chosen_ >= 0 && chosen_ < int(games_.size());
        std::string heading = "Saved games";
        std::string hint = prologue_ ? "Gran Turismo 4 Prologue" : "Gran Turismo 4";
        if (picking_) {
            heading = campaign_ < 0 ? "Choose a campaign" : choices_[size_t(campaign_)].name;
            hint = "New game";
        } else if (detail) {
            const auto& g = games_[size_t(chosen_)];
            heading = g.name.empty() ? "Unnamed save" : g.name;
            hint = (g.campaign_id.empty() ? "" : g.campaign_name + "   ") + date_text(g.when);
        }
        page_header(app, ui, heading, hint, !detail && !picking_ && hooks_.start ? "Back to game" : "Back");
        auto area = gt3r::menu_body(ui);
        if (window_.waiting()) area = gt3r::menu_message(ui, area, "Choose a file in the system picker.");
        else if (!note_.empty()) area = gt3r::menu_message(ui, area, note_, bad_);
        else if (games_.empty() && !detail && !picking_)
            area = gt3r::menu_message(ui, area, prologue_ ? "Start a School lesson to create your first save." : "Start GT Mode to create your first save.");
        rows_.render(ui, area);
        ui.footer(rows_.hint() + (detail ? "   {Triangle} Back to list" : "   {Triangle} Back"));
        if (question_.open()) question_.render(ui);
    }

private:
    void preview(App& app, size_t index) {
        campaign_ = int(index), rows_.selected = 0;
        const auto& m = choices_[index];
        unavailable_ = m.problem;
        preview_.reset();
        if (unavailable_.empty()) preview_ = app.campaigns().find(m.id, unavailable_);
        if (!unavailable_.empty()) say(unavailable_, true);
    }
    void refresh_campaigns(App& app) {
        mods_seen_ = app.mods_generation();
        const auto root = campaign_ < 0 ? std::string() : choices_[size_t(campaign_)].root;
        choices_ = app.campaigns().installed();
        if (campaign_ < 0) return;
        note_.clear();
        for (size_t i = 0; i < choices_.size(); ++i)
            if (choices_[i].root == root) return preview(app, i);
        campaign_ = -1, rows_.selected = 0;
        preview_.reset();
        say("Campaign removed. Choose another campaign.", true);
    }
    void list(App& app) {
        games_.clear();
        try {
            if (db::SpecDb* db = app.db()) games_ = libraries_->games(save::database_codes(*db));
            if (!hooks_.active_card.empty())
                for (auto& g : games_) g.current = g.card == hooks_.active_card;
        } catch (const std::exception& e) {
            say(e.what(), true);
        }
        if (chosen_ >= int(games_.size())) chosen_ = -1;
    }
    void say(std::string text, bool bad = false) { note_ = std::move(text), bad_ = bad; }
    int first_game() const { return (hooks_.save_now ? 1 : 0) + 2; }

    void start(App& app, const std::string& id, const std::string& card = {}) {
        std::string error;
        auto launch = app.campaigns().prepare(id, card, card.empty(), error);
        if (!launch) return say(error, true);
        if (hooks_.start) {
            error = hooks_.start(std::move(*launch));
            if (!error.empty()) return say(error, true);
            closing_ = true;
        } else {
            if (!card.empty() && !libraries_->select(id, card)) return say("Could not update the selected save. Check your save folder.", true);
            chosen_ = campaign_ = -1, picking_ = false, rows_.selected = 0, stale_ = true;
            app.push(make_career_screen(app, std::move(*launch)));
        }
    }

    // The page's rows as they are now; what one does is done after the rows' own turn (go_).
    void build(App& app) {
        App* ap = &app;
        rows_.rows.clear();
        const auto row = [this](std::string label, std::string value, std::string hint, std::function<void()> what) {
            rows_.action(std::move(label), std::move(value), std::move(hint), [this, what = std::move(what)] { go_ = what; });
        };
        if (picking_ && campaign_ < 0) {
            row("Original GT Mode", libraries_->disc().key, "start", [this, ap] { start(*ap, ""); });
            for (size_t i = 0; i < choices_.size(); ++i) {
                const auto& m = choices_[i];
                row(m.name, m.problem.empty() ? m.author + "   " + m.version : "Unavailable", "details", [this, ap, i] {
                    preview(*ap, i);
                });
            }
            return;
        }
        if (picking_) {
            const auto& m = choices_[size_t(campaign_)];
            row("Start new game", unavailable_.empty() ? "New slot" : "Unavailable", "start", [this, ap, m] {
                if (!unavailable_.empty()) return say(unavailable_, true);
                start(*ap, m.id);
            });
            if (preview_) {
                rows_.info("RetroAchievements", "Off for custom campaigns");
                rows_.info("Events", std::to_string(preview_->events.size()));
                if (preview_->rules.credits) rows_.info("Starting credits", grouped(*preview_->rules.credits));
            }
            if (!m.description.empty()) rows_.info("About", m.description);
            if (!m.author.empty()) rows_.info("Author", m.author);
            rows_.info("Version", m.version);
            rows_.info("Disc", campaign::join(m.discs, " or "));
            for (const auto& pack : m.mods) rows_.info("Requires mod", pack);
            for (const auto& parent : m.parents) rows_.info("Requires campaign", parent);
            for (const auto& paint : m.liveries) rows_.info("Requires livery", paint);
            if (preview_)
                for (const auto& warning : preview_->notices) rows_.info("Warning", warning.message);
            return;
        }
        if (chosen_ >= 0 && chosen_ < int(games_.size())) {
            const auto g = games_[size_t(chosen_)];
            if (g.readable || !g.campaign_id.empty())
                row(hooks_.start ? "Load" : "Load save", g.current ? "Active" : "", "play", [this, g, ap] { start(*ap, g.campaign_id, g.card); });
            if (!g.campaign_id.empty()) rows_.info("RetroAchievements", "Off for custom campaigns");
            if (g.campaign_id.empty()) row("Export PS2 card image", "", "choose file", [this, g, ap] {
                from_ = g.card;
                ask(*ap, true, (g.name.empty() ? std::string("GT4") : g.name) + ".ps2");
            });
            // (Not while a game runs: it saves by itself.)
            if (g.campaign_id.empty() && g.readable && !hooks_.start) row("Edit", "", "open editor", [this, g, ap] { ap->push(make_save_editor(*ap, g.card)), stale_ = true; });
            row("Delete", "", "delete", [this, g] {
                if (g.current && hooks_.start) return say("Load another save before deleting the current one.", true);
                const auto name = g.name.empty() ? "Unnamed save" : g.name;
                question_.ask("Delete saved game?", {name + "   " + date_text(g.when), "This cannot be undone."},
                              "Delete", "Cancel", [this, g] {
                    auto lib = libraries_->library(g.campaign_id);
                    if (!lib.remove(g.card)) return say("Could not delete save " + g.card, true);
                    if (g.current && !g.campaign_id.empty() && lib.cards().empty()) libraries_->remember("");
                    say("Save deleted.");
                    chosen_ = -1;
                    rows_.selected = 0;
                    stale_ = true;
                });
            });
            return;
        }
        if (hooks_.save_now)
            row("Save now", "", "save", [this] {
                const std::string why = hooks_.save_now();
                if (why.empty()) say("Game saved."), stale_ = true;
                else say(why, true);
            });
        row("New game", "New slot", "start", [this, ap] {
            if (choices_.empty()) start(*ap, "");
            else picking_ = true, rows_.selected = 0;
        });
        row("Import PS2 card image", "", "choose file", [this, ap] { ask(*ap, false, {}); });
        for (size_t i = 0; i < games_.size(); ++i) {
            const auto& g = games_[i];
            std::string label = g.readable ? (g.name.empty() ? std::string("(no name)") : g.name) : std::string("(cannot be read)");
            if (g.readable && !prologue_) label += "   Cr. " + grouped(g.money) + "   day " + std::to_string(g.day) + "   " + std::to_string(g.cars) + (g.cars == 1 ? " car" : " cars");
            if (!g.campaign_id.empty()) label = g.campaign_name + "   /   " + label;
            row(label, (g.current ? "Active   " : "") + date_text(g.when), "open", [this, i] { chosen_ = int(i), rows_.selected = 0; });
        }
    }

    // A file to write or read, chosen in the system's window.
    void ask(App& app, bool write, const std::string& name) {
        writing_ = write;
        if (write) window_.save_file(app, kCards, SDL_arraysize(kCards), name);
        else window_.open_file(app, kCards, SDL_arraysize(kCards));
    }

    void take_file(App& app, const std::string& path) {
        if (writing_) {
            std::string why;
            const Bytes image = save::export_card(from_, std::nullopt, &why, library_->product());
            if (image.empty()) return say("Export failed. " + why, true);
            // (Through the engine's host files: a path, or what Android's picker gives, a content:// address.)
            if (gt3r::write_host_file(path, image)) say("Exported as " + path);
            else say("Could not write to " + path, true);
            return;
        }
        const Bytes image = gt3r::read_host_file(path).value_or(Bytes{});
        const std::string card = library_->new_card();
        const save::CardImageResult r = save::import_card(image, card, library_->product());
        if (r.ok) say("Save imported.");
        else if (std::find(r.folders.begin(), r.folders.end(), "BASCUS-97102GAMEDATA") != r.folders.end() && !prologue_)
            say("This is a GT3 save. To transfer licenses and credits, press Start on the GT Mode Game Status screen.", true);
        else say("Import failed. " + (r.message.empty() ? std::string("Choose a PS2 memory card image.") : r.message), true);
        list(app);
    }

    SavesHooks hooks_;
    bool prologue_ = false, closing_ = false, writing_ = false, stale_ = false, bad_ = false;
    std::unique_ptr<save::SaveLibrary> library_;
    std::unique_ptr<campaign::Libraries> libraries_;
    std::vector<campaign::Slot> games_;
    std::vector<campaign::Manifest> choices_;
    u32 mods_seen_ = 0;
    bool picking_ = false;
    int campaign_ = -1;
    std::string unavailable_;
    std::shared_ptr<const campaign::Resolved> preview_;
    FileWindow window_;
    std::string note_, from_;
    PageRows rows_;
    PageQuestion question_;
    std::function<void()> go_;
    int chosen_ = -1;
};

} // namespace

std::unique_ptr<Screen> make_saves_screen(App& app, SavesHooks hooks) { return std::make_unique<SavesScreen>(app, std::move(hooks)); }

} // namespace gt4r
