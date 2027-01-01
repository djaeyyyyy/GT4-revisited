#include "gt4r/audio/race_sound.h"

#include "base/log.h"
#include "gt4r/audio/sim_sound_state.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/formats/sound/sound_index.h"
#include "gt4r/race/race_flow.h"
#include "gt4r/sim/ground.h"
#include "gt4r/sim/session.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gt4r::audio {

namespace {

constexpr float kFadeIn = 0.3f;            // the master's fade as the race begins, seconds
constexpr float kQuiet = 1.0f / 16383.0f;  // under this both sides are silent

int count_beep(int f) { return f > 0 && f < 240 && f % 60 == 0; }

} // namespace

RaceSoundOptions race_sound_options(const std::map<std::string, std::variant<s32, float, std::string>>& options) {
    RaceSoundOptions o;
    const auto number = [&](const char* name, int fallback) {
        const auto it = options.find(name);
        if (it == options.end()) return fallback;
        if (const s32* i = std::get_if<s32>(&it->second)) return int(*i);
        if (const float* f = std::get_if<float>(&it->second)) return int(*f);
        return fallback;
    };
    o.effects_on = number("race_se", 1) != 0, o.effects = number("race_se_volume_raw", o.effects);
    o.music_on = number("race_bgm", 1) != 0, o.music = number("race_bgm_volume_raw", o.music);
    o.replay_effects_on = number("replay_se", 1) != 0, o.replay_effects = number("replay_se_volume_raw", o.replay_effects);
    o.replay_music_on = number("replay_bgm", 1) != 0, o.replay_music = number("replay_bgm_volume_raw", o.replay_music);
    if (const auto it = options.find("sound_type"); it != options.end())
        if (const std::string* t = std::get_if<std::string>(&it->second))
            o.mode = *t == "MONOPHONIC" ? OutputMode::Mono : *t == "PROLOGIC2" ? OutputMode::Surround : OutputMode::Stereo;
    return o;
}

const char* race_start_group(RaceMusic k) {
    switch (k) {
    case RaceMusic::Championship: return "champ_start";
    case RaceMusic::TimeTrial: return "timeattack_start";
    case RaceMusic::License:
    case RaceMusic::Mission: return "license_start";
    case RaceMusic::Coffee: return "coffee_start";
    case RaceMusic::Other: return "etc_start";
    case RaceMusic::Last: return "last_start";
    default: return "start";
    }
}

const char* race_goal_group(RaceMusic k) {
    switch (k) {
    case RaceMusic::Championship: return "champ_goal";
    case RaceMusic::TimeTrial: return "timeattack_goal";
    case RaceMusic::License:
    case RaceMusic::Mission: return "license_gold";
    case RaceMusic::Coffee: return "coffee_goal";
    case RaceMusic::Other: return "etc_goal";
    case RaceMusic::Last: return "last_goal";
    default: return "goal";
    }
}

RaceMusic race_music(const std::string& sequence, const std::string& label, bool last_race) {
    if (sequence == "championship") return last_race ? RaceMusic::Last : RaceMusic::Championship;
    if (sequence == "license" || sequence == "license_race") {
        // ("usl0c0002" or "l0c0002": after the region's two letters, 'l', '0' or 'i', the class)
        const size_t l = label.find('l', label.size() > 8 ? 2 : 0);
        return l != std::string::npos && l + 2 < label.size() && label[l + 2] == 'c' ? RaceMusic::Coffee : RaceMusic::License;
    }
    if (sequence == "mission") return RaceMusic::Mission;
    if (sequence == "time_trial" || sequence == "freerun" || sequence == "machinetest") return RaceMusic::TimeTrial;
    if (sequence == "practice") return RaceMusic::Other;
    return RaceMusic::Race;
}

bool racing_music(RaceMusic kind) { return kind != RaceMusic::License && kind != RaceMusic::Coffee; }

RaceSound::RaceSound(gt3r::Vfs& vfs, gt3r::VoiceMixer& mixer, SoundDriver& driver, std::shared_ptr<SoundLibrary> library,
                     const RaceSoundTables& tables, StreamPlayer music)
    : vfs_(vfs), mixer_(mixer), driver_(driver), library_(std::move(library)), music_(std::move(music)), mix_(std::make_shared<RaceMix>()) {
    mix_->tables = tables;
    reverb_before_ = mixer_.reverb_depth();
    fade(1.0f, kFadeIn);
    set_options(options_);
    if (library_)
        for (int c = 0; c < CourseSound::kChannels; ++c) ambience_[c] = held(CourseSound::effect_name(c, tables.prologue));
    course_.set_prologue(tables.prologue);
    if (library_) {
        tunnel_[0] = held("tunnel1_l"), tunnel_[1] = held("tunnel1_r"), tunnel_[2] = held("tunnel2_l"), tunnel_[3] = held("tunnel2_r");
        heri_ = held("heri"), refueling_ = held("refueling");
    }
}

RaceSound::~RaceSound() {
    stop();
    mixer_.set_reverb_depth(reverb_before_, reverb_before_);
}

namespace {

// `from`: the database, or the file layer to open it in.
template <class From> CarSoundFiles files_of(From& from, const std::string& label, const sim::Equipment* equipment) {
    if (equipment)
        if (CarSoundFiles f = car_sound_files(from, *equipment); !f.engine.empty()) return f;
    return car_sound_files(from, label);
}

} // namespace

bool RaceSound::add_car(const std::string& label, const sim::Equipment* equipment) { return add_car(label, files_of(vfs_, label, equipment)); }

bool RaceSound::add_car(db::SpecDb& db, const std::string& label, const sim::Equipment* equipment) { return add_car(label, files_of(db, label, equipment)); }

bool RaceSound::add_car(const std::string& label, const CarSoundFiles& files) {
    auto s = std::make_unique<CarSound>(vfs_, mixer_, &driver_, library_);
    s->set_mix(mix_);
    s->share_banks(banks_, effect_cache_);
    const bool ok = s->load(files);
    if (!ok) LOG_WARN("Race sound: no engine sound for %s", label.c_str());
    cars_.push_back(std::move(s));
    contact_.push_back(0), contact_kind_.push_back(0);
    return ok;
}

bool RaceSound::add_car(int sound_id, int variant) {
    auto s = std::make_unique<CarSound>(vfs_, mixer_, &driver_, library_);
    s->set_mix(mix_);
    s->share_banks(banks_, effect_cache_);
    const bool ok = s->load(sound_id, variant);
    cars_.push_back(std::move(s));
    contact_.push_back(0), contact_kind_.push_back(0);
    return ok;
}

void RaceSound::set_course(ByteSpan crss, std::shared_ptr<const course::Runway> road) {
    quiet_course();
    road_ = std::move(road);
    ground_ = road_ ? std::make_unique<sim::RoadGround>(*road_) : nullptr;
    course_.clear();
    if (crss.empty()) return;
    try {
        const gt3r::sound::CrssData data = gt3r::sound::CrssData::parse(crss);
        const auto distance = [this](const race::Vec3& p, float* d) { return ground_ && ground_->distance_along(p, *d); };
        course_.load(data, distance, road_ ? road_->length : 0.0f);
    } catch (const std::exception& e) {
        LOG_WARN("Race sound: the course's ambience: %s", e.what());
    }
}

void RaceSound::set_options(const RaceSoundOptions& o) {
    options_ = o;
    mix_->mode = o.mode;
}

void RaceSound::fade(float target, float seconds) {
    fade_target_ = target;
    fade_step_ = seconds > 0 ? std::fabs(target - fade_) / (seconds * 60.0f) : 1.0f;
    if (fade_step_ <= 0) fade_step_ = 1.0f;
}

RaceSound::Held RaceSound::held(const char* name) {
    Held h;
    const sound::EffectEntry* e = name ? library_->effects().find(name) : nullptr;
    if (!e || e->sequence) return h;
    h.gain = library_->effect_gain(name);
    h.bank = library_->effect_bank(e->bank);
    h.program = h.bank && h.bank->program(e->index) ? e->index : -1;
    return h;
}

void RaceSound::send(Held& h, float left, float right, float pitch) {
    if (!h.bank || h.program < 0) return;
    left *= h.gain;
    right *= h.gain;
    if (paused_ || (std::fabs(left) < kQuiet && std::fabs(right) < kQuiet)) {
        if (h.id) driver_.note_off(h.id), h.id = 0;
        return;
    }
    SoundParams p;
    p.left = left, p.right = right, p.pitch = pitch;
    p.priority = level_priority(std::max(std::fabs(left), std::fabs(right)));
    if (h.id && driver_.note_playing(h.id))
        driver_.set_note(h.id, p);
    else
        h.id = driver_.note_on(h.bank, h.program, p);
}

bool RaceSound::play_effect(const char* name, float level) {
    if (!library_ || level <= 0) return false;
    const sound::EffectEntry* e = library_->effects().find(name);
    if (!e) return false;
    level *= library_->effect_gain(name);
    if (level <= 0) return false;
    const auto bank = library_->effect_bank(e->bank);
    if (!bank) return false;
    if (sound_log()) LOG_INFO("Sound: %s at %.4f", name, double(level));
    SoundParams p;
    p.left = p.right = level;
    // The race's effects take a voice from anything (a race's saved state: its sequence at 0x7FFFFFFF 🔎); its
    // single notes by their level.
    p.priority = e->sequence ? 0x7FFFFFFF : level_priority(level);
    if (e->sequence) return driver_.play_effect(bank, e->index, e->key, p) != 0;
    return driver_.note_on(bank, e->index, p) != 0;
}

float RaceSound::stream_level(bool racing) const {
    if (!(replay_levels() ? options_.replay_music_on : options_.music_on)) return 0;
    // Prologue's options hold the racing music's level themselves, the constructor's (0x3FFA50) and nothing sets it: 0 in a
    // race (its races are run without music), 0.9 in a replay (RaceBGMPS2::vf5 0x37E168); its other pieces play at 1.
    if (mix_->tables.prologue) return !racing ? 1.0f : replay_levels() ? 0.9f : 0.0f;
    const float table = library_ ? library_->levels().level(int(options_.mode), sound::VolumeTable::Stream) : 1.0f;
    const float share = previewing_ ? preview_share_ : 1.0f; // (ours: preview_song)
    return share * (racing ? table * float(replay_levels() ? options_.replay_music : options_.music) / 128.0f : table);
}

bool RaceSound::play_stream(const char* group, int number, bool racing) {
    if (!library_) return false;
    const int g = sound::stream_group(group);
    const std::string file = g >= 0 ? library_->stream_file(g, number) : std::string();
    if (file.empty()) return false;
    const float level = stream_level(racing);
    if (level <= 0) return false;
    report_.music = file;
    if (!music_.play) return false;
    return music_.play(file, false, level);
}

void RaceSound::intro() { play_stream(race_start_group(kind_), 0, false); }

void RaceSound::count(int frames_left) {
    if (started_) return;
    if (frames_left <= 0) {
        start();
        return;
    }
    if (count_beep(frames_left) && play_effect("count_d", mix_->master)) ++report_.beeps;
}

// The next racing piece: the play list's, or the group's next. Ours: the songs heard again after a song before; the run's
// first the last run's ([music] next_race = same); the player's own songs by the source chosen (your_music.h); a song of the
// player's that no longer plays (its file gone) passed over.
RaceSong RaceSound::next_racing() {
    if (at_ + 1 < heard_.size()) return heard_[++at_];
    RaceSong s;
    if (heard_.empty() && yours_ && yours_->same_song() && yours_->can_play(yours_->last_song(), playlist_.get())) s = yours_->last_song();
    else if (yours_) s = yours_->next(playlist_.get(), song_.piece);
    else s.piece = playlist_ ? playlist_->next() : song_.piece + 1;
    if (!s.valid()) return s;
    heard_.push_back(s);
    constexpr size_t kKept = 200;
    if (heard_.size() > kKept) heard_.erase(heard_.begin(), heard_.end() - std::ptrdiff_t(kKept));
    at_ = heard_.size() - 1;
    return s;
}

bool RaceSound::play_racing() {
    for (int guard = 0; guard < 8; ++guard) {
        const RaceSong s = next_racing();
        if (!s.valid()) return false;
        if (!first_song_.valid()) first_song_ = s;
        if (play_song(s)) return true;
        if (!s.yours() || stream_level(true) <= 0) return false;
    }
    return false;
}

bool RaceSound::play_song(const RaceSong& s) {
    song_ = s;
    bool ok = false;
    if (!s.yours()) {
        ok = play_stream("racing", s.piece, true);
    } else if (const gt3r::race::CustomSong* c = yours_ ? yours_->song(s.id) : nullptr) {
        const float level = stream_level(true);
        if (level <= 0) return false;
        report_.music = c->path;
        trim_ = yours_->gain(s.id);
        ok = music_.play_file && music_.play_file(c->path, level, trim_);
    }
    if (!ok) return false;
    // (a song changed on the pause waits there, silent)
    if ((paused_ || music_held_ || music_muted_) && music_.pause) music_.pause(true);
    if (yours_) {
        yours_->started(s);
        if (remember_song_) yours_->set_last_song(s);
        if (remember_song_ && playlist_ && !s.yours()) yours_->set_list_position(playlist_->position());
    }
    return true;
}

bool RaceSound::skip_song(int direction) {
    if (!racing_) return false;
    if (direction > 0) return play_racing();
    // (the first song again when there is none before it)
    if (heard_.empty()) return false;
    if (at_ > 0) --at_;
    return play_song(heard_[at_]);
}

void RaceSound::preview_song(const RaceSong& s, float share) {
    if (!previewing_) preview_back_ = racing_ ? song_ : RaceSong{}, preview_racing_ = racing_;
    previewing_ = true, preview_share_ = share;
    if (music_.stop) music_.stop();
    racing_ = s.valid() && play_song(s);
    if (music_.pause) music_.pause(false); // (heard though the race's sound is held)
}

void RaceSound::end_preview(bool resume) {
    if (!previewing_) return;
    previewing_ = false, preview_share_ = 1.0f;
    if (music_.stop) music_.stop();
    racing_ = resume && preview_racing_ && preview_back_.valid() && play_song(preview_back_);
    if (music_.pause) music_.pause(paused_ || music_held_ || music_muted_);
}

RaceSong RaceSound::song_at(size_t i) {
    constexpr size_t kMost = 150; // (heard_ keeps its last 200)
    if (i >= kMost) return {};
    const size_t keep = at_;
    while (heard_.size() <= i) {
        at_ = heard_.empty() ? 0 : heard_.size() - 1; // (next_racing: a new one, not one heard again)
        if (!next_racing().valid()) break;
    }
    at_ = heard_.empty() ? 0 : std::min(keep, heard_.size() - 1);
    return i < heard_.size() ? heard_[i] : RaceSong{};
}

size_t RaceSound::first_song_at() const {
    for (size_t i = 0; i < heard_.size(); ++i)
        if (heard_[i] == first_song_) return i;
    return 0;
}

bool RaceSound::song_info(const RaceSong& s, std::string& title, std::string& artist) const {
    title.clear(), artist.clear();
    if (s.yours()) {
        const gt3r::race::CustomSong* c = yours_ ? yours_->song(s.id) : nullptr;
        if (!c) return false;
        title = c->title, artist = c->artist;
        return true;
    }
    if (!library_ || s.piece < 0) return false;
    const int g = sound::stream_group("racing");
    const auto& groups = library_->streams().groups;
    if (g < 0 || size_t(g) >= groups.size() || size_t(s.piece) >= groups[size_t(g)].size()) return false;
    const sound::MusicRecord& r = groups[size_t(g)][size_t(s.piece)];
    title = r.title, artist = r.artist;
    return true;
}

void RaceSound::start() {
    if (!replay_ && !started_) start_step_ = recorded_.size();
    start_signal();
    if (replay_) return; // (a replay's racing piece: replay())
    if (racing_music(kind_)) rolling();
}

void RaceSound::begin_run(RaceMusic kind, int start, bool as_replay) {
    kind_ = kind;
    started_ = racing_ = replay_ = designer_shot_ = false;
    run_as_replay_ = as_replay, first_queued_ = false;
    first_song_ = {};
    start_step_ = replay_piece_step_ = SIZE_MAX;
    heard_.clear(), at_ = 0;
    if (music_.stop) music_.stop();
    fade_ = 0;
    fade(1.0f, as_replay ? 3.0f : kFadeIn);
    // (with the music off nothing is chosen, as play_racing asks no next piece then)
    if (as_replay && racing_music(kind) && stream_level(true) > 0) first_song_ = next_racing(), first_queued_ = first_song_.valid();
    intro_ = start == 1 || start == 2;
    if (intro_) intro();
    else if (start == -1) rolling();
}

void RaceSound::resume_run(RaceMusic kind, bool held) {
    begin_run(kind, int(race::StartType::None));
    if (!held && racing_music(kind)) rolling();
}

void RaceSound::begin_saved_replay(RaceMusic kind, int start, std::optional<size_t> before_start) {
    begin_run(kind, int(race::StartType::None), true); // (nothing played yet: replay() does)
    intro_ = start == 1 || start == 2;
    start_step_ = before_start.value_or(SIZE_MAX);
}

void RaceSound::license_result(int grade) {
    fade(0.0f, 1.0f);
    const char* const groups[] = {"license_goal", "license_silver", "license_bronze"};
    const bool passed = grade >= 0 && grade < 3;
    play_stream(!passed ? "license_failed" : kind_ == RaceMusic::Coffee ? race_goal_group(kind_) : groups[grade], 0, false);
}

void RaceSound::start_signal() {
    if (started_) return;
    started_ = true;
    if (play_effect("count_s", mix_->master)) ++report_.starts;
}

void RaceSound::rolling() {
    if (racing_) return;
    if (std::exchange(first_queued_, false)) { // (a recorded race's first piece, chosen as it began)
        racing_ = play_song(first_song_);
        return;
    }
    racing_ = play_racing(); // (with the music off nothing plays and no next piece is asked for)
}

void RaceSound::duck() { fade(designer_shot_ && replay_levels() ? 0.45f : free_run_duck_ ? 0.2f : 1.0f, 1.0f); }

void RaceSound::set_free_run_duck(bool on) {
    if (on == free_run_duck_) return;
    free_run_duck_ = on;
    duck();
}

void RaceSound::replay() {
    replay_ = true, first_queued_ = false;
    music_held_ = false;
    started_ = true;
    // A replay's master rises from 0 over 3 s (0x391D98 in the race's modes 2 and 3).
    fade_ = 0;
    fade(1.0f, 3.0f);
    for (auto& c : cars_) c->stop(), c->restart_flames();
    replay_step_ = 0;
    racing_ = false;
    if (music_.stop) music_.stop();
    replay_piece_step_ = SIZE_MAX;
    // (ours: a video export's song chosen to start with, as set_replay_song gives it; the songs after it in the order heard)
    replay_first_ = first_song_;
    if (replay_song_at_ && *replay_song_at_ < heard_.size()) replay_first_ = heard_[*replay_song_at_], at_ = *replay_song_at_;
    // A run that started from a hold (standing; a moving start too): its start again (Prologue's recording of a replay after
    // a standing start: str01j as the replay begins, the racing piece about 0.45 s after the replay's START, at 0.9): the
    // start's jingle, the count's beeps and the start's sound (count(), start()), the race's first piece from the step the run
    // started. A rolling start's replay: that piece from its beginning.
    if (start_step_ != SIZE_MAX) {
        started_ = false;
        if (intro_) intro();
        if (replay_first_.valid()) replay_piece_step_ = start_step_;
        return;
    }
    if (replay_first_.valid()) racing_ = play_song(replay_first_);
}

void RaceSound::finish() {
    racing_ = false;
    if (music_.stop) music_.stop();
    play_stream(race_goal_group(kind_), 0, false);
}

void RaceSound::refueling(bool on) {
    if (on != refueling_on_ && sound_log()) LOG_INFO("Sound: refueling %s at %.4f", on ? "on" : "off", double(master()));
    refueling_on_ = on;
}

void RaceSound::contact(size_t car, int kind, float force) {
    if (car >= contact_.size()) return;
    const float strength = contact_strength(kind, force);
    if (strength <= 0 || strength < contact_[car]) return;
    contact_[car] = strength, contact_kind_[car] = kind;
}

void RaceSound::set_music_on(bool on) {
    music_held_ = !on;
    if (music_.pause) music_.pause(paused_ || music_held_ || music_muted_);
}

void RaceSound::set_music_muted(bool muted) {
    music_muted_ = muted;
    if (music_.pause) music_.pause(paused_ || music_held_ || music_muted_);
}

void RaceSound::pause(bool paused) {
    if (paused == paused_) return;
    paused_ = paused;
    if (music_.pause) music_.pause(paused || music_held_ || music_muted_);
    if (paused) {
        for (auto& c : cars_) c->stop();
        quiet_course();
    }
}

void RaceSound::quiet_course() {
    const auto off = [&](Held& h) {
        if (h.id) driver_.note_off(h.id), h.id = 0;
    };
    for (Held& h : ambience_) off(h);
    for (Held& h : tunnel_) off(h);
    off(heri_), off(refueling_);
}

void RaceSound::stop() {
    for (auto& c : cars_) c->stop();
    quiet_course();
    racing_ = false;
    if (music_.stop) music_.stop();
}

void RaceSound::update(std::span<const CarSoundState> states, const SoundListener& camera, int target) {
    if (paused_) return;
    // The master level. In replays and demonstrations the duck is asked for every step (RaceBase virtual 75): the
    // step toward it is worked out again from where the master is.
    if (replay_levels()) duck();
    if (mix_->tables.prologue) fade_ = fade_target_ = 1.0f; // (Prologue's master has no fade and no duck: [0x50397C] is 1)
    fade_ = fade_ < fade_target_ ? std::min(fade_ + fade_step_, fade_target_) : std::max(fade_ - fade_step_, fade_target_);
    const float table = library_ ? library_->levels().level(int(options_.mode), sound::VolumeTable::Race) : 1.0f;
    const bool on = replay_levels() ? options_.replay_effects_on : options_.effects_on;
    const float option = !on ? 0.0f : mix_->tables.option_level ? float(replay_levels() ? options_.replay_effects : options_.effects) / 128.0f : 1.0f;
    mix_->master = option * fade_ * table;
    const float master = mix_->master;

    // The cars.
    std::vector<std::pair<int, float>> places; // (each car's race position and distance)
    places.reserve(states.size());
    for (size_t i = 0; i < states.size() && i < cars_.size(); ++i) {
        CarSoundState s = states[i];
        // (the recorder keeps the step's strongest of every kind)
        if (contact_[i] > s.contact) s.contact = contact_[i], s.contact_kind = contact_kind_[i];
        contact_[i] = 0;
        if (i > 0 && i <= more_cameras_.size()) cars_[i]->update(s, more_cameras_[i - 1], true);
        else cars_[i]->update(s, camera, int(i) == target);
        places.emplace_back(s.rank, s.course_distance);
        if (sound_log_players()) {
            const auto& e = cars_[i]->engine().input();
            const auto& x = cars_[i]->exhaust().input();
            const auto& w = cars_[i]->wind().input();
            const float dx = s.position.x - camera.position.x, dy = s.position.y - camera.position.y, dz = s.position.z - camera.position.z;
            const CarSound::Report& r = cars_[i]->report();
            float wheel = 0;
            int note = -1;
            for (const auto& notes : r.wheel)
                for (size_t n = 0; n < notes.size(); ++n)
                    if (notes[n] > wheel) wheel = notes[n], note = int(n);
            LOG_INFO("Sound players: %llu %zu %d %d %d %d %d %d %d %d %d %d %d %d %.2f turbine %.4f whine %.4f cabin %.4f wheel %.4f (%s) speed %.2f clutch %d ratio %.3f throttle %.3f", (unsigned long long)log_step_, i, e.rpm,
                     e.left, e.right, e.doppler, x.rpm, x.left, x.right, x.doppler, w.rpm, w.left, w.right, w.doppler, double(std::sqrt(dx * dx + dy * dy + dz * dz)),
                     double(r.turbine), double(r.whine), double(r.cabin), double(wheel), note < 0 ? "-" : CarSound::wheel_note_name(note), double(s.speed), s.clutch,
                     double(s.gear_ratio), double(s.throttle));
        }
    }
    ++log_step_;

    // The course. The crowds' gates count the cars in the race's order (the program's list of the race's cars, sorted by
    // position: the first counts 1, each further 0.8 of the last); cars without a position stay in the grid's order.
    std::stable_sort(places.begin(), places.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<float> distances;
    for (const auto& p : places) distances.push_back(p.second);
    std::vector<CourseSound::Listener> listeners;
    for (size_t k = 0; k <= more_cameras_.size(); ++k) {
        const SoundListener& from = k == 0 ? camera : more_cameras_[k - 1];
        CourseSound::Listener at;
        at.position = from.position, at.velocity = from.velocity, at.right = from.right;
        if (ground_) {
            sim::GroundHit hit;
            if (ground_->under(from.position, hit)) at.road_flags = hit.flags;
        }
        listeners.push_back(at);
    }
    course_.update(listeners, distances);
    for (int c = 0; c < CourseSound::kChannels; ++c) {
        const CourseSound::Out& o = course_.channel(c);
        const float l = std::min(o.left * master, 1.0f), r = std::min(o.right * master, 1.0f);
        report_.ambience[c] = std::max(l, r);
        send(ambience_[c], l, r, o.pitch);
    }
    const float t1 = course_.tunnel1() * master, t2 = course_.tunnel2() * master;
    send(tunnel_[0], t1, 0, 1), send(tunnel_[1], 0, t1, 1);
    send(tunnel_[2], 0, t2, 1), send(tunnel_[3], t2, 0, 1); // (the second pair's halves cross)
    send(heri_, helicopter_ ? 1.0f : 0.0f, helicopter_ ? 1.0f : 0.0f, 1);
    send(refueling_, refueling_on_ ? master : 0.0f, refueling_on_ ? master : 0.0f, 1);
    report_.tunnel1 = t1, report_.tunnel2 = t2, report_.reverb = course_.reverb();
    const s16 depth = s16(course_.reverb() * 32767.0f);
    mixer_.set_reverb_depth(depth, depth);

    // The racing music: the playlist's next piece when one ends.
    if (racing_ && !music_held_ && !music_muted_ && music_.playing && !music_.playing()) play_racing();
    // Ours: one of the player's songs eased to its measured gain once that lands (6 dB a second).
    if (racing_ && song_.yours() && yours_ && music_.set_trim) {
        if (const float target = yours_->gain(song_.id); target != trim_) {
            const float step = std::pow(10.0f, 6.0f / 60.0f / 20.0f);
            trim_ = target > trim_ ? std::min(target, trim_ * step) : std::max(target, trim_ / step);
            music_.set_trim(trim_);
        }
    }
    if (yours_) yours_->racing();
}

// A replay's step: the race's first piece from the step the run started (replay()).
void RaceSound::replay_piece() {
    if (!replay_ || replay_piece_step_ == SIZE_MAX || replay_step_ + 1 < replay_piece_step_) return;
    replay_piece_step_ = SIZE_MAX;
    if (music_.stop) music_.stop();
    racing_ = play_song(replay_first_);
}

void RaceSound::update(const sim::Session& session, const SoundListener& camera, int target) {
    // (A replay of the run just driven, the race run again: its steps counted as the recorded states' are.)
    if (replay_) replay_piece(), ++replay_step_;
    std::vector<CarSoundState> s;
    s.reserve(session.cars().size());
    for (size_t i = 0; i < session.cars().size(); ++i) s.push_back(sound_state(session, i, &mix_->tables));
    if (!replay_ && recorded_.size() < kRecordSteps) recorded_.push_back(s);
    update(s, camera, target);
}

void RaceSound::update(std::span<const race::CarState> cars, const SoundListener& camera, int target) {
    // A replay of the run just recorded: each step's sound inputs as the session gave them (its contacts, landings,
    // wheels, the engine's torques), in step with the recording.
    replay_piece();
    if (replay_ && replay_step_ + 1 < recorded_.size() && recorded_[replay_step_ + 1].size() == cars.size()) {
        ++replay_step_;
        const std::vector<CarSoundState> s = recorded_[replay_step_];
        update(s, camera, target);
        return;
    }
    if (replay_) ++replay_step_;
    std::vector<CarSoundState> s;
    s.reserve(cars.size());
    for (const race::CarState& c : cars) s.push_back(sound_state(c));
    update(s, camera, target);
}

} // namespace gt4r::audio
