#pragma once

// When a race leaves its picture out because the player minimized or hid the window.

#include "render/frame_rate.h"

#include <cstdint>

namespace gt4r {

struct UnseenRun {
    bool minimized = false, hidden = false; // the window's flags; one only covered by others is still seen (captured, in an overview)
    bool shown_again = true;                // the window's last event of the kind brought it back
    bool focused = false;                   // it has the keyboard: it is on the screen, whatever the flags say
    bool mobile = false;                    // the system stops an app that is away
    bool windowless = false, driven = false; // no window at all; a script or a measurement (settings::RunMode::driven): every picture counts
    bool recording = false, unpaced = false; // --record; a video export
    bool device_test = false, headset = false;
    bool loading = false;                   // shaders being built
};

inline bool unseen(const UnseenRun& r) {
    if (!(r.minimized || r.hidden) || r.shown_again || r.focused) return false;
    return !(r.mobile || r.windowless || r.driven || r.recording || r.unpaced || r.device_test || r.headset || r.loading);
}

// Without a frame rate target the display holds the frames, which it may stop doing for a window nobody sees: they are held to
// its refresh rate instead. A target keeps the frames where they are.
inline gt3r::render::FrameRates unseen_rates(gt3r::render::FrameRates seen, double refresh_hz) {
    if (seen.update > 0) return seen;
    const double hz = refresh_hz > 0 ? refresh_hz : 60;
    return {hz, hz};
}

// Which pictures of an unseen window leave the race out: all but ten a second. Those are not presented (App::iterate), so a
// window that is on the screen after all, its flags wrong, shows the race at ten pictures a second.
class UnseenPictures {
public:
    static constexpr double kDrawn = 10;
    bool left_out(bool unseen, std::uint64_t now_ns) {
        if (!unseen) return next_ = {}, false;
        return !next_.due(now_ns, kDrawn);
    }

private:
    gt3r::render::FrameDeadline next_;
};

} // namespace gt4r
