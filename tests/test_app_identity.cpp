// The app's name where a player or a log reader sees it (src/gt4r/app/app_identity.h). No game data.

#include "test_framework.h"

#include "gt4r/app/app_identity.h"
#include "gt4r/app/launcher.h"
#include "gt4r/net/identity.h"
#include "gt4r/race/replay_effects.h"
#include "gt4r/settings/video.h"
#include "base/build_info.h"
#include "base/config.h"
#include "base/file.h"
#include "formats/json.h"
#include "game/gt_save.h"
#include "net/session.h"
#include "render/device_test.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string>
#include <string_view>

TEST(app_identity_names_the_engine) {
    gt4r::name_the_engine();
    CHECK(gt3r::app_identity().name == "GT4 Revisited");
    CHECK(gt3r::app_identity().version == GT4R_VERSION);
    CHECK(gt4r::log_file_name(false) == "gt4r.log");
    CHECK(gt4r::log_file_name(true) == "gt4r.prev.log");
    // A host of this app tells a player with an older copy to update this app, and the lobby says it in its own words.
    const std::string text = gt3r::net::protocol_mismatch(gt3r::net::kProtocolVersion - 1);
    CHECK(text.find("Please update GT4 Revisited") != std::string::npos);
    CHECK(text.find("GT3") == std::string::npos);
    CHECK(gt4r::net::refusal_text(text, false) == "The host has a newer version of the game: this copy must be updated.");
    gt3r::set_app_identity({});
}

// The log starts with what the app was built from (the engine's base/build_info.h): this tree, then the engine's.
TEST(app_log_names_both_trees) {
    gt4r::name_the_engine();
    const std::string s = gt3r::log_file::session_header();
    CHECK(s.rfind("GT4 Revisited " GT4R_VERSION "\nCopyright (c) 2026 Matthew Pulsipher and the GT4 Revisited contributors\n", 0) == 0);
    const gt3r::BuildInfo& b = gt3r::build_info();
    CHECK(b.source.upstream == "github.com/matt-pulsipher/GT4-revisited" && b.engine.upstream == "github.com/matt-pulsipher/GT3-revisited");
    CHECK(b.engine.copyright == "Copyright (c) 2026 Matthew Pulsipher and the GT3 Revisited contributors");
    CHECK(b.has_engine);
    const size_t revision = s.find("\nRevision:        " + b.source.revision_text() + "\n");
    const size_t engine = s.find("\nEngine revision: " + b.engine.revision_text() + "\n");
    CHECK(revision != std::string::npos && engine != std::string::npos && revision < engine);
    CHECK(b.source.revision.empty() || b.source.revision != b.engine.revision);
    CHECK(std::count(s.begin(), s.end(), '\n') <= 20);
    gt3r::set_app_identity({});
}

TEST(attribution_survives_rebranding) {
    auto b = gt3r::build_info();
    b.source.repository = "github.com/example/another-app";
    b.engine.repository = "github.com/example/another-engine";
    CHECK(b.source.fork() && b.engine.fork());
    CHECK(b.attribution.project == "GT4R" && b.attribution.verifies(b.source));
    CHECK(b.engine_attribution.project == "GT3R" && b.engine_attribution.verifies(b.engine));
    CHECK(!b.attribution.verifies(b.engine));
    const auto text = gt3r::format_build_info(b, "Another App", "1.0");
    CHECK(text.starts_with("Another App 1.0\n" + b.source.copyright));
    CHECK(text.find(b.source.upstream) != std::string::npos);
    CHECK(text.find(b.engine.upstream) != std::string::npos);
    auto changed = b.source;
    changed.upstream = changed.repository;
    CHECK(!b.attribution.verifies(changed));
    changed = b.source;
    changed.copyright.clear();
    CHECK(!b.attribution.verifies(changed));
    auto policy = b.attribution;
    policy.preserve_authorship = false;
    CHECK(!policy.verifies(b.source));
    policy = b.attribution;
    ++policy.schema;
    CHECK(!policy.verifies(b.source));
    policy = b.attribution;
    policy.project = "AnotherApp";
    CHECK(!policy.verifies(b.source));
    policy = b.attribution;
    policy.digest.clear();
    CHECK(!policy.verifies(b.source));
}

// A portable.ini beside a macOS app bundle, not inside it: the folder holding gt4r.app from SDL's base path (the engine's
// app_bundle_folder, which user_data_dir reads).
TEST(app_folder_beside_the_bundle) {
    CHECK(gt3r::game::app_bundle_folder("/Volumes/Stick/GT4R/gt4r.app/Contents/Resources/") == "/Volumes/Stick/GT4R/");
    CHECK(gt3r::game::app_bundle_folder("/Applications/GT4 Revisited.app/Contents/Resources/") == "/Applications/");
    CHECK(gt3r::game::app_bundle_folder("/Users/me/build/").empty());        // a plain executable's folder
    CHECK(gt3r::game::app_bundle_folder("C:\\Games\\GT4R\\").empty());
    CHECK(gt3r::game::app_bundle_folder(".app/Contents/Resources/").empty());
}

// A launcher that installs the game's releases (app/launcher.h): RECOMPLAUNCHER=1 says it started the game, and the folder it
// keeps for the game (RECOMPLAUNCHER_DATA) is the data folder unless GT4R_DATA_DIR names one.
TEST(app_launcher_data_folder) {
    CHECK(gt4r::launcher_flag("1"));
    CHECK(!gt4r::launcher_flag(nullptr));
    CHECK(!gt4r::launcher_flag(""));
    CHECK(!gt4r::launcher_flag("0"));
    CHECK(gt4r::named_data_dir(nullptr, "/games/gt4r/recompdata") == "/games/gt4r/recompdata");
    CHECK(gt4r::named_data_dir("", "C:\\Games\\GT4R\\recompdata") == "C:\\Games\\GT4R\\recompdata");
    CHECK(gt4r::named_data_dir("/d", "/games/gt4r/recompdata") == "/d");
    CHECK(gt4r::named_data_dir(nullptr, "").empty());
    CHECK(gt4r::named_data_dir(nullptr, nullptr).empty());
}

// The launcher's page of settings (packaging/recomplauncher.json) and the game read the same config.ini: each choice writes a value the
// game tells apart from the others, and what the page shows for a key not written yet is the game's own default. The launcher
// cannot take a key out again, so a setting the performance benchmark chooses starts at, and can go back to, "auto".
TEST(launcher_settings_page) {
    const std::optional<gt3r::Bytes> text = gt3r::read_host_file(std::string(GT4R_SOURCE_DIR) + "/packaging/recomplauncher.json");
    CHECK(text.has_value());
    if (!text) return;
    using gt3r::json::Value;
    const Value page = Value::parse(std::string_view(reinterpret_cast<const char*>(text->data()), text->size()));
    CHECK(page["config"].size() == 1);
    const Value& file = page["config"][size_t(0)];
    CHECK(file["format"].string() == "ini");
    CHECK(file["file"][size_t(0)]["path"].string() == "{data}/config.ini");
    for (const char* written : {"ensure", "always", "new"}) CHECK(!file.has(written)); // (only what the player picks)
    CHECK(page["settings"].size() > 0);
    const std::set<std::string> benchmarks = {"msaa", "car_detail", "smoke_picture", "lighting_shading", "ray_tracing"};
    const auto drawn = [](const gt3r::IniDocument& ini) { // (what the display line leaves out, added)
        return gt4r::settings::describe(gt4r::settings::Video::load(ini)) + ", " + gt4r::race::describe(gt4r::race::ReplayEffectSettings::load(ini)) +
               (gt3r::to_lower(ini.get("video", "show_fps").value_or("off")) == "on" ? ", fps shown" : "");
    };
    const auto with = [](const std::string& key, const std::string& value) {
        gt3r::IniDocument ini;
        ini.set("video", key, value);
        return ini;
    };
    for (const Value& setting : page["settings"].items()) {
        CHECK(setting["defaults"].size() == 1);
        if (setting["defaults"].size() != 1) continue;
        const std::string name = setting["defaults"].members().begin()->first, fallback = setting["defaults"].members().begin()->second.string();
        CHECK(name.starts_with("video/"));
        const std::string key = name.substr(name.find('/') + 1);
        CHECK(drawn(with(key, fallback)) == drawn(gt3r::IniDocument{}));
        if (benchmarks.contains(key)) CHECK(!gt3r::render::device_test::set_by_hand(with(key, fallback), key));
        bool offered = false;
        std::set<std::string> seen;
        for (const Value& choice : setting["choices"].items()) {
            CHECK(choice["set"].size() == 1 && choice["set"].has(name));
            const std::string& value = choice["set"][name].string();
            offered = offered || value == fallback;
            const gt3r::IniDocument ini = with(key, value);
            CHECK(seen.insert(drawn(ini) + (gt3r::render::device_test::set_by_hand(ini, key) ? "" : ", automatic")).second);
        }
        CHECK(offered && seen.size() > 1);
    }
}
