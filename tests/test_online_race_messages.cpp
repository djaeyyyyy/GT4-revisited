// The online race's messages (src/gt4r/net/race_messages.h): each up for a short while; the same news while it is up joins
// it (the names that saw a warning gathered) and does not keep it longer; after it, the same news stays quiet a while.
// No game data.

#include "test_framework.h"

#include "gt4r/net/race_messages.h"

using gt4r::net::RaceMessages;

namespace {

std::vector<std::string> texts(const RaceMessages& m) {
    std::vector<std::string> out;
    for (const RaceMessages::Line& l : m.lines()) out.push_back(l.text);
    return out;
}

const char* const kFast = "Warning: Anna faster than its car can go";

} // namespace

TEST(online_race_messages_merge_and_expire) {
    RaceMessages m;
    m.post(kFast, "flag 2 0", "Ben");
    m.post(kFast, "flag 2 0", "Cleo");
    m.post(kFast, "flag 2 0", "Ben");
    m.post("Dan left the race", "Dan left the race");
    auto shown = texts(m);
    CHECK(shown.size() == 2);
    CHECK(shown[0] == std::string(kFast) + " (seen by Ben, Cleo)");
    CHECK(shown[1] == "Dan left the race");
    // A repeat while it is up does not keep it up.
    m.tick(RaceMessages::kShown - 0.1);
    m.post(kFast, "flag 2 0", "Eve");
    m.post(kFast, "flag 2 0", "Fay");
    CHECK(texts(m)[0] == std::string(kFast) + " (seen by Ben, Cleo and 2 more)");
    m.tick(0.2);
    CHECK(m.lines().empty());
    // Quiet a while, then shown again.
    m.post(kFast, "flag 2 0", "Ben");
    CHECK(m.lines().empty());
    m.tick(RaceMessages::kQuiet);
    m.post(kFast, "flag 2 0", "Ben");
    CHECK(m.lines().size() == 1);
    // Another kind is other news.
    m.post("Warning: Anna jumped along the track", "flag 2 1", "Ben");
    CHECK(m.lines().size() == 2);
}
