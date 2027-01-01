#include "gt4r/menu/mod_gtauto.h"

#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/menu/faces_car.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/no_card.h"
#include "gt4r/menu/runtime_internal.h"

#include "base/log.h"
#include "formats/png_reader.h"
#include "gt4r/mods/lua.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include <vector>

namespace gt4r::menu {

using script::Value;

namespace {

// Both careers use their own garage. A championship keeps its entry car between rounds.
gt4r::mods::Host* active_host(Runtime& rt) {
    gt4r::mods::Host* host = rt.config().overlays;
    return host && rt.project_name() == "gtmode" && !rt.game().championship_in_progress() && host->gtauto_active() ? host : nullptr;
}

// The game's own words, in the languages of the European disc; any other language has the English.
struct Words {
    const char *language, *services, *question, *now, *to, *price, *lost;
    const char *no_car, *not_found, *credits, *not_loaded, *not_saved;
};
constexpr Words kWords[] = {
    {"US", "Additional Services", "Permanently replace this car?", "Now: ", "New: ", "Price: ",
     "Parts, settings and mileage are not kept.",
     "No car selected.", "The new car is not installed.", "Not enough credits.",
     "The car could not be loaded. Nothing was charged or changed.", "The game could not be saved. Nothing was charged or changed."},
    {"ES", "Servicios adicionales", "¿Cambiar tu coche para siempre?", "Actual: ", "Nuevo: ", "Precio: ",
     "No se conservan las piezas, los ajustes ni el kilometraje.",
     "No hay ningún coche seleccionado.", "El coche nuevo no está instalado.", "No tienes suficientes créditos.",
     "No se ha podido cargar el coche. No se ha cobrado ni cambiado nada.", "No se ha podido guardar la partida. No se ha cobrado ni cambiado nada."},
    {"FR", "Services supplémentaires", "Remplacer définitivement votre voiture ?", "Actuelle : ", "Nouvelle : ", "Prix : ",
     "Les pièces, les réglages et le kilométrage ne sont pas conservés.",
     "Aucune voiture sélectionnée.", "La nouvelle voiture n'est pas installée.", "Crédits insuffisants.",
     "La voiture n'a pas pu être chargée. Rien n'a été débité ni modifié.", "La partie n'a pas pu être sauvegardée. Rien n'a été débité ni modifié."},
    {"DE", "Weitere Dienste", "Auto dauerhaft ersetzen?", "Bisher: ", "Neu: ", "Preis: ",
     "Teile, Einstellungen und Kilometerstand werden nicht übernommen.",
     "Kein Auto ausgewählt.", "Das neue Auto ist nicht installiert.", "Nicht genug Credits.",
     "Das Auto konnte nicht geladen werden. Es wurde nichts berechnet oder geändert.",
     "Das Spiel konnte nicht gespeichert werden. Es wurde nichts berechnet oder geändert."},
    {"IT", "Altri servizi", "Sostituire definitivamente l'auto?", "Attuale: ", "Nuova: ", "Prezzo: ",
     "Parti, assetti e chilometraggio non vengono mantenuti.",
     "Nessuna auto selezionata.", "La nuova auto non è installata.", "Crediti insufficienti.",
     "Impossibile caricare l'auto. Non è stato addebitato né cambiato nulla.", "Impossibile salvare la partita. Non è stato addebitato né cambiato nulla."},
};
const Words& words(Runtime& rt) {
    for (const Words& w : kWords)
        if (rt.language() == w.language) return w;
    return kWords[0];
}
std::string grouped(s64 n) {
    std::string out = std::to_string(n);
    for (int at = int(out.size()) - 3; at > 0; at -= 3) out.insert(size_t(at), ",");
    return out;
}

// The disc's dialog breaks no lines and cuts what is wider than the screen: broken here at the spaces, a longer word anywhere.
constexpr size_t kLine = 60; // characters
size_t length(std::string_view s) {
    return size_t(std::count_if(s.begin(), s.end(), [](char c) { return (c & 0xC0) != 0x80; }));
}
std::string wrapped(const std::string& text) {
    std::string out, line, word;
    const auto end_word = [&] {
        if (!line.empty() && length(line) + 1 + length(word) > kLine) out += line + "\n", line.clear();
        if (!line.empty() && !word.empty()) line += ' ';
        line += word, word.clear();
    };
    for (const char c : text) {
        if (c == '\n') end_word(), out += line + "\n", line.clear();
        else if (c == ' ') end_word();
        else {
            if ((c & 0xC0) != 0x80 && length(word) == kLine) end_word();
            word += c;
        }
    }
    end_word();
    return out + line;
}

constexpr size_t kNameLine = 110; // (two lines at most)
// A car's line of the dialog, its end cut when it is too long.
std::string car_line(std::string text) {
    if (length(text) <= kNameLine) return text;
    while (length(text) > kNameLine - 3) {
        while ((text.back() & 0xC0) == 0x80) text.pop_back();
        text.pop_back();
    }
    return text + "...";
}

std::vector<gt4r::mods::GtAutoItem> g_services; // in display order, for this visit
std::weak_ptr<LiveWidget> g_asked;             // the page the scripts were asked for

// The workshop scene is the disc's own oil change page (the mechanic slides under the car on the jack), dressed for the mod's
// work. The car is changed while it is up on the jack.
constexpr const char* kRootPage = "GTAutoRoot";
constexpr const char* kScenePage = "OilChangeRoot";
constexpr float kSwapStart = 13.0f; // seconds into the motion: the mechanic is under the car
constexpr int kKeepFrames = 4;      // the picture with the old car kept
constexpr int kDissolveFrames = 90; // and dissolved into the new one
constexpr int kLoadFrames = 600;    // the longest wait for the page and for either car
constexpr int kShowFrames = 120;    // the finished car on its turntable before the notice
constexpr size_t kDirectButtons = 2;
constexpr const char* kServicesPage = "GTAutoServices";

// The sounds of the work, by the motion's time.
struct Cue {
    float at;
    const char* sound;
};
constexpr Cue kCues[] = {{0.0f, "oil_jackup"}, {8.6f, "wheelgun"},  {9.5f, "wheelgun"},  {10.3f, "dropnut"},  {11.0f, "wheelgun"},
                         {12.0f, "dropnut"},   {12.8f, "droptire"}, {23.1f, "oil_jackdown"}};

struct WorkScene {
    // Loading: the new car on the face, nothing charged or changed until the screen has drawn it.
    enum class Phase { Idle, Opening, Working, Keeping, Loading, Dissolving, Showing, Closing };
    Phase phase = Phase::Idle;
    Runtime* runtime = nullptr;
    int frame = 0; // of the phase
    size_t cue = 0;
    bool converted = false, skipped = false;
    std::string mod;
    gt4r::mods::GtAutoRequest request;
    int slot = -1; // the garage's place and the car it was asked for
    std::string old_car;
    // What the page had before it was dressed, put back when it is left.
    struct Saved {
        std::weak_ptr<LiveWidget> widget;
        std::string property;
        Value value;
    };
    std::vector<Saved> saved;
};
WorkScene g_scene;

std::shared_ptr<LiveWidget> find_recursive(LiveWidget& root, const std::string& name) {
    for (const auto& c : root.children) {
        if (c->name == name) return c;
        if (auto found = find_recursive(*c, name)) return found;
    }
    return nullptr;
}

void play_se(Runtime& rt, const char* name) {
    const Value arg = Value::string(name);
    rt.sound("sound", "play", script::Args(&arg, 1));
}

void set_button_visuals(const std::shared_ptr<LiveWidget>& w, const std::string& text, const std::string& icon, bool compact) {
    const auto place = [&w](float x, float y, float width) {
        w->set_property("x", Value::number(x)), w->set_property("y", Value::number(y)), w->set_property("w", Value::number(width));
    };
    if (w->data.type == "TextFace" || w->data.type == "MTextFace") {
        std::erase_if(w->data.properties, [](const Property& p) { return p.name == "key" || p.name == "pack_pw" || p.name == "pack_ph"; });
        w->set_property("text", Value::string(text));
        w->set_property("adjust_scale", Value::integer(1));
        if (compact) place(-12, 74, 116);
        else place(-24, 82, 140); // under the icon
    } else if (w->data.type == "ImageFace" || w->data.type == "MImageFace") {
        if (!icon.empty()) {
            w->set_property("visible", Value::integer(1));
            w->set_property("from_disk", Value::integer(0));
            w->set_property("image_path", Value::string(icon));
            if (compact) place(14, 10, 64);
            else place(4, 0, 84);
            w->set_property("h", Value::number(compact ? 64 : 84));
        } else w->set_property("visible", Value::integer(0));
    }
    for (const auto& c : w->children) set_button_visuals(c, text, icon, compact);
}

// A small red tool case for the menu and services without an icon.
void add_toolbox(Runtime& rt, LiveWidget& button) {
    static const auto icon = parse_layout(std::string_view(R"(Composite {
        name string {"Toolbox"} geometry rectangle {15 13 68 62}
        children [10] {
            ColorFace { geometry rectangle {2 19 66 42} round digit {4} color [1] { RGBA {0 0 0 95} } }
            ColorFace { geometry rectangle {19 6 28 12} round digit {3} color [1] { RGBA {42 39 39 255} } }
            ColorFace { geometry rectangle {23 10 20 4} color [1] { RGBA {154 75 23 255} } }
            ColorFace { geometry rectangle {23 6 20 1} color [1] { RGBA {147 142 132 255} } }
            ColorFace { geometry rectangle {0 14 65 43} round digit {3} color [1] { RGBA {64 22 14 255} } }
            ColorFace { geometry rectangle {1 15 63 14} color [4] { RGBA {255 123 79 255} RGBA {245 74 44 255} RGBA {130 15 12 255} RGBA {207 29 16 255} } }
            ColorFace { geometry rectangle {1 31 63 24} color [4] { RGBA {224 34 20 255} RGBA {178 25 16 255} RGBA {105 10 6 255} RGBA {188 23 14 255} } }
            ColorFace { geometry rectangle {9 25 7 12} color [4] { RGBA {255 255 246 255} RGBA {156 153 145 255} RGBA {74 71 68 255} RGBA {207 208 203 255} } }
            ColorFace { geometry rectangle {49 25 7 12} color [4] { RGBA {255 255 246 255} RGBA {156 153 145 255} RGBA {74 71 68 255} RGBA {207 208 203 255} } }
            ColorFace { geometry rectangle {25 36 15 5} color [1] { RGBA {250 205 88 255} } }
        }
    })"));
    button.append(LiveWidget::build(icon, {}, &rt));
}

void open_services(Runtime& rt, LiveWidget& root) {
    // Use the same scrolling, cursor and pointer handling as the disc's lists.
    static const auto layout = parse_layout(std::string_view(R"(RootWindow {
        name string {"GTAutoServices"} geometry rectangle {0 0 640 480}
        children [10] {
            ColorFace { geometry rectangle {0 0 640 480} color [1] { RGBA {0 0 0 136} } }
            ColorFace { name string {"panel"} geometry rectangle {108 84 424 312} color [1] { RGBA {10 11 14 241} } }
            ColorFace { name string {"rule"} geometry rectangle {108 84 424 3} color [1] { RGBA {255 191 38 255} } }
            TextFace { name string {"title"} align digit {3} geometry rectangle {127 96 315 24} font string {"hm_16"} text_color RGBA {255 212 74 255} }
            TextFace { name string {"count"} align digit {5} geometry rectangle {454 96 58 24} font string {"hn_14"} adjust_scale digit {1} }
            SelectBox { name string {"list"} geometry rectangle {120 128 400 216} direction digit {1} alignment digit {1} clip digit {1} }
            ColorFace { name string {"track"} geometry rectangle {523 128 4 216} color [1] { RGBA {74 71 68 255} } }
            ColorFace { name string {"thumb"} geometry rectangle {523 128 4 36} color [1] { RGBA {255 200 55 255} } }
            ColorFace { name string {"divider"} geometry rectangle {120 350 400 1} color [1] { RGBA {123 112 98 255} } }
            TextFace { name string {"hint"} geometry rectangle {129 361 382 24} font string {"hn_14"} adjust_scale digit {1} }
        }
    })"));
    static const auto row = parse_layout(std::string_view(R"(Composite {
        name string {"item"} geometry rectangle {0 0 400 36}
        children [5] {
            ColorFace { geometry rectangle {0 0 400 35} color [1] { RGBA {50 49 48 238} } }
            ColorFace { geometry rectangle {0 0 400 35} visible_condition digit {2} color [1] { RGBA {133 79 6 255} } }
            ColorFace { geometry rectangle {0 0 4 35} visible_condition digit {2} color [1] { RGBA {255 201 43 255} } }
            TextFace { name string {"label"} align digit {3} geometry rectangle {16 6 222 23} font string {"hm_16"} adjust_scale digit {1} text_color RGBA {255 255 255 255} }
            TextFace { name string {"mod"} align digit {5} geometry rectangle {248 7 140 20} font string {"hn_14"} adjust_scale digit {1} }
        }
    })"));
    auto page = LiveWidget::build(layout, {}, &rt);
    page->set_property("bgm", Value::string(root.data.text("bgm")));
    page->child("title")->set_property("text", Value::string(words(rt).services));
    auto list = page->child("list");
    for (const auto& item : g_services) {
        auto entry = LiveWidget::build(row, {}, &rt);
        entry->child("label")->set_property("text", Value::string(item.label));
        entry->child("mod")->set_property("text", Value::string(item.mod));
        list->append(entry);
    }
    const float height = std::min(216.f, list->item_h * float(g_services.size()));
    const float inset = (216 - height) / 2;
    page->child("panel")->set_property("y", Value::number(84 + inset));
    page->child("panel")->set_property("h", Value::number(96 + height));
    page->child("rule")->set_property("y", Value::number(84 + inset));
    page->child("title")->set_property("y", Value::number(96 + inset));
    page->child("count")->set_property("y", Value::number(96 + inset));
    list->set_property("y", Value::number(128 + inset));
    page->child("divider")->set_property("y", Value::number(350 - inset));
    page->child("hint")->set_property("y", Value::number(361 - inset));
    list->set_property("h", Value::number(height));
    for (const char* name : {"track", "thumb"})
        page->child(name)->set_property("visible", Value::integer(height < list->item_h * float(g_services.size())));
    select_box_layout(*list, true);
    rt.open_page(page, false);
    play_se(rt, "cursor");
}

// `kind`: the dialog's: 0 information, 2 a warning.
void open_notice(Runtime& rt, const std::string& text, int kind = 2) {
    const Value open = rt.vm().attribute(rt.project_value(), "openConfirmDialog");
    if (open.kind == script::Kind::Function) rt.queue_function(open, {rt.context(), Value::integer(kind), Value::string(wrapped(text))}, "gtauto notice");
}

void start_page(Runtime& rt, const char* name) {
    const Value page = rt.vm().lookup(std::string("GTmodeProject::") + name);
    if (page.is_nil()) return;
    const Value start = rt.vm().lookup("GTmodeProject::start_page");
    if (start.kind == script::Kind::Function) return rt.queue_function(start, {rt.context(), page}, "gtauto page");
    const Value own = rt.vm().attribute(rt.context(), "startPage");
    if (own.kind == script::Kind::Function) rt.queue_function(own, {page}, "gtauto page");
}

void call_script(Runtime& rt, const char* name, std::vector<Value> args) {
    const Value fn = rt.vm().lookup(std::string("GTmodeProject::") + name);
    if (fn.kind == script::Kind::Function) rt.queue_function(fn, std::move(args), name);
}

void show_cursor(Runtime& rt, bool on) {
    if (const auto context = rt.context().as<Object>()) context->set("cursor_visible", Value::integer(on));
}

void next_phase(WorkScene::Phase p) { g_scene.phase = p, g_scene.frame = 0; }

void dress(const std::shared_ptr<LiveWidget>& w, const char* property, const Value& v) {
    if (!w) return;
    const auto had = std::find_if(g_scene.saved.begin(), g_scene.saved.end(),
                                  [&](const WorkScene::Saved& s) { return s.widget.lock() == w && s.property == property; });
    if (had == g_scene.saved.end()) g_scene.saved.push_back({w, property, w->get(property)});
    w->set_property(property, v);
}

void end_scene(Runtime& rt) {
    for (const WorkScene::Saved& s : g_scene.saved)
        if (const auto w = s.widget.lock()) w->set_property(s.property, s.value);
    show_cursor(rt, true);
    g_scene = {};
}

std::shared_ptr<LiveWidget> scene_page(Runtime& rt) {
    for (const auto& p : rt.open_pages())
        if (p->name == kScenePage) return p;
    return nullptr;
}

void set_tip(LiveWidget& page, const std::string& text) {
    const auto common = page.child("Common");
    const auto bar = common ? common->child("ToolTip") : nullptr;
    if (const auto tip = bar ? bar->child("tip") : nullptr) tip->set("value", Value::string(text));
}

std::string money_text(Runtime& rt, s64 credits) {
    const Value money = rt.vm().lookup("main::menu::MUtility::GetMoneyString");
    if (money.kind != script::Kind::Function) return grouped(credits);
    const Value cost[] = {Value::integer(s32(credits))};
    return rt.vm().call(money, script::Args(cost, 1)).to_string();
}

// The oil change's page as the workshop: its gauge and buttons away, the work's price and the mod's title in their places.
void dress_page(Runtime& rt, LiveWidget& page) {
    for (const char* name : {"Gauge", "Change", "Exit"}) dress(page.child(name), "visible", Value::integer(0));
    if (const auto title = page.child("Title")) {
        const std::string& image = g_scene.request.title;
        if (!image.empty() && rt.config().overlays->find_image(g_scene.mod, image))
            dress(title->child("bg"), "image_path", Value::string(std::string(kGtAutoImages) + g_scene.mod + "/" + image));
        else dress(title->child("bg"), "visible", Value::integer(0));
    }
    if (const auto price = page.child("Price")) {
        if (g_scene.request.cost <= 0) dress(price, "visible", Value::integer(0));
        if (const auto label = price->child("label")) label->set_property("text", Value::string(money_text(rt, g_scene.request.cost)));
    }
    show_cursor(rt, false);
}

// The new car as it is sold; none when it cannot be made.
std::optional<GarageEntry> new_car(GameNatives& n) {
    const gt4r::mods::GtAutoRequest& r = g_scene.request;
    GarageEntry e;
    CarRecord record;
    if (!set_car(n.db(), record, r.replace_car, r.paint)) return std::nullopt;
    make_used_condition(n.db(), record, 0);
    e.car = r.replace_car, e.day = n.state().today, e.record = record;
    entry_from_record(n.db(), e);
    return e;
}

// The credits taken, the garage's car replaced and the game saved. All of it, or nothing.
bool convert_car(Runtime& rt) {
    const auto n = natives_of(rt);
    if (!n) return false;
    GameState& s = n->state();
    const s64 cost = g_scene.request.cost;
    const int slot = g_scene.slot;
    auto to = new_car(*n);
    if (!to || slot < 0 || size_t(slot) >= s.garage.size()) return false;
    const GarageEntry before = s.garage[size_t(slot)];
    const bool need_save = s.need_save;
    if (!s.exchange_car(slot, g_scene.old_car, std::move(*to), cost)) return false;
    if (!autosave(rt, false)) {
        s.garage[size_t(slot)] = before, s.money += cost, s.need_save = need_save;
        autosave(rt, false); // (what was written of it, taken back if the card can be written again)
        LOG_WARN("GT Auto: '%s' not replaced, the game could not be saved", before.car.c_str());
        return false;
    }
    LOG_INFO("GT Auto: '%s' replaced by '%s' for %lld Cr.", before.car.c_str(), s.garage[size_t(slot)].car.c_str(), static_cast<long long>(cost));
    return true;
}

std::shared_ptr<CarModelObject> car_model(Runtime& rt, const std::shared_ptr<LiveWidget>& face) {
    return face ? rt.vm().attribute(widget_value(face), "car_model").as<CarModelObject>() : nullptr;
}

void face_car(Runtime& rt, const std::shared_ptr<LiveWidget>& face, const Value& car) {
    if (const auto garage = rt.vm().member(widget_value(face), "car_garage"); garage && !car.is_nil()) garage->set(rt.vm(), car);
}
Value car_driven(Runtime& rt) {
    script::Vm& vm = rt.vm();
    return vm.attribute(vm.attribute(vm.lookup("main::game"), "garage"), "riding_car");
}
void whole(CarMotion& m) { m.warp(), m.cur_alpha = m.alpha = 1, m.alpha_speed = m.alpha_step = 0; }

// The motion at its end: the car off the jack, the mechanic gone.
void finish_motion(CarMotion& m) { m.clock.running = false, m.clock.base = u32(std::ceil(m.option_length * 60)) + 1; }

// A notice over the scene ("": none), then GT Auto's own page again.
void close_scene(Runtime& rt, const std::string& text, int kind) {
    next_phase(WorkScene::Phase::Closing);
    const Value open = rt.vm().attribute(rt.project_value(), "openConfirmDialog");
    show_cursor(rt, true);
    if (text.empty() || open.kind != script::Kind::Function) return start_page(rt, kRootPage);
    Runtime* r = &rt;
    const Value runner = script::Vm::native("lua_gtauto_done", [r, open, text, kind](script::Vm& vm, const Value&, script::Args) {
        vm.then_call(open, {r->context(), Value::integer(kind), Value::string(wrapped(text))}, [r](script::Vm&, const Value&) {
            start_page(*r, kRootPage);
            return Value{};
        });
        return Value{};
    });
    rt.queue_function(runner, {}, "gtauto done");
}

// Back to GT Auto with the car as it was.
void give_up(Runtime& rt, const char* why) {
    const auto page = scene_page(rt);
    LOG_WARN("GT Auto: '%s' not replaced by '%s': %s", g_scene.old_car.c_str(), g_scene.request.replace_car.c_str(), why);
    if (!page) {
        end_scene(rt);
        const LiveWidget* now = rt.current_page();
        if (now && now->name == kRootPage) return open_notice(rt, why);
        next_phase(WorkScene::Phase::Closing), g_scene.runtime = &rt; // (the page may still come: the notice, then GT Auto)
        return close_scene(rt, why, 2);
    }
    const auto face = page->child("CarFace");
    if (const auto model = car_model(rt, face)) {
        face_car(rt, face, car_driven(rt));
        whole(model->m);
        model->m.keep_picture = false, model->m.dissolve = model->m.dissolve_step = 0;
    }
    close_scene(rt, why, 2);
}

} // namespace

std::optional<gt3r::Tex1::Image> gtauto_image(const gt4r::mods::Host* host, std::string_view path) {
    if (!host || !path.starts_with(kGtAutoImages)) return std::nullopt;
    path.remove_prefix(kGtAutoImages.size());
    const size_t slash = path.rfind('/');
    if (slash == path.npos) return std::nullopt;
    const auto png = host->find_image(path.substr(0, slash), path.substr(slash + 1));
    if (!png || !png->width || !png->height) return std::nullopt;
    gt3r::Tex1::Image out;
    out.width = png->width, out.height = png->height, out.rgba = png->rgba;
    return out;
}

void gtauto_page(Runtime& rt) {
    LiveWidget* page = rt.current_page();
    if (!page || page->name != kRootPage || g_asked.lock().get() == page) return;
    gt4r::mods::Host* host = active_host(rt);
    const std::shared_ptr<LiveWidget> wing = host ? find_recursive(*page, "Wing") : nullptr;
    LiveWidget* parent = wing ? wing->parent_widget() : nullptr;
    if (!parent) return;
    g_asked = page->self();
    g_services = host->collect_gtauto_items();
    const bool overflow = g_services.size() > kDirectButtons;
    const std::optional<Rect> base = wing->data.rect("geometry");
    for (size_t made = 0; made < (overflow ? 1 : g_services.size()); ++made) {
        const auto& item = g_services[made];
        const std::string label = overflow ? words(rt).services : item.label;
        const std::string name = "lua_gtauto_" + std::to_string(made) + "_"; // (a digit at the end is append's own)
        const std::shared_ptr<LiveWidget> button = wing->copy();
        button->rename(name);
        for (const char* handler : {"onFocusEnter", "onFocusLeave", "onActivate"}) button->members.erase(handler); // (the wing shop's)
        button->set_property("tooltip_key", Value::string({}));
        button->set_property("tooltip_text", Value::string(overflow || item.tooltip.empty() ? label : item.tooltip));
        // The space above Oil Change is shorter than the one above the Wing Shop.
        const bool compact = made != 0 || overflow;
        button->set_property("x", Value::number(compact ? 152.f : (base ? base->x : 380) + 58));
        button->set_property("y", Value::number(compact ? 158.f : (base ? base->y : 310) - 128));
        button->set_property("w", Value::number(96)), button->set_property("h", Value::number(compact ? 98 : 108));
        const bool icon = !overflow && !item.icon.empty() && host->find_image(item.mod, item.icon);
        set_button_visuals(button, label, icon ? std::string(kGtAutoImages) + item.mod + "/" + item.icon : std::string(), compact);
        if (!icon) add_toolbox(rt, *button);
        parent->append(button);
    }
}

void gtauto_tick(Runtime& rt) {
    if (auto* page = rt.current_page(); page && page->name == kServicesPage) {
        const auto list = page->child("list");
        const size_t index = size_t(list->index());
        if (const float total = list->item_h * float(g_services.size()); total > 216) {
            const float height = std::max(8.f, 216.f * 216.f / total);
            const auto thumb = page->child("thumb");
            thumb->set_property("h", Value::number(height));
            thumb->set_property("y", Value::number(128 - list->scroll * (216 - height) / (total - 216)));
        }
        if (index < g_services.size() && page->index() != int(index + 1)) {
            page->set_property("index", Value::integer(int(index + 1)));
            page->child("count")->set_property("text", Value::string(std::to_string(index + 1) + " / " + std::to_string(g_services.size())));
            const auto& item = g_services[index];
            page->child("hint")->set_property("text", Value::string(item.tooltip.empty() ? item.label : item.tooltip));
        }
        return;
    }
    using Phase = WorkScene::Phase;
    if (g_scene.phase == Phase::Idle) return;
    if (g_scene.runtime != &rt || rt.project_name() != "gtmode") {
        g_scene = {}; // (its page went with its project)
        return;
    }
    const Words& w = words(rt);
    ++g_scene.frame;
    const std::shared_ptr<LiveWidget> page = scene_page(rt);
    const std::shared_ptr<LiveWidget> face = page ? page->child("CarFace") : nullptr;
    const std::shared_ptr<CarModelObject> model = car_model(rt, face);
    if (g_scene.phase == Phase::Closing) {
        if (!page && g_scene.frame > 1 && !rt.script_running() && rt.current_page() && rt.current_page()->name == kRootPage) end_scene(rt);
        return;
    }
    if (!model) {
        if (g_scene.phase != Phase::Opening) return end_scene(rt); // (left some other way)
        if (g_scene.frame > kLoadFrames) give_up(rt, w.not_loaded);
        return;
    }
    CarMotion& m = model->m;
    dress_page(rt, *page);
    set_tip(*page, g_scene.phase == Phase::Showing ? std::string() : g_scene.request.working_message);

    const auto work_time = [&] { return m.clock.time(rt.motion_frame(), m.option_length, m.option_loop_start); };
    if (g_scene.phase != Phase::Opening && g_scene.phase != Phase::Showing)
        while (!g_scene.skipped && g_scene.cue < std::size(kCues) && work_time() >= kCues[g_scene.cue].at) play_se(rt, kCues[g_scene.cue++].sound);

    switch (g_scene.phase) {
    case Phase::Opening:
        if (g_scene.frame > kLoadFrames || m.failed_car == g_scene.old_car) return give_up(rt, w.not_loaded);
        // The page in and its car shown whole, as when the player presses the oil change's button.
        if (transition_phase(rt.vm().attribute(rt.context(), "transition")) >= 0 || rt.script_running()) break;
        if (m.drawn_car != g_scene.old_car || m.cur_alpha < 1) break;
        face->set("quality_level", Value::integer(0));
        m.clock.loop = false;
        m.clock.play(rt.motion_frame());
        next_phase(Phase::Working);
        break;
    case Phase::Working: {
        const bool over = !m.has_option_motion || work_time() >= m.option_length;
        if (!g_scene.converted && (over || g_scene.skipped || work_time() >= kSwapStart)) {
            m.keep_picture = true;
            next_phase(Phase::Keeping);
        } else if (g_scene.converted && over) {
            m.motion = 1; // (the turntable, as the oil change ends)
            face->set("quality_level", Value::integer(1));
            play_se(rt, "buy");
            next_phase(Phase::Showing);
        }
        break;
    }
    case Phase::Keeping: {
        if (g_scene.frame <= kKeepFrames) break;
        if (g_scene.skipped) finish_motion(m);
        const auto n = natives_of(rt);
        const auto to = n ? new_car(*n) : std::nullopt;
        if (!to) return give_up(rt, w.not_loaded);
        const auto shown = std::make_shared<CarHandle>();
        shown->state = &n->state(), shown->label = to->car, shown->own = *to->record;
        m.drawn_car.clear();
        face_car(rt, face, make_car_value(*n, shown));
        whole(m);
        m.keep_picture = false, m.dissolve = 1, m.dissolve_step = 0; // (the old picture stays over it)
        next_phase(Phase::Loading);
        break;
    }
    case Phase::Loading:
        if (g_scene.frame > kLoadFrames || m.failed_car == g_scene.request.replace_car) return give_up(rt, w.not_loaded);
        if (m.drawn_car != g_scene.request.replace_car) break;
        if (!convert_car(rt)) return give_up(rt, w.not_saved);
        g_scene.converted = true;
        face_car(rt, face, car_driven(rt));
        whole(m);
        call_script(rt, "refreshRideCar", {widget_value(page), rt.context()});
        call_script(rt, "refreshMoney", {widget_value(page)});
        m.dissolve_step = 1.0f / kDissolveFrames;
        next_phase(Phase::Dissolving);
        break;
    case Phase::Dissolving:
        if (m.dissolve <= 0 || g_scene.frame > kLoadFrames) m.dissolve = m.dissolve_step = 0, next_phase(Phase::Working);
        break;
    case Phase::Showing:
        if (g_scene.frame >= kShowFrames) close_scene(rt, g_scene.request.done_message, 0);
        break;
    case Phase::Closing:
    case Phase::Idle:
        break;
    }
}

bool gtauto_key(Runtime& rt, Key key) {
    if (auto* page = rt.current_page(); key == Key::Cancel && page && page->name == kServicesPage) {
        rt.close_page(page->self());
        play_se(rt, "cancel");
        return true;
    }
    using Phase = WorkScene::Phase;
    if (g_scene.phase == Phase::Idle || g_scene.runtime != &rt) return false;
    const LiveWidget* top = rt.current_page();
    if (g_scene.phase == Phase::Closing && top && top->name != kScenePage) return false; // (the notice's)
    // Accept, cancel or start during the work: straight to the finished car. Every other key does nothing.
    if (g_scene.phase == Phase::Working && g_scene.frame > 30 && (key == Key::Accept || key == Key::Cancel || key == Key::Start)) {
        g_scene.skipped = true;
        if (g_scene.converted)
            if (const auto page = scene_page(rt))
                if (const auto model = car_model(rt, page->child("CarFace"))) finish_motion(model->m);
    }
    return true;
}

std::string gtauto_question(Runtime& rt, const gt4r::mods::GtAutoRequest& request) {
    const auto n = natives_of(rt);
    if (!n) return {};
    const Words& w = words(rt);
    GameState& s = n->state();
    const auto name = [&](const std::string& label) {
        const db::CarEntry* c = n->db().car(label);
        return c && !c->name.empty() ? c->name : label;
    };
    return wrapped(std::string(w.question) + "\n" + car_line(w.now + name(s.garage[size_t(s.riding_car)].car)) + "\n" +
                   car_line(w.to + name(request.replace_car)) + "\n" + w.price + money_text(rt, request.cost) + " Cr.\n" + w.lost);
}

bool gtauto_activate(Runtime& rt, LiveWidget& page, LiveWidget& focus) {
    size_t index = 0;
    if (page.name == kServicesPage) {
        index = size_t(page.child("list")->index());
        rt.close_page(page.self());
    } else {
        if (page.name != kRootPage || g_asked.lock().get() != &page) return false;
        if (focus.name == "lua_gtauto_1_") index = 1;
        else if (focus.name != "lua_gtauto_0_") return false;
        if (g_services.size() > kDirectButtons) {
            open_services(rt, page);
            return true;
        }
    }
    if (index >= g_services.size()) return true;
    const auto& item = g_services[index];
    gt4r::mods::Host* host = active_host(rt);
    const auto n = natives_of(rt);
    if (!host || !n || g_scene.phase != WorkScene::Phase::Idle) return true;
    const Words& w = words(rt);
    const auto refuse = [&rt](const std::string& why) {
        play_se(rt, "disable");
        open_notice(rt, why);
        return true;
    };
    GameState& s = n->state();
    if (s.riding_car < 0 || size_t(s.riding_car) >= s.garage.size() || !s.garage[size_t(s.riding_car)].used) return refuse(w.no_car);
    const std::string car = s.garage[size_t(s.riding_car)].car;
    const db::CarEntry* entry = n->db().car(car);
    const auto has_car = [n](std::string_view label) { return n->db().car(std::string(label)) != nullptr; };
    const std::string mod = item.mod;
    gt4r::mods::GtAutoRequest request = host->select_gtauto_item(mod, item.id, car, entry ? entry->name : car, s.money, has_car);
    if (request.replace_car.empty()) {
        if (!request.message.empty()) open_notice(rt, request.message, 0);
        return true;
    }
    if (!has_car(request.replace_car)) return refuse(w.not_found);
    if (s.money < request.cost) return refuse(w.credits);
    if (size_t(request.paint) >= n->db().spec(request.replace_car).paints.size()) request.paint = 0;
    const Value open = rt.vm().attribute(rt.project_value(), "openConfirmDialog");
    if (open.kind != script::Kind::Function) return true;
    Runtime* r = &rt;
    const std::string question = gtauto_question(rt, request);
    const int slot = s.riding_car;
    const Value runner = script::Vm::native("lua_gtauto_confirm", [r, open, question, mod, request, car, slot](script::Vm& vm, const Value&, script::Args) {
        vm.then_call(open, {r->context(), Value::integer(1), Value::string(question)}, [r, mod, request, car, slot](script::Vm&, const Value& answer) {
            if (!answer.truthy()) return Value{};
            g_scene = {};
            g_scene.phase = WorkScene::Phase::Opening;
            g_scene.runtime = r, g_scene.mod = mod, g_scene.request = request, g_scene.old_car = car, g_scene.slot = slot;
            start_page(*r, kScenePage);
            return Value{};
        });
        return Value{};
    });
    rt.queue_function(runner, {}, "gtauto confirm");
    return true;
}

} // namespace gt4r::menu
