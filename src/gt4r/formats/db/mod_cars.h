#pragma once

// Mod cars: new cars a mod defines in small text files, mods/<id>/cars/<label>.ini (the engine's docs/MODDING.md "Adding
// cars"; docs/PLAYING.md for this game's limits).
//
// A file names a donor, a car on the player's disc, and what is different: dimensions, weight, engine, gearing, drive,
// tires, price, maker. The car is made of the donor's rows of Gran Turismo 4's own tables: every row its parts as sold and
// the parts that fit it name (its DEFAULT_PARTS sets, its CARS/ file) is cloned under the new car's labels where the file
// changes that table, the file's values are written over the clones, and the rows are added to the tables as the database
// reads them (SpecDb). The car then works wherever a disc car does: the race builds it from its rows, the menus read its
// name, price and paints, a save keeps it by its code.

#include "formats/model/gltf.h"
#include "gt4r/audio/sound_pack.h"
#include "race/car_lamp_list.h"
#include "gt4r/formats/db/mod_car_cameras.h"
#include "gt4r/formats/db/specdb.h"
#include "game/data/mod_car_dealer.h"

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace gt4r::db {

// A mod file's host path, read alike with either separator (Windows' folders end in a backslash): where the file's own name
// starts, and whether it is in the mod's folder `sub` ("cars", "makers").
size_t mod_file_name_at(std::string_view file);
bool mod_file_in(std::string_view file, std::string_view sub);
// A mod file's value without a trailing " ; comment" / " # comment" (a ; or # after a space or tab), trimmed; a # that
// starts it stays (a paint's "#RRGGBB").
std::string value_text(std::string_view v);
// The mod's folder of a file in its folder `sub`, with its separator ("" none: the file's own folder).
std::string mod_folder_of(const std::string& file, std::string_view sub);

// One car file. Unset values keep the donor's.
struct ModCarDef {
    std::string label, name, maker, donor, body; // body: another disc car whose body and paints the car takes ([car] model)
    std::string engine_fits_donor;               // another disc car whose NA/turbo/supercharger/intercooler upgrades the shop sells ([car] engine_fits_donor)
    // An exported disc car's (car_export.h): its rows' file (from the car file's folder) and its models' name; `imported` once
    // they are what the car is made of (this disc lacks the donor).
    std::string records, model_name;
    bool imported = false;
    std::string mod, file;                       // the mod's id, the file's path (the loader's)
    std::vector<std::string> skipped_settings;   // settings from another mod format, once per feature
    std::optional<u16> year;
    std::optional<u32> price;
    std::optional<u8> category; // GENERIC_CAR +0x11: 0 normal, 1 racing, 2 tuning, 3 concept
    bool for_sale = true;       // [dealer] for_sale
    bool list_new = true;       // [dealer] list: on the dealer's New cars page (`new`, `both`)
    bool list_legendary = false; // ... and/or its Legendary (classic) cars page (`legendary`, `both`)
    bool fit_body = true;       // [car] fit_body: the borrowed body stretched to the car's dimensions
    std::optional<bool> allow_wing; // [car] allow_wing: absent keeps the donor's restriction

    // [body]
    std::optional<u16> weight_kg, length_mm, width_mm, height_mm, wheelbase_mm, front_track_mm, rear_track_mm, ride_height_mm;
    std::optional<u8> front_weight_pct;
    std::optional<float> cd, frontal_area_m2;
    bool scale_suspension = true, scale_brakes = true;
    enum class YawInertia { Legacy, Estimated, Donor, Fixed };
    YawInertia yaw_inertia = YawInertia::Legacy;
    u8 fixed_yaw_inertia = 0; // CHASSIS +0x1D, in hundreds of kg m²
    // No override leaves the cloned chassis byte untouched.
    std::optional<u8> yaw_inertia_override(u8 donor_byte, u16 donor_weight, u16 donor_length, float donor_width) const;

    // [powertrain]
    bool electric = false;
    std::optional<float> power_kw, torque_nm, max_rpm, idle_rpm, rated_kw;
    std::vector<std::pair<float, float>> curve; // rpm, N m
    std::optional<u8> output_pct;
    std::optional<u16> sound_id;
    std::string layout_text, aspiration_text, displacement_text;
    // [powertrain] aspiration = na, turbo or supercharger: how the car breathes as sold (any other text is only shown).
    enum class Aspiration : u8 { Na, Turbo, Supercharger };
    std::optional<Aspiration> aspiration;
    std::optional<float> boost_bar, boost_rpm; // a turbo's greatest boost and the engine speed it is reached at

    // [parts] and [parts.prices]. One tire selection covers both axles. A missing
    // shop list inherits all upgrades, an explicit empty set sells none.
    using Upgrade = std::pair<int, int>; // shop table and category
    struct Parts {
        std::string donor;
        std::map<int, int> stock;
        std::set<Upgrade> shop, excluded;
        bool inherit = true;
        std::map<Upgrade, u32> prices;
    } parts;

    // [sounds] relative to the mod folder. The original sound_id supplies any omitted banks.
    std::string engine_bank;
    std::array<std::string, 4> exhaust_banks;
    audio::EffectPaths effects;

    // [drivetrain]
    std::optional<u8> drive; // DRIVETRAIN +0x10: 0 FR, 1 FF, 2 4WD, 3 MR, 4 RR
    std::optional<u8> front_torque_pct;
    std::vector<float> gears; // forward ratios, first gear on
    std::optional<float> final_drive, reverse;

    // [tires]
    struct TireSize {
        u8 width_5 = 0, aspect_5 = 0, rim_10 = 0; // as TIRESIZE keeps them: width / 5 mm, aspect / 5, rim in tenths of an inch
    };
    std::optional<TireSize> front_tire, rear_tire;
    std::optional<float> grip_pct; // the car's tires as sold: their compounds' grip, percent

    // [model] a body of its own (binary glTF, relative to the mod folder), [paints] its colors
    std::string model_file, model_menu, model_race;
    std::array<std::string, 3> model_time; // day, eve, night
    std::string wheel;
    // [model] wheel_front, wheel_rear: one axle's own default rim, in place of `wheel` there (race/mod_car_body.h mod_car_wheels).
    std::string wheel_front, wheel_rear;
    // [model] tire / tire_blur: the tires' pictures (PNG, relative to the mod folder) in place of the body car's, still and
    // turning (the turning one: the still one when left out). tire_front, tire_rear, tire_blur_front, tire_blur_rear: one
    // axle's own, in place of `tire` and `tire_blur` there (race/mod_car_body.h ModCarBody::tire_pictures).
    std::string tire, tire_blur;
    std::string tire_front, tire_rear, tire_blur_front, tire_blur_rear;
    float model_lower_mm = 0;
    struct ExhaustSpec {
        std::array<float, 3> pos{0, 0, 0};  // glTF frame (m, origin on ground, front +z)
        std::array<float, 3> dir{0, 0, -1}; // glTF frame (default: straight back)
    };
    struct WingSpec {
        std::array<float, 3> pos{0, 0, 0}; // glTF frame (m, origin on ground, front +z)
        float width = 1.4f;                // m
    };
    std::vector<ExhaustSpec> exhausts; // [model] exhaust: exhaust ends in glTF frame
    std::optional<WingSpec> wing;      // [model] wing: fitted wing mount and width in glTF frame
    ModCarCameras cameras; // [model] camera_<name>: camera places of a body of its own
    bool show_driver = true; // [model] driver = no hides the figure even on a borrowed body
    // The side the driver borrowed from the body car sits on in a body of the mod's own (true left): [model] driver, else
    // [car] driver_side (the other game's key, which this game reads the same way); unset: the body car's side.
    std::optional<bool> model_driver_left, car_driver_left;
    std::optional<bool> driver_left() const { return model_driver_left ? model_driver_left : car_driver_left; }
    // [model] cockpit: a disc car whose driver (his figure, seat, steering wheel and pedals) sits in a body of the mod's own, in
    // every race; driver_seat, steering_wheel: where (glTF frame: m, origin on the ground, front +z; else as in that car).
    std::string cockpit;
    std::optional<std::array<float, 3>> driver_seat, steering_wheel;
    std::optional<float> steering_wheel_radius, steering_wheel_tilt; // m; degrees from upright (0) to flat (90)
    gt3r::race::ModLamps lamps; // [lamps]: a body of its own's lamp glows (the engine's race/car_lamp_list.h)
    // [material.<name>]: a body of its own's lighting and reflections per material by name (the engine's formats/model/gltf.h)
    std::vector<gt3r::GlbMaterialSettings> materials;
    std::vector<std::pair<std::string, std::array<u8, 3>>> paints; // [paints] name = #RRGGBB, in order (a body of its own)
    using Chip = std::array<u32, 4>; // GT4 swatch words. Independent of the body's tint.
    std::map<std::string, Chip> chips;
    // The mod's folder (the one cars/ is in), with its slash: the files the car names are under it.
    std::string folder() const;
    // The body of its own for the menus (`menu`) or a race at a time of day (0 day, 1 evening, 2 night): its host path, "" none.
    std::string model_path(bool menu, int time_of_day) const;
    // A file the car names (relative to the mod folder): its host path, "" for none or one outside the mod.
    std::string file_path(const std::string& relative) const;

    // [dealer]
    std::string description, picture, thumb, logo;

    // [opponent] races: Gran Turismo mode's races whose pools of opponents it joins, as sold (labels of RACE; "am_sunday_*" any
    // that starts so)
    std::vector<std::string> opponent_races;

    // [car] tuners: the tune shops besides its maker's that take it (TUNER_LIST; names of the game's tuners); unset: the donor's
    // when it is of the donor's brand.
    std::optional<std::vector<std::string>> tuners;

    // [raw.<TABLE>] bytes of the car's own rows of a table (its clones of the donor's).
    // [raw.<TABLE>.all] writes every cloned row of that table; [raw.<TABLE>.<n>] writes the n-th cloned row (0 = stock).
    struct Poke {
        std::string table; // "CHASSIS"
        size_t offset = 0;
        char type = 'b';   // 'b' u8, 'h' u16, 'i' u32, 'f' f32
        double value = 0;
        int row = -1;      // -1: stock only, -2: all cloned rows, >= 0: n-th cloned row
    };
    std::vector<Poke> pokes;
};

std::optional<ModCarDef::Chip> parse_chip(std::string_view text);

// "255/35R21" as TIRESIZE keeps it; none when it is not a size the table can hold (width and aspect in fives).
std::optional<ModCarDef::TireSize> parse_tire_size(std::string_view s);
// A car file; none with `error` set when it cannot be a car. Keys it does not know go to `warnings`.
std::optional<ModCarDef> parse_mod_car(std::string_view text, std::string* error, std::vector<std::string>* warnings = nullptr);

// A mod car's row id in a table: the same for the same label whatever else is loaded (a save keeps the car by its code), in
// 0x40000000 .. 0x7FFFFFFF, above every row of the disc's.
u32 mod_row_id(std::string_view car_label, std::string_view table, u32 n);

// A car the mods define, as loaded.
struct ModCarStatus {
    std::string mod, file, label, name, donor;
    std::string error;                 // empty: loaded
    std::vector<std::string> warnings;
    bool loaded() const { return error.empty(); }
};

// The largest tire picture a mod car may give (each side).
constexpr u32 kMaxTirePicture = 2048;
// A tire picture from a PNG file's bytes; throws FormatError when it is no PNG or larger than kMaxTirePicture.
gt3r::scene::Texture decode_tire_picture(ByteSpan png);

// The rows the mods' cars add to a database, worked out once from the disc's tables (ModCars::build) and added to each table,
// label list and string pool as the database reads it (SpecDb).
class ModCars {
public:
    ModCars();
    // The cars of the files `list` names ("<mod id>\t<host path>" lines, gt3r::Vfs::kModCarsList; makers' and events' files
    // are passed over), in that order: a later file's car replaces an earlier one of the same label. `makers` are the program's
    // names by number (menu::ProgramTables::makers: "toyota"); without them a car keeps its donor's maker.
    static ModCars build(SpecDb& db, std::string_view list, const std::map<int, std::string>& makers);
    // The same from definitions already read (tests, tools).
    static ModCars build(SpecDb& db, std::vector<ModCarDef> defs, const std::map<int, std::string>& makers);
    // The cars of `list` that `before` has not read (files it has no status for, labels it has not loaded), made on a database
    // `before` extends already: its rows' ids are kept clear of, and merge() then adds them to it.
    static ModCars build_more(SpecDb& db, std::string_view list, const std::map<int, std::string>& makers, const ModCars& before);
    // `more` (build_more's, on this one) added: its cars, rows, labels and strings after these.
    void merge(ModCars&& more);
    // The cars of these files taken out (a mod removed while the game runs), and the files' statuses: their definitions, rows, labels, paints, parts' and
    // pools' places. What the tables and label lists handed out lose (SpecDb::remove_mod_cars takes it out of them): the rows'
    // ids by table (VARIATION<language>: the paint rows' id), the labels by table. Their strings stay in the pools (unused).
    struct Removed {
        std::map<std::string, std::set<u32>> ids;
        std::map<std::string, std::set<std::string>> labels;
        std::vector<std::string> cars;
    };
    Removed remove(const std::set<std::string>& files);

    bool empty() const { return statuses_.empty(); }
    const std::vector<ModCarStatus>& statuses() const { return statuses_; }
    // A warning on a loaded car's status found after it is built (the menus' lists: its brand has no dealer), once.
    void warn(const std::string& label, const std::string& warning);
    // The loaded cars' definitions by label.
    const ModCarDef* def(const std::string& label) const;
    std::vector<std::string> labels() const;

    // What is added to a table, a label list, a string pool as the database reads it.
    void extend(const std::string& table, Table& t) const;
    void extend(const std::string& table, Labels& l) const;
    void extend(const std::string& pool, Strings& s) const;
    // A mod car's CARS/<code> file (the parts that fit it); none for any other code.
    std::optional<Bytes> car_file(u64 code) const;
    // A race's pool of opponents with the cars that join it ([opponent] races); none for a race none joins.
    std::optional<Bytes> race_file(u32 race_row) const;

    // A mod car's picture the menus ask for by its label, "piece/<folder>/<label>.img" of the disc or
    // "image/piece/<folder>/<label>.png" of a page's pack (a leading slash or none): the strip's
    // (car_mini), the showroom's (car_pict), the name's artwork (car_logo, car_logo2). `disc`: the body car's picture of that
    // folder (in the same form), for its size and as the picture where the mod brings none (for car_logo/car_logo2 pack paths
    // without a PNG, the mod's own label so pack lookup falls back to its VFS .img, never the donor's); `png`: the mod's own
    // picture ([dealer] thumb, picture, logo), a host path. None for any other path.
    using Picture = ModPicture;
    std::optional<Picture> picture(std::string_view path) const;
    // A still or turning tire picture, shared by host path until the next scan. Null for a failed read. Safe on any thread.
    std::shared_ptr<const gt3r::scene::Texture> tire_picture(const std::string& path) const;
    // tire_picture for a model built on another thread: it keeps this database's pictures alive after the database is gone.
    using TireReader = std::function<std::shared_ptr<const gt3r::scene::Texture>(const std::string& path)>;
    TireReader tire_reader() const;

private:
    static ModCars build_defs(SpecDb& db, std::vector<ModCarDef> defs, const std::map<int, std::string>& makers, const ModCars* before);
    static ModCars build_list(SpecDb& db, std::string_view list, const std::map<int, std::string>& makers, const ModCars* before);
    struct PaintGroup {
        u32 from = 0, to = 0;              // the donor's (or body car's) paint group and the car's
        float scale_box[4] = {1, 1, 1, 1}; // VARIATION +0x10 height, +0x14 width, +0x18 ahead, +0x1C behind
        std::optional<float> frontal_area; // +0x20, m2 (else the donor's x the width and height scales)
        std::vector<ModCarDef::Chip> chips; // [paints]: a row each in place of the body car's
        std::map<std::string, std::vector<u32>> names; // their names' texts by VARIATION<language> table
    };
    struct TirePictures;
    std::shared_ptr<TirePictures> tires_;
    std::vector<ModCarStatus> statuses_;
    std::map<std::string, ModCarDef> defs_;
    std::map<std::string, std::vector<std::pair<u32, Bytes>>> rows_;               // by table
    std::map<std::string, std::vector<std::pair<std::string, u32>>> labels_;       // by table
    std::map<std::string, std::vector<std::string>> strings_;                      // by pool
    std::map<std::string, size_t> pool_sizes_;                                     // the pools' own sizes (where the added strings start)
    std::vector<PaintGroup> paint_groups_;                                         // VARIATION<language>
    std::map<u64, Bytes> car_files_;
    std::map<u32, Bytes> race_files_; // by RACE row
    // What each car added (by label): its rows and labels by table, its paint group's id, its CARS/ file, its ENEMY_CARS rows.
    struct Owned {
        std::map<std::string, std::vector<u32>> rows;
        std::map<std::string, std::vector<std::string>> labels;
        std::vector<u32> paint_ids;
        std::vector<u64> car_files;
    };
    std::map<std::string, Owned> owned_;
    friend struct ModCarBuilder;
};

// Gran Turismo mode's dealers' lists of a script file (projects/gtmode/<zone>_carlist.adc, the game zone's): the keys of its
// `<key>_carlist` in the modules NewCarData and LegendCarData (a brand's New and Legendary cars), and in CompleteCarData (a
// tuner's complete cars). Throws FormatError when the file is no script.
struct DealerLists {
    std::set<std::string> new_or_legend, complete;
    static DealerLists read(ByteSpan adc);
};

// The dealer that sells a mod car of `brand` and `maker` (the program's keys of GENERIC_CAR +0x10 and +0x0F, or a mod maker's;
// an empty maker is the brand's): its brand's New or Legendary cars when `new_or_legend(brand)`, else its brand's complete
// cars when `complete(brand)`, else its maker's dealer (whose list is made when the page has none) with the warning that no
// dealer sells the brand's cars (gt3r::data::choose_dealer). The menus' lists (menu/mod_car_lists.cpp) and the warnings worked
// out when the mods load (SpecDb::set_dealer_lists) both choose by it.
gt3r::data::DealerChoice mod_car_dealer(const std::string& brand, const std::string& maker,
                                        const std::function<bool(const std::string&)>& new_or_legend,
                                        const std::function<bool(const std::string&)>& complete);

} // namespace gt4r::db
