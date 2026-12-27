#include "gt4r/app/benchmark.h"

#include "gt4r/app/app.h"
#include "gt4r/disc/disc.h"
#include "gt4r/settings/video.h"

#include "audio/audio_engine.h"
#include "audio/voice_mixer.h"
#include "base/build_info.h"
#include "base/file.h"
#include "formats/json.h"
#include "gt4r_version.h"
#include "render/gpu_context.h"
#include "vfs/mod_manifest.h"
#include "vfs/vfs.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace gt4r {
namespace {

using gt3r::json::Value;

Value num(double v) { return Value::of_number(v); }
Value str(std::string v) { return Value::of_string(std::move(v)); }
Value boolean(bool v) { return Value::parse(v ? "true" : "false"); }
Value empty_array() { return Value::parse("[]"); }

const char* car_detail_name(settings::CarDetail d) {
    switch (d) {
    case settings::CarDetail::Original: return "original";
    case settings::CarDetail::High: return "high";
    case settings::CarDetail::Full: return "full";
    }
    return "original";
}

const char* smoke_name(settings::SmokePicture s) {
    switch (s) {
    case settings::SmokePicture::Automatic: return "auto";
    case settings::SmokePicture::Full: return "full";
    case settings::SmokePicture::Smaller: return "smaller";
    }
    return "auto";
}

const char* reflection_method_name(settings::CarReflections r) {
    switch (r) {
    case settings::CarReflections::Automatic: return "auto";
    case settings::CarReflections::PerPixel: return "pixel";
    case settings::CarReflections::PerTriangle: return "triangle";
    }
    return "auto";
}

const char* scenery_sort_name(settings::ScenerySort s) {
    switch (s) {
    case settings::ScenerySort::Automatic: return "auto";
    case settings::ScenerySort::On: return "on";
    case settings::ScenerySort::Off: return "off";
    }
    return "auto";
}

Value stats_json(const bench::TimingStats& s) {
    Value o = Value::empty_object();
    o.set("samples", num(double(s.samples)));
    o.set("mean_ms", num(s.mean_ms));
    o.set("min_ms", num(s.min_ms));
    o.set("max_ms", num(s.max_ms));
    o.set("p50_ms", num(s.p50_ms));
    o.set("p95_ms", num(s.p95_ms));
    o.set("p99_ms", num(s.p99_ms));
    o.set("one_percent_low_ms", num(s.one_percent_low_ms));
    o.set("over_16_7ms", num(double(s.over_16_7ms)));
    o.set("over_33_3ms", num(double(s.over_33_3ms)));
    return o;
}

Value video_json(const settings::Video& v) {
    Value o = Value::empty_object();
    o.set("fullscreen", boolean(v.fullscreen));
    o.set("vsync", boolean(v.vsync));
    o.set("frame_rate_target", str(gt3r::render::frame_rate_word(v.frame_rate_target)));
    o.set("msaa", v.msaa ? num(double(*v.msaa)) : str("auto"));
    o.set("anisotropy", num(double(v.anisotropy)));
    o.set("texture_compression", boolean(v.texture_compression));
    o.set("render_scale", v.render_scale ? num(*v.render_scale) : str("auto"));
    o.set("dynamic_resolution", boolean(v.dynamic_resolution));
    o.set("car_detail", v.car_detail ? str(car_detail_name(*v.car_detail)) : str("auto"));
    o.set("generate_mod_lods", boolean(v.generate_mod_lods));
    o.set("draw_distance", str(v.draw_distance == settings::DrawDistance::Unlimited ? "unlimited" : "original"));
    o.set("showroom_wheels", boolean(v.showroom_wheels));
    o.set("sharp_menu_models", boolean(v.sharp_menu_models));
    o.set("smoke_picture", str(smoke_name(v.smoke_picture)));
    o.set("car_reflection_method", str(reflection_method_name(v.car_reflections)));
    o.set("scenery_sort", str(scenery_sort_name(v.scenery_sort)));
    o.set("gamma", num(v.gamma));
    o.set("aspect", str(v.aspect == gt3r::platform::Aspect::Wide      ? "16:9"
                        : v.aspect == gt3r::platform::Aspect::Classic ? "4:3"
                                                                      : "fill"));
    o.set("gpu", str(v.gpu == settings::Gpu::Gles         ? "gles"
                     : v.gpu == settings::Gpu::GlesDriver ? "gles_driver"
                     : v.gpu == settings::Gpu::Off        ? "off"
                                                          : "auto"));
    return o;
}

bool env_active(const char* name) {
    const char* e = SDL_getenv(name);
    return e && *e && std::strcmp(e, "0") != 0;
}

Value environment_json() {
    Value o = Value::empty_object();
    const char* names[] = {"GT4R_PROFILE", "GT4R_VISIBLE", "GT4R_HEADLESS", "GT4R_RACE", "GT4R_MENU", "GT4R_VIEWER",
                           "SDL_RENDER_DRIVER", "SDL_GPU_DRIVER", "SDL_AUDIO_DRIVER"};
    Value ignored = empty_array();
    for (const char* name : names) {
        const bool active = env_active(name);
        o.set(name, boolean(active));
        if (active && std::strcmp(name, "GT4R_RACE") == 0) ignored.push(str(name));
    }
    o.set("ignored_in_benchmark", std::move(ignored));
    return o;
}

Value mods_json(App& app) {
    Value out = Value::empty_object();
    const gt3r::vfs::StructuralModManifest manifest =
        gt3r::vfs::structural_mod_manifest(app.vfs() ? app.vfs()->mods() : std::vector<gt3r::ModInfo>{});
    Value active = empty_array();
    for (const gt3r::vfs::StructuralModManifestEntry& m : manifest.active) {
        Value item = Value::empty_object();
        item.set("id", str(m.id));
        item.set("name", str(m.name));
        item.set("version", str(m.version));
        item.set("priority", num(double(m.priority)));
        item.set("files", num(double(m.files)));
        item.set("cars", num(double(m.cars)));
        item.set("makers", num(double(m.makers)));
        item.set("courses", num(double(m.courses)));
        item.set("events", num(double(m.events)));
        item.set("liveries", num(double(m.liveries)));
        item.set("textures", num(double(m.textures)));
        item.set("pcsx2_textures", num(double(m.pcsx2_textures)));
        item.set("wheels", num(double(m.wheels)));
        active.push(std::move(item));
    }
    out.set("active_count", num(double(manifest.active.size())));
    out.set("manifest_sha256", str(manifest.sha256));
    out.set("manifest_kind", str(gt3r::vfs::StructuralModManifest::kKind));
    out.set("active", std::move(active));
    return out;
}

} // namespace

std::optional<BenchmarkSession::Config> BenchmarkSession::parse(const std::vector<std::string>& args) {
    std::string error;
    std::optional<Config> c = bench::parse_run_config(args, &error);
    if (!error.empty()) throw std::invalid_argument(error);
    return c;
}

void BenchmarkSession::note_input_lock(bool subsystems_disabled, bool filter_installed) {
    input_subsystems_disabled_ = subsystems_disabled;
    input_filter_installed_ = filter_installed;
}

void BenchmarkSession::note_playback_start(const bench::ReplayFacts& facts, bool skip_first_idle_frame) {
    if (started_) return;
    started_ = true;
    skip_first_idle_frame_ = skip_first_idle_frame;
    replay_ = facts;
}

void BenchmarkSession::note_sim_ticks(int ticks) {
    if (started_ && ticks > 0) pending_sim_ticks_ += ticks;
}

void BenchmarkSession::note_frame(std::uint64_t frame_start_ns, std::uint64_t frame_end_ns, double frame_ms, double update_ms, double render_ms,
                                  double present_ms, float render_scale) {
    if (!started_) return;
    if (skip_first_idle_frame_) {
        skip_first_idle_frame_ = false;
        if (pending_sim_ticks_ == 0) return;
    }
    const int sim_ticks = pending_sim_ticks_;
    pending_sim_ticks_ = 0;
    if (!render_scale_seen_) {
        render_scale_seen_ = true;
        render_scale_first_ = render_scale_last_ = render_scale_min_ = render_scale_max_ = render_scale;
    } else {
        render_scale_last_ = render_scale;
        render_scale_min_ = std::min(render_scale_min_, render_scale);
        render_scale_max_ = std::max(render_scale_max_, render_scale);
        render_scale_held_ = render_scale_held_ && render_scale == render_scale_first_;
    }
    samples_.push_back({frame_ms, update_ms, render_ms, present_ms, sim_ticks, frame_start_ns, frame_end_ns});
}

void BenchmarkSession::finish(std::optional<bool> exact_match, unsigned playback_frames) {
    if (complete_) return;
    complete_ = true;
    exact_match_known_ = exact_match.has_value();
    exact_match_ = exact_match.value_or(false);
    playback_frames_ = playback_frames;
}

void BenchmarkSession::fail(std::string error) {
    if (error_.empty()) error_ = std::move(error);
    complete_ = true;
}

bool BenchmarkSession::check_timeout(std::uint64_t now_ns) {
    if (!first_frame_ns_) first_frame_ns_ = now_ns;
    if (complete_ || config_.timeout_s <= 0 || double(now_ns - first_frame_ns_) / 1e9 < config_.timeout_s) return false;
    char why[64];
    std::snprintf(why, sizeof why, "benchmark timed out after %.0f s", config_.timeout_s);
    fail(why);
    return true;
}

bool BenchmarkSession::valid() const { return verdict(bench::summarize_frame_times(samples_, config_.warmup_frames)).first; }

std::pair<bool, std::string> BenchmarkSession::verdict(const bench::FrameTimingSummary& sum) const {
    if (!complete_) return {false, error_.empty() ? "benchmark incomplete" : error_};
    bench::CompletionInput in;
    in.started = started_;
    in.exact_match_known = exact_match_known_;
    in.exact_match = exact_match_;
    in.input_frames = replay_.input_frames;
    in.consumed_frames = playback_frames_;
    in.exact_record_frames = replay_.exact_record_frames;
    in.samples = samples_.size();
    in.warmup_frames = config_.warmup_frames;
    in.measured_frames = sum.measured_frames;
    in.measured_sim_ticks = sum.sim_ticks;
    in.input_subsystems_disabled = input_subsystems_disabled_;
    in.input_filter_installed = input_filter_installed_;
    in.render_scale_held = render_scale_seen_ && render_scale_held_;
    in.one_tick_per_frame =
        !samples_.empty() && std::all_of(samples_.begin(), samples_.end(), [](const bench::FrameTimingSample& s) { return s.sim_ticks == 1; });
    in.error = error_;
    const bench::CompletionResult r = bench::validate_completion(in);
    return {r.valid, r.error};
}

bool BenchmarkSession::write_result(App& app) const {
    const bench::FrameTimingSummary sum = bench::summarize_frame_times(samples_, config_.warmup_frames);
    const auto [ok_valid, error] = verdict(sum);
    const bool input_locked = input_subsystems_disabled_ && input_filter_installed_;
    const bool scale_held = render_scale_seen_ && render_scale_held_;
    const bool one_tick_per_frame =
        !samples_.empty() && std::all_of(samples_.begin(), samples_.end(), [](const bench::FrameTimingSample& s) { return s.sim_ticks == 1; });
    const bool fixed_forward = started_ && exact_match_known_ && exact_match_ && one_tick_per_frame &&
                               replay_.input_frames == playback_frames_ && replay_.exact_record_frames == playback_frames_ &&
                               samples_.size() == playback_frames_ && sum.sim_ticks == sum.measured_frames;
    const bool canonical = config_.settings_profile == bench::SettingsProfile::Canonical;

    Value root = Value::empty_object();
    root.set("schema_version", num(1));
    root.set("valid", boolean(ok_valid));
    root.set("error", str(error));

    Value b = Value::empty_object();
    b.set("replay_path", str(config_.replay_path));
    b.set("warmup_frames", num(double(config_.warmup_frames)));
    b.set("rendered_frames", num(double(sum.playback_frames)));
    b.set("measured_frames", num(double(sum.measured_frames)));
    b.set("measured_sim_ticks", num(double(sum.sim_ticks)));
    b.set("elapsed_wall_ms", num(sum.elapsed_wall_ms));
    b.set("mean_fps", num(sum.mean_fps));
    b.set("fixed_forward_playback", boolean(fixed_forward));
    b.set("input_locked", boolean(input_locked));
    b.set("dynamic_resolution_held", boolean(scale_held));
    b.set("pace", str(config_.pace));
    b.set("explicit_pace", boolean(config_.explicit_pace));
    b.set("settings_profile", str(bench::settings_profile_name(config_.settings_profile)));
    b.set("music_mode", str(bench::music_mode_name(config_.music_mode)));
    Value writes = Value::empty_object();
    writes.set("config", str("blocked"));
    b.set("profile_writes", std::move(writes));
    Value lock = Value::empty_object();
    lock.set("subsystems_disabled", boolean(input_subsystems_disabled_));
    lock.set("event_filter_installed", boolean(input_filter_installed_));
    b.set("input_lock", std::move(lock));
    Value scale = Value::empty_object();
    scale.set("held", boolean(scale_held));
    scale.set("first", num(render_scale_first_));
    scale.set("last", num(render_scale_last_));
    scale.set("min", num(render_scale_min_));
    scale.set("max", num(render_scale_max_));
    b.set("render_scale_evidence", std::move(scale));
    root.set("benchmark", std::move(b));

    Value timing = Value::empty_object();
    timing.set("frame", stats_json(sum.frame));
    timing.set("update", stats_json(sum.update));
    timing.set("render", stats_json(sum.render));
    timing.set("present", stats_json(sum.present));
    root.set("timing", std::move(timing));

    Value replay = Value::empty_object();
    replay.set("course", str(replay_.course));
    replay.set("car", str(replay_.car));
    replay.set("input_frames", num(double(replay_.input_frames)));
    replay.set("exact_record_frames", num(double(replay_.exact_record_frames)));
    replay.set("consumed_frames", num(double(playback_frames_)));
    replay.set("tick_hz", num(replay_.tick_hz));
    replay.set("exact_playback_matches", boolean(exact_match_));
    replay.set("end_state_check", str("world_record_positions"));
    root.set("replay", std::move(replay));

    Value cfg = Value::empty_object();
    cfg.set("profile", str(bench::settings_profile_name(config_.settings_profile)));
    cfg.set("pinned", boolean(canonical));
    cfg.set("video", video_json(app.video()));
    Value sources = Value::empty_object();
    sources.set("video", str(canonical ? "canonical" : "inherited"));
    sources.set("msaa", str(config_.msaa_override ? "cli" : canonical ? "canonical" : "inherited"));
    sources.set("render_scale", str(config_.render_scale_override ? "cli" : canonical ? "canonical" : "inherited"));
    sources.set("renderer", str(!config_.renderer_override.empty() ? "cli" : canonical ? "canonical" : "inherited"));
    cfg.set("sources", std::move(sources));
    cfg.set("environment", environment_json());
    root.set("configuration", std::move(cfg));

    const gt3r::BuildInfo& bi = gt3r::build_info();
    Value sys = Value::empty_object();
    sys.set("version", str(GT4R_VERSION));
    sys.set("git_commit", str(bi.source.revision));
    sys.set("git_dirty", boolean(bi.source.state != gt3r::TreeState::Clean));
    sys.set("git_dirty_known", boolean(bi.source.state != gt3r::TreeState::Unknown && !bi.source.revision.empty()));
    sys.set("platform", str(SDL_GetPlatform()));
    sys.set("windowless", boolean(app.windowless()));
    sys.set("renderer", str(app.renderer() ? SDL_GetRendererName(app.renderer()) : ""));
    sys.set("dynamic_resolution_configured", boolean(app.video().dynamic_resolution));
    if (gt3r::render::GpuContext* gpu = app.gpu()) {
        sys.set("render_scale", num(gpu->render_scale()));
        sys.set("msaa", num(gpu->msaa()));
        sys.set("anisotropy", num(gpu->sampler_anisotropy()));
        sys.set("gpu_backend", str(gpu->gles() ? "gles" : gpu->driver_name() ? gpu->driver_name() : ""));
        sys.set("texture_compression_active", boolean(gpu->texture_compression()));
    }
    sys.set("audio_device", str(app.audio().output_device().empty() ? "default" : app.audio().output_device()));
    root.set("system", std::move(sys));

    if (Disc* disc = app.disc()) {
        const DiscInfo& info = disc->info();
        Value d = Value::empty_object();
        d.set("serial", str(info.serial));
        d.set("version", str(info.version));
        d.set("video", str(info.video));
        d.set("region", str(info.region));
        d.set("digest", str(info.digest));
        d.set("modified", boolean(info.modified));
        root.set("disc", std::move(d));
    }
    root.set("mods", mods_json(app));

    const std::string text = root.dump();
    const std::string tmp = config_.output_path + ".tmp";
    const bool ok = gt3r::write_host_file(tmp, ByteSpan(reinterpret_cast<const u8*>(text.data()), text.size())) &&
                    gt3r::host_rename(tmp, config_.output_path);
    if (!ok) gt3r::host_remove(tmp);
    return ok;
}

} // namespace gt4r
