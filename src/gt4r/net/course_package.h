#pragma once

#include "game/course_package.h"

namespace gt4r::db { class SpecDb; }

namespace gt4r::net {

// The GT4 side of the shared lobby's course packages (including the road's .ad file).
const gt3r::game::CourseFormat& gt4_course_format();

// An active recipe has a COURSE row too. Check it before treating an existing label as a disc course.
gt3r::game::CourseLibrary::Kind course_kind(db::SpecDb& db, const gt3r::Vfs& vfs, const std::string& label);

} // namespace gt4r::net
