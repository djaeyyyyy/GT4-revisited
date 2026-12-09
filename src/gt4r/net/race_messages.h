#pragma once

// The messages over an online race ("Anna left the race", a warning about a player). Each is up for kShown seconds. The
// same news (`key`) while it is up joins it, the name that saw it added ("seen by Ben, Cleo"), and does not keep it up
// longer; after it goes, the same news stays quiet for kQuiet seconds. At most kMost are up, the oldest going first.

#include <string>
#include <vector>

namespace gt4r::net {

class RaceMessages {
public:
    static constexpr double kShown = 2.5, kQuiet = 8.0;
    static constexpr size_t kMost = 4;

    void post(std::string text, std::string key, std::string by = {});
    void tick(double dt);

    struct Line {
        std::string text;
        float opacity = 1; // 0..1: fades over its last half second
    };
    std::vector<Line> lines() const; // oldest first

private:
    struct Message {
        std::string text, key;
        std::vector<std::string> by;
        double left = kShown;
    };
    struct Quiet {
        std::string key;
        double left = 0;
    };
    std::vector<Message> messages_;
    std::vector<Quiet> quiet_;
};

} // namespace gt4r::net
