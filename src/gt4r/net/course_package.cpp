#include "gt4r/net/course_package.h"

#include "base/sha256.h"
#include "game/data/mod_events.h"
#include "gt4r/formats/course/ai_line.h"
#include "gt4r/formats/course/course_glb.h"
#include "gt4r/formats/course/course_recipe.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/formats/model/mdls.h"

#include <algorithm>
#include <charconv>

namespace gt4r::net {
namespace {

// Mirror read_mod_course_menu, including its older [course] and [pictures] fallbacks.
gt3r::game::CourseMenuField menu_field(std::string_view section, std::string_view key) {
    using Field = gt3r::game::CourseMenuField;
    if (section == "course" || section == "menu") {
        if (key == "category" || key == "short_name" || key == "height") return Field::Text;
        if (key == "description") return Field::Description;
    }
    if (section == "menu") {
        if (key == "length" || key == "week") return Field::Text;
        constexpr std::string_view prefix = "description.";
        if (key.size() == prefix.size() + 2 && gt3r::to_lower(key.substr(0, prefix.size())) == prefix &&
            !gt3r::data::mod_event_language(key.substr(prefix.size())).empty())
            return Field::Description;
    }
    if ((section == "menu" || section == "pictures") &&
        (key == "photo" || key == "thumb" || key == "map" || key == "logo")) return Field::Picture;
    return Field::Unknown;
}

// Convert the mod's source here. A file contributing a single part needs only those
// slots and the container's identifying MDLS tag. The drivers follow the road.
void prepare(gt3r::game::CourseInput& input, const std::string& key, const gt3r::Vfs&, const std::string&) {
    if (gt3r::has_magic(input.course, "glTF")) {
        auto files = course::import_course_glb_files(input.course, input.drivers.empty() ? std::nullopt : std::optional<ByteSpan>(input.drivers));
        input.course = std::move(files.course);
        if (key == "base" || key == course::kDriversPart) input.drivers = std::move(files.drivers).value_or(Bytes{});
    }
    if (!course::CourseFile::looks_like_course(input.course) || rd32(input.course, 4) != 4 * course::kSlotCount)
        throw FormatError("not a GT4 course file");
    const auto cf = course::CourseFile::parse(input.course);
    // Limit the expanded sections before the recipe copies them.
    size_t total = 0;
    for (const auto& section : cf.sections()) {
        total += section.size;
        if (total > input.course.size()) throw FormatError("overlapping course sections");
    }
    if (key == "base") return;
    std::vector<int> slots;
    if (key == "like") slots = {course::kSlotEnv};
    else if (const auto* part = course::gt4_course_part_role(key)) slots = part->slots;
    else throw FormatError("unknown course part");
    std::vector<std::pair<int, Bytes>> sections;
    if (std::find(slots.begin(), slots.end(), course::kSlotWorld) == slots.end())
        sections.emplace_back(course::kSlotWorld, Bytes{'M', 'D', 'L', 'S'});
    for (int slot : slots) {
        const ByteSpan data = cf.section(input.course, slot);
        if (!data.empty()) sections.emplace_back(slot, Bytes(data.begin(), data.end()));
    }
    input.course = course::write_course_file(sections);
}

std::string check(const gt3r::Vfs& vfs, const std::string& label, const gt3r::IniDocument& ini, const gt3r::game::CourseFileReader& file) {
    course::RecipeSources sources;
    sources.course = [&](const std::string& l) { return vfs.read("crs/" + l); };
    sources.drivers = [&](const std::string& l) { return vfs.read("crs/" + l + ".ad"); };
    sources.file = file;
    Bytes data;
    std::optional<Bytes> drivers;
    if (file) {
        course::mod_course_surface(ini);
        if (auto n = ini.get("course", "cars")) {
            int cars = 0;
            const auto [end, ec] = std::from_chars(n->data(), n->data() + n->size(), cars);
            if (ec != std::errc() || end != n->data() + n->size() || cars < 1 || cars > 6) throw FormatError("cars must be 1 to 6");
        }
        data = course::build_course_recipe(ini, label, sources);
        drivers = course::build_course_recipe_drivers(ini, label, sources);
    } else {
        auto mounted = sources.course(label);
        if (!mounted) throw FormatError("missing course file");
        data = std::move(*mounted);
        drivers = sources.drivers(label);
    }
    const auto cf = course::CourseFile::parse(data);
    const ByteSpan road = cf.section(data, course::kSlotRunway);
    if (file) {
        const auto runway = course::Runway::parse(road);
        if (!(runway.length > 0 && runway.length < 1e6f) || runway.grid.empty() || runway.triangles.empty())
            throw FormatError("missing road or grid");
        mdls::read_header(cf.section(data, course::kSlotWorld));
        if (drivers && !drivers->empty()) course::AiData::parse(*drivers);
    }
    return gt3r::sha256_hex(road) + gt3r::sha256_hex(drivers ? ByteSpan(*drivers) : ByteSpan{});
}

} // namespace

const gt3r::game::CourseFormat& gt4_course_format() {
    static const gt3r::game::CourseFormat format{"crs/", true, prepare, check, menu_field};
    return format;
}

gt3r::game::CourseLibrary::Kind course_kind(db::SpecDb& db, const gt3r::Vfs& vfs, const std::string& label) {
    using Kind = gt3r::game::CourseLibrary::Kind;
    for (const auto& m : db.mod_courses())
        if (m.label == label && m.id) return Kind::Mod;
    const auto* labels = db.labels("COURSE");
    if ((labels && labels->id(label)) || vfs.exists("crs/" + label) || vfs.exists("crs/" + label + ".ad")) return Kind::Disc;
    return Kind::Missing;
}

} // namespace gt4r::net
