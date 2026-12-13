#pragma once

// Discord status: "Playing GT4 Revisited" on the player's Discord profile with what they are doing ("Arcade race · Tsukuba
// Circuit", "Honda Civic Type R · Lap 2/3 · 1st of 6").
//
// Off unless the player turns it on (Settings > Disc & saves > Show what you're playing: config.ini [discord] status = on). The
// text comes from the top screen (Screen::presence; the screens below answer when it does not), asked about once a second.
// The elapsed time is the session's: from when the status starts (the launch, or turning it on) until another disc is opened.
// The engine's own client (platform/discord_presence.h) talks only to the Discord app on the same computer; scripted runs leave
// Discord alone unless GT4R_DISCORD=1.
//
// [discord] app_id: the Discord application to show as (the default is kDiscordAppId).
// Joining from Discord: in an online battle through a relay server, the status carries the session as a public party with a
// join secret (the engine's net::join_secret: the code and the relay server), so the profile has a Join button and friends
// can be invited from a chat (anyone with the code can join anyway: there is nothing to ask). Discord starts the game for a
// Join when it is not running (the launch registered when the status starts; macOS: the bundle's Info.plist). A Join clicked on this computer opens the home screen's Online battle from the home
// screen or the game's title (the game's title closed first) and joins through the friend's relay server; in an open lobby
// the lobby (gt3r::OnlineLobby) takes it, asking first when it is in another session.
//
// [discord] join_code = on (Show the join code): in an online battle through a relay server, the second line also shows the
// session code ("Hosting · Code ABCD-2345"), so friends can join with it. Off by default.

#include "gt4r/net/presence_text.h"
#include "platform/discord_presence.h"

#include <optional>
#include <string>

namespace gt4r {

class App;
class Screen;

// GT4 Revisited's Discord application: its name is the "Playing ..." line, and its "logo" art asset the picture.
inline constexpr const char* kDiscordAppId = "1577735861234049085";

using net::PresenceText;

class Presence {
public:
    void startup(App& app, bool allowed); // `allowed` false: never connects (scripted runs)
    // Every frame: asks the screens about once a second. `top`: the top screen; on the home screen or the game's title
    // (Screen::update_prompts) a Join from Discord opens the home screen's Online battle.
    void frame(App& app, const Screen* top);
    void shutdown();                      // clears the status and disconnects

    static bool supported() { return gt3r::platform::DiscordPresence::supported(); }
    static bool enabled(App& app); // [discord] status (default off)
    void set_enabled(App& app, bool on);
    static bool show_join_code(App& app); // [discord] join_code (default off)
    void set_show_join_code(App& app, bool on);
    static std::string app_id(App& app); // [discord] app_id, else kDiscordAppId ("" none)
    std::string status_text(App& app) const; // one line for Settings

    // Joining from Discord, for the online lobby (the engine's client's secret), or a join link opened while the game runs
    // (the engine's net/join_link.h).
    std::optional<std::string> take_join();

    // The activity a text makes (tests).
    static gt3r::platform::DiscordActivity activity(const PresenceText& t, long long since);

private:
    void apply(App& app);

    gt3r::platform::DiscordPresence client_;
    bool allowed_ = false;
    double next_ask_ = 0; // seconds (SDL ticks)
    std::string disc_;    // the disc the clock started for ("" none)
    long long since_ = 0; // Unix seconds: the session's start
    unsigned android_link_frames_ = 0; // Android: frames since the activity was last asked for a link
};

Presence& discord_status(); // the process-wide one

// A course's name as the disc's database gives it ("Tsukuba Circuit"; the label when it has none). `app`'s open disc.
std::string course_title(App& app, const std::string& label);

} // namespace gt4r
