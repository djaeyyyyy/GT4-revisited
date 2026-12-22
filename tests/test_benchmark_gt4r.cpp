// Unit tests for GT4R's RunMode integration with --benchmark.

#include "test_framework.h"

#include "gt4r/settings/run_mode.h"

#include "base/benchmark_core.h"

namespace {

gt4r::settings::RunMode mode_of(std::vector<std::string> args) {
    return gt4r::settings::RunMode::of(args, [](const char*) -> const char* { return nullptr; });
}

} // namespace

TEST(benchmark_run_mode_flags) {
    const auto r = mode_of({"disc.iso", "--benchmark", "lap.gt4replay", "--benchmark-out", "out.json", "--benchmark-warmup", "30",
                            "--benchmark-timeout", "60", "--benchmark-settings", "canonical", "--benchmark-music", "off",
                            "--msaa", "4", "--render-scale", "1.0"});
    CHECK(r.windowless);
    CHECK(r.scripted);
    CHECK(!r.pictures);

    const auto visible = mode_of({"disc.iso", "--benchmark", "lap.gt4replay", "--benchmark-out", "out.json", "--visible"});
    CHECK(!visible.windowless);
    CHECK(!visible.scripted);

    std::string err;
    const auto cfg = gt3r::benchmark::parse_run_config(
        {"--benchmark", "lap.gt4replay", "--benchmark-out", "out.json", "--benchmark-warmup", "10"}, &err);
    CHECK(err.empty());
    CHECK(cfg.has_value());
    CHECK(cfg->replay_path == "lap.gt4replay");
    CHECK(cfg->output_path == "out.json");
    CHECK(cfg->warmup_frames == 10);
    CHECK(!cfg->explicit_pace);
}
