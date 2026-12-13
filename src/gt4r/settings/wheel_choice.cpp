#include "gt4r/settings/wheel_choice.h"

#include "gt4r/save/host_files.h"

#include "base/config.h"

#include <algorithm>
#include <cstdio>

namespace gt4r::settings {

std::vector<std::string> parse_wheel_choice(const std::string& text) {
    std::vector<std::string> out;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (const size_t hash = line.find('#'); hash != std::string::npos) line.resize(hash);
        const std::string label = gt3r::to_lower(std::string(gt3r::trim(line)));
        if (!label.empty()) out.push_back(label);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::string wheel_choice_text(const std::vector<std::string>& labels, const std::function<std::string(const std::string&)>& name) {
    std::string t = "# GT4 Revisited: the cars whose showroom wheels keep their own texture in races (Developer tools, Car wheel\n"
                    "# texture choice). One car's label a line; every other car's showroom wheel takes its race wheel's colors.\n";
    for (const std::string& l : labels) {
        t += l;
        if (const std::string n = name ? name(l) : std::string(); !n.empty() && n != l) t += std::string(std::max<size_t>(2, 12 - std::min<size_t>(l.size(), 10)), ' ') + "# " + n;
        t += '\n';
    }
    return t;
}

std::vector<std::string> load_wheel_choice(const std::string& save_dir) {
    const std::optional<std::string> text = host::read_text(save_dir + kWheelChoiceFile);
    if (!text) return {};
    return parse_wheel_choice(*text);
}

bool save_wheel_choice(const std::string& save_dir, const std::vector<std::string>& labels,
                       const std::function<std::string(const std::string&)>& name) {
    const std::string path = save_dir + kWheelChoiceFile;
    if (labels.empty()) {
        host::remove_all(path); // (none there already: nothing to do)
        return true;
    }
    return host::write_text(path, wheel_choice_text(labels, name));
}

} // namespace gt4r::settings
