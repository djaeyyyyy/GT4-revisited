#pragma once

#include "gt4r/formats/db/mod_cars.h"

namespace gt4r::db {

// The native CARS entry. Keep the seven bytes following the category untouched.
struct CarFit {
    u64 code;
    u8 rest[8];
    int type() const { return int(code >> 32); }
    ModCarDef::Upgrade key() const { return {type() == 26 ? 25 : type(), rest[0]}; }
};

std::vector<CarFit> car_fits(SpecDb& db, u32 car);
struct FactorySet {
    u32 from;
    std::string label;
    Bytes row;
};

bool read_part_option(ModCarDef::Parts& parts, bool price, const std::string& key, const std::string& value,
                      std::vector<std::string>& warnings);
void borrow_upgrades(SpecDb& db, const ModCarDef::Parts& parts, std::vector<CarFit>& fits, ModCarStatus& st);
void apply_equipment(const ModCarDef::Parts& parts, std::vector<CarFit>& fits, std::vector<FactorySet>& sets, ModCarStatus& st);

} // namespace gt4r::db
