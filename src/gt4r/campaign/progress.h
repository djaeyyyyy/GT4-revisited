#pragma once

#include "gt4r/campaign/campaign.h"

#include <functional>

namespace gt4r::campaign {

// Both the live career and the reachability check use these same predicates.
// A completed championship and its individual rounds count separately.
struct Progress {
    int achieved = 0, goals = 0, points = 0;
    std::set<std::string> wins, licenses, missions;
    std::map<std::string, int> halls;
    int permille() const { return goals ? 1000 * achieved / goals : 0; }
    bool meets(const Requirement& goal) const;
    bool allows(const Gate& gate) const;
    bool allows(const Event& event, const Rules& rules) const;
    bool finished(const Rules& rules) const;
    std::string explain(const Gate& gate, const Resolved& c) const;
};
using Record = std::function<u32(const std::string& code)>;
Progress progress(const Resolved& c, const Record& read);
void check_progression(Resolved& c);

} // namespace gt4r::campaign
