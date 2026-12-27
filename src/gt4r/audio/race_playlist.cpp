#include "gt4r/audio/race_playlist.h"

#include "gt4r/base/program_random.h"

#include <algorithm>

namespace gt4r::audio {

RacePlaylist RacePlaylist::in_order(size_t count, const std::vector<int>& pieces) {
    RacePlaylist p(count);
    int order = 0;
    for (int piece : pieces)
        if (piece >= 0 && size_t(piece) < count && !p.rows_[size_t(piece)].enabled) p.rows_[size_t(piece)].enabled = true, p.rows_[size_t(piece)].order = order++;
    p.reset_played();
    return p;
}

void RacePlaylist::reset_played() {
    bool none = true;
    for (Row& r : rows_) {
        r.played = !r.enabled;
        if (r.enabled) none = false;
    }
    none_ = none;
}

void RacePlaylist::resume(int p) {
    reset_played();
    const auto enabled = std::count_if(rows_.begin(), rows_.end(), [](const Row& r) { return r.enabled; });
    position_ = enabled > 0 && p > 0 ? int(p % enabled) : 0;
    for (Row& r : rows_)
        if (r.enabled && r.order >= 0 && r.order < position_) r.played = true;
}

void RacePlaylist::build() {
    reset_played();
    position_ = 0;
    if (!shuffle_) {
        int order = 0;
        for (Row& r : rows_) r.order = r.enabled ? order++ : -1;
        return;
    }
    for (Row& r : rows_) r.order = -1;
    ProgramRandom random{seed_, online_test_};
    const size_t count = rows_.size();
    int order = 0;
    for (size_t pick = 0; pick < count; ++pick) {
        // A random row, then the first enabled one without a place from there on (wrapping); when
        // there is none the row the search ends on takes the place if it has none.
        const float x = random.next01() * float(count);
        size_t at = size_t(x);
        if (at >= count) at = 0;
        bool found = false;
        for (size_t tries = 0; tries < count; ++tries) {
            if (rows_[at].enabled && rows_[at].order < 0) {
                found = true;
                break;
            }
            if (++at >= count) at = 0;
        }
        (void)found;
        if (rows_[at].order < 0) rows_[at].order = order++;
    }
    seed_ = u16(int(random.next01() * 65536.0f));
}

int RacePlaylist::next() {
    const size_t count = rows_.size();
    int enabled = 0;
    for (const Row& r : rows_) enabled += r.enabled;
    if (enabled > 0) position_ = int(u16(position_) % u16(enabled));
    else none_ = true;
    if (none_ || count == 0) return -1;
    int want = position_;
    // The row in that place; one played this round passes the turn to the next place (the
    // search then starts again from the second row, as the program's does).
    for (int guard = 0; guard < 4 * int(count) + 4; ++guard) {
        for (size_t i = 0; i < count; ++i) {
            Row& r = rows_[i];
            if (r.order != want) continue;
            if (r.played) {
                ++want;
                i = 0; // (the loop's ++ makes it 1)
                continue;
            }
            r.played = true;
            want = (want + 1) % enabled;
            if (want == 0) reset_played();
            position_ = want;
            return int(i);
        }
    }
    position_ = want;
    return -1;
}

} // namespace gt4r::audio
