// gt4tool menu-run: a menu project run without a window. The pages it opens, the focus, the
// sounds and the script errors are printed after each step.
//
//   gt4tool menu-run <disc> <project|boot> [steps...]
//     up down left right accept cancel start select l1 r1 l2 r2 square triangle   a press
//     waitN        N frames                 settle   frames until nothing waits
//     next         the project the scripts asked for (after a project finished)
//     stubs        what the scripts asked of stand-ins so far (the to-do list)
//     tree         the pages shown: widgets, their places and texts
//     focus=NAME   the focus put on the shown page's widget of that name ("a/b": b inside a)
//     state        the game's state: what is available, where the menus go, the race set up
//     option=NAME  an option's value as text (entrance_addr: Spec II's settings)
//     card=none | card=empty | card=saved    the memory card's state (before the project starts)
//     credits=N                              the player's credits (before the project starts)
//     all          every car and course available (before the project starts)
//     arg=NAME     the project's argument, main::game.next_menu_arg (before the project starts)
//     region=CODE  the region whose lists the menus read (us, jp, kr, ...: the disc's own when not given)
//   GT4R_STUBS=fail stops a script at the first stand-in it reaches that is not on the known list (menu/stand_ins.cpp);
//   GT4R_STUBS=false makes stand-ins test false.

#include "gt4r/disc/disc.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/menu/program_tables.h"
#include "gt4r/menu/runtime.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

using namespace gt4r;

namespace gt4tool {

menu::FileReader disc_reader(Disc& disc) {
    return [&disc](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = disc.volume().find(path);
        if (!e) return std::nullopt;
        return disc.volume().read(*e);
    };
}

// A folder's entries from the volume's flat list, in the disc's order, each once (a folder's with its slash).
menu::FolderLister disc_lister(Disc& disc) {
    return [&disc](const std::string& folder) {
        std::vector<std::string> out;
        for (const gt3r::Volume::Entry& e : disc.volume().entries()) {
            if (e.path.compare(0, folder.size(), folder) != 0) continue;
            const size_t slash = e.path.find('/', folder.size());
            std::string name = e.path.substr(folder.size(), slash == std::string::npos ? slash : slash + 1 - folder.size());
            if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(std::move(name));
        }
        return out;
    };
}

namespace {

void print_tree(const menu::LiveWidget& w, int depth) {
    if (!w.visible()) return;
    const menu::Rect r = w.screen_rect();
    std::string line(size_t(depth) * 2, ' ');
    line += w.data.type + " " + w.name;
    char b[96];
    std::snprintf(b, sizeof b, "  [%g %g %g %g]", double(r.x), double(r.y), double(r.w), double(r.h));
    line += b;
    if (w.state) line += " state " + std::to_string(w.state);
    if (w.data.has("opacity") && w.opacity() != 1.0f) {
        std::snprintf(b, sizeof b, " opacity %.2f", double(w.opacity()));
        line += b;
    }
    for (const char* p : {"text", "key", "image_path"})
        if (!w.data.text(p).empty()) line += std::string(" ") + p + "=\"" + w.data.text(p) + "\"";
    std::printf("   %s\n", line.c_str());
    for (const auto& c : w.children) print_tree(*c, depth + 1);
}

} // namespace

int cmd_menu_run(Disc& disc, const std::vector<std::string>& a) {
    menu::Runtime::Config config;
    config.console_card = true; // (the original's card dialogs: card=none, card=empty, card=saved)
    config.list = disc_lister(disc);
    config.program = [&disc] { return disc.read_program(); };
    // The disc's region and product, as the app's menus have them (Prologue keeps the default).
    if (disc.info().game == Game::GT4) config.region = disc.info().region, config.product = disc.info().product;
    // region=<code> before the other steps: another region's lists (a disc read as another region's).
    for (size_t i = 1; i < a.size(); ++i)
        if (a[i].rfind("region=", 0) == 0) config.region = a[i].substr(7);
    const std::vector<std::string> languages = menu::project_languages(config.list, a[0] == "boot" ? "boot" : a[0]);
    if (!languages.empty()) config.language = languages[0];
    if (const char* dir = std::getenv("GT4R_DATA_DIR")) config.data_dir = dir;
    menu::Runtime rt(disc_reader(disc), config);
    rt.console_wide_mode = true; // Inspect the original script layout, including the Screen option.
    rt.trace_calls = std::getenv("GT4R_MENU_TRACE") != nullptr;
    size_t shown = 0;
    auto report = [&](const std::string& after) {
        std::printf("-- %s\n", after.c_str());
        for (; shown < rt.log().size(); ++shown) std::printf("   %s\n", rt.log()[shown].c_str());
        std::string pages;
        for (const auto& p : rt.open_pages()) pages += (pages.empty() ? "" : " > ") + p->name;
        const menu::LiveWidget* focus = rt.focused();
        std::printf("   pages: %s; focus: %s%s\n", pages.empty() ? "(none)" : pages.c_str(), focus ? focus->path().c_str() : "(none)",
                    rt.finished() ? "; finished" : rt.idle() ? "" : "; a script waits");
    };
    // What is set before the project starts.
    size_t first = 1;
    for (; first < a.size(); ++first) {
        const std::string& k = a[first];
        if (k == "card=none") rt.game().card.connected = false;
        else if (k == "card=empty") rt.game().card.connected = true, rt.game().card.has_game_data = false;
        else if (k == "card=saved") rt.game().card.connected = true, rt.game().card.has_game_data = true;
        else if (k == "all") rt.game().all_available = true;
        else if (k.rfind("credits=", 0) == 0) rt.game().money = std::atoll(k.c_str() + 8);
        else if (k.rfind("arg=", 0) == 0) rt.game().next_menu_arg = k.substr(4);
        else if (k.rfind("region=", 0) == 0) continue;
        else break;
    }
    rt.boot();
    rt.start_project(a[0]);
    rt.settle();
    report("start " + a[0]);
    for (size_t i = first; i < a.size(); ++i) {
        const std::string& k = a[i];
        if (k == "stubs") {
            for (const auto& [what, n] : rt.vm().stub_uses) std::printf("   %5u  %s\n", n, what.c_str());
            continue;
        }
        if (k == "state") {
            const menu::GameState& g = rt.game();
            std::printf("   cars available %zu, courses available %zu%s; garage %zu; credits %lld; menu stack %zu\n", g.available_cars.size(),
                        g.available_courses.size(), g.all_available ? " (all)" : "", g.garage.size(), static_cast<long long>(g.money), g.menu_stack.size());
            std::printf("   sequence last \"%s\" next \"%s\"; project last \"%s\" next \"%s\" (%s); major \"%s\" page \"%s\"\n", g.last_sequence.c_str(),
                        g.next_sequence.c_str(), g.last_menu_project.c_str(), g.next_menu_project.c_str(), g.next_menu_arg.c_str(),
                        g.major_menu_project.c_str(), g.major_menu_page.c_str());
            std::printf("   race: course \"%s\" car \"%s\" paint %d laps %d difficulty %s entries %d race \"%s\"\n", g.race.course.c_str(), g.race.car.c_str(),
                        g.race.paint, g.race.laps, g.race.difficulty.c_str(), g.race.max_entry, g.race.race.c_str());
            continue;
        }
        if (k.rfind("option=", 0) == 0) {
            std::printf("   option %s = \"%s\"\n", k.c_str() + 7, rt.game().option_text(k.substr(7)).c_str());
            continue;
        }
        if (k == "tree") {
            for (const auto& p : rt.open_pages()) print_tree(*p, 0);
            continue;
        }
        if (k.rfind("focus=", 0) == 0) {
            // The widget of that name on the page shown (the first found, depth first).
            const std::string name = k.substr(6);
            // "a/b": b inside a.
            if (menu::LiveWidget* page = rt.current_page()) {
                std::shared_ptr<menu::LiveWidget> at = page->self();
                size_t from = 0;
                for (;;) {
                    const size_t slash = name.find('/', from);
                    const std::string part = name.substr(from, slash == std::string::npos ? std::string::npos : slash - from);
                    std::function<std::shared_ptr<menu::LiveWidget>(const std::shared_ptr<menu::LiveWidget>&)> look =
                        [&](const std::shared_ptr<menu::LiveWidget>& w) -> std::shared_ptr<menu::LiveWidget> {
                        if (w != at && w->name == part) return w;
                        for (const auto& c : w->children)
                            if (auto f = look(c)) return f;
                        return nullptr;
                    };
                    at = at ? look(at) : nullptr;
                    if (!at || slash == std::string::npos) break;
                    from = slash + 1;
                }
                if (at) rt.set_focus(*page, at);
            }
            rt.settle();
        } else if (k == "settle") rt.settle();
        else if (k.compare(0, 4, "wait") == 0) {
            for (int n = std::max(std::atoi(k.c_str() + 4), 1); n > 0; --n) rt.update();
        } else if (k == "next") {
            if (const std::optional<menu::RaceRequest> race = rt.race_request()) {
                std::printf("   race asked for: %s  course %s  car %s  paint %d  laps %d  difficulty %s  entries %d  race \"%s\"\n", race->sequence.c_str(),
                            race->course.c_str(), race->car.c_str(), race->paint, race->laps, race->difficulty.c_str(), race->max_entry, race->race.c_str());
                continue;
            }
            if (!rt.advance()) {
                std::printf("   nothing asked for next\n");
                continue;
            }
            rt.settle();
        } else if (const std::optional<menu::Key> key = menu::key_by_name(k)) {
            rt.key(*key);
            rt.settle();
        } else {
            std::fprintf(stderr, "menu-run: no step named %s\n", k.c_str());
            return 2;
        }
        report(k);
    }
    return 0;
}

// gt4tool db-strings <disc> <pool> [index...]: a string pool of the car database ("UnistrDB",
// "american_StrDB"): the strings by index, or the ones asked for.
int cmd_db_strings(Disc& disc, const std::vector<std::string>& a) {
    const menu::FolderLister list = disc_lister(disc);
    db::SpecDb sdb(disc_reader(disc), [list](const std::string& dir) { return list(!dir.empty() && dir.back() == '/' ? dir : dir + "/"); }, "american");
    const db::Strings* pool = sdb.strings(a[0]);
    if (!pool) {
        std::fprintf(stderr, "error: no string pool named %s\n", a[0].c_str());
        return 1;
    }
    if (a.size() > 1) {
        for (size_t i = 1; i < a.size(); ++i) std::printf("%6s  %s\n", a[i].c_str(), pool->at(u32(std::strtoul(a[i].c_str(), nullptr, 0))).c_str());
        return 0;
    }
    for (size_t i = 0; i < pool->strings.size(); ++i) std::printf("%6zu  %s\n", i, pool->strings[i].c_str());
    return 0;
}

// gt4tool menu-names <disc>: the name lists found in the disc's program (makers, tuners,
// countries, car categories by their numbers in the car table).
int cmd_menu_names(Disc& disc, const std::vector<std::string>&) {
    const menu::ProgramTables t = menu::ProgramTables::from_core(disc.read_program());
    const std::pair<const char*, const std::map<int, std::string>*> lists[] = {
        {"makers", &t.makers}, {"tuners", &t.tuners}, {"countries", &t.countries}, {"categories", &t.categories}};
    for (const auto& [name, list] : lists) {
        std::printf("%s (%zu):", name, list->size());
        for (const auto& [number, text] : *list) std::printf(" %d=%s", number, text.c_str());
        std::printf("\n");
    }
    return 0;
}

} // namespace gt4tool
