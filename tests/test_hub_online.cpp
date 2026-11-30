// The home screen's Online battle and Arcade's Multi-LAN Race: both ask for the `network` project (menu::ask_for_lan_battle
// for the shortcut), which the app's online lobby answers; back from it the menus open Arcade's own pages, never the LAN
// Battle's (the network's natives answer as a console whose session library is not started).

#include "menu_run_flow.h"

#include "gt4r/menu/game.h"
#include "gt4r/menu/game_network.h"

namespace {

// The menus as the shortcut starts them: booted, no project, the Multi-LAN Race asked for.
bool ask(Flow& f) {
    f.rt->boot();
    menu::ask_for_lan_battle(*f.rt);
    // (a new game's open cars, as at power on: the boot project's)
    return !f.rt->game().available_cars.empty() && f.rt->finished() && f.rt->wanted_project() == "network" && !f.rt->race_request();
}

// What the app does when its lobby closes (app/screen_online.cpp OnlineMenus::finished): Arcade's pages.
bool back_from_lobby(Flow& f) {
    menu::GameState& g = f.rt->game();
    g.next_menu_project = "arcade", g.next_menu_arg.clear();
    g.major_menu_project = "arcade", g.major_menu_page.clear(), g.major_menu_widget.clear();
    return f.rt->advance();
}

} // namespace

TEST(disc_hub_online_battle) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    if (disc->info().game != Game::GT4) SKIP("Prologue has no Multi-LAN Race");
    // The shortcut asks as the arcade's own icon does, with the same saved game's cars (where the helper reaches the title
    // from power on: the European disc's boot asks for the language first).
    Flow icon(*disc), shortcut(*disc);
    icon.rt->network_adaptor = shortcut.rt->network_adaptor = true; // (the app's, for a disc with online races)
    if (icon.boot_to_title()) {
        icon.press({menu::Key::Accept});
        CHECK(icon.page() == "GameRoot" && icon.focus_on("LANBattle"));
        icon.press({menu::Key::Accept});
        CHECK(icon.rt->finished() && icon.rt->wanted_project() == "network");
        CHECK(ask(shortcut));
        const menu::GameState &a = icon.rt->game(), &b = shortcut.rt->game();
        CHECK(a.next_menu_arg == b.next_menu_arg && a.available_cars == b.available_cars && a.favorite_cars == b.favorite_cars);
        // Back from the lobby: Arcade's pages, not the LAN Battle's matching page.
        CHECK(back_from_lobby(icon));
        for (int i = 0; i < 600 && icon.page() != "GameRoot" && icon.page() != "TopRoot"; ++i) icon.rt->update();
        CHECK(icon.page() == "GameRoot" || icon.page() == "TopRoot");
        CHECK(icon.page() != "MatchingRoot");
    } else {
        std::printf("  (the icon's path not run: this disc's power on is not the helper's)\n");
        CHECK(ask(shortcut));
    }
    CHECK(icon.clean() && shortcut.clean());
}
