#include "gt4r/sim/race_tires.h"
#include "gt4r/formats/db/mod_cars.h"

namespace gt4r::sim {

namespace {

// A mod may leave mandatory course tires out of its shop. Use the native
// dirt or snow DEFAULT_PARTS set only when it supplies a matching pair.
bool surface_tires(db::SpecDb& db, Equipment& eq, int kind) {
    const auto car = db.label_of("GENERIC_CAR", db::part_row_id(eq.part(Equipment::Car)));
    if (!db.mod_cars().def(car)) return false;
    const auto set = (kind == 11 ? "d_" : "s_") + car;
    Equipment candidate = eq;
    for (int axle = 0; axle < 2; ++axle) {
        const auto table = u32(axle == 0 ? db::PartTable::FrontTire : db::PartTable::RearTire);
        const auto row = db.default_part(set, table);
        if (!row) return false;
        candidate.set_part(axle == 0 ? Equipment::FrontTire : Equipment::RearTire, db::part_id(table, *row));
        if (tire_kind(db, candidate, axle) != kind) return false;
    }
    if (candidate.bytes == eq.bytes) return false;
    eq = candidate;
    return true;
}

// Each axle's fitting part of its kind (every axle 11 on a dirt course, 12 on snow); unless `always`, nothing when those
// are the car's own kinds.
bool fit(db::SpecDb& db, const FileReader& read, Equipment& eq, int course_kind, int front, int rear, bool always) {
    const int own[2] = {int(tire_kind(db, eq, 0)), int(tire_kind(db, eq, 1))};
    int kind[2] = {front, rear};
    if (course_kind == 2) kind[0] = kind[1] = 11;
    else if (course_kind == 3) kind[0] = kind[1] = 12;
    if (!always && own[0] == kind[0] && own[1] == kind[1]) return false;
    const std::vector<FittingPart> parts = fitting_parts(read, db, eq.part(Equipment::Car));
    if ((course_kind == 2 || course_kind == 3) && !db.mod_cars().empty() &&
        fitting_part(parts, u32(db::PartTable::FrontTire), u8(kind[0])) == db::kNoPart)
        return surface_tires(db, eq, kind[0]);
    bool changed = false;
    for (int axle = 0; axle < 2; ++axle) {
        const db::PartId id = kind[axle] < 0 || kind[axle] > 12 ? db::kNoPart
                                                                 : fitting_part(parts, u32(axle == 0 ? db::PartTable::FrontTire : db::PartTable::RearTire), u8(kind[axle]));
        const u32 slot = axle == 0 ? Equipment::FrontTire : Equipment::RearTire;
        if (id == db::kNoPart || id == eq.part(slot)) continue;
        eq.set_part(slot, id), changed = true;
    }
    return changed;
}

} // namespace

bool fit_race_tires(db::SpecDb& db, const FileReader& read, Equipment& eq, int course_kind, int chosen) {
    if (chosen >= 0) return fit(db, read, eq, course_kind, chosen, chosen, true);
    return fit(db, read, eq, course_kind, int(tire_kind(db, eq, 0)), int(tire_kind(db, eq, 1)), false);
}

bool fit_race_tires(db::SpecDb& db, const FileReader& read, Equipment& eq, int course_kind, int front, int rear) {
    return fit(db, read, eq, course_kind, front, rear, false);
}

} // namespace gt4r::sim
