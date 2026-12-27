#include "gt4r/audio/sound_library.h"

#include "base/log.h"
#include "vfs/vfs.h"

#include <cstdlib>
#include <algorithm>
#include <cctype>
#include <string_view>

namespace gt4r::audio {

bool sound_log() {
    static const bool on = std::getenv("GT4R_SOUND_LOG") != nullptr;
    return on;
}

bool sound_log_players() {
    static const bool on = [] {
        const char* e = std::getenv("GT4R_SOUND_LOG");
        return e && std::string_view(e) == "players";
    }();
    return on;
}


namespace {

const char* const kRegions[] = {"us", "jp", "uk", "eu", "kr", "tw", "cn"};

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

std::string sound_region(gt3r::Vfs& vfs) {
    for (const char* r : kRegions)
        for (const char* file : {"mid.inf", "bgmmid.inf"}) {
            const auto d = vfs.read(std::string("music/") + r + "/" + file);
            if (d && d->size() >= 0x14) return r;
        }
    return {};
}

SoundLibrary::SoundLibrary(gt3r::Vfs& vfs, std::string region) : vfs_(vfs), region_(std::move(region)) {
    if (region_.empty()) region_ = sound_region(vfs);
}

SoundLibrary::~SoundLibrary() {
    {
        std::lock_guard lock(mutex_);
        closing_ = true;
        jobs_.clear();
    }
    work_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void SoundLibrary::post(std::function<void()> job, bool first) {
    {
        std::lock_guard lock(mutex_);
        if (closing_) return;
        if (first) jobs_.push_front(std::move(job));
        else jobs_.push_back(std::move(job));
        if (!worker_.joinable())
            worker_ = std::thread([this] {
                for (;;) {
                    std::function<void()> next;
                    {
                        std::unique_lock lock(mutex_);
                        work_.wait(lock, [this] { return closing_ || !jobs_.empty(); });
                        if (closing_) return;
                        next = std::move(jobs_.front());
                        jobs_.pop_front();
                    }
                    try {
                        next();
                    } catch (const std::exception& e) {
                        LOG_WARN("Sound: %s", e.what());
                    }
                }
            });
    }
    work_.notify_all();
}

void SoundLibrary::preload() {
    post([this] {
        (void)effects();
        (void)levels();
        (void)music_groups();
        (void)streams();
    });
    // (a bank a job: a music bank asked for meanwhile is read before the banks still waiting)
    for (int b = 0; b < sound::kEffectBanks; ++b) post([this, b] { (void)effect_bank(b); });
}

std::optional<Bytes> SoundLibrary::read(const std::string& path) const {
    if (read_hook_) read_hook_(path);
    return vfs_.read(path);
}

const sound::EffectIndex& SoundLibrary::effects() {
    std::lock_guard lock(mutex_);
    if (!effects_) {
        effects_.emplace();
        try {
            if (const auto d = read("sound/gt4se.inf")) effects_ = sound::EffectIndex::parse(*d);
        } catch (const std::exception& e) {
            LOG_WARN("sound/gt4se.inf: %s", e.what());
        }
    }
    return *effects_;
}

std::shared_ptr<const sound::InstBank> SoundLibrary::effect_bank(int bank) {
    if (bank < 0 || bank >= sound::kEffectBanks) return nullptr;
    const size_t i = size_t(bank);
    for (;;) {
        std::unique_lock lock(mutex_);
        // (another thread reading it: its bank)
        loaded_.wait(lock, [&] { return bank_load_[i] != Load::Reading; });
        if (bank_load_[i] == Load::Done) return banks_[i];
        bank_load_[i] = Load::Reading;
        const u32 generation = bank_generation_[i];
        std::string path = sound::effect_bank_file(u8(bank));
        if (bank == 4 && !shutter_.empty()) path = "sound/gt4shutter" + shutter_ + ".ins";
        lock.unlock();
        // Prologue's fourth bank is the pod's effects.
        if (bank == 3 && !vfs_.exists(path)) path = "sound/gt4pod.ins";
        std::shared_ptr<const sound::InstBank> got;
        try {
            if (const auto d = read(path)) got = std::make_shared<const sound::InstBank>(sound::InstBank::parse(*d));
        } catch (const std::exception& e) {
            LOG_WARN("%s: %s", path.c_str(), e.what());
        }
        lock.lock();
        const bool current = generation == bank_generation_[i];
        if (current) banks_[i] = got, bank_load_[i] = Load::Done;
        else bank_load_[i] = Load::No; // (the shutter changed meanwhile: read the new one)
        lock.unlock();
        loaded_.notify_all();
        if (current) return got;
    }
}

void SoundLibrary::set_shutter(const std::string& type) {
    std::lock_guard lock(mutex_);
    const std::string t = lower(type);
    if (t == shutter_) return;
    shutter_ = t;
    ++bank_generation_[4];
    if (bank_load_[4] == Load::Done) bank_load_[4] = Load::No;
    banks_[4].reset();
}

const sound::VolumeTable& SoundLibrary::levels() {
    std::lock_guard lock(mutex_);
    if (!levels_) {
        levels_.emplace();
        try {
            if (const auto d = read("sound/sdvol.dat")) levels_ = sound::VolumeTable::parse(*d);
        } catch (const std::exception& e) {
            LOG_WARN("sound/sdvol.dat: %s", e.what());
        }
    }
    return *levels_;
}

void SoundLibrary::load_music_index() {
    if (music_tried_) return;
    music_tried_ = true;
    const std::string dir = "music/" + region_ + "/";
    try {
        if (const auto d = read(dir + "mid.inf"); d && d->size() >= 0x14) {
            // A group per bank: the group's name is its bank's file name.
            const sound::MusicIndex index = sound::MusicIndex::parse(*d);
            for (const auto& g : index.groups) {
                std::vector<MusicPiece> pieces;
                for (const sound::MusicRecord& r : g) pieces.push_back({r.name, dir + r.name, int(r.value), r.file, r.artist});
                groups_.push_back(g.empty() ? std::string() : g.front().name);
                pieces_.push_back(std::move(pieces));
            }
        } else if (const auto old = read(dir + "bgmmid.inf"); old && old->size() >= 0x14) {
            // The earlier index: every piece is a sequence of the one bank "bgmmid".
            const sound::MusicIndex index = sound::MusicIndex::parse(*old);
            for (const auto& g : index.groups)
                for (const sound::MusicRecord& r : g) {
                    groups_.push_back(r.name);
                    pieces_.push_back({MusicPiece{r.name, dir + "bgmmid", int(r.value), r.title, r.artist}});
                }
        }
    } catch (const std::exception& e) {
        LOG_WARN("%s: %s", dir.c_str(), e.what());
    }
}

const std::vector<std::string>& SoundLibrary::music_groups() {
    std::lock_guard lock(mutex_);
    load_music_index();
    return groups_;
}

int SoundLibrary::music_group(const std::string& name) {
    std::lock_guard lock(mutex_);
    load_music_index();
    const std::string n = lower(name);
    for (size_t i = 0; i < groups_.size(); ++i)
        if (!groups_[i].empty() && groups_[i] == n) return int(i);
    return -1;
}

std::vector<MusicPiece> SoundLibrary::music_pieces(int group) {
    std::lock_guard lock(mutex_);
    load_music_index();
    return group >= 0 && size_t(group) < pieces_.size() ? pieces_[size_t(group)] : std::vector<MusicPiece>{};
}

MusicBank SoundLibrary::music_bank(const std::string& file) {
    std::unique_lock lock(mutex_);
    // (another thread reading it: its bank)
    loaded_.wait(lock, [&] {
        const auto it = music_banks_.find(file);
        return it == music_banks_.end() || it->second.has_value();
    });
    if (const auto it = music_banks_.find(file); it != music_banks_.end()) return *it->second;
    music_banks_[file]; // (being read)
    lock.unlock();
    MusicBank b;
    try {
        const auto ins = read(file + ".ins"), sqt = read(file + ".sqt");
        if (ins && sqt) {
            b.bank = std::make_shared<const sound::InstBank>(sound::InstBank::parse(*ins));
            b.sequences = std::make_shared<const sound::SqtBank>(sound::SqtBank::parse(*sqt));
        }
    } catch (const std::exception& e) {
        LOG_WARN("%s: %s", file.c_str(), e.what());
        b = {};
    }
    lock.lock();
    if (b) music_banks_[file] = b;
    else music_banks_.erase(file); // (asked for again: read again)
    lock.unlock();
    loaded_.notify_all();
    return b;
}

std::optional<MusicBank> SoundLibrary::loaded_music_bank(const std::string& file) {
    std::lock_guard lock(mutex_);
    const auto it = music_banks_.find(file);
    if (it == music_banks_.end() || !it->second) return std::nullopt;
    return *it->second;
}

void SoundLibrary::load_music_bank(const std::string& file, std::function<void(MusicBank)> done) {
    post([this, file, done = std::move(done)] { done(music_bank(file)); }, true);
}

MusicBank SoundLibrary::music_bank(int group) {
    const std::vector<MusicPiece> pieces = music_pieces(group);
    return pieces.empty() ? MusicBank{} : music_bank(pieces.front().file);
}

const sound::MusicIndex& SoundLibrary::streams() {
    std::lock_guard lock(mutex_);
    if (!streams_) {
        streams_.emplace();
        const std::string dir = "bgm/" + region_ + "/";
        try {
            auto d = read(dir + "ads.inf");
            if (!d || d->size() < 0x14) d = read(dir + "bgmads.inf");
            if (d && d->size() >= 0x14) streams_ = sound::MusicIndex::parse(*d);
        } catch (const std::exception& e) {
            LOG_WARN("%s: %s", dir.c_str(), e.what());
        }
    }
    return *streams_;
}

std::string SoundLibrary::stream_file(int group, int number, bool intro) {
    const sound::MusicIndex& index = streams();
    if (group < 0 || size_t(group) >= index.groups.size()) return {};
    const auto& g = index.groups[size_t(group)];
    if (g.empty() || number < 0) return {};
    return "bgm/" + region_ + "/" + (intro ? "i_" : "") + g[size_t(number) % g.size()].file;
}

std::string SoundLibrary::narration_file(const std::string& code) {
    std::lock_guard lock(mutex_);
    const std::string dir = "narration/" + region_ + "/";
    if (!narrations_) {
        narrations_.emplace();
        try {
            if (const auto d = read(dir + "narration.inf"); d && d->size() >= 0x14) narrations_ = sound::MusicIndex::parse(*d);
        } catch (const std::exception& e) {
            LOG_WARN("%snarration.inf: %s", dir.c_str(), e.what());
        }
    }
    for (const auto& g : narrations_->groups)
        for (const sound::MusicRecord& r : g)
            if (r.name == code) return dir + r.file;
    return dir + code + ".ads";
}

} // namespace gt4r::audio
