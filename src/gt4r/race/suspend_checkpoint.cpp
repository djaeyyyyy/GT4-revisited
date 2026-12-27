// The GT4SUSP1 checkpoint's assembly and strict parse (docs/formats/suspend.md). Every consistency rule that does
// not need a live race is enforced here, so the restore path can trust the parts it rebuilds from.

#include "gt4r/race/suspend_checkpoint.h"

#include <array>

namespace gt4r::race::suspend {

namespace {

[[noreturn]] void fail(const char* message) { throw gt3r::FormatError(std::string("GT4SUSP1: ") + message); }
void need(bool ok, const char* message) {
    if (!ok) fail(message);
}

constexpr std::array<xs::ChunkTag, 6> kRequiredChunks = {
    xs::tag("GTID"), xs::tag("GCTX"), xs::tag("GRCP"), xs::tag("GSNP"), xs::tag("GRTX"), xs::tag("GLCH"),
};
constexpr std::array<xs::ChunkTag, 3> kOptionalChunks = {
    xs::tag("GPNT"), xs::tag("GBRN"), xs::tag("GGHO"),
};

constexpr u16 kLaunchVersion = 3;

constexpr u16 chunk_version(xs::ChunkTag tag) {
    if (tag == xs::tag("GLCH")) return kLaunchVersion;
    return tag == xs::tag("GGHO") ? 2 : 1;
}

bool is_known_chunk(xs::ChunkTag t) {
    for (xs::ChunkTag x : kRequiredChunks)
        if (x == t) return true;
    for (xs::ChunkTag x : kOptionalChunks)
        if (x == t) return true;
    return false;
}

// Only the slot list inspects older launch headers. A race and its ghost always restore together, at the current versions.
template <class ChunkLike> void validate_envelope(const std::vector<ChunkLike>& chunks, u16 launch_version = kLaunchVersion) {
    for (const ChunkLike& chunk : chunks) {
        const bool known = is_known_chunk(chunk.type);
        need(!chunk.mandatory || known, "unknown mandatory checkpoint chunk");
        if (!known) continue;
        const u16 expected = chunk.type == xs::tag("GLCH") ? launch_version : chunk_version(chunk.type);
        // GLCH 1 had the first ghost format. GLCH 2 was used with both.
        if (launch_version < kLaunchVersion && chunk.type == xs::tag("GGHO")) {
            need(chunk.version == 1 || (launch_version == 2 && chunk.version == 2), "unsupported checkpoint ghost schema");
        } else need(chunk.version == expected, "unsupported checkpoint chunk schema");
    }
    for (xs::ChunkTag tag : kRequiredChunks) {
        unsigned count = 0;
        for (const ChunkLike& chunk : chunks) count += chunk.type == tag;
        need(count == 1, "required checkpoint chunk missing or duplicated");
    }
    for (xs::ChunkTag tag : kOptionalChunks) {
        unsigned count = 0;
        for (const ChunkLike& chunk : chunks) count += chunk.type == tag;
        need(count <= 1, "optional checkpoint chunk duplicated");
    }
}

void validate_context(const xs::Context& c) {
    need(c.steps_per_second == 50 || c.steps_per_second == 60, "unsupported step rate");
    need(c.checkpoint_tick == c.input_prefix_frame_count && c.checkpoint_tick == c.snapshot_tick, "context tick facts disagree");
    need(c.creation_reason >= 1 && c.creation_reason <= 3, "creation reason out of range");
}

u64 parse_run_id_hex(const std::string& s) {
    if (s.size() != 16) return 0;
    u64 id = 0;
    for (char ch : s) {
        u64 digit = 0;
        if (ch >= '0' && ch <= '9') digit = u64(ch - '0');
        else if (ch >= 'a' && ch <= 'f') digit = u64(10 + ch - 'a');
        else if (ch >= 'A' && ch <= 'F') digit = u64(10 + ch - 'A');
        else return 0;
        id = (id << 4) | digit;
    }
    return id;
}

xs::ResumeMetadata make_resume(const std::string& display, const std::string& run_id, const sim::suspend::LaunchShell& launch, u8 origin) {
    xs::ResumeMetadata r;
    r.display_title = display;
    r.course_display_label = launch.course;
    r.player_car_display_label = launch.car;
    r.origin = origin;
    r.run_id = parse_run_id_hex(run_id);
    return r;
}

xs::Context make_context(const WriteMetadata& meta, u64 checkpoint_tick, u64 race_hash, u32 car_count, u32 steps_per_second) {
    xs::Context c;
    c.checkpoint_tick = checkpoint_tick;
    c.steps_per_second = steps_per_second;
    c.course_label = meta.launch.course;
    c.event_label = meta.launch.race;
    c.player_car_label = meta.launch.car;
    c.player_entry_index = 0; // entry 0 the player's, by the shell's canonical order
    c.car_count = car_count;
    c.laps = meta.launch.laps;
    c.checkpoint_hash = race_hash;
    c.input_prefix_frame_count = meta.step_count;
    c.snapshot_tick = checkpoint_tick;
    c.creation_reason = u8(meta.creation_reason);
    c.generation = meta.generation;
    return c;
}

} // namespace

Bytes write_checkpoint(const sim::suspend::RaceSnapshot& snapshot_state, u64 checkpoint_tick, ByteSpan record,
                       const WriteMetadata& meta, int compression_level, xs::Compression compression) {
    need(!record.empty(), "canonical record empty");
    need(meta.step_count == checkpoint_tick, "step count and snapshot tick disagree");
    need(meta.creation_reason >= 1 && meta.creation_reason <= 3, "creation reason out of range");
    need(!meta.run_id.empty(), "run id empty");
    const u32 steps_per_second = snapshot_state.global.step_rate_fifty ? 50u : 60u;
    need(meta.identity.tick_hz == 0 || meta.identity.tick_hz == steps_per_second, "identity tick rate disagrees with snapshot");
    u32 feature_flags = meta.feature_flags;
    if (!meta.best_run.empty()) {
        const sim::suspend::BestRunChunk br = sim::suspend::parse_best_run(meta.best_run);
        if (meta.launch.best_run_ms > 0) need(br.total_ms == meta.launch.best_run_ms, "GBRN total time disagrees with GLCH");
        feature_flags |= sim::suspend::kFeatureGhost;
    }
    need(meta.launch.ghost_ms <= 0 || !meta.ghost.empty(), "missing GGHO");
    if (!meta.ghost.empty()) {
        const sim::suspend::GhostChunk gh = sim::suspend::parse_ghost(meta.ghost);
        need((gh.best ? gh.best->ms : -1) == meta.launch.ghost_ms, "GGHO lap time disagrees with GLCH");
        feature_flags |= sim::suspend::kFeatureGhost;
    }
    need((feature_flags & ~sim::suspend::kKnownFeatureFlags) == 0, "unknown snapshot feature flag");
    const u64 race_hash = sim::suspend::snapshot_hash(snapshot_state);
    const Bytes gsnp = sim::suspend::encode_snapshot(snapshot_state, checkpoint_tick, race_hash, feature_flags);
    const xs::Context context = make_context(meta, checkpoint_tick, race_hash, u32(snapshot_state.cars.size()), steps_per_second);

    std::vector<xs::WriteChunk> chunks;
    auto put = [&](xs::ChunkTag tag, Bytes payload, bool compress, bool mandatory = true) {
        xs::WriteChunk c;
        c.type = tag;
        c.version = chunk_version(tag);
        c.compress = compress;
        c.mandatory = mandatory;
        c.decoded = std::move(payload);
        chunks.push_back(std::move(c));
    };
    put(xs::tag("GTID"), xs::encode_identity(meta.identity), false);
    put(xs::tag("GCTX"), xs::encode_context(context), false);
    // GRCP before GSNP: the canonical prefix first, so a reader streaming the container meets the race's causes before
    // its state. Both compress: a long run's log is large and repetitive, the snapshot dense but not random.
    put(xs::tag("GRCP"), Bytes(record.begin(), record.end()), true);
    put(xs::tag("GSNP"), gsnp, true);
    {
        // GRTX: the display line and the run's id, length-prefixed UTF-8.
        xs::Writer w;
        w.str32(meta.display);
        w.str32(meta.run_id);
        put(xs::tag("GRTX"), w.finish(), false);
    }
    put(xs::tag("GLCH"), sim::suspend::encode_launch_shell(meta.launch), true);
    if (meta.paint) put(xs::tag("GPNT"), xs::encode_paint_metadata(*meta.paint), false, false);
    if (!meta.best_run.empty()) put(xs::tag("GBRN"), meta.best_run, true, false);
    if (!meta.ghost.empty()) put(xs::tag("GGHO"), meta.ghost, true, false);
    return xs::write_container(chunks, compression_level, compression, sim::suspend::kGt4Container);
}

Checkpoint parse_checkpoint(ByteSpan file) {
    xs::Container container = xs::parse_container(file, sim::suspend::kGt4Container);
    validate_envelope(container.chunks);
    Checkpoint out;
    out.identity = xs::parse_identity(container.require(xs::tag("GTID")).payload);
    out.context = xs::parse_context(container.require(xs::tag("GCTX")).payload);
    validate_context(out.context);
    for (xs::ReadChunk& c : container.chunks) // (moved: a long race's log is large; the envelope holds exactly one)
        if (c.type == xs::tag("GRCP")) out.record = std::move(c.payload);
    need(!out.record.empty(), "canonical record empty");
    out.snapshot = sim::suspend::parse_snapshot(container.require(xs::tag("GSNP")).payload);
    {
        xs::Reader r(container.require(xs::tag("GRTX")).payload);
        out.display = r.str32();
        out.run_id = r.str32();
        r.require_done("GRTX");
    }
    need(!out.run_id.empty(), "run id empty");
    out.launch = sim::suspend::parse_launch_shell(container.require(xs::tag("GLCH")).payload);
    if (const xs::ReadChunk* c = container.find(xs::tag("GPNT"))) out.paint = xs::parse_paint_metadata(c->payload);
    if (const xs::ReadChunk* c = container.find(xs::tag("GBRN"))) {
        const sim::suspend::BestRunChunk br = sim::suspend::parse_best_run(c->payload);
        if (out.launch.best_run_ms > 0) need(br.total_ms == out.launch.best_run_ms, "GBRN total time mismatch");
        out.best_run = c->payload;
    }
    need(out.launch.ghost_ms <= 0 || container.find(xs::tag("GGHO")), "missing GGHO");
    if (const xs::ReadChunk* c = container.find(xs::tag("GGHO"))) {
        const sim::suspend::GhostChunk gh = sim::suspend::parse_ghost(c->payload);
        need((gh.best ? gh.best->ms : -1) == out.launch.ghost_ms, "GGHO lap time mismatch");
        out.ghost = c->payload;
    }
    need((out.snapshot.feature_flags & ~sim::suspend::kKnownFeatureFlags) == 0, "unknown snapshot feature flag");
    // The consistency the restore path relies on before it spends a reconstruction.
    need(out.context.snapshot_tick == out.snapshot.checkpoint_tick, "snapshot tick mismatch");
    need(out.context.checkpoint_tick == out.snapshot.checkpoint_tick, "context tick mismatch");
    need(out.context.checkpoint_hash == out.snapshot.race_hash, "race hash mismatch");
    need(out.context.checkpoint_hash == sim::suspend::snapshot_hash(out.snapshot.state), "snapshot hash mismatch");
    need(out.context.car_count == out.snapshot.car_count, "car count mismatch");
    const u32 snapshot_hz = out.snapshot.state.global.step_rate_fifty ? 50u : 60u;
    need(out.context.steps_per_second == snapshot_hz, "step rate mismatch");
    need(out.identity.tick_hz == 0 || out.identity.tick_hz == snapshot_hz, "identity tick rate mismatch");
    if (!out.launch.sequence.empty())
        need(out.launch.entries.empty() || out.launch.entries.size() == out.snapshot.car_count, "entry count mismatch");
    out.resume = make_resume(out.display, out.run_id, out.launch, out.context.creation_reason);
    return out;
}

gt3r::race::suspend::CheckpointProbe probe_checkpoint(ByteSpan file) {
    // The structural scan: directory envelope + required small chunks (GTID/GCTX/GRTX/GLCH), without inflating GRCP/GSNP/
    // GBRN/GGHO. Never throws; if GCTX decoded cleanly before another small chunk failed, probe.context is retained so the
    // store can still floor the next generation.
    gt3r::race::suspend::CheckpointProbe probe;
    std::vector<xs::DirectoryEntry> directory;
    u16 version = kLaunchVersion;
    try {
        directory = xs::parse_container_directory(file, sim::suspend::kGt4Container);
        for (const auto& entry : directory)
            if (entry.type == xs::tag("GLCH") && (entry.version == 1 || entry.version == 2)) version = entry.version;
        validate_envelope(directory, version);
    } catch (const std::exception& e) {
        probe.state = gt3r::race::suspend::CheckpointFileState::Invalid;
        probe.error = e.what();
        return probe;
    }
    bool have_id = false, have_ctx = false, have_tx = false, have_launch = false;
    std::string display, run_id;
    sim::suspend::LaunchShell launch;
    std::string first_error;
    auto record_error = [&](const std::string& msg) {
        if (first_error.empty()) first_error = msg;
    };
    for (const xs::DirectoryEntry& entry : directory) {
        if (entry.type != xs::tag("GTID") && entry.type != xs::tag("GCTX") && entry.type != xs::tag("GRTX") && entry.type != xs::tag("GLCH"))
            continue;
        try {
            const Bytes payload = xs::decode_container_chunk(file, entry, sim::suspend::kGt4Container);
            if (entry.type == xs::tag("GTID")) {
                probe.identity = xs::parse_identity(payload);
                have_id = true;
            } else if (entry.type == xs::tag("GCTX")) {
                xs::Context ctx = xs::parse_context(payload);
                validate_context(ctx);
                probe.context = std::move(ctx);
                have_ctx = true;
            } else if (entry.type == xs::tag("GRTX")) {
                xs::Reader r(payload);
                display = r.str32();
                run_id = r.str32();
                r.require_done("GRTX");
                need(!run_id.empty(), "run id empty");
                have_tx = true;
            } else {
                if (version == kLaunchVersion) launch = sim::suspend::parse_launch_shell(payload);
                else {
                    // The five leading labels are common to all three layouts. No older race state is reconstructed.
                    xs::Reader r(payload);
                    launch.sequence = r.str32(), launch.course = r.str32(), launch.race = r.str32(), launch.game = r.str32(), launch.car = r.str32();
                }
                have_launch = true;
            }
        } catch (const std::exception& e) {
            record_error(e.what());
        }
    }
    if (!first_error.empty() || !have_id || !have_ctx || !have_tx || !have_launch) {
        probe.state = gt3r::race::suspend::CheckpointFileState::Invalid;
        probe.error = !first_error.empty() ? first_error : "GT4SUSP1: required metadata chunk missing";
        return probe;
    }
    if (!launch.sequence.empty() && !launch.entries.empty() && launch.entries.size() != probe.context->car_count) {
        probe.state = gt3r::race::suspend::CheckpointFileState::Invalid;
        probe.error = "GT4SUSP1: entry count mismatch";
        return probe;
    }
    if (probe.identity->tick_hz != 0 && probe.identity->tick_hz != probe.context->steps_per_second) {
        probe.state = gt3r::race::suspend::CheckpointFileState::Invalid;
        probe.error = "GT4SUSP1: identity tick rate mismatch";
        return probe;
    }
    if (version != kLaunchVersion) {
        // A readable summary lets the player identify an old save and protects it from unprompted replacement.
        // Keep it invalid for recovery so even a newer generation cannot displace a usable backup.
        probe.state = gt3r::race::suspend::CheckpointFileState::Invalid;
        probe.error = "GT4SUSP1: unsupported checkpoint chunk schema";
        if (parse_run_id_hex(run_id) && launch.course == probe.context->course_label && launch.car == probe.context->player_car_label)
            probe.resume = make_resume(display, run_id, launch, probe.context->creation_reason);
        return probe;
    }
    probe.resume = make_resume(display, run_id, launch, probe.context->creation_reason);
    probe.state = gt3r::race::suspend::CheckpointFileState::StructurallyValid;
    return probe;
}

std::optional<sim::suspend::LaunchShell> read_launch_shell(ByteSpan file) {
    try {
        const std::vector<xs::DirectoryEntry> directory = xs::parse_container_directory(file, sim::suspend::kGt4Container);
        validate_envelope(directory);
        for (const xs::DirectoryEntry& entry : directory) {
            if (entry.type == xs::tag("GLCH"))
                return sim::suspend::parse_launch_shell(xs::decode_container_chunk(file, entry, sim::suspend::kGt4Container));
        }
    } catch (const std::exception&) {
    }
    return std::nullopt;
}

} // namespace gt4r::race::suspend
