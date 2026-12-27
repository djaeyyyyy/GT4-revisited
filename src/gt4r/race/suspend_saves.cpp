#include "gt4r/race/suspend_saves.h"

#include "base/file.h"
#include "gt4r/race/suspend_checkpoint.h"

#include <algorithm>
#include <cstdio>

namespace gt4r::race::suspend {
namespace {

using gt3r::race::suspend::SlotScan;

bool safe_disc_key(const std::string& disc_key) {
    if (disc_key.empty()) return true;
    if (disc_key == "." || disc_key == "..") return false;
    return disc_key.find('/') == std::string::npos && disc_key.find('\\') == std::string::npos;
}

u64 run_of(const CheckpointProbe& p) { return p.resume ? p.resume->run_id : 0; }

const CheckpointProbe* best_probe(const SlotScan& scan, RunList list, SlotSource* source = nullptr) {
    std::optional<SlotSource> best = scan.best();
    if (!best && list == RunList::IncludeOlder) {
        if (scan.main.resume) best = SlotSource::Main;
        else if (scan.backup.resume) best = SlotSource::Backup;
    }
    if (!best) return nullptr;
    if (source) *source = *best;
    return *best == SlotSource::Main ? &scan.main : &scan.backup;
}

} // namespace

SlotPaths suspend_slot_paths(const std::string& user_data_dir, const std::string& disc_key, SaveKind kind) {
    if (user_data_dir.empty() || !safe_disc_key(disc_key)) return {};
    const char last = user_data_dir.back();
    std::string dir = user_data_dir + (last == '/' || last == '\\' ? "" : "/") + "suspend";
    if (!disc_key.empty()) dir += "/" + disc_key;
    return gt3r::race::suspend::slot_paths(dir, kind == SaveKind::Manual ? "race.gt4suspend" : "background.gt4suspend");
}

std::string format_run_id(u64 run_id) {
    char hex[17];
    std::snprintf(hex, sizeof hex, "%016llx", (unsigned long long)run_id);
    return hex;
}

SuspendSaves::SuspendSaves(const std::string& user_data_dir, const std::string& disc_key, FileOps ops)
    : manual_(gt4r::race::suspend::suspend_slot_paths(user_data_dir, disc_key, SaveKind::Manual), ops, probe_checkpoint),
      background_(gt4r::race::suspend::suspend_slot_paths(user_data_dir, disc_key, SaveKind::Background), ops, probe_checkpoint) {}

std::vector<SuspendedRun> SuspendSaves::runs(RunList list) const {
    std::vector<SuspendedRun> out;
    for (SaveKind kind : {SaveKind::Manual, SaveKind::Background}) {
        SuspendedRun r;
        r.kind = kind;
        const SlotScan scan = store(kind).scan();
        if (const CheckpointProbe* p = best_probe(scan, list, &r.source); p && p->identity && p->context && p->resume) {
            r.probe = *p;
            out.push_back(std::move(r));
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const SuspendedRun& a, const SuspendedRun& b) {
        if (a.older_format() != b.older_format()) return !a.older_format();
        return a.probe.identity->created_unix_seconds > b.probe.identity->created_unix_seconds;
    });
    if (out.size() == 2 && run_of(out[0].probe) != 0 && run_of(out[0].probe) == run_of(out[1].probe)) out.pop_back();
    return out;
}

ManualSaveTarget SuspendSaves::manual_target(u64 run_id) const {
    const SlotScan scan = manual_.scan();
    ManualSaveTarget target{CheckpointStore::next_generation(scan), std::nullopt};
    const CheckpointProbe* p = best_probe(scan, RunList::IncludeOlder);
    if (p && (p->state == gt3r::race::suspend::CheckpointFileState::Invalid || run_id == 0 || run_of(*p) != run_id))
        target.replacing_run = run_of(*p);
    return target;
}

bool SuspendSaves::remove_run(u64 run_id, RunList list) const {
    bool ok = true;
    for (SaveKind kind : {SaveKind::Manual, SaveKind::Background}) {
        const SlotScan scan = store(kind).scan();
        // The slot's backup goes with it: an earlier moment of this run, or a race the player chose to replace.
        if (const CheckpointProbe* p = best_probe(scan, list); p && run_of(*p) == run_id) ok = store(kind).remove() && ok;
    }
    return ok;
}

void SuspendSaves::remove_background_of(u64 run_id) const {
    const SlotScan scan = background_.scan();
    if (const CheckpointProbe* p = best_probe(scan, RunList::Current); p && run_of(*p) == run_id) background_.remove();
}

std::string SuspendSaves::stamp() const {
    std::string out;
    for (const SlotPaths* p : {&manual_.paths(), &background_.paths()}) {
        for (const std::string& f : {p->main, p->backup}) {
            if (f.empty()) {
                out += "-;";
                continue;
            }
            out += gt3r::host_path_exists(f) ? std::to_string(gt3r::host_file_mtime(f).value_or(0)) + ";" : "-;";
        }
    }
    return out;
}

} // namespace gt4r::race::suspend
