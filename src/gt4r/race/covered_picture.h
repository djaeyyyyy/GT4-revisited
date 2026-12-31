#pragma once

// The race's 3D picture while a display covers all of it (B-spec's Race Monitor): drawn when a later picture is made from it,
// and now and then, so that a dissolve always has a recent picture to start from.

namespace gt4r::race {

class CoveredPicture {
public:
    static constexpr int kEvery = 30; // of the covered pictures one is drawn at least this often

    // The next picture; whether to draw it. `covered`: nothing of it is seen; `needed`: this one or the next is made from the
    // last one (a dissolve and the cut before it, a pass with a history); `kept`: the view keeps its pictures for a dissolve
    // (the first of them is drawn).
    bool next(bool covered, bool needed, bool kept) {
        since_ = !covered || needed || (kept && !kept_) ? 0 : (since_ + 1) % kEvery;
        if (drawn()) kept_ = kept;
        return drawn();
    }
    // Whether the last picture was drawn.
    bool drawn() const { return since_ == 0; }

private:
    int since_ = 0;     // pictures since the last one drawn
    bool kept_ = false; // the last one drawn was
};

} // namespace gt4r::race
