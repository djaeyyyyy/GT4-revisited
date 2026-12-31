// The mods' courses (docs/PLAYING.md "Mod courses") on the disc's own course lists, as the scripts that make them are read:
// - CourseData of the Arcade and Gran Turismo mode projects: an ArcadeCourse by the course's label, and Arcade's category
//   lists `real_crslist`, `road_crslist`, `city_crslist`, `dirt_crslist`. Not `all_crslist`, over which the game's completion
//   counts the A-spec points.
// - GTmodeProject::EventData: the pages' lists (RealCircuitList, RoadTrackList, CityCourseList, DirtAndSnowList) of pairs
//   [course, its reverse], and CourseEvents, what may be done on a course: a disc course's of the same page.
// - GTmodeProject::PresentTimeData: a course with a week (`[menu] week`) is opened as the disc's are, with the map's notice.
// A course "r_<label>" of a mod is <label>'s reverse, as the disc's.

#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/runtime_internal.h"

#include "base/config.h"

#include <algorithm>

namespace gt4r::menu {

using script::Module;
using script::Value;
using Course = db::SpecDb::ModCourse;
using Category = db::ModCourseMenu::Category;

namespace {

struct Place {
    const char *arcade, *page, *notice;
};
Place place_of(Category c) {
    switch (c) {
    case Category::World: return {"real_crslist", "RealCircuitList", "real"};
    case Category::City: return {"city_crslist", "CityCourseList", "city"};
    case Category::Dirt: return {"dirt_crslist", "DirtAndSnowList", "dirt"};
    case Category::Original: break;
    }
    return {"road_crslist", "RoadTrackList", "road"};
}

Category category_of(Database& d, const Course& c) {
    if (c.menu.category) return *c.menu.category;
    const ByteSpan row = d.row("COURSE", c.label);
    return row.size() > 0x10 && row[0x10] >= 2 ? Category::Dirt : Category::Original;
}

std::vector<Value>* items_of(const std::shared_ptr<Module>& m, const std::string& name) {
    const auto v = m ? m->find(name) : nullptr;
    return v ? v->value.items() : nullptr;
}

// The entry of a list of arrays whose first item is `name`.
const std::vector<Value>* entry_of(const std::vector<Value>* list, const std::string& name) {
    if (list)
        for (const Value& v : *list)
            if (const std::vector<Value>* e = v.items(); e && !e->empty() && (*e)[0].kind == script::Kind::String && (*e)[0].as_string() == name) return e;
    return nullptr;
}

} // namespace

const Course* mod_course(Database& d, const std::string& label) { return d.db ? d.db->mod_course(label) : nullptr; }

std::string mod_course_mark(const std::string& label) { return "course:" + label; }

bool mod_course_open(Database& d, const GameState& s, const std::string& label) {
    const Course* c = mod_course(d, label);
    if (!c) return false;
    if (const Course* forward = label.starts_with("r_") ? mod_course(d, label.substr(2)) : nullptr) c = forward;
    return c->menu.week <= 0 || s.mod_race_units.count(mod_course_mark(c->label)) != 0;
}

void add_mod_course_texts(Runtime& rt, const Course& c, const std::string& name, const std::string& short_name) {
    for (const char* page : {"CourseName", "CourseNameCaption", "CourseNameTitle"}) rt.add_text(page, c.label, name);
    rt.add_text("CourseNameShort", c.label, short_name);
    // (the course pages' line about the course, a text of the page itself)
    const std::string page = "GTmodeProject::CourseEntryRoot", key = "CRSINFO|" + c.label;
    rt.add_text(page, key, c.menu.description);
    for (const auto& [lang, text] : c.menu.descriptions) rt.add_localized_text(page, key, lang, text);
}

void add_mod_courses_to_lists(GameNatives& n) {
    Database& d = n.db();
    if (!d.db || d.db->prologue() || !d.rt || d.db->mod_courses().empty()) return;
    script::Vm& vm = d.rt->vm();
    std::vector<const Course*> courses;
    for (const Course& c : d.db->mod_courses())
        if (c.id && !(c.label.starts_with("r_") && mod_course(d, c.label.substr(2)))) courses.push_back(&c);
    std::stable_sort(courses.begin(), courses.end(), [](const Course* a, const Course* b) { return gt3r::to_lower(a->name) < gt3r::to_lower(b->name); });

    for (const char* project : {"ArcadeProject", "GTmodeProject"}) {
        const std::string path = std::string(project) + "::CourseData";
        const auto data = vm.lookup(path).as<Module>();
        const Value kind = vm.lookup(path + "::ArcadeCourse");
        // (all_crslist is made last)
        if (!data || kind.is_nil() || !items_of(data, "all_crslist")) continue;
        for (const Course* c : courses) {
            if (data->find(c->label)) continue;
            // (the small .ad first: a course file can have hundreds of megabytes)
            float length = c->menu.length > 0 ? c->menu.length : db::mod_course_line_length(c->label, c->no_lap, d.rt->reader());
            if (length <= 0) length = road_length(*d.rt, c->label);
            const Value args[6] = {Value::string(c->label), Value::number(length), Value::number(c->menu.height),
                                   Value::integer(mod_course(d, "r_" + c->label) != nullptr), Value::integer(1), Value::integer(1)};
            const Value course = vm.call(kind, args);
            data->define(c->label, course);
            if (std::vector<Value>* list = items_of(data, place_of(category_of(d, *c)).arcade)) list->push_back(course);
        }
    }

    const auto events = vm.lookup("GTmodeProject::EventData").as<Module>();
    std::vector<Value>* doings = items_of(events, "CourseEvents");
    for (const Course* c : courses) {
        std::vector<Value>* page = items_of(events, place_of(category_of(d, *c)).page);
        if (!page || !doings || entry_of(page, c->label)) continue;
        std::vector<Value> doing;
        for (size_t i = 0; i < page->size() && doing.empty(); ++i)
            if (const std::vector<Value>* pair = (*page)[i].items(); pair && !pair->empty())
                if (const std::vector<Value>* e = entry_of(doings, (*pair)[0].to_string())) doing = *e;
        const bool reverse = mod_course(d, "r_" + c->label) != nullptr;
        page->push_back(Value::array({Value::string(c->label), reverse ? Value::string("r_" + c->label) : Value{}}));
        if (doing.empty()) continue;
        for (const std::string& label : {c->label, "r_" + c->label}) {
            if (label != c->label && !reverse) break;
            doing[0] = Value::string(label);
            doings->push_back(Value::array(doing));
        }
    }

    const auto presents = vm.lookup("GTmodeProject::PresentTimeData").as<Module>();
    std::vector<Value>*condition = items_of(presents, "condition_carlist"), *detail = items_of(presents, "detail_carlist"), *type = items_of(presents, "type_carlist"),
                       *content = items_of(presents, "content_carlist"), *content2 = items_of(presents, "content2_carlist");
    if (!condition || !detail || !type || !content || !content2 || content2->size() != condition->size()) return;
    if (!n.mod_time_presents.empty() && condition->size() == n.disc_time_presents + n.mod_time_presents.size()) return; // (on them already)
    n.disc_time_presents = condition->size(), n.mod_time_presents.clear();
    for (const Course* c : courses) {
        if (c->menu.week <= 0) continue;
        condition->push_back(Value::string("weeks")), detail->push_back(Value::string(std::to_string(c->menu.week))), type->push_back(Value::string("course"));
        content->push_back(Value::string(c->label)), content2->push_back(Value::string(place_of(category_of(d, *c)).notice));
        n.mod_time_presents.push_back(mod_course_mark(c->label));
    }
    for (const char* count : {"condition_carnum", "detail_carnum", "type_carnum", "content_carnum", "content2_carnum"})
        if (const auto v = presents->find(count)) v->value = Value::integer(s32(condition->size()));
}

} // namespace gt4r::menu
