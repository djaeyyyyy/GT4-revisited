#include "gt4r/formats/course/course_recipe.h"

#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/course_glb.h"
#include "gt4r/formats/course/runway.h"

#include "disc/volume.h"

#include <algorithm>
#include <cstring>

namespace gt4r::course {

namespace {

using gt3r::course::CoursePartRole;

constexpr u16 kWetFlag = 0x02; // RNW4 triangle +0x07 bit 1 (docs/formats/course.md "Road: RNW4")

// The Env0 bytes of the wet settings (env0_with_wet_settings).
constexpr u32 kWetFlags = 0x30000;
constexpr std::pair<size_t, size_t> kWetRanges[] = {{0x624, 0x668}, {0x914, 0x920}, {0xC10, 0xC58}, {0xE60, 0xE80}};

bool has_magic_glb(ByteSpan d) { return d.size() >= 4 && std::memcmp(d.data(), "glTF", 4) == 0; }

// A course file's sections in the file's order, and its table's slot count.
struct Sections {
    int slots = kSlotCount;
    std::vector<std::pair<int, Bytes>> list;

    Bytes* find(int slot) {
        for (auto& [s, b] : list)
            if (s == slot) return &b;
        return nullptr;
    }
    // `bytes` in `slot`: in place, else after the others; empty: the slot taken out.
    void set(int slot, ByteSpan bytes) {
        Bytes* at = find(slot);
        if (bytes.empty()) {
            std::erase_if(list, [slot](const auto& e) { return e.first == slot; });
        } else if (at) {
            at->assign(bytes.begin(), bytes.end());
        } else {
            list.emplace_back(slot, Bytes(bytes.begin(), bytes.end()));
        }
    }
};

Sections sections_of(ByteSpan data) {
    const CourseFile f = CourseFile::parse(data);
    Sections out;
    out.slots = rd32(data, 4) == 48 * 4 ? 48 : kSlotCount;
    std::vector<Section> order = f.sections();
    std::sort(order.begin(), order.end(), [](const Section& a, const Section& b) { return a.offset < b.offset; });
    for (const Section& s : order) {
        const ByteSpan b = data.subspan(s.offset, s.size);
        out.list.emplace_back(s.slot, Bytes(b.begin(), b.end()));
    }
    return out;
}

// The pieces a recipe reads, with its errors' wording.
struct Reader {
    const RecipeSources& sources;

    // A course file of a course label or of a file of the mod (a course file, or a course .glb as course-import reads it).
    Bytes course(const std::string& value, const std::string& what) const {
        std::optional<Bytes> data;
        if (gt3r::course::recipe_value_is_file(value)) {
            data = sources.file ? sources.file(value) : std::nullopt;
            if (!data) throw FormatError(what + ": the mod has no file " + value);
            if (has_magic_glb(*data)) try { // (its AI lines go into the drivers' file beside it: drivers())
                    const std::optional<Bytes> beside = sources.file(value + ".ad");
                    data = import_course_glb_files(*data, beside ? std::optional<ByteSpan>(*beside) : std::nullopt).course;
                } catch (const std::exception& e) {
                    throw FormatError(what + ": " + value + " (" + e.what() + ")");
                }
        } else {
            data = sources.course ? sources.course(value) : std::nullopt;
            if (!data) throw FormatError(what + ": there is no course '" + value + "'");
        }
        if (!CourseFile::looks_like_course(*data)) throw FormatError(what + ": " + value + " is not a course file or a course .glb");
        return std::move(*data);
    }
    // The drivers' file that goes with a course label or a file of the mod.
    std::optional<Bytes> drivers(const std::string& value) const {
        if (gt3r::course::recipe_value_is_file(value)) {
            std::optional<Bytes> beside = sources.file ? sources.file(value + ".ad") : std::nullopt;
            // (a course .glb: its own drivers' file, else the one beside it, with its layout's AI lines)
            if (const std::optional<Bytes> data = sources.file ? sources.file(value) : std::nullopt; data && has_magic_glb(*data)) try {
                    return import_course_glb_files(*data, beside ? std::optional<ByteSpan>(*beside) : std::nullopt).drivers;
                } catch (const std::exception& e) {
                    throw FormatError("road: " + value + " (" + e.what() + ")");
                }
            return beside;
        }
        return sources.drivers ? sources.drivers(value) : std::nullopt;
    }
};

std::string own_path(const std::string& label) { return "files/crs/" + label; }

// The start's value and whether it is the mod's own file; checks the base against the mod's own file.
std::pair<std::string, bool> start_of(const gt3r::IniDocument& ini, const std::string& label, const RecipeSources& sources) {
    const std::optional<std::string> base = ini.get("course", "base");
    const bool own = sources.file && sources.file(own_path(label)).has_value();
    if (base) {
        if (base->empty()) throw FormatError("base is empty");
        if (own) throw FormatError("base is " + *base + " and the mod has a course file of its own (" + own_path(label) + "): keep one");
        return {*base, false};
    }
    if (!own) throw FormatError("no base and no course file: name a course with base = <label>, or put one at " + own_path(label));
    return {own_path(label), true};
}

std::string part_names() {
    std::string names;
    for (const CoursePartRole& r : gt4_course_part_roles()) names += std::string(names.empty() ? "" : ", ") + r.name;
    return names;
}

} // namespace

const std::vector<CoursePartRole>& gt4_course_part_roles() {
    static const std::vector<CoursePartRole> roles = {
        {"scenery", {1, 2, 3, 4, 7, 8, 29, 37, 43}},
        {"reflection_scenery", {5, 6}},
        {"road_reflection", {9, 10, 13, 14, 50}},
        {"after_cars", {17, 18, 19, 20}},
        {"sky", {21, 23, 24}},
        {"backdrop", {22}},
        {"smoke", {26, 42}},
        {"road", {27, 33, 44, 45, 46, 47, 48, 49, 51, 52, 53, 55}},
        {"billboards", {30}},
        {"environment", {32}},
        {"ambience", {35}},
        {"effects", {38, 39, 40}},
    };
    return roles;
}

const CoursePartRole* gt4_course_part_role(std::string_view name) {
    for (const CoursePartRole& r : gt4_course_part_roles())
        if (name == r.name) return &r;
    return nullptr;
}

Bytes rnw4_with_wet_road(ByteSpan rnw4, bool wet) {
    gt3r::course::RoadMesh road = rnw4_road_mesh(rnw4);
    for (gt3r::course::RoadMesh::Triangle& t : road.triangles) t.flags = wet ? u16(t.flags | kWetFlag) : u16(t.flags & ~kWetFlag);
    return rnw4_with_road_mesh(rnw4, road);
}

Bytes env0_with_wet_settings(ByteSpan env0, ByteSpan like) {
    for (ByteSpan e : {env0, like})
        if (e.size() < kWetRanges[3].second || std::memcmp(e.data(), "Env0", 4) != 0) throw FormatError("not an Env0 block");
    Bytes out(env0.begin(), env0.end());
    gt3r::wr32(out, 0x10, (rd32(env0, 0x10) & ~kWetFlags) | (rd32(like, 0x10) & kWetFlags));
    for (auto [from, to] : kWetRanges) std::copy(like.begin() + long(from), like.begin() + long(to), out.begin() + long(from));
    return out;
}

std::optional<u8> mod_course_surface(const gt3r::IniDocument& ini, std::optional<u8> base) {
    const gt3r::course::CourseConditions c = gt3r::course::course_conditions(ini);
    std::optional<u8> own;
    if (const std::optional<std::string> s = ini.get("course", "surface")) {
        const std::string v = gt3r::to_lower(*s);
        if (v == "tarmac") own = 0;
        else if (v == "dirt") own = 2;
        else if (v == "snow") own = 3;
        else throw FormatError("surface is tarmac, dirt or snow, not '" + *s + "'");
    }
    const u8 ground = own ? *own : base.value_or(0);
    if (c.wet && *c.wet) {
        if (ground >= 2)
            throw FormatError((own ? "surface = " + *ini.get("course", "surface") : std::string(ground == 2 ? "a dirt" : "a snow") + " base") +
                              " and road = wet: a course is one or the other");
        return u8(1);
    }
    if (c.wet) return ground == 1 ? u8(0) : ground; // road = dry
    return own;
}

Bytes build_course_recipe(const gt3r::IniDocument& ini, const std::string& label, const RecipeSources& sources) {
    const Reader read{sources};
    const auto [start, own] = start_of(ini, label, sources);
    Sections s = sections_of(read.course(start, own ? "course file" : "base"));
    const gt3r::IniDocument::Section* parts = ini.find("parts");
    const gt3r::course::CourseConditions c = gt3r::course::course_conditions(ini);
    if (s.slots != kSlotCount && ((parts && !parts->entries.empty()) || c.wet || !c.like.empty()))
        throw FormatError(start + " is a Prologue course (a table of 48 slots): it takes no parts or conditions");

    // The parts, in the order given.
    if (parts)
        for (const auto& [key, value] : parts->entries) {
            const CoursePartRole* role = gt4_course_part_role(key);
            if (!role) throw FormatError("[parts] has no part '" + key + "' (" + part_names() + ")");
            if (value.empty()) throw FormatError("[parts] " + key + " is empty");
            const std::string what = "[parts] " + key;
            const Bytes data = read.course(value, what);
            if (rd32(data, 4) != kSlotCount * 4) throw FormatError(what + ": " + value + " is a Prologue course (a table of 48 slots)");
            const CourseFile from = CourseFile::parse(data);
            for (int slot : role->slots) s.set(slot, from.section(data, slot));
        }

    // The conditions.
    if (c.wet) {
        Bytes* road = s.find(kSlotRunway);
        if (!road || !Runway::is_runway(*road)) throw FormatError("[conditions] road: the course has no road (slot 55)");
        *road = rnw4_with_wet_road(*road, *c.wet);
    }
    if (!c.like.empty()) {
        const Bytes like = read.course(c.like, "[conditions] like");
        const ByteSpan env = rd32(like, 4) == kSlotCount * 4 ? CourseFile::parse(like).section(like, kSlotEnv) : ByteSpan{};
        Bytes* own_env = s.find(kSlotEnv);
        if (!own_env || env.empty()) throw FormatError("[conditions] like: a course without an environment block (slot 32)");
        *own_env = env0_with_wet_settings(*own_env, env);
    }
    if (s.list.empty() || s.list.front().first != kSlotWorld) throw FormatError("the course has no scenery (slot 1)");
    return write_course_file(s.list, s.slots);
}

std::optional<Bytes> build_course_recipe_drivers(const gt3r::IniDocument& ini, const std::string& label, const RecipeSources& sources) {
    const Reader read{sources};
    const auto [start, own] = start_of(ini, label, sources);
    std::string from = start;
    if (const gt3r::IniDocument::Section* parts = ini.find("parts"))
        for (const auto& [key, value] : parts->entries) {
            if (!gt4_course_part_role(key)) throw FormatError("[parts] has no part '" + key + "' (" + part_names() + ")");
            if (key == kDriversPart) {
                if (value.empty()) throw FormatError("[parts] " + key + " is empty");
                from = value;
            }
        }
    if (from == start && own) return sources.file ? sources.file(own_path(label) + ".ad") : std::nullopt;
    return read.drivers(from);
}

gt3r::Vfs::CourseRecipes mod_course_recipes(const gt3r::Volume* disc) {
    gt3r::Vfs::CourseRecipes r;
    r.paths = [disc](const std::string& label) {
        if (disc && disc->find("crs/" + label)) return std::vector<std::string>{};
        return std::vector<std::string>{"crs/" + label, "crs/" + label + ".ad"};
    };
    r.build = [](const gt3r::IniDocument& ini, const std::string& label, const std::string& path, const std::string& root,
                 const gt3r::Vfs::CourseRecipes::Reader& read) -> Bytes {
        thread_local int depth = 0;
        if (depth >= 8) throw FormatError("recipes name each other in a loop");
        struct Nest {
            Nest() { ++depth; }
            ~Nest() { --depth; }
        } nest;
        RecipeSources s;
        s.course = [&](const std::string& l) {
            if (l == label) throw FormatError("a recipe cannot take parts of its own course (" + l + ")");
            return read("crs/" + l);
        };
        s.drivers = [&](const std::string& l) { return read("crs/" + l + ".ad"); };
        s.file = [&](const std::string& p) { return gt3r::read_mod_folder_file(root, p); };
        if (path.ends_with(".ad")) return build_course_recipe_drivers(ini, label, s).value_or(Bytes{});
        return build_course_recipe(ini, label, s);
    };
    return r;
}

} // namespace gt4r::course
