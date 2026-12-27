#pragma once

// What an online race shows beside the race's own display (docs/specs/net.md "The race's pages"): the players' names over
// their cars and the list of the players (the engine's app/online_race_ui.h), the messages, and over the pause window the note
// that the race goes on, with the longer list behind Select.

#include "gt4r/app/app.h"
#include "gt4r/net/race_messages.h"

#include "app/online_race_ui.h"
#include "app/menu_table.h"

#include <string>
#include <vector>

namespace gt4r {

namespace net {
class NetRace;
}

class OnlineRaceUi {
public:
    // Each frame: the race's messages taken, the old ones gone.
    void frame(net::NetRace& net, double dt);
    // Over the race display. `places`: each car's place (1 the leader).
    void draw_race(Ui& ui, const net::NetRace& net, const std::vector<gt3r::OnlineRaceLabel>& labels, const std::vector<int>& places);
    // The messages, and before the start what the race waits for.
    void draw_messages(Ui& ui, const net::NetRace& net);
    // Over the pause window: the race goes on.
    void draw_pause_note(Ui& ui);

    // Select's list over the race.
    enum class Choice { None, Resume, Camera, Gearbox, Retire };
    bool options_tapped(const App& app) const;
    void open_list() { list_ = true, row_ = 0; retire_ = {}; hits_.clear(); }
    void close_list() { list_ = false; }
    bool list_open() const { return list_; }
    Choice update_list(App& app, const MenuInput& m);
    void draw_list(Ui& ui, const std::string& view, bool automatic);

private:
    net::RaceMessages messages_;
    bool list_ = false;
    int row_ = 0;
    gt3r::UiRect options_{};
    gt3r::HitList hits_;
    gt3r::MenuConfirm retire_;
};

} // namespace gt4r
