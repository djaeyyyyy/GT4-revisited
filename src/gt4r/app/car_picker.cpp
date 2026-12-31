// The app's car picker (car_picker.h).

#include "gt4r/app/car_picker.h"
#include "gt4r/app/app.h"
#include "gt4r/app/catalog_picker.h"
#include "gt4r/app/lobby_side.h"

#include "app/ui_font.h"
#include "base/config.h"
#include "base/log.h"
#include "gt4r/race/car_liveries.h"
#include "gt4r/menu/project.h"
#include "gt4r/menu/save_editor.h"
#include "gt4r/menu/car_database.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace gt4r {

bool can_show(std::string_view s) { return gt3r::ui_font::can_draw(s); }

struct CarCatalog::Impl {
    std::unique_ptr<menu::SaveEditor> editor; // (a new game's: its natives name the makers and the colors)
    std::map<std::string, int> paint_count;    // full factory count, before the menu hides a paint
};

CarCatalog::~CarCatalog() = default;

menu::RuntimeConfig menus_config(App& app, const std::string& project) {
    menu::RuntimeConfig config;
    gt3r::Vfs* vfs = app.vfs();
    config.list = [vfs](const std::string& folder) { return vfs->list_dir(folder); };
    if (Disc* disc = app.disc()) {
        config.program_image = [disc] { return disc->program_image(); };
        config.region = disc->info().region, config.product = disc->info().product;
    }
    if (const std::vector<std::string> languages = menu::project_languages(config.list, project); !languages.empty()) {
        config.language = languages[0];
        if (Disc* disc = app.disc(); disc && std::find(languages.begin(), languages.end(), disc->info().language) != languages.end())
            config.language = disc->info().language;
    }
    return config;
}

std::shared_ptr<CarCatalog> CarCatalog::of(App& app) {
    static const Disc* disc = nullptr;
    static u32 mods = 0; // (App::mods_generation: a mod installed or switched since, its cars in or out)
    static std::shared_ptr<CarCatalog> kept;
    if (kept && disc == app.disc() && mods == app.mods_generation()) return kept;
    kept.reset(), disc = app.disc(), mods = app.mods_generation();
    db::SpecDb* sdb = app.db();
    if (!sdb || !app.vfs()) throw FormatError("This disc's cars are not read yet.");
    std::shared_ptr<CarCatalog> c(new CarCatalog);
    c->impl_ = std::make_unique<Impl>();
    if (!sdb->prologue()) {
        gt3r::Vfs* vfs = app.vfs();
        c->impl_->editor = std::make_unique<menu::SaveEditor>([vfs](const std::string& path) { return vfs->read(path); }, menus_config(app, "boot"));
        c->impl_->editor->start(menu::GameState{});
        // (the database's American names where the menus' cannot be shown)
        std::map<std::string, std::string> american;
        for (const db::CarEntry& e : sdb->cars()) american[e.label] = e.name, c->impl_->paint_count[e.label] = int(e.paints);
        for (const menu::SaveEditor::CarKind& k : c->impl_->editor->cars()) {
            Car car{k.label, k.name, k.maker, k.maker_key, k.year, k.price};
            if (!can_show(car.name)) {
                car.name = american[k.label].empty() ? k.label : american[k.label];
                for (char& ch : car.name)
                    if (ch == '`') ch = '\'';
            }
            if (!can_show(car.maker)) {
                car.maker = k.maker_key;
                if (!car.maker.empty()) car.maker[0] = char(std::toupper(static_cast<unsigned char>(car.maker[0])));
            }
            c->cars_.push_back(std::move(car));
        }
    } else {
        // Prologue's: the database's names in the disc's language as its menus show them (its American ones have gaps), no makers'
        // (its menus list the cars themselves).
        const std::string language = db::prologue_names_language(app.disc() ? app.disc()->info().region : std::string());
        const db::Table* names = sdb->table("CAR_NAME_" + language);
        const db::Strings* pool = sdb->strings(language + "_StrDB");
        for (const db::CarEntry& e : sdb->cars()) {
            Car k;
            k.label = e.label;
            if (names && pool)
                if (const ByteSpan row = names->row(e.id); row.size() >= 4) k.name = pool->at(rd32(row, 0));
            if (k.name.empty() || !can_show(k.name)) k.name = e.name.empty() || !can_show(e.name) ? e.label : e.name;
            for (char& ch : k.name)
                if (ch == '`') ch = '\'';
            c->impl_->paint_count[e.label] = int(e.paints);
            c->cars_.push_back(std::move(k));
        }
    }
    c->paints_.resize(c->cars_.size()), c->paints_read_.assign(c->cars_.size(), false);
    kept = c;
    return kept;
}

const CarCatalog::Car* CarCatalog::find(const std::string& label) const {
    for (const Car& c : cars_)
        if (c.label == label) return &c;
    return nullptr;
}

std::string CarCatalog::name(const std::string& label) const {
    const Car* c = find(label);
    return c ? c->name : label;
}

const std::vector<CarCatalog::Paint>& CarCatalog::paints(const std::string& label) {
    static const std::vector<Paint> one{{"Color 1", {}}};
    const Car* c = find(label);
    if (!c) return one;
    const size_t i = size_t(c - cars_.data());
    if (!paints_read_[i]) {
        paints_read_[i] = true;
        try {
            if (impl_->editor)
                for (const menu::SaveEditor::Paint& p : impl_->editor->paints(label)) paints_[i].push_back({p.name, {p.rgb[0], p.rgb[1], p.rgb[2]}});
        } catch (const std::exception& e) {
            LOG_WARN("Car picker: the colors of %s: %s", label.c_str(), e.what());
        }
        if (paints_[i].empty())
            if (const auto it = impl_->paint_count.find(label); it != impl_->paint_count.end()) paints_[i].resize(size_t(std::max(0, it->second)));
        if (paints_[i].empty()) paints_[i] = one;
        for (size_t k = 0; k < paints_[i].size(); ++k)
            if (paints_[i][k].name.empty() || !can_show(paints_[i][k].name)) paints_[i][k].name = "Color " + std::to_string(k + 1);
        for (size_t k = 0; k < paints_[i].size(); ++k) paints_[i][k].pick = int(k);
        // The mods' liveries for the car after its own paints (race/car_liveries.h: paint index own count + k).
        const std::shared_ptr<const gt3r::race::CustomPaints> liveries = gt3r::race::custom_paints();
        const std::string key = gt3r::to_lower(label);
        int first = liveries->disc_count(key);
        if (first == impl_->paint_count[label] && first >= int(paints_[i].size()))
            for (const gt3r::race::CustomPaint& l : liveries->of(key)) {
                if (!l.listed()) break; // (installed ones come first)
                const auto chip = race::livery_chip(l);
                const u32 rgb = chip ? (*chip)[0] : l.rgb;
                paints_[i].push_back({can_show(l.name) ? l.name : "Livery", {u8(rgb), u8(rgb >> 8), u8(rgb >> 16)}, first++, true});
            }
    }
    return paints_[i];
}

int CarCatalog::pick(const std::string& label, int place) {
    const auto& list = paints(label);
    return place >= 0 && size_t(place) < list.size() ? list[size_t(place)].pick : place;
}

int CarCatalog::place(const std::string& label, int pick) {
    const auto& list = paints(label);
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].pick == pick) return int(i);
    return -1;
}

static void add_price(gt3r::PickerStats::Fields& facts, u32 price) {
    if (!price) return;
    std::string n = std::to_string(price);
    for (int i = int(n.size()) - 3; i > 0; i -= 3) n.insert(size_t(i), ",");
    facts.emplace_back("Price", "Cr. " + n);
}

gt3r::PickerStats CarCatalog::stock(const std::string& label) const {
    gt3r::PickerStats out;
    if (!impl_->editor) return out;
    auto& editor = *impl_->editor;
    const auto s = menu::CarDatabase::stock(editor, label);
    out.category("Country", s.country);
    out.category("Drive", s.drive);
    out.category("Engine", s.layout);
    out.category("Aspiration", s.aspiration);
    out.year = s.year;
    out.power = s.power;
    out.weight = s.weight;
    out.unit = editor.state().power_unit().name;
    out.details.emplace_back("Power", out.power ? std::to_string(out.power) + " " + out.unit : "Unlisted");
    out.details.emplace_back("Weight", out.weight ? std::to_string(out.weight) + " kg" : "Unlisted");
    if (out.year) out.details.emplace_back("Year", std::to_string(out.year));
    add_price(out.details, s.price);
    return out;
}

std::unique_ptr<Screen> make_car_picker(App& app, std::shared_ptr<CarCatalog> cars, CarPickerOptions options,
                                        std::function<void(const PickedCar&)> chosen) {
    // Installing a pack over this screen can change the meaning of a paint
    // number. Let the calling page refresh before accepting another choice.
    if (!options.keep_open) options.keep_open = [seen = app.mods_generation()](App& a) { return a.mods_generation() == seen; };
    auto side = std::make_unique<LobbySide>(app, cars);
    side->factory_only = options.factory_only;
    side->facts = [cars](const gt3r::PickerCar& c) {
        std::vector<std::pair<std::string, std::string>> facts;
        if (const auto* car = cars->find(c.label)) add_price(facts, car->price);
        return facts;
    };
    return std::make_unique<CatalogPicker>(std::move(side), *cars, std::move(options), std::move(chosen));
}

} // namespace gt4r
