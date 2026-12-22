// gt4tool course-glb / course-import: a course file as a .glb and back (src/gt4r/formats/course/course_glb.h,
// docs/formats/course.md "The course as a .glb").
//
//   gt4tool course-glb <disc> <course> <out.glb> [nomodels] [notextures]   the course `crs/<course>` and its drivers'
//                                                                            file `crs/<course>.ad` as a .glb
//   gt4tool course-import <course.glb> <out>                                the course file the .glb holds, its road
//                                                                            and layout layers in it, and its drivers'
//                                                                            file as <out>.ad
//   gt4tool course-recipe <disc> <mod>/courses/<label>.ini <out>             the course file a recipe makes, and its
//                                                                            drivers' file as <out>.ad (course_recipe.h)

#include "gt4r/disc/disc.h"
#include "gt4r/formats/course/course_glb.h"
#include "gt4r/formats/course/course_recipe.h"

#include "base/config.h"
#include "vfs/vfs.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace gt4r::tool {

namespace {

bool save(const std::string& path, const Bytes& data) {
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    return bool(f);
}

} // namespace

int cmd_course_glb(Disc& disc, const std::vector<std::string>& a) {
    const std::string path = a[0].find('/') == std::string::npos ? "crs/" + a[0] : a[0];
    const gt3r::Volume::Entry* e = disc.volume().find(path);
    if (!e) {
        std::fprintf(stderr, "error: no such course: %s\n", path.c_str());
        return 1;
    }
    course::CourseGlbOptions o;
    for (size_t i = 2; i < a.size(); ++i) {
        if (a[i] == "nomodels") o.models = false;
        else if (a[i] == "notextures") o.textures = false;
        else return std::fprintf(stderr, "error: unknown option %s\n", a[i].c_str()), 1;
    }
    Bytes ad;
    if (const gt3r::Volume::Entry* f = disc.volume().find(path + ".ad")) ad = disc.volume().read(*f);
    o.drivers = ad;
    const Bytes glb = course::export_course_glb(disc.volume().read(*e), path.substr(path.rfind('/') + 1), o);
    if (!save(a[1], glb)) return std::fprintf(stderr, "error: cannot write %s\n", a[1].c_str()), 1;
    std::printf("%s: %zu bytes\n", a[1].c_str(), glb.size());
    return 0;
}

int cmd_course_recipe(Disc& disc, const std::vector<std::string>& a) {
    const std::string ini_path = a[0];
    const std::optional<gt3r::IniDocument> ini = gt3r::course::load_course_ini(ini_path);
    if (!ini) return std::fprintf(stderr, "error: cannot read %s\n", ini_path.c_str()), 1;
    // The label is the INI's name; the mod's folder holds courses/.
    const std::string generic = gt3r::normalize_vfs_path(ini_path);
    const size_t slash = generic.find_last_of('/');
    std::string label = generic.substr(slash == std::string::npos ? 0 : slash + 1);
    if (label.size() > 4 && label.ends_with(".ini")) label.resize(label.size() - 4);
    const std::string folder = slash == std::string::npos ? "." : generic.substr(0, slash);
    const size_t up = folder.find_last_of('/');
    const std::string root = up == std::string::npos ? "." : folder.substr(0, up);
    gt3r::Volume& vol = disc.volume();
    const auto read = [&vol](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = vol.find(path);
        return e ? std::optional<Bytes>(vol.read(*e)) : std::nullopt;
    };
    course::RecipeSources s;
    s.course = [&](const std::string& l) { return read("crs/" + l); };
    s.drivers = [&](const std::string& l) { return read("crs/" + l + ".ad"); };
    s.file = [&](const std::string& p) { return gt3r::read_mod_folder_file(root, p); };
    try {
        const Bytes out = course::build_course_recipe(*ini, label, s);
        if (!save(a[1], out)) return std::fprintf(stderr, "error: cannot write %s\n", a[1].c_str()), 1;
        std::printf("%s: %zu bytes\n", a[1].c_str(), out.size());
        if (const std::optional<Bytes> ad = course::build_course_recipe_drivers(*ini, label, s)) {
            if (!save(a[1] + ".ad", *ad)) return std::fprintf(stderr, "error: cannot write %s.ad\n", a[1].c_str()), 1;
            std::printf("%s.ad: %zu bytes\n", a[1].c_str(), ad->size());
        } else {
            std::printf("(no drivers' file: the road's source has none)\n");
        }
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s: %s\n", ini_path.c_str(), e.what());
        return 1;
    }
}

// The commands that take no disc; -1 when the arguments are none of them.
int course_main(int argc, char** argv) {
    if (argc < 2 || std::strcmp(argv[1], "course-import") != 0) return -1;
    if (argc != 4) {
        std::fprintf(stderr, "usage: gt4tool course-import <course.glb> <out>\n");
        return 2;
    }
    try {
        std::ifstream f(argv[2], std::ios::binary);
        if (!f) return std::fprintf(stderr, "error: cannot read %s\n", argv[2]), 1;
        const Bytes glb((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        const course::CourseGlbFiles out = course::import_course_glb_files(glb);
        if (!save(argv[3], out.course)) return std::fprintf(stderr, "error: cannot write %s\n", argv[3]), 1;
        std::printf("%s: %zu bytes\n", argv[3], out.course.size());
        if (out.drivers) {
            const std::string ad = std::string(argv[3]) + ".ad";
            if (!save(ad, *out.drivers)) return std::fprintf(stderr, "error: cannot write %s\n", ad.c_str()), 1;
            std::printf("%s: %zu bytes\n", ad.c_str(), out.drivers->size());
        }
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}

} // namespace gt4r::tool
