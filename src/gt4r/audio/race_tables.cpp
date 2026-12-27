#include "gt4r/audio/race_tables.h"

#include "disc/core_image.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <vector>

namespace gt4r::audio {

namespace {

float f32_at(ByteSpan d, size_t o) {
    float f;
    std::memcpy(&f, d.data() + o, 4);
    return f;
}
s16 s16_at(ByteSpan d, size_t o) { return s16(rd16(d, o)); }

// The views' gains: five rows of 24 words in hundredths. The last columns have no sound and hold
// 100 in every row, which is what the table is known by: seven in the retail programs, two in the
// online public test's (its columns 17 to 21 have gains; ours reads none of them), whose table is
// then also the one right after the afterfire's (below).
constexpr size_t kGainRow = 2 * RaceSoundTables::kChannels;

bool find_afterfire(ByteSpan d, size_t gains, RaceSoundTables& t);

bool find_gains(ByteSpan d, RaceSoundTables& t, size_t* where, size_t spare) {
    u8 tail[2 * 7];
    for (size_t i = 0; i < spare; ++i) tail[2 * i] = 100, tail[2 * i + 1] = 0;
    const size_t tail_size = 2 * spare;
    const size_t size = kGainRow * RaceSoundTables::kViews, lead = kGainRow - tail_size;
    const u8* const begin = d.data();
    const u8* const end = begin + d.size();
    for (const u8* p = begin;;) {
        p = std::search(p, end, tail, tail + tail_size);
        if (p == end) return false;
        const size_t at = size_t(p - begin);
        bool ok = at >= lead && (at - lead) % 2 == 0 && at - lead + size <= d.size();
        for (int v = 1; ok && v < RaceSoundTables::kViews; ++v) ok = std::memcmp(p + kGainRow * size_t(v), tail, tail_size) == 0;
        for (size_t k = 0; ok && k < size; k += 2) ok = s16_at(d, at - lead + k) >= 0;
        if (ok && spare < 7) {
            RaceSoundTables probe;
            ok = find_afterfire(d, at - lead, probe);
        }
        if (ok) {
            for (int v = 0; v < RaceSoundTables::kViews; ++v)
                for (int c = 0; c < RaceSoundTables::kChannels; ++c)
                    t.gain[size_t(v)][size_t(c)] = float(s16_at(d, at - lead + kGainRow * size_t(v) + 2 * size_t(c))) * 0.01f;
            if (where) *where = at - lead;
            return true;
        }
        ++p;
    }
}

// Prologue's views' gains (its 0x3B3978 reads them): five rows of sixteen floats, one per
// channel, with 1.0 in the last column of every row, the in-car rush (column 7) only from the
// car's own in-car view, and the turbo's two (columns 2, 3) silent from the other cars' views.
bool find_float_gains(ByteSpan d, RaceSoundTables& t) {
    constexpr size_t kRow = 4 * 16, kSize = kRow * RaceSoundTables::kViews;
    for (size_t at = 0; at + kSize <= d.size(); at += 4) {
        if (f32_at(d, at + 15 * 4) != 1.0f) continue;
        bool ok = true;
        for (size_t k = 0; ok && k < 16 * size_t(RaceSoundTables::kViews); ++k) {
            const float f = f32_at(d, at + 4 * k);
            ok = std::isfinite(f) && f >= 0.0f && f <= 100.0f && (k % 16 != 15 || f == 1.0f);
        }
        for (int v = 1; ok && v < RaceSoundTables::kViews; ++v) ok = f32_at(d, at + kRow * size_t(v) + 7 * 4) == 0.0f;
        for (int v : {1, 3}) ok = ok && f32_at(d, at + kRow * size_t(v) + 2 * 4) == 0.0f && f32_at(d, at + kRow * size_t(v) + 3 * 4) == 0.0f;
        ok = ok && f32_at(d, at + 7 * 4) > 0.0f && f32_at(d, at) > 0.0f;
        if (!ok) continue;
        for (int v = 0; v < RaceSoundTables::kViews; ++v)
            for (int c = 0; c < 16; ++c) t.gain[size_t(v)][size_t(c)] = f32_at(d, at + kRow * size_t(v) + 4 * size_t(c));
        return true;
    }
    return false;
}

// The microphones: for each output mode three pairs of floats (slope, reach). The engine's pair
// is the same in every mode and every reach is the same distance.
// The afterfire's table: right before the views' gains, eight pairs of powers (x 10 PS), each
// pair rising.
bool find_afterfire(ByteSpan d, size_t gains, RaceSoundTables& t) {
    if (gains < t.afterfire.size()) return false;
    const u8* p = d.data() + gains - t.afterfire.size();
    for (size_t k = 0; k < t.afterfire.size(); k += 2)
        if (p[k] == 0 || p[k] >= p[k + 1]) return false;
    std::memcpy(t.afterfire.data(), p, t.afterfire.size());
    return true;
}

bool find_mics(ByteSpan d, RaceSoundTables& t) {
    constexpr size_t kPairs = RaceSoundTables::kMics * RaceSoundTables::kModes, kRow = 8 * RaceSoundTables::kMics;
    const auto slope_ok = [](float f) { return f > 0.001f && f <= 4.0f; };
    const auto reach_ok = [](float f) { return f >= 0.5f && f <= 200.0f; };
    for (size_t at = 0; at + 8 * kPairs <= d.size(); at += 4) {
        if (std::memcmp(d.data() + at, d.data() + at + kRow, 8) != 0 || std::memcmp(d.data() + at, d.data() + at + 2 * kRow, 8) != 0) continue;
        const float slope = f32_at(d, at), reach = f32_at(d, at + 4);
        if (!slope_ok(slope) || !reach_ok(reach)) continue;
        bool ok = true, differ = false;
        for (size_t k = 0; ok && k < kPairs; ++k) {
            const float s = f32_at(d, at + 8 * k);
            ok = slope_ok(s) && std::memcmp(d.data() + at + 8 * k + 4, d.data() + at + 4, 4) == 0;
            differ |= s != slope;
        }
        if (!ok || !differ) continue;
        for (size_t k = 0; k < kPairs; ++k)
            t.mics[k / RaceSoundTables::kMics][k % RaceSoundTables::kMics] = {f32_at(d, at + 8 * k), f32_at(d, at + 8 * k + 4)};
        return true;
    }
    return false;
}

// The block of numbers, right after the tire sounds' curve records (0x28 bytes each, each starting with an input's
// number and three counts of four points): groups of bytes for the gear whine, the road's roar, the wind, the in-car
// rush and the levels. The retail programs' block is 42 bytes; the online public test's 62, each group from a later
// place (two bytes after the whine, one after the roar with the wind and after the rush) and a second wind and rush
// before the levels (ours reads the first).
constexpr size_t kRecord = 0x28;

struct ParamsLayout {
    size_t roar, wind, incar, levels, size;
    size_t wind_share; // the wind group's byte of the slipstream's share, hundredths (0: none, all of it)
};
constexpr ParamsLayout kParamsLayouts[] = {
    {0x06, 0x0E, 0x15, 0x1C, 0x2A, 0}, // the retail programs
    {0x08, 0x10, 0x18, 0x30, 0x3E, 7}, // the online public test's (its 0x212698: 1 - share x the slipstream)
};

bool curve_record(ByteSpan d, size_t at) { return at + kRecord <= d.size() && d[at] <= 1 && d[at + 1] == 4 && d[at + 2] == 4 && d[at + 3] == 4; }

// Spec II's transmission sound (its module's setTransmissionVolume, 0x68C124 in 1.10): for each level in turn it has its
// patch routine write an instruction "addiu $a1, $zero, N" into the program's code (at 0x27EAD8), the instruction made as
// "lui rX, 0x2405; ori $a1, rX, N" and the place as "lui rY, hi; ori $a0, rY, lo" just before the call. The four such writes
// aimed at one place through one routine, in the code's order, are the levels 0 .. 3; N is the column of the views' gains
// the whine then takes.
bool find_transmission(ByteSpan d, RaceSoundTables& t) {
    struct Write {
        u32 place, routine;
        int number;
    };
    std::vector<Write> writes;
    const auto word = [&](size_t o) { return rd32(d, o); };
    for (size_t o = 0; o + 6 * 4 <= d.size(); o += 4) {
        const u32 lui = word(o), ori = word(o + 4);
        if ((lui & 0xFFE0FFFFu) != 0x3C002405u) continue; // lui rX, 0x2405
        const u32 x = (lui >> 16) & 31;
        if ((ori >> 26) != 0x0D || ((ori >> 21) & 31) != x || ((ori >> 16) & 31) != 5) continue; // ori $a1, rX, N
        const u32 hi = word(o + 8), lo = word(o + 12), call = word(o + 16);
        const u32 y = (hi >> 16) & 31;
        if ((hi >> 26) != 0x0F || (lo >> 26) != 0x0D || ((lo >> 21) & 31) != y || ((lo >> 16) & 31) != 4) continue; // $a0
        if ((call >> 26) != 0x03) continue; // jal
        writes.push_back({((hi & 0xFFFFu) << 16) | (lo & 0xFFFFu), call & 0x03FFFFFFu, int(ori & 0xFFFFu)});
    }
    for (size_t i = 0; i + 4 <= writes.size(); ++i) {
        bool same = true;
        for (size_t k = 1; k < 4 && same; ++k) same = writes[i + k].place == writes[i].place && writes[i + k].routine == writes[i].routine;
        if (!same || (i + 4 < writes.size() && writes[i + 4].place == writes[i].place)) continue;
        for (size_t k = 0; k < 4; ++k) t.transmission_columns[k] = writes[i + k].number;
        return true;
    }
    return false;
}

bool find_params(ByteSpan d, RaceSoundTables& t) {
    for (size_t at = 0; at + kRecord <= d.size(); at += 4) {
        if (!curve_record(d, at) || (at >= kRecord && curve_record(d, at - kRecord))) continue;
        size_t n = 0;
        while (curve_record(d, at + kRecord * n)) ++n;
        if (n < 9 || n > 16) continue;
        const size_t b = at + kRecord * n;
        for (const ParamsLayout& l : kParamsLayouts) {
            if (b + l.size > d.size()) continue;
            const u8* p = d.data() + b;
            const u8 *r = p + l.roar, *w = p + l.wind, *i = p + l.incar, *v = p + l.levels;
            // (the wind's and the cabin's speeds and revs rise; the whine's torque is not 0)
            if (p[0x02] == 0 || w[2] >= w[3] || w[4] > w[5] || i[2] >= i[3] || r[3] >= r[4]) continue;
            RaceSoundTables::Params& o = t.params;
            const float kmh10 = 10.0f / 3.6f; // a byte counts 10 km/h
            const float drag = float(w[0]) / 10.0f;
            const auto square = [](float x) { return x * x; };
            o.wind_gain = drag * square(float(w[1]) / 10.0f / 100.0f);
            o.wind_speed_lo = float(w[2]) * kmh10, o.wind_speed_hi = float(w[3]) * kmh10;
            o.wind_rpm_lo = float(w[4]) * 100.0f, o.wind_rpm_hi = float(w[5]) * 100.0f;
            o.wind_max = float(w[6]) / 10.0f;
            t.online_test = l.wind_share != 0;
            o.wind_share = l.wind_share ? float(w[l.wind_share]) / 100.0f : 1.0f;
            o.incar_gain = drag * square(float(i[1]) / 10.0f / 100.0f);
            o.incar_speed_lo = float(i[2]) * kmh10, o.incar_speed_hi = float(i[3]) * kmh10;
            o.incar_pitch_lo = float(i[4]) / 100.0f, o.incar_pitch_hi = float(i[5]) / 100.0f;
            o.incar_max = float(i[6]) / 10.0f;
            o.roar_narrow = float(r[0]) / 100.0f, o.roar_wide = float(r[1]) / 100.0f;
            o.roar_gain = float(r[2]) / 100.0f;
            o.roar_speed_lo = float(r[3]) * kmh10, o.roar_speed_hi = float(r[4]) * kmh10;
            o.roar_pitch_lo = float(r[5]) / 100.0f, o.roar_pitch_hi = float(r[6]) / 100.0f;
            o.roar_max = float(r[7]) / 10.0f;
            o.whine_gain_lo = float(p[0x00]) / 100.0f, o.whine_gain_hi = float(p[0x01]) / 100.0f;
            o.whine_torque = float(p[0x02]) * 9.8f; // kgf m
            o.whine_pitch_lo = float(p[0x04]) / 10.0f;
            o.whine_pitch_rate = (float(p[0x03]) / 10.0f - o.whine_pitch_lo) / 1047.1976f; // (over 10,000 turns a minute)
            o.engine_level = float(v[0]) / 100.0f, o.exhaust_level = float(v[1]) / 100.0f;
            o.turbine_level = float(v[2]) / 100.0f, o.blowoff_scale = float(v[3]) / 10.0f;
            o.clash_scale = float(v[0x0A]) / 100.0f, o.clash_mid = float(v[0x0C]) / 100.0f, o.clash_hard = float(v[0x0D]) / 100.0f;
            return true;
        }
    }
    return false;
}

} // namespace

float RaceSoundTables::afterfire_chance(int kind, bool boosted, float ps) const {
    if (!found_afterfire) return 0;
    const size_t row = 2 * (2 * size_t(std::clamp(kind, 0, 3)) + (boosted ? 1 : 0));
    const float lo = float(afterfire[row]) * 10.0f, hi = float(afterfire[row + 1]) * 10.0f;
    if (ps < lo) return 0;
    if (ps >= hi) return 0.75f;
    return (ps - lo) / (hi - lo) * 0.5f + 0.25f;
}

RaceSoundTables RaceSoundTables::flat() {
    RaceSoundTables t;
    for (auto& row : t.gain) row.fill(1.0f);
    // The two banks at their recorded level with the throttle open (a level of 64).
    t.params.engine_level = t.params.exhaust_level = 64.0f / 127.0f;
    return t;
}

RaceSoundTables RaceSoundTables::find(ByteSpan image) {
    RaceSoundTables t = flat();
    size_t gains = 0;
    t.found_gains = find_gains(image, t, &gains, 7) || find_gains(image, t, &gains, 2);
    t.found_afterfire = t.found_gains && find_afterfire(image, gains, t);
    if (!t.found_gains && find_float_gains(image, t)) t.found_gains = true, t.option_level = false, t.layer_adsr1 = LayerPlayer::kPrologueAdsr1, t.prologue = true;
    t.found_mics = find_mics(image, t);
    t.found_params = find_params(image, t);
    t.found_transmission = find_transmission(image, t);
    return t;
}

RaceSoundTables RaceSoundTables::from_core(ByteSpan core_file) {
    try {
        return from_program(gt3r::CoreImage::decode(core_file).program);
    } catch (const std::exception&) {
        return flat();
    }
}

RaceSoundTables RaceSoundTables::from_program(ByteSpan program) {
    try {
        return find(program);
    } catch (const std::exception&) {
        return flat();
    }
}

void RaceSoundTables::set_transmission_volume(int level) {
    if (!found_transmission) return;
    const size_t column = size_t(transmission_columns[size_t(std::clamp(level, 0, 3))]);
    std::array<float, size_t(kViews)> whine{};
    for (size_t v = 0; v < whine.size(); ++v) {
        const size_t at = v * size_t(kChannels) + column;
        whine[v] = at < size_t(kViews * kChannels) ? gain[at / size_t(kChannels)][at % size_t(kChannels)] : 0.0f;
    }
    for (size_t v = 0; v < whine.size(); ++v) gain[v][size_t(SoundChannel::GearWhine)] = whine[v];
}

} // namespace gt4r::audio
