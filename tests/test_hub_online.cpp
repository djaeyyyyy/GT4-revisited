// The home screen's Online battle and Arcade's Multi-LAN Race: both ask for the `network` project (menu::ask_for_lan_battle
// for the shortcut), which the app's online lobby answers; back from it the menus open Arcade's own pages, never the LAN
// Battle's (the network's natives answer as a console whose session library is not started).

#include "menu_run_flow.h"

#include "gt4r/menu/game.h"
#include "gt4r/menu/game_network.h"
#include "gt4r/menu/no_card.h"

#include <filesystem>
#include <random>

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
        CHECK(a.next_menu_arg == b.next_menu_arg && a.favorite_cars == b.favorite_cars);
        // (the online public test made its game on the way to the title, which opens every car it gives)
        CHECK(a.available_cars == b.available_cars || (test::online_test(*disc) && a.available_cars.size() > b.available_cars.size()));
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

// Online Battle goes straight to the lobby, past the pages that apply Spec II's saved settings.
TEST(hub_online_spec_ii_assists) {
    using A = net::Assist;
    menu::GameState g;
    CHECK(menu::spec_ii_assists(g) == net::SpecIIAssists{});
    g.options["entrance_addr"] = std::string("as=1;o=11;u=-1;t=0x;so=0");
    CHECK(menu::spec_ii_assists(g) == net::SpecIIAssists{});
    g.options["entrance_addr"] = std::string("t=1;u=0;o=-1;as=0");
    const net::SpecIIAssists expected{A::Car, A::Off, A::On};
    CHECK(menu::spec_ii_assists(g) == expected);
}

TEST(disc_hub_online_spec_ii_settings) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("gt4r-hub-spec-ii-" + std::to_string(std::random_device{}()));
    fs::create_directories(dir);
    // c=6 enables Loose Chase and the interior view, leaving the bonnet and roof views off.
    const std::string settings = "r=0;o=0;u=1;t=0;as=-1;so=0;vm=-1;c=6;g=0;tm=0";
    {
        Flow f(*disc, "US", dir.string(), false);
        f.rt->boot();
        f.rt->start_project(f.rt->first_project());
        f.rt->game().valid_game_data = true;
        f.rt->game().options["entrance_addr"] = settings;
        CHECK(menu::save_game_now(*f.rt).empty());
    }
    {
        Flow f(*disc, "US", dir.string(), false);
        CHECK(ask(f) && f.clean());
        CHECK(f.rt->game().option_text("entrance_addr") == settings);
        const net::SpecIIAssists expected{net::Assist::Off, net::Assist::On, net::Assist::Off};
        CHECK(menu::spec_ii_assists(f.rt->game()) == expected);
        const menu::SpecIISwitches& s = f.rt->game().spec_ii;
        CHECK(s.loose_chase && s.views() == std::vector<int>({0, 1, 18}));
        CHECK(s.gauges == menu::SpecIISwitches::Gauges::Analog && s.transmission_volume == 0);
    }
    fs::remove_all(dir);
}
