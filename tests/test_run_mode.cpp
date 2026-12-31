// How a start's arguments and environment make the run played or scripted (src/gt4r/settings/run_mode.h).

#include "test_framework.h"

#include "gt4r/settings/run_mode.h"

#include <map>

using gt4r::settings::RunMode;

namespace {

RunMode mode(const std::vector<std::string>& args, const std::map<std::string, std::string>& env = {}) {
    return RunMode::of(args, [&env](const char* name) -> const char* {
        const auto it = env.find(name);
        return it == env.end() ? nullptr : it->second.c_str();
    });
}

} // namespace

TEST(run_mode_played) {
    for (const RunMode& m : {mode({}), mode({"disc.iso"}), mode({"disc.iso", "--screen", "race"}), mode({"disc.iso"}, {{"GT4R_DATA_DIR", "/d"}})}) {
        CHECK(!m.windowless && !m.scripted && !m.pictures);
        CHECK(m.pace == 0);
    }
    CHECK(mode({"disc.iso", "--headless"}).windowless);
    CHECK(mode({"disc.iso"}, {{"GT4R_HEADLESS", "1"}}).windowless);
    CHECK(!mode({"disc.iso"}, {{"GT4R_HEADLESS", "0"}}).windowless);
}

TEST(run_mode_scripted) {
    for (const char* option : {"--shot", "--shot-frames", "--sweep"}) {
        const RunMode m = mode({"disc.iso", option, "x"});
        CHECK(m.windowless && m.scripted && m.pictures);
        CHECK(m.pace == 0); // (held by its own rule)
        const RunMode seen = mode({"disc.iso", option, "x", "--visible"});
        CHECK(!seen.windowless && seen.scripted && seen.pictures); // (no focus, no real input, in its window)
    }
    for (const char* option : {"--keys", "--stats"}) {
        const RunMode m = mode({"disc.iso", option, "x"});
        CHECK(m.windowless && m.scripted && !m.pictures);
        CHECK(m.pace == 60);
        const RunMode seen = mode({option, "x"}, {{"GT4R_VISIBLE", "1"}});
        CHECK(!seen.windowless && !seen.scripted && seen.pace == 0); // (a played run with keys pressed for the player)
    }
    for (const char* name : {"GT4R_RACE", "GT4R_MENU", "GT4R_VIEWER"}) {
        CHECK(mode({"disc.iso"}, {{name, "course=tsukuba"}}).windowless);
        CHECK(!mode({"disc.iso", "--visible"}, {{name, "course=tsukuba"}}).scripted);
        CHECK(!mode({"disc.iso"}, {{name, ""}}).windowless);
    }
    // The command line before the environment; an option's value is not an option.
    CHECK(mode({"--headless"}, {{"GT4R_VISIBLE", "1"}}).windowless);
    CHECK(!mode({"--shot", "x", "--visible"}, {{"GT4R_HEADLESS", "1"}}).windowless);
    CHECK(mode({"--shot", "--visible"}).windowless);
    CHECK(!mode({"--shot"}).scripted); // (no file: nothing is asked for)
}

TEST(run_mode_pace) {
    CHECK(mode({"--keys", "x", "--pace", "120"}).pace == 120);
    CHECK(mode({"--pace", "display", "--keys", "x"}).pace == RunMode::kPaceDisplay);
    CHECK(mode({"--keys", "x", "--pace", "off"}).pace == 0);
    CHECK(mode({"--pace", "30"}).pace == 0); // (a window's run: the display's)
    CHECK(mode({"--pace", "30", "--headless"}).pace == 30);
}

// What a scripted run does not take from the system, and what it does.
TEST(run_mode_real_input) {
    using gt4r::settings::is_real_input;
    for (Uint32 type : {SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_UP, SDL_EVENT_TEXT_INPUT, SDL_EVENT_MOUSE_MOTION, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_WHEEL,
                        SDL_EVENT_JOYSTICK_AXIS_MOTION, SDL_EVENT_GAMEPAD_BUTTON_DOWN, SDL_EVENT_GAMEPAD_ADDED, SDL_EVENT_FINGER_DOWN, SDL_EVENT_DROP_FILE,
                        SDL_EVENT_PEN_DOWN, SDL_EVENT_WINDOW_FOCUS_LOST})
        CHECK(is_real_input(type));
    for (Uint32 type : {SDL_EVENT_QUIT, SDL_EVENT_WINDOW_RESIZED, SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED, SDL_EVENT_WINDOW_DISPLAY_CHANGED, SDL_EVENT_AUDIO_DEVICE_ADDED,
                        SDL_EVENT_RENDER_TARGETS_RESET, SDL_EVENT_USER})
        CHECK(!is_real_input(type));
}

// --record: a scripted run of pictures (a 60th of a second a frame, not held to the clock by the run's pace) that opens no sound device.
TEST(run_mode_recording) {
    const RunMode m = mode({"disc.iso", "--record", "out.mkv"});
    CHECK(m.recording && m.pictures && m.scripted && m.windowless);
    CHECK(m.pace == 0);
    CHECK(!mode({"disc.iso", "--shot", "x"}).recording);
    CHECK(!mode({"disc.iso", "--record"}).recording); // (no file: nothing is asked for)
    CHECK(!mode({"disc.iso", "--record-frames", "--record"}).recording); // (an option's value is not an option)
}
