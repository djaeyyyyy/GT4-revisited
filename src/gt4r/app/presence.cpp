#include "gt4r/app/presence.h"

#include "gt4r/app/app.h"

#include "app/online_lobby.h"
#include "gt4r/net/lobby.h"
#include "gt4r/net/version_check.h"

#include "base/config.h"
#include "base/log.h"
#include "net/join_link.h"
#include "net/rendezvous.h"
#include "net/session.h"
#include "platform/android_activity.h"

#include <SDL3/SDL.h>

#include <ctime>
#include <map>
#include <thread>

namespace gt4r {

namespace {

constexpr const char* kLogo = "logo"; // the application's art asset: the app's icon
constexpr double kAskEvery = 1.0;     // seconds

} // namespace

Presence& discord_status() {
    static Presence p;
    return p;
}

bool Presence::enabled(App& app) { return gt3r::to_lower(app.config().get("discord", "status").value_or("off")) == "on"; }

bool Presence::show_join_code(App& app) { return gt3r::to_lower(app.config().get("discord", "join_code").value_or("off")) == "on"; }

void Presence::set_show_join_code(App& app, bool on) {
    app.config().set("discord", "join_code", on ? "on" : "off");
    app.save_config();
    next_ask_ = 0; // at once
}

std::string Presence::app_id(App& app) {
    const std::string id = std::string(gt3r::trim(app.config().get("discord", "app_id").value_or("")));
    return id.empty() ? std::string(kDiscordAppId) : id;
}

void Presence::set_enabled(App& app, bool on) {
    app.config().set("discord", "status", on ? "on" : "off");
    app.save_config();
    apply(app);
}

void Presence::startup(App& app, bool allowed) {
    allowed_ = allowed && supported();
    // Join links (gt4r://join/<CODE>; the engine's net/join_link.h), with or without the status: registered for this user
    // (in the background: Linux runs xdg-mime), and taken from copies started with one while this one runs.
    if (allowed_) {
        std::thread([] {
            if (!gt3r::platform::discord::register_url_scheme(gt3r::net::join_link_config().scheme, "GT4 Revisited"))
                LOG_WARN("Could not register the %s:// join links", gt3r::net::join_link_config().scheme.c_str());
        }).detach();
        std::string error;
        if (!gt3r::net::join_links().open(&error)) LOG_WARN("Join links from other copies: %s", error.c_str());
    }
    apply(app);
}

void Presence::apply(App& app) {
    const std::string id = app_id(app);
    if (allowed_ && enabled(app) && !id.empty()) {
        if (!client_.running()) { // the session's clock starts
            since_ = (long long)std::time(nullptr);
            disc_ = app.disc() ? app.disc()->info().key : "";
        }
        client_.start(id, true); // (and how Discord starts the game for a Join)
        next_ask_ = 0; // say what we are doing at once
    } else {
        client_.stop();
    }
}

void Presence::shutdown() {
    client_.stop();
    gt3r::net::join_links().close();
}

std::optional<std::string> Presence::take_join() {
    if (std::optional<std::string> secret = client_.take_join()) return secret;
    return gt3r::net::join_links().take();
}

gt3r::platform::DiscordActivity Presence::activity(const PresenceText& t, long long since) {
    gt3r::platform::DiscordActivity a;
    a.details = t.details.empty() ? "In the menus" : t.details;
    a.state = t.state;
    a.start = since;
    a.large_image = kLogo;
    a.large_text = "GT4 Revisited " + net::this_version().to_string();
    a.party_size = t.party_size;
    a.party_max = t.party_max;
    return a;
}

void Presence::frame(App& app, const Screen* top) {
    // A join link opened while the game runs (the engine's net/join_link.h) opens as a Join from Discord below. Other
    // copies' links are answered every frame, so they never start a second copy.
    gt3r::net::join_links().poll();
#if defined(SDL_PLATFORM_ANDROID)
    // Android opens a link in the game's activity (GT3Activity.takeJoinLink), at launch or while it runs.
    if (++android_link_frames_ % 30 == 0) {
        std::string link = gt3r::platform::with_activity_method("takeJoinLink", "()Ljava/lang/String;", [](JNIEnv* env, jobject act, jmethodID m) {
            return gt3r::platform::take_java_string(env, static_cast<jstring>(env->CallObjectMethod(act, m)));
        });
        if (!link.empty()) gt3r::net::join_links().add(std::move(link));
    }
#endif
    if (top && top->update_prompts() && app.disc() && gt3r::net::join_links().waiting()) {
        std::string server, code;
        if (gt3r::net::parse_join_link(gt3r::net::join_links().take().value_or(""), server, code)) {
            gt3r::request_launch_session({gt3r::LaunchSession::Kind::Join, code, server, true});
            if (top->follows_aspect()) app.pop(); // (the game's title: its menus give way)
            app.push(make_online_game_screen(app));
            return; // (`top` is gone)
        }
    }
    if (!client_.running()) return;
    // A Join clicked in Discord on the home screen or the game's title: the home screen's Online battle opens and joins
    // through the friend's relay server (gt3r::LaunchSession). In an open lobby the lobby takes it instead.
    if (top && top->update_prompts() && app.disc() && client_.join_waiting()) {
        std::string server, code;
        if (gt3r::net::parse_join_secret(client_.take_join().value_or(""), server, code)) {
            gt3r::request_launch_session({gt3r::LaunchSession::Kind::Join, code, server});
            if (top->follows_aspect()) app.pop(); // (the game's title: its menus give way, as the home screen's Online battle)
            app.push(make_online_game_screen(app));
        }
    }
    const double now = double(SDL_GetTicks()) / 1000.0;
    if (now < next_ask_) return;
    next_ask_ = now + kAskEvery;
    PresenceText t;
    if (!app.screen_presence(t)) t = {};
    const gt3r::net::Session& s = gt3r::net::online();
    const bool relayed = s.joined() && !s.session_code().empty();
    if (relayed && show_join_code(app)) net::add_join_code(t, s.session_code());
    // The clock is the session's; it starts again only with another disc, the nearest thing to starting another game.
    const std::string disc = app.disc() ? app.disc()->info().key : "";
    if (disc != disc_) disc_ = disc, since_ = (long long)std::time(nullptr);
    gt3r::platform::DiscordActivity a = activity(t, since_);
    if (relayed) { // the session as a party friends can join from Discord
        if (a.party_max <= 0) a.party_size = int(s.players().size()), a.party_max = net::kMaxLobbyPlayers;
        a.party_id = "gt4r-" + s.session_code();
        a.join_secret = gt3r::net::join_secret(s.server_text(), s.session_code());
        a.public_party = true; // (the code lets anyone in: no asking)
    }
    client_.set(a);
}

std::string Presence::status_text(App& app) const {
    if (!supported()) return "not on this computer";
    if (app_id(app).empty()) return "not available in this version";
    if (!client_.running()) return "off";
    return client_.status();
}

std::string course_title(App& app, const std::string& label) {
    static std::string disc;
    static std::map<std::string, std::string> names;
    const std::string key = app.disc() ? app.disc()->info().key : "";
    if (key != disc) {
        disc = key, names.clear();
        if (db::SpecDb* sdb = app.db()) try {
                for (const db::CourseEntry& c : sdb->courses())
                    if (!c.name.empty()) names[c.label] = c.name;
            } catch (const std::exception&) {
                // (the labels then)
            }
    }
    const auto it = names.find(label);
    return it == names.end() ? label : it->second;
}

} // namespace gt4r
