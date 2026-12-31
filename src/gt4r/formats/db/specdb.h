#pragma once

// The car database (specdb/<set>/): tables of fixed-size rows (.dbt, "GTDB"), each with a list
// of labels for its rows (.idi, "GTID"), and string pools (.sdb, "GTST");
// docs/formats/database.md.

#include "gt4r/base/types.h"
#include "gt4r/formats/db/mod_course_menu.h"
#include "formats/course/course_weather.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace gt4r::campaign { struct Resolved; }

namespace gt4r::db {

// A table: rows by id, every row `row_size` bytes. Rows are stored packed (a Huffman code per
// byte, or as changes to one of up to 64 plain rows) and unpacked here.
class Table {
public:
    static bool is_table(ByteSpan d) { return d.size() >= 0x10 && gt3r::has_magic(d, "GTDB"); }
    // Throws FormatError.
    static Table parse(ByteSpan file);
    // A table of the given rows (`ids` ascending, `data` their rows in that order).
    static Table make(u32 flags, size_t row_size, std::vector<u32> ids, Bytes data);

    u32 flags() const { return flags_; }
    size_t row_size() const { return row_size_; }
    size_t size() const { return ids_.size(); }
    const std::vector<u32>& ids() const { return ids_; } // ascending
    // A row's bytes (the first with that id); empty when the table has no such row.
    ByteSpan row(u32 id) const;
    // How many rows have the id (a car's paint rows share their id), from index `first`.
    size_t rows(u32 id, size_t& first) const;
    ByteSpan row_at(size_t index) const { return ByteSpan(data_).subspan(index * row_size_, row_size_); }
    // Rows added (a mod car's, mod_cars.h): each its id and row_size() bytes; the ids stay in order.
    void add_rows(std::vector<std::pair<u32, Bytes>> rows);
    // Every row of these ids taken out (a removed mod car's).
    void remove_rows(const std::set<u32>& ids);

private:
    u32 flags_ = 0;
    size_t row_size_ = 0;
    std::vector<u32> ids_;
    Bytes data_; // the rows in id order
};

// A table's labels: one per row id.
struct Labels {
    u32 table_id = 0;
    std::vector<std::pair<std::string, u32>> entries; // label, row id (in file order: by label)
    static bool is_labels(ByteSpan d) { return d.size() >= 0x10 && gt3r::has_magic(d, "GTID"); }
    static Labels parse(ByteSpan file);
    std::optional<u32> id(std::string_view label) const;
    const std::string* label(u32 id) const;
};

// A string pool: strings by index.
struct Strings {
    std::vector<std::string> strings;
    static bool is_strings(ByteSpan d) { return d.size() >= 0x10 && gt3r::has_magic(d, "GTST"); }
    static Strings parse(ByteSpan file);
    const std::string& at(u32 i) const {
        static const std::string kNone;
        return i < strings.size() ? strings[i] : kNone;
    }
};

// The name tables (CAR_NAME_<language>, <language>_StrDB) of a game language's code ("JP": "japanese"; Europe's disc has
// british, french, german, italian and spanish; Portuguese has none and takes the British English ones ❓).
std::string names_language(const std::string& code);
// The name tables Prologue's cars are named from, the disc's language's whatever the language chosen (0x4087A8): "big5" on
// the Traditional Chinese disc (region "tw"), else "japanese".
std::string prologue_names_language(const std::string& region);

// A car as the car list needs it.
struct CarEntry {
    u32 id = 0;
    std::string label; // "_117_coupe_68"
    std::string name;  // "Isuzu 117 Coupe `68" in the language asked for
    std::string model; // "isuz0001": its files are car/lod/<model>, car/menu/<model>
    u32 paints = 0;    // its rows of the paint table
};
struct CourseEntry {
    u32 id = 0;
    std::string label; // "capri": the course file is crs/<label>
    std::string name;  // "Amalfi"
};

// The database of a disc: its tables, labels and string pools, read as they are asked for.
class ModCars;
class ModMakers;
class ModWheels;
class ModEvents;
// A mod event's, car's, maker's or wheel's picture: the disc's picture standing in (its size; else none), the mod's own file (a host path).
struct ModPicture {
    std::string disc, png;
};

class SpecDb {
public:
    using Reader = std::function<std::optional<Bytes>(const std::string& path)>;
    using Lister = std::function<std::vector<std::string>(const std::string& dir)>;
    // `language`: the name tables' and string pool's ("american", "british", "japanese", ...).
    // Finds the set's folder under specdb/. Throws FormatError when the disc has none.
    SpecDb(Reader read, const Lister& list, std::string language = "american");

    const std::string& folder() const { return folder_; } // "specdb/GT4_US2560/"
    // The language the names are read in: the one asked for, else (a set without its CAR_NAME_<language>) the set's Japanese
    // ones, as the program (0x303968 in SCUS-97436 looks it up in its list, japanese and american, and takes the list's first
    // when it is not there). Gran Turismo 4 Spec II's menus are in five languages; its names, in either table, are English.
    const std::string& language() const { return language_; }
    std::string names_of(const std::string& language) const;
    // Gran Turismo 4 Prologue's set, read in Gran Turismo 4's layout (specdb_prologue.h).
    bool prologue() const { return prologue_; }
    std::vector<std::string> table_names() const { return names_; }
    // A table, its labels, a pool; null when the set has none by that name.
    const Table* table(const std::string& name);
    const Labels* labels(const std::string& name);
    // The label of row `id` of a table; empty when it has none.
    std::string label_of(const std::string& table, u32 id);
    const Strings* strings(const std::string& name);

    // Whether the disc (with the mods' files) has a file at `path`.
    bool has_file(const std::string& path) const { return read_(path).has_value(); }

    // The name of the files of a car whose paints are rows `group` of VARIATION<language> (car/lod/<name>); empty when there are none.
    std::string paint_model(const std::string& language, u32 group);
    std::vector<CarEntry> cars();
    // The row of table `table_id` among the parts a car has as sold (DEFAULT_PARTS, the row
    // labelled "df_pt_<car label>": pairs of u32 row id, u32 table id); nullopt when it has none.
    std::optional<u32> default_part(const std::string& car_label, u32 table_id);
    // The number of a car's description (CAR_NAME_<language> +0x0C, the same in every language's table): its entry in the
    // descriptions' pack and its narration on Japan's disc (audio/narration.h). 0 for a car without one or one the set lacks.
    u32 description_id(const std::string& car_label);
    // A car's short name as the race shows it ("VW Beetle 1100 ..."), from `language`'s name tables (names_language) by the
    // car's id: +0x08, Prologue's +0x0C (its +0x08 is the whole name again); a blank one (" ": 23 rows of CAR_NAME_american on
    // Japan's GT4 disc) gives that table's whole name. A car without a row there (a mod car): the +0x08 of the first table
    // whose whole name is `name`. Empty when there is none.
    std::string short_car_name(u32 car_id, const std::string& name, const std::string& language);
    // A car's wheel layout from its chassis and tire rows (car_model.h Wheels); false when a row
    // is missing.
    struct WheelLayout {
        float wheelbase = 0, outer_width[2] = {}, tire_diameter[2] = {}, tire_width[2] = {};
    };
    bool car_wheels(const std::string& car_label, WheelLayout& out);
    std::vector<CourseEntry> courses();
    // The mods' courses (docs/PLAYING.md "Mod courses"): each enabled mod's courses/<label>.ini, the files the reader lists
    // (gt3r::Vfs::kModCarsList). A course the set takes is a COURSE label numbered by its label (mod_row_id), with its base course's
    // row (a recipe's `base` by its label, else Tsukuba's, else the disc's first row) with its own surface at +0x10
    // (course::mod_course_surface); its name stands in courses(). Its course file is crs/<label> as the reader has it
    // (a recipe's: course_recipe.h). One whose label the disc has, or whose INI is wrong, is left out with its error.
    // Its [weather] (the shared engine's course_weather.h) is kept here, beside the course file, not in it.
    struct ModCourse {
        std::string label, name, mod, file, error;
        u32 id = 0; // its COURSE row; 0: left out
        bool no_lap = false; // from one place to another (COURSE +0x12)
        ModCourseMenu menu;  // its [menu]
        gt3r::course::CourseWeather weather;
    };
    const std::vector<ModCourse>& mod_courses();
    // A loaded mod course by its label (null: none).
    const ModCourse* mod_course(const std::string& label);
    // A mod course's picture by the path the menus ask for (course_picture_of) or its photo for the whole screen; kept once
    // made. Null for the disc's courses and for a course without that picture.
    const gt3r::Tex1::Image* mod_course_image(const std::string& path);
    const gt3r::Tex1::Image* mod_course_screen(const std::string& label);
    // A course's weather: a loaded mod course's [weather], none for the disc's courses.
    gt3r::course::CourseWeather course_weather(const std::string& label);

    // The mods' cars (mod_cars.h): the cars of the files the reader lists (gt3r::Vfs::kModCarsList), worked out when the first
    // table, label list or pool is read and added to each as it is. `makers` (menu::ProgramTables::makers) match a car's
    // maker; set them before anything is read.
    void set_makers(std::map<int, std::string> makers) { makers_ = std::move(makers); }
    const std::map<int, std::string>& makers() const { return makers_; }
    const std::map<int, std::string>& tuners() const { return tuners_; } // (a car file's maker may name one: "Nismo")
    // The program's tuners and countries (menu::ProgramTables) beside its makers: what the mods' makers are numbered after.
    void set_names(std::map<int, std::string> makers, std::map<int, std::string> tuners, std::map<int, std::string> countries) {
        makers_ = std::move(makers), tuners_ = std::move(tuners), countries_ = std::move(countries);
    }
    // Gran Turismo mode's dealers' lists (DealerLists, mod_cars.h: "projects/gtmode/US_carlist.adc", the game zone's): with
    // them, the mods' cars sold at no dealer of their brand get the warning on their status as the cars are worked out, before
    // the menus make their lists. Set it before anything is read.
    void set_dealer_lists(std::string path) { dealer_lists_ = std::move(path); }
    // The mods' makers (mod_makers.h) of the files the reader lists, numbered after the program's lists (read once; a mod
    // installed since adds its makers when add_mod_cars() runs).
    const ModMakers& mod_makers();
    // A mod event's, car's, maker's or wheel's picture the menus ask for by its path (ModEvents::picture, ModCars::picture,
    // ModMakers::picture, ModWheels::picture).
    std::optional<ModPicture> mod_picture(std::string_view path);
    const ModCars& mod_cars();
    // A warning on a mod car's status (ModCars::warn): what the mods' page shows for it.
    void warn_mod_car(const std::string& label, const std::string& warning);
    // The mods' wheels (mod_wheels.h), worked out with the mods' cars: their rows and labels in WHEEL, their tiles.
    const ModWheels& mod_wheels();
    // The mods' events (mod_events.h): their RACE rows and labels and their pools of opponents.
    const ModEvents& mod_events();
    // Selected before the first table is read. Other databases keep their usual add-on events.
    void set_campaign(std::shared_ptr<const campaign::Resolved> c) { campaign_ = std::move(c); }
    const std::shared_ptr<const campaign::Resolved>& campaign() const { return campaign_; }
    // The mods' cars the reader lists now that are not in yet (a mod installed since they were worked out), added to every table
    // read and to come; the labels added. The ones in stay as they are (a removed mod's car stays until the database is made
    // again), and so do the tables, label lists and pools already handed out (rows are added to them).
    std::vector<std::string> add_mod_cars();
    // The mods' cars whose files the reader no longer lists (a mod switched off or removed while the game runs) taken out of
    // every table and label list read and to come; the labels taken out.
    std::vector<std::string> remove_mod_cars();
    // The parts that fit a car (specdb/<set>/CARS/<the car's code, 16 hex digits>), a mod car's included; none when it has none.
    std::optional<Bytes> car_file(u64 code);
    // A race's pool of opponents (specdb/<set>/RACES/<35, the RACE row>), with the mod cars that join it; none without one.
    // Gran Turismo 4's tables (Prologue's files are named otherwise: specdb_prologue.h).
    std::optional<Bytes> race_file(u32 race_row);
    // A mod car's alone, once the mods' cars are worked out (any table read); none for a disc car.
    std::optional<Bytes> mod_car_file(u64 code) const;

    ~SpecDb();
    SpecDb(SpecDb&&) noexcept;
    SpecDb& operator=(SpecDb&&) noexcept;

private:
    void prepare_mods();
    Reader read_;
    std::string folder_, language_;
    bool prologue_ = false;
    std::vector<std::string> names_;
    std::map<std::string, std::optional<Table>> tables_;
    std::map<std::string, std::optional<Labels>> labels_;
    std::map<std::string, std::optional<Strings>> strings_;
    std::map<int, std::string> makers_, tuners_, countries_;
    std::unique_ptr<ModCars> mods_;
    std::unique_ptr<ModMakers> makers_of_mods_;
    std::unique_ptr<ModWheels> wheels_;
    std::vector<ModCourse> mod_courses_;
    std::map<std::pair<int, std::string>, std::unique_ptr<gt3r::Tex1::Image>> mod_course_images_;
    const gt3r::Tex1::Image* mod_course_image(const CoursePicture& what);
    bool courses_ready_ = false; // mod_courses_ worked out: each COURSE table and label list read gets them
    std::vector<std::pair<u32, Bytes>> mod_course_rows_;
    void read_mod_courses(std::string_view list);
    void extend_courses(const std::string& name, Table& t) const;
    void extend_courses(const std::string& name, Labels& l) const;
    std::unique_ptr<ModEvents> events_;
    std::shared_ptr<const campaign::Resolved> campaign_;
    void read_mod_makers(bool more);
    std::string dealer_lists_;
    void warn_dealers(); // the mods' cars' dealer warnings (set_dealer_lists)
    int mods_state_ = 0; // 0 not worked out, 1 being worked out (the tables read as the disc has them), 2 done
};

} // namespace gt4r::db
