#include "gt4r/formats/db/mod_equipment.h"

#include "gt4r/formats/db/shop_parts.h"
#include "gt4r/formats/db/car_parts.h"
#include "base/config.h"

#include <algorithm>
#include <charconv>
#include <cstring>

namespace gt4r::db {
namespace {

using Upgrade = ModCarDef::Upgrade;

std::set<Upgrade> expand(std::string_view word, bool stock) {
    std::set<Upgrade> result;
    const auto match = [&](const TunePart& part) {
        const std::string_view name(part.item);
        if (word == name) result.emplace(part.type, part.category);
        if (stock && word.ends_with("_stock") && word.substr(0, word.size() - 6) == name.substr(0, name.find('_')))
            result.emplace(part.type, -1);
        if (stock || !word.ends_with('*') || word.find('_') == std::string_view::npos) return;
        const auto prefix = word.substr(0, word.size() - 1);
        // tir_s* is the Sports grades only. Do not include snow or GT3's tire aliases.
        if (name.starts_with(prefix) && (prefix.ends_with('_') ||
            (prefix.starts_with("tir_") && name.size() == prefix.size() + 1 && name.back() >= '0' && name.back() <= '9')))
            result.emplace(part.type, part.category);
    };
    for (auto& item : kTuneParts) match(item);
    for (auto& item : kShopExtras) match(item);
    return result;
}

} // namespace

bool read_part_option(ModCarDef::Parts& parts, bool price, const std::string& key, const std::string& value,
                      std::vector<std::string>& warnings) {
    if (price) {
        const auto targets = expand(key, false);
        u32 credits = 0;
        const auto end = value.data() + value.size();
        const auto parsed = std::from_chars(value.data(), end, credits);
        if (targets.empty() || parsed.ec != std::errc{} || parsed.ptr != end) {
            warnings.push_back("[parts.prices] invalid part or price: " + key + " = " + value);
            return true;
        }
        for (const auto& target : targets) {
            const auto& type = kTypes[target.first];
            if (type.price_at < 0 || credits > (type.price_bytes == 2 ? 65535u : 99999999u))
                warnings.push_back("[parts.prices] price out of range for " + key);
            else parts.prices[target] = credits;
        }
        return true;
    }
    if (key == "donor") {
        parts.donor = gt3r::to_lower(value);
        return true;
    }
    const bool stock = key == "stock";
    if (!stock && key != "shop" && key != "not_sold") return false;
    bool recognized = false, all = false;
    std::set<Upgrade> selected;
    std::string list = gt3r::to_lower(value);
    std::replace_if(list.begin(), list.end(), [](char c) { return c == ' ' || c == '\t'; }, ',');
    for (auto word : gt3r::split(list, ',')) {
        if (word.empty()) continue;
        if (key == "shop" && (word == "all" || word == "none")) {
            recognized = true;
            all |= word == "all";
            continue;
        }
        const auto items = expand(word, stock);
        if (items.empty()) warnings.push_back("[parts] unknown part " + std::string(word));
        for (const auto& [type, category] : items) {
            recognized = true;
            if (!stock) selected.emplace(type, category);
            else if (type > 26) warnings.push_back("[parts] no factory slot for " + std::string(word));
            else parts.stock[type] = category;
        }
    }
    // A typo alone must not empty the entire shop.
    if (key == "shop" && recognized) {
        parts.inherit = all;
        parts.shop = std::move(selected);
    } else if (key == "not_sold") parts.excluded.insert(selected.begin(), selected.end());
    return true;
}

std::vector<CarFit> car_fits(SpecDb& db, u32 car) {
    const auto file = db.car_file(car);
    if (!file || file->size() < 8) return {};
    u64 count = 0;
    std::memcpy(&count, file->data(), 8);
    if (count > (file->size() - 8) / 16) return {};
    static_assert(sizeof(CarFit) == 16);
    std::vector<CarFit> result(size_t(count), CarFit{});
    if (count) std::memcpy(result.data(), file->data() + 8, result.size() * 16);
    return result;
}

void borrow_upgrades(SpecDb& db, const ModCarDef::Parts& parts, std::vector<CarFit>& fits, ModCarStatus& st) {
    if (parts.donor.empty()) return;
    const auto* cars = db.labels("GENERIC_CAR");
    const auto id = cars ? cars->id(parts.donor) : std::nullopt;
    const auto offered = id && *id < 0x40000000u ? car_fits(db, *id) : std::vector<CarFit>{};
    if (offered.empty()) {
        st.warnings.push_back("[parts] missing donor " + parts.donor);
        return;
    }
    std::set<Upgrade> present;
    for (const auto& f : fits) present.insert(f.key());
    for (const auto& fit : offered) {
        const auto [type, category] = fit.key();
        if (type == 25 || category == 0 || present.contains(fit.key())) continue;
        const auto choice = parts.stock.find(type);
        if ((choice == parts.stock.end() || choice->second != category) &&
            (!parts.shop.contains(fit.key()) || parts.excluded.contains(fit.key()))) continue;
        fits.push_back(fit);
        present.insert(fit.key());
    }
}

void apply_equipment(const ModCarDef::Parts& parts, std::vector<CarFit>& fits, std::vector<FactorySet>& sets, ModCarStatus& st) {
    if (parts.stock.empty() && parts.inherit && parts.shop.empty() && parts.excluded.empty() && parts.donor.empty()) return;
    const auto find = [&](int type, int category) -> std::optional<u64> {
        for (const auto& f : fits)
            if (f.type() == type && f.rest[0] == category) return f.code;
        return std::nullopt;
    };
    int weight_stage = 0;
    for (const auto& [type, category] : parts.stock) {
        if (category < 0) continue; // the donor's standard equipment
        if (type == 13 && parts.stock.contains(14) && parts.stock.at(14) > 0 && find(14, parts.stock.at(14))) {
            st.warnings.emplace_back("[parts] conflicting NA and turbo upgrades, using turbo");
            continue;
        }
        const auto front = find(type, category);
        const auto rear = type == 25 ? find(26, category) : std::nullopt;
        if (!front || (type == 25 && !rear)) {
            st.warnings.push_back(std::string("[parts] unavailable ") + part_table_name(u32(type)) + " category " + std::to_string(category));
            continue;
        }
        if (type == 8) weight_stage = category;
        for (auto& set : sets) {
            if (type == 25 && (set.label == "df_pt_d_" + st.donor || set.label == "df_pt_s_" + st.donor)) continue;
            std::memcpy(set.row.data() + 8 * (type - 1), &*front, 8);
            if (rear) std::memcpy(set.row.data() + 8 * 25, &*rear, 8);
        }
    }
    std::erase_if(fits, [&](const CarFit& f) {
        const auto [type, category] = f.key();
        // Preserve non-shop entries and the stock part, even for shop = none.
        // Tires are different. Category zero is a purchasable N1 compound.
        if (type < 1 || type > 28 || !kTypes[type].categories || (type != 25 && category == 0)) return false;
        if (type == 8 && category < weight_stage) return true;
        return parts.excluded.contains(f.key()) || (!parts.inherit && !parts.shop.contains(f.key()));
    });
}

} // namespace gt4r::db
