#include "gt4r/sim/record_image.h"

#include "gt4r/sim/car_layout.h"
#include "sim/exact/car_fields.h"

#include <cstring>
#include <type_traits>

namespace gt4r::sim {

// The online public test's own member: the value its steering follower follows from (F + 0x690, no place in retail's record).
constexpr layout::Place kFollowValue{layout::Block::Car, layout::kState + 0x690};

void load_car_record(Record& r, std::span<const gt3r::u8> car) {
    auto put = [&](const layout::Place& place, auto& m) {
        using T = std::remove_cvref_t<decltype(m)>;
        constexpr size_t size = std::is_same_v<T, gt3r::ee::F> ? 4 : sizeof(T);
        if (!place || place.block != layout::Block::Car || place.offset + size > car.size()) return;
        std::memcpy(&m, car.data() + place.offset, size);
    };
    gt3r::sim::exact::fields(r.car, [&](const char*, int, u32 off, auto& m) { put(layout::place(off), m); });
    extra_fields(r.x, [&](const char*, int, layout::Block b, u32 off, auto& m) { put({b, off}, m); });
    if (r.online_test) put(kFollowValue, r.x.input.follow_value);
}

void store_car_record(const Record& r, std::span<gt3r::u8> car) {
    Record copy = r; // (the field walkers take their records by reference)
    auto get = [&](const layout::Place& place, auto& m) {
        using T = std::remove_cvref_t<decltype(m)>;
        constexpr size_t size = std::is_same_v<T, gt3r::ee::F> ? 4 : sizeof(T);
        if (!place || place.block != layout::Block::Car || place.offset + size > car.size()) return;
        std::memcpy(car.data() + place.offset, &m, size);
    };
    gt3r::sim::exact::fields(copy.car, [&](const char*, int, u32 off, auto& m) { get(layout::place(off), m); });
    extra_fields(copy.x, [&](const char*, int, layout::Block b, u32 off, auto& m) { get({b, off}, m); });
    if (r.online_test) get(kFollowValue, copy.x.input.follow_value);
}

} // namespace gt4r::sim
