#pragma once

// Course recipes (docs/formats/course.md "Course recipes"; docs/PLAYING.md "Mod courses"): a mod course's INI naming
// the course it starts from (`[course] base`: a course's label, or a file of the mod), the parts taken from other
// courses or files (`[parts]`) and the conditions (`[conditions]`: a wet or dry road, with the wet settings of a course
// named by `like`). The keys are the shared engine's (its formats/course/course_recipe.h); the parts are this game's
// slots. The result is a course file like the disc's and its drivers' file (crs/<label>.ad): the game builds them when
// a race reads them (App::open_disc hands the Vfs build_mod_course_file), and `gt4tool course-recipe` writes them.
//
// A part is a group of sections that only work together (a model and its visibility lists; the road and what is laid
// out along it): CoursePartRole. Sections the recipe does not name stay the start's, byte for byte, in the start's
// order, so a recipe that only names its base gives that course's files unchanged.

#include "gt4r/base/types.h"

#include "base/config.h"
#include "formats/course/course_recipe.h"
#include "vfs/vfs.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace gt4r::course {

// The parts of a course and their slots (docs/formats/course.md "Container"): scenery (1-4, 7, 8, 29, 37, 43), reflection_scenery (5, 6),
// road_reflection (9, 10, 13, 14, 50), after_cars (17-20), sky (21, 23, 24), backdrop (22), smoke (26, 42), road (27, 33,
// 44-49, 51-53, 55 and the drivers' file crs/<label>.ad), billboards (30), environment (32), ambience (35), effects
// (38-40). The keys GT3 Revisited's recipes share mean the same part.
const std::vector<gt3r::course::CoursePartRole>& gt4_course_part_roles();
const gt3r::course::CoursePartRole* gt4_course_part_role(std::string_view name);
// The part whose source the drivers' file follows.
inline constexpr const char* kDriversPart = "road";

// Where a recipe's pieces come from.
struct RecipeSources {
    // A course's file by its label (crs/<label>); nullopt when there is none.
    std::function<std::optional<Bytes>(const std::string& label)> course;
    // A course's drivers' file by its label (crs/<label>.ad); nullopt when there is none.
    std::function<std::optional<Bytes>(const std::string& label)> drivers;
    // A file of the mod by its path from the mod's folder ("parts/sky.glb"); nullopt when there is none.
    std::function<std::optional<Bytes>(const std::string& path)> file;
};

// The course file of recipe `ini` for the mod course `label`: the start (`base`, else the mod's own course file at
// files/crs/<label>), each part's slots replaced by its source's (absent where the source has none), then the
// conditions: road = wet / dry sets / clears the wet flag (bit 1 of +0x07) of every road triangle (RNW4, slot 55), and
// `like` copies its course's wet settings into Env0 (env0_with_wet_settings). A file value is a course file or a course
// .glb (gt4tool course-glb's: the sections it carries, its road layer's surfaces written back). A Prologue course (48
// slots) can be a base alone. Throws FormatError naming what is wrong.
Bytes build_course_recipe(const gt3r::IniDocument& ini, const std::string& label, const RecipeSources& sources);
// Its drivers' file: the one of the source of its road (the base's, a [parts] road's; a file's: the mod's file of the
// same path with ".ad" added; the mod's own: files/crs/<label>.ad); nullopt when that source has none. Throws
// FormatError as build_course_recipe does for the recipe's start and road part.
std::optional<Bytes> build_course_recipe_drivers(const gt3r::IniDocument& ini, const std::string& label, const RecipeSources& sources);

// The Vfs's serving of the mods' recipes (gt3r::Vfs::set_course_recipes): crs/<label> (build_course_recipe) and
// crs/<label>.ad (build_course_recipe_drivers; a recipe whose road's source has none serves an empty file, which reads
// as no drivers' file), the game's files read through the Vfs (recipes too, but not
// ones that name each other in a loop), the mod's own from its folder. A recipe whose label is a course of `disc` is not
// served (the database leaves it out too: db::SpecDb::mod_courses).
gt3r::Vfs::CourseRecipes mod_course_recipes(const gt3r::Volume* disc);

// An RNW4 road with every triangle's wet flag (bit 1 of +0x07) set (`wet`) or cleared, every other byte as it was.
Bytes rnw4_with_wet_road(ByteSpan rnw4, bool wet);
// An Env0 block (slot 32) with the wet settings of `like` (another course's Env0), every other byte as it was: +0x10
// bits 16 and 17 (mirrored cars and lamp streaks in the road reflection), the tire smoke of the wet surfaces (kind 5,
// +0x624..+0x667), the smoke picture's divisors and blend (+0x914..+0x91F), the road reflection's color, pass and fog
// (+0xC10..+0xC57) and its lamp streaks (+0xE60..+0xE7F).
Bytes env0_with_wet_settings(ByteSpan env0, ByteSpan like);

// The surface of a mod course (its COURSE row's +0x10: 0 dry, 1 wet, 2 dirt, 3 snow) from its INI and its base
// course's (`base`): `[course] surface` (tarmac, dirt or snow), else the base's, then `[conditions] road`: wet makes
// tarmac wet, dry makes wet tarmac dry. nullopt when the INI sets neither (a recipe then takes its base's). Throws
// FormatError on another surface, and on dirt or snow with a wet road.
std::optional<u8> mod_course_surface(const gt3r::IniDocument& ini, std::optional<u8> base = std::nullopt);

} // namespace gt4r::course
