#pragma once

#include "gt4r/app/page.h"
#include "gt4r/audio/layer_player.h"
#include "gt4r/audio/sound_pack.h"

#include <future>

namespace gt4r {

// One bank at a time. The layer player auditions the actual exported bytes.
class SoundEditor {
public:
    explicit SoundEditor(gt3r::VoiceMixer& mixer) : mixer_(mixer) {}
    ~SoundEditor() { stop(); }
    void update(double seconds);
    void build(App& app, PageRows& rows, PageQuestion& question);
    const std::string& message() const { return message_; }
    bool error() const { return bad_; }
    bool busy() const { return picker_.waiting() || importing_.valid(); }
    void stop();

private:
    enum class Action { Folder, File, Save };
    Action action_ = Action::Folder;
    FileWindow picker_;
    std::future<std::vector<audio::SoundLayer>> importing_;
    std::vector<audio::SoundLayer> layers_;
    gt3r::VoiceMixer& mixer_;
    audio::LayerPlayer player_;
    std::shared_ptr<gt3r::sound::EngineBank> preview_;
    size_t selected_ = 0, target_ = 0;
    int fade_ = 20, rpm_ = 1000;
    bool sweeping_ = false, bad_ = false;
    double time_ = 0;
    std::string message_, saved_name_;
    void play(bool sweep);
    void report(std::string message, bool bad = false);
};

} // namespace gt4r
