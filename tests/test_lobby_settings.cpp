// The lobby's settings page (app/lobby_cars.h LobbyTuning): what the game's own settings sheet gives for a car as sold is taken by
// net::CarBuilder::put_on_settings, every setting at both its ends, and the car then builds.

#include "menu_run_flow.h"

#include "gt4r/menu/game.h"
#include "gt4r/menu/save_editor.h"
#include "gt4r/net/car_choice.h"
#include "gt4r/net/lobby.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/program.h"

#include <algorithm>
#include <cstdio>

TEST(disc_net_online_lobby_settings) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const menu::FileReader read = test::reader(*disc);
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const sim::Program program = sim::Program::load(*disc);
    if (!program.known()) SKIP("the disc's program is not known");
    const net::CarBuilder cars(db, program, read);
    menu::SaveEditor editor(read, editor_config(*disc));
    editor.start(menu::GameState{});
    int tried = 0, settings = 0, refused = 0, kept = 0;
    size_t n = 0;
    for (const db::CarEntry& entry : db.cars()) {
        if (n++ % 23) continue;
        net::CarChoice c;
        c.label = entry.label;
        const std::optional<sim::Equipment> eq = cars.raced(c, 0);
        if (!eq) continue;
        const int slot = editor.add_car(c.label, 0);
        if (slot < 0) continue;
        ++tried;
        editor.set_sheet_bytes(slot, eq->bytes);
        const std::vector<u8> back = editor.sheet_bytes(slot);
        kept += back.size() == eq->bytes.size() && std::equal(back.begin(), back.end(), eq->bytes.begin());
        for (size_t k = 0; k < editor.settings(slot).size(); ++k)
            for (const bool high : {false, true}) {
                editor.set_sheet_bytes(slot, eq->bytes);
                const menu::SaveEditor::Setting s = editor.settings(slot)[k];
                editor.set_setting(slot, s, high ? s.hi : s.lo);
                const std::vector<u8> sheet = editor.sheet_bytes(slot);
                sim::Equipment changed;
                CHECK(sheet.size() == changed.bytes.size());
                std::copy_n(sheet.begin(), std::min(sheet.size(), changed.bytes.size()), changed.bytes.begin());
                net::CarChoice d = c;
                ++settings;
                if (!cars.put_on_settings(d, net::settings_text(changed))) {
                    if (++refused <= 12) std::printf("  %s: %s %d at %d refused\n", c.label.c_str(), s.setter.c_str(), s.index, high ? s.hi : s.lo);
                    continue;
                }
                d.digest = cars.digest(d);
                CHECK(d.digest != 0 && cars.problem(d).empty() && net::settings_text(d.equipment) == net::settings_text(changed));
            }
        editor.remove_car(slot);
    }
    std::printf("  %d cars (%d sheets kept whole), %d settings at their ends, %d refused\n", tried, kept, settings, refused);
    CHECK(tried > 20 && settings > 100 && refused == 0 && kept == tried);
}
