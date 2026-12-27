// The Revisited catalog uses each disc's own units, parts and event rules.
// The data is read in the background and each sheet is populated on demand.

#include "gt4r/app/app.h"
#include "app/vehicle_catalog.h"
#include "gt4r/formats/db/car_export.h"
#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/menu/car_database.h"
#include "gt4r/menu/project.h"

#include "base/log.h"
#include "game/data/wheel_export.h"
#include "vfs/mod_wheels.h"
#include "formats/tex1.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <future>
#include <map>
#include <memory>

namespace gt4r {

namespace {

using gt3r::VehicleCatalog;
using gt3r::VehicleSheet;
using menu::CarDatabase;
using Result = VehicleCatalog::Result;

class DatabaseScreen : public Screen {
public:
    explicit DatabaseScreen(App& app) {
        // The database is read on a worker (Gran Turismo mode's scripts start behind it): the page says so meanwhile.
        menu::RuntimeConfig config;
        gt3r::Vfs* vfs = app.vfs();
        config.list = [vfs](const std::string& folder) { return vfs->list_dir(folder); };
        if (Disc* disc = app.disc()) {
            config.program_image = [disc] { return disc->program_image(); };
            config.region = disc->info().region, config.product = disc->info().product;
            prologue_ = disc->info().game == Game::Prologue;
        }
        if (const std::vector<std::string> languages = menu::project_languages(config.list, prologue_ ? "prologue" : "boot"); !languages.empty()) {
            config.language = languages[0];
            if (Disc* disc = app.disc(); disc && std::find(languages.begin(), languages.end(), disc->info().language) != languages.end())
                config.language = disc->info().language;
        }
        auto read = [vfs](const std::string& path) { return vfs->read(path); };
        loading_ = std::async(std::launch::async, [read, config]() -> std::unique_ptr<CarDatabase> { return std::make_unique<CarDatabase>(read, config); });
    }

    bool landscape_ui() const override { return true; }
    void on_event(App&, const SDL_Event& e) override { view_.event(e); }

    void update(App& app, double dt) override {
        if (!cdb_ && loading_.valid() && loading_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            try {
                cdb_ = loading_.get();
                view_.error = cdb_->error();
                std::vector<gt3r::VehicleRecord> rows;
                for (const auto& c : cdb_->cars())
                    rows.push_back({rows.size(), c.maker, c.name, c.year, c.power, c.weight, c.price,
                                    c.for_sale ? cdb_->credits(c.price) : "Not for sale"});
                view_.load(std::move(rows), prologue_ ? VehicleCatalog::Edition::Prologue : VehicleCatalog::Edition::Cars,
                           cdb_->power_unit());
            } catch (const std::exception& e) {
                view_.error = std::string("Could not read the car database. ") + e.what();
                LOG_WARN("Car database: %s", e.what());
            }
        }
        const auto action = view_.update(app.window(), app.menu(), app.pointer(), dt);
        if (action == Result::Back) return app.pop();
        if (!view_.source()) return;
        if (action == Result::Export && can_export(app)) export_car(app);
        if (action == Result::Wheels) toggle_stock_wheels(app);
    }

    void render(App& app, Ui& ui) override {
        view_.busy = loading_.valid();
        view_.actions.clear();
        if (view_.source()) {
            if (can_export(app)) view_.actions.push_back({Result::Export, "Export car"});
            if (const auto& w = stock_wheels(app); !w.rim.empty())
                view_.actions.push_back({Result::Wheels, w.exported ? "Remove wheels from shop" : "Export wheels to shop"});
            if (shown_ != view_.source() || tab_ != view_.tab()) {
                shown_ = view_.source();
                tab_ = view_.tab();
                build_sheet();
            }
        }
        view_.draw(ui, sheet_);
    }

private:
    bool prologue_ = false;
    std::future<std::unique_ptr<CarDatabase>> loading_;
    std::unique_ptr<CarDatabase> cdb_;
    VehicleCatalog view_;
    VehicleSheet sheet_;
    std::optional<size_t> shown_;
    VehicleCatalog::Tab tab_ = VehicleCatalog::Tab::Specs;
    const CarDatabase::Car& car() const { return cdb_->cars()[*view_.source()]; }

    // Whether the car shown can be exported as a mod (a disc car of a Gran Turismo 4 disc).
    bool can_export(App& app) {
        if (prologue_ || !cdb_ || !view_.source() || !app.disc()) return false;
        db::SpecDb* sdb = app.db();
        return sdb && !sdb->prologue() && !sdb->mod_cars().def(car().label);
    }
    // The car shown written whole as a mod (formats/db/car_export.h), mods/cars_<disc>/, for the player's other discs: off on
    // this one (which has the car).
    void export_car(App& app) {
        db::SpecDb* sdb = app.db();
        const Disc* disc = app.disc();
        if (!sdb || !disc) return;
        const std::string key = disc->info().key, mod = db::export_mod_id(key);
        const std::string source = !disc->info().description.empty() ? disc->info().description : disc->info().serial;
        gt3r::Vfs* vfs = app.vfs();
        std::string why;
        const std::optional<db::CarExport> ex = db::export_car(*sdb, [vfs](const std::string& path) { return vfs->read(path); }, car().label,
                                                               app.mods_dir() + "/" + mod, key, source, &why);
        view_.status = ex ? "Exported to mods/" + mod + " (for your other discs)" : "Not exported: " + why;
        if (!ex) return;
        LOG_INFO("Car database: %s exported to %s (%zu files)", car().label.c_str(), mod.c_str(), ex->files.size());
        app.rescan_mods();
        app.set_mod_enabled(mod, false);
        wheels_.clear();
    }

    // A car's stock wheels at this disc's wheel shop: its rim (the wheel set named as its model, wheel/lod/<model>), whether
    // the disc's stock wheels mod sells it, and whether that mod is on.
    struct StockWheels {
        std::string rim;
        bool exported = false, on = true;
    };
    std::map<std::string, StockWheels> wheels_; // by car (forgotten when the mods change)
    const StockWheels& stock_wheels(App& app) {
        const CarDatabase::Car& c = car();
        auto it = wheels_.find(c.label);
        if (it == wheels_.end()) it = wheels_.emplace(c.label, read_stock_wheels(app, c)).first;
        return it->second;
    }
    StockWheels read_stock_wheels(App& app, const CarDatabase::Car& c) const {
        StockWheels w;
        db::SpecDb* sdb = app.db();
        if (prologue_ || !app.vfs() || !sdb || sdb->prologue() || sdb->mod_cars().def(c.label)) return w;
        if (c.model.empty() || !gt3r::data::can_export_stock_wheel(*app.vfs(), c.model)) return w;
        w.rim = c.model;
        const std::string mod = gt3r::data::stock_wheels_mod_id(app.vfs()->disc_key());
        w.exported = gt3r::data::stock_wheel_exported(app.mods_dir() + "/" + mod, w.rim);
        for (const gt3r::ModInfo& m : app.vfs()->mods())
            if (m.id == mod) w.on = m.active();
        return w;
    }
    // The wheel shop's maker for a car's stock wheels: its maker, else its name.
    std::string wheel_maker(const CarDatabase::Car& c) const { return gt3r::wheel_brand_key(c.maker).empty() ? c.name : c.maker; }
    // Puts the shown car's stock wheels into this disc's wheel shop (mods/wheels_<disc>/), or takes them out.
    void toggle_stock_wheels(App& app) {
        if (!cdb_ || !view_.source()) return;
        const StockWheels w = stock_wheels(app);
        if (w.rim.empty()) return;
        const CarDatabase::Car& c = car();
        const Disc* disc = app.disc();
        const std::string key = app.vfs()->disc_key(), mod = gt3r::data::stock_wheels_mod_id(key);
        const std::string dir = app.mods_dir() + "/" + mod;
        const std::string source = disc && !disc->info().description.empty() ? disc->info().description : disc ? disc->info().serial : key;
        std::string err;
        bool ok = false;
        if (w.exported) {
            ok = gt3r::data::remove_stock_wheel(dir, w.rim, &err);
            view_.status = ok ? "Stock wheels taken out of the wheel shop" : "Could not take them out: " + err;
        } else {
            ok = gt3r::data::export_stock_wheel(dir, key, source, w.rim, wheel_maker(c), c.name, &err);
            view_.status = ok ? "Stock wheels sold at the wheel shop (Today's Specials)" : "Could not add them: " + err;
        }
        if (ok) LOG_INFO("Car database: %s's stock wheels %s (%s)", c.label.c_str(), w.exported ? "taken out" : "exported", mod.c_str());
        app.rescan_mods();
        wheels_.clear();
        if (ok && !w.exported && !stock_wheels(app).on) view_.status += "; turn on " + mod + " in Mods";
    }
    void specifications(const std::string& label) {
        using gt3r::catalog_unit;
        // The dealer and the additional database fields describe the same car.
        // Group them by system here, keeping the game's units and precision.
        const auto rows = cdb_->specs(label);
        const auto group = [&](const char* title, std::initializer_list<const char*> fields) {
            bool started = false;
            for (const auto* field : fields) {
                const auto it = std::find_if(rows.begin(), rows.end(), [&](const auto& r) { return !r.heading && r.label == field; });
                if (it == rows.end() || it->value.empty()) continue;
                if (!started) sheet_.heading(title);
                started = true;
                std::string name = it->label, value = it->value;
                if (name == "Type") std::replace(value.begin(), value.end(), ':', ' ');
                if (name == "Displacement") value = catalog_unit(value, "cc");
                if (name == "Power" || name == "Torque") {
                    value = catalog_unit(value, name == "Power" ? cdb_->power_unit() : cdb_->torque_unit());
                    if (const auto i = value.rfind('/'); i != std::string::npos) value.replace(i, 1, " at ");
                    value = catalog_unit(value, "rpm");
                }
                if (name == "Rev limit") value = catalog_unit(value, "rpm");
                if (name == "Dimensions") {
                    name = "L / W / H";
                    for (size_t pos = 0; (pos = value.find('x', pos)) != std::string::npos; pos += 3)
                        value.replace(pos, 1, " x ");
                    value += " mm";
                }
                if (name == "Tread F / R" || name == "Wheelbase") value = catalog_unit(value, "mm");
                if (name == "Weight on the front") name = "Front weight";
                if (name == "Weight / power") value = catalog_unit(value, "kg");
                if (name == "Tires, front") name = "Front tires";
                if (name == "Tires, rear") name = "Rear tires";
                sheet_.row(std::move(name), std::move(value));
            }
        };
        group("Engine", {"Type", "Aspiration", "Displacement", "Power", "Torque", "Rev limit"});
        group("Drivetrain", {"Gearbox", "Ratios"});
        group("Chassis", {"Dimensions", "Wheelbase", "Tread F / R", "Weight on the front", "Weight / power", "Tires, front", "Tires, rear"});
        group("Model", {"Category", "List price"});
    }
    void build_sheet() {
        const auto& c = car();
        sheet_ = {};
        sheet_.origin = c.maker;
        if (c.year) sheet_.origin += "   " + std::to_string(c.year);
        if (!c.country.empty()) sheet_.origin += "   " + c.country;
        if (!prologue_) sheet_.price = c.for_sale ? cdb_->credits(c.price) : "Not for sale";
        sheet_.measures = {c.power ? std::to_string(c.power) + " " + cdb_->power_unit() : "-",
                           c.weight ? std::to_string(c.weight) + " kg" : "-", c.drivetrain};
        switch (tab_) {
        case VehicleCatalog::Tab::Specs:
            specifications(c.label);
            break;
        case VehicleCatalog::Tab::Power: {
            const auto cv = cdb_->curve(c.label);
            if (!cv || cv->rpm.size() < 2) return sheet_.note("No engine curve for this car.");
            auto& graph = sheet_.curve.emplace();
            graph.rpm.assign(cv->rpm.begin(), cv->rpm.end());
            graph.limit = float(cv->rev_limit);
            graph.power = cv->power;
            graph.torque = cv->torque;
            graph.power_unit = cv->power_unit;
            graph.torque_unit = cv->torque_unit;
            auto peak = [&](const char* label, float value, const std::string& unit, int rpm, int decimals) {
                char text[96];
                std::snprintf(text, sizeof text, "%.*f %s", decimals, double(value), unit.c_str());
                sheet_.row(label, std::string(text) + (rpm > 0 ? " at " + std::to_string(rpm) + " rpm" : ""));
            };
            peak("Peak power", cv->peak_power, cv->power_unit, cv->power_rpm, 1);
            peak("Peak torque", cv->peak_torque, cv->torque_unit, cv->torque_rpm, 2);
            sheet_.row("Rev limit", std::to_string(cv->rev_limit) + " rpm");
            break;
        }
        case VehicleCatalog::Tab::Parts: {
            std::string group;
            for (const auto& kind : cdb_->upgrades(c.label)) {
                if (kind.group != group) sheet_.heading(group = kind.group);
                for (const auto& part : kind.parts)
                    sheet_.row(part.name, part.stock ? "Stock" : part.price > 0 ? cdb_->credits(part.price) : "Free");
            }
            if (sheet_.empty()) sheet_.note("No tuning parts for this car.");
            break;
        }
        case VehicleCatalog::Tab::Events: {
            const auto events = cdb_->events(c.label);
            const auto count = std::count_if(events.begin(), events.end(), [](const auto& e) { return e.allowed; });
            sheet_.row("Eligible as sold", std::to_string(count) + " of " + std::to_string(events.size()));
            std::string hall;
            for (const auto& e : events) {
                if (e.hall != hall) sheet_.heading(hall = e.hall);
                const std::string name = e.level.empty() ? e.name : e.name + "   " + e.level;
                sheet_.row(name, e.allowed ? "Eligible" : "Restricted", e.allowed ? VehicleSheet::Kind::Good : VehicleSheet::Kind::Bad);
                if (!e.allowed)
                    for (const auto& rule : e.rules)
                        if (rule.bad) sheet_.row(rule.label, rule.value, VehicleSheet::Kind::Rule);
            }
            break;
        }
        }
    }
};

} // namespace

std::unique_ptr<Screen> make_database_screen(App& app) { return std::make_unique<DatabaseScreen>(app); }

} // namespace gt4r
