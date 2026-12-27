// GT4R suspend slot storage and file lifecycle tests (race/suspend_saves.h): real GT4SUSP1 checkpoints written through
// engine/gt3r's CheckpointStore with GT4's probe_checkpoint, covering per-disc paths, manual/background separation,
// run-id grouping, rotation, generation monotonicity, backup-first removal, quarantine, and injected I/O failures.

#include "test_framework.h"

#include "base/file.h"
#include "gt4r/race/suspend_checkpoint.h"
#include "gt4r/race/suspend_saves.h"
#include "sim/exact/suspend_container.h"

#include <algorithm>
#include <filesystem>
#include <limits>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace xs = gt3r::sim::exact::suspend;
using namespace gt4r;
using race::suspend::CheckpointProbe;
using race::suspend::CheckpointStore;
using race::suspend::FileOps;
using race::suspend::SaveKind;
using race::suspend::SlotPaths;
using race::suspend::SlotSource;
using race::suspend::SuspendSaves;
using gt3r::race::suspend::CheckpointFileState;

namespace {

std::string fresh_dir(const char* name) {
    const fs::path dir = fs::temp_directory_path() / name;
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    return dir.string();
}

sim::suspend::RaceSnapshot synthetic_snapshot(u64 steps = 120) {
    sim::suspend::RaceSnapshot s;
    s.global.steps = steps, s.global.run_steps = steps;
    s.global.gt4_rules = 1, s.global.random_state = 0x874D50, s.global.rng_r = 7;
    s.cars.resize(1);
    s.cars[0].block.base = 0x01000000;
    s.cars[0].body.car = 0;
    s.flow.cars.resize(1);
    s.flow.order = {0};
    s.flow.clock_running = 1;
    s.world.pace_kmh = {80.0f};
    return s;
}

Bytes make_checkpoint(u64 run_id, u64 saved_at, u64 generation, SaveKind kind = SaveKind::Manual, u8 flavor = 0) {
    const u64 tick = 120 + flavor;
    const sim::suspend::RaceSnapshot snap = synthetic_snapshot(tick);
    race::suspend::WriteMetadata meta;
    meta.identity.app_version = "0.2.2";
    meta.identity.created_unix_seconds = saved_at;
    meta.identity.tick_hz = 60;
    meta.creation_reason = kind == SaveKind::Background ? 2u : 1u;
    meta.generation = generation;
    meta.step_count = tick;
    meta.run_id = race::suspend::format_run_id(run_id);
    meta.display = "Tsukuba - lap 1";
    meta.launch.sequence = "solo_event";
    meta.launch.course = "tsukuba";
    meta.launch.car = "rx7_r_br_01";
    meta.launch.entries = {"rx7_r_br_01"};
    const Bytes record(128, u8(0x41 + flavor));
    const bool background = kind == SaveKind::Background;
    return race::suspend::write_checkpoint(snap, tick, record, meta, background ? 1 : 3,
                                           background ? xs::Compression::Zlib : xs::Compression::Zstd);
}

bool write_next(const SuspendSaves& saves, SaveKind kind, u64 run_id, u64 saved_at, u8 flavor = 0, std::string* err = nullptr) {
    const std::optional<u64> gen = saves.store(kind).next_generation();
    if (!gen) return false;
    return saves.store(kind).write(make_checkpoint(run_id, saved_at, *gen, kind, flavor), err);
}

Bytes corrupt_glch(ByteSpan file) {
    const std::vector<xs::DirectoryEntry> dir = xs::parse_container_directory(file, sim::suspend::kGt4Container);
    for (const xs::DirectoryEntry& e : dir) {
        if (e.type != xs::tag("GLCH")) continue;
        Bytes out(file.begin(), file.end());
        out[size_t(e.payload_offset)] ^= 0xFF;
        return out;
    }
    return Bytes(file.begin(), file.end());
}

Bytes read_bytes(const std::string& path) {
    const std::optional<Bytes> got = gt3r::read_host_file(path);
    CHECK(got.has_value());
    return got.value_or(Bytes{});
}

void put_bytes(const std::string& path, ByteSpan bytes) { CHECK(gt3r::write_host_file(path, bytes)); }

std::vector<std::string> names_in(const std::string& dir, const std::string& prefix = {}) {
    std::vector<std::string> out;
    if (!gt3r::host_is_directory(dir)) return out;
    for (const fs::directory_entry& e : fs::directory_iterator(dir)) {
        const std::string name = e.path().filename().string();
        if (prefix.empty() || name.rfind(prefix, 0) == 0) out.push_back(name);
    }
    std::sort(out.begin(), out.end());
    return out;
}

FileOps ops_with_copy_failure(const std::string& target, bool partial) {
    FileOps ops = gt3r::race::suspend::host_file_ops();
    auto real_copy = ops.copy_file;
    auto real_write = ops.write_file;
    ops.copy_file = [=](const std::string& from, const std::string& to) {
        if (to == target) {
            if (partial) {
                const std::optional<Bytes> in = gt3r::read_host_file(from);
                if (in && !in->empty()) real_write(to, ByteSpan(in->data(), in->size() / 2));
            }
            return false;
        }
        return real_copy(from, to);
    };
    return ops;
}

} // namespace

TEST(suspend_saves_paths_and_disc_isolation) {
    const std::string root = fresh_dir("gt4r-suspend-paths");
    const SlotPaths manual = race::suspend::suspend_slot_paths(root, "us200", SaveKind::Manual);
    const SlotPaths bg = race::suspend::suspend_slot_paths(root, "us200", SaveKind::Background);
    CHECK(manual.main == root + "/suspend/us200/race.gt4suspend");
    CHECK(manual.backup == manual.main + ".bak" && manual.temp == manual.main + ".tmp");
    CHECK(bg.main == root + "/suspend/us200/background.gt4suspend");
    CHECK(race::suspend::suspend_slot_paths(root + "/", "", SaveKind::Manual).main == root + "/suspend/race.gt4suspend");

    // Empty root or unsafe disc key produces empty paths.
    CHECK(race::suspend::suspend_slot_paths("", "us200", SaveKind::Manual).main.empty());
    CHECK(race::suspend::suspend_slot_paths(root, ".", SaveKind::Manual).main.empty());
    CHECK(race::suspend::suspend_slot_paths(root, "..", SaveKind::Manual).main.empty());
    CHECK(race::suspend::suspend_slot_paths(root, "a/b", SaveKind::Manual).main.empty());
    CHECK(race::suspend::suspend_slot_paths(root, "a\\b", SaveKind::Manual).main.empty());

    const SuspendSaves us(root, "us200");
    const SuspendSaves jp(root, "jp105");
    CHECK(write_next(us, SaveKind::Manual, 0x1111222233334444ull, 1000));
    CHECK(us.runs().size() == 1);
    CHECK(jp.runs().empty());
    CHECK(race::suspend::format_run_id(0x00123456789abcdeull) == "00123456789abcde");
}

TEST(suspend_saves_older_launch_is_never_a_recovery_candidate) {
    const std::string root = fresh_dir("gt4r-suspend-older");
    const SuspendSaves saves(root, "us200");
    const auto& store = saves.store(SaveKind::Manual);
    const auto& paths = store.paths();
    CHECK(write_next(saves, SaveKind::Manual, 11, 1000));
    const Bytes current = read_bytes(paths.main);
    // The list uses only the common launch prefix. Relabel that same payload to exercise the version boundary.
    const auto older = [&](u16 version, u16 ghost_version = 0) {
        const auto file = xs::parse_container(make_checkpoint(22, 2000, 9), sim::suspend::kGt4Container);
        std::vector<xs::WriteChunk> chunks;
        for (const auto& c : file.chunks) {
            const bool launch = c.type == xs::tag("GLCH");
            chunks.push_back({c.type, launch ? version : c.version, c.mandatory, c.compressed, c.payload});
        }
        if (ghost_version) chunks.push_back({xs::tag("GGHO"), ghost_version, false, true, Bytes{0x55}});
        return xs::write_container(chunks, 3, xs::Compression::Zstd, sim::suspend::kGt4Container);
    };

    for (u16 version : {1, 2}) {
        const Bytes file = older(version);
        put_bytes(paths.main, file);
        const auto scan = store.scan();
        CHECK(scan.main.state == CheckpointFileState::Invalid);
        CHECK(!scan.best() && !store.read());
        CHECK(!race::suspend::read_launch_shell(file));
        CHECK(saves.runs().empty());
        CHECK(saves.manual_holds_other(0) && saves.manual_holds_other(22));
        const auto list = saves.runs(race::suspend::RunList::IncludeOlder);
        CHECK(list.size() == 1);
        if (!list.empty()) {
            CHECK(list.front().older_format());
            CHECK(list.front().probe.resume->run_id == 22);
            CHECK(list.front().probe.resume->display_title == "Tsukuba - lap 1");
        }
        CHECK(saves.remove_run(22)); // Finishing a race only clears current saves.
        CHECK(read_bytes(paths.main) == file);
    }

    // A usable backup still wins, even one with an earlier generation than the older format.
    put_bytes(paths.backup, current);
    const auto recovered = saves.runs(race::suspend::RunList::IncludeOlder);
    CHECK(recovered.size() == 1 && !recovered.front().older_format() && recovered.front().source == SlotSource::Backup);
    CHECK(!saves.manual_holds_other(11));
    CHECK(store.remove());

    // With an older launch, only the ghost formats used alongside that version are recognized.
    for (u16 launch : {1, 2}) {
        for (u16 ghost : {1, 2, 3}) {
            put_bytes(paths.main, older(launch, ghost));
            CHECK(saves.runs(race::suspend::RunList::IncludeOlder).size() == (ghost <= launch ? 1u : 0u));
            CHECK(!store.read());
        }
    }
    put_bytes(paths.main, older(4));
    CHECK(saves.runs(race::suspend::RunList::IncludeOlder).empty());
    put_bytes(paths.main, corrupt_glch(older(1)));
    CHECK(saves.runs(race::suspend::RunList::IncludeOlder).empty());
    put_bytes(paths.main, older(1));
    CHECK(write_next(saves, SaveKind::Background, 33, 900));
    const auto both = saves.runs(race::suspend::RunList::IncludeOlder);
    CHECK(both.size() == 2 && !both.front().older_format() && both.back().older_format());
    CHECK(saves.remove_run(22, race::suspend::RunList::IncludeOlder));
    CHECK(!gt3r::host_path_exists(paths.main));
    CHECK(saves.runs().size() == 1);
}

TEST(suspend_saves_manual_background_and_run_id) {
    const std::string root = fresh_dir("gt4r-suspend-runs");
    const SuspendSaves saves(root, "us200");
    CHECK(saves.runs().empty() && !saves.manual_holds_other(0));
    const std::string empty_stamp = saves.stamp();

    CHECK(write_next(saves, SaveKind::Manual, 11, 1000));
    CHECK(saves.stamp() != empty_stamp);
    CHECK(write_next(saves, SaveKind::Background, 22, 2000));
    auto runs = saves.runs();
    CHECK(runs.size() == 2);
    if (runs.size() == 2) {
        CHECK(runs[0].kind == SaveKind::Background && runs[0].probe.resume->run_id == 22);
        CHECK(runs[1].kind == SaveKind::Manual && runs[1].probe.resume->run_id == 11);
    }
    CHECK(saves.manual_holds_other(0));
    CHECK(saves.manual_holds_other(22));
    CHECK(!saves.manual_holds_other(11));

    // Same run in both slots is offered once (newest wins).
    CHECK(write_next(saves, SaveKind::Background, 11, 3000));
    runs = saves.runs();
    CHECK(runs.size() == 1 && runs[0].kind == SaveKind::Background && runs[0].probe.resume->run_id == 11);

    // Same timestamp tie keeps Manual first.
    CHECK(write_next(saves, SaveKind::Manual, 11, 3000));
    runs = saves.runs();
    CHECK(runs.size() == 1 && runs[0].kind == SaveKind::Manual);

    // Manual save cleans up only its own older background save.
    saves.remove_background_of(11);
    runs = saves.runs();
    CHECK(runs.size() == 1 && runs[0].kind == SaveKind::Manual);
    CHECK(write_next(saves, SaveKind::Background, 22, 4000));
    saves.remove_background_of(11);
    CHECK(saves.runs().size() == 2);

    // remove_run drops the matching run (including .bak) and leaves other runs intact.
    CHECK(saves.remove_run(11));
    runs = saves.runs();
    CHECK(runs.size() == 1 && runs[0].probe.resume->run_id == 22);
    CHECK(saves.remove_run(22) && saves.runs().empty());
}

TEST(suspend_saves_confirm_current_manual_target) {
    const SuspendSaves saves(fresh_dir("gt4r-suspend-confirm"), "us200");
    const auto empty = saves.manual_target(11);
    CHECK(!empty.needs_confirmation({}));
    CHECK(write_next(saves, SaveKind::Manual, 22, 1000));
    const auto other = saves.manual_target(11);
    CHECK(other.needs_confirmation(empty));
    CHECK(!saves.manual_target(11).needs_confirmation(other));
    CHECK(!saves.manual_target(22).needs_confirmation(empty));

    // The slot changed while the replacement question was open.
    CHECK(write_next(saves, SaveKind::Manual, 22, 2000));
    CHECK(saves.manual_target(11).needs_confirmation(other));
    CHECK(saves.remove_run(22));
    CHECK(write_next(saves, SaveKind::Manual, 33, 3000));
    const auto different = saves.manual_target(11);
    CHECK(different.next_generation == other.next_generation);
    CHECK(different.needs_confirmation(other));
}

TEST(suspend_saves_rotation_and_generation_monotonicity) {
    const std::string root = fresh_dir("gt4r-suspend-rotate");
    const SlotPaths paths = race::suspend::suspend_slot_paths(root, "us200", SaveKind::Manual);

    std::vector<std::string> events;
    FileOps ops = gt3r::race::suspend::host_file_ops();
    auto real_write = ops.write_file;
    auto real_copy = ops.copy_file;
    auto real_rename = ops.rename_file;
    ops.write_file = [&](const std::string& p, ByteSpan b) {
        if (p == paths.temp) events.push_back("write");
        return real_write(p, b);
    };
    ops.copy_file = [&](const std::string& from, const std::string& to) {
        events.push_back("copy");
        return real_copy(from, to);
    };
    ops.rename_file = [&](const std::string& from, const std::string& to) {
        events.push_back("rename");
        return real_rename(from, to);
    };

    const SuspendSaves saves(root, "us200", ops);
    const CheckpointStore& store = saves.store(SaveKind::Manual);
    const Bytes g1 = make_checkpoint(11, 1000, 1, SaveKind::Manual, 1);
    const Bytes g2 = make_checkpoint(11, 1001, 2, SaveKind::Manual, 2);
    const Bytes g3_bad = corrupt_glch(make_checkpoint(11, 1002, 3, SaveKind::Manual, 3));
    const Bytes g4 = make_checkpoint(11, 1003, 4, SaveKind::Manual, 4);

    std::string err;
    CHECK(store.write(g1, &err));
    CHECK(read_bytes(paths.main) == g1 && !gt3r::host_path_exists(paths.backup) && !gt3r::host_path_exists(paths.temp));
    events.clear();
    CHECK(store.write(g2, &err));
    CHECK((events == std::vector<std::string>{"write", "copy", "rename"}));
    CHECK(read_bytes(paths.main) == g2 && read_bytes(paths.backup) == g1);
    // Stale generation is rejected without touching disk.
    CHECK(!store.write(g1, &err));
    CHECK(read_bytes(paths.main) == g2 && read_bytes(paths.backup) == g1);

    // Corrupt GLCH in generation-3 main: Invalid, recovers backup 1 (written before g2), and still floors next_generation() at 4.
    put_bytes(paths.main, g3_bad);
    const auto scan = store.scan();
    CHECK(scan.main.state == CheckpointFileState::Invalid && scan.main.context && scan.main.context->generation == 3);
    CHECK(scan.best() == SlotSource::Backup);
    const auto got = store.read();
    CHECK(got && got->source == SlotSource::Backup && got->context.generation == 1 && got->bytes == g1);
    CHECK(store.next_generation() == std::optional<u64>(4));
    // Writing generation 4 quarantines the corrupt main and preserves valid backup 1.
    CHECK(store.write(g4, &err));
    CHECK(read_bytes(paths.main) == g4 && read_bytes(paths.backup) == g1);
    const auto kept = names_in(paths.dir, "race.gt4suspend.unreadable");
    CHECK(kept.size() == 1);
    if (!kept.empty()) CHECK(read_bytes(paths.dir + "/" + kept[0]) == g3_bad);

    // Generation rollover (UINT64_MAX) is rejected cleanly.
    const std::string rollover_root = fresh_dir("gt4r-suspend-rollover");
    const SlotPaths rpaths = race::suspend::suspend_slot_paths(rollover_root, "us200", SaveKind::Manual);
    CHECK(gt3r::host_make_dir(rpaths.dir));
    const Bytes max_gen = make_checkpoint(99, 2000, std::numeric_limits<u64>::max());
    put_bytes(rpaths.main, max_gen);
    const SuspendSaves rsaves(rollover_root, "us200");
    CHECK(!rsaves.store(SaveKind::Manual).next_generation().has_value());
    CHECK(!rsaves.store(SaveKind::Manual).write(g1, &err));
    CHECK(err.find("wrap") != std::string::npos);
    CHECK(read_bytes(rpaths.main) == max_gen);
}

TEST(suspend_saves_io_failures_and_quarantine) {
    // 1. Write/close failure on .tmp preserves main and .bak and removes .tmp.
    {
        const std::string root = fresh_dir("gt4r-suspend-write-fail");
        const SlotPaths paths = race::suspend::suspend_slot_paths(root, "us200", SaveKind::Manual);
        const SuspendSaves prep(root, "us200");
        const Bytes g1 = make_checkpoint(1, 1000, 1, SaveKind::Manual, 1);
        const Bytes g2 = make_checkpoint(1, 1001, 2, SaveKind::Manual, 2);
        CHECK(prep.store(SaveKind::Manual).write(g1) && prep.store(SaveKind::Manual).write(g2));
        FileOps ops = gt3r::race::suspend::host_file_ops();
        auto real_write = ops.write_file;
        ops.write_file = [&](const std::string& p, ByteSpan b) {
            if (p == paths.temp) {
                (void)real_write(p, b);
                return false;
            }
            return real_write(p, b);
        };
        std::string err;
        CHECK(!SuspendSaves(root, "us200", ops).store(SaveKind::Manual).write(make_checkpoint(1, 1002, 3), &err));
        CHECK(read_bytes(paths.main) == g2 && read_bytes(paths.backup) == g1 && !gt3r::host_path_exists(paths.temp));
    }

    // 2. ENOSPC during .bak copy removes partial .bak and .tmp and leaves main untouched.
    {
        const std::string root = fresh_dir("gt4r-suspend-enospc");
        const SlotPaths paths = race::suspend::suspend_slot_paths(root, "us200", SaveKind::Manual);
        const SuspendSaves prep(root, "us200");
        const Bytes g1 = make_checkpoint(1, 1000, 1);
        CHECK(prep.store(SaveKind::Manual).write(g1));
        std::string err;
        CHECK(!SuspendSaves(root, "us200", ops_with_copy_failure(paths.backup, true))
                   .store(SaveKind::Manual)
                   .write(make_checkpoint(1, 1001, 2), &err));
        CHECK(err.find("backup") != std::string::npos);
        CHECK(read_bytes(paths.main) == g1 && !gt3r::host_path_exists(paths.backup) && !gt3r::host_path_exists(paths.temp));
    }

    // 3. Rename failure after .bak copy removes .tmp and leaves main and .bak recoverable.
    {
        const std::string root = fresh_dir("gt4r-suspend-rename-fail");
        const SlotPaths paths = race::suspend::suspend_slot_paths(root, "us200", SaveKind::Manual);
        const SuspendSaves prep(root, "us200");
        const Bytes g1 = make_checkpoint(1, 1000, 1);
        CHECK(prep.store(SaveKind::Manual).write(g1));
        FileOps ops = gt3r::race::suspend::host_file_ops();
        ops.rename_file = [](const std::string&, const std::string&) { return false; };
        std::string err;
        const SuspendSaves saves(root, "us200", ops);
        CHECK(!saves.store(SaveKind::Manual).write(make_checkpoint(1, 1001, 2), &err));
        CHECK(read_bytes(paths.main) == g1 && read_bytes(paths.backup) == g1 && !gt3r::host_path_exists(paths.temp));
        const auto got = saves.store(SaveKind::Manual).read();
        CHECK(got && got->source == SlotSource::Main && got->bytes == g1);
    }

    // 4. Post-rename read-back corruption fails, recovers .bak, and quarantines main on next write.
    {
        const std::string root = fresh_dir("gt4r-suspend-post-rename");
        const SlotPaths paths = race::suspend::suspend_slot_paths(root, "us200", SaveKind::Manual);
        const SuspendSaves prep(root, "us200");
        const Bytes g1 = make_checkpoint(1, 1000, 1, SaveKind::Manual, 1);
        const Bytes g2 = make_checkpoint(1, 1001, 2, SaveKind::Manual, 2);
        const Bytes g3 = make_checkpoint(1, 1002, 3, SaveKind::Manual, 3);
        const Bytes g2_bad = corrupt_glch(g2);
        CHECK(prep.store(SaveKind::Manual).write(g1));
        FileOps ops = gt3r::race::suspend::host_file_ops();
        auto real_rename = ops.rename_file;
        ops.rename_file = [&](const std::string& from, const std::string& to) {
            const bool ok = real_rename(from, to);
            if (ok && from == paths.temp) put_bytes(to, g2_bad);
            return ok;
        };
        std::string err;
        CHECK(!SuspendSaves(root, "us200", ops).store(SaveKind::Manual).write(g2, &err));
        CHECK(err.find("read back") != std::string::npos);
        CHECK(read_bytes(paths.backup) == g1);
        const auto got = prep.store(SaveKind::Manual).read();
        CHECK(got && got->source == SlotSource::Backup && got->bytes == g1);
        CHECK(prep.store(SaveKind::Manual).next_generation() == std::optional<u64>(3));
        CHECK(prep.store(SaveKind::Manual).write(g3, &err));
        CHECK(read_bytes(paths.main) == g3 && read_bytes(paths.backup) == g1);
        const auto kept = names_in(paths.dir, "race.gt4suspend.unreadable");
        CHECK(kept.size() == 1);
        if (!kept.empty()) CHECK(read_bytes(paths.dir + "/" + kept[0]) == g2_bad);
    }

    // 5. Quarantine copy fallback (rename refused) succeeds; double failure aborts cleanly.
    {
        const std::string root = fresh_dir("gt4r-suspend-quarantine-copy");
        const SlotPaths paths = race::suspend::suspend_slot_paths(root, "us200", SaveKind::Manual);
        const SuspendSaves prep(root, "us200");
        const Bytes g1 = make_checkpoint(1, 1000, 1);
        const Bytes g2 = make_checkpoint(1, 1001, 2);
        const Bytes g2_bad = corrupt_glch(g2);
        const Bytes g3 = make_checkpoint(1, 1002, 3);
        CHECK(prep.store(SaveKind::Manual).write(g1) && prep.store(SaveKind::Manual).write(g2));
        put_bytes(paths.main, g2_bad);
        FileOps copy_ops = gt3r::race::suspend::host_file_ops();
        auto real_rename = copy_ops.rename_file;
        copy_ops.rename_file = [&](const std::string& from, const std::string& to) {
            if (to.find(".unreadable") != std::string::npos) return false;
            return real_rename(from, to);
        };
        std::string err;
        CHECK(SuspendSaves(root, "us200", copy_ops).store(SaveKind::Manual).write(g3, &err));
        const auto kept = names_in(paths.dir, "race.gt4suspend.unreadable");
        CHECK(kept.size() == 1);
        if (!kept.empty()) CHECK(read_bytes(paths.dir + "/" + kept[0]) == g2_bad);
        CHECK(read_bytes(paths.main) == g3 && read_bytes(paths.backup) == g1);

        // Copy fallback failure: partial copy removed, original corrupt main and valid backup untouched.
        const std::string root2 = fresh_dir("gt4r-suspend-quarantine-fail");
        const SlotPaths p2 = race::suspend::suspend_slot_paths(root2, "us200", SaveKind::Manual);
        const SuspendSaves prep2(root2, "us200");
        CHECK(prep2.store(SaveKind::Manual).write(g1) && prep2.store(SaveKind::Manual).write(g2));
        put_bytes(p2.main, g2_bad);
        FileOps fail_ops = gt3r::race::suspend::host_file_ops();
        auto real_rename2 = fail_ops.rename_file;
        auto real_copy2 = fail_ops.copy_file;
        auto real_write2 = fail_ops.write_file;
        fail_ops.rename_file = [&](const std::string& from, const std::string& to) {
            if (to.find(".unreadable") != std::string::npos) return false;
            return real_rename2(from, to);
        };
        fail_ops.copy_file = [&](const std::string& from, const std::string& to) {
            if (to.find(".unreadable") != std::string::npos) {
                real_write2(to, ByteSpan(g2_bad.data(), g2_bad.size() / 2));
                return false;
            }
            return real_copy2(from, to);
        };
        CHECK(!SuspendSaves(root2, "us200", fail_ops).store(SaveKind::Manual).write(g3, &err));
        CHECK(read_bytes(p2.main) == g2_bad && read_bytes(p2.backup) == g1 && !gt3r::host_path_exists(p2.temp));
        CHECK(names_in(p2.dir, "race.gt4suspend.unreadable").empty());
    }

    // 6. Stale .tmp, double corruption, and corrupt .bak quarantine before reuse.
    {
        const std::string root = fresh_dir("gt4r-suspend-stale-and-double");
        const SlotPaths paths = race::suspend::suspend_slot_paths(root, "us200", SaveKind::Manual);
        CHECK(gt3r::host_make_dir(paths.dir));
        put_bytes(paths.temp, Bytes{'t'});
        const SuspendSaves saves(root, "us200");
        CHECK(!saves.store(SaveKind::Manual).read().has_value());
        const Bytes g1 = make_checkpoint(1, 1000, 1);
        CHECK(saves.store(SaveKind::Manual).write(g1));
        CHECK(read_bytes(paths.main) == g1 && !gt3r::host_path_exists(paths.temp));

        const Bytes bad_bak{'b', 'a', 'k'};
        put_bytes(paths.backup, bad_bak);
        const Bytes g2 = make_checkpoint(1, 1001, 2);
        CHECK(saves.store(SaveKind::Manual).write(g2));
        CHECK(read_bytes(paths.main) == g2 && read_bytes(paths.backup) == g1);
        const auto kept_bak = names_in(paths.dir, "race.gt4suspend.bak.unreadable");
        CHECK(kept_bak.size() == 1);
        if (!kept_bak.empty()) CHECK(read_bytes(paths.dir + "/" + kept_bak[0]) == bad_bak);

        const std::string root2 = fresh_dir("gt4r-suspend-both-corrupt");
        const SlotPaths p2 = race::suspend::suspend_slot_paths(root2, "us200", SaveKind::Manual);
        CHECK(gt3r::host_make_dir(p2.dir));
        const Bytes bm{'m'}, bb{'b'};
        put_bytes(p2.main, bm);
        put_bytes(p2.backup, bb);
        CHECK(!SuspendSaves(root2, "us200").store(SaveKind::Manual).read().has_value());
        CHECK(read_bytes(p2.main) == bm && read_bytes(p2.backup) == bb);
    }
}

TEST(suspend_saves_remove_backup_first) {
    const std::string root = fresh_dir("gt4r-suspend-remove");
    const SlotPaths paths = race::suspend::suspend_slot_paths(root, "us200", SaveKind::Manual);
    const SuspendSaves prep(root, "us200");
    CHECK(write_next(prep, SaveKind::Manual, 5, 1000, 1));
    CHECK(write_next(prep, SaveKind::Manual, 5, 1001, 2));
    put_bytes(paths.temp, Bytes{'x'});

    std::vector<std::string> removed;
    FileOps ops = gt3r::race::suspend::host_file_ops();
    auto real_remove = ops.remove_file;
    ops.remove_file = [&](const std::string& p) {
        if (p == paths.temp) removed.push_back("tmp");
        else if (p == paths.backup) removed.push_back("bak");
        else if (p == paths.main) removed.push_back("main");
        return real_remove(p);
    };
    CHECK(SuspendSaves(root, "us200", ops).store(SaveKind::Manual).remove());
    CHECK((removed == std::vector<std::string>{"tmp", "bak", "main"}));
    CHECK(names_in(paths.dir).empty());

    // If removing .main fails, .bak is already gone so the older checkpoint cannot come back.
    CHECK(write_next(prep, SaveKind::Manual, 5, 1002, 3));
    CHECK(write_next(prep, SaveKind::Manual, 5, 1003, 4));
    FileOps block_main = gt3r::race::suspend::host_file_ops();
    auto real_remove2 = block_main.remove_file;
    block_main.remove_file = [&](const std::string& p) { return p != paths.main && real_remove2(p); };
    std::string err;
    CHECK(!SuspendSaves(root, "us200", block_main).store(SaveKind::Manual).remove(&err));
    CHECK(!err.empty());
    CHECK(!gt3r::host_path_exists(paths.backup));
    CHECK(prep.store(SaveKind::Manual).scan().main.state == CheckpointFileState::StructurallyValid);
}
