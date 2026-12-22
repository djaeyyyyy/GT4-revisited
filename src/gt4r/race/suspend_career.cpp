#include "gt4r/race/suspend_career.h"

#include "base/sha256.h"
#include "sim/exact/suspend_chunks.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

namespace gt4r::race::suspend {
namespace {

namespace xs = gt3r::sim::exact::suspend;
using menu::CarRecord;
using menu::DayEvent;
using menu::GameState;
using save::kPayloadSize;

// Payload offsets matching src/gt4r/save/game_data.cpp (canonical Layout::Us 0x3A080).
constexpr size_t kProfile = 0x10;
constexpr size_t kProfileLen = 0x81; // username(0x20)+password(8)+last_entry(0x10)+score..met_type -> ends at 0x91
constexpr size_t kBspecBook = 0xA4;
constexpr size_t kBspecBookBytes = 3 * 64 * 2;
constexpr size_t kDiaryCount = 0x230;
constexpr size_t kDiary = 0x234;
constexpr size_t kToday = 0xB8D4;
constexpr size_t kGarageList = 0xB8E0;
constexpr size_t kGarageTail = 0x135E0;
constexpr size_t kRidingRecord = 0x135FC;
constexpr size_t kRaceUnits = 0x13AC0;
constexpr size_t kCourseRecord = 0x146C0;
constexpr size_t kMachineRecord = 0x262C0;
constexpr size_t kLicenseRecord = 0x26BA0;
constexpr size_t kChampionship = 0x38870;
constexpr size_t kChampionshipBytes = 0x88;

constexpr u64 kNoCode = ~u64(0);
constexpr size_t kMaxDeltaBytes = 1 << 20;

constexpr std::array<u8, 8> kDeltaMagic = {'G', 'T', '4', 'C', 'D', 'L', 'T', '1'};
constexpr u32 kDeltaVersion = 1;

enum DeltaTag : u8 {
    kTagScalars = 1,
    kTagBspecBook = 2,
    kTagCourseMarks = 3,
    kTagCalendar = 4,
    kTagGarageRecord = 5,
    kTagRaceUnits = 6,
    kTagModRaceUnit = 7,
    kTagChampionship = 8,
    kTagRidingCar = 9,
    kTagLicenseUnits = 10,
    kTagMachineUnits = 11,
    kTagRaceSession = 12,
};

void need(bool ok, const char* msg) {
    if (!ok) throw FormatError(std::string("GT4CDLT: ") + msg);
}

void set_err(std::string* err, const std::string& msg) {
    if (err) *err = msg;
}

u32 get32(ByteSpan b, size_t o) { return u32(b[o]) | u32(b[o + 1]) << 8 | u32(b[o + 2]) << 16 | u32(b[o + 3]) << 24; }
u64 get64(ByteSpan b, size_t o) { return u64(get32(b, o)) | u64(get32(b, o + 4)) << 32; }

void hash_u8(gt3r::Sha256& h, u8 v) { h.update(ByteSpan(&v, 1)); }
void hash_u32(gt3r::Sha256& h, u32 v) {
    const u8 b[4] = {u8(v), u8(v >> 8), u8(v >> 16), u8(v >> 24)};
    h.update(ByteSpan(b, 4));
}
void hash_u64(gt3r::Sha256& h, u64 v) {
    hash_u32(h, u32(v));
    hash_u32(h, u32(v >> 32));
}
void hash_str(gt3r::Sha256& h, const std::string& s) {
    hash_u32(h, u32(s.size()));
    if (!s.empty()) h.update(ByteSpan(reinterpret_cast<const u8*>(s.data()), s.size()));
}

bool all_zero(const u8* p, size_t n) {
    for (size_t i = 0; i < n; ++i)
        if (p[i] != 0) return false;
    return true;
}

struct CourseMarksRow {
    u64 code = kNoCode;
    std::array<u8, 8> marks{};
};

std::vector<CourseMarksRow> extract_course_marks(ByteSpan payload) {
    std::vector<CourseMarksRow> out;
    for (size_t u = 0; u < menu::kCourseUnits; ++u) {
        const size_t at = kCourseRecord + u * menu::kCourseUnit;
        const u64 code = get64(payload, at);
        if (code == kNoCode) continue;
        if (all_zero(payload.data() + at + 0x228, 8)) continue;
        CourseMarksRow row;
        row.code = code;
        std::memcpy(row.marks.data(), payload.data() + at + 0x228, 8);
        out.push_back(row);
    }
    std::sort(out.begin(), out.end(), [](const CourseMarksRow& a, const CourseMarksRow& b) { return a.code < b.code; });
    return out;
}

std::optional<CarRecord> record_for_slot(const GameState& state, int slot) {
    if (slot < 0 || size_t(slot) >= state.garage.size()) return std::nullopt;
    return state.garage[size_t(slot)].record;
}

std::optional<CarRecord> base_record_for_slot(const save::GameSave& save, ByteSpan base_payload, u32 garage_key, int slot) {
    if (slot < 0 || size_t(slot) >= GameState::kGarageSize) return std::nullopt;
    const size_t entry = kGarageList + 0x20 * size_t(slot);
    const u64 flags = get64(base_payload, entry + 8);
    if ((flags & 2) == 0) return std::nullopt;
    const int riding = s32(get32(base_payload, kGarageTail));
    if (slot == riding) {
        CarRecord rec;
        std::memcpy(rec.bytes.data(), base_payload.data() + kRidingRecord, CarRecord::kSize);
        return rec;
    }
    return save.read_garage_record(slot, garage_key);
}

bool same_record(const std::optional<CarRecord>& a, const std::optional<CarRecord>& b) {
    if (a.has_value() != b.has_value()) return false;
    return !a || a->bytes == b->bytes;
}

std::optional<u32> find_mod_unit(const GameState& s, const std::string& code) {
    if (code.empty()) return std::nullopt;
    const auto it = s.mod_race_units.find(code);
    return it == s.mod_race_units.end() ? std::nullopt : std::optional<u32>(it->second);
}

bool same_day(const DayEvent& a, const DayEvent& b) {
    return a.type == b.type && a.b1 == b.b1 && a.b2 == b.b2 && a.b3 == b.b3 && a.word == b.word && a.code == b.code;
}

bool same_series(const GameState::Series& a, const GameState::Series& b) {
    if (a.label != b.label || a.races_run != b.races_run || a.race_count != b.race_count || a.entrants.size() != b.entrants.size())
        return false;
    for (size_t i = 0; i < a.entrants.size(); ++i) {
        if (a.entrants[i].code != b.entrants[i].code || a.entrants[i].paint != b.entrants[i].paint ||
            a.entrants[i].points != b.entrants[i].points)
            return false;
    }
    return true;
}

Bytes build_career_delta(const GameState& base, const Bytes& base_payload, s64 base_money,
                         const std::optional<CarRecord>& base_rec, std::optional<u32> base_mod_unit,
                         const GameState& live, const Bytes& live_payload, int garage_slot, const std::string& mod_race_code) {
    xs::Writer w;
    w.bytes(kDeltaMagic);
    w.u32v(kDeltaVersion);

    // 1. Profile scalars + money.
    if (live.money != base_money || live.score != base.score || live.total_prize_money != base.total_prize_money ||
        live.total_prize_cars != base.total_prize_cars || live.rank_counts != base.rank_counts ||
        live.aspec_distance != base.aspec_distance || live.bspec_distance != base.bspec_distance ||
        live.withdrawn != base.withdrawn || live.withdrawn_gt4p != base.withdrawn_gt4p || live.met_type != base.met_type) {
        w.u8v(kTagScalars);
        w.u64v(u64(live.money));
        w.u64v(u64(live.score));
        w.u64v(u64(live.total_prize_money));
        w.u32v(live.total_prize_cars);
        for (u32 rc : live.rank_counts) w.u32v(rc);
        w.u64v(u64(live.aspec_distance));
        w.u64v(u64(live.bspec_distance));
        w.s32v(live.withdrawn);
        w.s32v(live.withdrawn_gt4p);
        w.u8v(u8(live.met_type));
    }
    // 2. B-spec driver book.
    if (live.bspec_book != base.bspec_book) {
        w.u8v(kTagBspecBook);
        for (u16 v : live.bspec_book) w.u16v(v);
    }
    // 3. B-spec course marks (any course whose 8-byte marks differ between base and live).
    {
        const std::vector<CourseMarksRow> bm = extract_course_marks(base_payload);
        const std::vector<CourseMarksRow> lm = extract_course_marks(live_payload);
        std::vector<CourseMarksRow> changed;
        auto find_row = [](const std::vector<CourseMarksRow>& rows, u64 code) -> const CourseMarksRow* {
            for (const CourseMarksRow& r : rows)
                if (r.code == code) return &r;
            return nullptr;
        };
        for (const CourseMarksRow& lr : lm) {
            const CourseMarksRow* br = find_row(bm, lr.code);
            if (!br || br->marks != lr.marks) changed.push_back(lr);
        }
        for (const CourseMarksRow& br : bm) {
            if (!find_row(lm, br.code)) changed.push_back({br.code, {}});
        }
        if (!changed.empty()) {
            w.u8v(kTagCourseMarks);
            w.u32v(u32(changed.size()));
            for (const CourseMarksRow& r : changed) {
                w.u64v(r.code);
                w.bytes(r.marks);
            }
        }
    }
    // 4. Calendar (today + full diary when changed).
    bool diary_changed = live.today != base.today || live.diary.size() != base.diary.size();
    for (size_t i = 0; !diary_changed && i < live.diary.size(); ++i) diary_changed = !same_day(live.diary[i], base.diary[i]);
    if (diary_changed) {
        w.u8v(kTagCalendar);
        w.u32v(live.today);
        w.u32v(u32(live.diary.size()));
        for (const DayEvent& d : live.diary) {
            w.u8v(d.type), w.u8v(d.b1), w.u8v(d.b2), w.u8v(d.b3);
            w.u32v(d.word);
            w.u64v(d.code);
        }
    }
    // 5. Suspended race's garage_slot CarRecord.
    if (garage_slot >= 0) {
        const std::optional<CarRecord> live_rec = record_for_slot(live, garage_slot);
        if (!same_record(live_rec, base_rec)) {
            w.u8v(kTagGarageRecord);
            w.s32v(garage_slot);
            w.u8v(live_rec ? 1 : 0);
            if (live_rec) w.bytes(live_rec->bytes);
        }
    }
    // 6. race_units diffs.
    {
        std::vector<std::pair<u16, u32>> diffs;
        for (size_t i = 0; i < live.race_units.size(); ++i)
            if (live.race_units[i] != base.race_units[i]) diffs.emplace_back(u16(i), live.race_units[i]);
        if (!diffs.empty()) {
            w.u8v(kTagRaceUnits);
            w.u32v(u32(diffs.size()));
            for (const auto& [idx, val] : diffs) w.u16v(idx), w.u32v(val);
        }
    }
    // 7. mod_race_units entry for this race.
    if (!mod_race_code.empty()) {
        const std::optional<u32> live_mod = find_mod_unit(live, mod_race_code);
        if (live_mod != base_mod_unit) {
            w.u8v(kTagModRaceUnit);
            w.str32(mod_race_code);
            w.u8v(live_mod ? 1 : 0);
            if (live_mod) w.u32v(*live_mod);
        }
    }
    // 8. Championship block + live Series state.
    if (std::memcmp(live_payload.data() + kChampionship, base_payload.data() + kChampionship, kChampionshipBytes) != 0 ||
        !same_series(live.series, base.series) || live.suspended_racecode != base.suspended_racecode ||
        live.suspended != base.suspended || live.suspended_session != base.suspended_session ||
        live.championship_rest != base.championship_rest) {
        w.u8v(kTagChampionship);
        w.str32(live.suspended_racecode);
        w.s32v(live.suspended);
        w.s32v(live.suspended_session);
        w.bytes32(live.championship_rest, 256);
        w.str32(live.series.label);
        w.s32v(live.series.races_run);
        w.s32v(live.series.race_count);
        w.u32v(u32(live.series.entrants.size()));
        for (const GameState::Series::Entrant& e : live.series.entrants) {
            w.u64v(e.code);
            w.s32v(e.paint);
            w.s32v(e.points);
        }
    }
    // 9. riding_car index.
    if (live.riding_car != base.riding_car) {
        w.u8v(kTagRidingCar);
        w.s32v(live.riding_car);
    }
    // 10. Changed license_record units.
    if (live.license_record.size() >= menu::kLicenseUnit * menu::kLicenseUnits &&
        base.license_record.size() >= menu::kLicenseUnit * menu::kLicenseUnits) {
        std::vector<u8> changed;
        for (size_t u = 0; u < menu::kLicenseUnits; ++u) {
            if (std::memcmp(live.license_record.data() + u * menu::kLicenseUnit, base.license_record.data() + u * menu::kLicenseUnit,
                            menu::kLicenseUnit) != 0)
                changed.push_back(u8(u));
        }
        if (!changed.empty()) {
            w.u8v(kTagLicenseUnits);
            w.u32v(u32(changed.size()));
            for (u8 u : changed) {
                w.u8v(u);
                w.bytes(ByteSpan(live.license_record.data() + size_t(u) * menu::kLicenseUnit, menu::kLicenseUnit));
            }
        }
    }
    // 11. Changed machine_record units.
    if (live.machine_record.size() >= menu::kCourseUnit * menu::kMachineUnits &&
        base.machine_record.size() >= menu::kCourseUnit * menu::kMachineUnits) {
        std::vector<u8> changed;
        for (size_t u = 0; u < menu::kMachineUnits; ++u) {
            if (std::memcmp(live.machine_record.data() + u * menu::kCourseUnit, base.machine_record.data() + u * menu::kCourseUnit,
                            menu::kCourseUnit) != 0)
                changed.push_back(u8(u));
        }
        if (!changed.empty()) {
            w.u8v(kTagMachineUnits);
            w.u32v(u32(changed.size()));
            for (u8 u : changed) {
                w.u8v(u);
                w.bytes(ByteSpan(live.machine_record.data() + size_t(u) * menu::kCourseUnit, menu::kCourseUnit));
            }
        }
    }
    // 12. RaceSession (in-memory progress across a visit/license/event sequence).
    {
        const GameState::RaceSession& rs = live.race_session;
        w.u8v(kTagRaceSession);
        w.s32v(rs.best_place);
        w.str32(rs.sequence);
        w.u8v(rs.license_open ? 1 : 0);
        w.u8v(rs.license_day.type), w.u8v(rs.license_day.b1), w.u8v(rs.license_day.b2), w.u8v(rs.license_day.b3);
        w.u32v(rs.license_day.word);
        w.u64v(rs.license_day.code);
        w.u32v(rs.license_best);
        w.u8v(rs.course_kind);
        w.u64v(rs.course_code);
    }

    Bytes out = w.finish();
    need(out.size() <= kMaxDeltaBytes, "career delta over cap");
    return out;
}

bool load_base_state(const save::GameSave& save, const save::Codes& codes, int garage_slot, const std::string& mod_race_code,
                     Bytes& out_payload, s64& out_money, std::optional<CarRecord>& out_garage_rec, std::optional<u32>& out_mod_unit,
                     GameState& out_state, std::string* error) {
    const std::optional<Bytes> norm = save.read_normalized_game();
    if (!norm) {
        set_err(error, "no valid saved game on the memory card");
        return false;
    }
    const u32 garage_key = get32(*norm, kGarageTail + 4);
    const std::optional<s64> money = save.read_garage_money(garage_key);
    if (!money) {
        set_err(error, "garage file missing or does not match the saved game");
        return false;
    }
    GameState base;
    if (!save::read_game(*norm, base, codes)) {
        set_err(error, "saved game failed to decode");
        return false;
    }
    base.money = *money;
    std::optional<CarRecord> rec = base_record_for_slot(save, *norm, garage_key, garage_slot);
    if (garage_slot >= 0) {
        const u64 flags = size_t(garage_slot) < GameState::kGarageSize ? get64(*norm, kGarageList + 0x20 * size_t(garage_slot) + 8) : 0;
        if ((flags & 2) != 0 && !rec) {
            set_err(error, "garage car record could not be read from the memory card");
            return false;
        }
        if (size_t(garage_slot) < base.garage.size() && rec) base.garage[size_t(garage_slot)].record = rec;
    }
    std::optional<u32> mod_unit = save.read_mod_race_unit(garage_key, mod_race_code);
    if (mod_unit) base.mod_race_units[mod_race_code] = *mod_unit;
    out_payload = *norm;
    out_money = *money;
    out_garage_rec = std::move(rec);
    out_mod_unit = mod_unit;
    out_state = std::move(base);
    return true;
}

} // namespace

bool is_gt_mode_sequence(const std::string& sequence) {
    return sequence == "solo_event" || sequence == "championship" || sequence == "freerun" || sequence == "practice" ||
           sequence == "license" || sequence == "license_race" || sequence == "mission" || sequence == "machinetest" ||
           sequence == "photo_drive" || sequence == "qualify";
}

bool career_launch(const menu::RaceRequest& r) { return is_gt_mode_sequence(r.sequence) || r.garage_slot >= 0; }

bool moves_career_on(const sim::suspend::LaunchShell& launch, const menu::RaceRequest& r) {
    if (!launch.career_linked) return false;
    if (is_gt_mode_sequence(r.sequence)) return true;
    return r.garage_slot >= 0 && r.garage_slot == launch.garage_slot;
}

std::array<u8, 32> career_sha256(ByteSpan p, s64 money, int garage_slot, const std::optional<CarRecord>& garage_record,
                                 const std::string& mod_race_code, std::optional<u32> mod_race_unit) {
    need(save::valid_game(p), "invalid canonical Layout::Us payload");
    gt3r::Sha256 h;
    static constexpr u8 kDomain[11] = {'G', 'T', '4', 'C', 'A', 'R', 'E', 'E', 'R', '1', 0};
    h.update(ByteSpan(kDomain, sizeof kDomain));

    // Profile scalars (money comes from garage header; username..met_type live at 0x10..0x90).
    hash_u64(h, u64(money));
    h.update(p.subspan(kProfile, kProfileLen));
    // B-spec experience book.
    h.update(p.subspan(kBspecBook, kBspecBookBytes));
    // Calendar: today and populated diary tail.
    hash_u32(h, get32(p, kToday));
    const u32 diary_n = std::min<u32>(get32(p, kDiaryCount), u32(GameState::kDiaryDays));
    hash_u32(h, diary_n);
    if (diary_n > 0) h.update(p.subspan(kDiary, size_t(diary_n) * 16));
    // Garage tie & riding car (garage_serial excluded because arcade saves bump it).
    hash_u32(h, get32(p, kGarageTail));     // riding_car
    hash_u32(h, get32(p, kGarageTail + 4)); // garage_key
    // Garage slot identities only (car_code per slot; other cars' records/odometers excluded).
    for (size_t i = 0; i < GameState::kGarageSize; ++i) hash_u64(h, get64(p, kGarageList + 0x20 * i));
    // Suspended race's own garage slot metadata + full 0x4B8 CarRecord.
    hash_u32(h, u32(garage_slot));
    if (garage_slot >= 0 && size_t(garage_slot) < GameState::kGarageSize) {
        const size_t entry = kGarageList + 0x20 * size_t(garage_slot);
        const u64 flags = get64(p, entry + 8);
        hash_u8(h, u8(flags & 1));                // used
        hash_u8(h, u8((flags >> 2) & 0x7F));      // paint
        hash_u32(h, get32(p, entry + 0x10) & 0xFFFFFFu); // acquired day
    }
    hash_u8(h, garage_record ? 1 : 0);
    if (garage_record) h.update(garage_record->bytes);
    // Career race records + matching mod event record.
    h.update(p.subspan(kRaceUnits, 768 * 4));
    hash_str(h, mod_race_code);
    hash_u8(h, mod_race_unit ? 1 : 0);
    if (mod_race_unit) hash_u32(h, *mod_race_unit);
    // Course B-spec marks only (sorted, non-zero; excludes arcade rankings/best-scores and empty arcade-inserted units).
    const std::vector<CourseMarksRow> marks = extract_course_marks(p);
    hash_u32(h, u32(marks.size()));
    for (const CourseMarksRow& r : marks) {
        hash_u64(h, r.code);
        h.update(r.marks);
    }
    // Machine and license records.
    h.update(p.subspan(kMachineRecord, menu::kCourseUnit * menu::kMachineUnits));
    h.update(p.subspan(kLicenseRecord, menu::kLicenseUnit * menu::kLicenseUnits));
    // Championship between-race block.
    h.update(p.subspan(kChampionship, kChampionshipBytes));
    return h.finish();
}

void fill_career_launch_fields(sim::suspend::LaunchShell& launch, const GameState& live, const save::Codes& codes) {
    launch.series_label = live.series.label;
    launch.series_races_run = live.series.races_run;
    launch.series_race_count = live.series.race_count;
    launch.series_entrants.clear();
    launch.series_entrant_paints.clear();
    launch.series_entrant_points.clear();
    for (const GameState::Series::Entrant& e : live.series.entrants) {
        launch.series_entrants.push_back(codes.label ? codes.label(e.code) : std::string());
        launch.series_entrant_paints.push_back(e.paint);
        launch.series_entrant_points.push_back(e.points);
    }
    launch.suspended_racecode = live.suspended_racecode;
    launch.suspended = live.suspended;
    launch.suspended_session = live.suspended_session;
    launch.championship_rest = live.championship_rest;
    launch.session_best_place = live.race_session.best_place;
    launch.session_sequence = live.race_session.sequence;
    launch.license_open = live.race_session.license_open ? 1 : 0;
    launch.license_day_type = live.race_session.license_day.type;
    launch.license_day_word = live.race_session.license_day.word;
    launch.license_day_code = live.race_session.license_day.code;
    launch.license_best = s32(live.race_session.license_best);
    launch.session_course_kind = live.race_session.course_kind;
    launch.session_course_code = live.race_session.course_code;
    launch.bspec_book = live.bspec_book;
    launch.bspec_course_marks = live.race.bspec_course_marks;
    launch.bspec_course_known = live.race.bspec_course_known ? 1 : 0;
}

bool fill_career_capture(sim::suspend::LaunchShell& launch, const menu::RaceRequest& request, const save::GameSave& save,
                         const GameState& live, const save::Codes& codes, std::string* error) {
    if (!career_launch(request)) {
        launch.career_linked = 0;
        launch.base_save_existed = 0;
        launch.garage_key = 0;
        launch.garage_serial = 0;
        launch.base_career_sha256.fill(0);
        launch.capture_live_career_sha256.fill(0);
        launch.career_delta.clear();
        return true;
    }
    launch.career_linked = 1;
    launch.save_layout = save.layout() == save::Layout::Japan ? 1 : 0;
    launch.garage_slot = request.garage_slot;
    launch.race = request.race;
    if (!save.connected()) {
        launch.base_save_existed = 0;
        set_err(error, "career suspend requires a saved game on a connected memory card");
        return false;
    }
    Bytes base_payload;
    s64 base_money = 0;
    std::optional<CarRecord> base_rec;
    std::optional<u32> base_mod_unit;
    GameState base_state;
    if (!load_base_state(save, codes, request.garage_slot, request.race, base_payload, base_money, base_rec, base_mod_unit, base_state,
                         error)) {
        launch.base_save_existed = 0;
        return false;
    }
    if (live.garage_key != base_state.garage_key) {
        set_err(error, "live game does not belong to the saved game on the memory card");
        return false;
    }
    const Bytes live_payload = save::write_game(live, codes);
    const std::optional<CarRecord> live_rec = record_for_slot(live, request.garage_slot);
    const std::optional<u32> live_mod_unit = find_mod_unit(live, request.race);
    const std::array<u8, 32> base_hash = career_sha256(base_payload, base_money, request.garage_slot, base_rec, request.race, base_mod_unit);
    const std::array<u8, 32> live_hash = career_sha256(live_payload, live.money, request.garage_slot, live_rec, request.race, live_mod_unit);
    Bytes delta;
    try {
        delta = build_career_delta(base_state, base_payload, base_money, base_rec, base_mod_unit, live, live_payload, request.garage_slot,
                                   request.race);
        // Self-proof: reconstructing from base + delta must reproduce capture_live_career_sha256 exactly.
        GameState check = base_state;
        apply_career_delta(check, delta);
        const Bytes check_payload = save::write_game(check, codes);
        const std::array<u8, 32> check_hash = career_sha256(check_payload, check.money, request.garage_slot,
                                                            record_for_slot(check, request.garage_slot), request.race,
                                                            find_mod_unit(check, request.race));
        if (check_hash != live_hash) {
            set_err(error, "live career state has unsaved changes outside the scoped checkpoint delta");
            return false;
        }
    } catch (const std::exception& e) {
        set_err(error, e.what());
        return false;
    }
    launch.base_save_existed = 1;
    launch.garage_key = base_state.garage_key;
    launch.garage_serial = live.garage_serial;
    launch.base_career_sha256 = base_hash;
    launch.capture_live_career_sha256 = live_hash;
    launch.career_delta = std::move(delta);
    fill_career_launch_fields(launch, live, codes);
    return true;
}

bool career_unchanged(const sim::suspend::LaunchShell& launch, const save::GameSave& save, const save::Codes& codes, std::string* error) {
    if (!launch.career_linked) return true;
    if (!launch.base_save_existed) {
        set_err(error, "checkpoint has no base saved game");
        return false;
    }
    const save::Layout expected_layout = launch.save_layout == 1 ? save::Layout::Japan : save::Layout::Us;
    if (save.layout() != expected_layout) {
        set_err(error, "saved game layout does not match the suspended race");
        return false;
    }
    Bytes base_payload;
    s64 base_money = 0;
    std::optional<CarRecord> base_rec;
    std::optional<u32> base_mod_unit;
    GameState base_state;
    if (!load_base_state(save, codes, launch.garage_slot, launch.race, base_payload, base_money, base_rec, base_mod_unit, base_state,
                         error))
        return false;
    if (base_state.garage_key != launch.garage_key) {
        set_err(error, "saved game belongs to a different profile");
        return false;
    }
    const std::array<u8, 32> now_hash = career_sha256(base_payload, base_money, launch.garage_slot, base_rec, launch.race, base_mod_unit);
    if (now_hash != launch.base_career_sha256) {
        set_err(error, "saved career has changed since this race was suspended");
        return false;
    }
    return true;
}

bool restore_career(const sim::suspend::LaunchShell& launch, const save::GameSave& save, const save::Codes& codes, GameState& live,
                    std::string* error) {
    if (!launch.career_linked) return true;
    if (!launch.base_save_existed) {
        set_err(error, "checkpoint has no base saved game");
        return false;
    }
    const save::Layout expected_layout = launch.save_layout == 1 ? save::Layout::Japan : save::Layout::Us;
    if (save.layout() != expected_layout) {
        set_err(error, "saved game layout does not match the suspended race");
        return false;
    }
    Bytes base_payload;
    s64 base_money = 0;
    std::optional<CarRecord> base_rec;
    std::optional<u32> base_mod_unit;
    GameState temp;
    if (!load_base_state(save, codes, launch.garage_slot, launch.race, base_payload, base_money, base_rec, base_mod_unit, temp, error))
        return false;
    if (temp.garage_key != launch.garage_key) {
        set_err(error, "saved game belongs to a different profile");
        return false;
    }
    const std::array<u8, 32> disk_hash = career_sha256(base_payload, base_money, launch.garage_slot, base_rec, launch.race, base_mod_unit);
    if (disk_hash != launch.base_career_sha256) {
        set_err(error, "saved career has changed since this race was suspended");
        return false;
    }
    try {
        apply_career_delta(temp, launch.career_delta);
        const Bytes recon_payload = save::write_game(temp, codes);
        const std::array<u8, 32> recon_hash = career_sha256(recon_payload, temp.money, launch.garage_slot,
                                                            record_for_slot(temp, launch.garage_slot), launch.race,
                                                            find_mod_unit(temp, launch.race));
        if (recon_hash != launch.capture_live_career_sha256) {
            set_err(error, "reconstructed career hash does not match the checkpoint");
            return false;
        }
    } catch (const std::exception& e) {
        set_err(error, e.what());
        return false;
    }
    // Keep non-career runtime state (card status, options already loaded if missing in save).
    temp.card = live.card;
    temp.valid_game_data = true;
    temp.race.bspec_course_marks = launch.bspec_course_marks;
    temp.race.bspec_course_known = launch.bspec_course_known != 0;
    temp.race.bspec_book = temp.bspec_book;
    live = std::move(temp);
    return true;
}

void apply_career_delta(GameState& s, ByteSpan delta) {
    need(delta.size() <= kMaxDeltaBytes, "delta over cap");
    xs::Reader r(delta);
    const Bytes magic = r.bytes(8);
    need(std::equal(magic.begin(), magic.end(), kDeltaMagic.begin()), "bad delta magic");
    need(r.u32v() == kDeltaVersion, "unsupported delta version");
    while (!r.done()) {
        const u8 tag = r.u8v();
        switch (tag) {
        case kTagScalars: {
            s.money = s64(r.u64v());
            s.score = s64(r.u64v());
            s.total_prize_money = s64(r.u64v());
            s.total_prize_cars = r.u32v();
            for (u32& rc : s.rank_counts) rc = r.u32v();
            s.aspec_distance = s64(r.u64v());
            s.bspec_distance = s64(r.u64v());
            s.withdrawn = r.s32v();
            s.withdrawn_gt4p = r.s32v();
            s.met_type = r.u8v();
            break;
        }
        case kTagBspecBook:
            for (u16& v : s.bspec_book) v = r.u16v();
            break;
        case kTagCourseMarks: {
            const u32 n = r.u32v();
            need(n <= menu::kCourseUnits, "course marks count out of range");
            for (u32 i = 0; i < n; ++i) {
                const u64 code = r.u64v();
                const Bytes marks = r.bytes(8);
                const int unit = s.course_unit(code, !all_zero(marks.data(), 8));
                if (unit >= 0) std::memcpy(s.course_record.data() + size_t(unit) * menu::kCourseUnit + 0x228, marks.data(), 8);
            }
            break;
        }
        case kTagCalendar: {
            s.today = r.u32v();
            const u32 n = r.u32v();
            need(n <= GameState::kDiaryDays, "diary count out of range");
            s.diary.clear();
            for (u32 i = 0; i < n; ++i) {
                DayEvent d;
                d.type = r.u8v(), d.b1 = r.u8v(), d.b2 = r.u8v(), d.b3 = r.u8v();
                d.word = r.u32v();
                d.code = r.u64v();
                s.diary.push_back(d);
            }
            break;
        }
        case kTagGarageRecord: {
            const s32 slot = r.s32v();
            need(slot >= 0 && size_t(slot) < GameState::kGarageSize, "garage slot out of range");
            const u8 present = r.u8v();
            need(present <= 1, "garage record flag out of range");
            if (size_t(slot) >= s.garage.size()) s.garage.resize(size_t(slot) + 1);
            if (present) {
                const Bytes b = r.bytes(CarRecord::kSize);
                s.garage[size_t(slot)].record.emplace();
                std::memcpy(s.garage[size_t(slot)].record->bytes.data(), b.data(), CarRecord::kSize);
            } else {
                s.garage[size_t(slot)].record.reset();
            }
            break;
        }
        case kTagRaceUnits: {
            const u32 n = r.u32v();
            need(n <= s.race_units.size(), "race unit diff count out of range");
            for (u32 i = 0; i < n; ++i) {
                const u16 idx = r.u16v();
                need(idx < s.race_units.size(), "race unit index out of range");
                s.race_units[idx] = r.u32v();
            }
            break;
        }
        case kTagModRaceUnit: {
            const std::string code = r.str32();
            const u8 present = r.u8v();
            need(present <= 1, "mod race unit flag out of range");
            if (present) s.mod_race_units[code] = r.u32v();
            else s.mod_race_units.erase(code);
            break;
        }
        case kTagChampionship: {
            s.suspended_racecode = r.str32();
            s.suspended = r.s32v();
            s.suspended_session = r.s32v();
            s.championship_rest = r.bytes32(256);
            s.series.label = r.str32();
            s.series.races_run = r.s32v();
            s.series.race_count = r.s32v();
            const u32 n = r.u32v();
            need(n <= 32, "series entrant count out of range");
            s.series.entrants.resize(n);
            for (GameState::Series::Entrant& e : s.series.entrants) {
                e.code = r.u64v();
                e.paint = r.s32v();
                e.points = r.s32v();
            }
            break;
        }
        case kTagRidingCar: {
            const s32 riding = r.s32v();
            need(riding >= -1 && (riding < 0 || size_t(riding) < GameState::kGarageSize), "riding car out of range");
            s.riding_car = riding;
            break;
        }
        case kTagLicenseUnits: {
            const u32 n = r.u32v();
            need(n <= menu::kLicenseUnits, "license unit diff count out of range");
            need(s.license_record.size() >= menu::kLicenseUnit * menu::kLicenseUnits, "license record uninitialized");
            for (u32 i = 0; i < n; ++i) {
                const u8 u = r.u8v();
                need(u < menu::kLicenseUnits, "license unit index out of range");
                const Bytes b = r.bytes(menu::kLicenseUnit);
                std::memcpy(s.license_record.data() + size_t(u) * menu::kLicenseUnit, b.data(), menu::kLicenseUnit);
            }
            break;
        }
        case kTagMachineUnits: {
            const u32 n = r.u32v();
            need(n <= menu::kMachineUnits, "machine unit diff count out of range");
            need(s.machine_record.size() >= menu::kCourseUnit * menu::kMachineUnits, "machine record uninitialized");
            for (u32 i = 0; i < n; ++i) {
                const u8 u = r.u8v();
                need(u < menu::kMachineUnits, "machine unit index out of range");
                const Bytes b = r.bytes(menu::kCourseUnit);
                std::memcpy(s.machine_record.data() + size_t(u) * menu::kCourseUnit, b.data(), menu::kCourseUnit);
            }
            break;
        }
        case kTagRaceSession: {
            GameState::RaceSession rs;
            rs.best_place = r.s32v();
            rs.sequence = r.str32();
            const u8 open = r.u8v();
            need(open <= 1, "license_open out of range");
            rs.license_open = open != 0;
            rs.license_day.type = r.u8v(), rs.license_day.b1 = r.u8v(), rs.license_day.b2 = r.u8v(), rs.license_day.b3 = r.u8v();
            rs.license_day.word = r.u32v();
            rs.license_day.code = r.u64v();
            rs.license_best = r.u32v();
            rs.course_kind = r.u8v();
            rs.course_code = r.u64v();
            s.race_session = std::move(rs);
            break;
        }
        default:
            need(false, "unknown career delta tag");
        }
    }
    r.require_done("GT4CDLT");
}

} // namespace gt4r::race::suspend
