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

namespace {

menu::RuntimeConfig sheet_config(Disc& d) {
    menu::RuntimeConfig c;
    c.list = [&d](const std::string& folder) {
        std::vector<std::string> out;
        const std::string f = !folder.empty() && folder.back() == '/' ? folder : folder + "/";
        for (const gt3r::Volume::Entry& e : d.volume().entries()) {
            if (e.path.compare(0, f.size(), f) != 0) continue;
            const size_t slash = e.path.find('/', f.size());
            std::string name = e.path.substr(f.size(), slash == std::string::npos ? slash : slash + 1 - f.size());
            if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(std::move(name));
        }
        return out;
    };
    c.program = [&d] { return d.read_program(); };
    c.region = d.info().region, c.product = d.info().product;
    if (const std::vector<std::string> languages = menu::project_languages(c.list, "boot"); !languages.empty()) {
        c.language = languages[0];
        if (std::find(languages.begin(), languages.end(), d.info().language) != languages.end()) c.language = d.info().language;
    }
    return c;
}

} // namespace

TEST(disc_net_online_lobby_settings) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    if (disc->info().game != Game::GT4) SKIP("Prologue has no online races");
    const menu::FileReader read = [disc](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = disc->volume().find(path);
        return e ? std::optional<Bytes>(disc->volume().read(*e)) : std::nullopt;
    };
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const sim::Program program = sim::Program::load(*disc);
    if (!program.known()) SKIP("the disc's program is not known");
    const net::CarBuilder cars(db, program, read);
    menu::SaveEditor editor(read, sheet_config(*disc));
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
