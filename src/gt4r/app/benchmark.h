#pragma once

// Deterministic replay benchmark (--benchmark).
// Reuses the shared engine's base/benchmark_core.h and base/frame_stats.h.
// App owns one session; RaceScreen marks playback start/end and simulation ticks,
// and App::iterate feeds wall-time frame samples.

#include "base/benchmark_core.h"
#include "base/frame_stats.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gt4r {

class App;
namespace bench = gt3r::benchmark;

class BenchmarkSession {
public:
    using Config = bench::RunConfig;

    // Nullopt when args contain no --benchmark. Throws std::invalid_argument for a malformed request.
    static std::optional<Config> parse(const std::vector<std::string>& args);
    explicit BenchmarkSession(Config c) : config_(std::move(c)) {}

    const Config& config() const { return config_; }
    bool playback_started() const { return started_; }
    bool complete() const { return complete_; }

    void note_input_lock(bool subsystems_disabled, bool filter_installed);
    void note_playback_start(const bench::ReplayFacts& facts, bool skip_first_idle_frame = true);
    void note_sim_ticks(int ticks);
    void note_frame(std::uint64_t frame_start_ns, std::uint64_t frame_end_ns, double frame_ms, double update_ms, double render_ms,
                    double present_ms, float render_scale);
    void finish(std::optional<bool> exact_match, unsigned playback_frames);
    void fail(std::string error);
    // Past --benchmark-timeout since the first frame, unfinished: fails the run and returns true.
    bool check_timeout(std::uint64_t now_ns);
    // Whether write_result() records "valid": true.
    bool valid() const;

    // Writes the schema-versioned result atomically (temp file + rename). False on I/O failure.
    bool write_result(App& app) const;

private:
    std::pair<bool, std::string> verdict(const bench::FrameTimingSummary& sum) const;

    Config config_;
    bench::ReplayFacts replay_;
    std::vector<bench::FrameTimingSample> samples_;
    std::string error_;
    unsigned playback_frames_ = 0;
    int pending_sim_ticks_ = 0;
    bool started_ = false, skip_first_idle_frame_ = false, complete_ = false;
    bool exact_match_known_ = false, exact_match_ = false;
    bool input_subsystems_disabled_ = false, input_filter_installed_ = false;
    bool render_scale_seen_ = false, render_scale_held_ = true;
    float render_scale_first_ = 0, render_scale_last_ = 0, render_scale_min_ = 0, render_scale_max_ = 0;
    std::uint64_t first_frame_ns_ = 0;
};

} // namespace gt4r
