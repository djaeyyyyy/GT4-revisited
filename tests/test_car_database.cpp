// The Car database page's facts (menu/car_database.h) on the user's discs: the dealer's spec sheet as the original's page
// shows it, the curve, the tune shop's parts and the events' regulations by the game's own scripts.

#include "test_framework.h"

#include "gt4r/disc/disc.h"
#include "gt4r/menu/car_database.h"
#include "gt4r/menu/project.h"
#include "gt4r/menu/save_editor.h"

#include <algorithm>
#include <cstdio>

using namespace gt4r;

namespace {

menu::RuntimeConfig config(Disc& d) {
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
    c.program_image = [&d] { return d.program_image(); };
    c.region = d.info().region, c.product = d.info().product;
    const std::vector<std::string> languages = menu::project_languages(c.list, d.info().game == Game::Prologue ? "prologue" : "boot");
    if (!languages.empty()) {
        c.language = languages[0];
        if (std::find(languages.begin(), languages.end(), d.info().language) != languages.end()) c.language = d.info().language;
    }
    return c;
}

std::string row(const std::vector<menu::CarDatabase::Row>& rows, const std::string& label) {
    for (const menu::CarDatabase::Row& r : rows)
        if (!r.heading && r.label == label) return r.value;
    return "(none)";
}

Disc* find_disc(bool prologue, const std::string& region = "us") {
    for (const std::unique_ptr<Disc>& d : test::discs())
        if ((d->info().game == Game::Prologue) == prologue && (prologue || d->info().region == region)) return d.get();
    return nullptr;
}

// The Sunday Cup takes the Ka (its events `ka_events`); the FF Challenge does not take the front-engined rear-drive car `fr`
// (its events `fr_events`), its drivetrain the rule broken.
void check_sunday_and_ff(const Disc& d, const std::string& fr, const std::vector<menu::CarDatabase::Event>& ka_events,
                         const std::vector<menu::CarDatabase::Event>& fr_events) {
    auto find = [](const std::vector<menu::CarDatabase::Event>& events, const std::string& code) -> const menu::CarDatabase::Event* {
        for (const menu::CarDatabase::Event& e : events)
            if (e.code == code) return &e;
        return nullptr;
    };
    const menu::CarDatabase::Event* sunday = find(ka_events, "am_sunday_0000");
    CHECK(sunday && sunday->allowed);
    const menu::CarDatabase::Event* ff = find(fr_events, "am_ff_0000");
    CHECK(ff && !ff->allowed);
    bool drivetrain = false;
    if (ff)
        for (const menu::CarDatabase::Row& r : ff->rules) drivetrain = drivetrain || (r.bad && r.label == "Drivetrain");
    if (!drivetrain) std::printf("  %s: %s not refused for its drivetrain\n", d.info().serial.c_str(), fr.c_str());
    CHECK(drivetrain);
}

} // namespace

// The US disc: the dealers' spec sheet of the Daihatsu MOVE Custom RS Limited '02 and the Copen's strip as the original shows
// them (reference 05-gtmode, 17_dealer_new_car_copen.png, 18_purchase_spec_sheet.png).
TEST(disc_car_database_spec_sheet) {
    Disc* disc = find_disc(false);
    if (!disc) SKIP("no Gran Turismo 4 US disc");
    menu::CarDatabase cdb(test::reader(*disc), config(*disc));
    CHECK(cdb.error().empty());
    CHECK(cdb.cars().size() >= 700);
    CHECK(cdb.power_unit() == "HP" && cdb.torque_unit() == "ft.lb");
    const menu::CarDatabase::Car* move = nullptr;
    const menu::CarDatabase::Car* copen = nullptr;
    for (const menu::CarDatabase::Car& c : cdb.cars()) {
        if (c.name == "Daihatsu MOVE Custom RS Limited '02") move = &c;
        if (c.name == "Daihatsu Copen Active Top '02") copen = &c;
    }
    CHECK(move && copen);
    if (!move || !copen) return;
    CHECK(move->maker == "Daihatsu");
    const auto s = cdb.specs(move->label);
    CHECK(row(s, "Type") == "L3:DOHC");
    CHECK(row(s, "Displacement") == "659cc");
    CHECK(row(s, "Power") == "63HP/6400rpm");
    CHECK(row(s, "Torque") == "75.94ft.lb/3200rpm");
    CHECK(row(s, "Dimensions") == "3395x1475x1610");
    CHECK(row(s, "Weight") == "920kg");
    CHECK(row(s, "Drivetrain") == "4WD");
    CHECK(row(s, "Price") == "Cr. 15,720");
    const auto c = cdb.specs(copen->label);
    CHECK(row(c, "Drivetrain") == "FF");
    CHECK(row(c, "Power") == "63HP/6000rpm");
    CHECK(row(c, "Torque") == "81.00ft.lb/3200rpm");
    CHECK(row(c, "Price") == "Cr. 14,980");
    // The curve: the showroom car's, its peak the catalog's power (within the unit's rounding).
    const auto cv = cdb.curve(move->label);
    CHECK(cv && cv->rpm.size() >= 6);
    if (cv) {
        CHECK(cv->peak_power > 55 && cv->peak_power < 70 && cv->rev_limit > 6400);
        CHECK(cv->power_rpm > 0 && cv->power_rpm <= cv->rev_limit);
        CHECK(cv->torque_rpm > 0 && cv->torque_rpm <= cv->rev_limit);
    }
}

TEST(disc_creator_stock_car_figures) {
    Disc* disc = find_disc(false);
    if (!disc) SKIP("no Gran Turismo 4 US disc");
    menu::SaveEditor editor(test::reader(*disc), config(*disc));
    editor.start(menu::GameState{});
    CHECK(std::string(editor.state().power_unit().name) == "HP");
    bool move = false, copen = false;
    for (const auto& car : editor.cars()) {
        const auto s = menu::CarDatabase::stock(editor, car.label);
        if (car.name == "Daihatsu MOVE Custom RS Limited '02") {
            CHECK(s.country == "Japan" && s.drive == "4WD");
            CHECK(s.power == 63 && s.weight == 920 && s.layout == "L3");
            CHECK(s.year == car.year && s.price == car.price);
            move = true;
        }
        if (car.name == "Daihatsu Copen Active Top '02") {
            CHECK(s.country == "Japan" && s.drive == "FF");
            copen = true;
        }
    }
    CHECK(move && copen);
}

// The tune shop's parts and the events, by the game's scripts.
TEST(disc_car_database_parts_and_events) {
    Disc* disc = find_disc(false);
    if (!disc) SKIP("no Gran Turismo 4 US disc");
    menu::CarDatabase cdb(test::reader(*disc), config(*disc));
    std::string ka, viper;
    for (const menu::CarDatabase::Car& c : cdb.cars()) {
        if (c.label == "ka_01") ka = c.label;
        if (c.drivetrain == "FR" && c.power > 400 && viper.empty()) viper = c.label;
    }
    CHECK(!ka.empty() && !viper.empty());
    if (ka.empty() || viper.empty()) return;
    const auto parts = cdb.upgrades(ka);
    bool exhaust = false, tires = false;
    for (const menu::CarDatabase::PartKind& k : parts) {
        if (k.group == "Exhaust")
            for (const menu::CarDatabase::Part& p : k.parts) exhaust = exhaust || p.price > 0;
        if (k.group == "Tires") tires = k.parts.size() >= 8;
    }
    CHECK(exhaust && tires);
    const auto ka_events = cdb.events(ka);
    CHECK(ka_events.size() > 50);
    check_sunday_and_ff(*disc, viper, ka_events, cdb.events(viper));
}

// Every full disc's event check is the disc's own script: the Sunday Cup takes the Ka, the FF Challenge refuses a front-engined
// rear-drive car for its drivetrain, and the British lightweight event refuses the Ford GT for its weight but not the Elise '00
// (the online public test's and Spec II's scripts mark it limit_weight, retail's weight).
TEST(disc_car_database_events_judged_by_the_disc) {
    int discs = 0;
    for (const std::unique_ptr<Disc>& d : test::discs()) {
        if (d->info().game == Game::Prologue) continue;
        ++discs;
        menu::CarDatabase cdb(test::reader(*d), config(*d));
        std::string fr;
        for (const menu::CarDatabase::Car& c : cdb.cars())
            if (c.drivetrain == "FR" && c.power > 400 && fr.empty()) fr = c.label;
        const auto ka_events = cdb.events("ka_01");
        check_sunday_and_ff(*d, fr, ka_events, cdb.events(fr));
        bool weight = false;
        for (const menu::CarDatabase::Event& e : cdb.events("ford_gt_05"))
            if (e.code.rfind("eurbritish_light", 0) == 0)
                for (const menu::CarDatabase::Row& r : e.rules) weight = weight || (r.bad && r.label.find("Weight") != std::string::npos); // ("Weight Limit")
        if (!weight) std::printf("  %s: the Ford GT not refused for its weight\n", d->info().serial.c_str());
        CHECK(weight);
        bool light = false, light_bad = false;
        for (const menu::CarDatabase::Event& e : cdb.events("elise2000_00"))
            if (e.code.rfind("eurbritish_light", 0) == 0)
                for (const menu::CarDatabase::Row& r : e.rules)
                    if (r.label.find("Weight") != std::string::npos) light = true, light_bad = r.bad;
        if (light_bad) std::printf("  %s: the Elise refused for its weight\n", d->info().serial.c_str());
        CHECK(light && !light_bad);
    }
    if (!discs) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}

// Prologue: the cars and their sheets from the database and the program alone; no tune shops, no events.
TEST(disc_car_database_prologue) {
    Disc* disc = find_disc(true);
    if (!disc) SKIP("no Prologue disc");
    menu::CarDatabase cdb(test::reader(*disc), config(*disc));
    CHECK(cdb.prologue());
    CHECK(cdb.cars().size() >= 40);
    CHECK(cdb.power_unit() == "PS");
    size_t curves = 0;
    for (const menu::CarDatabase::Car& c : cdb.cars()) {
        CHECK(menu::CarDatabase::drawable(c.name));
        CHECK(row(cdb.specs(c.label), "Power") != "(none)");
        if (const auto cv = cdb.curve(c.label)) {
            ++curves;
            // Prologue uses the engine table's own points. A dealer's
            // printed rpm can differ or be absent.
            const auto at_peak = [&](const std::vector<float>& values) {
                return cv->rpm.at(size_t(std::max_element(values.begin(), values.end()) - values.begin()));
            };
            if (cv->peak_power > 0) CHECK(cv->power_rpm == at_peak(cv->power));
            if (cv->peak_torque > 0) CHECK(cv->torque_rpm == at_peak(cv->torque));
        }
    }
    CHECK(curves >= cdb.cars().size() / 2);
    CHECK(cdb.upgrades(cdb.cars()[0].label).empty() && cdb.events(cdb.cars()[0].label).empty());
}

// Every Gran Turismo 4 release: the names, makers and events in words the app's font draws (the Japanese disc's own are kana:
// its American car names, the makers by their cars' names, our words for the rest).
TEST(disc_car_database_each_release) {
    size_t seen = 0;
    for (const std::unique_ptr<Disc>& d : test::discs()) {
        if (d->info().game == Game::Prologue) continue;
        ++seen;
        menu::CarDatabase cdb(test::reader(*d), config(*d));
        CHECK(cdb.error().empty());
        CHECK(cdb.cars().size() >= 700);
        for (const menu::CarDatabase::Car& c : cdb.cars()) {
            if (!menu::CarDatabase::drawable(c.name) || !menu::CarDatabase::drawable(c.maker)) std::printf("  not drawn: %s [%s] [%s]\n", c.label.c_str(), c.name.c_str(), c.maker.c_str());
            CHECK(menu::CarDatabase::drawable(c.name) && menu::CarDatabase::drawable(c.maker));
        }
        // The prices as the release's money text writes them: the Japanese disc's 100 times the database's (the Ford Ka '01's
        // 12,920 on every release).
        const menu::CarDatabase::Car* ka = cdb.car("ka_01");
        CHECK(ka && cdb.credits(ka->price) == (d->info().region == "jp" ? "Cr. 1,292,000" : "Cr. 12,920"));
        const std::string label = cdb.cars()[size_t(cdb.cars().size() / 2)].label;
        const auto events = cdb.events(label);
        CHECK(events.size() > 100);
        for (const menu::CarDatabase::Event& e : events) {
            CHECK(menu::CarDatabase::drawable(e.name) && menu::CarDatabase::drawable(e.hall));
            for (const menu::CarDatabase::Row& r : e.rules) CHECK(menu::CarDatabase::drawable(r.label) && menu::CarDatabase::drawable(r.value));
        }
        for (const menu::CarDatabase::PartKind& k : cdb.upgrades(label))
            for (const menu::CarDatabase::Part& p : k.parts) CHECK(menu::CarDatabase::drawable(p.name));
        std::printf("  %s: %zu cars, %zu events\n", d->info().product.c_str(), cdb.cars().size(), events.size());
    }
    if (!seen) SKIP("no Gran Turismo 4 disc");
}

// Gran Turismo 4 Spec II's own event rules (textdata/raw/CustomRegulations/): the Sunday Cup under 30,000 credits, the four
// cylinder cup's engines, El Capitan's rally cars, the Premium series' price, Trial Mountain's power.
TEST(disc_spec_ii_event_rules) {
    Disc* disc = nullptr;
    for (const std::unique_ptr<Disc>& d : test::discs())
        if (test::spec_ii(*d)) disc = d.get();
    if (!disc) SKIP("set GT4R_DISC to Gran Turismo 4 Spec II's disc");
    menu::CarDatabase cdb(test::reader(*disc), config(*disc));
    auto judge = [&](const std::string& car, const std::string& code, const std::string& label, bool bad) {
        for (const menu::CarDatabase::Event& e : cdb.events(car)) {
            if (e.code != code + "_0000" && e.code != code + "_0500" && e.code != code + "_0001") continue;
            for (const menu::CarDatabase::Row& r : e.rules)
                if (r.label == label) {
                    std::printf("  %s, %s: %s %s%s\n", car.c_str(), e.name.c_str(), r.label.c_str(), r.value.c_str(), r.bad ? " (broken)" : "");
                    if (r.bad == bad && (!bad || !e.allowed)) return true;
                }
        }
        return false;
    };
    CHECK(judge("ka_01", "am_sunday", "Price", false) && judge("ford_gt_05", "am_sunday", "Price", true));
    CHECK(judge("ka_01", "am_fourcyl", "Engine type", false) && judge("ford_gt_05", "am_fourcyl", "Engine type", true));
    CHECK(judge("_206_wrc_99", "en_capitan200", "Car type", false) && judge("ka_01", "en_capitan200", "Car type", true));
    CHECK(judge("ford_gt_05", "ex_premium", "Price", false) && judge("ka_01", "ex_premium", "Price", true));
    CHECK(judge("ka_01", "en_trialmt", "Power", false) && judge("ford_gt_05", "en_trialmt", "Power", true));

    // Several rules: each shown, the last alone deciding (the Sunday Cup's price rule broken, then a power rule kept).
    const menu::FileReader disc_files = test::reader(*disc);
    menu::CarDatabase two([disc_files](const std::string& path) -> std::optional<Bytes> {
        if (path != "textdata/raw/CustomRegulations/am_sunday") return disc_files(path);
        const std::string t = "Price;Below;30000#Power;Below;2000";
        return Bytes(t.begin(), t.end());
    }, config(*disc));
    bool seen = false;
    for (const menu::CarDatabase::Event& e : two.events("ford_gt_05"))
        if (e.code.rfind("am_sunday_", 0) == 0) {
            seen = true;
            CHECK(e.rules.size() >= 2);
            bool price_broken = false;
            for (const menu::CarDatabase::Row& r : e.rules) price_broken = price_broken || (r.label == "Price" && r.bad);
            CHECK(price_broken);
            CHECK(e.allowed);
        }
    CHECK(seen);
}
