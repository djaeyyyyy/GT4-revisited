#include "gt4r/race/suspend_ux.h"

#include "formats/text/charset.h"

#include <cstdio>
#include <ctime>
#include <set>

namespace gt4r::race::suspend {

std::string suspend_display_text(std::string_view game_text, const gt3r::text::JisTable* jis) {
    // Pass raw UTF-8 ASCII/Latin bytes safely while converting GT game escapes/EUC-JP via the shared engine table.
    // If game_text already contains valid multi-byte UTF-8 without JIS table, keep valid UTF-8 sequences intact;
    // otherwise delegate to game_text_to_utf8 so unmapped/truncated sequences deterministically become U+FFFD.
    bool valid_utf8 = true;
    for (size_t i = 0; i < game_text.size();) {
        const u8 b = u8(game_text[i]);
        if (b == 0) {
            game_text = game_text.substr(0, i);
            break;
        }
        if (b < 0x80) {
            ++i;
            continue;
        }
        if (jis) {
            valid_utf8 = false;
            break;
        }
        size_t need = 0;
        u32 cp = 0;
        if ((b & 0xE0) == 0xC0) need = 2, cp = b & 0x1F;
        else if ((b & 0xF0) == 0xE0) need = 3, cp = b & 0x0F;
        else if ((b & 0xF8) == 0xF0) need = 4, cp = b & 0x07;
        else {
            valid_utf8 = false;
            break;
        }
        if (i + need > game_text.size()) {
            valid_utf8 = false;
            break;
        }
        for (size_t k = 1; k < need; ++k) {
            const u8 c = u8(game_text[i + k]);
            if ((c & 0xC0) != 0x80) {
                valid_utf8 = false;
                break;
            }
            cp = (cp << 6) | (c & 0x3F);
        }
        if (!valid_utf8 || (need == 2 && cp < 0x80) || (need == 3 && cp < 0x800) || (need == 4 && cp < 0x10000) ||
            cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
            valid_utf8 = false;
            break;
        }
        i += need;
    }
    if (!jis && valid_utf8) return std::string(game_text);
    return gt3r::text::game_text_to_utf8(game_text, jis);
}

std::string elapsed_text(u64 steps, u32 hz) {
    if (hz == 0) hz = 60;
    const u64 total_s = steps / hz;
    const u64 h = total_s / 3600;
    const u64 m = (total_s % 3600) / 60;
    const u64 s = total_s % 60;
    char buf[32];
    if (h > 0) std::snprintf(buf, sizeof buf, "%llu:%02llu:%02llu", (unsigned long long)h, (unsigned long long)m, (unsigned long long)s);
    else std::snprintf(buf, sizeof buf, "%llu:%02llu", (unsigned long long)m, (unsigned long long)s);
    return buf;
}

std::string clock_text_u64(u64 unix_seconds) {
    if (unix_seconds == 0) return {};
    const std::time_t t = std::time_t(unix_seconds);
    std::tm utc{};
#if defined(_WIN32)
    if (gmtime_s(&utc, &t) != 0) return {};
#else
    if (!gmtime_r(&t, &utc)) return {};
#endif
    char buf[64];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d UTC", utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                  utc.tm_hour, utc.tm_min);
    return buf;
}

std::array<u8, 32> sha256_array(const std::string& hex) {
    std::array<u8, 32> out{};
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < out.size() && i * 2 + 1 < hex.size(); ++i) {
        const int hi = nib(hex[i * 2]), lo = nib(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return {};
        out[i] = u8(hi * 16 + lo);
    }
    return out;
}

u64 parse_run_id_hex(std::string_view hex) {
    if (hex.size() != 16) return 0;
    u64 id = 0;
    for (char ch : hex) {
        u64 digit = 0;
        if (ch >= '0' && ch <= '9') digit = u64(ch - '0');
        else if (ch >= 'a' && ch <= 'f') digit = u64(10 + ch - 'a');
        else if (ch >= 'A' && ch <= 'F') digit = u64(10 + ch - 'A');
        else return 0;
        id = (id << 4) | digit;
    }
    return id;
}

std::string run_title(const SuspendedRun& run) {
    if (run.probe.resume && !run.probe.resume->display_title.empty()) return run.probe.resume->display_title;
    if (run.probe.resume && !run.probe.resume->course_display_label.empty()) return run.probe.resume->course_display_label;
    return "Suspended race";
}

std::string run_detail(const SuspendedRun& run) {
    std::string out;
    if (run.probe.context) {
        out = elapsed_text(run.probe.context->checkpoint_tick, run.probe.context->steps_per_second);
        if (run.probe.context->laps > 0) out += "  " + std::to_string(run.probe.context->laps) + " laps";
    }
    const bool bg = run.kind == SaveKind::Background;
    out += out.empty() ? (bg ? "Auto-saved" : "Manual save") : (bg ? "  (auto-saved)" : "  (manual save)");
    if (run.source == SlotSource::Backup) out += "  (backup)";
    if (run.probe.identity && run.probe.identity->created_unix_seconds > 0) {
        const std::string when = clock_text_u64(run.probe.identity->created_unix_seconds);
        if (!when.empty()) out += "  " + when;
    }
    return out;
}

const char* failure_message(FailureKind kind) {
    switch (kind) {
    case FailureKind::SaveWriteFailed:
        return "The race could not be saved.";
    case FailureKind::SaveDiskFull:
        return "Not enough space to save the race.";
    case FailureKind::UnsupportedMode:
        return "This race can't be suspended.";
    case FailureKind::CareerMovedOn:
        return "Your game has moved on since this race was saved.";
    case FailureKind::SaveMissing:
        return "Its saved game is missing.";
    case FailureKind::IncompatibleBuild:
        return "Saved by another version of GT4 Revisited.";
    case FailureKind::IncompatibleDisc:
        return "Saved with a different disc.";
    case FailureKind::IncompatibleMods:
        return "Your mods have changed since this race was saved.";
    case FailureKind::CorruptCheckpoint:
        return "This save is damaged.";
    case FailureKind::RestoreFailed:
        return "The race could not be resumed.";
    }
    return "The race could not be resumed.";
}

bool valid_launch_context(const gt3r::sim::exact::suspend::Context& context, const sim::suspend::LaunchShell& launch,
                          std::string* error) {
    static const std::set<std::string> sequences = {"single_race", "time_trial", "freerun",     "practice",    "solo_event",
                                                    "championship", "license",   "license_race", "mission",   "machinetest",
                                                    "photo_drive",  "qualify"};
    if (sequences.count(launch.sequence) == 0) {
        if (error) *error = failure_message(FailureKind::UnsupportedMode);
        return false;
    }
    if (launch.course.empty() || launch.car.empty()) {
        if (error) *error = failure_message(FailureKind::CorruptCheckpoint);
        return false;
    }
    if (launch.sequence == "machinetest" && (launch.machine_test < 1 || launch.machine_test > 3)) {
        if (error) *error = failure_message(FailureKind::CorruptCheckpoint);
        return false;
    }
    if (context.car_count == 0 || (!launch.entries.empty() && launch.entries.size() != context.car_count)) {
        if (error) *error = failure_message(FailureKind::CorruptCheckpoint);
        return false;
    }
    if (!context.course_label.empty() && context.course_label != launch.course) {
        if (error) *error = failure_message(FailureKind::CorruptCheckpoint);
        return false;
    }
    return true;
}

} // namespace gt4r::race::suspend
