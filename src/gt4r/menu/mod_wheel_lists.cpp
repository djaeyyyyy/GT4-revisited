// The mods' wheels (formats/db/mod_wheels.h) at Gran Turismo mode's wheel shop, as GT3 Revisited's shop has them: a wheel is
// sold by its brand, one of the shop's makers or a maker of its own.
//
// The shop (GTmodeProject's WheelShopRoot) lists the labels of the script module WheelData: `<maker>_carlist` (and
// `<maker>_carnum`, how many) for each maker of its makers' page, WheelMakerRoot, whose Pane holds a 178 x 58 button per maker
// named by its key (bridgestone, bbs, dunlop / enkei, falken, oz / rays, speedline, yokohama, three to a row 66 apart), the
// key the shop opens with (WheelShopRoot::current_wheel_maker = the button's name), its logo
// image/gtmode/gtauto/logo/<key>.png, and under them the bar `used` (car makers' wheels, `used<NN>_carlist`). A wheel joins
// the end of its brand's list (the brand's key, gt3r::wheel_brand_key, or its first word's: "OZ Racing" is oz). Any other
// brand is a maker of its own: its list, and a button after the disc's (the mod's [brand] logo, else its name in the menu
// font), the `used` bar after them; the Pane is made a scroll window (ScrollWindow > clip > space, as the pages' own) that
// follows the focus, so any number of makers fit. The shop names a maker's wheel by the text "WheelName" of its label: a car's
// stock wheels (game/data/wheel_export.h: "<rim>_stock", the rim the car model's own) by the car's name, else the label in
// capitals.

#include "gt4r/formats/db/mod_wheels.h"
#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/runtime.h"

#include "vfs/mod_wheels.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace gt4r::menu {

using script::Kind;
using script::Module;
using script::Value;

namespace {

constexpr float kButtonW = 178, kButtonH = 58, kColumn = 191, kRow = 66;

void add_label(const std::shared_ptr<Module>& lists, const std::string& list, const std::string& label) {
    const std::shared_ptr<script::Variable> v = lists->find(list + "_carlist");
    std::vector<Value>* items = v ? v->value.items() : nullptr;
    if (!items) return;
    if (std::any_of(items->begin(), items->end(), [&](const Value& x) { return x.kind == Kind::String && x.as_string() == label; })) return;
    items->push_back(Value::string(label));
    if (const std::shared_ptr<script::Variable> count = lists->find(list + "_carnum"); count && count->value.kind == Kind::Int)
        count->value = Value::integer(s32(items->size()));
}

struct NewMaker {
    std::string key, name;
    bool logo = false;
};

// The makers' page with a button for each new maker, its Pane a scroll window (once).
void add_makers_to_page(Runtime& rt, const std::vector<NewMaker>& makers) {
    const std::shared_ptr<LiveWidget> page = rt.vm().lookup("GTmodeProject::WheelMakerRoot").as<LiveWidget>();
    const std::shared_ptr<LiveWidget> pane = page ? page->child("Pane") : nullptr;
    if (!pane || !pane->is("Composite")) return; // (made a scroll window already, or not the disc's page)
    const std::shared_ptr<LiveWidget> model = pane->child("yokohama"), used = pane->child("used");
    if (!model || !used) return;
    int at = 0;
    for (const auto& c : pane->children)
        if (c->is_composite() && c != used) ++at;
    for (const NewMaker& m : makers) {
        if (pane->child(m.key)) continue;
        std::shared_ptr<LiveWidget> b = model->copy();
        b->rename(m.key);
        b->set_property("x", Value::number(float(at % 3) * kColumn)), b->set_property("y", Value::number(float(at / 3) * kRow));
        b->set_property("w", Value::number(kButtonW)), b->set_property("h", Value::number(kButtonH));
        if (const std::shared_ptr<LiveWidget> bg = b->child("bg")) {
            bg->set_property("image_path", Value::string("image/gtmode/gtauto/logo/" + m.key + ".png"));
            if (!m.logo) bg->set_property("visible", Value::integer(0));
        }
        if (!m.logo)
            if (const std::shared_ptr<LiveWidget> label = used->child("label")) { // the name in the menu font
                std::shared_ptr<LiveWidget> name = label->copy();
                name->data.properties.erase(std::remove_if(name->data.properties.begin(), name->data.properties.end(),
                                                           [](const Property& p) { return p.name == "key"; }),
                                            name->data.properties.end());
                name->set_property("text", Value::string(m.name));
                name->set_property("x", Value::number(12)), name->set_property("y", Value::number(17));
                name->set_property("w", Value::number(kButtonW - 24)), name->set_property("h", Value::number(24));
                b->append(name);
            }
        pane->append(b, used.get());
        ++at;
    }
    const float rows = float((at + 2) / 3);
    used->set_property("y", Value::number(rows * kRow));
    const std::optional<Rect> view = pane->data.rect("geometry");
    const std::optional<Rect> bar = used->data.rect("geometry");
    if (!view || !bar) return;
    // The scroll window in the Pane's place: its clip the Pane's size, the buttons in its space.
    std::shared_ptr<LiveWidget> window = pane->copy();
    window->remove_children();
    window->data.type = "ScrollWindow";
    std::shared_ptr<LiveWidget> clip = window->copy();
    clip->data.type = "Composite";
    clip->rename("clip");
    clip->set_property("x", Value::number(0)), clip->set_property("y", Value::number(0));
    clip->set_property("clip", Value::integer(1));
    const LiveWidget* after = nullptr;
    for (size_t i = 0; i + 1 < page->children.size(); ++i)
        if (page->children[i] == pane) after = page->children[i + 1].get();
    page->remove(pane);
    pane->rename("space");
    pane->set_property("x", Value::number(0)), pane->set_property("y", Value::number(0));
    pane->set_property("h", Value::number(std::max(view->h, bar->y + bar->h + 2)));
    clip->append(pane);
    window->append(clip);
    page->append(window, after);
}

} // namespace

void add_mod_wheels_to_lists(GameNatives& n, const std::shared_ptr<Module>& into) {
    Database& d = n.db();
    if (!into || !d.db) return;
    // (GTmodeProject's module, once Gran Turismo mode's script made it)
    const std::shared_ptr<Module> lists = n.rt.vm().lookup("GTmodeProject::WheelData").as<Module>();
    if (!lists) return;
    const db::ModWheels& wheels = d.db->mod_wheels();
    if (wheels.empty()) return;
    std::map<std::string, std::string> car_of_model; // a disc car model's name, by the model (its stock rim's name)
    for (const db::CarEntry& c : d.cars)
        if (!c.model.empty() && !c.name.empty()) car_of_model.emplace(c.model, c.name);
    std::map<std::string, NewMaker> makers; // the new ones, by key
    for (const db::ModWheel& w : wheels.wheels()) {
        if (!w.for_sale) continue;
        std::string name = w.label;
        for (char& c : name) c = char(std::toupper(u8(c)));
        constexpr std::string_view kStock = "_stock";
        if (w.label.size() > kStock.size() && w.label.compare(w.label.size() - kStock.size(), kStock.size(), kStock) == 0 && w.disc_rim + "_stock" == w.label)
            if (const auto car = car_of_model.find(w.disc_rim); car != car_of_model.end()) name = car->second;
        if (d.rt) d.rt->add_text("WheelName", w.label, name);
        std::string maker;
        for (const std::string& key : {gt3r::wheel_brand_key(w.brand), gt3r::wheel_brand_key(w.brand, true)})
            if (maker.empty() && !key.empty() && key != "used" && lists->find(key + "_carlist") && !makers.count(key)) maker = key;
        if (maker.empty()) { // a maker of its own
            maker = gt3r::wheel_brand_key(w.brand);
            if (maker.empty() || maker == "used") continue;
            NewMaker& m = makers[maker];
            if (m.key.empty()) m.key = maker, m.name = w.brand;
            m.logo = m.logo || !w.brand_logo.empty();
            if (!lists->find(maker + "_carlist")) lists->define(maker + "_carlist", Value::array({})), lists->define(maker + "_carnum", Value::integer(0));
        }
        add_label(lists, maker, w.label);
    }
    std::vector<NewMaker> added;
    for (auto& [key, m] : makers) added.push_back(m);
    if (!added.empty()) add_makers_to_page(n.rt, added);
}

} // namespace gt4r::menu
