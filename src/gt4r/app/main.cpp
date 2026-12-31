// Entry point using SDL3's callback model, which maps onto every platform's native
// application lifecycle.

#define SDL_MAIN_USE_CALLBACKS 1
#include "gt4r/app/app.h"
#include "gt4r/app/app_identity.h"
#include "base/build_info.h"
#include "gt4r_version.h"
#include "net/join_link.h"

#include <SDL3/SDL_main.h>

#include <cstdio>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

using gt4r::App;

namespace {

// --help and --version print before SDL starts (no window). On Windows the game has no console of its own: the text goes to
// the one it was started from, if any.
void to_console() {
#ifdef _WIN32
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* f = nullptr;
        freopen_s(&f, "CONOUT$", "w", stdout);
    }
#endif
}

} // namespace

SDL_AppResult SDL_AppInit(void** state, int argc, char** argv) {
    // GT4 Revisited's join links (the engine's net/join_link.h): gt4r://join/<CODE>, and the local port the running copy
    // takes them on (beside the LAN's 47634..47637).
    gt3r::net::set_join_link_config({"gt4r", 47628});
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--version")) {
            to_console();
            gt4r::name_the_engine();
            std::fputs(gt3r::build_info_text().c_str(), stdout);
            std::fflush(stdout);
            return SDL_APP_SUCCESS;
        }
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--help") || !std::strcmp(argv[i], "-h")) {
            to_console();
            std::printf("GT4 Revisited %s\n\n", GT4R_VERSION);
            std::printf("usage: gt4r [disc.iso|disc.chd] [options]\n\n"
                        "With a disc and no other choice the game starts from power on; Select on the\n"
                        "title or Gran Turismo mode's map (or their GT4R menu button) leaves it for the\n"
                        "home screen ([game] start = hub in config.ini: the home screen first).\n\n"
                        "  --browse <path>     open the asset browser on a file of the disc\n"
                        "  --screen <name>     open game, hub, settings, controls, cars, courses, menus, race or\n"
                        "                      cameraeditor (GT4R_CAMERA_EDITOR=<id>: that camera) at start\n"
                        "  --host              start in Online battle hosting a session; its code is printed\n"
                        "                      (\"Session code: ABCD-EFGH\"; hosted by address when no relay\n"
                        "                      server is set)\n"
                        "  --join <code>       start in Online battle joining the session with this code\n"
                        "  gt4r://join/<code>  the same, as a link (?server=<relay>: through that relay server)\n"
                        "  --shot <out.png>    save the requested picture(s), then quit\n"
                        "  --shot-frame <n>    which frame --shot saves (default 30); with --shot a frame\n"
                        "                      is a 60th of a second, held to that pace (--fast: not held;\n"
                        "                      the menus' movies then run behind)\n"
                        "  --shot-frames <list>  with --shot, save frames such as 30,90,120 as\n"
                        "                      <out>-<frame>.png and quit on the last one\n"
                        "  --keys <list>       scripted presses, e.g. \"down,down,cross,wait60,right\"\n"
                        "                      (\"select+start\": two together;\n"
                        "                      \"shot:<name>\": a picture <name>.png beside --shot's;\n"
                        "                      \"gas=1\", \"brake=0.5\", \"steer=-0.3\", \"reverse=1\",\n"
                        "                      \"handbrake=1\" hold a race control until changed,\n"
                        "                      \"release\" lets all go; \"quit\" ends the run;\n"
                        "                      \"click:<x>:<y>\", \"move:\", \"back:\" (the right button),\n"
                        "                      \"mousedown:<x>:<y>\", \"mouseup:<x>:<y>\",\n"
                        "                      \"wheel:<turns>:<x>:<y>\", \"drag:<x>:<y>:<x>:<y>\": the mouse,\n"
                        "                      in the page's 640 x 360 units; \"drop:<file>\"; \"f12\";\n"
                        "                      \"type:<text>\": text typed on a keyboard (\"typefile:<file>\":\n"
                        "                      the file's text, read when the key comes);\n"
                        "                      \"enter\": the Enter key;\n"
                        "                      \"@<file>\": the keys from a file, '#' comments)\n"
                        "  --record <out.mkv>  a video of the run through ffmpeg, a 60th of a second a\n"
                        "                      frame, the sound effects in <out>.sfx.wav, no music\n"
                        "                      (--record-frames <n>: so many frames, then quit)\n"
                        "  --stats <file>      a line a second: frame, seconds, mean and longest\n"
                        "                      frame work (ms), resident memory (MB)\n"
                        "  --sweep <list>      run the races of a list one after another, pictures of\n"
                        "                      each (screen_sweep.cpp); --sweep-out <dir>: where\n"
                        "  --visible           a scripted run (--shot, --keys, --sweep, --stats, GT4R_RACE,\n"
                        "                      GT4R_MENU, GT4R_VIEWER) with its window; without it nothing\n"
                        "                      is shown or heard and no real input read (GT4R_VISIBLE=1)\n"
                        "  --headless          any run without a window (GT4R_HEADLESS=1)\n"
                        "  --pace <n>          frames a second of a run without a window that goes by\n"
                        "                      the clock (default 60; display: its rate; off: not held)\n"
                        "  --benchmark <file>  benchmark a host GT4RRPL2 replay deterministically, writing JSON\n"
                        "                      to --benchmark-out <file> (--benchmark-warmup <n>,\n"
                        "                      --benchmark-timeout <s>, --benchmark-settings canonical|inherit,\n"
                        "                      --benchmark-music fixed|off|inherit, --msaa <n>, --render-scale <x>,\n"
                        "                      --gles, --gles-driver)\n"
                        "  --no-gpu            2D screens only\n"
                        "  GT4R_PROFILE=1      log a hierarchical frame profiler report on exit\n"
                        "  --version           the version and what it was built from, then quit\n");
            return SDL_APP_SUCCESS;
        }
    // A join link when a copy is already running: that copy opens it, and this one ends here.
    for (int i = 1; i < argc; ++i)
        if (gt3r::net::is_join_link(argv[i]) && gt3r::net::hand_over_join_link(argv[i])) return SDL_APP_SUCCESS;
    auto* app = new App();
    *state = app;
    return app->init(argc, argv) ? SDL_APP_CONTINUE : SDL_APP_FAILURE;
}

SDL_AppResult SDL_AppIterate(void* state) { return static_cast<App*>(state)->iterate(); }

SDL_AppResult SDL_AppEvent(void* state, SDL_Event* event) { return static_cast<App*>(state)->event(*event); }

void SDL_AppQuit(void* state, SDL_AppResult) {
    if (auto* app = static_cast<App*>(state)) {
        app->shutdown();
        delete app;
    }
}
