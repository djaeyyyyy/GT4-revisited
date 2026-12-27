#pragma once

// Online races in the app: the lobby (in place of the disc's `network` project and the LAN Battle's pages) and the way to
// the race and back (docs/specs/net.md "The app's lobby"); the race is netcore's (net/net_race.h).

#include "game/course_package.h"
#include "gt4r/app/app.h"
#include "gt4r/net/lobby.h"

#include <memory>
#include <string>

namespace gt3r {
class IniDocument;
}

namespace gt4r {

namespace menu {
class Runtime;
struct GameState;
}

// The relay server used until the player chooses another (or none) in Settings or on the lobby's first page.
inline constexpr const char* kOfferedServer = "gt3r.gameversions.com";
// The relay server of `config.ini` [online] `server`: kOfferedServer while the key is absent, "" when the player chose none.
std::string online_server(const gt3r::IniDocument& cfg);

// The disc's side of the lobby (cars built, digests made): set up for the open disc; the lobby's session named for it.
// False when this disc has no online races (Prologue, a program whose tables are not mapped).
bool online_setup(App& app);
// The selected course is required in both the lobby and scripted races.
gt3r::game::CourseLibrary online_courses(App& app);
// The builder of the cars of the open disc (after online_setup; another one once a mod is installed).
net::CarBuilder* online_builder();
// The lobby's part for mod cars (online_mod_cars.cpp): ours described with their packages and offered, another player's that
// this disc lacks fetched, checked and installed as a mod.
void online_mod_cars(App& app, net::Lobby& lobby);
// Why a mod car of ours cannot be shared ("" : it can, or was not asked yet): the others race against a stand-in.
std::string online_unshared(const std::string& label);
// The lobby's part for liveries (online_liveries.cpp): another player's livery this machine lacks fetched as the setting says,
// checked and installed with the mods' liveries; a car's paint here the livery's when it is installed.
void online_liveries(App& app, net::Lobby& lobby);
// Settings' "Other players' liveries" ([online] liveries): "show" (fetched at once), "ask" (each asked about first) or "off".
std::string online_livery_setting(const gt3r::IniDocument& cfg);
// Our car's livery, when its paint choice is one: the choice's paint made the livery's own and the livery's package (built
// once) named in the choice. "", or why the livery cannot be shared (the others see its paint).
std::string online_livery(App& app, net::CarChoice& c);
// The package of the livery a choice of ours names, offered to the lobby's session.
void online_offer_livery(net::Lobby& lobby, const net::CarChoice& c);

// The menus' way to the lobby: Arcade's Multi-LAN Race (and the home screen's Online battle, menu::ask_for_lan_battle) asks
// for the `network` project; the lobby's screen answers it, and Arcade's pages follow when it closes.
class OnlineMenus {
public:
    OnlineMenus(App& app, menu::Runtime& rt);
    // This disc has online races (online_setup).
    bool available() const { return available_; }
    // The menus ended asking for the network: the lobby opened (true), or, back from it, Arcade's pages asked for (false).
    bool finished(App& app);

private:
    menu::Runtime& rt_;
    bool available_ = false, lobby_open_ = false;
};

// The online lobby (screen_online_lobby.cpp): the shared engine's (app/online_lobby.h) with this game's side.
std::unique_ptr<Screen> make_online_lobby_screen(App& app, menu::Runtime& rt);
// The player's unit of power (the game's option) for what the lobby says of the cars' power.
void online_power_unit(const menu::GameState& g);

// A scripted online race (GT4R_ONLINE, the top of screen_online.cpp) without the menus, for tests and pictures.
std::unique_ptr<Screen> make_online_script_screen(App& app);

} // namespace gt4r
