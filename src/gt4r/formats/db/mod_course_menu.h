#pragma once

// What a mod's course has for the menus (docs/PLAYING.md "Mod courses", [menu]): the category it stands in, its description,
// its pictures and the week of Gran Turismo mode that opens it.

#include "gt4r/base/types.h"

#include "formats/course/course_recipe.h"
#include "formats/tex1.h"

#include <functional>
#include <map>
#include <optional>
#include <string>

namespace gt4r::db {

struct ModCourseMenu {
    enum class Category { World, Original, City, Dirt };
    std::optional<Category> category; // none: Dirt on dirt and snow, Original on tarmac
    std::string short_name; // on Arcade's narrow course buttons ("": its name)
    std::string description;
    std::map<std::string, std::string> descriptions; // by language (gt3r::data::mod_event_language)
    std::string photo, map, logo, thumb;             // PNG files ("": the mod's piece/crs_* pictures, the map drawn from the road)
    float length = 0, height = 0;                    // meters; 0: the length from the drivers' line
    int week = 0;                                    // opened once that many weeks have passed; 0: from the start
};

// The [menu] section of a course's INI `file`. What is wrong is left out with a word in the log.
ModCourseMenu read_mod_course_menu(const gt3r::IniDocument& ini, const std::string& file);

using CourseFileReader = std::function<std::optional<Bytes>(const std::string&)>;
struct CoursePicture {
    enum class Kind { Logo, Mini, Map, LargeMap, Photo, Card, Screen };
    Kind kind;
    std::string label;
};
// The course and the picture of it a path of the menus asks for: "image/piece/crs_logo/<label>.png", "piece/crs_pict/<label>.img",
// "image/gtmode/course/img_<label>.png". None for any other path.
std::optional<CoursePicture> course_picture_of(std::string path);
// That picture of a mod's course: its PNG made the size the page has, else its mod's piece/crs_* file, else (map, logo) drawn
// from its drivers' line. `open`: the course has no lap. None without any.
std::optional<gt3r::Tex1::Image> mod_course_picture(const ModCourseMenu& menu, bool open, const CoursePicture& what, const CourseFileReader& read);
// The length of the course's driving line (crs/<label>.ad), meters; 0 without one.
float mod_course_line_length(const std::string& label, bool open, const CourseFileReader& read);

} // namespace gt4r::db
