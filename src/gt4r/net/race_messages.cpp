#include "gt4r/net/race_messages.h"

#include <algorithm>

namespace gt4r::net {

void RaceMessages::post(std::string text, std::string key, std::string by) {
    for (Message& m : messages_)
        if (m.key == key) {
            if (!by.empty() && std::find(m.by.begin(), m.by.end(), by) == m.by.end()) m.by.push_back(std::move(by));
            return;
        }
    if (std::any_of(quiet_.begin(), quiet_.end(), [&](const Quiet& q) { return q.key == key; })) return;
    Message m{std::move(text), std::move(key), {}, kShown};
    if (!by.empty()) m.by.push_back(std::move(by));
    messages_.push_back(std::move(m));
    if (messages_.size() > kMost) messages_.erase(messages_.begin(), messages_.end() - kMost);
}

void RaceMessages::tick(double dt) {
    for (Quiet& q : quiet_) q.left -= dt;
    std::erase_if(quiet_, [](const Quiet& q) { return q.left <= 0; });
    for (Message& m : messages_) {
        m.left -= dt;
        if (m.left <= 0) quiet_.push_back({m.key, kQuiet});
    }
    std::erase_if(messages_, [](const Message& m) { return m.left <= 0; });
}

std::vector<RaceMessages::Line> RaceMessages::lines() const {
    std::vector<Line> out;
    for (const Message& m : messages_) {
        std::string text = m.text;
        if (!m.by.empty()) {
            text += " (seen by " + m.by[0];
            if (m.by.size() > 1) text += ", " + m.by[1];
            if (m.by.size() > 2) text += " and " + std::to_string(m.by.size() - 2) + " more";
            text += ")";
        }
        out.push_back({std::move(text), float(std::clamp(m.left * 2, 0.0, 1.0))});
    }
    return out;
}

} // namespace gt4r::net
