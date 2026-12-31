#pragma once

#include "achievements/client.h"
#include "gt4r/base/types.h"

#include <array>
#include <string>
#include <string_view>

namespace gt4r {
struct DiscInfo;
namespace db { class SpecDb; }
namespace menu { struct GameState; }
namespace race {
class RaceFlow;

// A dialog can pop back to the page underneath it without reloading that
// page. In that case the last file read is still the regulation file.
class AchievementMenuFiles {
public:
    void read(std::string_view path);
    std::string_view update(std::string_view page, std::string_view parent = {});

private:
    std::string pending_, file_, parent_;
    bool dialog_ = false;
};

struct AchievementEntry {
    u32 id = 0xffffffff, paint = 0;
    int front = -1, rear = -1, laps = 0;
    s64 last_lap = -1;
    float x = 0, y = 0, z = 0;
    u8 control = 0, driver = 0;

    void set_timing(const RaceFlow& flow, size_t index);
};

// The same view is used from the pre-race page through the result payment.
// The row IDs are looked up once per run in this release's own SpecDB.
struct AchievementRun {
    std::string event, course;
    u32 mode = 0, event_id = 0xffffffff, course_id = 0xffffffff;
    std::array<AchievementEntry, 6> cars{};
    size_t count = 0;
    int laps = 0, position = 0, camera = 0, score = 0, gear = 0;
    u32 clock = 0, lap_ms = 0, finish_ms = 0, result_ms = 359999999;
    s32 result = -2;
    u16 penalty = 0;
    std::array<u8, 4> road{};
    float hit = 0, speed_kmh = 0;
    bool grid = true, bspec = false, aids = false, mini = false, finished = false;
};

gt3r::ra::Client::Init gt4_achievements(const DiscInfo& disc);
u32 gt4_sequence(std::string_view sequence);
// Only original careers and races are eligible, even if a campaign reuses a disc row.
bool gt4_identify(AchievementRun& run, db::SpecDb& db, const std::string& region);
void gt4_menu(gt3r::ra::Memory& m, const menu::GameState& game, std::string_view project, std::string_view page,
              bool r1 = false, std::string_view regulation = {});
void gt4_race(gt3r::ra::Memory& m, const menu::GameState& game, const AchievementRun& run);
void gt4_payout(gt3r::ra::Memory& m, const menu::GameState& game, s64 prize, s32 grand);

} // namespace race
} // namespace gt4r
