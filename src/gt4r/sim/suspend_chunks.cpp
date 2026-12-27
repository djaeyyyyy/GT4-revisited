#include "gt4r/sim/suspend_chunks.h"

#include <bit>
#include <cmath>
#include <cstring>

namespace gt4r::sim::suspend {
namespace {

void need(bool ok, const char* message) {
    if (!ok) throw FormatError(message);
}

using xs::Reader;
using xs::Writer;

constexpr size_t kMaxEntries = 32;
constexpr size_t kMaxLapRows = 65536;
constexpr size_t kMaxBlobBytes = 1 << 20;

void validate_launch_shell(const LaunchShell& v) {
    need(v.menu_laps >= -1, "invalid GLCH menu laps");
    if (v.spec_ii) {
        const race::SpecIISwitches& s = *v.spec_ii;
        need(int(s.gauges) >= -1 && int(s.gauges) <= 1 && s.transmission_volume >= 0 && s.transmission_volume <= 3,
             "invalid GLCH Spec II switches");
    }
    size_t depth = 0;
    for (const std::string& name : v.menu_stack) {
        depth += name.size() + 1;
        need(depth <= 0xFF && name.find('\0') == std::string::npos, "invalid GLCH menu stack");
    }
    need((v.saved_menu_stack.empty() || v.saved_menu_stack.size() == 0x100) && v.saved_menu_depth >= -1 &&
             v.saved_menu_depth <= int(v.saved_menu_stack.size()), "invalid GLCH saved menu stack");
    need(v.playlist_position >= 0 && v.playlist_position <= 128 && v.playlist_played.size() <= 128, "invalid GLCH playlist");
    for (u8 played : v.playlist_played) need(played <= 1, "invalid GLCH played flag");
    need(v.entries.size() <= kMaxEntries, "GLCH entries over cap");
    need(v.entry_paints.size() == v.entries.size() || v.entry_paints.empty(), "GLCH entry paints do not match the entries");
    need(v.entry_enemies.size() == v.entries.size() || v.entry_enemies.empty(), "GLCH entry enemies do not match the entries");
    need(v.entry_equipment.size() == v.entries.size() || v.entry_equipment.empty(), "GLCH entry equipment does not match the entries");
    need(v.entry_wings.size() == v.entries.size() || v.entry_wings.empty(), "GLCH entry wings do not match the entries");
    need(v.entry_wheels.size() == v.entries.size() || v.entry_wheels.empty(), "GLCH entry wheels do not match the entries");
    need(v.entry_conditions.size() == v.entries.size() || v.entry_conditions.empty(), "GLCH entry conditions do not match the entries");
    need(v.grid_slots.size() <= kMaxEntries, "GLCH grid slots over cap");
    need(v.start_delays.size() <= kMaxEntries, "GLCH start delays over cap");
    need(v.computer_player <= 1 && v.is_quick_race <= 1 && v.qualify <= 1 && v.spectator <= 1, "invalid GLCH launch switch");
    need(v.hand_over_step >= -1, "invalid GLCH hand-over step");
    need(v.player_was_held <= 1, "invalid GLCH held byte");
    need(v.bspec_start_valid <= 1, "invalid GLCH bspec start flag");
    const JudgeState& j = v.judge;
    need(v.machine_line <= 1 && j.wrong_way <= 1, "invalid GLCH shell switch");
    need(std::isfinite(std::bit_cast<float>(j.wrong_prev)) && std::isfinite(std::bit_cast<float>(j.judge_v)) &&
             std::isfinite(std::bit_cast<float>(j.goal_prev)), "invalid GLCH previous distance");
    need(j.place <= (v.entries.empty() ? kMaxEntries : v.entries.size()), "invalid GLCH previous place");
    need(j.pending_cones <= 4096 && j.progress.valid(), "invalid GLCH license progress");
    need(v.laps_ms.size() <= kMaxLapRows, "GLCH lap rows over cap");
    need(v.career_linked <= 1 && v.base_save_existed <= 1, "invalid GLCH career switch");
    need(v.save_layout <= 2, "invalid GLCH save layout");
    need(v.series_entrants.size() <= kMaxEntries, "GLCH series entrants over cap");
    need(v.series_entrant_paints.size() == v.series_entrants.size() || v.series_entrant_paints.empty(),
         "GLCH series entrant paints do not match entrants");
    need(v.series_entrant_points.size() == v.series_entrants.size() || v.series_entrant_points.empty(),
         "GLCH series entrant points do not match entrants");
    need(v.license_open <= 1, "invalid GLCH license open byte");
    need(v.bspec_course_known <= 1, "invalid GLCH bspec course byte");
}

void strings(Writer& w, const std::vector<std::string>& v, size_t maximum) {
    need(v.size() <= maximum, "GLCH string rows over cap");
    w.u32v(u32(v.size()));
    for (const std::string& s : v) w.str32(s);
}
std::vector<std::string> strings(Reader& r, size_t maximum) {
    const u32 n = r.u32v();
    need(n <= maximum, "GLCH string rows over cap");
    std::vector<std::string> out;
    out.reserve(n);
    for (u32 k = 0; k < n; ++k) out.push_back(r.str32());
    return out;
}

void ints(Writer& w, const std::vector<s32>& v, size_t maximum) {
    need(v.size() <= maximum, "GLCH int rows over cap");
    w.u32v(u32(v.size()));
    for (s32 x : v) w.s32v(x);
}
std::vector<s32> ints(Reader& r, size_t maximum) {
    const u32 n = r.u32v();
    need(n <= maximum, "GLCH int rows over cap");
    std::vector<s32> out;
    out.reserve(n);
    for (u32 k = 0; k < n; ++k) out.push_back(r.s32v());
    return out;
}

void uints(Writer& w, const std::vector<u32>& v, size_t maximum) {
    need(v.size() <= maximum, "GLCH u32 rows over cap");
    w.u32v(u32(v.size()));
    for (u32 x : v) w.u32v(x);
}
std::vector<u32> uints(Reader& r, size_t maximum) {
    const u32 n = r.u32v();
    need(n <= maximum, "GLCH u32 rows over cap");
    std::vector<u32> out;
    out.reserve(n);
    for (u32 k = 0; k < n; ++k) out.push_back(r.u32v());
    return out;
}

void blobs(Writer& w, const std::vector<Bytes>& v, size_t rows) {
    need(v.size() <= rows, "GLCH byte rows over cap");
    w.u32v(u32(v.size()));
    for (const Bytes& b : v) w.bytes32(b, kMaxBlobBytes);
}
std::vector<Bytes> blobs(Reader& r, size_t rows) {
    const u32 n = r.u32v();
    need(n <= rows, "GLCH byte rows over cap");
    std::vector<Bytes> out;
    out.reserve(n);
    for (u32 k = 0; k < n; ++k) out.push_back(r.bytes32(kMaxBlobBytes));
    return out;
}

void fixed_bytes(Writer& w, const void* data, size_t n) { w.bytes(ByteSpan(static_cast<const u8*>(data), n)); }

} // namespace

Bytes encode_launch_shell(const LaunchShell& v) {
    validate_launch_shell(v);
    Writer w;
    // The launch.
    w.str32(v.sequence), w.str32(v.course), w.str32(v.race), w.str32(v.game), w.str32(v.car);
    w.s32v(v.paint), w.s32v(v.laps);
    w.str32(v.difficulty);
    w.s32v(v.enemy_level), w.s32v(v.max_entry), w.s32v(v.overwrite_enemy_num);
    w.s32v(v.assist_type), w.s32v(v.assist_asm), w.s32v(v.assist_tcs);
    w.s32v(v.manual), w.s32v(v.vibration), w.s32v(v.tire);
    w.str32(v.tire_type);
    strings(w, v.entries, kMaxEntries);
    ints(w, v.entry_paints, kMaxEntries);
    strings(w, v.entry_enemies, kMaxEntries);
    w.str32(v.car_enemy);
    w.s32v(v.garage_slot);
    blobs(w, v.entry_equipment, kMaxEntries);
    strings(w, v.entry_wings, kMaxEntries);
    strings(w, v.entry_wheels, kMaxEntries);
    blobs(w, v.entry_conditions, kMaxEntries);
    ints(w, v.grid_slots, kMaxEntries);
    w.s32v(v.player_slot);
    w.u8v(v.computer_player), w.u8v(v.is_quick_race), w.u8v(v.qualify), w.u8v(v.spectator);
    w.s32v(v.license_section);
    for (s32 t : v.license_targets) w.s32v(t);
    w.s32v(v.machine_test);
    ints(w, v.start_delays, kMaxEntries);
    w.s32v(v.limit_minutes);
    // The screen's shell.
    w.u32v(v.shown_steps), w.u32v(v.ran_steps), w.s32v(v.hand_over_step);
    w.u8v(v.player_was_held);
    w.u64v(v.distance_bits), w.u64v(v.bspec_distance_bits);
    w.s32v(v.bspec_pace);
    w.u32v(v.overtake_steps);
    w.u32v(v.bspec_start_valid);
    fixed_bytes(w, v.bspec_start.data(), v.bspec_start.size());
    w.u32v(v.top_speed_bits);
    w.u64v(v.license_line_bits);
    w.u32v(v.machine_speed_bits);
    const JudgeState& j = v.judge;
    w.u8v(v.machine_line), w.u8v(j.wrong_way);
    w.u32v(j.wrong_prev), w.u32v(j.judge_v), w.u32v(j.goal_prev);
    w.u32v(j.place), w.u32v(j.pending_cones);
    w.s32v(j.progress.cones), w.s32v(j.progress.wrong_steps);
    w.s32v(j.progress.contact_steps), w.s32v(j.progress.contact_timer), w.s32v(j.progress.frames);
    uints(w, v.laps_ms, kMaxLapRows);
    w.u32v(v.lap_begin_step), w.u32v(v.best_lap_begin), w.u32v(v.best_lap_end), w.u32v(v.lap_first);
    w.u64v(u64(v.best_run_ms)), w.u64v(u64(v.ghost_ms));
    w.u64v(u64(v.session_best_lap_ms)), w.u64v(u64(v.session_fastest_lap_ms));
    // The saved game the race belongs to.
    w.u8v(v.career_linked), w.u8v(v.base_save_existed), w.u8v(v.save_layout);
    w.str32(v.save_card_id);
    w.u32v(v.garage_key), w.u32v(v.garage_serial);
    fixed_bytes(w, v.base_career_sha256.data(), v.base_career_sha256.size());
    fixed_bytes(w, v.capture_live_career_sha256.data(), v.capture_live_career_sha256.size());
    w.bytes32(v.career_delta, kMaxBlobBytes);
    w.str32(v.series_label);
    w.s32v(v.series_races_run), w.s32v(v.series_race_count);
    strings(w, v.series_entrants, kMaxEntries);
    ints(w, v.series_entrant_paints, kMaxEntries);
    ints(w, v.series_entrant_points, kMaxEntries);
    w.str32(v.suspended_racecode);
    w.s32v(v.suspended), w.s32v(v.suspended_session);
    w.bytes32(v.championship_rest, kMaxBlobBytes);
    w.s32v(v.session_best_place);
    w.str32(v.session_sequence);
    w.u8v(v.license_open);
    w.u32v(v.license_day_type), w.u32v(v.license_day_word), w.u64v(v.license_day_code);
    w.s32v(v.license_best);
    w.s32v(v.session_course_kind);
    w.u64v(v.session_course_code);
    for (u16 x : v.bspec_book) w.u16v(x);
    fixed_bytes(w, v.bspec_course_marks.data(), v.bspec_course_marks.size());
    w.u8v(v.bspec_course_known);
    w.s32v(v.menu_laps);
    w.u8v(v.spec_ii ? 1 : 0);
    if (v.spec_ii) {
        const race::SpecIISwitches& s = *v.spec_ii;
        w.u8v(s.bonnet_view), w.u8v(s.roof_view), w.u8v(s.interior_view), w.u8v(s.raised_view);
        w.u8v(s.loose_chase), w.u8v(s.trigger_pressure), w.u8v(s.any_category);
        w.s32v(s32(s.gauges)), w.s32v(s.transmission_volume), w.s32v(s.laps);
    }
    strings(w, v.menu_stack, 0xFF);
    w.str32(v.menu_project), w.str32(v.menu_page), w.str32(v.menu_widget), w.str32(v.next_project), w.str32(v.next_arg);
    w.s32v(v.saved_menu_depth), w.bytes32(v.saved_menu_stack, 0x100);
    w.s32v(v.playlist_position), w.bytes32(v.playlist_played, 128);
    return w.finish();
}

LaunchShell parse_launch_shell(ByteSpan bytes) {
    Reader r(bytes);
    LaunchShell v;
    // The launch.
    v.sequence = r.str32(), v.course = r.str32(), v.race = r.str32(), v.game = r.str32(), v.car = r.str32();
    v.paint = r.s32v(), v.laps = r.s32v();
    v.difficulty = r.str32();
    v.enemy_level = r.s32v(), v.max_entry = r.s32v(), v.overwrite_enemy_num = r.s32v();
    v.assist_type = r.s32v(), v.assist_asm = r.s32v(), v.assist_tcs = r.s32v();
    v.manual = r.s32v(), v.vibration = r.s32v(), v.tire = r.s32v();
    v.tire_type = r.str32();
    v.entries = strings(r, kMaxEntries);
    v.entry_paints = ints(r, kMaxEntries);
    v.entry_enemies = strings(r, kMaxEntries);
    v.car_enemy = r.str32();
    v.garage_slot = r.s32v();
    v.entry_equipment = blobs(r, kMaxEntries);
    v.entry_wings = strings(r, kMaxEntries);
    v.entry_wheels = strings(r, kMaxEntries);
    v.entry_conditions = blobs(r, kMaxEntries);
    v.grid_slots = ints(r, kMaxEntries);
    v.player_slot = r.s32v();
    v.computer_player = r.u8v(), v.is_quick_race = r.u8v(), v.qualify = r.u8v(), v.spectator = r.u8v();
    need(v.computer_player <= 1 && v.is_quick_race <= 1 && v.qualify <= 1 && v.spectator <= 1, "invalid GLCH launch switch");
    v.license_section = r.s32v();
    for (s32& t : v.license_targets) t = r.s32v();
    v.machine_test = r.s32v();
    v.start_delays = ints(r, kMaxEntries);
    v.limit_minutes = r.s32v();
    // The screen's shell.
    v.shown_steps = r.u32v(), v.ran_steps = r.u32v(), v.hand_over_step = r.s32v();
    v.player_was_held = r.u8v();
    need(v.player_was_held <= 1, "invalid GLCH held byte");
    v.distance_bits = r.u64v(), v.bspec_distance_bits = r.u64v();
    v.bspec_pace = r.s32v();
    v.overtake_steps = r.u32v();
    v.bspec_start_valid = r.u32v();
    need(v.bspec_start_valid <= 1, "invalid GLCH bspec start flag");
    {
        const Bytes b = r.bytes(v.bspec_start.size());
        std::copy(b.begin(), b.end(), v.bspec_start.begin());
    }
    v.top_speed_bits = r.u32v();
    v.license_line_bits = r.u64v();
    v.machine_speed_bits = r.u32v();
    JudgeState& j = v.judge;
    v.machine_line = r.u8v(), j.wrong_way = r.u8v();
    j.wrong_prev = r.u32v(), j.judge_v = r.u32v(), j.goal_prev = r.u32v();
    j.place = r.u32v(), j.pending_cones = r.u32v();
    j.progress.cones = r.s32v(), j.progress.wrong_steps = r.s32v();
    j.progress.contact_steps = r.s32v(), j.progress.contact_timer = r.s32v(), j.progress.frames = r.s32v();
    v.laps_ms = uints(r, kMaxLapRows);
    v.lap_begin_step = r.u32v(), v.best_lap_begin = r.u32v(), v.best_lap_end = r.u32v(), v.lap_first = r.u32v();
    v.best_run_ms = s64(r.u64v()), v.ghost_ms = s64(r.u64v());
    v.session_best_lap_ms = s64(r.u64v()), v.session_fastest_lap_ms = s64(r.u64v());
    // The saved game the race belongs to.
    v.career_linked = r.u8v(), v.base_save_existed = r.u8v(), v.save_layout = r.u8v();
    need(v.career_linked <= 1 && v.base_save_existed <= 1, "invalid GLCH career switch");
    need(v.save_layout <= 2, "invalid GLCH save layout");
    v.save_card_id = r.str32();
    v.garage_key = r.u32v(), v.garage_serial = r.u32v();
    {
        const Bytes b = r.bytes(v.base_career_sha256.size());
        std::copy(b.begin(), b.end(), v.base_career_sha256.begin());
        const Bytes c = r.bytes(v.capture_live_career_sha256.size());
        std::copy(c.begin(), c.end(), v.capture_live_career_sha256.begin());
    }
    v.career_delta = r.bytes32(kMaxBlobBytes);
    v.series_label = r.str32();
    v.series_races_run = r.s32v(), v.series_race_count = r.s32v();
    v.series_entrants = strings(r, kMaxEntries);
    v.series_entrant_paints = ints(r, kMaxEntries);
    v.series_entrant_points = ints(r, kMaxEntries);
    v.suspended_racecode = r.str32();
    v.suspended = r.s32v(), v.suspended_session = r.s32v();
    v.championship_rest = r.bytes32(kMaxBlobBytes);
    v.session_best_place = r.s32v();
    v.session_sequence = r.str32();
    v.license_open = r.u8v();
    need(v.license_open <= 1, "invalid GLCH license open byte");
    v.license_day_type = r.u32v(), v.license_day_word = r.u32v(), v.license_day_code = r.u64v();
    v.license_best = r.s32v();
    v.session_course_kind = r.s32v();
    v.session_course_code = r.u64v();
    for (u16& x : v.bspec_book) x = r.u16v();
    {
        const Bytes b = r.bytes(v.bspec_course_marks.size());
        std::copy(b.begin(), b.end(), v.bspec_course_marks.begin());
    }
    v.bspec_course_known = r.u8v();
    need(v.bspec_course_known <= 1, "invalid GLCH bspec course byte");
    v.menu_laps = r.s32v();
    const auto flag = [&r] {
        const u8 value = r.u8v();
        need(value <= 1, "invalid GLCH Spec II flag");
        return value != 0;
    };
    if (flag()) {
        race::SpecIISwitches& s = v.spec_ii.emplace();
        s.bonnet_view = flag(), s.roof_view = flag(), s.interior_view = flag(), s.raised_view = flag();
        s.loose_chase = flag(), s.trigger_pressure = flag(), s.any_category = flag();
        const s32 gauges = r.s32v();
        need(gauges >= -1 && gauges <= 1, "invalid GLCH gauge mode");
        s.gauges = race::SpecIISwitches::Gauges(gauges);
        s.transmission_volume = r.s32v(), s.laps = r.s32v();
    }
    v.menu_stack = strings(r, 0xFF);
    v.menu_project = r.str32(), v.menu_page = r.str32(), v.menu_widget = r.str32(), v.next_project = r.str32(), v.next_arg = r.str32();
    v.saved_menu_depth = r.s32v(), v.saved_menu_stack = r.bytes32(0x100);
    v.playlist_position = r.s32v(), v.playlist_played = r.bytes32(128);
    r.require_done("GLCH");
    validate_launch_shell(v);
    return v;
}

namespace {

constexpr std::array<u8, 8> kBestRunMagic = {'G', 'T', '4', 'B', 'R', 'N', '0', '1'};
constexpr std::array<u8, 8> kGhostMagic = {'G', 'T', '4', 'G', 'H', 'O', '0', '1'};
constexpr size_t kMaxBestRunSections = 16;
constexpr size_t kMaxGhostFrames = 60u * 60u * 60u; // 1 hour lap at 60 Hz
constexpr size_t kMaxGhostBlobBytes = 1u << 20;

void validate_best_run(const BestRunChunk& v) {
    need(v.total_ms == -1 || v.total_ms > 0, "invalid GBRN total time");
    need(v.sections.size() <= kMaxBestRunSections, "GBRN sections over cap");
    need(v.current_sections.size() <= kMaxBestRunSections, "GBRN current sections over cap");
    for (s64 x : v.sections) need(x >= -1, "invalid GBRN section time");
    for (s64 x : v.current_sections) need(x >= -1, "invalid GBRN current section time");
}

void validate_lap(const GhostLapChunk& v, bool best) {
    need(!v.seed_snapshot.empty() && v.seed_snapshot.size() <= kMaxGhostBlobBytes, "invalid GGHO seed snapshot size");
    need(v.record.size() <= kMaxGhostBlobBytes, "GGHO record over cap");
    need(v.license_run.size() <= kMaxGhostBlobBytes, "GGHO license run over cap");
    need(best ? (v.ms > 0 && !v.frames.empty()) : (v.ms == -1 && v.license_run.empty()), "invalid GGHO lap time");
    need(v.frames.size() <= kMaxGhostFrames, "GGHO frame count over cap");
    need(v.sections.size() <= kMaxBestRunSections, "GGHO sections over cap");
    for (s64 x : v.sections) need(x >= -1, "invalid GGHO section time");
    need(v.given.empty() || v.given.size() == v.frames.size(), "GGHO given count does not match frames");
    need(v.held.size() <= v.frames.size(), "GGHO held count exceeds frames");
    need(v.from_line <= 1, "invalid GGHO from_line flag");
    need(v.release_at == -1 || (v.release_at >= 0 && v.release_at == s64(v.held.size()) - 1), "invalid GGHO release_at index");
}

void validate_ghost(const GhostChunk& v) {
    need(v.best || v.current, "empty GGHO");
    if (v.best) validate_lap(*v.best, true);
    if (v.current) validate_lap(*v.current, false);
    need(v.enabled || (!v.current && v.playing.empty()), "disabled GGHO has an active lap");
    need(std::isfinite(v.start_v), "invalid GGHO lap start");
    if (v.playing.empty()) need(v.at == 0, "GGHO cursor without playback");
    else need(v.best && v.current && v.at <= v.best->frames.size(), "invalid GGHO playback cursor");
}

} // namespace

Bytes encode_best_run(const BestRunChunk& v) {
    validate_best_run(v);
    Writer w;
    fixed_bytes(w, kBestRunMagic.data(), kBestRunMagic.size());
    w.u32v(1);
    w.u64v(u64(v.total_ms));
    w.u32v(u32(v.sections.size()));
    for (s64 x : v.sections) w.u64v(u64(x));
    w.u32v(u32(v.current_sections.size()));
    for (s64 x : v.current_sections) w.u64v(u64(x));
    return w.finish();
}

BestRunChunk parse_best_run(ByteSpan bytes) {
    Reader r(bytes);
    const Bytes magic = r.bytes(kBestRunMagic.size());
    need(std::equal(magic.begin(), magic.end(), kBestRunMagic.begin()), "bad GBRN magic");
    need(r.u32v() == 1, "unsupported GBRN version");
    BestRunChunk v;
    v.total_ms = s64(r.u64v());
    const u32 sn = r.u32v();
    need(sn <= kMaxBestRunSections, "GBRN sections over cap");
    v.sections.reserve(sn);
    for (u32 i = 0; i < sn; ++i) v.sections.push_back(s64(r.u64v()));
    const u32 cn = r.u32v();
    need(cn <= kMaxBestRunSections, "GBRN current sections over cap");
    v.current_sections.reserve(cn);
    for (u32 i = 0; i < cn; ++i) v.current_sections.push_back(s64(r.u64v()));
    r.require_done("GBRN");
    validate_best_run(v);
    return v;
}

namespace {

void write_lap(Writer& w, const GhostLapChunk& v) {
    w.bytes32(v.seed_snapshot, kMaxGhostBlobBytes);
    w.u64v(u64(v.ms));
    w.u32v(u32(v.sections.size()));
    for (s64 x : v.sections) w.u64v(u64(x));
    w.u8v(v.moment.units), w.u8v(v.moment.remainder), w.u32v(v.moment.frame), w.u32v(v.moment.share);
    w.bytes32(v.record, kMaxGhostBlobBytes);
    w.u8v(v.from_line);
    w.u64v(u64(v.release_at));
    w.u32v(u32(v.frames.size()));
    for (const race::PadRecord& f : v.frames) fixed_bytes(w, f.bytes.data(), f.bytes.size());
    w.u32v(u32(v.given.size()));
    for (const Session::Given& g : v.given) {
        w.u8v(g.line_heading ? 1 : 0);
        if (g.line_heading) w.u32v(g.line_heading->bits);
        w.u8v(g.line_mode), w.u8v(g.pit_flags);
    }
    w.u32v(u32(v.held.size()));
    for (const race::CarInput& in : v.held) {
        w.u32v(std::bit_cast<u32>(in.steer));
        w.u32v(std::bit_cast<u32>(in.throttle));
        w.u32v(std::bit_cast<u32>(in.brake));
        const u8 flags = u8((in.handbrake ? 1u : 0u) | (in.shift_up ? 2u : 0u) | (in.shift_down ? 4u : 0u) |
                            (in.reverse ? 8u : 0u) | (in.computer ? 16u : 0u));
        w.u8v(flags);
        w.u32v(std::bit_cast<u32>(in.steer_angle));
        w.u8v(in.shift_lock), w.u8v(in.control);
    }
    w.bytes32(v.license_run, kMaxGhostBlobBytes);
}

GhostLapChunk read_lap(Reader& r) {
    GhostLapChunk v;
    v.seed_snapshot = r.bytes32(kMaxGhostBlobBytes);
    v.ms = s64(r.u64v());
    const u32 sn = r.u32v();
    need(sn <= kMaxBestRunSections, "GGHO sections over cap");
    v.sections.reserve(sn);
    for (u32 i = 0; i < sn; ++i) v.sections.push_back(s64(r.u64v()));
    v.moment.units = r.u8v(), v.moment.remainder = r.u8v(), v.moment.frame = r.u32v(), v.moment.share = r.u32v();
    v.record = r.bytes32(kMaxGhostBlobBytes);
    v.from_line = r.u8v();
    v.release_at = s64(r.u64v());
    const u32 fn = r.u32v();
    need(fn <= kMaxGhostFrames, "GGHO frame count over cap");
    v.frames.resize(fn);
    for (u32 i = 0; i < fn; ++i) {
        const Bytes b = r.bytes(32);
        std::copy(b.begin(), b.end(), v.frames[i].bytes.begin());
    }
    const u32 gn = r.u32v();
    need(gn == 0 || gn == fn, "GGHO given count does not match frames");
    v.given.reserve(gn);
    for (u32 i = 0; i < gn; ++i) {
        Session::Given g;
        const u8 has = r.u8v();
        need(has <= 1, "invalid GGHO heading flag");
        if (has) g.line_heading = gt3r::ee::F::raw(r.u32v());
        g.line_mode = r.u8v(), g.pit_flags = r.u8v();
        v.given.push_back(g);
    }
    const u32 hn = r.u32v();
    need(hn <= fn, "GGHO held count exceeds frames");
    v.held.reserve(hn);
    for (u32 i = 0; i < hn; ++i) {
        race::CarInput in;
        in.steer = std::bit_cast<float>(r.u32v());
        in.throttle = std::bit_cast<float>(r.u32v());
        in.brake = std::bit_cast<float>(r.u32v());
        const u8 flags = r.u8v();
        need((flags & ~0x1fu) == 0, "invalid GGHO input flags");
        in.handbrake = (flags & 1u) != 0;
        in.shift_up = (flags & 2u) != 0;
        in.shift_down = (flags & 4u) != 0;
        in.reverse = (flags & 8u) != 0;
        in.computer = (flags & 16u) != 0;
        in.steer_angle = std::bit_cast<float>(r.u32v());
        in.shift_lock = r.u8v();
        in.control = r.u8v();
        v.held.push_back(in);
    }
    v.license_run = r.bytes32(kMaxGhostBlobBytes);
    return v;
}

} // namespace

Bytes encode_ghost(const GhostChunk& v) {
    validate_ghost(v);
    Writer w;
    fixed_bytes(w, kGhostMagic.data(), kGhostMagic.size());
    w.u32v(2);
    w.u8v(v.best ? 1 : 0);
    if (v.best) write_lap(w, *v.best);
    w.u8v(v.current ? 1 : 0);
    if (v.current) write_lap(w, *v.current);
    w.bytes32(v.playing, kMaxGhostBlobBytes);
    w.u32v(v.at), w.s32v(v.counter), w.s32v(v.counter_at_start);
    w.u32v(std::bit_cast<u32>(v.start_v)), w.u8v(v.pit_flags);
    w.u8v(v.enabled), w.u8v(v.shown), w.u8v(v.pads), w.u8v(v.held);
    return w.finish();
}

GhostChunk parse_ghost(ByteSpan bytes) {
    Reader r(bytes);
    const Bytes magic = r.bytes(kGhostMagic.size());
    need(std::equal(magic.begin(), magic.end(), kGhostMagic.begin()), "bad GGHO magic");
    need(r.u32v() == 2, "unsupported GGHO version");
    const auto flag = [&] {
        const u8 n = r.u8v();
        need(n <= 1, "invalid GGHO flag");
        return n != 0;
    };
    GhostChunk v;
    if (flag()) v.best = read_lap(r);
    if (flag()) v.current = read_lap(r);
    v.playing = r.bytes32(kMaxGhostBlobBytes);
    v.at = r.u32v(), v.counter = r.s32v(), v.counter_at_start = r.s32v();
    v.start_v = std::bit_cast<float>(r.u32v()), v.pit_flags = r.u8v();
    v.enabled = flag(), v.shown = flag(), v.pads = flag(), v.held = flag();
    r.require_done("GGHO");
    validate_ghost(v);
    return v;
}

} // namespace gt4r::sim::suspend
