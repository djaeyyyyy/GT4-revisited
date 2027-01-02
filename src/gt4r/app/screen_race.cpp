// Drive: pick a car and a course, then a race on the course's road: the first car driven with
// the pad, the others by a simple driver, all on the simulation behind race/simulation.h.
//
// GT4R_RACE="course=tsukuba,car=<label>,cars=6,view=chase,drive=auto,skip=600,paint=1,wing=p001,wheel=bbs_001w,hud=1,sim=rail"
// sets it up without the lists, for pictures: `course` a course file's name, `car` a car's label
// (or its model's name), `cars` how many on the grid, `view` in | chase | roof | back, `drive`
// auto (the computer drivers take the first car too; `ai=1` the same), line or line:<pace> (the simple driver along the
// middle of the road through the pad's frames, at that share of its pace, 0.9 when not given: a run the pad's features see
// as the player's, as the best lap's ghost) or pad, `skip` simulation steps run before the
// first picture (the start's hold is left out then), `paint` the first car's paint, `laps` the
// race's length, `limit` a time limit in seconds (no laps then), `penalty` an arcade race's penalty option (0 none, 1 the speed limit, 2 the pit lane) over its row, `auto_after` the step from which the computer drives the player's car, `qualify=1` a Free Qualify's practice of the field, `start` the start: 10 or 8 (a hold of so many seconds with the opening shots),
// <seconds> (a plain hold), none, rolling, course (the course's own: race/start_rule.h); `view=tv` the course's replay cameras;
// `eye=x:y:z:tx:ty:tz[:ux:uy:uz]` the view from that eye toward that point (with that up) through the view's own lens; `picture=b:c:s:w` the screen settings (a new game's 3:0:0:0); `driver=0` no drivers in the cars; (GT4R_DEMO_LOG=<n> logs a demonstration's car every n steps); `replay=N` drives
// N steps unseen and plays them back through the replay cameras (`photo=1`: Select there opens the photo pause; `check=1` first
// runs the replay unseen and checks every step's cars' places against the run's, with a log line); `bspec=1` a B-spec run, `pit=1` its car asked into the pits from the start (GT4R_HITCH=<ms>
// logs every frame longer than that, with the race's work and the present before it); `menus=single_race` the race
// sequence's own menus (quick-arcade) before and after the race (any sequence: solo_event,
// championship, license, mission, time_trial, freerun, practice, machinetest), `race=<label>` its event; `language=<code>`
// the race display's language (JP, US, GB, ...: as the game's options give it, with their speed unit).

#include "app/replay_scrubber.h"
#include "app/replay_timeline.h"
#include "race/replay_scrub.h"
#include "gt4r/app/app.h"
#include "gt4r/race/gt4_achievements.h"
#include "gt4r/app/page.h"
#include "gt4r/app/presence.h"
#include "gt4r/app/menu_painter.h"
#include "gt4r/app/game_options.h"
#include "gt4r/app/options_tiles.h"
#include "gt4r/app/replay_picture.h"
#include "gt4r/app/race_common.h"
#include "gt4r/app/race_hud.h"
#include "app/overlay_draw.h"
#include "overlay/sound_queue.h"
#include "gt4r/app/race_hud_prologue.h"
#include "gt4r/app/race_online_ui.h"
#include "gt4r/app/race_world.h"
#include "gt4r/app/suspend_resume.h"
#include "gt4r/app/world_record.h"
#include "gt4r/menu/no_card.h"
#include "gt4r/race/fuel_usage.h"
#include "gt4r/race/pause_suspend.h"
#include "gt4r/race/tire_wear.h"
#include "gt4r/race/suspend_career.h"
#include "gt4r/race/suspend_checkpoint.h"
#include "gt4r/race/suspend_ux.h"
#include "race/suspend_saves.h"
#include "gt4r/app/race_vr.h"
#include "gt4r/audio/app_sound.h"
#include "gt4r/audio/race_playlist.h"
#include "gt4r/audio/race_sound.h"
#include "gt4r/audio/sound_library.h"

#include "base/hitch.h"
#include "base/flight_recorder.h"
#include "base/log.h"
#include "gt4r/formats/db/mod_events.h"
#include "game/data/mod_events.h"
#include "gt4r/formats/db/race_labels.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway_gtrw.h"
#include "gt4r/input/player_controls.h"
#include "gt4r/input/race_feedback.h"
#include "gt4r/race/display_mode_prologue.h"
#include "gt4r/race/drive_camera.h"
#include "app/camera_editor.h"
#include "gt4r/race/race_fade.h"
#include "gt4r/race/race_flow.h"
#include "gt4r/race/split_lists.h"
#include "gt4r/race/rail_simulation.h"
#include "gt4r/race/replay_script.h"
#include "gt4r/race/replay_start.h"
#include "gt4r/race/replay_view.h"
#include "gt4r/race/race_recording.h"
#include "gt4r/race/recorded_race.h"
#include "gt4r/save/game_data.h"
#include "gt4r/save/best_lap_card.h"
#include "gt4r/save/codec.h"
#include "gt4r/save/host_files.h"
#include "gt4r/sim/record_image.h"
#include "gt4r/race/replay_file.h"
#include "gt4r/formats/replay/demonstration_prologue.h"
#include "gt4r/race/license_prologue.h"
#include "gt4r/race/license_rules.h"
#include "gt4r/race/license_trophy.h"
#include "gt4r/formats/model/mdls.h"
#include "overlay/car_sheet.h"
#include "render/gpu_model.h"
#include "gt4r/race/sections.h"
#include "gt4r/sim/program_prologue.h"
#include "gt4r/sim/quick_tune.h"
#include "gt4r/sim/race_rules.h"
#include "gt4r/sim/race_tires.h"
#include "gt4r/sim/car_spec.h"
#include "gt4r/sim/ground.h"
#include "gt4r/sim/start_grid.h"
#include "gt4r/race/start_camera.h"
#include "gt4r/race/start_rule.h"
#include "gt4r/app/race_free_photo.h"
#include "base/file.h"
#include "app/video_export.h"
#include "app/menu_drive.h"
#include "platform/render_scale.h"
#include "gt4r/app/race_photo.h"
#include "gt4r/app/sixtieths.h"
#include "gt4r/photo/film.h"
#include "gt4r/photo/picture.h"
#include "gt4r/race/photo_pause.h"
#include "gt4r/race/picture_settings.h"
#include "gt4r/sim/ai/course_lines.h"
#include "gt4r/sim/ai/demo_driver.h"
#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/ai/tier.h"
#include "gt4r/sim/ai/entrant.h"
#include "gt4r/sim/ai/grid.h"
#include "gt4r/sim/rules_start.h"
#include "gt4r/menu/game.h"
#include "gt4r/menu/game_settings.h"
#include "gt4r/menu/grid_rows.h"
#include "gt4r/menu/logger.h"
#include "gt4r/menu/race_natives.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/net/cpu_skill.h"
#include "gt4r/net/lobby.h"
#include "gt4r/net/net_race.h"
#include "gt4r/net/online_race.h"
#include "race/controls.h"
#include "race/race_audio.h"
#include "race/interp.h"
#include "gt4r/race/car_pose.h"

#include <algorithm>
#include <deque>
#include <bit>
#include <cmath>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <future>
#include <iterator>
#include <chrono>
#include <array>
#include <optional>
#include <map>
#include <variant>

namespace gt4r {

namespace {

namespace render = gt3r::render;

// A license test's sequence: Gran Turismo 4's "license", Prologue's "license_race".
bool is_license(const std::string& sequence) { return sequence == "license" || sequence == "license_race"; }
using RVec = render::Vec3;

constexpr int kTvView = -1; // the course's replay cameras, after the car's three views
// The states a replay keeps about the step it shows (its race run again from the record a step ahead of it), or all of a film's
// frames: indexed by step from the run's first, the steps before the window answered by its first.
constexpr size_t kStatesKept = 60 * 60 * 10; // the steps of an unrecorded race's states kept for its replay
template <class T>
struct StepWindow {
    std::deque<T> kept;
    size_t first = 0;
    size_t size() const { return first + kept.size(); }
    bool empty() const { return kept.empty(); }
    const T& operator[](size_t i) const { return kept[std::min(i < first ? 0 : i - first, kept.size() - 1)]; }
    T& operator[](size_t i) { return kept[std::min(i < first ? 0 : i - first, kept.size() - 1)]; }
    void push_back(T v) { kept.push_back(std::move(v)); }
    void clear() { kept.clear(), first = 0; }
    // The steps before `step` let go.
    void keep_from(size_t step) {
        while (first < step && kept.size() > 1) kept.pop_front(), ++first;
    }
};
constexpr int kSlotLogo = 49;              // the course's logo (Tex1)
constexpr int kSlotScenic = 48;            // the course's scenic shots (REP4): behind the race's menus

struct Setup {
    std::string course = "tsukuba";
    std::string car;
    int cars = 6;
    int view = race::DriveCamera::kChase;
    race::MonitorLens monitor;
    std::optional<race::SpecIISwitches> spec_ii; // Spec II's switches as its scripts left them (none on another disc)
    bool look_back = false;
    // `eye=x:y:z:tx:ty:tz[:ux:uy:uz]`: the view's eye, the point it looks at and its up (level when left out), the view's own lens
    // kept: for pictures matched against the original's saved states.
    std::optional<std::array<float, 9>> eye;
    bool auto_drive = false;
    float line_pad = 0; // `drive=line[:<pace>]`: the simple driver's line driven through the pad's frames at that pace (0: not)
    bool pit = false;     // `pit=1`: its car asked into the pits from the start
    RaceWorld::PlayerChoice player; // the gearbox, the aids, the wheel's (`mt=1`, `asm=0`, `tcs=0`; a race of the menus: its choices)
    bool bspec = false;   // `bspec=1`: a B-spec run (the computer drives the player's car; its display and commands)
    int skip = 0;
    // `section=1`: the device test's scene (render/device_test.h): after the skipped steps the race runs on, its section
    // measured and played again and again (Race::note_section_step).
    bool section = false;
    u32 paint = 0;
    bool hud = true;
    int laps = 3;
    int replay = 0;
    bool check_replay = false; // `check=1`: the run's replay checked against the run step by step (RaceWorld::check_steps)
    // `scrub_check=1`: the replay played through unseen, then seeks back and on checked against it (every car's state and the
    // replay's count of laps, places and lap times).
    bool scrub_check = false;
    // Screenshots (`scrub=<frame>:<action>/...`): replay scrubbing at those frames of the replay; actions pause, play, speed
    // (the next speed), seek<step>, touch (the timeline's touch layout).
    std::string scrub;
    bool smoke = true;
    bool drivers = true;
    bool reflection = true;
    bool rail = false;     // the stand-in simulation instead of the game's
    bool scripted = false; // from GT4R_RACE: no lists
    race::StartType start = race::StartType::Ten;
    race::StartChoice start_choice = race::StartChoice::Default;
    int start_seconds = 0;
    float start_speed = 0; // a rolling start's (metres per second)
    std::vector<std::array<float, 2>> test_starts; // Prologue's test's rolling start, by car: km/h, metres from the line (sim::RaceRules)
    // A single player's race whose event row gives the player's car a place and a speed (the conductor's virtual 30, 0x347618:
    // a distance not 0 with a speed; the photo drive's row: 30 m before the line at 30 km/h): km/h, metres from the line; 0: none.
    int row_start_kmh = 0, row_start_m = 0;
    float start_back = 400, start_spacing = 20; // a rolling start's last place behind the line and the gap between places (metres)
    int start_kind = 0;        // a rolling start's kind (3 a free run's; 0 by its distance)
    std::vector<race::PracticeStart> practice_starts; // a free practice's on a course without pits (the online public test), by car
    bool course_start = false; // the start the course's start code gives (race/start_rule.h)
    int course_kind = 0;       // the course's COURSE row +0x10 (race/start_rule.h CourseStart::kind)
    bool start_given = false;
    std::vector<std::string> opponents; // the other cars by label (empty: from the car list)
    std::vector<std::string> opponent_enemies; // each one's ENEMY_CARS row as drawn ("": none)
    // Each entry's start place (0 the front), by the entry's number (0 the player); empty: the player
    // at the back, the others ahead in entry order. A championship's races from the second on
    // (0x3EE9F8 / 0x3EE7C0: the entries keep their order, only their places change).
    std::vector<int> grid_slots;
    std::string sequence; // `menus=single_race`: the race's own menus (the sequence's quick project) round the race
    std::optional<std::array<u8, 0x40>> bspec_info; // a recorded race's (WorldSetup)
    std::array<u16, 3 * 64> bspec_book{}; // the B-spec driver's book and the course's marks (the request's)
    std::array<u8, 8> bspec_course_marks{};
    bool bspec_course_known = false;
    std::string wing;        // `wing=<label>`: the player's car with that fitted wing (a WING row: "p001")
    std::string wheel;       // `wheel=<label>`: the player's car on those fitted wheels (a WHEEL row: "bbs_001w")
    std::vector<u32> paints; // every car's paint (a saved replay's); empty: the player's `paint`, the others by number
    std::string replay_file; // `replay_file=<path>`: a saved replay played, or a recorded race of the disc's (replay/<name>/<name>)
    std::shared_ptr<const WorldRecord> world_record; // a saved replay's race (app/world_record.h): the world built from it
    std::shared_ptr<const sim::ai::DemoRun> demo_run; // that recorded race
    std::string entries_file; // `entries=<path>`: the entries' equipment records and grid places from a file (a captured race's)
    int demo_skip = 0;       // its steps run unseen first (`skip`)
    bool solo = false;       // a run alone (a recorded free run's)
    int save_replay = 0; // `save=1`: the run `replay=N` drove saved as a replay file; `save=N`: the run at its step N
    bool photo_pause = false; // `photo=1`: Select in its replay opens the photo pause (as the Replay Theater's and the photo drive's)
    std::string race;     // `race=<label>`: the event (the car database's RACE row) the sequence runs
    TireWearSetting tire_wear = TireWearSetting::Default; // Quick Race's choice, else a mod event's scale (tire_wear.h)
    FuelUsageSetting fuel_usage = FuelUsageSetting::Default; // Quick Race's choice, else a mod event's scale (fuel_usage.h)
    int ai_mode = -1;
    int ai_tier = -1;
    float ai_rubberband = -1.0f;
    int ai_dnf = -1;
    sim::ai::Pace pace;   // the computer drivers' (the event's)
    std::vector<u8> event_row; // the event's RACE row (its tire wear's curve); empty: none
    int limit_seconds = 0;     // `limit=<seconds>`: the race's time limit in place of its row's (checks of the time limit's finish)
    // A championship's Free Qualify (0x119310): the race's field in a free practice (no laps, no hold, the others rolling in from
    // behind the line), its best laps the grid after it.
    bool qualify = false;
    // A machine test's kind (its RACE row's laps: 1 the 0-400 m, 2 the 0-1000 m, 3 the top speed; 0 not one).
    int machine_test = 0;
    // A license test, pace car test or mission: its conductor, its rules (its row's) and its target times.
    race::Conductor conductor = race::Conductor::Other;
    race::LicenseRules rules;
    s64 targets[3] = {-1, -1, -1};
    std::map<std::string, std::variant<s32, float, std::string>> options; // the game's (the sound's volumes); empty: a new game's
    std::optional<sim::Equipment> player_equipment;  // a garage car's parts and settings
    std::optional<std::array<u8, 0x20>> player_condition; // and its condition block
    std::vector<std::optional<sim::Equipment>> opponent_equipment; // per opponent (as `opponents`): its pool's parts and settings
    std::shared_ptr<audio::RacePlaylist> playlist;   // the races' music (the game's play list)
    std::shared_ptr<const net::OnlineRace> online;   // an online race (its cars in grid order); online_order: our entries' places in it
    std::vector<size_t> online_order;                // (entry 0 is ours, the others follow in grid order)
    Bytes playlist_bytes;                            // as the options' block keeps it (a recording's header has it)
    int penalty_option = 0, tire_damage = 0;         // an arcade race's options (race::arcade_rules)
    bool penalty_given = false;
    bool is_quick_race = false;                      // launched from Quick race: never career-linked
    int auto_after = 0;                              // `auto_after=<steps>`: the computer takes the player's car from that step (checks)                      // `penalty=<0..2>`: the option over the event's row without the menus
};

// An online race's set-up: our car entry 0, the others in grid order, every car as its owner sent it on its place of the grid.
void online_set_up(Setup& setup, const std::shared_ptr<const net::OnlineRace>& online) {
    setup.online = online;
    const net::OnlineRace& o = *online;
    setup.online_order = {size_t(o.ours)};
    for (size_t i = 0; i < o.cars.size(); ++i)
        if (int(i) != o.ours) setup.online_order.push_back(i);
    setup.cars = int(o.cars.size());
    setup.laps = std::clamp(o.rules.laps, 1, 99);
    setup.opponents.clear(), setup.opponent_equipment.clear(), setup.paints.clear(), setup.grid_slots.clear();
    for (size_t e = 0; e < setup.online_order.size(); ++e) {
        const net::RaceCar& c = o.cars[setup.online_order[e]];
        if (e == 0) {
            setup.car = c.label, setup.paint = c.paint, setup.wing = c.wing;
            setup.player_equipment = c.equipment, setup.player_condition = c.condition;
            setup.player.automatic = c.automatic, setup.player.asm_on = c.asm_on, setup.player.tcs_on = c.tcs_on, setup.player.wheel_aid = c.wheel_aid, setup.player.wheel_lock = c.driver;
        } else {
            setup.opponents.push_back(c.label);
            setup.opponent_equipment.push_back(c.equipment);
        }
        setup.paints.push_back(c.paint);
        setup.grid_slots.push_back(int(setup.online_order[e]));
    }
}

Setup setup_from_env() {
    Setup s;
    const char* env = SDL_getenv("GT4R_RACE");
    if (!env) return s;
    s.scripted = true;
    for (std::string_view kv : gt3r::split(env, ',')) {
        const size_t eq = kv.find('=');
        if (eq == std::string_view::npos) continue;
        const std::string k(gt3r::trim(kv.substr(0, eq))), v(gt3r::trim(kv.substr(eq + 1)));
        if (k == "course") s.course = v;
        else if (k == "car") s.car = v;
        else if (k == "cars") s.cars = std::clamp(std::atoi(v.c_str()), 1, kMaxRaceCars);
        else if (k == "view") {
            s.view = v == "in" ? race::DriveCamera::kInCar : v == "roof" ? race::DriveCamera::kRoof : race::DriveCamera::kChase;
            if (v == "back") s.look_back = true;
            if (v == "tv") s.view = kTvView;
            if (!v.empty() && std::isdigit(static_cast<unsigned char>(v[0]))) s.view = std::atoi(v.c_str());
        } else if (k == "drive") {
            s.auto_drive = v == "auto";
            if (v.compare(0, 4, "line") == 0) s.line_pad = v.size() > 5 && v[4] == ':' ? std::clamp(float(std::atof(v.c_str() + 5)), 0.1f, 1.0f) : 0.9f;
        }
        else if (k == "ai") s.auto_drive = v != "0";
        else if (k == "eye") {
            std::array<float, 9> e{0, 0, 0, 0, 0, 0, 0, 1, 0};
            size_t i = 0;
            for (std::string_view n : gt3r::split(v, ':'))
                if (i < e.size()) e[i++] = float(std::atof(std::string(n).c_str()));
            if (i == 6 || i == 9) s.eye = e;
        } else if (k == "picture") {
            // `picture=b:c:s:w`: the screen settings of the racing views and the replays (brightness, contrast, saturation, balance)
            std::array<int, 4> p{};
            size_t i = 0;
            for (std::string_view n : gt3r::split(v, ':'))
                if (i < p.size()) p[i++] = std::clamp(std::atoi(std::string(n).c_str()), -5, 5);
            picture_settings(false).v = picture_settings(true).v = p;
        } else if (k == "language") s.options["language"] = v; // (the race display's pack and words, as the game's options give them)
        else if (k == "music") s.options["race_bgm"] = s32(v != "0"); // (the options' Race Music on or off)
        else if (k == "transmission") { // Spec II's Transmission Volume, 0 .. 3 (a race without the menus)
            s.spec_ii = race::SpecIISwitches{};
            s.spec_ii->transmission_volume = std::clamp(std::atoi(v.c_str()), 0, 3);
        }
        else if (k == "bspec") s.bspec = v != "0";
        else if (k == "pit") s.pit = v != "0";
        else if (k == "mt") s.player.automatic = v == "0";
        else if (k == "asm") s.player.asm_on = v != "0";
        else if (k == "tcs") s.player.tcs_on = v != "0";
        else if (k == "skip") s.skip = std::max(0, std::atoi(v.c_str()));
        else if (k == "section") s.section = v != "0";
        else if (k == "paint") s.paint = u32(std::max(0, std::atoi(v.c_str())));
        else if (k == "wing") s.wing = v;
        else if (k == "wheel") s.wheel = v;
        else if (k == "hud") s.hud = v != "0";
        else if (k == "replay") s.replay = std::max(0, std::atoi(v.c_str()));
        else if (k == "photo") s.photo_pause = v != "0";
        else if (k == "check") s.check_replay = v != "0";
        else if (k == "scrub_check") s.scrub_check = v != "0";
        else if (k == "scrub") s.scrub = v;
        else if (k == "smoke") s.smoke = v != "0";
        else if (k == "driver") s.drivers = v != "0";
        else if (k == "reflection") s.reflection = v != "0";
        else if (k == "sim") s.rail = v == "rail";
        else if (k == "laps") s.laps = std::clamp(std::atoi(v.c_str()), 1, 99);
        else if (k == "limit") s.limit_seconds = std::max(0, std::atoi(v.c_str()));
        else if (k == "qualify") s.qualify = v != "0", s.laps = 0, s.start = race::StartType::None, s.start_given = true;
        else if (k == "menus") s.sequence = v;
        else if (k == "auto_after") s.auto_after = std::max(0, std::atoi(v.c_str()));
        else if (k == "penalty") s.penalty_option = std::clamp(std::atoi(v.c_str()), 0, 2), s.penalty_given = true;
        else if (k == "race") s.race = v;
        else if (k == "opponents")
            for (std::string_view o : gt3r::split(v, '/')) s.opponents.emplace_back(gt3r::trim(o));
        else if (k == "replay_file") s.replay_file = v;
        else if (k == "entries") s.entries_file = v;
        else if (k == "save") s.save_replay = std::atoi(v.c_str());
        else if (k == "start") {
            s.start_given = true;
            if (v == "course") s.course_start = true;
            else if (v == "rolling") s.start = race::StartType::Rolling, s.start_speed = 80 / 3.6f;
            else if (v == "none") s.start = race::StartType::None;
            else if (v == "8") s.start = race::StartType::Eight;
            else if (v == "10") s.start = race::StartType::Ten;
            else s.start = race::StartType::Given, s.start_seconds = std::clamp(std::atoi(v.c_str()), 0, 60);
        }
    }
    // (A run driven unseen for its replay: the computer drivers drive the player's car too, not the
    // simple driver.)
    if (s.replay > 0) s.auto_drive = true;
    return s;
}

// A car's paints' label (the label of its VARIATION rows less the row's number: "ford0006"), as a film's race header names them.
std::string paint_set(db::SpecDb* db, const std::string& car) {
    if (!db) return {};
    const db::Labels* cars = db->labels("GENERIC_CAR");
    const db::Table* link = db->table("CAR_VARIATION_american");
    if (!cars || !link) return {};
    const std::optional<u32> id = cars->id(car);
    if (!id) return {};
    const ByteSpan l = link->row(*id);
    if (l.size() < 4) return {};
    return db->paint_model("american", rd32(l, 0));
}

// The sequences the free run's conductor runs (DynamicsConductorFreeRun: the arcade's time trial, the free run, Gran Turismo
// mode's practice): the player's car alone, no number of laps (its virtual 37 answers 0).
bool free_run(const std::string& sequence) { return sequence == "time_trial" || sequence == "freerun" || sequence == "practice"; }
// A free practice (RaceFreePractice, its conductor DynamicsConductorFreePractice): the practice (0x1181C8) and a championship's
// Free Qualify (0x119310). No hold (vf10 0x3F4EF0: start type 3); the player's car a pit start in its box (vf30 0x3F4F10:
// kind 6), the others rolling in from behind the line; places by best laps (race::FlowSetup::practice_grid).
bool free_practice(const Setup& setup) { return setup.qualify || setup.sequence == "practice"; }

// The course's start (race/start_rule.h): its kind always; with `start` its start code's start, a
// rolling start at the distance, speed and spacing of its drivers' file.
void apply_course_start(App& app, Setup& setup, bool start) {
    db::SpecDb* sdb = app.db();
    if (!sdb) return;
    race::CourseStart cs = race::course_start(*sdb, setup.course);
    if (const std::optional<Bytes> ad = app.vfs()->read("crs/" + setup.course + ".ad")) race::apply_drivers_file(cs, *ad);
    setup.course_kind = cs.kind;
    setup.practice_starts.clear();
    if (free_practice(setup) && !cs.pits && online_test_disc(app)) { // (no box to start from: everybody rolls in)
        setup.practice_starts = race::practice_starts(cs, size_t(std::max(1, setup.cars)));
        setup.start = race::StartType::Rolling, setup.start_kind = 3;
        setup.start_speed = setup.practice_starts[0].speed_kmh / 3.6f, setup.start_back = -setup.practice_starts[0].distance_m;
        return;
    }
    if (!start) return;
    // (A standing start's hold: the event's row's, set in RaceScreen::start (race::row_start). A test's start: load_test.)
    setup.start = cs.rolling ? race::StartType::Rolling : race::StartType::Ten;
    setup.start_speed = cs.speed(), setup.start_back = cs.distance_m, setup.start_spacing = cs.spacing_m;
    // A forced roll on dirt or snow can otherwise put the field before a tight bend at 80 km/h
    // (Grand Canyon). Give the leader a short run-up. Fields over six extend backwards below.
    if (setup.start_choice == race::StartChoice::Rolling && !cs.rolling && cs.can_choose_start() && (cs.kind == 2 || cs.kind == 3)) {
        setup.start_speed = std::min(setup.start_speed, 50.0f / 3.6f);
        setup.start_back = 50.0f + float(std::clamp(setup.cars - 1, 0, 5)) * setup.start_spacing;
    }
    // A free run (DynamicsConductorFreeRun::vf30 0x3F5670): the course's free run-up, or the grid.
    if (setup.solo || free_run(setup.sequence)) {
        if (const bool prologue = sdb->prologue(); !prologue) {
            setup.start = cs.free_speed_kmh > 0 ? race::StartType::Rolling : race::StartType::Ten;
            setup.start_speed = cs.free_speed_kmh / 3.6f, setup.start_back = cs.free_distance_m, setup.start_kind = 3;
            if (free_run(setup.sequence)) setup.laps = 0;
            if (free_practice(setup)) setup.start = race::StartType::None; // (not the free run's run-up: a pit start)
        }
    }
}

// A Quick race choice or mod event rule can override the course start. Rolling uses
// the course's speed (the program's 80 km/h, 400 m, 20 m where the course has none).
void apply_start_override(App& app, Setup& setup, const std::string& race_code) {
    if (db::SpecDb* sdb = app.db()) {
        const race::CourseStart cs = race::course_start(*sdb, setup.course);
        const race::StartChoice safe_choice = cs.can_choose_start() ? setup.start_choice : race::StartChoice::Default;
        if (const std::optional<race::StartType> start = race::race_start_override(*sdb, race_code, safe_choice)) setup.start = *start;
    }
}

// The disc's region ("us", "uk", "jp"): the prefix of its license tests' and missions' labels.
std::string region_of(App& app) { return app.disc() ? app.disc()->info().region : std::string("us"); }
std::vector<std::string> race_movie(App& app, const char* name) {
    return race::race_movie_paths(name, app.disc() ? app.disc()->info().language : std::string(), app.db() && app.db()->prologue());
}

// The results movies (the race's, a license test's), read ahead on a thread of their own while the race runs: the disc
// read and the parse held the first frame after the player's finish for ~80 ms on a tablet.
struct ResultMovies {
    std::shared_ptr<const race::StrobeMovie> result, license;
};
ResultMovies read_result_movies(gt3r::Vfs& vfs, const std::vector<std::string>& result_paths, const std::vector<std::string>& license_paths) {
    ResultMovies m;
    const auto first = [&vfs](const std::vector<std::string>& paths, const char* what) -> std::shared_ptr<const race::StrobeMovie> {
        for (const std::string& path : paths)
            try {
                if (const std::optional<Bytes> file = vfs.read(path); file && race::StrobeMovie::is_movie(*file))
                    return std::make_shared<const race::StrobeMovie>(race::StrobeMovie::parse(*file));
            } catch (const std::exception& e) {
                LOG_WARN("%s: %s", what, e.what());
            }
        return nullptr;
    };
    m.result = first(result_paths, "Results");
    m.license = first(license_paths, "License results");
    return m;
}

// A license test's, pace car test's or mission's event: its row, rules, target times and start. The conductors' starts
// (0x3F6278) never read the course's start code: a place of the row's own (moving when it has a speed), else the grid; a
// standing start holds 8 s (start type 1: the demonstrations' recordings run a 480-step hold before the car moves).
void load_test(App& app, Setup& setup, const std::string& code) {
    setup.conductor = race::Conductor::Other, setup.rules = {};
    for (s64& t : setup.targets) t = -1;
    const bool test = is_license(setup.sequence) || setup.sequence == "mission";
    if (!test && (!setup.sequence.empty() || code.empty())) return;
    db::SpecDb* sdb = app.db();
    if (!sdb) return;
    try {
        gt3r::Vfs* vfs = app.vfs();
        const db::RaceEvents events(*sdb, [vfs](const std::string& path) { return vfs->read(path); });
        if (const std::optional<db::RaceEvent> e = db::find_event(events, code, region_of(app))) {
            setup.event_row = e->bytes;
            if (!test) { // (an event by its label without the menus: its row and its drivers' pace)
                setup.pace = sim::ai::pace_for(*e);
                return;
            }
            for (size_t k = 0; k < 3; ++k) setup.targets[k] = e->target_ms[k] > 0 ? s64(e->target_ms[k]) : -1;
            setup.rules = race::LicenseRules::from_row(e->bytes, online_test_disc(app));
            if (app.disc() && app.disc()->info().game != Game::Prologue) setup.conductor = race::conductor_for(setup.sequence, code);
        }
    } catch (const std::exception& e) {
        LOG_WARN("Drive: the test's event: %s", e.what());
    }
    if (!setup.start_given && setup.conductor != race::Conductor::Other)
        setup.start = race::RowStart::from_row(setup.event_row).moving(setup.conductor) ? race::StartType::Moving : race::StartType::Eight;
    else if (!setup.start_given && setup.test_starts.empty()) { // (a Prologue test on the move: prologue_test_start's)
        setup.start = race::StartType::Eight;
        if (sdb->prologue()) setup.start = race::StartType::Given, setup.start_seconds = 4; // (its start type 1: 4 s, 0x37A7B8)
    }
}

// Whether a license test races other cars: one of Prologue's with a grid of its own (26 .. 35; `grid` its number of cars), or
// one behind a pace car (the Training conductor's). Every other test runs the player's car alone.
bool test_with_cars(App& app, const Setup& setup, int& grid) {
    grid = 0;
    if (!is_license(setup.sequence)) return false;
    if (db::SpecDb* sdb = app.db(); sdb && sdb->prologue()) {
        gt3r::Vfs* vfs = app.vfs();
        const std::optional<db::RaceEvent> e = db::RaceEvents(*sdb, [vfs](const std::string& path) { return vfs->read(path); }).event(setup.race);
        if (e && e->grid > 1) {
            grid = e->grid;
            return true;
        }
    }
    return race::conductor_for(setup.sequence, setup.race) == race::Conductor::Training;
}

// World entries take their appearance from setup.paints if present. Preserve
// the actual draw for all cars, replacing only an explicit custom finish.
void field_paints(Setup& setup, const std::vector<sim::ai::GridEntry>& grid, const std::vector<sim::Equipment>& equipment, bool preview) {
    setup.paints.clear();
    bool custom = false;
    std::vector<u32> paints{setup.paint};
    for (size_t i = 0; i < grid.size(); ++i) {
        const auto& g = grid[i];
        if (g.player) continue;
        const auto pick = db::installed_event_paint(g.car, g.paint);
        if (pick) {
            custom = true;
            LOG_INFO("Drive: %s %zu, %s in %s", preview ? "preview" : "opponent", i + 1, g.car.c_str(), pick->id.c_str());
        }
        const int finish = i < equipment.size() && equipment[i].part(sim::Equipment::Variation) != db::kNoPart ? equipment[i].b(0x18) : 0xFF;
        const u32 color = pick ? u32(g.paint) : finish == 0xFF ? u32(paints.size()) : u32(finish);
        if (preview && !i) paints[0] = setup.paint = color;
        else paints.push_back(color);
    }
    if (custom) setup.paints = std::move(paints);
}

// The event's grid (the opponents drawn from its pool, the player last), each opponent with its pool's
// parts, settings and paint (docs/specs/ai.md "Who races"), and the drivers' pace.
void draw_grid(App& app, Setup& setup, const menu::RaceRequest& q) {
    db::SpecDb* sdb = app.db();
    if (!sdb) return;
    try {
        gt3r::Vfs* vfs = app.vfs();
        const db::RaceEvents events(*sdb, [vfs](const std::string& path) { return vfs->read(path); });
        // The opponents the scripts chose (sim::ai::scripted_entries: none when an event page leaves overwrite_enemy_num 0,
        // whatever an earlier race left in the table), their paints in entry_paints.
        menu::RaceRequest asked = q;
        std::vector<int> paints;
        std::vector<std::string> rows; // an entry's ENEMY_CARS row (Arcade's dirt and snow versions, MCarData.ShiftCarCode)
        asked.entries.clear();
        const std::optional<db::RaceEvent> event = db::find_event(events, q.race, region_of(app));
        const std::string& sequence = q.sequence.empty() ? setup.sequence : q.sequence;
        asked.sequence = sequence;
        for (const size_t i : sim::ai::scripted_entries(q, event ? sim::ai::grid_places(events, *event, asked) : 0)) {
            asked.entries.push_back(q.entries[i]);
            paints.push_back(i < q.entry_paints.size() ? q.entry_paints[i] : -1);
            rows.push_back(i < q.entry_enemies.size() ? q.entry_enemies[i] : std::string());
        }
        // (grid_for reads the table as the scripts leave it: entry 0 the player's, the opponents from 1)
        if (!asked.entries.empty()) {
            asked.entries.insert(asked.entries.begin(), q.car);
            asked.overwrite_enemy_num = s32(paints.size());
        }
        sim::ai::RaceRandom& random = sim::ai::race_random(); // (the program's one generator, kept while the app runs)
        const bool online_test = online_test_disc(app);
        random.set_online_test(online_test);
        const bool prologue_test = event && sdb->prologue() && event->label.rfind("l0p", 0) == 0;
        const bool training = event && !sdb->prologue() && (sequence == "mission" || is_license(sequence)); // (no draw: the pool in its order)
        std::vector<sim::ai::GridEntry> grid, drawn; // (drawn: the pool's grid before the scripts' opponents, for the paint choice)
        // A grid of one car with no opponents chosen (Quick race's custom race with none) is the player alone: no draw from the
        // event row's pool.
        const bool alone = q.max_entry == 1 && asked.entries.empty();
        if (!training && !alone) grid = sim::ai::grid_for(events, asked, random, online_test, &drawn);
        if (!asked.entries.empty())
            for (size_t i = 0; i < grid.size() && i < paints.size(); ++i) {
                if (!grid[i].player && grid[i].paint < 0) grid[i].paint = paints[i];
                if (!grid[i].player && !rows[i].empty()) grid[i].enemy = rows[i]; // (its parts and settings: sim::ai::entry_equipment)
            }
        // A test or mission with other cars: its pool in order (RaceTrainingInformation 0x3ECB68: car i entry min(i, the pool's last),
        // without a paint of its own paint 0), entry 0 the player's car, on the grid the others in that order and the player last
        // (0x3ECC70; Prologue's 0x3E1C20).
        if (prologue_test || training) {
            grid.clear();
            const std::vector<db::Opponent> pool = events.pool(*event);
            for (size_t i = 1; !pool.empty() && int(i) < event->grid && (training || i < pool.size()); ++i) {
                const db::Opponent& o = pool[std::min(i, pool.size() - 1)];
                sim::ai::GridEntry g;
                g.car = o.car, g.paint = training ? std::max(o.paint, 0) : o.paint, g.parts = o.parts, g.param = o.param, g.enemy = o.enemy;
                grid.push_back(g);
            }
            sim::ai::GridEntry me;
            me.car = q.car, me.paint = q.paint, me.player = true;
            grid.push_back(me);
        }
        std::optional<sim::Program> program;
        if (Disc* disc = app.disc()) try {
                program = sim::Program::load(*disc);
            } catch (const std::exception& e) {
                LOG_WARN("Drive: the program: %s", e.what());
            }
        setup.opponents.clear(), setup.opponent_equipment.clear(), setup.opponent_enemies.clear();
        // Every car's equipment, the paints the race chooses drawn among the grid's (sim::ai::grid_equipment).
        const std::vector<sim::Equipment> equipment = program ? sim::ai::grid_equipment(*sdb, *program, events, grid, random, nullptr, training || prologue_test ? nullptr : &drawn) : std::vector<sim::Equipment>{};
        for (size_t i = 0; i < grid.size(); ++i) {
            const sim::ai::GridEntry& g = grid[i];
            if (g.player) continue;
            setup.opponents.push_back(g.car), setup.opponent_enemies.push_back(g.enemy);
            if (i < equipment.size() && equipment[i].part(sim::Equipment::Variation) != db::kNoPart) {
                const sim::Equipment& eq = equipment[i];
                setup.opponent_equipment.emplace_back(eq);
                LOG_INFO("Drive: opponent %s%s%s (output %d per mille, paint %d)", g.car.c_str(), g.enemy.empty() ? "" : " as ", g.enemy.c_str(),
                         int(eq.h(sim::Equipment::OutputFactor)), int(eq.b(0x18)));
            } else {
                setup.opponent_equipment.emplace_back();
            }
        }
        field_paints(setup, grid, equipment, false);
        if (!setup.opponents.empty()) setup.cars = int(setup.opponents.size()) + 1;
        // (An arcade race of a car without an event's row: sample_entry_6, the original's, whatever its number of cars; it counts fuel.)
        const std::string race = q.race.empty() && (q.sequence == "single_race" || setup.sequence == "single_race") ? std::string("sample_entry_6") : q.race;
        if (const std::optional<db::RaceEvent> e = db::find_event(events, race, region_of(app))) setup.pace = sim::ai::pace_for(*e), setup.event_row = e->bytes;
        LOG_INFO("Drive: the event's row %s (%zu bytes)", race.c_str(), setup.event_row.size());
    } catch (const std::exception& e) {
        LOG_WARN("Drive: the event's grid: %s", e.what());
    }
}

// An event's Preview (the sequence race_view, docs/formats/race_flow.md "An event's Preview"): the race the event's row is
// (MGame.race_code; the scripts' course_code is not read: its course is the row's), every place of its grid drawn from its pool
// (sim::ai::preview_grid), the first drawn in the place of the player's car (last on the grid, the computer driving it), the
// others ahead in the order drawn, each with its pool's parts and settings and the paints the race chooses. False without the
// event's row (the race as the request has it then).
bool preview_field(App& app, Setup& setup, const menu::RaceRequest& q) {
    db::SpecDb* sdb = app.db();
    if (!sdb || !app.disc() || q.race.empty()) return false;
    try {
        gt3r::Vfs* vfs = app.vfs();
        const db::RaceEvents events(*sdb, [vfs](const std::string& path) { return vfs->read(path); });
        const std::optional<db::RaceEvent> e = db::find_event(events, q.race, region_of(app));
        if (!e || e->course.empty() || e->grid < 1) return false;
        sim::ai::RaceRandom& random = sim::ai::race_random();
        random.set_online_test(online_test_disc(app));
        const std::vector<sim::ai::GridEntry> grid = sim::ai::preview_grid(events, *e, random);
        if (grid.empty()) return false;
        const std::vector<sim::Equipment> equipment = sim::ai::grid_equipment(*sdb, sim::Program::load(*app.disc()), events, grid, random);
        const auto has = [&](size_t i) { return i < equipment.size() && equipment[i].part(sim::Equipment::Variation) != db::kNoPart; };
        setup.course = e->course;
        setup.car = grid[0].car;
        if (has(0)) setup.player_equipment = equipment[0], setup.paint = u32(equipment[0].b(0x18));
        else setup.player_equipment.reset(), setup.paint = u32(std::max(grid[0].paint, 0));
        setup.player_condition.reset();
        setup.opponents.clear(), setup.opponent_equipment.clear();
        for (size_t i = 1; i < grid.size(); ++i) {
            setup.opponents.push_back(grid[i].car);
            setup.opponent_equipment.emplace_back(has(i) ? std::optional<sim::Equipment>(equipment[i]) : std::nullopt);
        }
        field_paints(setup, grid, equipment, true);
        setup.cars = int(grid.size());
        setup.pace = sim::ai::pace_for(*e), setup.event_row = e->bytes;
        setup.auto_drive = true;
        LOG_INFO("Drive: the Preview of %s on %s: %zu cars, %s in the player's place", e->label.c_str(), e->course.c_str(), grid.size(), grid[0].car.c_str());
        return true;
    } catch (const std::exception& ex) {
        LOG_WARN("Drive: the Preview's field: %s", ex.what());
    }
    return false;
}

// A test's or mission's own car: entry 0 of its event's pool with that entry's parts and settings (both games: the license
// demonstrations' files hold the same for their car), when the request's car is that one and no garage car's.
void test_car(App& app, Setup& setup, const menu::RaceRequest& q) {
    db::SpecDb* sdb = app.db();
    const std::string& sequence = q.sequence.empty() ? setup.sequence : q.sequence; // (the menus' own request names none)
    if (!sdb || !app.disc() || q.garage_slot >= 0 || q.race.empty() || (!is_license(sequence) && sequence != "mission")) return;
    try {
        gt3r::Vfs* vfs = app.vfs();
        const db::RaceEvents events(*sdb, [vfs](const std::string& path) { return vfs->read(path); });
        const std::optional<db::RaceEvent> e = db::find_event(events, q.race, region_of(app));
        if (!e) return;
        const std::vector<db::Opponent> pool = events.pool(*e);
        if (pool.empty() || pool[0].car != (q.car.empty() ? setup.car : q.car)) return; // (Prologue's lessons name none: the event's)
        sim::ai::GridEntry g;
        g.car = pool[0].car, g.paint = (sdb->prologue() || q.paint < 0 || sequence == "mission") && pool[0].paint >= 0 ? pool[0].paint : q.paint, g.parts = pool[0].parts, g.param = pool[0].param, g.enemy = pool[0].enemy;
        sim::Equipment eq;
        if (!sim::ai::entry_equipment(*sdb, sim::Program::load(*app.disc()), events, g, eq)) return;
        setup.player_equipment = eq;
        if (g.paint >= 0) setup.paint = u32(g.paint);
        LOG_INFO("Drive: the test's car %s as %s (%s, %s)", g.car.c_str(), g.enemy.c_str(), g.parts.c_str(), g.param.c_str());
    } catch (const std::exception& e) {
        LOG_WARN("Drive: the test's car: %s", e.what());
    }
}

// The player's car when the scripts set entry 0 to an ENEMY_CARS row (Arcade's dirt and snow versions, MCarData.ShiftCarCode;
// the program's entry holds the row's code): the row's parts and settings, the paint chosen.
void entry_row_car(App& app, Setup& setup, const menu::RaceRequest& q) {
    db::SpecDb* sdb = app.db();
    if (!sdb || !app.disc() || q.car_enemy.empty() || q.garage_slot >= 0 || setup.player_equipment) return;
    try {
        gt3r::Vfs* vfs = app.vfs();
        const db::RaceEvents events(*sdb, [vfs](const std::string& path) { return vfs->read(path); });
        sim::ai::GridEntry g;
        g.car = q.car, g.enemy = q.car_enemy, g.paint = q.paint, g.player = true;
        sim::Equipment eq;
        if (!sim::ai::entry_equipment(*sdb, sim::Program::load(*app.disc()), events, g, eq)) return;
        setup.player_equipment = eq;
        LOG_INFO("Drive: the player's car %s as %s", q.car.c_str(), q.car_enemy.c_str());
    } catch (const std::exception& e) {
        LOG_WARN("Drive: the player's car: %s", e.what());
    }
}

// The tires Arcade's races put on every entry (RaceArcade's virtual 92 and RaceFreeRun's, sim/race_tires.h): the kind chosen on
// the driving options (0x111B50, 0x112FE8 give it to all), dirt's or snow's on those courses; a free run's car its own.
// (The race menus' Quick Tune changes the player's kinds as a run starts: apply_quick_tune.)
void arcade_tires(App& app, Setup& setup, const menu::RaceRequest& q) {
    const bool arcade = setup.sequence == "single_race" || setup.sequence == "time_trial";
    db::SpecDb* sdb = app.db();
    if ((!arcade && setup.sequence != "freerun") || !sdb || sdb->prologue() || !app.disc()) return;
    try {
        const sim::Program program = sim::Program::load(*app.disc());
        if (!program.known()) return;
        const std::optional<sim::CourseRow> row = sim::course_row(*sdb, setup.course);
        gt3r::Vfs* vfs = app.vfs();
        const sim::FileReader read = [vfs](const std::string& path) { return vfs->read(path); };
        auto fit = [&](const std::string& label, std::optional<sim::Equipment>& eq) {
            sim::Equipment e;
            if (eq) e = *eq;
            else if (!sim::stock_car(*sdb, program, label, e)) return;
            else e.set_b(0x18, 0xFF); // (its paint the race's choice, as without equipment)
            if (sim::fit_race_tires(*sdb, read, e, row ? row->kind : 0, arcade ? std::clamp(q.tire, 0, 12) : -1)) eq = e;
        };
        fit(setup.car, setup.player_equipment);
        setup.opponent_equipment.resize(setup.opponents.size());
        for (size_t i = 0; i < setup.opponents.size(); ++i) fit(setup.opponents[i], setup.opponent_equipment[i]);
        if (setup.player_equipment)
            LOG_INFO("Drive: the race's tires: kinds %d and %d on the player's car (%d chosen)", int(sim::tire_kind(*sdb, *setup.player_equipment, 0)),
                     int(sim::tire_kind(*sdb, *setup.player_equipment, 1)), arcade ? q.tire : -1);
    } catch (const std::exception& e) {
        LOG_WARN("Drive: the race's tires: %s", e.what());
    }
}

// Any of the pad's buttons pressed this frame.
bool any_button_pressed(const MenuInput& m) {
    for (size_t b = 0; b < gt3r::kPadButtonCount; ++b)
        if (m.pressed(PadButton(b))) return true;
    return false;
}
// The entries of a file: u32 the cars, then each its equipment record (0x178 bytes) and its grid place (u32).
void load_entries(App& app, Setup& setup) {
    std::FILE* fp = std::fopen(setup.entries_file.c_str(), "rb");
    if (!fp || !app.db()) return;
    u32 n = 0;
    if (std::fread(&n, 4, 1, fp) != 1) n = 0;
    setup.cars = int(std::min<u32>(n, u32(kMaxRaceCars)));
    setup.opponents.clear(), setup.opponent_equipment.clear(), setup.paints.clear(), setup.grid_slots.clear();
    const db::Labels* labels = app.db()->labels("GENERIC_CAR");
    for (u32 i = 0; i < u32(setup.cars); ++i) {
        sim::Equipment eq;
        u32 place = 0;
        if (std::fread(eq.bytes.data(), eq.bytes.size(), 1, fp) != 1 || std::fread(&place, 4, 1, fp) != 1) break;
        u32 code = 0;
        std::memcpy(&code, eq.bytes.data(), 4);
        const std::string* car = labels ? labels->label(code) : nullptr;
        if (i == 0) setup.car = car ? *car : std::string(), setup.player_equipment = eq;
        else setup.opponents.push_back(car ? *car : std::string()), setup.opponent_equipment.emplace_back(eq);
        setup.paints.push_back(eq.b(0x18)), setup.grid_slots.push_back(int(place));
    }
    std::fclose(fp);
}
// Prologue's recorded race (replay/JP/<name>/<name>, the title's time-out's: formats/replay/demonstration_prologue.h) as a
// recording of Gran Turismo 4's: its race and course, its entries' cars with the file's parts (Gran Turismo 4's places up to
// +0xF0), gears (+0xF8, ours +0x110) and settings (+0x108 .. +0x13B, ours 0x20 later) over each car as sold, its places,
// gearbox and aids, and car 0's records.
std::optional<sim::ai::DemoRun> prologue_recorded_race(App& app, const Bytes& file, const sim::Program& program, const std::string& name, std::string* error) {
    db::SpecDb* sdb = app.db();
    const std::optional<replay::prologue::Run> run = replay::prologue::Run::parse(file, replay::prologue::delta_bases(program), error);
    if (!run) return std::nullopt;
    gt3r::Vfs* vfs = app.vfs();
    const db::RaceEvents events(*sdb, [vfs](const std::string& path) { return vfs->read(path); });
    sim::ai::DemoRun r;
    r.label = name;
    replay::Demonstration& d = r.demo;
    d.race_class = run->race_class, d.code_b0 = run->event, d.code_b8 = run->course, d.time_ms = run->time_ms, d.time2_ms = run->time2_ms;
    std::copy(run->information.begin(), run->information.end(), d.information.begin());
    const db::Labels* cars = sdb->labels("GENERIC_CAR");
    for (const replay::prologue::Entry& f : run->entries) {
        replay::DemoEntry e;
        const std::string* car = cars ? cars->label(u32(f.code(0))) : nullptr;
        sim::ai::GridEntry g;
        g.car = car ? *car : std::string();
        if (g.car.empty() || !sim::ai::entry_equipment(*sdb, program, events, g, e.equipment)) {
            if (error) *error = "no car " + std::to_string(f.code(0));
            return std::nullopt;
        }
        std::copy(f.equipment.begin(), f.equipment.begin() + 0xF0, e.equipment.bytes.begin());
        std::copy(f.equipment.begin() + 0xF8, f.equipment.begin() + 0x108, e.equipment.bytes.begin() + 0x110);
        std::copy(f.equipment.begin() + 0x108, f.equipment.begin() + 0x13B, e.equipment.bytes.begin() + 0x128);
        e.condition = f.condition, e.x198 = f.x160, e.grid_place = f.grid_place, e.pedal_style = f.pedal_style, e.driver_kind = f.driver_kind;
        e.aids = {f.asm_on, f.tcs_on, 0, 0};
        d.entries.push_back(std::move(e));
    }
    d.streams = run->streams;
    if (!d.streams.empty())
        for (const replay::PadRecord& p : d.streams[0].frames) r.pads.push_back({p.bytes});
    return r;
}

// A recorded race of the disc's (the Replay Theater's Demo tab: docs/formats/replay.md): its course, laps, cars with their
// parts, settings and places, its event's row; false when the disc has none by that path.
bool load_recorded_race(App& app, Setup& setup, const std::optional<Bytes>& file) {
    db::SpecDb* sdb = app.db();
    Disc* disc = app.disc();
    if (!file || !sdb || !disc) return false;
    const sim::Program program = sim::Program::load(*disc);
    std::string error;
    const std::string name = setup.replay_file.substr(setup.replay_file.find_last_of("/\\") + 1);
    std::optional<sim::ai::DemoRun> run = sdb->prologue() ? prologue_recorded_race(app, *file, program, name, &error) : sim::ai::DemoRun::load_replay(*file, program, name, &error);
    if (!run || run->demo.entries.empty()) throw FormatError(setup.replay_file + ": " + (error.empty() ? "no entries" : error));
    auto label = [&](const char* table, u64 code) {
        const db::Labels* l = sdb->labels(table);
        const std::string* s = l ? l->label(u32(code)) : nullptr;
        return s ? *s : std::string();
    };
    const replay::Demonstration& d = run->demo;
    setup.course = label("COURSE", d.code_b8), setup.race = label("RACE", d.code_b0);
    u32 laps = 0;
    std::memcpy(&laps, d.information.data(), 4);
    setup.laps = int(laps);
    setup.cars = int(d.entries.size());
    setup.bspec_info.emplace();
    std::memcpy(setup.bspec_info->data(), d.information.data() + 0x20, 0x40);
    setup.solo = d.race_class == "RaceFreeRun" || d.race_class == "RaceSolitaire";
    setup.bspec = false;
    setup.opponents.clear(), setup.opponent_equipment.clear(), setup.paints.clear(), setup.grid_slots.clear();
    for (size_t i = 0; i < d.entries.size(); ++i) {
        const replay::DemoEntry& e = d.entries[i];
        u64 code = 0;
        std::memcpy(&code, e.equipment.bytes.data(), 8);
        const std::string car = label("GENERIC_CAR", code);
        if (car.empty()) LOG_WARN("Drive: the recorded race: no car %llx", (unsigned long long)code);
        if (i == 0) setup.car = car, setup.player_equipment = e.equipment, setup.player_condition = e.condition;
        else setup.opponents.push_back(car), setup.opponent_equipment.emplace_back(e.equipment);
        setup.paints.push_back(e.equipment.b(0x18));
        setup.grid_slots.push_back(e.grid_place);
    }
    gt3r::Vfs* vfs = app.vfs();
    if (const std::optional<db::RaceEvent> e = db::RaceEvents(*sdb, [vfs](const std::string& path) { return vfs->read(path); }).event(setup.race))
        setup.pace = sim::ai::pace_for(*e), setup.event_row = e->bytes;
    if (d.race_class == "RaceArcadeSingle") { // (the options as the recording's race had them: the race information's +4, +8)
        u32 rules[2];
        std::memcpy(rules, d.information.data() + 4, 8);
        race::arcade_rules(setup.event_row, int(rules[0]), int(rules[1]));
    }
    setup.demo_skip = std::exchange(setup.skip, 0), setup.replay = 0, setup.sequence.clear();
    if (d.race_class == "RaceLicense" || d.race_class == "RaceTraining") setup.sequence = "license"; // (its start, rules and conductor: load_test)
    else apply_course_start(app, setup, true);
    LOG_INFO("Drive: the recorded race %s: %s on %s, %zu cars, %d laps, %zu steps (%d ms, best lap %d ms)", setup.replay_file.c_str(), d.race_class.c_str(), setup.course.c_str(), d.entries.size(),
             setup.laps, run->steps(), d.time_ms, d.time2_ms);
    setup.demo_run = std::make_shared<const sim::ai::DemoRun>(std::move(*run));
    return true;
}

} // namespace

bool online_test_disc(App& app) {
    return app.disc() && app.disc()->info().game == Game::GT4 && sim::Program::load(*app.disc()).release() == sim::Release::OnlineTest;
}

// The screen settings of the racing views and of the replays and B-spec races, kept while the app
// runs. ❓ The options' Picture Quality page keeps them in MOption (race_color_correction,
// replay_color_correction: four numbers each); the menus here do not hold them as numbers yet.
race::PictureSettings& picture_settings(bool replay) {
    static race::PictureSettings race_views, replays{race::PictureSettings::kReplayDefault};
    return replay ? replays : race_views;
}

// An arcade single race by the game's options, whatever its row holds.
void apply_arcade_options(Setup& setup) {
    const menu::GameSettings o = menu::settings_from(setup.options);
    setup.penalty_option = o.penalty == "SPEED_LIMITATION" ? 1 : o.penalty == "PASSING_PITLANE" ? 2 : 0, setup.tire_damage = o.tire_damage;
    race::arcade_rules(setup.event_row, setup.penalty_option, setup.tire_damage);
}

// The screen settings from the game's options (the Picture Quality page's race_color_correction,
// replay_color_correction) at a race's start, and what the pause changed back into them after it.
void pictures_from_options(const std::map<std::string, menu::OptionValue>& options) {
    const menu::GameSettings s = menu::settings_from(options);
    picture_settings(false).v = s.race_picture, picture_settings(true).v = s.replay_picture;
}
void pictures_to_options(std::map<std::string, menu::OptionValue>& options) {
    options["race_color_correction"] = menu::picture_text(picture_settings(false).v);
    options["replay_color_correction"] = menu::picture_text(picture_settings(true).v);
}

// The game's play list of the races' music as the race's sound takes it (null: none filled), and
// what a race leaves of it (its position, the pieces played) back in the game.
std::shared_ptr<audio::RacePlaylist> playlist_from(const menu::GameState::PlayList& list) {
    if (list.rows == 0) return nullptr;
    auto p = std::make_shared<audio::RacePlaylist>(std::min<size_t>(list.rows, list.row.size()));
    for (size_t i = 0; i < p->rows().size(); ++i) {
        audio::RacePlaylist::Row& r = p->rows()[i];
        r.enabled = list.row[i].enabled != 0, r.played = list.row[i].played != 0, r.order = list.row[i].order;
    }
    p->set_position(list.position);
    p->set_shuffle(list.shuffle != 0, list.seed);
    return p;
}
void playlist_to(const audio::RacePlaylist& p, menu::GameState::PlayList& list) {
    list.position = u16(std::max(0, p.position()));
    for (size_t i = 0; i < p.rows().size() && i < list.row.size(); ++i) list.row[i].played = p.rows()[i].played ? 1 : 0;
}

void resume_playlist(App& app, menu::GameState::PlayList& list) {
    if (const std::shared_ptr<audio::RacePlaylist> p = playlist_from(list)) p->resume(app.your_music().list_position()), playlist_to(*p, list);
}

// The play list of the races' music a new game has: the configuration script's (init_raceplaylist),
// from menus booted for it (null when they cannot be).
std::shared_ptr<audio::RacePlaylist> new_game_playlist(App& app) {
    if (!app.vfs()) return nullptr;
    try {
        menu::Runtime::Config config;
        gt3r::Vfs* vfs = app.vfs();
        config.list = [vfs](const std::string& folder) { return vfs->list_dir(folder); };
        if (Disc* disc = app.disc()) config.program_image = [disc] { return disc->program_image(); }, config.region = disc->info().region, config.product = disc->info().product;
        config.data_dir = app.games_dir();
        menu::Runtime rt([vfs](const std::string& path) { return vfs->read(path); }, config);
        rt.boot();
        resume_playlist(app, rt.game().bgm_playlist);
        return playlist_from(rt.game().bgm_playlist);
    } catch (const std::exception& e) {
        LOG_WARN("Drive: the races' play list: %s", e.what());
        return nullptr;
    }
}

namespace {

// The current race's tire wear: a Quick Race choice other than Default wins; otherwise the mod event race's own scale
// applies. A saved replay keeps the setting its record carries.
TireWearSetting race_tire_wear(App& app, const Setup& setup, const std::string& race_code) {
    if (setup.world_record) return setup.world_record->setup.tire_wear;
    TireWearSetting mod_scale = TireWearSetting::Default;
    if (!setup.online && !race_code.empty() && app.db())
        if (const db::ModRaceRules* r = app.db()->mod_events().rules(race_code); r && tire_wear_forced(r->tire_wear))
            mod_scale = r->tire_wear;
    return resolve_tire_wear(setup.tire_wear, mod_scale);
}

// The current race's fuel usage: a Quick Race choice other than Default wins; otherwise the mod event race's own scale
// applies. A saved replay keeps the setting its record carries.
FuelUsageSetting race_fuel_usage(App& app, const Setup& setup, const std::string& race_code) {
    if (setup.world_record) return setup.world_record->setup.fuel_usage;
    FuelUsageSetting mod_scale = FuelUsageSetting::Default;
    if (!setup.online && !race_code.empty() && app.db())
        if (const db::ModRaceRules* r = app.db()->mod_events().rules(race_code); r && fuel_usage_forced(r->fuel_usage))
            mod_scale = r->fuel_usage;
    return resolve_fuel_usage(setup.fuel_usage, mod_scale);
}

// A local standing start longer than the course's safe grid capacity drops rear opponents before the world is built
// (sim/start_grid.h); the player always keeps a place.
void trim_standing_grid(App& app, Setup& setup, WorldSetup& ws, std::vector<int>& entrants, const race::CourseScene* kept_course = nullptr) {
    if (setup.start == race::StartType::Rolling || setup.start == race::StartType::Moving || setup.online || setup.world_record || setup.rail) return;
    if (ws.entries.empty()) return;
    for (const WorldEntry& e : ws.entries)
        if (e.start_kind != 0 || e.start_speed != 0 || !std::isnan(e.start_distance) || e.place) return;
    gt3r::Vfs* vfs = app.vfs();
    db::SpecDb* sdb = app.db();
    Disc* disc = app.disc();
    if (!vfs || !sdb || !disc) return;
    // Reuse already-built course runway when available to avoid a duplicate full-file read (Jetsam OOM on iOS).
    std::optional<course::Runway> owned_road;
    const course::Runway* road = kept_course ? &kept_course->road() : nullptr;
    if (!road) {
        // Scope raw course bytes tightly so they are freed BEFORE constructing RoadGround.
        const std::optional<Bytes> data = vfs->read("crs/" + ws.course);
        if (!data || !course::CourseFile::looks_like_course(*data)) return;
        const course::CourseFile file = course::CourseFile::parse(*data);
        owned_road = course::course_road(file, *data);
        if (!owned_road) return;
        road = &*owned_road;
    }
    if (road->grid.empty()) {
        if (!(road->length > 0.0f)) {
            setup.start = race::StartType::Rolling;
            setup.start_choice = race::StartChoice::Default;
            LOG_WARN("Grid: %s has no standing grid or valid spline; falling back to Rolling start", ws.course.c_str());
            return;
        }
        LOG_WARN("Grid: %s has no standing grid table; using procedural grid from track spline", ws.course.c_str());
        return;
    }
    if (ws.entries.size() <= road->grid.size()) return;
    sim::RoadGround ground(*road);
    sim::GroundHit hit;
    int material = 0;
    bool have_material = false;
    for (const course::Runway::Place& p : road->grid)
        if (ground.at_place(p.pos, hit)) {
            material = hit.material;
            have_material = true;
            break;
        }
    if (!have_material) return;
    const sim::Program program = sim::Program::load(*disc);
    std::vector<sim::Equipment> equipment;
    equipment.reserve(ws.entries.size());
    for (const WorldEntry& e : ws.entries) {
        sim::Equipment eq;
        if (e.equipment) eq = *e.equipment;
        else if (!sim::stock_car(*sdb, program, e.label, eq)) return;
        equipment.push_back(eq);
    }
    const sim::GridCarSize car_size = sim::grid_car_size(*sdb, program, equipment);
    const std::optional<sim::CourseRow> row = sim::course_row(*sdb, ws.course);
    const sim::StartGridResult grid = sim::build_start_grid(
        {&ground, &*road, material, row ? row->way : 0, int(ws.entries.size()), car_size.half_width, car_size.length});
    const int capacity = int(grid.places.size());
    if (capacity <= 0) {
        setup.start = race::StartType::Rolling;
        setup.start_choice = race::StartChoice::Default;
        LOG_WARN("Grid: %s produced 0 safe standing slots; falling back to Rolling start", ws.course.c_str());
        return;
    }
    if (capacity >= int(ws.entries.size())) return;
    std::vector<int> places;
    places.reserve(ws.entries.size());
    for (size_t i = 0; i < ws.entries.size(); ++i) places.push_back(ws.entries[i].grid_place >= 0 ? ws.entries[i].grid_place : int(i));
    const sim::StartGridFit fit = sim::fit_start_grid(places, capacity);
    const size_t old_size = ws.entries.size();
    std::vector<WorldEntry> kept;
    kept.reserve(fit.entries.size());
    entrants.assign(fit.entries.begin(), fit.entries.end());
    for (size_t k = 0; k < fit.entries.size(); ++k) {
        const size_t from = fit.entries[k];
        WorldEntry e = std::move(ws.entries[from]);
        e.grid_place = fit.places[k];
        kept.push_back(std::move(e));
    }
    ws.entries = std::move(kept);
    setup.cars = int(ws.entries.size());
    setup.grid_slots = fit.places;
    LOG_WARN("Grid: %s holds %d safe places; trimming %zu cars", ws.course.c_str(), capacity, old_size - ws.entries.size());
}

// The race itself: the world (race_world.h), its flow (race_flow.h) and the cameras.
class Race {
public:
    Race(App& app, const Setup& setup, const std::vector<db::CarEntry>& cars, const std::string& race_code, RaceParts kept = {})
        : app_(&app), setup_(setup), disc_(app.disc()), db_(app.db()) {
        // The first car is the one asked for; the others follow it in the car list.
        size_t first = 0;
        for (size_t i = 0; i < cars.size(); ++i)
            if (cars[i].label == setup.car || cars[i].model == setup.car) first = i;
        WorldSetup ws;
        ws.course = setup.course;
        ws.smoke = setup.smoke, ws.reflection = setup.reflection, ws.drivers = setup.drivers, ws.rail = setup.rail;
        ws.computer_player = setup.auto_drive;
        ws.conductor = setup.conductor, ws.section = setup.rules.section;
        ws.own_hold = setup.skip == 0 && race::start_hold_steps(setup.start, setup.start_seconds) > 0;
        ws.pace = setup.pace;
        const bool is_solo_seq = setup.solo || setup.sequence == "time_trial" || setup.sequence == "freerun" || setup.sequence == "machinetest" || is_license(setup.sequence);
        const bool ai_safe = !setup.online && setup.replay_file.empty() && !setup.demo_run && !setup.world_record &&
                             setup.sequence != "replay" && setup.sequence != "mission" && !is_solo_seq;
        if (ai_safe) {
            const std::string g_mode = app.config().get("ai", "ai_mode").value_or("original");
            const std::string g_tier = app.config().get("ai", "ai_tier").value_or("exact");
            const std::string g_rb = app.config().get("ai", "ai_rubberband").value_or("1");
            const std::string g_dnf = app.config().get("ai", "ai_dnf").value_or("off");
            ws.pace.ai_mode = (g_mode == "enhanced") ? sim::ai::AiMode::Enhanced : sim::ai::AiMode::Original;
            ws.pace.tier = sim::ai::parse_tier(g_tier);
            ws.pace.ai_rubberband_scale = std::clamp(float(std::atof(g_rb.c_str())), 0.0f, 1.0f);
            ws.pace.ai_dnf = (g_dnf == "on" || g_dnf == "1");
            if (setup.ai_mode >= 0) ws.pace.ai_mode = setup.ai_mode == 1 ? sim::ai::AiMode::Enhanced : sim::ai::AiMode::Original;
            if (setup.ai_tier >= 0) ws.pace.tier = sim::ai::AiTier(std::clamp(setup.ai_tier, 0, sim::ai::kAiTiers - 1));
            if (setup.ai_rubberband >= 0.0f) ws.pace.ai_rubberband_scale = std::clamp(setup.ai_rubberband, 0.0f, 1.0f);
            if (setup.ai_dnf >= 0) ws.pace.ai_dnf = setup.ai_dnf != 0;
        } else {
            ws.pace.ai_mode = sim::ai::AiMode::Original;
            ws.pace.tier = sim::ai::AiTier::Exact;
            ws.pace.ai_dnf = false;
        }
        if (setup.online) ws.lan_wear = setup.online->rules.tire_wear ? 1 : 0, ws.lan_boost = setup.online->rules.boost;
        ws.bspec_book = setup.bspec_book, ws.bspec_course_marks = setup.bspec_course_marks, ws.bspec_course_known = setup.bspec_course_known;
        ws.bspec_info = setup.bspec_info;
        ws.event_row = setup.event_row;
        ws.tire_wear = setup.tire_wear;
        ws.fuel_usage = setup.fuel_usage;
        // The race's conductor: a run alone (its virtual 6 answers 1: the time trial and free run, the license tests but the
        // three trainings, the machine test), and whose class grips the event's row gives.
        const int license_test = setup.race.size() >= 4 ? std::atoi(setup.race.c_str() + setup.race.size() - 4) : 0;
        // (Prologue's 0x3B48B8: a test that starts on the move is not a run alone)
        const bool training = app.db() && app.db()->prologue() ? !setup.test_starts.empty() : license_test == 5 || license_test == 10 || license_test == 15;
        ws.pace.solo = setup.solo || setup.sequence == "time_trial" || setup.sequence == "freerun" || setup.sequence == "machinetest" || (is_license(setup.sequence) && !training);
        ws.pace.random_spread = setup.conductor == race::Conductor::Other;
        ws.event_grips = is_license(setup.sequence) || setup.sequence == "mission" || setup.sequence == "practice";
        if (!setup.online && !ws.pace.solo && !ws.event_grips && !setup.rail && !setup.world_record && !setup.qualify &&
            setup.conductor == race::Conductor::Other && app.db() && !app.db()->prologue()) {
            if (const auto* event = app.db()->mod_events().rules(race_code)) ws.behavior = event->behavior;
        }
        if (app.db() && app.db()->prologue()) { // (Prologue's conductors' virtuals 43 and 39: a lesson's no pits and mode 3, a free run's no pits)
            if (is_license(setup.sequence)) ws.pit_rule = {false, 3};
            else if (free_run(setup.sequence)) ws.pit_rule = {false, 0};
        }
        ws.laps = setup.laps, ws.spec_ii = setup.spec_ii;
        ws.options = setup.options;
        ws.playlist = setup.playlist;
        ws.remember_song = !setup.demo_run; // (a demonstration's songs are not the next race's)
        // The grid: the player at the back, the others ahead of him in entry order.
        std::vector<int> places = race::grid_places(size_t(setup.cars), 0);
        if (setup.grid_slots.size() == places.size()) places = setup.grid_slots;
        const bool online_test = online_test_disc(app);
        for (int i = 0; i < setup.cars; ++i) {
            WorldEntry e;
            e.label = i == 0 || setup.opponents.empty() ? cars[(first + size_t(i) * 37) % cars.size()].label
                                                         : setup.opponents[size_t(i - 1) % setup.opponents.size()];
            e.paint = size_t(i) < setup.paints.size() ? setup.paints[size_t(i)] : i == 0 ? setup.paint : u32(i);
            e.grid_place = places[size_t(i)];
            if (setup.start == race::StartType::Rolling) {
                // In single file behind the line: the last place the course's distance back, its spacing
                // between places (docs/formats/race_flow.md "Which start a course has").
                e.start_speed = setup.start_speed, e.start_kind = setup.start_kind;
                const int count = online_test ? places[0] + 1 : setup.cars;
                const int offset = -int(std::lround(setup.start_back));
                const int spacing = int(std::lround(setup.start_spacing));
                const int start_offset = online_test ? offset : sim::rules::rolling_start_offset(offset, spacing, count);
                e.start_distance = float(sim::rules::rolling_start_distance(start_offset, spacing, count, e.grid_place));
            }
            if (size_t(i) < setup.test_starts.size()) e.start_speed = setup.test_starts[size_t(i)][0] / 3.6f, e.start_distance = setup.test_starts[size_t(i)][1];
            if (i == 0 && setup.row_start_kmh > 0) e.start_speed = float(setup.row_start_kmh) / 3.6f, e.start_distance = float(setup.row_start_m);
            // (A free practice, 0x3F4F10: the player's car a pit start (kind 6) in its box; the others rolling at 120 km/h from
            // 300 + 200 x their number metres behind the line)
            if (size_t(i) < setup.practice_starts.size()) {
                const race::PracticeStart& p = setup.practice_starts[size_t(i)];
                e.start_kind = p.kind, e.start_speed = p.speed_kmh / 3.6f, e.start_distance = p.distance_m;
            } else if (free_practice(setup) && i == 0) e.start_kind = 6, e.start_speed = 0;
            else if (free_practice(setup)) e.start_speed = race::kQualifyStartKmh / 3.6f, e.start_kind = 5, e.start_distance = race::qualify_start_distance(size_t(i));
            if (i == 0) { // (what the player chose: RaceWorld::PlayerChoice)
                e.automatic = setup.player.automatic, e.asm_on = setup.player.asm_on, e.tcs_on = setup.player.tcs_on;
                e.wheel_aid = setup.player.wheel_aid, e.driver = setup.player.wheel_lock;
            }
            else e.wheel_aid = app.db() && !app.db()->prologue(); // (a computer's entry has it: every recorded race's, replay.md)
            if (i == 0) e.equipment = setup.player_equipment, e.condition = setup.player_condition, e.wing = setup.wing, e.wheel = setup.wheel;
            else if (size_t(i - 1) < setup.opponent_equipment.size() && setup.opponent_equipment[size_t(i - 1)]) {
                // An opponent entered as its pool enters it: its parts, settings and the paint the pool
                // gives (0xFF: the race's choice, here by its number).
                e.equipment = setup.opponent_equipment[size_t(i - 1)];
                if (const u8 p = e.equipment->b(0x18); p != 0xFF && size_t(i) >= setup.paints.size()) e.paint = p;
            }
            if (setup.online && i > 0) { // (its owner's gearbox, aids and condition)
                const net::RaceCar& c = setup.online->cars[setup.online_order[size_t(i)]];
                e.automatic = c.automatic, e.asm_on = c.asm_on, e.tcs_on = c.tcs_on, e.wheel_aid = c.wheel_aid, e.driver = c.driver, e.condition = c.condition, e.wing = c.wing;
                e.remote = !(c.cpu && setup.online->host); // (the host's machine drives the CPU cars)
                if (!e.remote) {
                    const net::CpuDriver d = net::unpack_cpu_driver(c.cpu_driver);
                    e.driver_pace = {d.throttle, d.brake, d.corner};
                }
            }
            ws.entries.push_back(e);
        }
        if (setup.world_record) { // (a saved replay's race as it was set up; the music this race's)
            std::shared_ptr<audio::RacePlaylist> playlist = ws.playlist;
            ws = setup.world_record->setup, ws.playlist = std::move(playlist), ws.spec_ii = setup.spec_ii;
        }
        // Keep the entire draw with its resolved paints, even when this course has fewer starting places.
        if (setup.sequence == "championship") {
            for (size_t i = 0; i < ws.entries.size(); ++i) {
                const WorldEntry& car = ws.entries[i];
                const bool enemy = i > 0 && setup.opponent_enemies.size() + 1 == ws.entries.size();
                field_.push_back({car.label, int(car.paint), enemy ? setup.opponent_enemies[i - 1] : std::string()});
            }
        }
        trim_standing_grid(app, setup_, ws, entrants_, kept.course.get());
        world_ = std::make_unique<RaceWorld>(app, ws, std::move(kept));
        world_->check_steps(setup.check_replay);
        world_->set_player(setup.player);
        world_->prepare_gap_pictures(RaceHud::canvas()); // (made here, not at their first showing: no pause in the race)
        inputs_.resize(size_t(setup_.cars));
        if (const ByteSpan rep = world_->course().section(course::kSlotReplay); race::ReplayScript::is_script(rep)) {
            try {
                replay_script_ = race::ReplayScript::parse(rep);
            } catch (const std::exception& e) {
                LOG_WARN("Replay cameras: %s", e.what());
            }
        }
        if (const ByteSpan scenic = world_->course().section(kSlotScenic); race::ReplayScript::is_script(scenic)) {
            try {
                scenic_script_ = race::ReplayScript::parse(scenic);
            } catch (const std::exception& e) {
                LOG_WARN("Scenic shots: %s", e.what());
            }
        }
        for (int k = 0; k < 2; ++k)
            if (const ByteSpan mot = world_->course().section(k ? race::kSlotReplayStartMotion : race::kSlotStartMotion); race::CameraMotion::is_motion(mot)) {
                try {
                    (k ? replay_motion_ : start_motion_) = race::CameraMotion::parse(mot);
                } catch (const std::exception& e) {
                    LOG_WARN("Start shots: %s", e.what());
                }
            }
        if (start_motion_.clips.empty())
            for (int k = 0; k < 2; ++k) // (Prologue's start cameras, race/start_camera_prologue.h)
                if (const ByteSpan rep = world_->course().section(k ? race::kSlotPrologueReplayStart : race::kSlotPrologueStart); race::ReplayScript::is_script(rep)) {
                    try {
                        start_paths_[k] = race::ReplayScript::parse(rep);
                    } catch (const std::exception& e) {
                        LOG_WARN("Start shots: %s", e.what());
                    }
                }
        for (const course::Runway::Triangle& t : world_->course().road().triangles) stop_area_ = stop_area_ || (t.kind & 4) != 0;
        if (disc_ && disc_->info().game == Game::GT4) release_ = sim::Program::load(*disc_).release();
        {
            // (Gran Turismo 3's road, Prologue's: a goal distance inside the lap ends a license test there)
            const course::Runway& r = world_->course().road();
            goal_v_ = r.gtrw && r.goal_v > 0 && r.goal_v < r.length - 1 ? r.goal_v : -1;
            gt3_road_ = r.gtrw != nullptr;
            camera_.set_prologue(gt3_road_), camera_.set_spec_ii(setup.spec_ii.has_value());
            judge_road_ = {};
            const bool online = release_ == sim::Release::OnlineTest;
            if (app.disc() && (gt3_road_ || (online && is_license(setup.sequence)))) try {
                    const sim::Program program = sim::Program::load(*app.disc());
                    if (is_license(setup.sequence)) {
                        judge_road_.lap = r.length;
                        if (online && app.db()) {
                            const race::CourseStart cs = race::course_start(*app.db(), setup.course);
                            judge_road_.has_distance = cs.way != 2, judge_road_.has_pits = cs.pits;
                        }
                        if (judge_road_.has_distance && judge_road_.has_pits) {
                            const auto data = sim::ai::Field::read([v = app.vfs()](const std::string& p) { return v->read(p); }, setup.course);
                            if (data) {
                                const sim::RoadGround ground(r);
                                judge_road_.set_pit_zone(sim::ai::CourseLines(*data, ground, sim::ai::Tables::load(program)));
                            }
                        }
                    }
                    if (gt3_road_ && sim::PrologueProgram::locate(program).recognized()) {
                        const auto real = [&](u32 at) { return std::bit_cast<float>(program.w(at)); };
                        finish_camera_.fov = real(0x504674), finish_camera_.pitch = real(0x504678), finish_camera_.distance = real(0x50467C);
                    }
                } catch (const std::exception& e) {
                    LOG_WARN("Drive: could not read the course's pit zone or finish camera: %s", e.what());
                }
        }
        ByteSpan road_section = world_->course().section(course::kSlotRunway);
        if (road_section.empty()) road_section = world_->course().section(course::kSlotRoadGtrw); // (Prologue's)
        splits_ = race::split_points(road_section, world_->start_race().section); // (a race on a section: the section's own lists)
        if (splits_.size() > 3 && gt3_road_) splits_.resize(3); // (0x3B5FF8: four sectors at most)
        judge_ = race::LicenseJudge(setup.rules);
        if (setup.rules.section >= 0)
            LOG_INFO("Drive: the test's section %d: from %.1f m to the goal at %.1f m", setup.rules.section, double(world_->start_race().section_start),
                     double(world_->start_race().goal));
        mount_ = gt3_road_ ? race::DriveCamera::prologue_view(setup.view) : setup.view;
        load_custom_cameras(app.config());
        load_driving_line(app);
        begin_run(setup.bspec);
        // The road belongs to this world, including restarts and replays. Sample its surface
        // while loading, before the first timed frame. Some roads have no map.
        if (setup.hud && !setup.section && app.overlays.broadcast(setup.online != nullptr))
            overlay_course_ = world_->course_sheet(splits_, flow_.setup().goal);
        begin_driving_line(false);
        built_ = true;
        suspend_check_boot();
        // A scripted run that skips ahead: those steps unseen.
        if (setup.pit) world_->pit_command(0), pit_pending_ = !world_->pit_requested(0);
        for (int i = 0; i < setup.skip; ++i) step({}, true);
        if (setup.replay > 0) {
            // A run driven unseen, then shown through the replay cameras.
            for (int i = 0; i < setup.replay; ++i) step({}, true);
            start_replay();
        }
    }

    void set_bspec_book(const std::array<u16, 3 * 64>& book, const std::array<u8, 8>& marks) { world_->set_bspec_book(book, marks); }
    // The player's garage car's condition block from the next run on (each run of a sequence starts from the riding car's,
    // 0x10F948, as the last run left it, 0x10FA58).
    void set_player_condition(const std::optional<std::array<u8, 0x20>>& c) {
        if (!setup_.player_condition || !c || *c == *setup_.player_condition) return;
        setup_.player_condition = c, world_->set_condition(0, c), stale_ = true;
    }
    const WorldSetup& world_setup() const { return world_->setup(); }
    int laps() const { return setup_.laps; }
    // Keep the previous run's rules for its replay until the player starts another run.
    void set_run_options(int laps, const Setup& next, TireWearSetting tire_wear, FuelUsageSetting fuel_usage) {
        setup_.laps = laps;
        setup_.penalty_option = next.penalty_option, setup_.tire_damage = next.tire_damage;
        setup_.event_row = next.event_row;
        setup_.tire_wear = tire_wear;
        setup_.fuel_usage = fuel_usage;
        stale_ = world_->set_run_options(laps, next.event_row, next.options, tire_wear, fuel_usage) || stale_;
    }
    // What the player chose for his car (the next run's).
    void set_player(const RaceWorld::PlayerChoice& c) {
        setup_.player = c;
        stale_ = world_->set_player(c) || stale_;
    }
    // The gearbox while he drives (an online race's menu).
    bool automatic() const { return setup_.player.automatic; }
    void set_automatic(bool on) { setup_.player.automatic = on, world_->set_gearbox(on); }
    // The player's car's parts and settings from the next run on.
    void set_player_equipment(const sim::Equipment& eq) {
        setup_.player_equipment = eq;
        world_->set_equipment(0, eq);
        stale_ = true;
    }
    // The race's flow of a run (a replay's: its cars' crossings by its first state's places).
    race::FlowSetup flow_setup(std::span<const race::CarState> first = {}) const {
        race::FlowSetup fs;
        fs.start = setup_.skip > 0 ? race::StartType::None : setup_.start;
        fs.start_seconds = setup_.start_seconds;
        fs.laps = setup_.laps;
        fs.limit_ms = setup_.online || setup_.conductor != race::Conductor::Other ? 0 : race::row_time_limit_ms(setup_.event_row);
        if (setup_.limit_seconds > 0) fs.limit_ms = s64(setup_.limit_seconds) * 1000;
        fs.player = 0;
        fs.lap_length = world_->lap_length();
        fs.player_clock = !setup_.test_starts.empty();
        for (const std::array<float, 2>& s : setup_.test_starts) fs.past_line.push_back(s[1] > 0);
        // Where the cars' crossings start, the goal, a test's section (GT4's roads).
        const course::Runway& road = world_->course().road();
        // (Prologue, 0x3C9790, counts by the split points alone: a road without any 0.)
        fs.counted = !road.gtrw || !splits_.empty();
        fs.goal = road.gtrw ? -1 : world_->start_race().goal;
        if (!road.gtrw && world_->simulated()) {
            fs.sectors = world_->start_race().sectors;
            fs.section_start = world_->start_race().section_start;
            for (size_t i = 0; i < world_->car_count(); ++i) {
                const bool at = i < first.size();
                fs.crossings.push_back(at ? world_->start_crossings(i, first[i].course_v) : world_->start_crossings(i));
                fs.marks.push_back(world_->start_of(i).start.mark);
                fs.back.push_back(u8(at ? world_->start_back(i, first[i].course_v) : world_->start_back(i)));
            }
            if (setup_.conductor != race::Conductor::Other) fs.test_kind = setup_.rules.kind, fs.mission = setup_.conductor == race::Conductor::Mission;
            fs.timed_from_start = setup_.row_start_kmh > 0;
            fs.no_lap = world_->start_race().way == 1;
        } else fs.sectors = splits_;
        if (free_practice(setup_) && !(db_ && db_->prologue()))
            for (size_t i = 0; i < world_->car_count(); ++i) fs.practice_grid.push_back(grid_place(i));
        // A machine test: its goal and split points by its kind (vf39 / vf42 / vf43), the run ended at the goal.
        if (setup_.machine_test != 0 && disc_) {
            const race::MachineTestCourse mt = race::machine_test_course(sim::Program::load(*disc_), setup_.machine_test);
            fs.machine_test = setup_.machine_test, fs.goal = mt.goal, fs.sectors = mt.splits;
        }
        return fs;
    }
    // The cars on the grid and the start's hold from the beginning; `watched`: the computer drives the
    // player's car too (B-spec).
    // `shown`: the time trial's and free run's Demonstration (race mode 4): the player's car driven by the computer, shown as a
    // replay is (race_flow.md "The time trial's and free run's Demonstration").
    void begin_run(bool watched = false, bool demo = false, bool shown = false) {
        reset_overlays_ = true;
        overlay_sounds_.clear();
        manual_camera_ = false;
        if (!demo && demo_run_) end_demo();
        // (a saved replay's race at its own; else 60 again after a recording's)
        if (!demo) world_->set_step_rate(setup_.world_record ? setup_.world_record->setup.rate : sim::StepRate{});
        live_demo_ = shown;
        start_driving_line(demo && !setup_.demo_run); // (a saved test's run played: a replay, not a demonstration)
        // (A demonstration drives the player's car by its recording.)
        world_->set_computer_player(demo ? demo_bspec_ : watched || shown || setup_.auto_drive);
        // (the lesson page's recorded run drove with its own aids: the player's again; GT4R_LESSON_DRIVE=1: the recording drives
        // the lesson itself, for checks)
        const bool recorded = !demo && preview_pads_;
        lesson_pads_ = nullptr, lesson_at_ = 0;
        if (recorded) {
            std::vector<std::optional<WorldEntry>> over;
            if (SDL_getenv("GT4R_LESSON_DRIVE")) lesson_pads_ = preview_pads_, over = recorded_entry();
            preview_pads_ = nullptr;
            world_->set_entry_overrides(std::move(over)); // (restarts)
        } else if (!demo && (ran_ || watched != watched_ || stale_)) world_->restart();
        if (!demo) stale_ = false;
        watched_ = watched;
        ran_ = true;
        if (!demo) run_id_.clear(); // (a new run: its own id at its first capture; a resume sets the saved one after)
        // B-spec: the pace "Steady", the course's cameras (the camera manager's mode 1), the display shown.
        bspec_pace_ = 3, overtake_steps_ = 0, bspec_display_ = true, bspec_help_ = true, focus_ = 0, name_steps_ = -1;
        monitor_bests_.clear();
        mail_ = {}, records_.clear();
        shifter_.reset(); // (a gate held from the last run is taken afresh)
        recording_ = !demo && recordable();
        bspec_start_ = watched ? world_->bspec_record(0) : std::nullopt;
        clear_dissolve(); // (a cut of the menus' scene behind the page ends with it)
        pit_shows_ = PitView::None, pit_cut_ = 0;
        if (before_tv_ && mount_ == kTvView) mount_ = *before_tv_; // (the results page's cameras, back to the player's view)
        before_tv_.reset();
        if (own_view_ && !watched) mount_ = *own_view_, own_view_.reset();
        if (watched && !own_view_) own_view_ = mount_;
        if (watched) mount_ = kTvView;
        menu_scene_ = false;
        prev_cars_.clear();
        const sim::StepRate::Scope at_rate(world_->step_rate());
        flow_.begin(flow_setup(), world_->cars());
        apply_event(flow_, world_->cars(), false); // include the grid in a checkpoint before the first step
        world_->begin_animations(float(flow_.hold_total()) / float(steps_a_second()));
        for (size_t i = 0; i < world_->car_count(); ++i) world_->set_crossings(i, flow_.car(i).counter), world_->set_back_crossings(i, flow_.car(i).back), world_->set_rank(i, flow_.place(i));
        // A recorded free run starts at its lap's line (the recorder's state: the clock two steps on, its times from the line, 0x359D40).
        if (demo && demo_run_ && setup_.solo && !demo_run_->demo.streams.empty())
            if (const std::optional<replay::RecorderState> st = replay::recorder_state(demo_run_->demo.streams[0]); st && world_->resume(*st)) {
                flow_.resume(0, 2, race::resumed_base_ms(*st, demo_run_->rate), 2 * demo_run_->rate.clock_units(), world_->cars()[0].course_v);
                world_->set_crossings(0, flow_.car(0).counter), world_->set_back_crossings(0, flow_.car(0).back);
            }
        license_failed_ = false, cones_met_ = 0, graded_place_ = 0, run_ended_ = run_driven_ = false;
        wrong_way_ = false, wrong_prev_ = judge_v_ = goal_prev_ = -1;
        judge_ = race::LicenseJudge(judge_.rules());
        finish_camera_.angle = 0;
        board_.begin(world_->car_count(), 0, result_words_, flow_.setup().limit_ms > 0);
        camera_.reset(world_->cars()[0]);
        history_.clear(), pit_history_.clear(), run_dist_.clear();
        ran_steps_ = 0, record_.reset(), rerun_ = false;
        demo_history_ = demo;
        if (!demo) page_demo_ = false;
        world_->set_license_scene_shown(!demo && !shown);
        begin_ghost(watched || demo || shown);
        if (audio::RaceSound* sound = world_->sound()) {
            sound->forget_recording();
            // (built for its menus, the run is not begun yet: its page comes first; the demonstration behind a license test's page
            // is not heard, its page's music plays on)
            // A live Preview (mode 4) uses the replay's sound options just like a recorded demonstration.
            if (!page_demo_ && (built_ || setup_.sequence.empty()))
                sound->begin_run(audio::race_music(setup_.sequence, setup_.race, last_race_), int(flow_.setup().start), demo || shown);
            license_sounded_ = false;
        }
        split_prev_.clear(), split_first_.clear(), split_through_.clear(), split_steps_ = -1;
        best_run_.begin_run();
        pace_lists_.reset(int(splits_.size()) + 1), pace_prev_.clear();
        lap_first_.clear(), laps_seen_.clear(), lap_through_.clear(), event_gap_ms_ = 0, event_gap_car_ = -1, event_to_best_ = false, split_to_best_ = false;
        session_best_.reset(), crossed_.clear();
        lead_gap_steps_ = gap_line_steps_ = -1;
        distance_ = 0, bspec_distance_ = 0, shown_steps_ = 0, hand_over_step_ = -1;
        car_start_initial_.resize(world_->car_count());
        for (size_t i = 0; i < car_start_initial_.size(); ++i) car_start_initial_[i] = int(world_->start_counter(i));
        player_start_steps_ = -1, pit_start_steps_ = -1;
        player_was_held_ = flow_.hold_left() + (car_start_initial_.empty() ? 0 : car_start_initial_[0]) > 0;
        replaying_ = page_replay_ = false, over_ = false;
        forget_keyframes();
        line_waits_ = false, event_steps_ = -1, license_line_ms_ = -1, machine_line_.clear(), machine_speed_ = gt3r::ee::F();
        release_past_line();
        // B-spec (mode 1) and demonstrations (mode 2) open on the player's car, as in a replay (0x374720, 0x375860).
        // With no grid hold the replay motion would still play its last second. A license best lap skips the hold unseen.
        const bool bspec_grid = watched && flow_.hold_left() > 0;
        const bool demo_opening = demo && !(setup_.demo_run && is_license(setup_.sequence));
        begin_start_camera(bspec_grid || demo_opening);
        heard_vel_.reset();
        if (net_) attach_online(net_); // (the world's session may be a new one)
    }

    // The scene behind the race's menus: the cars standing on the grid, the course's scenic shots
    // (the last run is kept for its replay). `demo_label`: a license test's recorded demonstration.
    void stand(bool guide = false, const std::string& demo_label = {}) {
        keep_record(); // (the scene restarts the race)
        show_ghost(std::nullopt);
        begin_driving_line(guide);
        page_demo_ = false;
        // A Gran Turismo 4 license test's page (quick-license) runs the race in mode 2 behind it (0x11D1B8): the player's last
        // run as its replay, the replay's start shots and cameras; before any run, the test's demonstration, the recorded run
        // driven again under the same cameras, with no race display and no sound, from its start again when it ends (✔ the
        // original on a console: the B-1 page before any run, Best 0'00.000, over the Demio on the Test Course). The course's
        // scenic shots are not used there. (PCSX2 shows the page black before a run, its "View a demo run" doing nothing
        // then too: there the demonstration's recording is not there to play.)
        if (!gt3_road_ && is_license(setup_.sequence)) {
            if (players_run()) {
                start_replay(true);
                return;
            }
            if (!demo_label.empty() && begin_demo(*app_, demo_label, true)) {
                start_driving_line(false);
                world_->quiet();
                return;
            }
        }
        // Prologue's page (Gran Turismo 3's road) runs the race behind it as a replay shows one: the computer drives the
        // player's car too, the start's hold under the replay's start shots, then the course's replay cameras, the cars
        // not heard (the original's Tsukuba page, reference/14-prologue/round5). A lesson's page plays the lesson's recorded run
        // (✔ the original's lesson 1, its car on our run's line: reference/37-prologue-medal).
        preview_ = gt3_road_ && setup_.skip == 0;
        preview_pads_ = preview_ ? &recorded_run() : nullptr;
        if (preview_pads_ && preview_pads_->pads.empty()) preview_pads_ = nullptr;
        preview_at_ = 0;
        // The lesson's guide film: the course's scenic shots once, then the run under the replay's monitors (✔ lesson 1's).
        guide_ = !guide || !preview_ ? 0 : scenic_script_.records.empty() ? 2 : 1;
        guide_done_ = false, guide_steps_ = 0;
        if (preview_) world_->set_computer_player(!preview_pads_);
        if (preview_pads_) {
            world_->set_entry_overrides(recorded_entry()); // (restarts)
        } else if (ran_ || preview_) world_->restart();
        ran_ = true;
        menu_scene_ = true, replaying_ = page_replay_ = false, over_ = false;
        forget_keyframes();
        prev_cars_.clear();
        world_->quiet();
        world_->clear_effects();
        scenic_.reset(&scenic_script_);
        start_camera_.begin(nullptr, false, 0, {}, world_->cars()[0]);
        if (preview_) {
            preview_hold_ = preview_start();
            if (preview_pads_) { // (its crossings of the line: the car let go by the driver that brings it there, the places)
                preview_flow_.begin(flow_setup(), world_->cars());
                for (size_t i = 0; i < world_->car_count(); ++i) world_->set_crossings(i, preview_flow_.car(i).counter), world_->set_back_crossings(i, preview_flow_.car(i).back), world_->set_rank(i, preview_flow_.place(i));
                release_past_line();
            }
            camera_.reset(world_->cars()[0]);
            replay_camera_.reset();
            tv_valid_ = false;
            begin_start_camera(true, preview_hold_);
        }
    }
    // The guide film: whether the run is on (not the shots before it), its seconds from its start's end, and its end.
    bool guide_run() const { return menu_scene_ && guide_ == 2; }
    bool guide_done() const { return guide_ != 0 && guide_done_; }
    float guide_time() const { return std::max(0.0f, float(guide_steps_ - preview_start()) / 60); }
    // The start's hold of the page's run: a lesson's 4 s (none on the move), else 10 s.
    int preview_start() const { return !preview_pads_ ? 10 * 60 : setup_.test_starts.empty() ? 4 * 60 : 0; }
    // The cars that start past the line.
    void release_past_line() {
        for (size_t i = 0; i < setup_.test_starts.size() && i < world_->car_count(); ++i)
            if (setup_.test_starts[i][1] > 0) world_->release_start(i);
    }
    // The race's steps a second and a step's length (a recording of Europe's own: 50).
    int steps_a_second() const { return world_->step_rate().hz; }
    float step_length() const { return world_->step_rate().length(); }
    bool has_run() const { return ran_steps_ > 0 || !history_.empty(); }
    bool players_run() const { return has_run() && !demo_history_; } // (the history is the player's run, not a demonstration's)
    bool page_demo() const { return page_demo_; }
    size_t run_steps() const { return ran_steps_; }

    // The last run as a saved replay, and a saved replay played back.
    race::ReplayFile replay_file(const std::string& sequence, const std::string& race_label) const {
        race::ReplayFile f;
        f.course = setup_.course, f.sequence = sequence, f.race = race_label, f.laps = setup_.laps;
        if (db_) f.game = db_->prologue() ? race::ReplayFile::kPrologue : race::ReplayFile::kGt4;
        for (size_t i = 0; i < world_->car_count(); ++i) f.cars.push_back({world_->setup().entries[i].label, world_->setup().entries[i].paint});
        if (const std::shared_ptr<const WorldRecord> r = run_record()) f.other.emplace_back(race::ReplayFile::kWorldRecord, r->encode());
        if (recording_ && !records_.empty()) try {
                const Bytes b = recording();
                if (!b.empty()) f.other.emplace_back(race::ReplayFile::kRecording, b);
            } catch (const std::exception& e) {
                LOG_WARN("Drive: the run's recording: %s", e.what());
            }
        return f;
    }
    // Whether a run of this race is kept as the program keeps it too (race/race_recording.h): an arcade single race or a license test
    // from its start.
    bool recordable() const {
        if (!disc_ || !db_ || db_->prologue() || setup_.event_row.empty() || setup_.skip != 0 || setup_.auto_drive || !world_->simulated()) return false;
        if (world_->car_count() > size_t(replay::Demonstration::kMaxEntries)) return false;
        if (is_license(setup_.sequence)) return setup_.conductor == race::Conductor::License || setup_.conductor == race::Conductor::Training;
        return setup_.sequence == "single_race" && world_->computer_drivers();
    }
    // The card writer supplies the outer file wrapper for a license best. A race replay carries its own.
    Bytes recording(bool license_best = false) const {
        race::RecordingSetup rs;
        const db::Labels *races = db_->labels("RACE"), *courses = db_->labels("COURSE");
        const std::string name = setup_.race.empty() ? "sample_entry_6" : setup_.race;
        std::optional<u32> event;
        for (const std::string& l : db::race_labels(name, disc_ ? disc_->info().region : std::string())) // (a test's code by its region: find_event)
            if (!event && races) event = races->id(l);
        const std::optional<u32> course = courses ? courses->id(setup_.course) : std::nullopt;
        if (!event || !course) return {};
        rs.event = u64(races->table_id) << 32 | *event, rs.course = u64(courses->table_id) << 32 | *course;
        if (is_license(setup_.sequence)) rs.race_class = setup_.conductor == race::Conductor::Training ? "RaceTraining" : "RaceLicense";
        rs.bspec = watched_, rs.laps = setup_.laps;
        rs.penalty = setup_.penalty_option, rs.tire_damage = setup_.tire_damage;
        if (bspec_start_) rs.driver = *bspec_start_;
        const auto& me = flow_.car(0);
        rs.time_ms = flow_.player_finished() ? flow_.run_ms(0) : std::max<s64>(0, me.last_lap_ms);
        rs.best_ms = me.laps_done > 0 ? me.best_lap_ms : -1;
        if (is_license(setup_.sequence)) { // (a test's time is its best too; a failed one has none)
            if (license_failed_ || !flow_.player_finished()) rs.time_ms = 0;
            rs.best_ms = rs.time_ms > 0 ? rs.time_ms : -1;
        }
        rs.playlist = setup_.playlist_bytes;
        std::vector<sim::Entry> entries = world_->session_entries();
        for (size_t i = 0; i < entries.size(); ++i) entries[i].equipment.bytes[0x18] = u8(world_->setup().entries[i].paint);
        const sim::Program program = sim::Program::load(*disc_);
        rs.layout = replay::replay_version(program);
        const replay::Demonstration file = race::make_recording(rs, entries, records_);
        return license_best ? file.encode(program) : race::recording_file(file, program, u32(std::time(nullptr)));
    }
    // The last run's record (kept once its replay plays: the replay leaves the world where it stops); none for a run that is not
    // kept so (RaceWorld::recordable).
    std::shared_ptr<const WorldRecord> run_record() const {
        if (record_) return record_;
        if (ran_steps_ > 0 && world_->recordable() && !world_->playing()) return std::make_shared<const WorldRecord>(world_->record());
        return nullptr;
    }
    // The run's record kept before the race is restarted for something else (the scene behind the menus): its replay's.
    void keep_record() {
        if (!record_) record_ = run_record();
    }
    // `start`: how its race started (race/replay_start.h), so its replay is the one shown after the race: the opening shots over
    // the start's whole hold, the start's jingle, count and signal, the finish's jingle.
    void play_saved(const race::ReplayStart& start) {
        record_ = setup_.world_record;
        if (!record_) return;
        ran_steps_ = record_->steps;
        ran_ = true;
        hand_over_step_ = start.hand_over_step;
        if (audio::RaceSound* sound = world_->sound()) {
            sound->forget_recording(); // (heard from the race run again)
            // The steps heard before the player's car was let go, where the race's start is one the replay sounds again
            // (RaceSound::start): the race's hold and the car's own, or a moving start's first crossing.
            std::optional<size_t> before;
            if (const int hold = flow_.hold_total(); hold > 0) before = size_t(hold) + world_->start_counter(0) - 1;
            else if (start.type == race::StartType::Moving && start.release_step > 0) before = size_t(start.release_step - 1);
            sound->begin_saved_replay(audio::race_music(setup_.sequence, setup_.race, last_race_), int(start.type), before);
        }
        start_replay();
    }

    // ---- the suspend checkpoint (docs/formats/suspend.md): the capture's boundary, the restore's install ----

    // Whether a suspend checkpoint may capture the race now: a live race of the game's own simulation, none of the
    // states a checkpoint never holds (docs/formats/suspend.md "What a checkpoint never holds").
    bool suspend_capture_eligible() const {
        if (!world_->suspend_capture_possible()) return false;
        if (net_ || menu_scene_ || replaying_ || over_ || page_demo_ || demo_run_ || live_demo_) return false;
        if (setup_.world_record || setup_.online || setup_.rail) return false;
        if (flow_.player_finished() || run_ended_ || over_) return false;
        if (db_ && db_->prologue()) return false;
        // The launches a resume can build again (the mode matrix, suspend.md); empty: a scripted run, the diagnostic's own.
        static const std::set<std::string> sequences = {"",           "single_race", "time_trial", "freerun",     "practice",    "solo_event",
                                                        "championship", "license",   "license_race", "mission",   "machinetest", "photo_drive",
                                                        "qualify"};
        return sequences.count(setup_.sequence) != 0;
    }

    sim::suspend::JudgeState judge_state() const {
        return {u8(wrong_way_), std::bit_cast<u32>(wrong_prev_), std::bit_cast<u32>(judge_v_), std::bit_cast<u32>(goal_prev_),
                u32(graded_place_), u32(cones_met_), judge_.progress()};
    }

    // The launch shell as the screen knows it (GLCH): the launch's facts from the race's setup, the shell's counters
    // of the run so far. Career fields are populated by fill_career_capture() when a career-linked Runtime is present.
    void fill_launch_shell(sim::suspend::LaunchShell& v, menu::Runtime* menus = nullptr) const {
        v.sequence = setup_.sequence, v.course = setup_.course, v.race = setup_.race, v.car = setup_.car;
        v.paint = s32(setup_.paint), v.laps = setup_.laps;
        v.spec_ii = setup_.spec_ii;
        if (setup_.playlist) {
            v.playlist_position = setup_.playlist->position();
            for (const auto& row : setup_.playlist->rows()) v.playlist_played.push_back(row.played ? 1 : 0);
        }
        v.max_entry = setup_.cars;
        v.manual = setup_.player.automatic ? 0 : 1;
        v.assist_asm = setup_.player.asm_on ? 1 : 0;
        v.assist_tcs = setup_.player.tcs_on ? 1 : 0;
        v.is_quick_race = setup_.is_quick_race ? 1 : 0;
        v.qualify = setup_.qualify ? 1 : 0;
        v.machine_test = setup_.machine_test;
        for (int k = 0; k < 3; ++k) v.license_targets[size_t(k)] = s32(setup_.targets[k]);
        v.limit_minutes = setup_.limit_seconds > 0 ? (setup_.limit_seconds + 59) / 60 : 0;
        v.bspec_book = setup_.bspec_book;
        v.bspec_course_marks = setup_.bspec_course_marks;
        v.bspec_course_known = setup_.bspec_course_known ? 1 : 0;
        if (menus) {
            const menu::GameState& g = menus->game();
            const menu::RaceRequest q = menu::kept_race_request(g, setup_.sequence);
            // The event page can change the race's laps after the grid was built. Its prize uses both counts.
            v.menu_laps = g.quick_work ? g.quick_work->get("Laps") : q.laps;
            if (v.spec_ii) v.spec_ii = g.spec_ii;
            v.menu_stack = g.menu_stack;
            v.menu_project = g.major_menu_project, v.menu_page = g.major_menu_page, v.menu_widget = g.major_menu_widget;
            v.next_project = g.next_menu_project, v.next_arg = g.next_menu_arg;
            v.saved_menu_depth = g.saved_menu_depth, v.saved_menu_stack = g.saved_menu_stack;
            v.game = q.game;
            v.difficulty = q.difficulty;
            v.enemy_level = q.enemy_level;
            v.max_entry = std::max(1, q.max_entry);
            v.overwrite_enemy_num = q.overwrite_enemy_num;
            v.assist_type = q.assist_type;
            v.vibration = q.vibration;
            v.tire = q.tire;
            v.tire_type = q.tire_type;
            v.car_enemy = q.car_enemy;
            v.garage_slot = q.garage_slot;
            if (!q.entry_enemies.empty() && q.entry_enemies.size() == world_->setup().entries.size())
                v.entry_enemies = q.entry_enemies;
        }
        const WorldSetup& ws = world_->setup();
        for (const WorldEntry& e : ws.entries) {
            v.entries.push_back(e.label);
            v.entry_paints.push_back(s32(e.paint));
            v.entry_equipment.push_back(e.equipment ? Bytes(e.equipment->bytes.begin(), e.equipment->bytes.end()) : Bytes());
            v.entry_conditions.push_back(e.condition ? Bytes(e.condition->begin(), e.condition->end()) : Bytes());
            v.entry_wings.push_back(e.wing);
            v.entry_wheels.push_back(e.wheel);
        }
        v.grid_slots = setup_.grid_slots;
        v.player_slot = 0; // (a single player's race: entry 0 the player's)
        v.computer_player = watched_ ? 1 : 0;
        v.spectator = watched_ ? 1 : 0;
        v.shown_steps = u32(shown_steps_), v.ran_steps = u32(ran_steps_);
        v.hand_over_step = hand_over_step_ < 0 ? -1 : hand_over_step_;
        v.player_was_held = player_was_held_ ? 1 : 0;
        u64 bits;
        double d = double(distance_);
        std::memcpy(&bits, &d, 8);
        v.distance_bits = bits;
        d = double(bspec_distance_);
        std::memcpy(&bits, &d, 8);
        v.bspec_distance_bits = bits;
        v.bspec_pace = bspec_pace_;
        v.overtake_steps = u32(overtake_steps_);
        if (bspec_start_) {
            v.bspec_start_valid = 1;
            v.bspec_start = *bspec_start_;
        }
        float top = machine_speed_.host();
        u32 fb;
        std::memcpy(&fb, &top, 4);
        v.machine_speed_bits = fb;
        v.machine_line = machine_line_.empty() ? 0 : 1;
        v.judge = judge_state();
        if (license_line_ms_ >= 0) {
            double ms = double(license_line_ms_);
            std::memcpy(&bits, &ms, 8);
            v.license_line_bits = bits;
        } else {
            v.license_line_bits = 0xBFF0000000000000ull; // -1.0: none
        }
        if (best_run_.total_ms > 0) v.best_run_ms = best_run_.total_ms;
        if (ghost_best_) v.ghost_ms = ghost_best_->ms;
    }

    u32 suspend_feature_flags() const {
        u32 flags = 0;
        if (!setup_.event_row.empty() && setup_.sequence != "time_trial" && setup_.sequence != "freerun") {
            flags |= sim::suspend::kFeatureTireWear;
            flags |= sim::suspend::kFeatureFuel;
            flags |= sim::suspend::kFeaturePitStops;
        }
        if (watched_ || bspec_distance_ > 0) flags |= sim::suspend::kFeatureBspec;
        if (setup_.start == race::StartType::Rolling || setup_.start_choice == race::StartChoice::Rolling) flags |= sim::suspend::kFeatureRollingStart;
        if (is_license(setup_.sequence)) flags |= sim::suspend::kFeatureLicense;
        if (setup_.sequence == "mission") flags |= sim::suspend::kFeatureMission;
        if (setup_.machine_test != 0) flags |= sim::suspend::kFeatureMachineTest;
        if (setup_.qualify) flags |= sim::suspend::kFeatureQualify;
        if (setup_.sequence == "photo_drive") flags |= sim::suspend::kFeaturePhotoDrive;
        if (setup_.sequence == "championship") flags |= sim::suspend::kFeatureChampionship;
        if (setup_.sequence == "time_trial") flags |= sim::suspend::kFeatureTimeTrial;
        if (best_run_.total_ms > 0 || !best_run_.sections.empty() || !best_run_.current_sections.empty() || ghost_best_ || ghost_lap_open_)
            flags |= sim::suspend::kFeatureGhost;
        return flags;
    }

    Bytes capture_best_run_chunk() const {
        if (best_run_.total_ms <= 0 && best_run_.sections.empty() && best_run_.current_sections.empty()) return {};
        sim::suspend::BestRunChunk br;
        br.total_ms = best_run_.total_ms;
        br.sections = best_run_.sections;
        br.current_sections = best_run_.current_sections;
        return sim::suspend::encode_best_run(br);
    }

    static Bytes ghost_snapshot(const sim::Session& car, const sim::ai::Field* planner = nullptr) {
        sim::suspend::RaceSnapshot solo;
        sim::suspend::capture_session(car, solo.global, solo.cars);
        if (planner) solo.field = sim::suspend::capture_field(*planner);
        solo.flow.cars.resize(1);
        solo.flow.order = {0};
        return sim::suspend::encode_snapshot(solo, 0, sim::suspend::snapshot_hash(solo), 0);
    }

    static sim::suspend::GhostLapChunk capture_lap(const race::GhostLap& lap) {
        sim::suspend::GhostLapChunk gh;
        gh.seed_snapshot = ghost_snapshot(*lap.seed);
        gh.frames = lap.frames;
        gh.ms = lap.ms;
        gh.sections = lap.sections;
        gh.moment = lap.moment;
        gh.record = lap.record;
        gh.given = lap.given;
        gh.from_line = lap.from_line;
        gh.release_at = lap.release_at;
        gh.held = lap.held;
        gh.license_run = lap.license_run;
        return gh;
    }

    Bytes capture_ghost_chunk() const {
        if (!ghost_best_ && !ghost_lap_open_) return {};
        sim::suspend::GhostChunk gh;
        if (ghost_best_) gh.best = capture_lap(*ghost_best_);
        if (ghost_lap_open_) gh.current = capture_lap(ghost_current_);
        if (ghost_run_) {
            gh.playing = ghost_snapshot(*ghost_run_.car, ghost_run_.planner.get());
            gh.at = u32(ghost_at_);
        }
        gh.enabled = ghost_on_, gh.shown = ghost_shown_, gh.pads = ghost_pads_, gh.held = ghost_held_;
        gh.pit_flags = ghost_flags_, gh.counter = ghost_counter_;
        gh.counter_at_start = ghost_counter_at_start_, gh.start_v = ghost_v0_;
        return sim::suspend::encode_ghost(gh);
    }

    static void install_solo(ByteSpan bytes, sim::Session& car, sim::ai::Field* planner = nullptr) {
        const auto sp = sim::suspend::parse_snapshot(bytes);
        if (sp.car_count != 1 || bool(sp.state.field) != bool(planner) || sp.race_hash != sim::suspend::snapshot_hash(sp.state))
            throw FormatError("invalid ghost snapshot");
        sim::suspend::install_session(car, sp.state.global, sp.state.cars);
        if (planner) sim::suspend::install_field(*planner, *sp.state.field);
    }

    race::GhostLap restore_lap(sim::suspend::GhostLapChunk&& gh) const {
        auto seed = world_->session()->solo(0);
        if (!seed) throw FormatError("no solo ghost session");
        install_solo(gh.seed_snapshot, *seed);
        race::GhostLap lap;
        lap.seed = std::move(seed);
        lap.frames = std::move(gh.frames);
        lap.ms = gh.ms;
        lap.sections = std::move(gh.sections);
        lap.moment = gh.moment;
        lap.record = std::move(gh.record);
        lap.given = std::move(gh.given);
        lap.from_line = gh.from_line != 0;
        lap.release_at = gh.release_at;
        lap.held = std::move(gh.held);
        lap.license_run = std::move(gh.license_run);
        return lap;
    }

    void restore_ghost(ByteSpan bytes) {
        ghost_best_.reset();
        begin_ghost(watched_);
        if (bytes.empty()) return;
        if (!world_->session()) throw FormatError("no session for saved ghost");
        auto gh = sim::suspend::parse_ghost(bytes);
        if (gh.best) ghost_best_ = std::make_shared<race::GhostLap>(restore_lap(std::move(*gh.best)));
        if (gh.current) {
            ghost_current_ = restore_lap(std::move(*gh.current));
            ghost_lap_open_ = true;
        }
        ghost_on_ = gh.enabled, ghost_shown_ = gh.shown, ghost_pads_ = gh.pads, ghost_held_ = gh.held;
        ghost_flags_ = gh.pit_flags, ghost_counter_ = gh.counter;
        ghost_counter_at_start_ = gh.counter_at_start, ghost_v0_ = gh.start_v;
        if (!gh.playing.empty()) {
            ghost_run_ = lap_run(*ghost_best_);
            if (!ghost_run_) throw FormatError("no session for playing ghost");
            install_solo(gh.playing, *ghost_run_.car, ghost_run_.planner.get());
            ghost_at_ = gh.at;
            if (const auto* car = ghost_car()) show_ghost(*car);
        }
    }

    // The race log already has the player's controls from before the checkpoint, including the
    // countdown. Continue that stream so a saved replay still starts at the beginning of the run.
    void restore_recording(const WorldRecord& rec) {
        records_.clear();
        if (!recording_) return;
        race::LogReader reader(rec.log);
        while (!reader.done()) {
            race::ByteReader payload;
            if (reader.next(payload) != race::LogOp::Step) continue;
            const auto& frame = reader.step(payload);
            if (frame.inputs.empty() || !frame.inputs.front().pad) break;
            records_.push_back(replay::PadRecord{frame.inputs.front().pad->bytes});
        }
        // A B-spec command or a driver change may not have a pad frame in the world record.
        if (records_.size() != size_t(shown_steps_)) records_.clear(), recording_ = false;
    }

    const std::string& run_id() const { return run_id_; }
    u64 run_id_u64() const { return race::suspend::parse_run_id_hex(run_id_); }

    // The checkpoint's capture at a completed tick: the world's exact state and the flow's, the canonical record,
    // the launch shell, optional GBRN/GGHO, identity metadata, and career projection when career-linked.
    // Returns std::nullopt if ineligible or if career capture fails (never downgrades a career race).
    std::optional<Bytes> capture_suspension(u32 reason, u64 generation = 0, menu::Runtime* menus = nullptr) {
        if (!suspend_capture_eligible()) return std::nullopt;
        sim::suspend::RaceSnapshot snap;
        if (!world_->fill_suspension(snap)) return std::nullopt;
        snap.flow = sim::suspend::capture_flow(flow_);
        race::suspend::WriteMetadata meta;
        const u32 tick_hz = world_->step_rate().fifty() ? 50u : 60u;
        meta.identity = build_suspend_identity(*app_, tick_hz);
        meta.creation_reason = reason;
        meta.feature_flags = suspend_feature_flags();
        meta.generation = generation;
        if (run_id_.empty()) {
            // The run's id, drawn once for the run via std::random_device (a replacement capture supersedes within it).
            run_id_ = race::suspend::format_run_id(gt3r::race::suspend::new_run_id());
        }
        meta.run_id = run_id_;
        const std::string label = setup_.course + " / " + car_name(0) + " - lap " +
                                  std::to_string(flow_.car(0).laps_done + 1);
        meta.display = race::suspend::suspend_display_text(label);
        fill_launch_shell(meta.launch, menus);
        if (menus && !setup_.is_quick_race) {
            const menu::RaceRequest req = menu::kept_race_request(menus->game(), setup_.sequence);
            if (race::suspend::career_launch(req)) {
                const std::optional<menu::ActiveSaveHandle> handle = menu::active_save_handle(*menus);
                if (!handle || !handle->save) {
                    LOG_WARN("Suspend: career capture unavailable (no active save handle)");
                    return std::nullopt;
                }
                meta.launch.save_card_id = handle->card_id;
                std::string career_err;
                if (!race::suspend::fill_career_capture(meta.launch, req, *handle->save, menus->game(), handle->codes, &career_err)) {
                    LOG_WARN("Suspend: career capture refused: %s", career_err.c_str());
                    return std::nullopt;
                }
            }
        }
        const bool background = reason == 2;
        const int level = background ? race::suspend::background_compression_level() : race::suspend::manual_compression_level();
        const auto compression =
            background ? race::suspend::background_compression_codec() : race::suspend::manual_compression_codec();
        try {
            meta.best_run = capture_best_run_chunk();
            meta.ghost = capture_ghost_chunk();
            auto [steps, record] = world_->encoded_record();
            meta.step_count = steps;
            return race::suspend::write_checkpoint(snap, steps, std::move(record), meta, level, compression);
        } catch (const std::exception& e) {
            LOG_WARN("Suspend: the capture does not assemble: %s", e.what());
            return std::nullopt;
        }
    }

    // A parsed checkpoint installed into this race's objects: the world's state, then the flow's, then the hash of it
    // all re-captured against the checkpoint's pinned one — the restore never papers over a mismatch.
    bool install_suspension(const race::suspend::Checkpoint& cp, const WorldRecord& rec) {
        try {
            world_->install_suspension(rec, cp.snapshot.state);
            sim::suspend::install_flow(flow_, cp.snapshot.state.flow);
            sim::suspend::RaceSnapshot now;
            if (!world_->fill_suspension(now, false)) {
                LOG_WARN("Suspend: the installed race does not capture again");
                return false;
            }
            now.flow = sim::suspend::capture_flow(flow_);
            if (sim::suspend::snapshot_hash(now) != cp.snapshot.race_hash) {
                LOG_WARN("Suspend: the installed race's hash is not the checkpoint's");
                return false;
            }
            // The shell's counters of the run so far, back where the capture read them.
            const sim::suspend::LaunchShell& v = cp.launch;
            shown_steps_ = v.shown_steps, ran_steps_ = v.ran_steps;
            hand_over_step_ = v.hand_over_step;
            player_was_held_ = v.player_was_held != 0;
            double dd;
            std::memcpy(&dd, &v.distance_bits, 8);
            distance_ = float(dd);
            std::memcpy(&dd, &v.bspec_distance_bits, 8);
            bspec_distance_ = float(dd);
            bspec_pace_ = v.bspec_pace;
            overtake_steps_ = v.overtake_steps;
            if (v.bspec_start_valid) bspec_start_ = v.bspec_start;
            else bspec_start_.reset();
            machine_speed_ = gt3r::ee::F::raw(v.machine_speed_bits);
            machine_line_ = v.machine_line ? "speed" : "";
            const sim::suspend::JudgeState& j = v.judge;
            if (j.place > world_->car_count() || !judge_.resume(j.progress))
                throw FormatError("suspend: invalid progress for the test's rules");
            wrong_way_ = j.wrong_way != 0;
            wrong_prev_ = std::bit_cast<float>(j.wrong_prev);
            judge_v_ = std::bit_cast<float>(j.judge_v);
            goal_prev_ = std::bit_cast<float>(j.goal_prev);
            graded_place_ = int(j.place);
            cones_met_ = int(j.pending_cones);
            license_failed_ = run_ended_ = run_driven_ = false;
            double ms = -1.0;
            std::memcpy(&ms, &v.license_line_bits, 8);
            license_line_ms_ = ms >= 0.0 ? s64(ms) : -1;
            best_run_.clear_all();
            if (!cp.best_run.empty()) {
                const sim::suspend::BestRunChunk br = sim::suspend::parse_best_run(cp.best_run);
                best_run_.total_ms = br.total_ms;
                best_run_.sections = br.sections;
                best_run_.current_sections = br.current_sections;
            }
            restore_ghost(cp.ghost);
            restore_recording(rec);
            run_id_ = cp.run_id;
            // Snap cameras onto the resumed car instead of leaving begin_run()'s opening camera anchored at grid[0].
            if (!world_->cars().empty()) {
                if (flow_.hold_left() == 0) {
                    start_camera_.begin(nullptr, false, 0, {}, world_->cars()[0]);
                    start_prev_ = start_camera_;
                }
                const size_t f = focus() < world_->cars().size() ? focus() : 0;
                camera_.reset(world_->cars()[f]);
                camera_prev_ = camera_;
            }
            opening_was_ = opening_tv();
            tv_valid_ = tv_prev_valid_ = false;
            replay_camera_.reset();
            prev_cars_.clear();
            heard_vel_.reset();
            clear_dissolve();
            view_cut_ = true;
            return true;
        } catch (const std::exception& e) {
            LOG_WARN("Suspend: the checkpoint does not install: %s", e.what());
            return false;
        }
    }

    // The scripted self-check (GT4R_SUSPEND_CHECK=<capture step>[,<run steps>], with GT4R_RACE): capture at the step,
    // run on recording each car's pose/velocity and final completed-tick snapshot hash, install the checkpoint back, run
    // on again — every step's state and the final hash must match the run's own, bit for bit.
    struct SuspendCheck {
        struct CarSample {
            race::Vec3 position, right, up, velocity;
        };
        int capture_at = -1, run = 120;
        int phase = 0; // 0 to the capture, 1 recording the run's own state, 2 verifying after the install
        int ticks = 0, at = 0;
        race::suspend::Checkpoint parsed;
        bool saved_pit_pending = false;
        u64 expected_hash = 0;
        sim::suspend::JudgeState expected_judge;
        race::LicenseFail expected_failure = race::LicenseFail::None;
        bool expected_failed = false;
        std::vector<CarSample> samples; // the recorded run's, step by step car by car
        size_t cars = 0;
        bool failed = false, done = false;
    };
    SuspendCheck suspend_check_;
    std::string run_id_; // the run's own id, drawn at its first suspend capture (GRTX)

    void suspend_check_boot() {
        const char* env = SDL_getenv("GT4R_SUSPEND_CHECK");
        if (!env || !*env) return;
        suspend_check_.capture_at = std::atoi(env);
        if (const char* comma = std::strchr(env, ',')) suspend_check_.run = std::atoi(comma + 1);
        if (suspend_check_.capture_at < 1 || suspend_check_.run < 1) suspend_check_.capture_at = -1;
    }

    bool suspend_check_hash(u64& out) const {
        sim::suspend::RaceSnapshot now;
        if (!world_->fill_suspension(now, false)) return false;
        now.flow = sim::suspend::capture_flow(flow_);
        out = sim::suspend::snapshot_hash(now);
        return true;
    }

    // Before the world's step: the capture / install / final-hash verification at completed-tick boundaries.
    void suspend_check_pre() {
        SuspendCheck& c = suspend_check_;
        if (c.capture_at < 0 || c.done) return;
        if (c.phase == 0) {
            if (c.ticks++ != c.capture_at) return;
            if (std::optional<Bytes> bytes = capture_suspension(3)) {
                try {
                    c.parsed = race::suspend::parse_checkpoint(*bytes);
                    c.saved_pit_pending = pit_pending_;
                    c.phase = 1, c.at = 0;
                    c.cars = world_->cars().size();
                    LOG_INFO("Suspend check: captured at the step, %zu bytes", bytes->size());
                } catch (const std::exception& e) {
                    LOG_WARN("Suspend check: the capture does not parse: %s", e.what());
                    c.failed = c.done = true;
                }
            } else {
                LOG_WARN("Suspend check: the race is not eligible for a capture");
                c.failed = c.done = true;
            }
            return;
        }
        if (c.phase == 1 && c.at == c.run) {
            c.expected_judge = judge_state();
            c.expected_failure = judge_.fail();
            c.expected_failed = license_failed_;
            if (!suspend_check_hash(c.expected_hash)) {
                LOG_WARN("Suspend check: cannot capture reference final hash");
                c.failed = c.done = true;
                return;
            }
            c.phase = 2, c.at = 0;
            if (!install_suspension(c.parsed, WorldRecord::decode(c.parsed.record)) || judge_state() != c.parsed.launch.judge) {
                LOG_WARN("Suspend check: the checkpoint does not install");
                c.failed = c.done = true;
            } else {
                pit_pending_ = c.saved_pit_pending;
                LOG_INFO("Suspend check: installed; running on");
            }
            return;
        }
        if (c.phase == 2 && c.at == c.run) {
            if (judge_state() != c.expected_judge || judge_.fail() != c.expected_failure || license_failed_ != c.expected_failed) {
                LOG_WARN("Suspend check: the judge differs from the uninterrupted run");
                c.failed = true;
            } else if (judge_.rules().pylons > 0) {
                LOG_INFO("Suspend check: matched the judge from %d to %d of %d cones", c.parsed.launch.judge.progress.cones,
                         judge_.cones(), judge_.rules().pylons);
            }
            u64 resumed_hash = 0;
            if (!suspend_check_hash(resumed_hash) || resumed_hash != c.expected_hash) {
                LOG_WARN("Suspend check: final snapshot hash differs from the uninterrupted run");
                c.failed = true;
            }
            c.done = true;
            LOG_INFO("Suspend check: %d steps after the install bit for bit as the run's own%s", c.run, c.failed ? " (FAILED)" : "");
            if (!c.failed) LOG_INFO("Suspend check: PASS");
        }
    }

    // After the world's step: each car's pose and velocity recorded, then verified against it.
    void suspend_check_post() {
        SuspendCheck& c = suspend_check_;
        if (c.capture_at < 0 || c.done || c.phase == 0) return;
        const std::span<const race::CarState> cars = world_->cars();
        if (c.phase == 1) {
            for (const race::CarState& car : cars) c.samples.push_back({car.position, car.right, car.up, car.velocity});
            ++c.at;
            return;
        }
        if (c.phase == 2) {
            for (size_t i = 0; i < cars.size() && i < c.cars; ++i) {
                const size_t at = size_t(c.at) * c.cars + i;
                if (at >= c.samples.size()) break;
                const SuspendCheck::CarSample& ref = c.samples[at];
                if (std::memcmp(&cars[i].position, &ref.position, sizeof(race::Vec3)) != 0 ||
                    std::memcmp(&cars[i].right, &ref.right, sizeof(race::Vec3)) != 0 ||
                    std::memcmp(&cars[i].up, &ref.up, sizeof(race::Vec3)) != 0 ||
                    std::memcmp(&cars[i].velocity, &ref.velocity, sizeof(race::Vec3)) != 0) {
                    LOG_WARN("Suspend check: step %d car %zu differs from the run's own state", c.at, i);
                    c.failed = c.done = true;
                    return;
                }
            }
            ++c.at;
        }
    }

    void begin_start_camera(bool replay, int hold_steps = -1) {
        const race::CameraMotion& m = replay ? replay_motion_ : start_motion_;
        const course::Runway& road = world_->course().road();
        // (The long clip's anchor: start place 0, the race's section's own on a section (a license test away from the line:
        // 0x3952C0 / 0x395228), else the road's; its height from the road under it (0x3FCA08). A grid place's own height is
        // rough on some courses: Apricot Hill's are 4 m under the road, playtest B25.)
        const race::RoadSection* section = world_->simulated() ? world_->start_race().section : nullptr;
        const std::vector<course::Runway::Place>& places = section && !section->grid.empty() ? section->grid : road.grid;
        course::Runway::Place grid;
        if (!places.empty()) grid = places[0];
        if (float y; !places.empty() && road.height_at(grid.pos.x, grid.pos.z, grid.pos.y + 50.0f, y)) grid.pos.y = y;
        const int hold = hold_steps >= 0 ? hold_steps : replay ? flow_.hold_total() : flow_.hold_left();
        if (m.clips.empty() && !start_paths_[replay ? 1 : 0].records.empty()) {
            start_camera_.begin_prologue(&start_paths_[replay ? 1 : 0], replay, hold);
            return;
        }
        start_camera_.begin(m.clips.empty() ? nullptr : &m, replay, hold, grid, replay && hold_steps < 0 && !history_.empty() ? history_[0][0] : world_->cars()[0]);
    }

    // One simulation step: the player's car from the pad (or the simple driver), the others by the
    // simple driver, each on its own side of the line.
    // `player`: the controller's answer (input/player_controls.h).
    void step(const input::RaceInput& player, bool auto_drive) {
        const sim::StepRate::Scope at_rate(world_->step_rate());
        clutch_shown_ = player.has_clutch && !setup_.player.automatic && world_->clutch_pedal_works(0);
        clutch_throw_ = !auto_drive && clutch_shown_ ? float(player.frame.clutch) / 255.0f : 0.0f;
        step_narration();
        if (menu_scene_ && (!preview_ || guide_ == 1)) {
            const size_t shot = scenic_.shot();
            scenic_.step();
            // The scenic shots' cuts dissolve (mode 5: the ended record's seconds).
            if (scenic_.shot() != shot && scenic_.dissolve() > 0) begin_dissolve(int(std::lround(scenic_.dissolve_seconds() * 60)));
            step_dissolve();
            if (preview_ && (scenic_.shot() < shot || scenic_script_.records.size() == 1)) guide_ = scenic_.shot() < shot ? 2 : guide_;
            return;
        }
        if (menu_scene_ && preview_) {
            keep_previous();
            if (guide_ == 2) {
                ++guide_steps_;
                const size_t length = std::max<size_t>(recorded_run().pads.size(), 600);
                if (size_t(guide_steps_) > length + 60) guide_done_ = true;
            }
            const bool hold = preview_hold_ > 1; // (as RaceFlow::holding)
            if (preview_hold_ > 0) --preview_hold_;
            for (race::CarInput& in : inputs_) in = {};
            if (preview_pads_) {
                if (preview_at_ < preview_pads_->pads.size()) {
                    inputs_[0] = sim::ai::pad_input(replay::PadRecord{preview_pads_->pads[preview_at_].bytes});
                    inputs_[0].pad = &preview_pads_->pads[preview_at_];
                }
                if (const char* every = SDL_getenv("GT4R_DEMO_LOG"); every && std::atoi(every) > 0 && preview_at_ % size_t(std::atoi(every)) == 0) {
                    const race::CarState& c = world_->cars()[0];
                    LOG_INFO("Drive: the page's run step %zu: %.2f km/h at (%.2f, %.2f)", preview_at_, double(c.speed) * 3.6, double(c.position.x), double(c.position.z));
                }
                ++preview_at_;
                world_->step(inputs_, hold, false, u32(std::max(0, preview_hold_)));
                const race::RaceFlow::Events ev = preview_flow_.step(world_->cars());
                for (const size_t i : ev.started) world_->release_start(i);
                for (size_t i = 0; i < preview_flow_.car_count(); ++i) world_->set_crossings(i, preview_flow_.car(i).counter), world_->set_back_crossings(i, preview_flow_.car(i).back), world_->set_rank(i, preview_flow_.place(i));
            } else world_->step(inputs_, hold, true);
            if (preview_pads_ && preview_at_ > preview_pads_->pads.size() && guide_ == 0) { // (the recording has run out: again)
                stand();
                return;
            }
            start_camera_.step();
            camera_.step(world_->cars()[0], step_length());
            step_tv(world_->cars()[0], 0);
            return;
        }
        // Installing the checkpoint rebuilds the world. Take spans, the hold and the inputs from that tick.
        if (!replaying_) suspend_check_pre();
        keep_previous();
        if (replaying_) {
            // The recorded run again; it ends at its end, a license test's as its staff come out (the picture faded out with the
            // scene's, the car not yet put at the stopping place).
            extend_replay();
            if (replay_at_ + 1 >= history_.size() || license_replay_over()) {
                if (page_replay_) return start_replay(true);
                replay_done_ = true;
                return;
            }
            ++replay_at_;
            note_shown_step();
            if (!rerun_) world_->animate_on(1, history_[replay_at_]); // (a race run again animates them in its steps)
            const bool replay_hold = replay_flow_.holding();
            // (A free run's hand-over again at the run's step of it: the replay's START, its sound and the free run's plate.)
            if (hand_over_step_ >= 0 && replay_at_ + 1 == size_t(hand_over_step_)) replay_flow_.signal_start();
            const race::RaceFlow::Events replay_ev = replay_flow_.step(history_[replay_at_]);
            apply_event(replay_flow_, history_[replay_at_], true);
            sample_overlay();
            step_replay_lines(replay_ev);
            start_camera_.step();
            step_view(history_[replay_at_]);
            if (replay_ev.start) free_run_start();

            step_race_camera(history_[replay_at_], true);
            if (!seeking_) keep_keyframe(); // (a seek's host keeps them as it steps)
            if (page_replay_ || seeking_) return;
            if (audio::RaceSound* sound = world_->sound()) {
                // The start's count heard again from the replay's own (RaceSound::replay: a run started from a hold).
                if (replay_hold) sound->count(replay_flow_.hold_left());
                if (replay_ev.start) sound->start();
                // The finish's jingle again at the player's finish (RaceDisplay::vf36 0x3A0228 posts it in the replay too).
                if (replay_ev.player_finished && !is_license(setup_.sequence)) sound->finish();
            }
            hear(history_[replay_at_], false);
            return;
        }
        // The demonstration behind a license test's page: again from its start when its recording runs out.
        if (page_demo_ && demo_over()) {
            enter_demo(false);
            return;
        }
        const std::span<const race::CarState> cars = world_->cars();
        ++shown_steps_;
        const bool hold = flow_.holding();
        input::RaceInput active_player = cars.empty() ? player : shifter_.apply(player, cars[0].gear, world_->forward_gears(0), setup_.player.automatic);
        // A rolling start: the player's car is driven for him until it takes the line.
        auto_drive = auto_drive || flow_.player_finished() || handing_over();
        // The computer drivers (race_world.h) drive their cars; without them the simple driver follows
        // the road's line.
        const bool drivers = world_->computer_drivers();
        for (size_t c = 0; c < inputs_.size(); ++c)
            inputs_[c] = hold || (drivers && (c > 0 || watched_ || live_demo_ || setup_.auto_drive)) || (c == 0 && !auto_drive) ? race::CarInput{}
                                                                                       : race::follow_line(world_->line(), cars[c], c & 1 ? 2.0f : -2.0f, 1.0f - 0.05f * float(c));
        // (What the pad asks during the hand-over: "GET READY TO DRIVE" once the throttle is held.)
        // (The request's part of the input phase: B-spec's commands and the pit menu's choice in the frame, taken as a recording's are.)
        sim::rules::PadFrame pad = watched_ || live_demo_ ? sim::rules::PadFrame{} : active_player.frame;
        if (setup_.line_pad > 0 && !watched_ && !auto_drive && !hold) {
            // `drive=line`: the simple driver's input as an analog pad's frame (steer, throttle, brake at 1 / 4096).
            const race::CarInput l = race::follow_line(world_->line(), cars[0], 0.0f, setup_.line_pad);
            pad = {};
            pad.flags = 7, pad.kind = 3;
            pad.steer = gt3r::s16(std::lround(std::clamp(-l.steer, -1.0f, 1.0f) * 4096.0f));
            pad.throttle = u16(std::lround(std::clamp(l.throttle, 0.0f, 1.0f) * 4096.0f));
            pad.brake = u16(std::lround(std::clamp(l.brake, 0.0f, 1.0f) * 4096.0f));
        }
        sim::rules::post_mail(pad, mail_, watched_ ? 1 : 0, true);
        const auto pedal = [](bool analog, u16 v) { return analog ? float(v) / 4096.0f : v ? 1.0f : 0.0f; };
        if (handing_over()) throttle_held_ = pedal(pad.flags & 2, pad.throttle) > 0.5f;
        if (!auto_drive) {
            // The program's own frame, read by the input phase as it is; the fields beside it are the stand-in simulation's.
            pad.to_bytes(player_frame_.bytes.data());
            race::CarInput& me = inputs_[0];
            me = {};
            me.pad = &player_frame_;
            me.steer = pad.flags & 1 ? -float(pad.steer) / 4096.0f : pad.steer > 0 ? -1.0f : pad.steer < 0 ? 1.0f : 0.0f;
            me.reverse = pad.back != 0 && pedal(pad.flags & 8, pad.back) >= pedal(pad.flags & 2, pad.throttle);
            me.throttle = std::max(pedal(pad.flags & 2, pad.throttle), pedal(pad.flags & 8, pad.back)), me.brake = pedal(pad.flags & 4, pad.brake);
            me.handbrake = pad.third != 0, me.shift_up = pad.shift > 0, me.shift_down = pad.shift < 0;
        }
        if (!demo_run_) {
            if (recording_) {
                replay::PadRecord& r = records_.emplace_back();
                pad.to_bytes(r.bytes.data());
            }
            demo_commands({pad.buttons[0], pad.buttons[1], pad.buttons[2], pad.buttons[3], pad.buttons[4], pad.buttons[5]});
        }
        if (lesson_pads_ && !flow_.player_finished()) {
            auto_drive = false;
            inputs_[0] = {};
            if (lesson_at_ < lesson_pads_->pads.size()) {
                inputs_[0] = sim::ai::pad_input(replay::PadRecord{lesson_pads_->pads[lesson_at_].bytes});
                inputs_[0].pad = &lesson_pads_->pads[lesson_at_];
            }
            ++lesson_at_;
        }
        // Prologue's license test ended: its driver drives on or stops the car, the other cars' drive on (license_prologue.h).
        if (gt3_road_ && is_license(setup_.sequence) && flow_.player_finished() && !run_ended_) {
            run_ended_ = true;
            const bool others = world_->car_count() > 1;
            const race::LicenseRules& r = judge_.rules();
            run_driven_ = world_->finish_car(0, license_failed_ ? race::prologue::fail_mode(r, others, judge_.fail()) : race::prologue::end_mode(r, others), true);
            for (size_t i = 1; i < world_->car_count(); ++i) world_->finish_car(i, 3, false);
        }
        if (finish_view() && !run_driven_) inputs_[0] = {}, inputs_[0].brake = 1, auto_drive = false;
        // A demonstration: car 0 by its recording, step by step from the race's first.
        const bool demo = demo_run_.has_value();
        if (demo) {
            auto_drive = false;
            if (demo_lead_) inputs_[0] = demo_run_->input(demo_run_->steps()); // (past the records: the empty one)
            else {
                demo_commands(demo_run_->mail(demo_step_));
                if (!demo_bspec_) inputs_[0] = demo_run_->input(demo_step_);
                ++demo_step_;
            }
        }
        const bool opening = opening_tv();
        if (net_) net_->before_step(net_step_clock_ = net_clock());
        world_->step(inputs_, hold, demo ? demo_bspec_ : (auto_drive || watched_ || live_demo_ || setup_.auto_drive), u32(std::max(0, flow_.hold_left() - 1)));
        suspend_check_post();
        if (recording_ && !demo && world_->pit_took_default(0) && records_.back().bytes[0x10] == 0)
            for (size_t k = 0; k < 4; ++k) records_.back().bytes[0x10 + k] = k ? 0xFE : 1; // (0x35BF08 posts it in the step's mail)
        // GT4R_DEMO_LOG=<n>: a demonstration's car every n steps (the record's x, y: the course's x, -z), to compare with a
        // run of the program's own step (gt4r_diff demo).
        if (demo)
            if (const char* every = SDL_getenv("GT4R_DEMO_LOG"); every && std::atoi(every) > 0 && (demo_step_ - 1) % size_t(std::atoi(every)) == 0) {
                const race::CarState& c = world_->cars()[0];
                LOG_INFO("Drive: demo step %zu: %.2f km/h at (%.3f, %.3f) v %.2f%s", demo_step_ - 1, double(c.speed) * 3.6, double(c.position.x), double(-c.position.z),
                         double(c.course_v), (std::string(hold ? " held" : "") + " fuel " + std::to_string(world_->fuel(0)) + " car1 v " + std::to_string(world_->car_count() > 1 ? world_->cars()[1].course_v : 0.0f)).c_str());
            }
        // GT4R_RUN_LOG=<n>: every car's distance, speed and place every n steps of a run (to compare with the original's states).
        if (const char* every = SDL_getenv("GT4R_RUN_LOG"); every && std::atoi(every) > 0 && ++run_steps_ % size_t(std::atoi(every)) == 0)
            for (size_t i = 0; i < world_->car_count(); ++i) {
                const race::CarState& c = world_->cars()[i];
                LOG_INFO("Drive: run step %zu car %zu: d %.3f at %.4f km/h (%.3f, %.3f) gear %d lap %d", run_steps_, i, double(c.course_v), double(c.speed) * 3.6, double(c.position.x), double(-c.position.z), c.gear,
                         flow_.car(i).counter);
            }
        // (A rolling start's clock stands until the first car takes the line: RaceFlow.)
        // A free run's hand-over, 3 s from the set-up (DynamicsConductorFreeRun::vf14).
        if (!hold && world_->count_rolling(0)) world_->release_start(0), flow_.signal_start(), hand_over_step_ = shown_steps_;
        const race::RaceFlow::Events ev = flow_.step(world_->cars());
        apply_event(flow_, world_->cars(), false);
        sample_overlay();
        // (`pit=1`: the command taken once the race lets the car ask, after its first crossing)
        if (pit_pending_ && !hold) world_->pit_command(0, true), pit_pending_ = !world_->pit_requested(0);
        if (net_) step_online(ev);
        // A car held in its rolling start let go as its start is counted (vf20 0x347928, the license's 0x3F64D0).
        for (const size_t i : ev.started) world_->release_start(i);
        for (size_t i = 0; i < flow_.car_count(); ++i) world_->set_crossings(i, flow_.car(i).counter), world_->set_back_crossings(i, flow_.car(i).back), world_->set_rank(i, flow_.place(i));
        if (!ev.finished.empty()) {
            if (world_->setup().behavior) board_.reclassify(flow_);
            else board_.finished(flow_, ev.finished);
        }
        for (const size_t i : ev.finished)
            if (i != 0 || !is_license(setup_.sequence) || gt3_road_) world_->finish_car(i, i == 0 && is_license(setup_.sequence)); // (a test's player's: end_test)
        // Each car's distance from the line (crossings x lap + along) each step from the start: the gaps.
        if (flow_.steps_since_start() >= 0) {
            const std::span<const race::CarState> now = world_->cars();
            run_dist_.resize(now.size());
            for (size_t i = 0; i < now.size(); ++i) run_dist_[i].push_back(float(flow_.car(i).counter) * world_->lap_length() + now[i].course_v);
        }
        if (const float run = std::fabs(world_->cars()[0].speed) * step_length(); !hold) distance_ += run, bspec_distance_ += watched_ ? run : 0;
        {
            // The G meter's value: the program's (the car's lateral acceleration followed, over -9.81: + the push felt to
            // the right, the point to the right); off its rules the sideways acceleration measured here, smoothed over a
            // few steps, the same way round.
            const race::CarState& c = world_->cars()[0];
            const float ax = (c.velocity.x - last_v_.x) / step_length(), ay = (c.velocity.y - last_v_.y) / step_length(), az = (c.velocity.z - last_v_.z) / step_length();
            const float g = -(ax * c.right.x + ay * c.right.y + az * c.right.z) / 9.81f;
            lateral_g_ += (std::clamp(g, -4.0f, 4.0f) - lateral_g_) * 0.2f;
            if (float program = 0; world_->meter_g(0, program)) lateral_g_ = program;
            last_v_ = c.velocity;
        }
        // The player's release: the race's count and the car's own start count both run out (0x34C1C8; a mission's car can
        // wait on after the race's count). The beeps, START and the racing music follow it (0x39E9B0).
        const int car0_hold = int(world_->start_counter(0));
        const int player_left = flow_.hold_left() + car0_hold;
        const bool player_released = (ev.start && car0_hold == 0) || (player_was_held_ && player_left == 0);
        if (player_released) player_start_steps_ = 0;
        else if (player_start_steps_ >= 0) ++player_start_steps_;
        player_was_held_ = player_left > 0;
        // START again as the display's car comes out of the pit lane (0x3A06B0, event 6: the middle message and its sound).
        if (pit_start_steps_ >= 0) ++pit_start_steps_;
        const bool pit_start = !demonstrating() && !menu_scene_ && !flow_.player_finished() && world_->left_pits(display_car());
        // "%s is making a pit stop" on the event line as the race counts a car's stop, whichever car it is (0x3A06B0, information
        // event 1 from 0x35AD10: the race word PitIn with the entry's name, +0x348C; ✔ the original's French B-spec race, "Ford GT
        // '05 s'arrête au stand…" as the car turns into its box).
        if (!demonstrating() && !menu_scene_ && !replaying_)
            for (size_t i = 0; i < world_->car_count(); ++i)
                if (world_->pitted(i)) notice_.clear(), notice_car_ = int(i), notice_time_ = 0, notice_waits_ = line_showing();
        if (pit_start) {
            pit_start_steps_ = 0;
            LOG_INFO("Drive: START out of the pits at %.1f m, %.2f s", double(world_->cars()[display_car()].course_v), double(flow_.time_ms()) / 1000);
        }
        if (audio::RaceSound* sound = page_demo_ ? nullptr : world_->sound()) {
            if (player_left > 0 && flow_.hold_total() > 0 && !demo_lead_) sound->count(player_left);
            // A rolling start: the racing music with the run's beginning (begin_run), the start's sound when the player's
            // car takes the line; a moving one its music and the sound then.
            if (ev.start && flow_.setup().start == race::StartType::Rolling) sound->start_signal();
            else if (player_released) sound->start(); // (a standing start: the last held step is let go, so not counted above)
            if (pit_start) sound->pit_start();
            if (ev.player_finished && !is_license(setup_.sequence)) sound->finish();
        }
        if (ev.start && demonstrating()) free_run_start();
        // The run's start (the player's car let go, a rolling start's line) and the player's finish: recent events, once a run.
        if (!demonstrating() && !menu_scene_) {
            if ((player_released || ev.start) && !start_recorded_) {
                start_recorded_ = true;
                gt3r::flight_recorder::record("race", "start %s / %s (%zu cars)", setup_.course.c_str(), world_->car_label(0).c_str(), flow_.car_count());
            }
            if (ev.player_finished) gt3r::flight_recorder::record("race", "end, place %d%s", int(flow_.place(0)), license_failed_ ? " (failed)" : "");
        }
        if (ev.clock_started) LOG_INFO("Drive: the rolling start's clock starts (the first car takes the line); the player %.1f m from it", double(to_line_raw()));
        if (opening_was_ && !opening_tv()) {
            LOG_INFO("Drive: the opening shots end %.1f m from the line, %.2f s on the clock", double(to_line_raw()), double(flow_.time_ms()) / 1000);
            // The player's view takes over from the opening shots with the race's own dissolve (✔ the original's rolling starts).
            if (!replaying_ && !menu_scene_ && !demonstrating() && mount_ != kTvView) begin_dissolve(int(std::lround(race::kRaceDissolveSeconds * float(steps_a_second()))));
        }
        opening_was_ = opening_tv();
        if (ev.start && flow_.setup().start == race::StartType::Rolling)
            LOG_INFO("Drive: the player's car takes the line at %.1f km/h, %.2f s on the clock", double(world_->cars()[0].speed * 3.6f), double(flow_.time_ms()) / 1000);
        if (is_license(setup_.sequence) || setup_.sequence == "mission") judge_license();
        if (is_license(setup_.sequence)) judge_goal();
        end_test();
        if (ev.player_finished && setup_.machine_test != 0) end_machine_test();
        // A test failed by its rules: the camera circling the car from the fail on (CameraSys::CameraFinishType1, 0x37CCA8: half a
        // degree a step).
        if (license_fail_view()) fail_orbit_deg_ = std::fmod(fail_orbit_deg_ + 0.5f, 360.0f);
        if (!flow_.player_finished()) graded_place_ = flow_.place(0);
        step_wrong_way(auto_drive);
        if (demo_run_ && flow_.player_finished() && !demo_logged_) {
            demo_logged_ = true;
            LOG_INFO("Drive: the demonstration %s ended at step %zu: %s %lld ms (recorded %d ms)", demo_run_->label.c_str(), demo_step_ - 1, license_failed_ ? "failed" : "timed",
                     (long long)flow_.run_ms(0), demo_run_->recorded_ms());
        }
        if (demo_run_ && ev.lap_done(0)) LOG_INFO("Drive: the demonstration %s: lap %d in %lld ms, at step %zu", demo_run_->label.c_str(), flow_.car(0).laps_done, (long long)flow_.car(0).last_lap_ms, demo_step_ - 1);
        step_lap_gaps(flow_);
        // The lap's line is the display's car's (RaceDisplayGeneralTimeEvent with the display's target, +0x2E).
        // For a Gran Turismo 4 license test, the finish is posted by end_test() (0x3F8AB0) and intermediate laps
        // are posted as section times in step_lap_gaps() (DynamicsConductorLicense::vf21 0x3F6588).
        if (ev.lap_done(display_car()) && (gt3_road_ || !is_license(setup_.sequence)))
            event_steps_ = 0, event_lap_ = flow_.car(display_car()).laps_done, split_steps_ = -1, license_line_ms_ = -1;
        step_splits(flow_, world_->cars());
        step_pace_lists();
        if (const int mark = world_->pit_mark(0), stage = world_->pit_stage(0); mark != logged_mark_ || stage != logged_stage_) {
            LOG_INFO("Drive: the player's pit mark %d, pit stage %d at %.1f m, %.2f s", mark, stage, double(world_->cars()[0].course_v), double(flow_.time_ms()) / 1000);
            logged_mark_ = mark, logged_stage_ = stage;
        }
        if (finish_view()) finish_camera_.angle += 0.5f;
        start_camera_.step();
        if (const float d = start_camera_.dissolve(); d > 0) begin_dissolve(int(std::lround(d * float(steps_a_second()))));
        const bool shown = demonstrating(); // (a recorded demonstration or the time trial's and free run's)
        if (mount_ != kTvView && !opening && !shown) step_dissolve(); // (else step_tv's)
        if (shown) step_view(world_->cars());
        step_race_camera(world_->cars(), mount_ == kTvView || opening || shown);
        step_event_line();
        if (lead_gap_steps_ >= 0) ++lead_gap_steps_;
        if (gap_line_steps_ >= 0) ++gap_line_steps_;
        if (name_steps_ >= 0) ++name_steps_;
        // (a license test's best lap: the moment its recorder starts at, step_ghost's)
        if (demo_lead_ && !hold && !handing_over()) {
            demo_lead_ = false;
            if (const std::optional<replay::RecorderState> st = replay::recorder_state(demo_run_->demo.streams[0])) world_->resume(*st);
        }
        step_ghost(ev, hold);
        ++ran_steps_;
        note_shown_step();
        // A race that is not recorded (another player's cars from his machine) keeps its states for its replay, its first
        // ten minutes.
        if (!world_->recordable() && history_.size() < kStatesKept) {
            history_.push_back(std::vector<race::CarState>(world_->cars().begin(), world_->cars().end()));
            record_pits();
        }
        if (!page_demo_) hear(world_->cars(), true);
    }

    // An online race: the race's clock, its state after a step to the others, their cars' laps here.
    void attach_online(net::NetRace* net) {
        net_ = net;
        world_->note_service(net_ != nullptr);
        if (net_) net_->set_tire_change(world_->prediction_tire_change()); // (the others' pit stops on their predictions)
        if (net_ && world_->session()) net_->attach(*world_->session());
    }
    s64 net_clock() const { return net::NetRace::race_clock(flow_.hold_left(), flow_.clock()); }
    void step_online(const race::RaceFlow::Events& ev) {
        std::vector<double> along(flow_.car_count());
        const std::span<const race::CarState> cars = world_->cars();
        for (size_t i = 0; i < along.size() && i < cars.size(); ++i) {
            const bool behind = flow_.car(i).counter == 0 && cars[i].course_v > world_->lap_length() * 0.5f; // (short of the line on the grid)
            along[i] = double(flow_.car(i).counter) * world_->lap_length() + cars[i].course_v - (behind ? world_->lap_length() : 0.0f);
        }
        net_->set_progress(along, world_->lap_length());
        if (const net::NetField* f = net_->field())
            for (size_t i = 1; i < f->size(); ++i) world_->set_car_alpha(i, f->ghost(i) ? 0.5f : 1.0f);
        // What our car's pit stop did outside its state, by the race's clock (before the step: its start's; after it: its end's).
        for (const RaceWorld::ServiceNote& n : world_->take_service())
            net_->service({s32(n.after ? net_clock() : net_step_clock_), n.kind, n.value}, n.car);
        std::vector<int> laps(flow_.car_count());
        for (size_t i = 0; i < laps.size(); ++i) laps[i] = flow_.car(i).laps_done;
        net_->set_laps(std::move(laps));
        net_->after_step(net_clock(), inputs_[0], flow_.car(0).laps_done);
        for (const size_t i : ev.finished) {
            if (i == 0) net_->finished(flow_.car(0).finish_units, flow_.car(0).best_lap_ms >= 0 ? flow_.car(0).best_lap_ms * 3 : -1);
            else if (net_->run_here(i)) net_->cpu_finished(i, flow_.car(i).finish_units, flow_.car(i).best_lap_ms >= 0 ? flow_.car(i).best_lap_ms * 3 : -1);
            else net_->observed_finish(i, flow_.car(i).seen_units);
        }
        for (const net::NetRace::Finish& f : net_->take_finishes()) flow_.claim_finish(f.car, f.units, f.best >= 0 ? f.best / 3 : -1);
    }

    // The gear's flash (0x3A6D60): lit as a new gear is taken with the clutch locked, off in 0.15 s.
    void step_gear(const race::CarState& c) {
        if (c.clutch_closed && c.gear != gear_shown_) gear_shown_ = c.gear, gear_flash_ = 1;
        else gear_flash_ = std::max(0.0f, gear_flash_ - step_length() / 0.15f);
    }

    // Each car's laps: the race clock when the first car completed each lap (a car's crossing, F +0x614), and the player's
    // gap to it at his own (the lap line's gap: ✔ the original's chase race, "+0'14.284" at lap 1 and the winner's
    // "+0'25.374" at the finish; 0x359238's TimeDiffEvent to the first car through the line; ❓ its rule that a car's place be at
    // most its count through, not kept), and the leader's lead (lead_gap).
    void step_lap_gaps(const race::RaceFlow& flow) {
        laps_seen_.resize(world_->car_count(), 0);
        for (size_t i = 0; i < laps_seen_.size(); ++i) {
            const race::RaceFlow::CarRecord& r = flow.car(i);
            if (r.laps_done <= laps_seen_[i]) continue;
            laps_seen_[i] = r.laps_done;
            // The monitor's new-best mark belongs to the lap just completed, even when the
            // car was outside the six rows or the monitor was closed at the crossing.
            if (watched_ && !replaying_) {
                monitor_bests_.resize(flow.car_count());
                auto& best = monitor_bests_[i];
                best.improved = r.last_lap_ms > 0 && r.last_lap_ms == r.best_lap_ms && (best.ms < 0 || r.best_lap_ms < best.ms);
                best.ms = r.best_lap_ms;
            }
            const auto [it, first] = lap_first_.try_emplace(r.laps_done, std::pair<s64, size_t>{r.line_ms, i});
            const int through = lap_through_[r.laps_done]++;
            if (i == display_car()) {
                const std::string& q = setup_.sequence;
                if (is_license(q) && !gt3_road_) {
                    // Finished license runs are posted by end_test() (0x3F8AB0); do not overwrite their diff here.
                    // Intermediate lap crossings in multi-lap license tests post a section time and diff (0x3F6588).
                    if (r.finished) {
                        if (replaying_) event_gap_ms_ = 0, event_gap_car_ = -1, event_to_best_ = false;
                    } else if (i == 0 && (world_->car_count() <= 1 || flow.setup().test_kind == 6)) {
                        const int limit = release_ == sim::Release::Japan ? 4 : 16;
                        const int sectors = int(splits_.size()) + 1;
                        const bool within = std::max(1, flow.setup().laps) * sectors <= limit;
                        const int sec = within ? r.laps_done * sectors - 1 : r.laps_done - 1;
                        if (sec >= 0 && sec < int(race::BestRunRecord::kMaxSections)) {
                            split_index_ = sec, split_ms_ = r.last_lap_ms, split_steps_ = 0, lead_gap_steps_ = -1, split_timed_ = true;
                            split_gap_ms_ = 0, split_gap_car_ = -1, split_to_best_ = false;
                            if (!replaying_ && !demonstrating() && !watched_) {
                                if (const std::optional<s64> d = best_run_.section_diff(size_t(sec), r.last_lap_ms))
                                    split_to_best_ = true, split_gap_ms_ = *d;
                                best_run_.record_section(size_t(sec), r.last_lap_ms);
                            }
                            if (ghost_lap_open_ && !replaying_) {
                                if (ghost_current_.sections.size() <= size_t(sec)) ghost_current_.sections.resize(size_t(sec) + 1, -1);
                                ghost_current_.sections[size_t(sec)] = r.last_lap_ms;
                            }
                        }
                    }
                } else if (q == "time_trial" || q == "freerun") {
                    // (0x35E740 from DynamicsConductorFreeRun::vf21, then 0x35E550 -> 0x3C0CC8 -> 0x3BB8C8)
                    event_gap_ms_ = 0, event_gap_car_ = -1, event_to_best_ = false, lead_gap_steps_ = -1;
                    if (i == 0 && !replaying_ && !demonstrating() && !watched_ && r.last_lap_ms > 0) {
                        if (const std::optional<s64> d = best_run_.finish_diff(r.last_lap_ms))
                            event_to_best_ = true, event_gap_ms_ = *d;
                        best_run_.finish(r.last_lap_ms);
                        best_run_.begin_run();
                    }
                } else {
                    event_gap_ms_ = first ? 0 : r.line_ms - it->second.first, event_gap_car_ = first ? -1 : int(it->second.second), lead_gap_steps_ = -1;
                    event_to_best_ = false;
                    // (a mission keeps no lap times, so its line has no time: the gap alone, as at its split points)
                    if (flow.setup().mission) gap_line_steps_ = 0, split_steps_ = -1;
                }
            } else if (!gt3_road_) lead_gap(flow, i, through, it->second.second, it->second.first - r.line_ms);
            // (free practice, DynamicsConductorFreePractice::vf21 0x3F5150: to the session's overall best lap, any car's, before
            // 0x3C0CC8 updates it)
            if (i == display_car() && free_practice(setup_)) {
                event_gap_ms_ = 0, event_gap_car_ = -1, event_to_best_ = false;
                if (const std::optional<s64> gap = session_best_.lap_gap(r.last_lap_ms)) event_to_best_ = true, event_gap_ms_ = *gap;
            }
            session_best_.lap_finished(i, r.last_lap_ms);
        }
    }

    // The leader's gap (0x359238, each line's crossings in their order: the lap line and the split points): when the second car
    // through a line is in second place, the first car through it is shown that car's gap to it, its lead (TimeDiffEvent with
    // the first car's time less the second's, under 0: blue), as that car crosses. None in the sequences timed against the best lap.
    void lead_gap(const race::RaceFlow& flow, size_t car, int through, size_t first_car, s64 gap_ms) {
        if (through != 1 || first_car != display_car() || flow.place(car) != 2) return;
        if (const std::string& q = setup_.sequence; free_practice(setup_) || q == "time_trial" || q == "freerun" || is_license(q)) return;
        lead_gap_ms_ = gap_ms, lead_gap_car_ = int(car), lead_gap_steps_ = 0;
    }

    // The section times: each car through the course's split points (the road's first checkpoint list,
    // race/sections.h) on its laps from the start; the display's car's time and its gap to the first car there
    // (0x359238, as at the lap line) and the leader's lead (lead_gap). The license test's, the
    // time trial's and the free run's (DynamicsConductorLicense vf19 / vf21, DynamicsConductorFreeRun vf19 -> 0x35E6B0): the gap
    // to the race's best-lap recorder's time at that split (race +0x928 + 4 x the split), none while it has none, so never to
    // another car (a test's pace car included) and none on a first run.
    // (A replay's from its own count over the recorded states: replay_flow.)
    bool splits_on(const race::RaceFlow& flow) const {
        if (splits_.empty()) return false;
        if (flow.setup().mission) return true;
        if (const int kind = flow.setup().test_kind; kind != 0 && kind != 6 && world_->car_count() > 1) return false; // (0x3F63A0: no section times in a test with other cars)
        // (a test's section times only while its laps x sectors are at most 16, 0x3F6320; SCPS-17001 v1.05's at most 4, 0x3EF010)
        return flow.setup().test_kind == 0 || std::max(1, flow.setup().laps) * (int(splits_.size()) + 1) <= (release_ == sim::Release::Japan ? 4 : 16);
    }
    void step_splits(const race::RaceFlow& flow, std::span<const race::CarState> cars) {
        crossed_.clear();
        if (!splits_on(flow) || flow.steps_since_start() < 0) return;
        // A mission keeps no section times but its conductor posts the gaps at the split points (0x359238): the gap alone.
        const bool mission = flow.setup().mission;
        split_prev_.resize(cars.size(), -1);
        for (size_t i = 0; i < cars.size(); ++i) {
            const float v = cars[i].course_v, before = split_prev_[i];
            split_prev_[i] = v;
            const int counter = flow.car(i).counter;
            if (before < 0 || counter < 1 || !(v > before) || flow.car(i).finished) continue;
            for (size_t k = 0; k < splits_.size(); ++k) {
                if (!(before < splits_[k] && splits_[k] <= v)) continue;
                const int sec = !gt3_road_ && is_license(setup_.sequence) ? (counter - 1) * (int(splits_.size()) + 1) + int(k) : int(k);
                if (!gt3_road_ && is_license(setup_.sequence) && (sec < 0 || sec >= int(race::BestRunRecord::kMaxSections))) continue;
                const s64 t = flow.time_ms();
                auto [it, first] = split_first_.try_emplace({counter, int(k)}, std::pair<s64, size_t>{t, i});
                const int through = split_through_[{counter, int(k)}]++;
                if (i != display_car()) lead_gap(flow, i, through, it->second.second, it->second.first - t);
                session_best_.section_crossed(i, k, flow.lap_ms(i));
                if (!mission && app_ && app_->overlays.broadcast(net_ != nullptr))
                    crossed_.push_back({i, counter, int(k) + 1, flow.lap_ms(i)});
                if (i == 0 && ghost_lap_open_ && !replaying_) {
                    if (ghost_current_.sections.size() <= size_t(sec)) ghost_current_.sections.resize(size_t(sec) + 1, -1);
                    ghost_current_.sections[size_t(sec)] = flow.lap_ms(0);
                }
                if (i == display_car()) {
                    split_index_ = sec, split_ms_ = flow.lap_ms(i), split_steps_ = 0, lead_gap_steps_ = -1, split_timed_ = !mission;
                    split_gap_ms_ = first ? 0 : t - it->second.first, split_gap_car_ = first ? -1 : int(it->second.second);
                    split_to_best_ = false;
                    if (const std::string& q = setup_.sequence; free_practice(setup_)) {
                        split_gap_ms_ = 0, split_gap_car_ = -1;
                        if (const std::optional<s64> gap = session_best_.section_gap(k, split_ms_))
                            split_to_best_ = true, split_gap_ms_ = *gap;
                    } else if (q == "time_trial" || q == "freerun" || is_license(q)) {
                        split_gap_ms_ = 0, split_gap_car_ = -1;
                        if (i == 0 && !replaying_ && !demonstrating() && !watched_)
                            if (const std::optional<s64> d = best_run_.section_diff(size_t(sec), split_ms_))
                                split_to_best_ = true, split_gap_ms_ = *d;
                    }
                }
                if (i == 0 && !replaying_ && !demonstrating() && !watched_)
                    best_run_.record_section(size_t(sec), flow.lap_ms(0));
            }
        }
    }

    // The step's smoke and sound, heard from the camera.
    void hear(std::span<const race::CarState> cars, bool live) {
        const race::ViewPose pose = current_pose(cars, false);
        const auto& m = pose.view.m;
        audio::SoundListener l;
        l.position = {pose.eye.x, pose.eye.y, pose.eye.z};
        l.right = {m[0], m[4], m[8]}, l.up = {m[1], m[5], m[9]}, l.forward = {-m[2], -m[6], -m[10]};
        const size_t heard = focus(); // the car the camera follows: a replay's, B-spec's chosen car, else the player's
        // The camera's own velocity; at a cut the car's it rides on, none beside the course. (A view changed by a button is told
        // by the view itself: the step clears view_cut_ before it is heard.)
        const int leaving = pit_leaving();
        const bool ride = viewing() && view_.ride_on(), course = !ride && leaving < 0 && (viewing() || opening_tv() || mount_ == kTvView);
        const bool opening = start_camera_.active() && !ride;
        race::ViewPose pit;
        const bool pit_cam = pit_views() && world_->pit_camera(heard, pit);
        // The course script keeps stepping under ride-on views. Only lower the effects for its own shots.
        if (viewing())
            if (audio::RaceSound* sound = world_->sound())
                sound->set_replay_shot(course && tv_valid_ && !opening && pit_shows_ == PitView::None && !diving());
        const bool own = !opening && !course && !replaying_ && !menu_scene_ && !pit_cam && !finish_view() && !license_fail_view() && mount_ != kTvView;
        const bool chase = race::DriveCamera::chase(mount_) || (custom() && custom()->mount == gt3r::race::CustomCamera::Mount::Follow);
        const audio::CameraVelocity::View view{int(heard), opening, course, ride ? view_.mount() : (opening || course ? kTvView : leaving >= 0 ? leaving : mount_), ride && view_.look_back(), pit_cam, license_fail_view(), finish_view()};
        const std::optional<race::Vec3> velocity = heard_vel_.step(l.position, view, view_cut_, float(steps_a_second()));
        l.velocity = velocity ? *velocity : opening || (course && tv_valid_) ? race::Vec3{} : cars[heard].velocity;
        l.kind = pose.heard_in_car ? audio::SoundListener::Kind::InCar : own && chase ? audio::SoundListener::Kind::Chase : audio::SoundListener::Kind::Other;
        const sim::Session* rerun = replaying_ && rerun_ ? world_->session() : nullptr; // (the race run again: its hits, wheels, torques)
        world_->present(cars, &l, int(heard), live, rerun);
        // Once per race step, independent of the HUD and display rate. Pose-only replays have no contact geometry.
        if (mod_visuals_allowed_ && !net_ && !setup_.online && !menu_scene_ && !page_demo_ && !setup_.section && !setup_.eye)
            world_->step_mod_effects(live ? world_->session() : rerun);
    }
    void pause_sound(bool paused) {
        world_->pause_sound(paused);
        if (audio::Narration* n = narration(); n && narrating_) paused ? n->pause() : n->resume();
    }

    // The run is over (the results page left): the replay plays at once when the player drove a
    // lap or more.
    // `replay`: the sequence plays it (the single race and Gran Turismo mode's events, after a driven run).
    void end_run(bool replay = true) {
        over_ = true;
        if (replay && !watched_ && flow_.car(0).counter >= 2) start_replay();
    }

    // ---- The best lap's ghost (the time trial's and free run's RaceFreeRun, the license test's RaceLicense: RaceSolitaire's
    // recorders). The option automatic_ghost (MOption +0x10CC, 1 in a new game) on: the race's recorder keeps each lap the
    // player drives from its crossing of the line, its moment (the recorder's header: 0x35AB08) and the controller's record
    // every step (0x346138); a lap faster than the ghost's becomes the ghost (RaceFreeRun::vf67 0x3BA0E8: the recorder copied
    // to the best one, the car's equipment to the ghost's entry 0x3EA768), and from the next crossing the ghost's entry is put
    // at the lap's moment (0x35ABA8) and driven by the lap's records (0x3C08C0: entry 1, its recorder's playback 0x345D70)
    // beside the player's car, drawn see-through, no sound, out of the collisions (F + 0x441). ✔ 25-sound-cars: the time
    // trial's ghost after a first lap, its blue mark on the map, Position 2 while it leads and 1 once its lap is over (1'15).
    // The sequence keeps it for its next runs (0x3C0B30 keeps the run's best lap, 0x3C08C0 gives it to the next run's race:
    // the race information's +0x98, +0x94). A license test's run is its lap, from its start to its end; a graded run faster
    // than the ghost's becomes the ghost of the next run (report_result: ghost_run_graded). Up (BUTTON_GHOST) shows or hides it.
    // A training test (tests 5, 10 and 15 behind a pace car: RaceTraining, a RaceSinglePlayer) has none: its class keeps
    // RaceBase's empty virtuals 64 and 67 (no ghost loaded, no best lap kept), and its sequence (0x114E38) calls neither
    // 0x3C0B30 nor 0x3C08C0 (✔ 41-training-ghost: no ghost on a retry). A section test's moving start drives the car for the player until it takes the section's start
    // (handing_over): its lap, and its ghost's, begin as the car is handed over.
    // Here the ghost's entry is a car of its own on a session of its own (sim::Session::solo: the player's car as the lap's
    // crossing left it, alone on the course), stepped with the lap's records; ❓ a lap the computer drove (B-spec, a scripted
    // run) is not kept: its record is the driver's decision, not a controller's frame. ❓ The look (see-through at a half) is
    // judged. Not in Prologue (its own program, not read).
    using GhostLap = race::GhostLap;
    // A lap's car run again: the lap's moment's copy of it, and for a lap that kept no record of what the race gave the car (a
    // file's) a driver of its own that plans as the player's does (its line, for the active steering), as the original's ghost
    // entry has. (The planner goes before the car it plans for.)
    struct LapRun {
        std::unique_ptr<sim::Session> car;
        std::unique_ptr<sim::ai::Field> planner;
        explicit operator bool() const { return car != nullptr; }
    };
    LapRun lap_run(const GhostLap& lap) const {
        LapRun r;
        if (!lap.seed || !(r.car = lap.seed->solo(0)) || !lap.given.empty() || !disc_) return r;
        try {
            const std::vector<size_t> one{0};
            r.planner = app_ && app_->vfs() // (through the mods: a mod's course has its lines there)
                            ? sim::ai::Field::open(*disc_, [v = app_->vfs()](const std::string& p) { return v->read(p); }, setup_.course, *r.car, one)
                            : sim::ai::Field::open(*disc_, setup_.course, *r.car, one);
            r.planner->set_shadow(0);
            r.planner->load_plan(0, lap.record);
        } catch (const std::exception& e) {
            LOG_WARN("Drive: the lap's car runs without a driver of its own: %s", e.what());
        }
        return r;
    }
    static constexpr float kGhostAlpha = 0.5f;
    // The ghost's car as the steps leave it; a frame between two steps shows it between its two places, as the cars (render).
    void show_ghost(const std::optional<race::CarState>& now) {
        if (!now) ghost_prev_.reset();
        ghost_now_ = now;
        world_->set_ghost(now, kGhostAlpha);
    }
    void set_ghost_option(bool on) { ghost_option_ = on; }
    void toggle_ghost() { ghost_shown_ = !ghost_shown_; }
    // The driving line of a Prologue lesson as its page opens (the runs and replays from it keep what the button made of it);
    // a replay loaded from a card shows none.
    void begin_driving_line(bool guide) {
        if (!gt3_road_) return;
        const bool lesson = is_license(setup_.sequence) && !setup_.world_record;
        driving_line_ = lesson ? race::prologue::driving_line(setup_.race, guide) : race::prologue::DrivingLine{};
        world_->set_driving_line(driving_line_.shown);
    }
    // A Gran Turismo 4 license test's (the B and A licenses' have one): every start sets it (RaceLicense::vf38 0x3BC208), shown
    // in a demonstration watched, else hidden until its button.
    void load_driving_line(App& app) {
        if (gt3_road_ || !is_license(setup_.sequence) || setup_.race.empty() || !app.vfs() || !app.disc()) return;
        try {
            for (const std::string& l : db::race_labels(setup_.race, app.disc()->info().region))
                if (const std::optional<Bytes> set = app.vfs()->read("crs/bestline/" + l)) {
                    world_->load_driving_line(*set, l);
                    break;
                }
        } catch (const std::exception& e) {
            LOG_WARN("Drive: the driving line of %s: %s", setup_.race.c_str(), e.what());
        }
    }
    void start_driving_line(bool demonstration) {
        if (gt3_road_) return;
        const bool test = is_license(setup_.sequence);
        driving_line_ = {test && demonstration, test};
        world_->set_driving_line(driving_line_.shown);
    }
    // What the on-screen ghost and racing line buttons would show or hide (Screen::touch_switches): a lap kept or loaded, the test's line.
    bool ghost_to_switch() const { return ghost_on_ && ghost_best_; }
    bool line_to_switch() const { return driving_line_.button && world_->has_driving_line(); }
    bool ghost_off() const { return !ghost_shown_; } // (their buttons gray)
    bool line_off() const { return !driving_line_.shown; }
    void toggle_driving_line() {
        if (driving_line_.button) world_->set_driving_line(driving_line_.shown = !driving_line_.shown);
    }
    bool ghost_available() const { return ghost_best_ != nullptr; }
    const GhostLap* ghost_best() const { return ghost_best_.get(); }
    // The ghost while its lap runs: its car's state and its crossings (for the race display's Position and map).
    const race::CarState* ghost_car() const { return ghost_run_ && ghost_shown_ ? &ghost_run_.car->cars()[0] : nullptr; }
    // The race display's Position with the ghost counted (25-sound-cars: 2 while the running ghost leads).
    int place_with_ghost(int place) const {
        if (!ghost_run_ || !ghost_on_) return place;
        const race::CarState& me = world_->cars()[0];
        const race::CarState& g = ghost_run_.car->cars()[0];
        const float len = world_->lap_length();
        const double mine = double(flow_.car(0).counter) * len + me.course_v, its = double(ghost_counter_at_start_) * len + double(g.course_v) + (g.course_v + 1.0f < ghost_v0_ ? len : 0.0f);
        return its > mine ? place + 1 : place;
    }
    void begin_ghost(bool watched_or_demo) {
        const std::string& q = setup_.sequence;
        const bool license = q == "license" && setup_.conductor != race::Conductor::Training;
        ghost_on_ = ghost_option_ && !watched_or_demo && !gt3_road_ && world_->session() && (q == "time_trial" || q == "freerun" || license);
        ghost_current_ = {}, ghost_flags_ = 0, ghost_lap_open_ = false, ghost_run_done_ = false, ghost_pads_ = true;
        ghost_held_ = false;
        ghost_run_ = {}, ghost_at_ = 0;
        ghost_counter_ = flow_.car(0).counter;
        show_ghost(std::nullopt);
    }
    // The recorder's moment at a crossing: the race clock's units since the line, the units its milliseconds leave, the share
    // of the step after the line (the recorder's header +0x02, +0x03, +0x0C).
    replay::RecorderState crossing_moment() const {
        replay::RecorderState m{};
        const race::RaceFlow::CarRecord& c = flow_.car(0);
        const s64 units = std::clamp<s64>(flow_.clock() - c.base_ms * 3, 0, race::kClockPerStep);
        m.units = u8(units), m.remainder = u8(units % 3);
        const float share = float(units) / float(race::kClockPerStep);
        std::memcpy(&m.share, &share, 4);
        return m;
    }
    void keep_ghost(s64 ms) {
        if (!ghost_current_.seed || !ghost_pads_ || ghost_current_.frames.empty() || ms <= 0 || (ghost_best_ && ms >= ghost_best_->ms)) return;
        auto lap = std::make_shared<GhostLap>(std::move(ghost_current_));
        lap->ms = ms;
        // On Online the file is the whole best run, not just the records from its first controllable step.
        // Preserve it now. The next run will clear records_ even when it does not improve the time.
        if (is_license(setup_.sequence) && release_ == sim::Release::OnlineTest && recording_ && records_.size() == size_t(shown_steps_))
            lap->license_run = recording(true);
        ghost_best_ = std::move(lap);
        if (best_run_.total_ms <= 0 || ms < best_run_.total_ms) best_run_.load(ms, ghost_best_->sections);
        LOG_INFO("Drive: the ghost: a lap of %lld ms, %zu records", (long long)ms, ghost_best_->frames.size());
    }
    // After a step: the lap's record kept (the input the player's car took this step), a crossing's lap kept or begun, the
    // ghost's car stepped by its lap's records.
    void step_ghost(const race::RaceFlow::Events& ev, bool hold) {
        if (!ghost_on_) return;
        const race::RaceFlow::CarRecord& c = flow_.car(0);
        const bool license = is_license(setup_.sequence);
        if (ghost_lap_open_) {
            if (inputs_.empty() || !inputs_[0].pad || inputs_[0].computer) ghost_pads_ = false;
            else {
                ghost_current_.frames.push_back(*inputs_[0].pad);
                sim::Session::Given g = world_->session()->given(0); // (the line its driver planned in this step)
                g.pit_flags = ghost_flags_;                            // (the flags the step read)
                ghost_current_.given.push_back(g);
                // Held to its start's pace through this step: the input its driver gave it; let go after it (its crossing
                // counted: RaceWorld::release_start).
                if (ghost_current_.release_at < 0 && ghost_held_) {
                    race::CarInput in = world_->taken(0) ? *world_->taken(0) : race::CarInput{};
                    in.pad = nullptr;
                    ghost_current_.held.push_back(in);
                    if (!world_->rolling(0)) ghost_current_.release_at = s64(ghost_current_.frames.size()) - 1;
                }
            }
        }
        ghost_flags_ = world_->session()->given(0).pit_flags; // (the pit flow's, after the step: the next step's)
        bool start = false;
        if (license) {
            // (not while the race drives the car for the player: no controller's frame to keep)
            start = !hold && !handing_over() && !ghost_lap_open_ && !ghost_run_done_;
        } else if (c.counter != ghost_counter_) {
            // A crossing of the line: the lap just completed kept when it is the best so far; a new lap begins.
            if (c.counter > ghost_counter_ && ghost_lap_open_ && ev.lap_done(0) && c.last_lap_ms > 0) keep_ghost(c.last_lap_ms);
            start = c.counter > ghost_counter_;
            ghost_counter_ = c.counter;
        }
        if (license && ghost_lap_open_ && (ev.player_finished || flow_.player_finished())) {
            ghost_lap_open_ = false, ghost_run_done_ = true;
        }
        if (start) {
            // The recorder's moment (0x35AB08): the player's car alone as it stands now; the lap's records from the next step.
            ghost_current_ = {};
            ghost_current_.seed = world_->session()->solo(0);
            ghost_lap_open_ = ghost_current_.seed != nullptr, ghost_pads_ = true;
            ghost_current_.moment = crossing_moment(), ghost_current_.record = world_->car_record();
            ghost_held_ = world_->rolling(0);
            // The ghost's entry put at the best lap's moment, its playback from the start (0x3C08C0, 0x35ABA8).
            ghost_run_ = ghost_best_ ? lap_run(*ghost_best_) : LapRun{}, ghost_at_ = 0;
            ghost_now_.reset(), ghost_prev_.reset(); // (no frame between two laps' places)
            ghost_counter_at_start_ = c.counter, ghost_v0_ = world_->cars()[0].course_v;
            if (ghost_run_) LOG_INFO("Drive: the ghost's lap of %lld ms starts", (long long)ghost_best_->ms);
        } else if (ghost_run_ && !hold) {
            if (ghost_at_ < ghost_best_->frames.size()) {
                ghost_best_->step(*ghost_run_.car, ghost_run_.planner.get(), ghost_at_++);
            } else {
                const race::CarState& g = ghost_run_.car->cars()[0];
                LOG_INFO("Drive: the ghost's lap over at (%.3f, %.3f, %.3f), %.2f km/h", double(g.position.x), double(g.position.y), double(g.position.z), double(g.speed) * 3.6);
                ghost_run_ = {}; // (its lap over: gone until the next crossing)
            }
        }
        show_ghost(ghost_car() ? std::optional<race::CarState>(*ghost_car()) : std::nullopt);
    }
    // The ghost's lap as the program saves it (Serialize::GhostData through the race's virtuals 60 .. 62, RaceSolitaire's 61:
    // the race's header with one entry, +0x958 1; then the best lap's recorder: its header of 0x14F4 bytes, the moment it
    // starts from, 0x35AB08, and its records). The race keeps two: the best lap's (RaceSolitaire::vf72 with 0x100, 0x3EA8C8:
    // +0xE48C, RaceFreeRun's +0xE84C) and a loaded file's (vf72 with 1, 0x3EA908: +0xE66C / +0xEA2C, where vf64 loads); ❓ which
    // of them the save writes is not read (here the ghost's lap). Online license runs have the countdown and the
    // whole test in a version-5 stream. A lap starting with a recorder uses the version-4 header.
    Bytes ghost_recording() const {
        if (!ghost_best_ || !ghost_best_->seed || !disc_ || !db_) return {};
        if (!ghost_best_->license_run.empty()) return ghost_best_->license_run;
        race::RecordingSetup rs;
        const db::Labels *races = db_->labels("RACE"), *courses = db_->labels("COURSE");
        std::optional<u32> event;
        for (const std::string& l : db::race_labels(setup_.race, disc_->info().region))
            if (!event && races) event = races->id(l);
        const std::optional<u32> course = courses ? courses->id(setup_.course) : std::nullopt;
        if (event && races) rs.event = u64(races->table_id) << 32 | *event;
        if (course && courses) rs.course = u64(courses->table_id) << 32 | *course;
        rs.race_class = is_license(setup_.sequence) ? "RaceLicense" : "RaceFreeRun";
        rs.laps = setup_.laps, rs.time_ms = ghost_best_->ms, rs.best_ms = ghost_best_->ms;
        rs.playlist = setup_.playlist_bytes;
        std::vector<sim::Entry> entries = world_->session_entries();
        entries.resize(1);
        entries[0].equipment.bytes[0x18] = u8(world_->setup().entries[0].paint);
        std::vector<replay::PadRecord> records;
        for (const race::PadRecord& f : ghost_best_->frames) records.push_back(replay::PadRecord{f.bytes});
        replay::Demonstration d = race::make_recording(rs, entries, records);
        // The recorder's header: +0x02 the units, +0x03 their remainder, +0x0C the share, +0x10 the lap's time, +0x54 the car's
        // record (0x10A0 bytes), +0x10F4 its body's contacts (❓ not kept: none).
        Bytes h(0x14F4, 0);
        h[2] = ghost_best_->moment.units, h[3] = ghost_best_->moment.remainder;
        std::memcpy(&h[0xC], &ghost_best_->moment.share, 4);
        const u32 ms = u32(ghost_best_->ms);
        std::memcpy(&h[0x10], &ms, 4);
        std::copy_n(ghost_best_->record.begin(), std::min<size_t>(ghost_best_->record.size(), 0x10A0), h.begin() + 0x54);
        d.streams[0].state = std::move(h);
        return d.encode(sim::Program::load(*disc_));
    }
    // A best lap's GhostData loaded (Load Best Lap Replay, 0x11CEF8; RaceBase::vf63 0x3894C0, RaceSolitaire::vf64 0x3EAE40):
    // the ghost's car put at its recorder's moment (as RaceWorld::resume puts a recorded free run's), its records the lap.
    // The file's entry is the ghost's (its own car: its settings, gearbox and aids), here for a free run's lap; a license test's is run
    // with the player's own car, the test's.
    bool load_ghost(const replay::Demonstration& d) {
        std::shared_ptr<GhostLap> lap = ghost_from(d);
        if (!lap) return false;
        // A loaded full license run is an opponent. Only the player's graded run sets the HUD best.
        if (lap->license_run.empty()) best_run_.load(lap->ms, lap->sections);
        ghost_best_ = std::move(lap);
        return true;
    }
    // A GhostData file's lap: its car put at the recorder's moment, its records the lap.
    std::shared_ptr<GhostLap> ghost_from(const replay::Demonstration& d) const {
        if (d.streams.size() != 1 || d.streams[0].frames.empty() || d.time_ms <= 0 || !world_->session()) return nullptr;
        if (d.streams[0].state.empty() && is_license(setup_.sequence) && disc_ && db_)
            return race::recorded_license_lap(*disc_, *db_, setup_.race, setup_.course, world_->session()->equipment(0), d);
        const std::optional<replay::RecorderState> st = replay::recorder_state(d.streams[0]);
        if (!st) return nullptr;
        const bool from_line = d.race_class == "RaceFreeRun";
        std::unique_ptr<sim::Session> seed;
        if (from_line && disc_ && db_) try {
                seed = race::recorded_lap_car(*disc_, *db_, d);
            } catch (const std::exception& e) {
                LOG_WARN("Drive: the lap's own car: %s", e.what());
            }
        if (!seed) {
            if (!(seed = world_->session()->solo(0))) return nullptr;
            sim::Record r = seed->whole_record(0);
            sim::load_car_record(r, st->car);
            seed->load_moment(0, r.car, r.x);
        }
        auto lap = std::make_shared<GhostLap>();
        lap->from_line = from_line;
        lap->seed = std::move(seed), lap->ms = d.time_ms, lap->moment = *st, lap->record = std::move(lap->moment.car);
        lap->moment.car = {}, lap->moment.body = {}; // (the record kept apart)
        for (const replay::PadRecord& f : d.streams[0].frames) lap->frames.push_back(race::PadRecord{f.bytes});
        return lap;
    }

    // A film's frames as the race's replay (its development): the cars' states of each frame, the first shown.
    void play_film(const photo::film::Film& f) {
        history_.clear(), pit_history_.clear(), rerun_ = false;
        for (const photo::film::Frame& fr : f.frames) {
            std::vector<race::CarState> cars(world_->car_count());
            for (size_t i = 0; i < cars.size() && i < fr.cars.size(); ++i) cars[i] = photo::film::state_of(fr.cars[i].params);
            history_.push_back(std::move(cars));
        }
        // The figures as the film holds them (its first frame's), in place of their postures.
        if (!f.frames.empty())
            for (size_t i = 0; i < world_->car_count() && i < f.frames[0].cars.size(); ++i) {
                const photo::film::CarFrame& c = f.frames[0].cars[i];
                const race::CarState st = photo::film::state_of(c.params);
                for (size_t seat = 0; seat < 2; ++seat) {
                    const std::optional<Bytes>& b = seat ? c.navigator : c.driver;
                    const std::optional<race::posture::Skeleton> base = world_->driver_skeleton(i, seat);
                    if (!b || !base) continue;
                    if (const auto sk = photo::film::figure_of(*b, c.params.ground_at, st.right, st.up, st.forward, *base)) world_->set_driver_skeleton(i, seat, *sk);
                }
            }
        // The sparks and leaves as the film keeps them (its last frame's).
        world_->restore_particles(f.frames.empty() ? std::nullopt : f.frames.back().particles);
        shown_past_.clear();
        replaying_ = !history_.empty(), replay_done_ = false, replay_at_ = 0, rerun_ = false; // (a film: its frames' states alone)
        prev_cars_.clear();
    }
    // ---- The Analyzer's tracks (the project logger, menu/logger.h): Track A the best lap's recorder (the race's vf72(0x100),
    // 0x3EA8C8: the ghost's lap here), Track B the lap loaded into the other (vf72(1), 0x3EA908). The analysis runs a
    // track's lap again: its car put at the lap's moment, stepped by its records, each picture's distance along the course
    // (its distance in the lap and the laps before it, 0x11E450), speed, throttle, brake and gear.
    const GhostLap* logger_lap(int t) const { return t == 0 ? ghost_best_.get() : logger_b_.get(); }
    // The first Retry after a resume needs a fresh start grid. The visit's best run, loaded
    // opponent and Analyzer laps belong to the visit even when that replaces the racing world.
    struct VisitLaps {
        race::BestRunRecord best;
        std::shared_ptr<const GhostLap> ghost, logger_b;
        bool enabled, shown;
    };
    VisitLaps visit_laps() const { return {best_run_, ghost_best_, logger_b_, ghost_option_, ghost_shown_}; }
    void set_visit_laps(VisitLaps v) {
        best_run_ = std::move(v.best);
        ghost_best_ = std::move(v.ghost), logger_b_ = std::move(v.logger_b);
        ghost_option_ = v.enabled, ghost_shown_ = v.shown;
    }
    // After a file loaded into Track A (whose car the race's entry 0 took, 0x3EB040): the entry put back and the race's
    // recorders emptied (0x3EB0D0): no best lap, no ghost, no loaded lap.
    void forget_laps() { ghost_best_.reset(), logger_b_.reset(), ghost_run_ = {}, best_run_.clear_all(); }
    bool load_logger_track(const replay::Demonstration& d, int t) {
        std::shared_ptr<GhostLap> lap = ghost_from(d);
        if (!lap) return false;
        if (t == 0) best_run_.load(lap->ms, lap->sections), ghost_best_ = std::move(lap);
        else logger_b_ = std::move(lap);
        return true;
    }
    std::optional<menu::LoggerLap> logger_run(int t) const {
        const std::shared_ptr<const GhostLap> lap = t == 0 ? ghost_best_ : logger_b_;
        if (!lap || !lap->seed) return std::nullopt;
        auto run = std::make_shared<LapRun>(lap_run(*lap));
        if (!*run) return std::nullopt;
        const float length = world_->lap_length();
        struct State {
            size_t at = 0;
            float base = 0, last = 0;
            bool first = true;
        };
        auto st = std::make_shared<State>();
        menu::LoggerLap out;
        out.frames = lap->frames.size();
        out.next = [lap, run, st, length](menu::LoggerPicture& p) {
            if (st->at >= lap->frames.size()) return false;
            lap->step(*run->car, run->planner.get(), st->at++);
            const race::CarState& c = run->car->cars()[0];
            // (the laps before it: the distance goes on past the line)
            if (!st->first && length > 0) {
                if (c.course_v < st->last - length * 0.5f) st->base += length;
                else if (c.course_v > st->last + length * 0.5f) st->base -= length;
            }
            st->first = false, st->last = c.course_v;
            p.distance = st->base + c.course_v, p.speed = c.speed, p.throttle = c.throttle, p.brake = c.brake, p.gear = c.gear;
            p.x = c.position.x, p.z = c.position.z;
            return true;
        };
        return out;
    }
    // A license run graded (report_result): its run becomes the ghost when faster than the ghost's.
    // Its time is the visit's best when faster, whether or not its lap was recorded (the Ghost setting off, a run driven
    // without a controller's record).
    void ghost_run_graded(s64 ms) {
        if (ghost_on_ && ghost_run_done_) keep_ghost(ms);
        note_best(ms);
    }
    void note_best(s64 ms) {
        if (ms > 0 && (best_run_.total_ms <= 0 || ms < best_run_.total_ms)) best_run_.total_ms = ms;
    }

    // The replay's states up to the step after the one shown, run from the record (the world a step ahead), those before the
    // step shown let go.
    void extend_replay() {
        while (rerun_ && rerun_more_ && history_.size() < replay_at_ + 2) {
            if (!world_->play_step()) {
                rerun_more_ = false;
                break;
            }
            history_.push_back(std::vector<race::CarState>(world_->cars().begin(), world_->cars().end()));
            record_pits();
        }
        if (rerun_) history_.keep_from(replay_at_ > 0 ? replay_at_ - 1 : 0), pit_history_.keep_from(replay_at_ > 0 ? replay_at_ - 1 : 0);
    }
    // `check=1`: the record played through unseen first, every step's cars' places against the run's, with a log line.
    void check_replay(const WorldRecord& r) {
        const size_t kept = world_->checked_steps();
        world_->play_record(r);
        world_->play_to_end();
        const RaceWorld::StepCheck& c = world_->step_check();
        if (c.apart_step)
            LOG_WARN("Drive: replay check: apart at step %zu of %zu (car %zu, %.6f m)", c.apart_step, kept, c.car, double(c.metres));
        else if (c.compared != kept || c.compared != r.steps)
            LOG_WARN("Drive: replay check: %zu of the run's %zu steps compared (the record's %u), all equal", c.compared, kept, r.steps);
        else
            LOG_INFO("Drive: replay check: every car's place equal in every bit at every one of %zu steps", c.compared);
    }
    // The photo pause over a replay: the step after the one shown run as well (a race run again from its record runs it only
    // as the replay goes on), for the photo's cars between the two, L1 + Cross's camera carried with the car, a film's second frame.
    void photo_next_step() {
        if (replaying_) extend_replay();
    }
    // A video export's render (ours): the race `t` steps from the step shown (-1 .. 0: the cars and the camera between the last
    // two steps, as a frame between them is drawn), through `lens`.
    // Where the camera asks for the replay's depth of field (as ReplayEffects::apply draws it: the setting on and the shot's
    // wish), the render goes through the point (`lens_x`, `lens_y`) of the unit disc of its aperture, as GT3 Revisited's export
    // does: the camera's own lens (24 mm, its f-number; the shared engine's dof_layers rule) as a real one, its aperture scaled to
    // the blur the post pass gives (race::replay_dof_aperture_radius), the plane at the camera's focus (no nearer than Env0's) kept
    // in place by the projection's shear (race::photo_lens).
    void render_export(Ui& ui, const SDL_FRect& rect, float t, const RaceWorld::Lens& lens, float lens_x, float lens_y) {
        const float keep = blend_;
        blend_ = std::clamp(1.0f + t, 0.0f, 1.0f);
        export_lens_ = ExportLens{lens, lens_x, lens_y};
        render(ui, rect, false);
        export_lens_.reset();
        world_->set_lens(std::nullopt);
        blend_ = keep;
    }
    // A video export's start (ours): the replay again from its first step.
    void restart_replay() {
        replaying_ = false;
        start_replay();
    }
    // `page`: behind a license test's page (stand), again from its start when it ends, not heard (🔎 the original's page is
    // quiet next to its menus' music; whether the replay's own sound plays under it is not read).
    void start_replay(bool page = false) {
        if (replaying_ && !page_replay_) return;
        // The run's race built again from its record and run a step ahead of the step shown (extend_replay).
        record_ = run_record();
        if (record_ && setup_.check_replay) check_replay(*record_);
        if (!rerun_from_start()) return;
        replaying_ = true, replay_done_ = false, page_replay_ = page, replay_sounded_ = false;
        gt3r::flight_recorder::record("replay", "start %s / %s (%zu steps)", setup_.course.c_str(), world_->car_label(0).c_str(), history_.size());
        begin_view();
        if (audio::RaceSound* sound = world_->sound()) {
            if (page) world_->quiet();
            else sound->replay();
        }
        begin_replay_count();
        keep_keyframe(); // (its first step)
    }
    // The replay from its first step: its race built again from the record (or a race not recorded: its states), the ghost and
    // driving line off. False when there is nothing to play.
    bool rerun_from_start() {
        forget_keyframes(); // (the race built again: the keyframes were another's)
        if (record_) {
            world_->play_record(*record_);
            world_->begin_animations(float(flow_.hold_total()) / float(steps_a_second()));
            history_.clear(), pit_history_.clear();
            rerun_ = rerun_more_ = true, replay_at_ = 0, shown_past_.clear();
            extend_replay();
            if (history_.empty()) {
                rerun_ = false;
                return false;
            }
        } else {
            // (a race not recorded: its states)
            if (history_.empty()) return false;
            rerun_ = false;
            world_->begin_animations(float(flow_.hold_total()) / float(steps_a_second())), world_->animate_on(1, history_[0]);
        }
        show_ghost(std::nullopt);
        start_driving_line(false);
        world_->set_license_scene_shown(false);
        return true;
    }
    // What a replay counts and shows from its first step: the race's count again over the recorded states (the display's
    // place, laps and times), its lap and section lines from that count (the gaps to the first car through each line counted
    // anew), the cameras and effects.
    void begin_replay_count() {
        const sim::StepRate::Scope at_rate(world_->step_rate());
        menu_scene_ = false; // (asked for from the race's menus: the scene behind them ends)
        prev_cars_.clear();
        replay_at_ = 0, shown_past_.clear(); // (the replay's first picture: the run's first step)
        split_prev_.clear(), split_first_.clear(), split_through_.clear(), lap_first_.clear(), laps_seen_.clear(), lap_through_.clear();
        session_best_.reset(), crossed_.clear();
        line_waits_ = false, event_steps_ = split_steps_ = lead_gap_steps_ = gap_line_steps_ = -1, license_line_ms_ = -1, machine_line_.clear();
        event_gap_ms_ = 0, event_gap_car_ = -1, event_to_best_ = split_to_best_ = false;
        reset_overlays_ = true;
        overlay_sounds_.clear();
        replay_flow_.begin(flow_setup(history_[0]), history_[0]);
        step_replay_lines(replay_flow_.step(history_[0]));
        apply_event(replay_flow_, history_[0], true);
        sample_overlay();
        camera_.reset(history_[0][0]);
        replay_camera_.reset();
        pit_shows_ = PitView::None, pit_cut_ = 0;
        clear_dissolve();
        world_->clear_effects();
        begin_start_camera(true);
        heard_vel_.reset();
    }

    // ---- Replay scrubbing (the engine's race/replay_scrub.h): a seek runs the replay's own steps, unheard, on from the step
    // shown, or from its first step when it goes back (the race run again from its record: every step as the replay plays it).
    bool scrub_possible() const { return replaying_ && !page_replay_ && !replay_done_ && (rerun_ ? record_ != nullptr : history_.size() > 1); }
    u32 replay_step() const { return u32(replay_at_); }
    // The replay's last step (the index of its last picture).
    u32 replay_last_step() const {
        if (rerun_) return record_ && record_->steps > 0 ? record_->steps - 1 : 0;
        return history_.empty() ? 0 : u32(history_.size() - 1);
    }
    // The replay again from its first step, as it began (the views chosen kept, nothing heard).
    void seek_restart() {
        mod_camera_cut_ = true;
        if (!rerun_from_start()) return;
        begin_replay_count();
        keep_keyframe();
    }
    // One step of the replay, unheard. False at its end.
    bool seek_step() {
        const size_t before = replay_at_;
        mod_camera_cut_ = true; // (a camera mod's view starts again where the seek lands)
        seeking_ = true;
        step({}, false);
        seeking_ = false;
        clear_dissolve(); // no picture of a cut passed over in a seek to dissolve from
        replay_done_ = false; // (the end is the scrubbing's to show)
        return replay_at_ > before;
    }
    // ---- Replay keyframes (the engine's race/replay_scrub.h KeyframeStore): a replay run again from its record keeps its whole state
    // every so often as it plays or seeks, the race's (RaceWorld::save_state) and the replay's own as one of its steps changes it (the
    // replay's place and states, its count of laps, places and times, the display's lines, the gear shown, the cameras, the music's
    // clock). A seek back puts back the latest kept at or before its step and steps on from there, every step as the replay plays it.
    // Not kept: the viewer's choices (the view, the car followed, the music on or off) and the photo mode's past.
    struct ReplayState;
    struct ReplayKeyframe {
        const sim::Session* session = nullptr; // (the race the world's state belongs to: a restart builds another)
        std::shared_ptr<const RaceWorld::Saved> world;
        std::shared_ptr<const ReplayState> screen;
    };
    // Keyframes are kept for a replay run again from its record (not behind a license test's page).
    void set_keyframes_disabled(bool off) {
        keyframes_disabled_ = off;
        if (off) forget_keyframes();
    }
    bool keeps_keyframes() const { return replaying_ && rerun_ && !page_replay_ && !keyframes_disabled_; }
    void capture_keyframe();
    bool restore_keyframe(const ReplayKeyframe& k);
    void forget_keyframes() { keyframes_.reset(kKeyframeStride, kKeyframeEntries, kKeyframeBytes); }
    // The keyframes a seek puts back (the engine's KeyframeSeekHost over them; capture_keyframe and restore_keyframe its save and
    // restore).
    gt3r::race::KeyframeStore<ReplayKeyframe>& keyframes() { return keyframes_; }
    // A seek in flight: the picture shown before it held (frozen at `freeze`, the first frame it runs over) until it lands.
    void hold_picture(bool held, bool freeze) { picture_held_ = held, picture_freeze_ = held && (picture_freeze_ || freeze); }
    // The device test's section (Setup::section): after each of its steps, the race as its section starts (after the lead-in) kept
    // once; then put back each time the section is over. The steps since the skipped ones are its place.
    void note_section_step();
    void back_to_section_start();
    int section_place() const { return section_place_; }
    // A replay's step: a keyframe kept when one is due.
    void keep_keyframe() {
        if (keeps_keyframes() && keyframes_.should_capture(replay_step())) capture_keyframe();
    }
    // What the replay counts and shows of its laps now: each car's laps done and its lap times, the place, the display's lines.
    u64 replay_count_hash() const {
        u64 h = 1469598103934665603ull;
        auto mix = [&](const void* p, size_t n) {
            const unsigned char* b = static_cast<const unsigned char*>(p);
            for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ull;
        };
        for (size_t i = 0; i < replay_flow_.car_count(); ++i) {
            const auto& c = replay_flow_.car(i);
            mix(&c.laps_done, sizeof c.laps_done);
            mix(&c.last_lap_ms, sizeof c.last_lap_ms);
            mix(&c.best_lap_ms, sizeof c.best_lap_ms);
            const int place = replay_flow_.place(i);
            mix(&place, sizeof place);
        }
        mix(&event_steps_, sizeof event_steps_), mix(&split_steps_, sizeof split_steps_);
        if (event_steps_ >= 0) mix(&event_lap_, sizeof event_lap_); // (shown only with its event)
        mix(&event_gap_ms_, sizeof event_gap_ms_), mix(&event_gap_car_, sizeof event_gap_car_);
        return h;
    }
    int replay_laps_done(size_t car) const { return car < replay_flow_.car_count() ? replay_flow_.car(car).laps_done : 0; }
    // The cars shown now, field by field. The padding of a copied CarState can differ after a seek on Android.
    u64 shown_hash() const {
        u64 h = 1469598103934665603ull;
        const auto field = [&](const auto& value) {
            const auto* b = reinterpret_cast<const unsigned char*>(&value);
            for (size_t i = 0; i < sizeof value; ++i) h = (h ^ b[i]) * 1099511628211ull;
        };
        const auto mix = [&](const auto&... values) { (field(values), ...); };
        for (const race::CarState& c : shown()) {
            mix(c.position, c.right, c.up, c.forward, c.velocity, c.speed, c.engine_rpm, c.gear, c.clutch_closed,
                c.throttle, c.brake, c.steer, c.brake_lamps, c.reverse_lamps);
            for (const race::WheelState& w : c.wheels)
                mix(w.center, w.steer, w.spin, w.spin_rate, w.travel, w.slip, w.slip_angle, w.slip_ratio, w.slip_speed,
                    w.brake_heat, w.on_ground, w.ground, w.ground_given, w.surface, w.material, w.smoke);
            mix(c.flaps, c.speed_parts, c.course_v, c.lap, c.contact, c.contact_kind, c.contact_car, c.wall_hit, c.car_hit,
                c.landed, c.body_placed, c.ground_drop, c.jolt, c.jolt_forward, c.jolt_side, c.nod_given, c.nod,
                c.follow_given, c.follow_heading, c.follow_pitch, c.accel_side, c.accel_up, c.rolling);
        }
        return h;
    }
    // A replay's lap and section lines (✔ the original's replay in Display: "T2 0'53.364" with "+ 0'05.058" under it), as the race's.
    void step_replay_lines(const race::RaceFlow::Events& ev) {
        step_lap_gaps(replay_flow_);
        if (ev.lap_done(display_car())) event_steps_ = 0, event_lap_ = replay_flow_.car(display_car()).laps_done, split_steps_ = -1;
        step_splits(replay_flow_, history_[replay_at_]);
        step_event_line();
        if (lead_gap_steps_ >= 0) ++lead_gap_steps_;
        if (gap_line_steps_ >= 0) ++gap_line_steps_;
    }
    // A run watched with a replay's controls (the program's play modes 2 and 3).
    bool viewing() const { return replaying_ || demonstrating(); }
    // One of the car's own views (not a chase view, not the TV camera), outside replays.
    bool car_view() const {
        if (const gt3r::race::CustomCamera* c = custom(); c && !viewing()) return c->incar_hud; // (the camera's own HUD layout)
        return !viewing() && !race::DriveCamera::chase(mount_) && mount_ != kTvView && !race::DriveCamera::custom(mount_);
    }
    // The player's own cameras follow the built-in views in the order saved in Settings. Keep the selected ID across
    // edits and moves. A deleted or disabled camera also has to come out of the views saved for after B-spec and results.
    void load_custom_cameras(const gt3r::IniDocument& config) {
        customs_ = gt3r::race::load_custom_cameras(config);
        std::erase_if(customs_, [](const gt3r::race::CustomCamera& c) { return !c.enabled; });
        const auto keep_enabled = [this](int& view) {
            if (race::DriveCamera::custom(view) && !custom(view)) view = race::DriveCamera::kInCar;
        };
        keep_enabled(mount_);
        if (own_view_) keep_enabled(*own_view_);
        if (before_tv_) keep_enabled(*before_tv_);
    }
    // The editor previews just the camera being edited, even when it is disabled.
    void set_editor_camera(const gt3r::race::CustomCamera& c) {
        customs_ = {c};
        mount_ = race::DriveCamera::kCustom + c.id;
    }
    const gt3r::race::CustomCamera* custom(int view) const {
        return race::DriveCamera::custom(view) ? gt3r::race::find_custom_camera(customs_, view - race::DriveCamera::kCustom) : nullptr;
    }
    const gt3r::race::CustomCamera* custom() const { return custom(mount_); }
    // The view's name as a menu shows it.
    std::string view_name() const {
        using race::DriveCamera;
        if (const gt3r::race::CustomCamera* c = custom()) return c->name;
        switch (mount_) {
        case DriveCamera::kInCar: return "in-car";
        case DriveCamera::kInCarNoMirror: return "in-car (no mirror)";
        case DriveCamera::kBumper: return "bumper";
        case DriveCamera::kChase: return "chase";
        case DriveCamera::kFarChase: return "chase (far)";
        case DriveCamera::kHighChase: return "chase (high)";
        case DriveCamera::kRoof: return "roof";
        default: return "replay (TV)";
        }
    }
    void set_replay_style(race::ReplayStyle s) { replay_style_ = s; }
    void set_replay_display(bool on) { replay_display_ = on; }
    // A video export's replay camera (ours): Dive (true) or the normal replay's (false, the display as the options have it), over
    // the options' replay mode while it records; nullopt the options'.
    void set_export_dive(std::optional<bool> dive) { export_dive_ = dive; }
    // Dive can be played: not Prologue's (its program has no Dive), its tables read from the disc's program.
    bool dive_available() {
        if (db_ && db_->prologue()) return false;
        if (!dive_tried_) dive_tried_ = true, dive_loaded_ = world_->load_dive(dive_);
        return dive_loaded_;
    }
    const race::ReplayView& view() const { return view_; }
    void begin_view() {
        manual_camera_ = false;
        race::ReplayStyle style = replay_style_;
        if (export_dive_ && *export_dive_) style = race::ReplayStyle::Dive;
        else if (export_dive_ && style == race::ReplayStyle::Dive) style = replay_display_ ? race::ReplayStyle::Display : race::ReplayStyle::Plain;
        if (db_ && db_->prologue()) view_.begin_prologue();
        else view_.begin(style);
        replay_focus_ = 0, view_pad_ = {}, mode_time_ = -1, music_off_ = false, view_time_ = 0, name_time_ = -1;
        if (view_.style() == race::ReplayStyle::Dive) begin_dive();
        replay_camera_.set_zoom(1);
        quiet_narration();
    }
    // A free run's START in its replay or its Demonstration (RaceFreeRun::vf79 0x3BA740: the race's modes 2 to 4, with the option
    // Narration on): the narration on where the disc has clips (0x3BA938), the music on again if it was off (vf128, vf129), and
    // the plate saying which (RaceFreeRun::vf130 0x3BAA58: "Narration" while a clip plays, else "BGM ON"). ✔ Gran Turismo mode's
    // Practice replay at Tsukuba shows "BGM ON" by itself; a race's replay shows the plate only for the keys.
    void free_run_start() {
        if (!viewing() || menu_scene_ || page_replay_ || !free_run(setup_.sequence) || !narration_option_) return;
        if (narrates()) narration_on();
        music_on();
        mode_word_ = narrating_ ? "ReplayModeNarration" : "ReplayModeBGMOn", mode_time_ = 0;
    }

    // The car narrations (sound.md "The car narrations"): a disc with clips plays car 0's description over the time trial's and
    // the free run's replays and their Demonstration (RaceFreeRun's modes 2 .. 4). The option Narration on turns it on at the
    // run's START (vf79 0x3BA740, free_run_start); Circle goes round the music and the narration (vf129 0x3BA7F8); while the clip plays the
    // race's sound is down to 0.2 (vf7 0x3BA6A0).
    void set_narration_option(bool on) { narration_option_ = on; }
    void set_monitor(race::MonitorLens lens) { setup_.monitor = lens; }
    // The game's sound options as they are now (the volumes and the output: the Options page can be reached from the pre-race
    // page, after the race was built), for the run or the replay about to start.
    void set_sound_options(const std::map<std::string, menu::OptionValue>& options) {
        if (audio::RaceSound* s = world_->sound()) s->set_options(audio::race_sound_options(options));
    }
    audio::Narration* narration() const {
        audio::AppSound* sound = app_ ? app_->sound() : nullptr;
        return sound ? &sound->narration() : nullptr;
    }
    bool narrates() const {
        const std::string& q = setup_.sequence;
        if (!viewing() || demo_run_ || gt3_road_ || menu_scene_ || !db_ || (q != "time_trial" && q != "freerun")) return false;
        audio::Narration* n = narration();
        return n && n->available();
    }
    // The narration on: car 0's clip from its start the first time, else on from where it was held.
    void narration_on() {
        audio::Narration* n = narration();
        if (!n) return;
        if (n->paused()) n->resume();
        else if (const u32 clip = db_->description_id(world_->car_label(0)); n->clip() == 0 && !n->start(clip)) {
            LOG_INFO("Drive: no narration for %s (description %u)", world_->car_label(0).c_str(), clip);
            return;
        } else if (n->clip() == clip) LOG_INFO("Drive: the narration of %s (clip %u)", world_->car_label(0).c_str(), clip);
        narrating_ = true;
        music_on();
    }
    // The music on again if it was off.
    void music_on() {
        if (!music_off_) return;
        music_off_ = false;
        if (audio::RaceSound* sound = world_->sound()) sound->set_music_on(true);
    }
    void quiet_narration() {
        if (audio::Narration* n = narration(); n && n->clip() != 0) n->stop();
        narrating_ = false;
        if (audio::RaceSound* sound = world_->sound()) sound->set_free_run_duck(false);
    }
    void step_narration() {
        if (!narrates()) {
            if (narrating_ || (narration() && narration()->clip() != 0)) quiet_narration();
            return;
        }
        audio::Narration* n = narration();
        if (audio::RaceSound* sound = world_->sound()) sound->set_free_run_duck(narrating_ && n && n->playing());
    }
    // The pad's keys for the next step (the ones that go down are kept until it).
    void view_input(const race::ReplayPad& pad) {
        race::ReplayPad& q = view_pad_;
        q.up |= pad.up, q.down |= pad.down, q.cross |= pad.cross, q.square |= pad.square, q.circle |= pad.circle;
        q.l1 |= pad.l1, q.r1 |= pad.r1, q.l2 |= pad.l2, q.r2 |= pad.r2, q.l3 |= pad.l3;
        q.left_held = pad.left_held, q.right_held = pad.right_held, q.triangle_held = pad.triangle_held;
    }
    void step_view(std::span<const race::CarState> cars) {
        view_time_ += step_length() / float(view_.speed());
        if (mode_time_ >= 0) mode_time_ += step_length() / float(view_.speed());
        if (name_time_ >= 0) name_time_ += step_length() / float(view_.speed());
        const race::ReplayView::Events e = view_.step(view_pad_);
        view_pad_ = {false, false, false, false, false, false, false, false, false, false, view_pad_.left_held, view_pad_.right_held, view_pad_.triangle_held};
        auto say = [&](const char* word) { mode_word_ = word, mode_time_ = 0; };
        if (e.style) say(view_.style() == race::ReplayStyle::Display ? "ReplayModeNormalDisplay" : view_.style() == race::ReplayStyle::Dive ? "ReplayModeDive" : "ReplayModeNormal");
        if (e.speed) say(view_.fast() ? "ReplayModeAccelerate" : "ReplayModeNormalSpeed");
        if (e.music && narrates()) {
            // With the music off, Circle turns it on; else the narration off turns it on, and the narration on is held and the
            // music turned off.
            if (music_off_) {
                music_on();
                say("ReplayModeBGMOn");
            } else if (!narrating_) {
                narration_on();
                if (narrating_) say("ReplayModeNarration");
            } else {
                if (audio::Narration* n = narration()) n->pause();
                narrating_ = false, music_off_ = true;
                if (audio::RaceSound* sound = world_->sound()) sound->set_music_on(false);
                say("ReplayModeBGMOff");
            }
        } else if (e.music) {
            music_off_ = !music_off_;
            if (audio::RaceSound* sound = world_->sound()) sound->set_music_on(!music_off_);
            say(music_off_ ? "ReplayModeBGMOff" : "ReplayModeBGMOn");
        }
        if (e.select_car || e.view || e.style || e.director) manual_camera_ = true;
        if (e.select_car != 0) select_replay_car(cars, e.select_car);
        replay_camera_.set_zoom(view_.zoom());
        if (e.view || e.style) view_cut_ = true;
        if (e.style || (e.view && !view_.ride_on())) replay_camera_.reset();
        step_music();
        dive_asked_ = e.director || (e.style && view_.style() == race::ReplayStyle::Dive);
        if (e.style && view_.style() == race::ReplayStyle::Dive) begin_dive();
    }
    // The music's caption shows (a replay, from 7.2 s to 17.6).
    static constexpr float kCaptionStart = 7.2f, kCaptionEnd = 17.6f;
    bool caption_up() const { return replay_shown() && view_time_ > kCaptionStart && view_time_ < kCaptionEnd; }
    // A replay, or a recorded race of the disc's run again in its place (the Replay Theater's, the title's: the program's
    // load_replay plays them as replays, the music's caption with them), or a race run in mode 4 (an event's Preview, the time
    // trial's Demonstration: ✔ the original's Preview shows the caption).
    bool replay_shown() const { return replaying_ || live_demo_ || (demo_run_ && setup_.demo_run); }
    bool diving() const { return viewing() && view_.style() == race::ReplayStyle::Dive && dive_loaded_ && !start_camera_.active(); }
    void begin_dive() {
        if (!dive_tried_) dive_tried_ = true, dive_loaded_ = world_->load_dive(dive_);
        dive_.reset(u32(SDL_GetTicksNS() >> 10) | 1, focus());
        dive_clock_.reset();
        dive_asked_ = true;
        music_on(); // (Dive's cuts need the music: 0x33C610)
    }
    // Where the piece of music is, by its own steps since it began (its markers: Dive's cuts).
    void step_music() {
        const audio::RaceSound* sound = world_->sound();
        const std::string playing = sound ? sound->report().music : std::string();
        if (playing != markers_for_) markers_for_ = playing, markers_ = world_->music_markers(playing), music_time_ = music_before_ = 0;
        music_before_ = music_time_;
        if (!music_off_) music_time_ += step_length() / float(view_.speed());
        if (markers_.length > 0 && music_time_ >= markers_.length) music_time_ -= markers_.length;
    }
    void step_race_camera(std::span<const race::CarState> cars, bool course) {
        // Dive can pick a different car this step. Its pit scene, on-board camera and gear all follow that car.
        if (diving()) step_dive(cars);
        else {
            if (course) step_tv(cars[focus()], focus());
            step_pit_view(focus());
        }
        camera_.step(cars[focus()], step_length());
        step_gear(cars[focus()]);
    }
    void step_dive(std::span<const race::CarState> cars) {
        const bool beat = dive_clock_.step(markers_.next(music_time_), markers_.passed(music_before_, music_time_));
        race::ViewPose p;
        race::DiveDirector::World w = world_->dive_world(cars, replay_script_);
        int cut = 0;
        if (pit_views()) w.pit_view = [this, &cut](size_t car) { return pit_view(car, cut); };
        if (replaying_)
            w.ahead = [this](size_t car, float seconds) -> std::optional<RVec> {
                const size_t at = replay_at_ + size_t(std::max(seconds, 0.0f) * float(steps_a_second()));
                if (at >= history_.size() || car >= history_[at].size()) return std::nullopt;
                return RVec{history_[at][car].position.x, history_[at][car].position.y, history_[at][car].position.z};
            };
        tv_valid_ = dive_.step(w, beat || dive_asked_, dive_clock_.length(), p);
        dive_asked_ = false;
        if (tv_valid_) {
            // (kept as the program's angle, as the replay cameras' shots are)
            p.fov = 2 * std::atan(std::tan(p.fov * 0.5f) * (293.1175f / 426.6667f));
            tv_pose_ = p;
        }
        if (dive_.is_cut()) {
            view_cut_ = true;
            // (✔ the original's Dive: no car name as its cuts go to another car.)
            if (dive_.car() != replay_focus_) replay_focus_ = dive_.car(), camera_.reset(cars[replay_focus_]), camera_prev_ = camera_;
        }
        // Dive cuts straight to the pit's shots. A change of clip within the same stop is a cut too.
        if (dive_.pit_view() == PitView::Stop && cut != pit_cut_) view_cut_ = true;
        pit_shows_ = dive_.pit_view(), pit_cut_ = cut;
        step_dissolve();
    }
    // Up / Down: the car ahead or behind in the race's order (0x3FD5A8), the shot chosen anew.
    void select_replay_car(std::span<const race::CarState> cars, int dir) {
        if (cars.size() < 2) return;
        const float lap = world_->lap_length();
        std::vector<size_t> order(cars.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return float(cars[a].lap) * lap + cars[a].course_v > float(cars[b].lap) * lap + cars[b].course_v; });
        size_t at = 0;
        for (size_t k = 0; k < order.size(); ++k)
            if (order[k] == focus()) at = k;
        follow_replay_car(cars, order[(at + order.size() + size_t(dir > 0 ? 1 : order.size() - 1)) % order.size()]);
    }
    void follow_replay_car(std::span<const race::CarState> cars, size_t index) {
        replay_focus_ = index;
        line_waits_ = false, event_steps_ = split_steps_ = lead_gap_steps_ = gap_line_steps_ = -1; // (the display set up for another car: its lines cleared, vf54, its name shown)
        // (✔ the original's replay: a car chosen before the music's caption is over, under the opening card, between it and the
        // caption or under the caption, has no name, then or after.)
        name_time_ = replay_shown() && view_time_ < kCaptionEnd ? -1 : 0;
        camera_.reset(cars[replay_focus_]);
        camera_prev_ = camera_;
        replay_camera_.reset();
        view_cut_ = true;
    }
    bool replaying() const { return replaying_ && !page_replay_; } // (not the replay behind a license test's page)
    sim::Release release() const { return release_; } // the disc's release
    bool replay_done() const { return replay_done_; }
    void stop_replay() { replaying_ = page_replay_ = false, replay_done_ = true, forget_keyframes(); }

    // A demonstration ("View a demo run", sim/ai/demo_driver.h): the race set up with the file's cars
    // (their equipment, places, gearboxes and aids) and car 0 given the recorded pad record at every
    // step from the race's first (the start's hold included) until the recording runs out, then the
    // demonstration ends; shown as a replay is (the course's cameras, the opening card and the logo,
    // no race display). False without a recording for `label`.
    bool begin_demo(App& app, const std::string& label, bool page = false) {
        demo_run_.reset(), page_demo_ = page;
        Disc* disc = app.disc();
        if (!disc) {
            page_demo_ = false;
            return false;
        }
        try {
            const sim::Program program = sim::Program::load(*disc);
            std::string error;
            for (const std::string& l : db::race_labels(label, disc->info().region)) {
                demo_run_ = sim::ai::DemoRun::load(*disc, program, l, &error);
                if (demo_run_) break;
            }
            // A bundled license demo can name another region's car rows.
            // Resolve its parts from this test once, before the page loops it.
            // Quick race may have the player in an entirely different car.
            if (demo_run_ && is_license(setup_.sequence) && db_ && !demo_run_->demo.entries.empty()) {
                sim::Equipment& eq = demo_run_->demo.entries.front().equipment;
                if (!sim::ai::builds_on(*db_, program, eq)) {
                    const db::RaceEvents events(*db_, [&app](const std::string& path) { return app.vfs()->read(path); });
                    const auto event = db::find_event(events, label, region_of(app));
                    const auto pool = event ? events.pool(*event) : std::vector<db::Opponent>{};
                    if (pool.empty() || !sim::ai::opponent_equipment(*db_, program, pool.front(), eq)) {
                        error = "no equipment for the test's car";
                        demo_run_.reset();
                    } else {
                        LOG_INFO("Drive: the demonstration %s uses the test's %s", label.c_str(), pool.front().car.c_str());
                    }
                }
            }
            if (!demo_run_) {
                LOG_WARN("Demonstration %s: %s", label.c_str(), error.c_str());
                page_demo_ = false;
                return false;
            }
        } catch (const std::exception& e) {
            LOG_WARN("Demonstration %s: %s", label.c_str(), e.what());
            demo_run_.reset();
            page_demo_ = false;
            return false;
        }
        enter_demo(false);
        return true;
    }
    // A recorded race of the disc's played: its entries, car 0 by its records, or by its driver and the recorded commands (B-spec).
    void play_demo(const sim::ai::DemoRun& run, int unseen) {
        demo_run_ = run;
        enter_demo(run.demo.race_mode == 1);
        for (int i = 0; i < unseen && !demo_over(); ++i) step({}, false);
    }
    void enter_demo(bool bspec) {
        const std::vector<sim::Entry> entries = demo_run_->entries();
        std::vector<std::optional<WorldEntry>> over(world_->car_count());
        std::optional<sim::Program> program;
        if (disc_) program = sim::Program::load(*disc_);
        for (size_t i = 0; i < entries.size() && i < over.size(); ++i) {
            WorldEntry e = world_->setup().entries[i];
            // (a recorded car this disc's database does not build: the test's own, sim::ai::builds_on)
            if (!program || !db_ || sim::ai::builds_on(*db_, *program, entries[i].equipment)) e.equipment = entries[i].equipment;
            else LOG_INFO("Drive: the demonstration %s: car %zu is not in this disc's database; the test's own runs", demo_run_->label.c_str(), i);
            e.grid_place = entries[i].grid_place;
            e.automatic = entries[i].automatic, e.asm_on = entries[i].asm_on, e.tcs_on = entries[i].tcs_on;
            e.wheel_aid = entries[i].wheel_aid, e.condition = entries[i].condition, e.driver = entries[i].driver;
            over[i] = e;
        }
        world_->set_computer_player(bspec);
        world_->set_step_rate(demo_run_->rate); // (Europe's own: 50 a second)
        world_->set_entry_overrides(std::move(over));
        demo_step_ = 0, demo_logged_ = false, demo_bspec_ = bspec;
        demo_lead_ = false;
        begin_run(false, true);
        // A license test's best lap: its records start once the hold is over and the car is the player's. The test to there, unseen.
        demo_lead_ = setup_.demo_run && is_license(setup_.sequence) && !demo_run_->demo.streams.empty() && replay::recorder_state(demo_run_->demo.streams[0]);
        for (int i = 0; demo_lead_ && i < 7200; ++i) step({}, false);
        demo_lead_ = false;
        prev_cars_.clear();
        begin_view();
        world_->pits_by_record();
        LOG_INFO("Drive: the demonstration %s: %zu steps recorded (%d ms); wear %d, fuel %.1f of %.1f l, race %s", demo_run_->label.c_str(), demo_run_->steps(), demo_run_->recorded_ms(),
                 int(world_->wears_tires()), double(world_->fuel(0)), double(world_->tank(0)), setup_.race.c_str());
    }
    bool demonstrating() const { return demo_run_.has_value() || live_demo_; }
    bool playing_recording() const { return demo_run_.has_value(); } // (a recorded run: a demonstration's, a recorded race's)
    // The time trial's and free run's Demonstration (their sequences' command 4: race mode 4): the player's car alone, driven by the
    // computer and shown under the replay's cameras and display, no ghost; Start ends it.
    void begin_demonstration() {
        begin_run(false, false, true);
        begin_view();
    }
    bool demo_over() const { return demo_run_ && demo_run_->over(demo_step_); }
    // A recorded B-spec race's commands (DemoRun::mail).
    void demo_commands(const std::array<u8, 6>& m) {
        if (m[4] == 4) bspec_pace_ = std::clamp(int(m[5]) + 1, 1, 5), world_->command(0, bspec_pace_, overtake_steps_ > 0);
        else if (m[4] == 5) overtake_steps_ = m[5] ? 1 : 0, world_->command(0, bspec_pace_, overtake_steps_ > 0);
        else if (m[4] == 6) world_->pit_command(0, m[5] != 0);
        if (m[0] == 1) world_->pit_choose(0, m[1], m[2], m[3] != 0);
        else if (m[0] == 2) world_->stop_refuel(0);
    }
    // Ours (a video export of a memory card's replay): its recorded race run to the recording's end, unseen, and ended as a
    // demonstration ends, its record kept, so start_replay plays all of it.
    bool demo_to_replay() {
        if (!demo_run_) return false;
        for (int i = 0; i < 60 * 60 * 60 && !demo_over(); ++i) step({}, false);
        end_demo();
        return has_run();
    }
    void end_demo() {
        if (live_demo_) live_demo_ = false, world_->set_computer_player(false);
        if (!demo_run_) return;
        keep_record();
        demo_run_.reset();
        world_->set_step_rate({});
        world_->set_entry_overrides({});
    }
    bool over() const { return over_; }
    const race::RaceFlow& flow() const { return flow_; }
    int mileage() const { return world_->mileage(0); } // (a hybrid's)
    int penalty_seconds() const { return world_->penalty_seconds(0); }
    void rev_marks(float& limit, float& shift) const { world_->rev_marks(0, limit, shift); }
    void aid_status(u8& asm_status, u8& tcs_status) const { world_->aid_status(0, asm_status, tcs_status); }
    race::ResultBoard& board() { return board_; }
    float player_distance() const { return distance_; } // metres the player's car ran this run
    float bspec_distance() const { return bspec_distance_; } // those of them the B-spec driver drove
    float lap_length() const { return world_->lap_length(); }
    // The race's words for one lap and several (the results' "+1Lap").
    void set_card(int tire, std::string race_word, int number = -1) { tire_index_ = tire, race_word_ = std::move(race_word), race_number_ = number; }
    void set_result_words(race::ResultBoard::Words w) { result_words_ = w, board_.set_words(std::move(w)); }
    std::span<const race::CarState> shown() const { return replaying_ ? std::span<const race::CarState>(history_[replay_at_]) : world_->cars(); }

    bool overlay_view() const {
        if (menu_scene_ || page_demo_ || demonstrating() || !setup_.hud || setup_.section) return false;
        if (setup_.online && !net_) return false;
        return !net_ || (!watched_ && !replaying_ && net_->phase() == net::NetRace::Phase::Racing && !net_->lost());
    }

    bool can_direct_overlay() const {
        if (net_ || setup_.online || manual_camera_ || seeking_ || page_replay_ || start_camera_.active() || replay_script_.records.empty()) return false;
        const bool watching = replaying_ ? !view_.ride_on() && view_.style() != race::ReplayStyle::Dive :
                                          watched_ && mount_ == kTvView && !opening() && !opening_tv();
        return watching && app_->overlays.director();
    }

    void direct_overlay(gt3r::overlay::Cut cut) {
        if (!cut.id || !can_direct_overlay()) return;
        const size_t index = size_t(cut.id - 1);
        const auto cars = shown();
        if (index >= cars.size() || size_t(cut.camera) > replay_script_.records.size()) return;
        if (replaying_) follow_replay_car(cars, index);
        else follow(index);
        view_cut_ = true;
        replay_camera_.reset();
        if (cut.camera) replay_camera_.request(replay_script_.records[size_t(cut.camera - 1)]);
    }

    // The replay world may be one step ahead of the displayed state. Keep the pit stage
    // and service count with that state, including in seek keyframes.
    struct PitSample { u8 stage = 0; u16 stops = 0; };
    struct Supplies {
        float fuel = 0, capacity = 0;
        std::array<int, 4> wear{-128, -128, -128, -128};
        int front = -1, rear = -1;
    };
    struct PitFrame {
        std::vector<PitSample> pits;
        std::vector<Supplies> supplies;
    };
    PitSample pit_sample(size_t i, bool replay) const {
        if (!replay) return {u8(world_->pit_stage(i)), u16(world_->pit_stops(i))};
        if (replay_at_ < pit_history_.size() && i < pit_history_[replay_at_].pits.size()) return pit_history_[replay_at_].pits[i];
        return {};
    }
    // The "language" option, else the disc's.
    std::string race_language(App& app) const {
        if (const auto l = setup_.options.find("language"); l != setup_.options.end())
            if (const auto* code = std::get_if<std::string>(&l->second); code && !code->empty()) return *code;
        return app.disc()->info().language;
    }
    Supplies supplies(size_t car, bool replay) const {
        if (replay) {
            if (replay_at_ < pit_history_.size() && car < pit_history_[replay_at_].supplies.size())
                return pit_history_[replay_at_].supplies[car];
            return {};
        }
        Supplies out;
        if (world_->counts_fuel()) out.fuel = world_->fuel(car), out.capacity = world_->tank(car);
        if (world_->wears_tires())
            for (int w = 0; w < 4; ++w) out.wear[size_t(w)] = world_->tire_level(car, w);
        out.front = world_->fitted_tire(car, 0);
        out.rear = world_->fitted_tire(car, 1);
        return out;
    }
    void record_pits() {
        // During a re-simulation the live world is one step ahead of the picture.
        // Keep supplies with the shown step, only in the short re-simulation window.
        // State-only network replays have no corresponding fuel or tire recording.
        PitFrame frame;
        frame.pits.resize(world_->car_count());
        for (size_t i = 0; i < frame.pits.size(); ++i) frame.pits[i] = pit_sample(i, false);
        if (rerun_ && !net_ && !setup_.online && app_->overlays.broadcast(false)) {
            frame.supplies.resize(frame.pits.size());
            for (size_t i = 0; i < frame.supplies.size(); ++i) frame.supplies[i] = supplies(i, false);
        }
        pit_history_.push_back(std::move(frame));
    }

    bool outside(const race::CarState& c, bool pit) const {
        if (pit || setup_.course_kind == 2 || setup_.course_kind == 3) return false;
        return std::all_of(std::begin(c.wheels), std::end(c.wheels), [&](const auto& w) {
            return w.on_ground && world_->soft_material(w.material);
        });
    }

    void apply_event(race::RaceFlow& flow, std::span<const race::CarState> cars, bool replay) {
        const auto* book = world_->setup().behavior.get();
        if (!book || setup_.online || net_ || cars.size() > book->cars.size()) return;
        std::array<race::RaceFlow::Condition, gt3r::rules::Book::kCars> conditions;
        for (size_t i = 0; i < cars.size(); ++i) {
            const auto pit = pit_sample(i, replay);
            conditions[i] = {pit.stops, outside(cars[i], pit.stage != 0)};
        }
        flow.apply_event(*book, cars, {conditions.data(), cars.size()});
    }

    // The run's kind, targets and live marks for the overlays: what the race display itself shows of them.
    gt3r::overlay::Session overlay_session(const race::RaceFlow& flow) const {
        gt3r::overlay::Session s;
        const std::string& q = setup_.sequence;
        const bool live = !replaying_ && !watched_;
        s.kind = is_license(q) ? "license" : q == "mission" ? "mission" : q == "time_trial" ? "time_trial" : q == "freerun" ? "free_run"
            : free_practice(setup_) ? "practice" : q == "machinetest" ? "machine_test" : q == "photo_drive" ? "unknown" : "race";
        for (size_t k = 0; k < 3; ++k)
            if (setup_.targets[k] > 0) s.targets[k] = double(setup_.targets[k]) / 1000;
        // (the judge runs with the live test only)
        if (is_license(q) && judge_.rules().pylons > 0) s.cones_total = judge_.rules().pylons, s.cones = live ? judge_.cones() : -1;
        if (splits_on(flow) && !flow.setup().mission) s.sections = int(splits_.size()) + 1;
        s.wrong_way = live && wrong_way_;
        s.penalty_left = replaying_ ? -1 : world_->penalty_seconds(0);
        return s;
    }

    void sample_overlay() {
        namespace overlay = gt3r::overlay;
        if (!app_->overlays.broadcast(net_ != nullptr) || !overlay_view() || seeking_) return;
        if (reset_overlays_) {
            app_->overlays.begin_race(app_->data_dir());
            reset_overlays_ = false;
            overlay_car_.reset();
        }
        const auto cars = shown();
        const auto& f = replaying_ ? replay_flow_ : flow_;
        overlay::Race r;
        r.mode = replaying_ ? overlay::Mode::Replay : watched_ ? overlay::Mode::Watch : overlay::Mode::Drive;
        r.online = net_ != nullptr;
        r.course = setup_.course;
        r.laps = f.setup().laps;
        r.time_limit = double(f.setup().limit_ms) * .001;
        r.length = lap_length();
        r.focus = int(focus() + 1);
        r.can_direct = can_direct_overlay();
        if (r.can_direct) r.cameras = int(replay_script_.records.size());
        r.elapsed = std::max(0., double(f.time_ms()) * .001);
        r.started = f.steps_since_start() >= 0;
        r.complete = f.player_finished();
        r.session = overlay_session(f);
        r.standings.reserve(f.order().size());
        for (const size_t i : f.order()) {
            if (i >= cars.size() || i >= world_->car_count() || (i && net_ && net_->car_gone(i))) continue;
            const auto& c = cars[i];
            const auto& lap = f.car(i);
            auto& e = r.standings.emplace_back();
            e.id = int(i + 1);
            e.player = i == 0;
            e.position = int(r.standings.size());
            e.label = world_->car_label(i);
            e.name = world_->car_short_name(i);
            if (e.name.empty()) e.name = world_->car_name(i);
            e.laps = lap.laps_done;
            e.finished = lap.finished;
            e.speed = c.speed;
            e.distance = e.laps * r.length + c.course_v;
            if (r.can_direct) {
                for (int n = 0; n < r.cameras; ++n) {
                    const auto& shot = replay_script_.records[size_t(n)];
                    if (!shot.car_frame()) e.offer_shot(n + 1, shot.start, shot.end, c.course_v, replay_script_.lap_length);
                }
            }
            if (!lap.counter && c.course_v > r.length * .5) e.distance -= r.length;
            if (!e.finished && f.clock_running()) e.lap_time = double(f.lap_ms(i)) * .001;
            if (e.finished) e.finish_time = double(f.run_ms(i)) * .001;
            e.last_lap = double(lap.last_lap_ms) * .001;
            e.best_lap = double(lap.best_lap_ms) * .001;
            for (const Crossed& x : crossed_)
                if (x.car == i) e.section = x.section, e.section_lap = x.lap, e.section_time = double(x.ms) / 1000;
            e.contact = c.contact_kind;
            if (e.contact == 2 && c.contact_car >= 0 && size_t(c.contact_car) < cars.size()) e.other = c.contact_car + 1;
            const auto pit = pit_sample(i, replaying_);
            e.pit = pit.stage != 0;
            e.stops = pit.stops;
            if (const auto* book = world_->setup().behavior.get(); book && i < book->cars.size()) {
                e.driver = book->driver(int(i), e.stops);
                e.category = book->cars[i].category;
                e.required_stops = book->required(int(i));
                e.penalty = lap.steward ? lap.steward->seconds(*book, int(i)) : book->cars[i].penalty_s;
                e.ballast = book->cars[i].ballast_kg;
            }
            const auto supply = supplies(i, replaying_);
            if (supply.capacity > 0) e.fuel = supply.fuel, e.capacity = supply.capacity;
            for (size_t w = 0; w < e.tires.size(); ++w) {
                const int level = supply.wear[w];
                if (level >= -63) e.tires[w] = 1.f - std::clamp(float(level) / 127.f, 0.f, 1.f);
            }
            static constexpr const char* tires[] = {"N1", "N2", "N3", "S1", "S2", "S3", "R1", "R2", "R3", "R4", "R5", "Dirt", "Snow"};
            const auto compound = [](int kind) { return size_t(kind) < std::size(tires) ? tires[kind] : ""; };
            e.front = compound(supply.front);
            e.rear = compound(supply.rear);
            e.off_track = outside(c, e.pit);
        }
        app_->overlays.observe(std::move(r));
    }

    // The results page has taken the live race display's place.
    bool under_results() const { return !viewing() && !over() && flow_.player_finished(); }
    float results_time() const { return float(flow_.steps_since_player_finish()) / float(steps_a_second()); }
    // The display's fade; under the results, the after_finish mods' own.
    float overlay_opacity(const HudState& h) const {
        if (!under_results()) return h.opacity;
        using gt3r::overlay::kAfterFinishSeconds, gt3r::overlay::kAfterFinishFade;
        return std::clamp(float((kAfterFinishSeconds + kAfterFinishFade - results_time()) / kAfterFinishFade), 0.0f, 1.0f);
    }
    // Each picture: the next queued sound starts, under the results page too.
    void update_overlay_sounds() { overlay_sounds_.update(app_->audio().voices()); }

    std::span<const gt3r::overlay::Command> prepare_overlays(Ui& ui, HudState& h) {
        namespace overlay = gt3r::overlay;
        if (!app_->overlays.active(overlay::Hook::Hud, net_ != nullptr) || !overlay_view() || (!under_results() && h.opacity <= 0) ||
            ((watched_ || replaying_ || flow_.player_finished()) && !app_->overlays.broadcast(net_ != nullptr))) return {};
        const auto cars = shown();
        if (cars.empty()) return {};
        if (reset_overlays_) sample_overlay();
        if (reset_overlays_) {
            app_->overlays.begin_race(app_->data_dir());
            reset_overlays_ = false;
            overlay_car_.reset();
        }
        overlay::Hud frame;
        frame.mode = replaying_ ? overlay::Mode::Replay : watched_ ? overlay::Mode::Watch : overlay::Mode::Drive;
        frame.finished = !replaying_ && flow_.player_finished();
        frame.online = net_ != nullptr;
        frame.width = ui.width(), frame.height = ui.height(), frame.time = h.run_time;
        frame.speed = h.speed, frame.rpm = h.rpm, frame.redline = h.red_line;
        frame.gear = h.gear, frame.throttle = h.throttle, frame.brake = h.brake;
        frame.onboard = car_view(), frame.lap = h.lap, frame.position = h.place;
        frame.lap_time = h.lap_ms * .001, frame.best_lap = h.best_ms * .001;
        if (lap_length() > 0) frame.progress = cars.front().course_v / lap_length();
        frame.gauges = h.hybrid ? "hybrid" : h.driver_view ? "dials" : "compact";
        const bool broadcast = app_->overlays.broadcast(net_ != nullptr);
        if (broadcast) frame.course = overlay_course_;
        // The player's own car, while the display's rpm and gear are its own (B-spec's Select Car shows another's).
        if (const auto* session = world_->session(); session && !replaying_ && display_car() == 0 && broadcast) {
            if (!overlay_car_) overlay_car_ = world_->car_sheet(0);
            frame.car = overlay_car_;
            overlay::car_lamps(frame, session->record(0));
            frame.suggested_gear = h.suggested_gear;
            if (h.turbo) frame.boost = h.boost - 1;
            frame.nitrous = h.nitrous;
            frame.lateral_g = h.lateral_g;
        }
        for (size_t i = 0; i < cars.size(); ++i) {
            if (i && net_ && net_->car_gone(i)) continue;
            const auto& c = cars[i];
            overlay::Vehicle v{c.position.x, c.position.z, c.forward.x, c.forward.z, c.right.x, c.right.z};
            if (const auto* session = world_->session()) {
                const auto& p = session->record(i).p;
                v.width = p.body_width.host();
                v.length = p.body_front.host() + p.body_rear.host();
            } else {
                const auto& model = world_->visual(i);
                v.width = model.bounds_max().x - model.bounds_min().x;
                v.length = model.bounds_max().z - model.bounds_min().z;
            }
            v.id = int(i + 1);
            if (i == 0) frame.player = v;
            else frame.opponents.push_back(v);
        }
        if (under_results()) frame.results_time = results_time();
        app_->overlays.set_language(race_language(*app_));
        const auto commands = app_->overlays.draw(frame, &overlay_sounds_);
        direct_overlay(app_->overlays.cut());
        const auto hidden = app_->overlays.hidden();
        if (hidden & overlay::Order) h.show_position = false;
        if (hidden & overlay::Lap) h.show_lap = false;
        if (hidden & overlay::Map) h.show_map = false;
        if (hidden & overlay::Timing) h.show_lap = h.show_time = false;
        if (hidden & overlay::Meters) h.show_meter = false;
        return commands;
    }

    void draw_overlays(Ui& ui, const HudState& h, const RaceHud& hud, std::span<const gt3r::overlay::Command> commands) {
        namespace overlay = gt3r::overlay;
        if (commands.empty()) return;
        overlay::Canvas canvas;
        canvas.opacity = overlay_opacity(h);
        if (hud.ready() && std::any_of(commands.begin(), commands.end(), [](const auto& cmd) {
                return cmd.kind == overlay::Command::Sprite && cmd.text == "gt4.tire_diagram_car";
            })) canvas.tire_diagram = hud.tire_diagram();
        overlay::render(ui, commands, canvas);
    }

    // What the race display shows now.
    // The top speed on the lap line (0x35E7C0 → RaceDisplay::vf2 → 0x3A0600 → 0x3A12A0): the speed in the display's unit
    // (0x472940: km/h v x 3.6, mph v x 3.6 x 0.6214) kept x 10, truncated, 0 .. 9,999 (RaceDisplaySpeedEvent::vf2 0x3A36E0),
    // read back x 0.1 (vf3 0x3A3778), then written by 0x3B0230: three digits, a point and the tenth ("085.3"; at or under 0
    // "\x7F\x7F\x7F.\x7F"), the unit's name joined with no space (0x472680: "km/h", "mph"). No word of the display's.
    std::string machine_speed_text(const RaceHud& hud) const { return race::machine_speed_line(machine_speed_, hud.mph()); }
    void fill(HudState& h, const RaceHud& hud) const {
        const std::span<const race::CarState> cars = shown();
        const bool demo = demonstrating();
        h.replay = replaying_ || demo;
        // B-spec: the meters are the followed car's (Select Car), as the race display shows its target car.
        const size_t shown_car = (watched_ && !replaying_) || viewing() ? std::min(focus(), cars.size() - 1) : 0;
        const race::CarState& me = cars[shown_car];
        const race::CarSpec& spec = world_->visual(shown_car).spec();
        h.speed = me.speed, h.rpm = me.engine_rpm, h.gear = me.gear;
        h.clutch_closed = me.clutch_closed, h.gear_flash = gear_flash_;
        h.stepless = world_->stepless(shown_car);
        h.signs = replaying_ ? std::array<int, 3>{} : world_->signs(shown_car);
        h.throttle = me.throttle, h.brake = me.brake;
        h.clutch_shown = clutch_shown_ && shown_car == 0 && !watched_ && !h.replay;
        h.clutch = h.clutch_shown ? clutch_throw_ : 0.0f;
        h.fuel_on = world_->counts_fuel() && !world_->course().road().gtrw && shown_car == 0;
        h.fuel = replaying_ ? 1.0f : world_->fuel_share(shown_car);
        // The tire diagram: only in a race that wears its tires (the display's flag), each wheel in the color of its
        // wear level.
        // (Only for a car a player drives, by the pad or in B-spec (0x3451D8: F +0x466 0, 1 or 4): not for another car followed.)
        const bool own = shown_car == 0;
        h.nitrous = own && !h.replay ? world_->nitrous_share(shown_car) : std::nullopt;
        // The boost gauge: the shown car's turbocharger (the display's set-up, 0x3F3790: P +0x230 not 0) and its intake pressure
        // (RaceDisplay::vf2 through 0x3446B0: F +0x508).
        h.turbo = false, h.boost = 0;
        if (!replaying_) world_->boost(shown_car, h.turbo, h.boost);
        h.tires_on = !replaying_ && !demo && world_->wears_tires() && own;
        for (int w = 0; w < 4; ++w) h.tire_rgb[w] = h.tires_on ? race::tire_color(world_->tire_level(shown_car, w)) : 0;
        h.suggested_gear = replaying_ || watched_ || demo ? -1 : world_->suggested_gear(0);
        h.suggested_blink = h.suggested_gear > 0 && world_->suggested_gear_blinks(0);
        h.shift_lamp = world_->shift_lamp(shown_car);
        h.trip_m = replaying_ ? 0 : distance_;
        h.odometer_m = world_->odometer(shown_car);
        h.lateral_g = replaying_ ? 0 : lateral_g_;
        h.red_line = spec.red_line, h.rev_dial = race::rev_dial_maximum(spec.rev_limit);
        world_->car_rev_dial(shown_car, h.red_line, h.rev_dial); // (the car's own, as its set-up made them)
        // The speedometer's face by the car's top speed as the program estimates it (P +0xFD8).
        if (const float top = world_->car_top_speed(shown_car); top > 0) h.top_speed = top;
        // The driver's panel in the car's own views (in-car, roof, bumper); the chase views and the TV view show the small panel.
        // A replay's meters: the driver's panel on the car's in-car place alone, the small panel on its other places and on the
        // course's cameras (race_display.md "The meters").
        h.driver_view = car_view() || (viewing() && !gt3_road_ && view_.ride_on() && view_.mount() == race::DriveCamera::kInCar);
        // Spec II's Race Gauge Mode: one kind in every view, a replay's too, or by the view: the dials in the first alone.
        if (setup_.spec_ii && !custom()) h.driver_view = setup_.spec_ii->dials(viewing() ? (view_.ride_on() ? view_.mount() : -1) : mount_);
        // A hybrid's panel in place of either (0x3A1970's layout 4), outside replays (and B-spec's own display).
        h.hybrid = !h.replay && world_->gt4_hybrid(shown_car, h.hybrid_flags, h.hybrid_store, h.hybrid_mileage, h.hybrid_fuel, h.hybrid_lamp);
        h.hybrid_brake = h.hybrid && h.signs[1] != 0;
        h.mode_text.clear(), h.mode_opacity = 0;
        if (viewing() && mode_time_ >= 0) {
            // The playback mode's plate (0x39F018): in over 0.25 s, 3 s, out over 0.25 s.
            const float t = mode_time_;
            h.mode_opacity = std::clamp(std::min(t / 0.25f, (3.5f - t) / 0.25f), 0.0f, 1.0f);
            h.mode_text = hud.word(mode_word_);
        }
        h.cars.clear();
        for (const race::CarState& c : cars) h.cars.push_back({c.position.x, c.position.z});
        h.letters.clear();
        if (net_) // (each car's entry: its place on the grid)
            for (size_t i = 0; i < cars.size() && i < net_->seats().size(); ++i) h.letters.push_back(int(net_->seats()[i]));
        // The display's car (RaceDisplay +0x2E: each step the camera's target, RaceSinglePlayer::vf74 -> RaceDisplay::vf11): its
        // place, laps, lap times and its dot as the map's own (✔ the original's B-spec Select Car); the race's time stays the race's.
        const size_t target = display_car();
        if (target != 0 && target < h.cars.size()) {
            std::swap(h.cars[0], h.cars[target]);
            if (target < h.letters.size()) std::swap(h.letters[0], h.letters[target]);
        }
        const race::RaceFlow& flow = shown_flow();
        h.place = flow.place(target);
        h.total_cars = int(cars.size());
        // The best lap's ghost while its lap runs: counted in Position, and its mark on the map (✔ 25-sound-cars: Position 2 and
        // the ghost's mark beside the player's).
        if (target == 0 && !replaying_ && ghost_car()) h.place = place_with_ghost(h.place), h.total_cars += 1, h.cars.push_back({ghost_car()->position.x, ghost_car()->position.z});
        h.lap = flow.lap_shown(target), h.laps = setup_.laps;
        // (no lap count on a road section and on a course without a lap, 0x34C470 and COURSE +0x12, nor in a test that counts cones;
        // a license test's section does not count: ✔ B-1, on a section 100 m short of the line, shows "1/1" on retail and Spec II,
        // a run and its retry, where Mission 1's section hides the count)
        {
            const bool section = setup_.conductor != race::Conductor::Other && world_->simulated() && !is_license(setup_.sequence);
            const float start = section ? world_->start_race().section_start : 0;
            h.no_lap = (start >= 1 && start <= world_->lap_length() - 1) || flow_.setup().no_lap || (setup_.conductor != race::Conductor::Other && setup_.rules.pylons > 0);
        }
        h.lap_ms = flow.lap_ms(target);
        h.best_ms = flow.car(target).best_lap_ms, h.last_ms = flow.car(target).last_lap_ms;
        // "Best Lap" (RaceDisplay::vf52 0x39F160, by the race's class +0xD68, vf95): for classes 3 .. 11 and 15 .. 18 (the free
        // run's 11, the license test's and the time trial's among them) the race's best-lap recorder's time (race +0x968: the
        // recorder at +0x960, the lap the ghost is made of, kept for the sequence's next runs by 0x3C0B30 / 0x3C08C0 and
        // replaced by a loaded best lap), so a test's or a time trial's retry shows the visit's best; for the others (Arcade's
        // 1, the free practice's 12, an event's 13, a championship's 14) the car's own best lap in this run (car +0x71C).
        if (target == 0 && !gt3_road_ && best_run_.total_ms > 0 && !replaying_) {
            const std::string& q = setup_.sequence;
            if (q == "time_trial" || q == "freerun" || is_license(q)) h.best_ms = best_run_.total_ms;
        }
        h.time = double(flow.time_ms()) / 1000;
        h.run_time = world_->run_time();
        // B-spec: the commands' bar and the race's time (display mode 1).
        h.bspec = watched_ && !replaying_ && !menu_scene_;
        h.total_ms = flow.time_ms();
        h.total_display = setup_.conductor == race::Conductor::Other && race::total_time_display(setup_.laps, flow_.setup().limit_ms);
        h.help = bspec_help_;
        // Select Car's name on the strip (0x39CFD8: the car's name on the strip's timed line for 5 s, fades of 0.2 s, as the
        // display is set up for another car), over the help line.
        h.strip_name.clear(), h.strip_name_opacity = 0;
        if (h.bspec && name_steps_ >= 0) {
            const float t = float(name_steps_) / float(steps_a_second());
            h.strip_name_opacity = std::clamp(std::min(t / 0.2f, (5.2f - t) / 0.2f), 0.0f, 1.0f);
            if (h.strip_name_opacity > 0) h.strip_name = world_->car_name(target);
        }
        // A replay's car name (0x39CFD8 on the text line 0x23DC: 5 s with fades of 0.25 s, as the display is set up for another car),
        // a part of the display of its own (race_display_car_name), in either replay mode (the replay's word, level 0: 0x80).
        h.car_name.clear(), h.car_name_opacity = 0;
        if (viewing() && name_time_ >= 0 && !menu_scene_) {
            h.car_name_opacity = std::clamp(std::min(name_time_ / 0.25f, (5.0f - name_time_) / 0.25f), 0.0f, 1.0f);
            if (h.car_name_opacity > 0) h.car_name = world_->car_name(shown_car);
        }
        // A window of a line or message: full for `hold` seconds, then fading out.
        auto window = [this](int steps, float hold, float fade) {
            const float t = float(steps) / float(steps_a_second());
            return t < 0 ? 0.0f : t < hold ? 1.0f : fade > 0 ? std::max(0.0f, 1 - (t - hold) / fade) : 0.0f;
        };
        h.message.clear(), h.message_opacity = 0;
        // A replay's opening card (RaceDisplay::vf30 0x39BEC8): 0.1 s in, over 1 s each way, gone at 6.1 s; its display after it
        // over 0.5 s. The picture under it: black at first (✔ the original's replays: until about 2.1 s, there by 2.9; its
        // fader was not read).
        h.card_opacity = h.replay_cover = 0, h.replay_shown = h.mini_logo = 1;
        if ((replaying_ || demo) && view_time_ < 20) {
            const float t = view_time_;
            h.card_opacity = std::clamp(std::min(t - 0.1f, 6.1f - t), 0.0f, 1.0f);
            h.replay_cover = std::clamp((2.9f - t) / 0.8f, 0.0f, 1.0f);
            h.replay_shown = std::clamp((t - 6.1f) / 0.5f, 0.0f, 1.0f);
            h.mini_logo = replaying_ ? std::clamp(t - 18.0f, 0.0f, 1.0f) : h.replay_shown;
            h.card_title = world_->car_name(0);
            char power[32] = "--";
            const float ps = world_->player_power_ps();
            if (ps > 0) std::snprintf(power, sizeof power, "%d%s", int(ps * (hud.mph() ? 0.98632f : 1.0f)), hud.mph() ? "HP" : "PS");
            char tire[32];
            // (the tires on the car, front and rear)
            auto tire_word = [&](int axle) {
                const int kind = world_->fitted_tire(0, axle);
                std::snprintf(tire, sizeof tire, "TireShort_%02d", std::clamp(kind >= 0 ? kind : tire_index_, 0, 12));
                return hud.word(tire);
            };
            const std::string t1 = tire_word(0), t2 = tire_word(1);
            std::string line = hud.word("RaceInfoFormat");
            // (The race's name: a race word, or "=<text>" written as it is: a license test's title.)
            std::string name = race_word_.rfind('=', 0) == 0 ? race_word_.substr(1) : hud.word(race_word_);
            if (race_number_ > 0) name += std::to_string(race_number_);
            const std::string parts[3] = {power, t1 + "/" + t2, name};
            for (const std::string& part : parts)
                if (const size_t at = line.find("%s"); at != std::string::npos) line.replace(at, 2, part);
            h.card_line = line == "RaceInfoFormat" ? std::string() : line; // (Japan's words have no RaceInfoFormat: ❓ its card's line)
        }
        // The course's logo with the card; the music's caption after it.
        h.logo_opacity = replaying_ || demo ? h.card_opacity : opening_logo();
        h.caption_opacity = 0;
        if (caption_up()) {
            // (✔ the original's replay: from 7.2 s to 17.6, the small logo after it.)
            h.caption_opacity = std::clamp(std::min(view_time_ - kCaptionStart, kCaptionEnd - view_time_) / 0.25f, 0.0f, 1.0f);
        }
        if (replaying_ || demo) {
        } else if (flow_.player_finished() && is_license(setup_.sequence) && !gt3_road_) {
            // (A license test's display has no FINISH: RaceLicenseDisplay's virtual 41 does nothing.)
        } else if (flow_.player_finished()) {
            h.message = hud.word("RaceFinish");
            h.message_opacity = race::finish_message_opacity(flow_.steps_since_player_finish(), steps_a_second());
        } else {
            // The count and START (0x39D390, 0x39E9B0) by the shown car's own release: the race's count and the car's own
            // start count together (a mission's car can wait on after the race's count).
            const int car_init = shown_car < car_start_initial_.size() ? car_start_initial_[shown_car] : 0;
            const int since_start = shown_car == 0 && car_init > 0 ? player_start_steps_ : flow_.steps_since_start();
            const race::CountdownMessage msg = race::countdown_message(flow_.hold_left() + int(world_->start_counter(shown_car)), flow_.hold_total() + car_init,
                                                                       opening_display() >= 1 && !start_camera_.active(), since_start,
                                                                       flow_.setup().start != race::StartType::None, steps_a_second());
            if (msg.start) h.message = hud.word("RaceStart");
            else if (msg.seconds > 0) h.message = std::to_string(msg.seconds);
            h.message_opacity = msg.opacity;
            // (out of the pits: START as at the race's start, RaceDisplay::vf40)
            if (const float a = race::start_message_opacity(pit_start_steps_, steps_a_second()); a > 0) h.message = hud.word("RaceStart"), h.message_opacity = a;
        }
        // The A-spec points: offered as the race begins (RaceDisplay::vf43: a moving start's 0.2 s in for 2 s; a standing one's
        // 0.5 s in for the hold less 3.5 s, 2 .. 5 s), taken at the finish (vf44: 1 s in for 2.7 s); each length ends with its
        // fade out (0x3A4CF0 → 0x3A4E00).
        h.points_opacity = 0;
        if (aspec_race() && !replaying_ && !demo && !menu_scene_ && !watched_) {
            const bool finished = flow_.player_finished(), moving = flow_.hold_total() <= 0;
            const float since = finished ? float(flow_.steps_since_player_finish()) / float(steps_a_second()) - 1 : float(shown_steps_) / float(steps_a_second()) - (moving ? 0.2f : 0.5f);
            const float length = finished ? 2.7f : moving ? 2.0f : std::clamp(float(flow_.hold_total()) / float(steps_a_second()) - 3.5f, 2.0f, 5.0f);
            const float in = finished || moving ? 0.1f : 0.5f, out = finished || moving ? 0.3f : 1.0f;
            if (since > 0 && since < length) {
                h.points_opacity = display_window(since, 0, length, in, out);
                h.points_title = hud.word(finished ? "AspecPointGet" : "AspecRaceFormat1");
                h.points_line = hud.word(finished ? "AspecPointFormat" : "AspecRaceFormat2");
                if (const size_t at = h.points_line.find("%d"); at != std::string::npos)
                    h.points_line.replace(at, 2, std::to_string(finished ? aspec_taken() : world_->aspec_points(setup_.sequence == "mission")));
            }
        }
        // The place and the Best and Last lines, called up alone with the option race_display_config (in a replay too, 0x3A1628).
        const int since_out = pit_start_steps_ >= 0 && !replaying_ ? pit_start_steps_ : flow.steps_since_start();
        const race::CalledUp up = lap_word_ && !demo && !gt3_road_ ? race::called_up(since_out, event_steps_, split_steps_) : race::CalledUp{};
        h.position_opacity = up.place, h.times_opacity = up.times;
        // The rolling start's status line (the race words AutoDriveFullThrottle, AutoDriveReady).
        h.status.clear(), h.status_opacity = 0, h.status_red = false, h.status_shadow = false;
        if (handing_over() && !watched_ && !setup_.auto_drive) {
            h.status = hud.word(throttle_held_ ? "AutoDriveReady" : "AutoDriveFullThrottle");
            h.status_opacity = 1;
        }
        // A penalty's seconds left (RaceDisplay::vf27).
        if (const int left = replaying_ || demo ? 0 : world_->penalty_seconds(shown_car); left > 0) {
            h.status = hud.word("Penalty"), h.status_opacity = 1, h.status_red = true, h.status_shadow = true;
            if (const size_t at = h.status.find("%d"); at != std::string::npos) h.status.replace(at, 2, std::to_string(left));
        }
        // The pit messages (RaceDisplay::vf28: F +0x5FA's codes 4 .. 12 of the car shown; 4 and 5 as the car driven out of the
        // pit lane nears its end, 0x35B060).
        if (static constexpr const char* kPit[9] = {"AutoDriveFullThrottle", "AutoDriveReady", "AutoDriveGo", "PitTooFast", "PitLastLap", "PitNoTireWear", "PitSpeedLimit", "PitWork", "PitGetOut"};
            !replaying_ && !demo && h.status.empty())
            if (const int code = world_->pit_message(shown_car); code >= 4 && code <= 12) {
                h.status = hud.word(kPit[code - 4]);
                h.status_opacity = 1;
                h.status_shadow = (code >= 7 && code <= 9) || code == 11 || code == 12; // (0x39D7C8's flag)
            }
        h.wrong_way = !replaying_ && !demo && !watched_ && wrong_way_;
        // The hybrid's panel layout (4) gives the status line no place (0x3A1970: its entry names the text line alone): none shown.
        if (h.hybrid) h.status.clear(), h.status_opacity = 0, h.status_red = false, h.status_shadow = false, h.wrong_way = false;
        h.event.clear(), h.event_opacity = 0, h.event_gap.clear(), h.event_gap_opacity = 0, h.event_gap_car = -1, h.event_gap_lead = false, h.event_notice = false;
        // The gap under a split's or a lap's time, 2.85 s: to the best lap's time there (a lead in blue), else to the first car through.
        const auto event_gap = [&](int steps, s64 gap_ms, int car, bool to_best) {
            if (to_best) {
                h.event_gap = race::format_gap(gap_ms);
                h.event_gap_lead = gap_ms < 0;
                h.event_gap_opacity = h.event_opacity * window(steps, 2.85f, 0.15f);
            } else if (gap_ms > 0) {
                h.event_gap = race::format_gap(gap_ms);
                h.event_gap_car = car;
                h.event_gap_opacity = h.event_opacity * window(steps, 2.85f, 0.15f);
            }
        };
        if (!line_waits_ && split_steps_ >= 0 && split_steps_ < 200 && (event_steps_ < 0 || event_steps_ >= 200)) {
            // "T1   0'27.247" for three seconds; the gap to the first car through that split this lap under it.
            h.event = (gt3_road_ ? std::string() : hud.word("WordOfSectionTime") + std::to_string(split_index_ + 1) + "   ") + race::format_lap_time(split_ms_); // (Prologue: the time alone, 0x38CB50)
            h.event_opacity = std::min(1.0f, float(split_steps_) / 9.0f) * window(split_steps_, 3.0f, 0.15f);
            if (!split_timed_) h.event.clear(); // (a mission's: the gap alone, ✔ the original's mission 21, "+ 0'11.549" by the leader's picture)
            event_gap(split_steps_, split_gap_ms_, split_gap_car_, split_to_best_);
        }
        // (B-spec's finish shows no lap line: ✔ the original's 03-race B-spec race and 30-championship race 2, the line there on
        // the other laps; ❓ the program's cause not read)
        if (!line_waits_ && event_steps_ >= 0 && event_steps_ < 200 && !(watched_ && flow.player_finished())) {
            // The lap's time for three seconds (RaceDisplay::vf47 0x3A0A78): named "L1/3   1'23.456" only with the option
            // race_display_config (the display's flags +0x58 bit 10; a new game's off: ✔ the original's chase race shows
            // "1'47.118"); the gap to the first car through the line on that lap under it, 2.85 s.
            h.event = !machine_line_.empty() ? machine_speed_text(hud) : license_line_ms_ >= 0 ? race::format_lap_time(license_line_ms_)
                      : (gt3_road_ || !lap_word_ ? std::string() : hud.word("WordOfLapTime") + std::to_string(event_lap_) + (setup_.laps > 0 ? "/" + std::to_string(setup_.laps) : std::string()) + "   ") +
                            race::format_lap_time(flow.car(target).last_lap_ms);
            h.event_opacity = std::min(1.0f, float(event_steps_) / 9.0f) * window(event_steps_, 3.0f, 0.15f);
            if (!gt3_road_) event_gap(event_steps_, event_gap_ms_, event_gap_car_, event_to_best_);
        }
        // A mission's lap line: the gap to the first car through it alone (✔ the original's mission 21: "+ 0'15.141" by the
        // winner's picture over FINISH, no time).
        if (gap_line_steps_ >= 0 && gap_line_steps_ < 200 && event_gap_ms_ > 0 && !(watched_ && flow.player_finished())) {
            h.event.clear(), h.event_opacity = 0;
            h.event_gap = race::format_gap(event_gap_ms_);
            h.event_gap_car = event_gap_car_, h.event_gap_lead = false;
            h.event_gap_opacity = std::min(1.0f, float(gap_line_steps_) / 9.0f) * window(gap_line_steps_, 2.85f, 0.15f);
        }
        // The display's car's lead over the car behind it, when that car crossed the line (its own display object: shown with
        // the line or after it).
        if (lead_gap_steps_ >= 0 && lead_gap_steps_ < 200 && !(watched_ && flow.player_finished())) {
            h.event_gap = race::format_gap(-std::llabs(lead_gap_ms_));
            h.event_gap_lead = true, h.event_gap_car = lead_gap_car_;
            h.event_gap_opacity = std::min(1.0f, float(lead_gap_steps_) / 9.0f) * window(lead_gap_steps_, 2.85f, 0.15f);
        }
        // A notice of the race's (RaceDisplay::vf19 0x3A2198 on the event display: hn_20R, 0x80C8C8C8, its seconds, fades of 0.15 s),
        // in a replay too.
        if (notice_showing()) {
            h.event = notice_, h.event_gap.clear(), h.event_gap_opacity = 0, h.event_gap_car = -1, h.event_notice = notice_car_ < 0;
            if (notice_car_ >= 0) {
                h.event = hud.word("PitIn");
                if (const size_t at = h.event.find("%s"); at != std::string::npos) h.event.replace(at, 2, world_->car_name(size_t(notice_car_)));
            }
            h.event_opacity = std::min(1.0f, float(notice_time_) / 0.15f) * window(int(notice_time_ * float(steps_a_second())), 3.0f, 0.15f);
        }
    }
    // A line of the race's text shown for three seconds (RaceDisplay::vf19 through 0x38BC98); its time.
    void post_notice(std::string text) { notice_ = std::move(text), notice_car_ = -1, notice_time_ = 0, notice_waits_ = line_showing(); }
    // Race steps since the display's car's last lap line came up (-1: none, or the last line was a test's or a machine test's).
    int lap_line_steps() const { return license_line_ms_ < 0 && machine_line_.empty() ? event_steps_ : -1; }
    void age_notice(double dt) {
        if (notice_waits_ && !line_showing()) notice_waits_ = false;
        if (notice_time_ >= 0 && !notice_waits_) notice_time_ += dt;
    }
    // The event line is one queue (RaceEventDisplay, member 0x17BC, docs/formats/race_display.md "Messages"): a line posted while
    // another shows waits for it to end (3 s and its fade out). ✔ The original's Spec II B-spec race at Autumn Ring Mini
    // Reverse: the pit notice posted 2 s before the line, the lap's time posted at the line shown after it.
    static constexpr int kLineSteps = 189; // (3 s and 0.15 s at 60 steps a second)
    bool notice_showing() const { return notice_time_ >= 0 && notice_time_ < 3.15 && !notice_waits_; }
    bool line_showing() const {
        return !line_waits_ && ((event_steps_ >= 0 && event_steps_ < kLineSteps) || (split_steps_ >= 0 && split_steps_ < kLineSteps));
    }
    // The lap's and the sections' lines a step on, a line posted this step behind a notice that shows held until it ends.
    void step_event_line() {
        if (!line_waits_ && (event_steps_ == 0 || split_steps_ == 0) && notice_showing()) line_waits_ = true;
        if (line_waits_ && !notice_showing()) line_waits_ = false;
        if (line_waits_) return;
        if (event_steps_ >= 0) ++event_steps_;
        if (split_steps_ >= 0) ++split_steps_;
    }
    // Where the followed car is in a pit visit as the step shown has it (0x35BBD8: RaceWorld::pit_stage).
    int shown_pit_stage() const {
        const size_t f = focus() < world_->car_count() ? focus() : 0;
        return pit_sample(f, replaying_).stage;
    }

    // B-spec's commands: the pace (-1 / +1, 1 .. 5), the overtake (on until it is asked off again: the
    // program's command handler 0x3F19E0 has no timer of its own), the display shown or hidden. They go to the computer drivers of the
    // player's car (RaceWorld::command).
    bool watched() const { return watched_; }
    bool bspec_overtaking() const { return overtake_steps_ > 0; }
    bool bspec_pace(int step) {
        if (!watched_ || flow_.player_finished() || world_->pit_stage(0) != 0) return false;
        const int cur = mail_.command[0] == 4 ? int(mail_.command[1]) + 1 : bspec_pace_;
        const int next = std::clamp(cur + step, 1, 5);
        if (next == cur) return false;
        mail_.command = {4, u8(next - 1)};
        return true;
    }
    bool bspec_overtake() {
        if (!watched_ || flow_.player_finished() || world_->pit_stage(0) != 0) return false;
        const bool cur = mail_.command[0] == 5 ? mail_.command[1] != 0 : overtake_steps_ > 0;
        mail_.command = {5, u8(!cur)};
        return true;
    }
    void pit_choose(u8 front, u8 rear, bool fuel) { mail_.pit = {1, front, rear, u8(fuel)}; }
    void stop_refuel() { mail_.pit = {2, 0xFF, 0xFF, 0}; }
    void toggle_bspec_display() { bspec_display_ = !bspec_display_; }
    void bspec_display() { bspec_help_ = !bspec_help_; }
    bool bspec_display_hidden() const { return watched_ && !replaying_ && !menu_scene_ && !bspec_display_; }

    // The next view: the car's three (Spec II's: those its switches have on), or with ours.
    void next_view() {
        // Nothing while the opening shots run (a standing start's shots round the car, a rolling start's course cameras).
        if (opening() || opening_tv()) return;
        // B-spec's Cross: the course's cameras or the car's own, its nose (0x374618).
        if (watched_) {
            manual_camera_ = true;
            mount_ = mount_ == kTvView ? race::DriveCamera::kInCar : kTvView;
            view_cut_ = true, replay_camera_.reset();
            return;
        }
        using race::DriveCamera;
        std::vector<int> views(std::begin(DriveCamera::kViews), std::end(DriveCamera::kViews));
        if (gt3_road_) views.assign(std::begin(DriveCamera::kPrologueViews), std::end(DriveCamera::kPrologueViews));
        if (setup_.spec_ii) views = setup_.spec_ii->views();
        if (all_views_) {
            // (the game's own after the chase view stay as they are: the third, or those Spec II's switches have on)
            const std::vector<int> further(views.begin() + 2, views.end());
            views = {DriveCamera::kInCar, DriveCamera::kInCarNoMirror, DriveCamera::kBumper, DriveCamera::kChase, DriveCamera::kFarChase};
            views.insert(views.end(), further.begin(), further.end());
            if (!replay_script_.records.empty()) views.push_back(kTvView);
        }
        // Then the player's own cameras.
        for (const gt3r::race::CustomCamera& c : customs_) views.push_back(DriveCamera::kCustom + c.id);
        size_t at = views.size() - 1;
        for (size_t i = 0; i < views.size(); ++i)
            if (views[i] == mount_) at = i;
        mount_ = views[(at + 1) % views.size()];
        if (mount_ == kTvView) replay_camera_.reset();
        view_cut_ = true;
    }
    // [cameras] race_views: the game's three views, or ours as well; in_car_shake.
    void set_view_options(bool all, bool shake) { all_views_ = all, camera_.set_shake(shake); }
    // Looking aside: the controller's left and right views, and a free right stick.
    void set_look(bool left, bool right, float x, float y) { camera_.set_sideways(left, right), camera_.set_stick(x, y); }

    // Where the shown frame is between the last two steps (0 .. 1), for the cars and the camera.
    void set_blend(float t) { blend_ = std::clamp(t, 0.0f, 1.0f); }

    // The course's TV cameras (a license test's results page shows the car from the trackside ❓ which
    // of the program's cameras is not read).
    void set_effect_settings(const race::ReplayEffectSettings& s) { effect_settings_ = s; }
    void set_lap_named(bool on) { lap_word_ = on; }
    void tv_view() {
        if (replay_script_.records.empty() || mount_ == kTvView) return;
        before_tv_ = mount_;
        mount_ = kTvView;
    }

    // Whether the next frame may cut to another view with a dissolve, from this frame's picture: under the opening shots, while a
    // car is in the pits (their cameras come and go with one, and the views may be put on that car), and as the car gets to the
    // end of a shot of the course's cameras. A cut not foreseen here dissolves from a picture at most
    // race::CoveredPicture::kEvery frames old.
    bool dissolve_near() const {
        if (start_camera_.active() || opening_tv() || pit_shows_ != PitView::None) return true;
        for (size_t i = 0; i < world_->car_count(); ++i)
            if (world_->pit_stage(i) != 0) return true;
        const race::CarState& car = world_->cars()[focus()];
        // (At most 4 steps a frame (run_steps), three times as many at the Race Monitor's x3. The distance is measured along the
        // course's line, longer than the car's way on the inside of a corner: half as much again, and 5 m.)
        const float ahead = 1.5f * 12 * step_length() * std::fabs(car.speed) + 5;
        return mount_ == kTvView && replay_camera_.near_dissolve(replay_script_, car, ahead, 5);
    }
    // Whether the last render drew the race (not covered).
    bool picture_drawn() const { return world_->picture_drawn(); }

    // (`stereo`: the race's own picture, which a VR headset may draw in stereo: race_vr.h. `covered`: the Race Monitor is over all
    // of it; a headset shows the race round the monitor.)
    void render(Ui& ui, const SDL_FRect& rect, bool look_back, bool stereo = false, bool covered = false) {
        std::span<const race::CarState> cars = shown();
        const bool blend = blend_ < 1 && (!menu_scene_ || preview_) && prev_cars_.size() == cars.size() && !cars.empty();
        if (blend) {
            // A frame between two steps: the cars and the camera between their two places.
            blended_.resize(cars.size());
            for (size_t i = 0; i < cars.size(); ++i) blended_[i] = race::blend_states(prev_cars_[i], cars[i], blend_, step_length());
            cars = blended_;
        }
        world_->set_effects_blend(blend ? blend_ : 1.0f);
        if (ghost_now_) world_->set_ghost(blend && ghost_prev_ ? race::blend_states(*ghost_prev_, *ghost_now_, blend_, step_length()) : *ghost_now_, kGhostAlpha);
        // The racing views' screen settings; the replays' and the B-spec race's their own.
        const bool dive = diving() && (tv_valid_ || pit_shows_ != PitView::None);
        // (0x33F680: the camera manager's own colors, else the course's (Env0 bit 7, at most 235), else the screen settings.
        // Prologue's program has none of these: no screen settings, no reader of Env0 +0x980, no correction tables; its
        // picture is shown as drawn.)
        gt3r::render::DrawOptions::PostGrade grade;
        if (!(db_ && db_->prologue())) {
            grade = picture_settings(replaying_ || watched_).grade();
            if (const gt3r::race::SunParams& env = world_->course().env(); env.has_env && env.grade)
                grade = race::correction_grade(env.grade_g.data(), env.grade_black, env.grade_white, env.saturation, 235), grade.on = true;
        }
        world_->set_grade(dive ? dive_.grade(grade) : grade);
        world_->set_trail(dive && effect_settings_.use_ps2_trail() ? std::min(dive_.trail(), 0.8f) : 0.0f);
        std::span<const race::CarState> posed = shown();
        if (rock_ != 0 && !cars.empty()) { // (the camera editor's Body roll: the car rolled about its length)
            rocked_.assign(cars.begin(), cars.end());
            race::CarState& c = rocked_[std::min(focus(), rocked_.size() - 1)];
            const float co = std::cos(rock_), si = std::sin(rock_);
            const course::Vec3 r = c.right, u = c.up;
            c.right = {r.x * co + u.x * si, r.y * co + u.y * si, r.z * co + u.z * si};
            c.up = {u.x * co - r.x * si, u.y * co - r.y * si, u.z * co - r.z * si};
            cars = rocked_, posed = rocked_;
        }
        race::ViewPose pose = current_pose(posed, look_back);
        // (A cut is shown at once: two shots of one trackside camera stand too close together for blend_poses to tell.)
        const bool blended = blend && !view_cut_ && start_prev_.active() == start_camera_.active();
        if (blended) pose = race::blend_poses(previous_pose(look_back), pose, blend_);
        mod_camera(pose, posed, blended ? blend_ : 1.0f);
        // A cut's dissolve: the last picture frozen at the cut, over the new one as it fades. Its weight falls from 1 to 0 by the
        // frame's time over the dissolve's seconds and the frozen picture is drawn at its square (RacePS2Base::vf108 0x342B28;
        // Prologue's alike, 0x3810F8).
        const float dissolve_weight = dissolve_total_ > 0 ? float(dissolve_left_) / float(dissolve_total_) : 0.0f;
        // (A seek in flight: the picture before it, frozen, over the whole of the steps it passes through.)
        if (picture_held_) world_->set_dissolve(picture_freeze_, 1.0f, true), picture_freeze_ = false;
        else world_->set_dissolve(snapshot_, dissolve_weight * dissolve_weight, replaying_ || menu_scene_ || mount_ == kTvView || start_camera_.active() || opening_tv() || dissolve_total_ > 0 || pit_shows_ != PitView::None || (pit_views() && world_->pit_stage(focus()) != 0)), snapshot_ = false;
        world_->set_cars_hidden(pose.cars_hidden);
        // The passes of the views the player does not drive in (the race's play mode 1 .. 4).
        race::EffectView fx;
        fx.replay = replaying_ || watched_ || demonstrating() || menu_scene_;
        world_->set_effects(fx, effect_settings_);
        vr::RaceEyes eyes;
        if (stereo && stereo_seat() && vr::race_eyes(*app_, pose, *stereo_seat(), cars[std::min(focus(), cars.size() - 1)], look_back || setup_.look_back, driver_x(), eyes)) {
            world_->render_eyes(ui, cars, eyes.head, eyes.reflection_view, eyes.eyes, focus(), pose.body_hidden && !eyes.own_car ? int(focus()) : -1);
            vr::race_panel(*app_, ui); // (the display and the mirror below go on the panel in front)
        } else {
            if (export_lens_) { // (a video export's render: render_export)
                RaceWorld::Lens lens = export_lens_->lens;
                if (fx.replay && pose.depth_of_field && effect_settings_.depth_of_field != race::ReplayEffectSettings::DepthOfField::Off &&
                    (export_lens_->x != 0 || export_lens_->y != 0) && rect.h > 0) {
                    const gt3r::race::SunParams& env = world_->course().env();
                    const float proj_y = 1.0f / std::tan(pose.fovy(rect.w / rect.h) * 0.5f);
                    const float at = std::max(pose.focus, env.has_env ? env.dof_min_focus : 0.0f);
                    // (narrowed so the background blurs no more than the replay's own: race::replay_dof_lens_radius)
                    const float r = gt3r::race::replay_dof_lens_radius(kExportFocalMm, pose.f_number, proj_y, at);
                    const gt3r::race::PhotoLens l = gt3r::race::photo_lens(pose.eye, pose.view, export_lens_->x * r, export_lens_->y * r, at);
                    pose.eye = l.eye, pose.view = l.view;
                    lens.after = l.shear;
                }
                world_->set_lens(lens);
            }
            world_->render(ui, rect, cars, pose, focus(), pose.body_hidden ? int(focus()) : -1, -1, covered, covered && dissolve_near());
        }
        // A license test's end: the picture fades out and in round its staff coming out (race +0xCF54); its replay's fades out
        // with it and ends there.
        if (const float b = demonstrating() || (replaying_ && !rerun_) || menu_scene_ ? 1.0f : world_->license_brightness(); b < 1)
            ui.fill(rect.x, rect.y, rect.w, rect.h, Color{0, 0, 0, u8(std::lround((1 - b) * 255))});
        if (net_) label_cars(cars, pose, rect);
        // The in-car view's rear-view mirror at the top (❓ its place, (190, 18) 259 x 63 of the
        // 640 x 480 picture, measured on the original's in-car view): not in replays, demonstrations, under the results pages, the opening
        // shots (a standing start's or a rolling start's TV cameras), B-spec or looking back.
        // Ours: a custom camera with its mirror on, where the player put it, at its size: from the in-car view, looking back.
        race::ViewPose pit;
        const gt3r::race::CustomCamera* own = custom();
        const bool mirror = mount_ == race::DriveCamera::kInCar ? !camera_.aside() : own && own->mirror;
        if (mirror && !world_->pit_camera(focus(), pit) && !finish_view() && !replaying_ && !demonstrating() && (!flow_.player_finished() || editing_) && !menu_scene_ && !watched_ && !start_camera_.active() && !opening_tv() && !look_back && !setup_.look_back) {
            race::ViewPose from = pose;
            if (own) {
                const size_t f = std::min(focus(), cars.size() - 1);
                from = camera_.pose(cars[f], world_->visual(f).body_matrix(cars[f]), world_->visual(f).mounts(), race::DriveCamera::kInCar, false);
            }
            world_->render_mirror(ui, mirror_rect(own), cars, from, 0, -1, race::kMirrorZoom);
        }
    }

    // The rear-view mirror's place (❓ the in-car view's, (190, 18) 259 x 63 of the 640 x 480 picture, measured on the original's
    // in-car view); a custom camera's: its centre a share of that picture, at its size.
    static SDL_FRect mirror_rect(const gt3r::race::CustomCamera* own) {
        const SDL_FRect c = RaceHud::canvas(-1); // (at the top of a picture narrower than 4:3)
        const float k = c.h / 480.0f;
        SDL_FRect r{c.x + 190 * k, c.y + 18 * k, 259 * k, 63 * k};
        if (own) {
            r.w = std::min(r.w * own->mirror_size, c.w), r.h = std::min(r.h * own->mirror_size, c.h);
            r.x = std::clamp(c.x + own->mirror_x * c.w - r.w / 2, c.x, c.x + c.w - r.w);
            r.y = std::clamp(c.y + own->mirror_y * c.h - r.h / 2, c.y, c.y + c.h - r.h);
        }
        return r;
    }
    // The camera editor's scene: the race held still, its own HUD and mirror drawn as they would be (no results).
    void set_editing(bool on) { editing_ = on; }
    // The followed car drawn rolled this far about its length (radians, + right side down), the camera with it.
    void set_rock(float angle) { rock_ = angle; }
    // Nothing heard (the camera editor's race).
    void silence() {
        if (audio::RaceSound* sound = world_->sound()) sound->set_music_on(false);
        world_->pause_sound(true);
    }

    // Where the followed car's driver sits across it: its figure's seat (metres right of the centre line); none without a figure.
    std::optional<float> driver_x() const {
        const std::vector<race::posture::Cockpit>& seats = world_->visual(focus()).cockpits();
        if (seats.empty()) return std::nullopt;
        return seats[0].seat.x.host();
    }

    // How a VR headset's eyes sit in the race's view (race_vr.h): only the car's own views while the player drives; none for the
    // opening shots, the trackside and pit cameras, replays, demonstrations, the menus' scene, B-spec and a test's end.
    std::optional<race::VrSeat> stereo_seat() {
        race::ViewPose pit;
        if (replaying_ || demonstrating() || menu_scene_ || watched_ || start_camera_.active() || opening_tv() || finish_view() || mount_ == kTvView || world_->pit_camera(focus(), pit))
            return std::nullopt;
        if (const gt3r::race::CustomCamera* c = custom()) // (a custom camera: its mount's)
            return c->mount == gt3r::race::CustomCamera::Mount::Incar ? race::VrSeat::InCar : c->mount == gt3r::race::CustomCamera::Mount::Follow ? race::VrSeat::Chase : race::VrSeat::OnCar;
        return race::DriveCamera::in_car(mount_) ? race::VrSeat::InCar : race::DriveCamera::chase(mount_) ? race::VrSeat::Chase : race::VrSeat::OnCar;
    }

    // Where each car is in the picture (an online race's names): a point over its roof.
    void label_cars(std::span<const race::CarState> cars, const race::ViewPose& pose, const SDL_FRect& rect) {
        labels_.clear();
        const float ty = std::tan(pose.fovy(rect.w / std::max(rect.h, 1.0f)) * 0.5f), tx = ty * rect.w / std::max(rect.h, 1.0f);
        for (size_t i = 0; i < cars.size(); ++i) {
            gt3r::OnlineRaceLabel l;
            l.car = i;
            const RVec v = pose.view.transform_point({cars[i].position.x, cars[i].position.y + 1.6f, cars[i].position.z});
            l.distance = -v.z;
            if (v.z < -1.0f && std::fabs(v.x) < -v.z * tx * 1.05f && std::fabs(v.y) < -v.z * ty) {
                l.x = rect.x + rect.w * 0.5f * (1 + v.x / (-v.z * tx)), l.y = rect.y + rect.h * 0.5f * (1 - v.y / (-v.z * ty));
                l.seen = true;
            }
            labels_.push_back(l);
        }
    }
    const std::vector<gt3r::OnlineRaceLabel>& labels() const { return labels_; }

    // A license test's or mission's end by its rules (DynamicsConductorLicense::vf15 -> the judge 0x3F8D70,
    // docs/formats/race_flow.md "The license tests' rules"), each step from the start signal until the
    // player's car's run ends:
    // - a test of kind 1 ends when all four wheels are in the stopping box (triangles flagged bit 2, the
    //   wheel ground record's +0x33 bit 2 that 0x3F91F0 reads) and the car is slower than 0.2778 m/s (1 km/h), timed that
    //   share of a step in;
    // - it fails (no time) when every wheel on the ground is on a material off the course (but on the
    //   loose courses) or on the pit lane, on a wall hit or car hit over the test's limits, on a cone
    //   touched where the test counts none, or (kind 6) when the car leads the race;
    // - a test that counts cones ends, timed, when that many are knocked down.
    void judge_license() {
        if (flow_.hold_left() > 0 || flow_.player_finished()) return;
        if (setup_.conductor == race::Conductor::Mission) return; // (its virtuals 46 and 47 answer 0 and its hits are a race's, 0x35FCC8: nothing fails it)
        const race::CarState& c = world_->cars()[0];
        const race::LicenseRules& r = judge_.rules();
        if (gt3_road_ && flow_.steps_since_start() < 0) return;
        if (const std::optional<float> share = (r.kind == 1 || !r.any()) && stop_area_ ? race::stopped_in_box(c, release_) : std::nullopt) {
            flow_.finish_now(0, *share);
            license_failed_ = false;
            return;
        }
        // Prologue's courses (Gran Turismo 3's roads): the judge's own rules (its DynamicsConductorLicense is Gran Turismo 4's,
        // 0x3C1318 = 0x3F8D70, with its own rows: LicenseRules from them), its own surfaces and pit zone (license_prologue.h).
        if (gt3_road_) {
            // (the judge runs within the race's step: the cones it counts and the car's place are the last step's)
            const race::LicenseStep s = race::prologue::license_step(c, judge_road_, setup_.course_kind, world_->car_mass(0), cones_met_);
            cones_met_ = world_->gadget_contacts(0);
            if (judge_.step(s) != race::LicenseFail::None) {
                LOG_INFO("Drive: the test failed (%s) at %.3f s",
                         judge_.fail() == race::LicenseFail::OffCourse ? "off the course" : judge_.fail() == race::LicenseFail::Hit ? "hit" : "judge",
                         double(flow_.time_ms()) / 1000);
                flow_.finish_now(0);
                license_failed_ = true, fail_orbit_deg_ = fail_orbit_prev_ = 0;
                return;
            }
            if (judge_.cones_done()) flow_.finish_now(0, 1); // (the clock + 50)
            // (0x3C1318's end: a lead held for the rules' seconds ends the run)
            judge_.count_time(graded_place_ == 1);
            if (judge_.seconds_left() == 0) flow_.finish_now(0, 1);
            return;
        }
        const sim::Session* session = world_->session();
        race::LicenseStep s = session && session->gt4_rules() ? race::license_step(*session, setup_.course_kind, cones_met_)
            : race::license_step(c, [this](u8 m) { return world_->soft_material(m); }, setup_.course_kind, world_->car_mass(0), cones_met_);
        if (release_ == sim::Release::OnlineTest) judge_road_.online_step(s, judge_v_, c.course_v);
        judge_v_ = c.course_v;
        cones_met_ = world_->gadget_contacts(0); // (the cones move after the race's step: what they met is judged in the next)
        // A cone's contact is heard (kind 2, clash4) only while the test counts cones knocked down (the
        // rule block's +0x46 not 0: 0x350328 asks 0x35DF00).
        if (!page_demo_ && r.pylons > 0 && s.cones > 0)
            if (audio::RaceSound* sound = world_->sound()) sound->contact(0, 2, world_->gadget_impulse(0));
        if (judge_.step(s) != race::LicenseFail::None) {
            LOG_INFO("Drive: the test failed (kind %d: wall %.2f, car %.2f, cones %d, wheels off %d, pit %d) at %.3f s", int(judge_.fail()), double(s.wall_hit),
                     double(s.car_hit), s.cones, s.wheels_off, s.wheels_pit, double(flow_.time_ms()) / 1000);
            flow_.finish_now(0);
            license_failed_ = true, fail_orbit_deg_ = fail_orbit_prev_ = 0;
            return;
        }
        // Kind 6: the car may not lead. 0x3F8F00 reads +0x5B3 before this step's sort.
        if (r.kind == 6 && world_->car_count() > 1 && graded_place_ == 1) {
            LOG_INFO("Drive: the test failed (kind 6, leading) at %.3f s", double(flow_.time_ms()) / 1000);
            flow_.finish_now(0);
            license_failed_ = true, fail_orbit_deg_ = fail_orbit_prev_ = 0;
            return;
        }
        if (s.cones && r.pylons > 0 && SDL_getenv("GT4R_RUN_LOG"))
            LOG_INFO("Drive: cone count %d/%d at step %d", judge_.cones(), r.pylons, shown_steps_);
        if (judge_.cones_done()) flow_.finish_now(0, 1); // (at the step's end: the clock + 50)
    }
    // A Gran Turismo 4 test over, by the judge (the stop in the box, a failure, the cones counted), its goal or the line
    // (0x3F8AB0 / 0x3F8980): the car's driver takes the player's car as the test asks (it stops, coasts down or drives on),
    // the computer's cars drive on (0x3F88E8). Prologue's: license_prologue.h.
    // Whether a finished license run meets at least bronze (0x3F8AB0: an unset target holds 0x157529FF).
    bool license_passed(s64 ms) const {
        for (int k = 0; k < 3; ++k)
            if (setup_.targets[k] <= 0 || ms <= setup_.targets[k]) return true;
        return false;
    }
    void end_test() {
        if (gt3_road_ || !is_license(setup_.sequence) || !flow_.player_finished() || run_ended_) return;
        run_ended_ = true;
        // A demonstration's finish: its jingle (the license tests' display, 0x3BD330, posts 0x14 in mode 2: license_gold, coffee_goal).
        if (demonstrating() && !page_demo_ && !license_failed_)
            if (audio::RaceSound* sound = world_->sound()) sound->finish();
        const int mode = license_end_mode();
        LOG_INFO("Drive: the test's end: the car %s (mode %d)", mode == 1 ? "coasts down" : mode == 2 ? "brakes to a stop" : "drives on", mode);
        world_->finish_car(0, true, mode);
        // A run ended with a passing time posts it to the display's lap line with its diff to the visit's best
        // (0x3F8AB0 -> 0x35E740 -> 0x35E550 -> 0x3C0CC8 -> 0x3BB8C8), for both solo tests and kind 6 pace-car tests.
        const s64 ms = flow_.run_ms(0);
        if (!license_failed_ && ms > 0) {
            event_steps_ = 0, license_line_ms_ = ms, split_steps_ = -1;
            event_gap_ms_ = 0, event_gap_car_ = -1, event_to_best_ = false;
            const bool timed_test = world_->car_count() <= 1 || flow_.setup().test_kind == 6;
            if (timed_test && license_passed(ms) && !replaying_ && !demonstrating() && !watched_) {
                if (const std::optional<s64> d = best_run_.finish_diff(ms)) event_to_best_ = true, event_gap_ms_ = *d;
                best_run_.finish(ms);
            }
        }
    }
    s64 license_line_ms_ = -1; // the time a license test's end posted to the lap line (-1: a lap's)
    // A machine test at its goal (DynamicsConductorMachineTest::vf23 0x3F6C30): the car's top speed (car +0x6CC, the most of it
    // and the speed now), the car's driver takes it (0x343D78 with 1: it coasts down and stops); the 400 m and 1000 m tests post
    // the run's time to the lap line (0x35E550), the top speed test its top speed (0x35E7C0: the race entry's +0x3464, a
    // RaceDisplaySpeedEvent of the speed in the display's unit x 10, 0x472940, truncated, at most 9,999).
    void end_machine_test() {
        machine_speed_ = world_->car_max_speed(0);
        LOG_INFO("Drive: the machine test's goal: %lld ms, top speed %.2f km/h", (long long)flow_.run_ms(0), double(machine_speed_.host() * 3.6f));
        world_->finish_car(0, false, 1);
        event_steps_ = 0, split_steps_ = -1, license_line_ms_ = -1, machine_line_.clear();
        if (setup_.machine_test != 3) license_line_ms_ = flow_.run_ms(0);
        else machine_line_ = "speed";
    }
    std::string machine_line_; // the top speed test's line ("speed": made by the display's unit)
    gt3r::ee::F machine_speed_;
    gt3r::ee::F machine_speed() const { return machine_speed_; }
    // How the player's car's run ends as the test is over (race::license_end_mode, race::license_fail_mode).
    int license_end_mode() const {
        const race::LicenseRules& r = judge_.rules();
        const bool japan = release_ == sim::Release::Japan;
        if (!license_failed_) return race::license_end_mode(r, false, japan);
        return race::license_fail_mode(r, judge_.fail() != race::LicenseFail::None ? judge_.fail() : race::LicenseFail::Kind6, japan);
    }
    const race::LicenseJudge& license_judge() const { return judge_; }
    // A series' last race has its own jingles.
    void set_last_race(bool last) { last_race_ = last; }
    // A license test's result, once: its jingle.
    void license_sound(int grade) {
        if (std::exchange(license_sounded_, true)) return;
        if (audio::RaceSound* sound = world_->sound()) sound->license_result(grade);
    }
    bool license_failed() const { return license_failed_; }
    int graded_place() const { return graded_place_; }
    // A license test's replay runs its result again (the recording's): the grade's jingle once as the result comes, as in the run.
    void license_replay_sound(int grade) {
        if (!replaying_ || page_replay_ || !rerun_ || world_->license_outcome() == 0 || std::exchange(replay_sounded_, true)) return;
        if (audio::RaceSound* sound = world_->sound()) sound->license_result(grade);
    }
    // The scene's men come out in the step the world (a step ahead of the picture) has run: the replay ends before it.
    bool license_replay_over() const { return rerun_ && world_->license_state() >= 2; }

    // A license test on a road whose goal distance (Gran Turismo 3's road header +0x1C, Prologue's courses) lies inside the
    // lap and that has no stopping box: the test ends where the lap's progress crosses it after the line (the line counter
    // at least 1), the time taken that share of the step (Gran Turismo 3's section test; ❓ Prologue's own judge not read:
    // its test 2 on L_fisco6, 203 m from the line, has the gold time 0'12.180).
    void judge_goal() {
        if (goal_v_ <= 0 || stop_area_ || flow_.steps_since_start() < 0 || flow_.player_finished()) return;
        const float v = world_->cars()[0].course_v;
        // (on the test's last lap: lesson 1 runs two, RACE +0x29)
        const int last = std::max(1, setup_.laps);
        if (flow_.car(0).counter >= last && goal_prev_ >= 0 && goal_prev_ < goal_v_ && goal_v_ <= v && v - goal_prev_ < 100)
        {
            flow_.finish_now(0, (goal_v_ - goal_prev_) / std::max(v - goal_prev_, 1e-4f));
            LOG_INFO("Drive: the license test's goal at %.1f m: %.3f s", double(goal_v_), double(flow_.car(0).finish_units) / 3000.0);
        }
        goal_prev_ = flow_.car(0).counter >= 1 ? v : -1;
    }

    // The wrong-way sign (0x3C0878, 0x3C0038): up while the player's car goes back along the course over 5 km/h, touching nothing;
    // down when it goes on, or under 3 km/h.
    void step_wrong_way(bool driven) {
        const race::CarState& c = world_->cars()[0];
        const float v = std::sqrt(c.velocity.x * c.velocity.x + c.velocity.y * c.velocity.y + c.velocity.z * c.velocity.z);
        race::step_wrong_way(wrong_way_, wrong_prev_, c.course_v, world_->lap_length(), v, c.contact_kind, flow_.holding(),
                             driven || flow_.player_finished() || handing_over());
    }
    bool wrong_way() const { return wrong_way_; }

    // Before a step: the cars and the cameras as they are, for the frames shown before the next.
    void keep_previous() {
        const std::span<const race::CarState> now = shown();
        prev_cars_.assign(now.begin(), now.end());
        ghost_prev_ = ghost_now_;
        camera_prev_ = camera_, start_prev_ = start_camera_;
        tv_prev_ = tv_pose_, tv_prev_valid_ = tv_valid_;
        fail_orbit_prev_ = fail_orbit_deg_;
        view_cut_ = false;
    }
    // The camera at the last step but one (its cameras as they were then, on the cars as they were).
    race::ViewPose previous_pose(bool look_back) {
        std::swap(camera_, camera_prev_), std::swap(start_camera_, start_prev_), std::swap(tv_pose_, tv_prev_), std::swap(tv_valid_, tv_prev_valid_);
        std::swap(fail_orbit_deg_, fail_orbit_prev_);
        before_ = true;
        const race::ViewPose p = current_pose(prev_cars_, look_back);
        before_ = false;
        std::swap(camera_, camera_prev_), std::swap(start_camera_, start_prev_), std::swap(tv_pose_, tv_prev_), std::swap(tv_valid_, tv_prev_valid_);
        std::swap(fail_orbit_deg_, fail_orbit_prev_);
        return p;
    }

    // The player's car's metres to the line before its first crossing (for the log).
    float to_line_raw() const {
        const race::CarState& c = world_->cars()[0];
        const float len = world_->lap_length();
        return len > 0 && c.course_v > len * 0.5f ? len - c.course_v : 0.0f;
    }
    bool opening_was_ = false;
    // A rolling start: the player's car's metres to the line before it takes it (-1: none, or past it).
    float to_line() const {
        if (!handing_over() || setup_.skip > 0) return -1;
        const race::CarState& c = world_->cars()[0];
        const float len = world_->lap_length();
        if (!(len > 0)) return -1;
        return c.course_v > len * 0.5f ? len - c.course_v : (c.lap < 0 ? len - c.course_v : 0.0f);
    }
    // A rolling start's opening: the course's TV cameras show the field while the followed car is held to the
    // start's pace, more than 3 s at the start's speed short of the line (the camera manager's state 4 from
    // 0x3FD620, which asks the car's pace 0x3F7880); then the race's own view. ✔ The original's Tsukuba start:
    // the player's view about 1.5 s after the clock starts and 4.2 s before he takes the line.
    bool opening_tv() const {
        if (handing_over() && setup_.skip <= 0)
            if (const std::optional<bool> held = world_->held_to_pace(0)) return *held;
        return setup_.start_speed > 0 && setup_.start_kind != 3 && to_line() > 3 * setup_.start_speed;
    }
    // A race of A-spec points (0x39C4C8: the single race, the missions, Gran Turismo mode's events, with other cars), and the
    // points taken in it (0x3C1220): the race's when the player leads at its end and the B-spec driver drove none of it
    // (SCPS-17001 v1.05's 0x3BA528: whoever drove; its cars keep no B-spec distance).
    bool aspec_race() const {
        // (the race's mode, vf42: 1, 10, 13 and 14; a championship's Free Qualify is a free practice, mode 12)
        return world_->car_count() > 1 && !setup_.qualify && (setup_.sequence == "single_race" || setup_.sequence == "mission" || setup_.sequence == "solo_event" || setup_.sequence == "championship");
    }
    int aspec_taken() const {
        return aspec_race() && flow_.player_finished() && flow_.place(0) == 1 && (bspec_distance_ <= 0 || release_ == sim::Release::Japan) ? world_->aspec_points(setup_.sequence == "mission") : 0;
    }

    // A rolling start before the player's car takes the line: it is driven for him.
    bool handing_over() const {
        if (replaying_ || menu_scene_ || flow_.steps_since_start() >= 0) return false;
        if (world_->simulated() && world_->computer_drivers() && !world_->course().road().gtrw) return world_->rolling(0);
        return flow_.setup().start == race::StartType::Rolling;
    }

    // The replay cameras' shot this step (once a step: their dampers and springs move a step at a
    // time); a cut with a dissolve starts it. They run on under the car's own cameras in a replay, whose
    // view their cuts leave alone: the camera still moves between steps with the cars, and no dissolve.
    void step_tv(const race::CarState& car, size_t index = 0) {
        const render::Mat4 body = world_->visual(index).body_matrix(car);
        tv_valid_ = replay_camera_.pose(replay_script_, car, body, tv_pose_, [&](const render::Mat4& view) { return world_->nearest_depth(index, car, view); });
        const bool shown = pit_shows_ == PitView::None && !(viewing() && view_.ride_on());
        view_cut_ = view_cut_ || (shown && (replay_camera_.cut() || tv_valid_ != tv_prev_valid_));
        if (const float d = replay_camera_.cut_dissolve(); d > 0 && shown) begin_dissolve(int(std::lround(d * float(steps_a_second()))));
        step_dissolve();
        // GT4R_LENS_LOG=<n>: the replay camera's place and lens every n steps.
        if (const char* every = SDL_getenv("GT4R_LENS_LOG"); every && std::atoi(every) > 0 && tv_valid_ && ++lens_steps_ % size_t(std::atoi(every)) == 0)
            LOG_INFO("Drive: lens at d %.1f: %.2f degrees, eye (%.1f, %.1f, %.1f), car (%.1f, %.1f), focus %.2f f/%.1f%s%s, record %.1f", double(car.course_v), double(tv_pose_.fov) * 57.29578, double(tv_pose_.eye.x),
                     double(tv_pose_.eye.y), double(tv_pose_.eye.z), double(car.position.x), double(car.position.z), double(tv_pose_.focus), double(tv_pose_.f_number),
                     tv_pose_.depth_of_field ? " dof" : "", tv_pose_.haze ? " haze" : "", replay_camera_.record() ? double(replay_camera_.record()->start) : -1.0);
    }
    // The pit's camera and the view down the rest of the lane after it take over from the race's view and give way to it with
    // a dissolve (0x377898, 0x377A60; back, the race's own); the pit camera's cuts are cuts.
    // A replay from the log steps the pit scene with the race. A film or a replay of states alone has no such scene.
    using PitView = race::DiveDirector::PitView;
    bool pit_views() const { return (!replaying_ || rerun_) && !menu_scene_; }
    PitView pit_view(size_t car, int& cut) const {
        race::ViewPose pose;
        if (world_->pit_camera(car, pose, false, &cut)) return PitView::Stop;
        const bool course = viewing() ? !view_.ride_on() : mount_ == kTvView;
        return course && world_->pit_leaving_view(car) >= 0 ? PitView::Exit : PitView::None;
    }
    int pit_leaving() const {
        if (pit_shows_ != PitView::Exit) return -1;
        return diving() ? race::DriveCamera::kInCar : world_->pit_leaving_view(focus());
    }
    void step_pit_view(size_t f) {
        int cut = 0;
        const PitView shows = pit_views() ? pit_view(f, cut) : PitView::None;
        if (shows != pit_shows_) view_cut_ = true, begin_dissolve(int(std::lround(race::kRaceDissolveSeconds * float(steps_a_second()))));
        else if (shows == PitView::Stop && cut != pit_cut_) view_cut_ = true;
        pit_shows_ = shows, pit_cut_ = cut;
    }
    PitView pit_shows_ = PitView::None;
    int pit_cut_ = 0;
    void clear_dissolve() { snapshot_ = false, dissolve_total_ = dissolve_left_ = 0; }
    void begin_dissolve(int steps) {
        if (steps <= 0) return;
        snapshot_ = true;
        dissolve_total_ = dissolve_left_ = steps;
    }
    void step_dissolve() {
        if (dissolve_left_ > 0 && !snapshot_) --dissolve_left_;
        if (dissolve_left_ == 0) dissolve_total_ = 0;
    }

    // A Gran Turismo 4 test failed by its rules: CameraFinishType1 (0x37CC58 starts it at 0 degrees, 0x37CCA8 steps it): 4 m from
    // the car's drawn point, 30 degrees above it, turning about it half a degree a step from the course's +z, a lens of 65 degrees.
    // The results page puts it on (0x3E1E10 → 0x3E1FB0 → 0x3720A0, mode 6) on event 10 with the result word not 0: the rule
    // failure's end (0x3F8980 sets it to -1), not a slow finish's.
    bool license_fail_view() const { return !gt3_road_ && is_license(setup_.sequence) && license_failed_ && flow_.player_finished() && !replaying_ && !menu_scene_; }
    race::ViewPose fail_orbit_pose(const race::CarState& me) const {
        race::ViewPose p;
        const RVec c{me.position.x, me.position.y, me.position.z};
        constexpr float kDeg = 3.14159265f / 180;
        p.view = render::translate({0, 0, -4}) * render::rotate_x(30 * kDeg) * render::rotate_y(fail_orbit_deg_ * kDeg) * render::translate(c * -1.0f);
        p.eye = c + render::rotate_y(-fail_orbit_deg_ * kDeg).transform_point(render::rotate_x(-30 * kDeg).transform_point({0, 0, 4}));
        p.fov = 65 * kDeg;
        return p;
    }
    float fail_orbit_deg_ = 0, fail_orbit_prev_ = 0;

    // Prologue's license test ended: the camera circles the car (race/start_camera_prologue.h).
    bool finish_view() const { return gt3_road_ && finish_camera_.distance > 0 && is_license(setup_.sequence) && flow_.player_finished() && !replaying_ && !menu_scene_; }

    // Camera mods (docs/OVERLAYS.md in the engine, on_camera): offline single-view races, watched races and replays. The
    // change is the picture's only: the cameras' own state and the simulation never see it.
    void mod_camera(race::ViewPose& pose, std::span<const race::CarState> cars, float blend) {
        namespace overlay = gt3r::overlay;
        if (!app_ || !mod_visuals_allowed_ || net_ || setup_.online || menu_scene_ || page_demo_ || setup_.eye || cars.empty() ||
            !app_->overlays.camera_active()) {
            mod_camera_cut_ = true;
            return;
        }
        const size_t f = focus() < cars.size() ? focus() : 0;
        const race::CarState& me = cars[f];
        const race::CarVisual& v = world_->visual(f);
        overlay::Camera c;
        c.view = mod_view_;
        c.mode = replaying_ ? overlay::Mode::Replay : watched_ || demonstrating() ? overlay::Mode::Watch : overlay::Mode::Drive;
        c.cut = mod_camera_cut_ || view_cut_; // (a new shot or view, a seek, the race again)
        mod_camera_cut_ = false;
        // The picture's time: the step shown, less the part of a step still to come.
        const double hz = std::max(1, steps_a_second());
        c.time = (replaying_ ? double(replay_at_) / hz : world_->run_time()) - double(1 - blend) / hz;
        c.eye = pose.eye, c.view_matrix = pose.view, c.fov = pose.fov;
        if (std::string_view(mod_view_) == "trackside") c.zoom = replay_camera_.zoom(); // (car shots only take it)
        c.focus = int(f + 1);
        c.body = v.body_matrix(me);
        c.box_lo = v.bounds_min(), c.box_hi = v.bounds_max();
        c.velocity = {me.velocity.x, me.velocity.y, me.velocity.z};
        c.has_wheels = true;
        for (size_t i = 0; i < 4; ++i) c.wheels[i] = {me.wheels[i].travel, me.wheels[i].on_ground};
        overlay::CameraPose out;
        if (app_->overlays.camera(c, out)) pose.eye = out.eye, pose.view = out.view, pose.fov = out.fov;
    }
    // The screen's camera editor, free photo mode and benchmark keep the game's own views.
    void allow_mod_visuals(bool on) { mod_visuals_allowed_ = on; }
    bool mod_camera_cut_ = true, mod_visuals_allowed_ = false;
    const char* mod_view_ = "other"; // (current_pose's view for the mods: overlay::Camera::view)

    // The camera now: the opening shots, the replay cameras, or the car's view.
    race::ViewPose current_pose(std::span<const race::CarState> cars, bool look_back) {
        const size_t f = focus() < cars.size() ? focus() : 0;
        const race::CarState& me = cars[f];
        const render::Mat4 body = world_->visual(f).body_matrix(me);
        race::ViewPose pose;
        const int leaving = pit_leaving();
        const int view = viewing() && view_.ride_on() ? view_.mount()
                         : leaving >= 0                ? leaving
                         : replaying_ || demonstrating() || (menu_scene_ && preview_ && guide_ != 1) || (!menu_scene_ && opening_tv()) ? kTvView
                                                                                                                                : mount_;
        const char* name = "other";
        bool posed = menu_scene_ && (!preview_ || guide_ == 1) && scenic_.pose(pose);
        // (A scenic shot too is focused on the screen's car, behind it or not: 0x37C800.)
        if (posed && pose.depth_of_field) pose.focus = std::max(std::clamp(world_->nearest_depth(f, me, pose.view) + 0.7f, 0.001f, 100000.0f), race::least_focus(pose.fov * 57.29578f));
        // (Cross leaves a replay's start shots for the car's own cameras: 0x374630.)
        posed = posed || (start_camera_.active() && !(viewing() && view_.ride_on()) && start_camera_.pose(pose, &body, grid_place(f)) && (name = "start"));
        // A license test's staff at the stopping place: their own cameras (RaceLicense virtual 139, 0x4096F8); a test failed by
        // its rules: the camera circling the car.
        if (!posed && !replaying_ && !demonstrating() && !menu_scene_) posed = world_->license_camera(pose, before_);
        if (!posed && license_fail_view()) pose = fail_orbit_pose(me), posed = true;
        // The replay cameras' shot for the car; the chase view where the script has none.
        if (!posed && finish_view()) posed = finish_camera_.pose(RVec{me.position.x, me.position.y, me.position.z}, pose);
        // The pit's own camera from the lane until the car has left its box, over the course's cameras and the car's alike.
        if (!posed && pit_views()) posed = world_->pit_camera(f, pose, before_);
        if (!posed && view == kTvView && tv_valid_) {
            pose = tv_pose_, posed = true;
            const race::ReplayRecord* r = replay_camera_.record();
            name = !r ? "other" : r->looks_at_car() ? "trackside" : r->car_frame() ? "onboard" : "other";
        }
        // Prologue's shots: a lens of A degrees shows 10 / 7 of the width ours does (✔ against the original's start, grid page and
        // trackside shots at Tsukuba: 1.43; 4/3 x 480/448, the angle up its 448 lines).
        if (posed && gt3_road_) pose.fov = 2 * std::atan(std::tan(pose.fov * 0.5f) * 10 / 7);
        // Gran Turismo 4's lenses are the program's angles; a camera other than a car's places moves its near plane by its angle.
        if (posed && !gt3_road_) {
            if (!pose.on_board) pose.near = race::lens_near(pose.fov);
            pose.fov = setup_.monitor.angle(pose.fov);
        }
        // Ours: the player's own camera, its lens as the player set it.
        const gt3r::race::CustomCamera* own = !posed && view == mount_ ? custom() : nullptr;
        if (own) {
            const race::CarVisual& v = world_->visual(f);
            race::DriveCamera::BodyShape shape;
            shape.hood = &v.hood_profile(), shape.lo = v.bounds_min(), shape.hi = v.bounds_max(), shape.wheelbase = v.spec().wheelbase;
            pose = camera_.custom_pose(me, body, v.mounts(), *own, shape, look_back || setup_.look_back);
            posed = true, name = "custom";
        }
        if (!posed) {
            int mount = view == kTvView || race::DriveCamera::custom(view) ? race::DriveCamera::kChase : view;
            const std::vector<race::CameraMount>& mounts = world_->visual(f).mounts();
            const bool own = viewing() && view_.ride_on();
            const bool high = mount == race::DriveCamera::kHighChase; // (at no place of the car's)
            if (own && mount != race::DriveCamera::kChase && !high && (size_t(mount) >= mounts.size() || mounts[size_t(mount)].flags == 0)) mount = race::DriveCamera::kInCar; // (a place the car does not have)
            pose = camera_.pose(me, body, mounts, mount, own ? view_.look_back() : leaving < 0 && (look_back || setup_.look_back));
            if (!gt3_road_) pose.fov = setup_.monitor.angle(pose.fov, !race::DriveCamera::chase(mount) && !race::DriveCamera::in_car(mount));
            using D = race::DriveCamera;
            name = D::in_car(mount) ? "in_car" : mount == D::kChase ? (view == D::kFarChase ? "far_chase" : "chase")
                 : mount == D::kHighChase ? "high_chase" : mount == D::kBumper ? "bumper" : mount == D::kRoof ? "roof" : "other";
        }
        if (!before_) mod_view_ = name;
        if (setup_.eye) {
            const std::array<float, 9>& e = *setup_.eye;
            pose.eye = {e[0], e[1], e[2]};
            pose.view = render::look_at(pose.eye, {e[3], e[4], e[5]}, {e[6], e[7], e[8]});
        }
        return pose;
    }

    // ---- The free photo mode (app/race_free_photo.h): what it asks of the race. Its past: the cars of the last steps shown
    // (shown_past_, a second's, the newest the step shown now), live or in a replay.
    void note_shown_step() {
        const std::span<const race::CarState> now = shown();
        std::vector<race::CarState> cars;
        if (shown_past_.size() > 60) cars = std::move(shown_past_.front()), shown_past_.pop_front(); // (no allocation once full)
        cars.assign(now.begin(), now.end());
        shown_past_.push_back(std::move(cars));
    }
    // The past's last step when it is the step shown (none: no past, or another step shown since).
    std::optional<size_t> free_photo_step() const {
        const std::span<const race::CarState> now = shown();
        if (shown_past_.empty() || shown_past_.back().size() != now.size() || now.empty()) return std::nullopt;
        const race::CarState& a = shown_past_.back()[0];
        if (a.position.x != now[0].position.x || a.position.y != now[0].position.y || a.position.z != now[0].position.z) return std::nullopt;
        return shown_past_.size() - 1;
    }
    // How far back the past reaches, steps.
    float free_photo_earliest() const {
        const std::optional<size_t> s = free_photo_step();
        return s ? -float(*s) : 0.0f;
    }
    // Car `car` `t` steps from the step shown (the steps' states between them).
    race::CarState free_photo_car(size_t car, float t) const {
        const std::span<const race::CarState> now = shown();
        const std::optional<size_t> s = free_photo_step();
        if (!s || t >= 0) return now[car];
        const float at = float(*s) + std::max(t, -float(*s));
        const size_t i0 = size_t(std::floor(at)), i1 = std::min(i0 + 1, *s);
        if (car >= shown_past_[i0].size() || car >= shown_past_[i1].size()) return now[car];
        return race::blend_states(shown_past_[i0][car], shown_past_[i1][car], at - float(i0), step_length());
    }
    std::span<const race::CarState> free_photo_cars(float t) {
        const std::span<const race::CarState> now = shown();
        if (t >= 0 || !free_photo_step()) return now;
        free_blend_.resize(now.size());
        for (size_t i = 0; i < now.size(); ++i) free_blend_[i] = free_photo_car(i, t);
        return free_blend_;
    }
    // Where the ray from `o` along unit `d` first meets car `f`'s body (its opaque triangles), within `max`.
    std::optional<float> car_body_hit(size_t f, const race::CarState& st, const RVec& o, const RVec& d, float max) const {
        const race::CarVisual& v = world_->visual(f);
        if (v.occluder().empty()) return std::nullopt;
        const render::Mat4 body = v.body_matrix(st);
        const RVec at = body.transform_point({0, 0, 0}), rel = at - o;
        const float along = render::dot(rel, d);
        const float reach = render::length(v.bounds_max() - v.bounds_min()) + 1; // (a car well off the ray: not tested)
        if (along < -reach || along > max + reach || render::length(rel - d * along) > reach) return std::nullopt;
        const render::Mat4 to_body = render::inverse(body);
        const RVec a = to_body.transform_point(o), b = to_body.transform_point(o + d * max);
        const float len = render::length(b - a);
        if (len < 1e-6f) return std::nullopt;
        const float t = v.occluder().nearest(a, (b - a) * (1.0f / len), len);
        if (t >= len) return std::nullopt;
        return max * t / len;
    }
    RaceFreePhoto::Race free_photo_race() {
        RaceFreePhoto::Race r;
        r.world = world_.get();
        r.followed = int(focus() < shown().size() ? focus() : 0);
        r.earliest = free_photo_earliest();
        r.draw = [this, moment = world_->animations()](Ui& ui, const SDL_FRect& rect, const race::ViewPose& pose, const RaceWorld::Lens& lens, float t, int opened) {
            auto grade = picture_settings(true).grade();
            if (const gt3r::race::SunParams& env = world_->course().env(); env.has_env && env.grade)
                grade = race::correction_grade(env.grade_g.data(), env.grade_black, env.grade_white, env.saturation, 235), grade.on = true;
            world_->set_grade(grade);
            world_->set_trail(0);
            world_->set_dissolve(false, 0, false);
            race::EffectView fx;
            fx.replay = true;
            world_->set_effects(fx, effect_settings_);
            world_->set_effects_blend(1);
            world_->set_lens(lens);
            world_->set_animations(moment);
            world_->animate_on(opened, free_photo_cars(0));
            world_->render(ui, rect, free_photo_cars(t), pose, focus(), -1);
            world_->set_animations(moment); // (the moment's again: the race goes on from there)
            world_->set_lens(std::nullopt);
        };
        r.car_matrix = [this](int car, float t) {
            const size_t c = size_t(std::max(car, 0)) < shown().size() ? size_t(std::max(car, 0)) : 0;
            return world_->visual(c).body_matrix(free_photo_car(c, t));
        };
        r.hit = [this](const RVec& o, const RVec& d, float max) -> std::optional<std::pair<float, int>> {
            const gt3r::race::Occluder& occ = world_->course().occluder();
            float best = occ.empty() ? max : occ.nearest(o, d, max);
            int car = -1;
            const std::span<const race::CarState> cars = shown();
            for (size_t i = 0; i < cars.size() && i < world_->car_count(); ++i)
                if (const std::optional<float> t = car_body_hit(i, cars[i], o, d, best); t && *t < best) best = *t, car = int(i);
            if (best >= max) return std::nullopt;
            return std::pair<float, int>{best, car};
        };
        const course::Runway* road = &world_->course().road();
        r.ground = [road](float x, float z, float from) -> std::optional<float> {
            float y = 0;
            return road->height_at(x, z, from, y) ? std::optional<float>(y) : std::nullopt;
        };
        return r;
    }
    race::ViewPose free_photo_from() { return current_pose(shown(), false); }

    // ---- The photo pause (app/race_photo.h): what it asks of the race.

    // The followed car's box corner `i` (0 .. 7) in course space, its height and length grown by `up`, `low` and `ahead`.
    RVec photo_corner(size_t f, const race::CarState& me, int i, float up = 1, float low = 0, float ahead = 1) const {
        const race::CarVisual& v = world_->visual(f);
        const render::Mat4 body = v.body_matrix(me);
        const float x = i & 1 ? v.bounds_max().x : v.bounds_min().x, y = i & 2 ? v.bounds_max().y * up : -v.bounds_max().y * low;
        const float z = i & 4 ? v.bounds_min().z * ahead : v.bounds_max().z;
        return body.transform_point({x, y, z});
    }
    // The camera list's makings as the pause opens (0x375C08 -> 0x3FFD10): the followed car, the camera shown, the roadside points
    // that serve the car's stretch of the lap (0x3FDC50: their stretch covers its distance, at most 63).
    race::photo::ShotScene photo_scene(u32 seed) {
        race::photo::ShotScene s;
        const std::span<const race::CarState> cars = shown();
        const size_t f = focus() < cars.size() ? focus() : 0;
        const race::CarState& me = cars[f];
        const race::CarVisual& v = world_->visual(f);
        const render::Mat4 body = v.body_matrix(me);
        s.car = {me.position.x, me.position.y, me.position.z};
        const RVec o = body.transform_point({0, 0, 0});
        RVec right = body.transform_point({1, 0, 0}) - o, back = body.transform_point({0, 0, 1}) - o;
        right.y = back.y = 0;
        if (render::length(right) > 1e-4f) s.right = right * (1 / render::length(right));
        if (render::length(back) > 1e-4f) s.back = back * (1 / render::length(back));
        s.half_width = (v.bounds_max().x - v.bounds_min().x) * 0.5f, s.front = -v.bounds_min().z, s.rear = v.bounds_max().z;
        const race::ViewPose pose = current_pose(cars, false);
        s.eye = pose.eye, s.view = pose.view;
        // (the program's angle of the shot: shown_angle's inverse)
        s.lens = 2 * std::atan(std::tan(pose.fov * 0.5f) * (293.1175f / 426.6667f));
        if (!replay_script_.points.empty()) {
            const float d = replay_script_.distance(me.lap + 1, me.course_v), period = replay_script_.period();
            for (const race::ReplayPoint& p : replay_script_.points) {
                bool covers = p.start <= d && d < p.end;
                for (int k = -1; !covers && period > 0 && k <= 1; k += 2) covers = p.start <= d + float(k) * period && d + float(k) * period < p.end;
                if (covers && s.points.size() < 63) s.points.push_back({p.kind, p.at});
            }
        }
        const course::Runway* road = &world_->course().road();
        s.ground = [road](float x, float z, float from, float& y) { return road->height_at(x, z, from, y); };
        const gt3r::race::Occluder* occ = &world_->course().occluder();
        s.clear = [occ](const RVec& from, const RVec& to) {
            if (occ->empty() || !occ->segment_blocked(from, to)) return to;
            float lo = 0, hi = 1;
            for (int i = 0; i < 20; ++i) {
                const float mid = (lo + hi) * 0.5f;
                (occ->segment_blocked(from, from + (to - from) * mid) ? hi : lo) = mid;
            }
            const float len = render::length(to - from);
            return from + (to - from) * std::max(0.0f, lo - (len > 0 ? 0.15f / len : 0.0f));
        };
        s.seed = seed;
        return s;
    }
    // The race through the photo camera: `ahead` of a step on, the cars between this step's states and the next's (a replay).
    void draw_photo(Ui& ui, const SDL_FRect& rect, const race::ViewPose& pose, const RaceWorld::Lens* lens, const render::DrawOptions::PostGrade& grade, float ahead) {
        std::span<const race::CarState> cars = shown();
        if (ahead > 0 && replaying_ && replay_at_ + 1 < history_.size() && history_[replay_at_ + 1].size() == cars.size()) {
            blended_.resize(cars.size());
            for (size_t i = 0; i < cars.size(); ++i) blended_[i] = race::blend_states(history_[replay_at_][i], history_[replay_at_ + 1][i], std::min(ahead, 1.0f), step_length());
            cars = blended_;
        }
        world_->set_effects_blend(1);
        world_->set_grade(grade);
        world_->set_trail(0);
        world_->set_dissolve(false, 0, false);
        world_->set_lens(lens ? std::optional<RaceWorld::Lens>(*lens) : std::nullopt);
        world_->render(ui, rect, cars, pose, focus(), -1);
        world_->set_lens(std::nullopt);
    }
    // What the finder's middle shows (the manual focus): the scenery along the view, or the followed car's box before it.
    float photo_middle_depth(const RVec& eye, const render::Mat4& view) const {
        const RVec ahead{-view.at(2, 0), -view.at(2, 1), -view.at(2, 2)};
        float near = 0, far = 500;
        const gt3r::race::Occluder& o = world_->course().occluder();
        if (!o.empty() && o.segment_blocked(eye, eye + ahead * far))
            for (int i = 0; i < 24; ++i) {
                const float mid = (near + far) * 0.5f;
                (o.segment_blocked(eye, eye + ahead * mid) ? far : near) = mid;
            }
        const std::span<const race::CarState> cars = shown();
        const size_t f = focus() < cars.size() ? focus() : 0;
        const race::CarVisual& v = world_->visual(f);
        const render::Mat4 body = v.body_matrix(cars[f]);
        const RVec at = body.transform_point({0, 0, 0});
        const RVec ax[3] = {body.transform_point({1, 0, 0}) - at, body.transform_point({0, 1, 0}) - at, body.transform_point({0, 0, 1}) - at};
        const float lo[3] = {v.bounds_min().x, 0, v.bounds_min().z}, hi[3] = {v.bounds_max().x, v.bounds_max().y, v.bounds_max().z};
        float t0 = 0, t1 = far;
        const RVec d = eye - at;
        for (int k = 0; k < 3; ++k) {
            const float p = render::dot(d, ax[k]), q = render::dot(ahead, ax[k]);
            if (std::fabs(q) < 1e-5f) {
                if (p < lo[k] || p > hi[k]) t1 = -1;
                continue;
            }
            float a = (lo[k] - p) / q, e = (hi[k] - p) / q;
            if (a > e) std::swap(a, e);
            t0 = std::max(t0, a), t1 = std::min(t1, e);
        }
        return t0 <= t1 && t1 > 0 ? std::max(t0, 0.1f) : far;
    }
    // Where course space is carried by the followed car from the step shown to the next (a replay's): L1 + Cross's recomposing.
    std::optional<render::Mat4> photo_car_motion() const {
        if (!replaying_ || replay_at_ + 1 >= history_.size()) return std::nullopt;
        const size_t f = focus() < history_[replay_at_].size() ? focus() : 0;
        if (f >= history_[replay_at_ + 1].size()) return std::nullopt;
        const race::CarVisual& v = world_->visual(f);
        return v.body_matrix(history_[replay_at_ + 1][f]) * render::inverse(v.body_matrix(history_[replay_at_][f]));
    }
    // Whether a point is in the followed car's box grown by `margin` (0x3FDD60: across and along, and up from its floor).
    bool photo_in_car(const RVec& point, float margin) const {
        const std::span<const race::CarState> cars = shown();
        const size_t f = focus() < cars.size() ? focus() : 0;
        const race::CarVisual& v = world_->visual(f);
        const render::Mat4 body = v.body_matrix(cars[f]);
        const RVec o = body.transform_point({0, 0, 0});
        const RVec d = point - o;
        const RVec ax[3] = {body.transform_point({1, 0, 0}) - o, body.transform_point({0, 1, 0}) - o, body.transform_point({0, 0, 1}) - o};
        const float lo[3] = {v.bounds_min().x - margin, std::min(0.0f, v.bounds_min().y), v.bounds_min().z - margin};
        const float hi[3] = {v.bounds_max().x + margin, v.bounds_max().y + margin, v.bounds_max().z + margin};
        for (int k = 0; k < 3; ++k) {
            const float len = render::length(ax[k]), p = len > 0 ? render::dot(d, ax[k]) / (len * len) : 0;
            if (p < lo[k] || p > hi[k]) return false;
        }
        return true;
    }
    // The focus on the followed car by itself (0x3FD3D8): where its nearest point blurs by 1/960 of the picture (photo::auto_focus).
    std::optional<float> photo_car_focus(const render::Mat4& view, float f_number, float fov_degrees) const {
        const std::span<const race::CarState> cars = shown();
        const size_t f = focus() < cars.size() ? focus() : 0;
        const float nearest = world_->nearest_depth(f, cars[f], view);
        if (!(nearest > 0)) return std::nullopt;
        return std::max(photo::auto_focus(std::max(nearest, 0.1f), f_number, 1.0f / std::tan(fov_degrees * 0.5f * 3.14159274f / 180.0f)), 0.1f);
    }
    // Where the followed car is in the photo (0x3785D0): its box a little longer and taller, in -1 .. 1; none out of the picture.
    std::optional<menu::JpegPicture::Focus> photo_car_frame(const render::Mat4& view, float px, float py) const {
        const std::span<const race::CarState> cars = shown();
        const size_t f = focus() < cars.size() ? focus() : 0;
        float x0 = 10, x1 = -10, y0 = 10, y1 = -10;
        for (int i = 0; i < 8; ++i) {
            const RVec e = view.transform_point(photo_corner(f, cars[f], i, 1.4f, 0.15f, 1.6f));
            const float w = -e.z;
            float x = e.x * px, y = e.y * py;
            if (w < 0.001f) x = x < 0 ? -1.0f : x > 0 ? 1.0f : x, y = y < 0 ? -1.0f : y > 0 ? 1.0f : y;
            else x /= w, y /= w;
            x = std::clamp(x, -10.0f, 10.0f), y = std::clamp(y, -10.0f, 10.0f);
            x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        }
        auto outside = [](float lo, float hi) { return hi <= -1 || 1 <= lo; };
        if (outside(x0, x1) || outside(y0, y1)) return std::nullopt;
        menu::JpegPicture::Focus r;
        r.x0 = std::max(x0, -1.0f), r.x1 = std::min(x1, 1.0f), r.y0 = std::max(y0, -1.0f), r.y1 = std::min(y1, 1.0f);
        r.x = (r.x0 + r.x1) * 0.5f, r.y = (r.y0 + r.y1) * 0.5f;
        return r;
    }
    // The race's part of a film (0x33A2A0, 0x33A018): the course, the race's kind, its cars (label, paint set and number), each
    // frame's cars as the car models' sponsors give them (the step shown's, the next's). `paint_set`: a car's paints' label.
    void photo_film(photo::film::Film& f, const std::string& kind, const std::function<std::string(const std::string&)>& paint_set) const {
        f.course = world_->setup().course, f.kind = kind;
        f.cars.clear();
        for (size_t i = 0; i < world_->car_count() && i < world_->setup().entries.size(); ++i) {
            const auto& e = world_->setup().entries[i];
            photo::film::Car c;
            c.label = e.label, c.paint = paint_set(e.label), c.b = u8(e.paint);
            f.cars.push_back(std::move(c));
        }
        const std::span<const race::CarState> now = shown();
        const std::span<const race::CarState> next =
            replaying_ && replay_at_ + 1 < history_.size() && history_[replay_at_ + 1].size() == now.size() ? std::span<const race::CarState>(history_[replay_at_ + 1]) : now;
        for (size_t k = 0; k < f.frames.size() && k < 2; ++k) {
            photo::film::Frame& fr = f.frames[k];
            fr.cars.clear();
            for (size_t i = 0; i < f.cars.size() && i < now.size(); ++i) {
                photo::film::CarFrame c;
                c.params = k == 0 ? photo::film::params_of(now[i]) : photo::film::params_of(next[i], &now[i]);
                // The driver's and the co-driver's figures in course space, about the figure's place (DRVR / NAVI).
                const race::CarState& st = k == 0 ? now[i] : next[i];
                for (size_t seat = 0; seat < 2; ++seat)
                    if (const std::optional<race::posture::Skeleton> sk = world_->driver_skeleton(i, seat))
                        (seat ? c.navigator : c.driver) = photo::film::figure_payload(*sk, c.params.ground_at, st.right, st.up, st.forward);
                if (k == 1) c.skids = Bytes{0, 0, 0}; // (SMOK: none kept here)
                fr.cars.push_back(std::move(c));
            }
        }
        // The last frame's cones and boards (GDGT) and particle emitters (PTCL), as the original writes them after the cars.
        if (!f.frames.empty()) {
            std::vector<photo::film::GadgetSlot> slots(photo::film::kGadgetSlots);
            const std::vector<race::GadgetBodies::Body>& bodies = world_->gadget_bodies().bodies();
            for (size_t i = 0; i < bodies.size() && i < slots.size(); ++i) {
                const race::GadgetBodies::Body& b = bodies[i];
                photo::film::GadgetSlot& g = slots[i];
                g.used = !b.removed;
                g.moving = std::count(b.contact.begin(), b.contact.end(), u8(2)) < 3;
                g.kind = u8(b.kind), g.angles = b.angles, g.pos = {b.pos.x, b.pos.y, b.pos.z};
            }
            f.frames.back().gadgets = photo::film::gadgets_payload(slots);
            f.frames.back().particles = world_->particles_payload(); // (the sparks and leaves; the smoke is not the program's particles)
        }
    }
    // The followed car's label and the course's file (the photo's record on the card).
    std::string photo_car_label() const {
        const size_t f = focus() < world_->car_count() ? focus() : 0;
        return world_->setup().entries.size() > f ? world_->setup().entries[f].label : std::string();
    }

    // A car's gap behind the leader now (ms): the time since the leader was where it is (❓ the program's
    // gap is not read); 0 for the leader, -1 before the start.
    s64 gap_ms(size_t car) const {
        const std::vector<size_t>& order = flow_.order();
        if (order.empty() || car >= run_dist_.size() || run_dist_[car].empty()) return -1;
        const std::vector<float>& lead = run_dist_[order[0]];
        const float d = run_dist_[car].back();
        const auto it = std::lower_bound(lead.begin(), lead.end(), d);
        const s64 steps = s64(lead.size()) - s64(it - lead.begin());
        return std::max<s64>(0, steps) * 1000 / steps_a_second();
    }
    int bspec_pace() const { return bspec_pace_; }
    bool monitor_best(size_t car) const { return car < monitor_bests_.size() && monitor_bests_[car].improved; }
    int grid_place(size_t car) const { return car < world_->car_count() ? world_->setup().entries[car].grid_place : 0; }
    // The player's steering wheel as the race display shows it: none with a pad, nor for another car followed.
    std::optional<float> steering_wheel() const { return watched_ || replaying_ ? std::nullopt : world_->wheel_shown(0); }
    // The car the race display shows: the one the views follow in B-spec (Select Car) and in a replay (the camera's target,
    // RaceDisplay +0x2E), else the player's.
    size_t display_car() const { return (watched_ || replaying_) && !menu_scene_ ? std::min(focus(), world_->car_count() - 1) : 0; }
    // The count the display shows: a replay's own, else the race's.
    const race::RaceFlow& shown_flow() const { return replaying_ ? replay_flow_ : flow_; }

    // B-spec's pit command (Circle: 0x3F19E0's command 6) for the player's car.
    bool bspec_pit() {
        // Not before the car's first crossing (F +0x4AC), on its last lap (0x343C20), in the pits, or after the finish.
        if (!watched_ || flow_.player_finished() || world_->pit_stage(0) != 0 || flow_.car(0).counter <= 0 ||
            (setup_.laps > 0 && flow_.car(0).counter >= setup_.laps))
            return false;
        const bool cur = mail_.command[0] == 6 ? mail_.command[1] != 0 : world_->pit_requested(0);
        mail_.command = {6, u8(!cur)};
        LOG_INFO("Drive: B-spec pit command at %.1f s", double(flow_.time_ms()) / 1000);
        return true;
    }
    int pit_message() const { return world_->pit_message(0); }
    // The PIT STOP menu's driving mode: the player's car from here on by the pad or by the B-spec driver. The display's
    // mode follows; the pace stays as it was (0x3F19E0's command 10).
    void set_driving_mode(bool bspec) {
        if (bspec == watched_ || setup_.auto_drive) return;
        watched_ = bspec;
        if (bspec) own_view_ = mount_, mount_ = kTvView;
        else if (own_view_) mount_ = *own_view_, own_view_.reset();
        view_cut_ = true, replay_camera_.reset();
        follow(0);
        recording_ = false; // (❓ the recording of a run whose driver changed, the record's command 10, is not made)
        world_->set_driving_mode(bspec);
        LOG_INFO("Drive: the driving mode at %.1f s: %s", double(flow_.time_ms()) / 1000, bspec ? "B-spec" : "A-spec");
    }
    RaceWorld& world() { return *world_; }
    std::array<sim::ai::PitStops::StopRecord, 4> pit_record(size_t car) const { return world_->pit_record(car); }
    int pit_stops(size_t car) const { return world_->pit_stops(car); }
    std::optional<std::array<u8, 0x40>> bspec_record() const { return world_->bspec_record(0); }
    int bspec_class() const { return world_->bspec_class(0); }

    // B-spec's Select Car (Up / Down): the car the views follow, by race order (the player's car first:
    // 0). ❓ The program's choice by the order is not read: here the next or last car in race order.
    size_t focus() const { return viewing() ? (replay_focus_ < world_->car_count() ? replay_focus_ : 0) : watched_ && !replaying_ && !menu_scene_ && focus_ < world_->car_count() ? focus_ : 0; }
    void select_car(int dir) {
        manual_camera_ = true;
        const std::vector<size_t>& order = flow_.order();
        if (order.empty()) return;
        size_t at = 0;
        for (size_t k = 0; k < order.size(); ++k)
            if (order[k] == focus_) at = k;
        at = (at + order.size() + size_t(dir > 0 ? 1 : order.size() - 1)) % order.size();
        follow(order[at]);
    }
    // The views follow another car: they start on it, with nothing of the last car's motion. The display is set up for it
    // (RaceDisplay::vf11 with a new car, then 0x39EC40): its lines cleared (vf54) and its name on the strip (0x39CFD8).
    void follow(size_t car) {
        if (car == focus_) return;
        focus_ = car;
        line_waits_ = false, event_steps_ = split_steps_ = gap_line_steps_ = -1, license_line_ms_ = -1, machine_line_.clear();
        name_steps_ = watched_ && !replaying_ && !menu_scene_ ? 0 : -1;
        camera_.reset(world_->cars()[car]);
        replay_camera_.reset();
        heard_vel_.reset();
        prev_cars_.clear(); // (no frame between the two cars' views)
    }

    void quiet() { world_->quiet(); }
    void draw_icons(Ui& ui, const SDL_FRect& canvas, std::span<const RaceWorld::Icon> icons) { world_->draw_icons(ui, canvas, icons); }
    void draw_model(Ui& ui, const SDL_FRect& rect, const render::GpuModel& m, const render::Mat4& place, const render::Mat4& proj, float alpha, bool own_reflection = false,
                    const render::ItemLights* lights = nullptr) {
        world_->draw_model(ui, rect, m, place, proj, alpha, own_reflection, lights);
    }
    audio::RaceSound* sound() { return world_->sound(); }

    const race::CarState& player() const { return shown()[0]; }
    const std::string& car_name(size_t i) const { return world_->car_name(i); }
    // (the results' rows: an online race's the players')
    const std::string& car_short_name(size_t i) const { return i < player_names_.size() ? player_names_[i] : world_->car_short_name(i); }
    void set_player_names(std::vector<std::string> names) { player_names_ = std::move(names); }
    const WorldEntry& entry(size_t i) const { return world_->setup().entries[i]; }
    size_t car_count() const { return world_->car_count(); }
    const std::vector<menu::FieldEntry>& championship_field() const { return field_; }
    const std::vector<int>& entrants() const { return entrants_; }
    const race::CourseScene& course() const { return world_->course(); }
    int mount() const { return mount_; }
    // The view the player drives with: not the course's cameras of a results page or a B-spec run (the view before them).
    std::optional<int> player_view() const {
        if (own_view_) return *own_view_;
        if (mount_ == kTvView) return before_tv_;
        return mount_;
    }
    bool opening() const { return start_camera_.active(); }
    // A part of the display on its fader (0x3A98E8, stepped by 0x3A9780): nothing until `delay`, then up over `in` seconds and
    // down over `out` from `delay + length - out` (a message's length counts its fade out: 0x3A4E00); a length shorter than its
    // fade out keeps it up.
    static float display_window(float t, float delay, float length, float in, float out) {
        const float u = t - delay, hold = length - out;
        if (u < 0) return 0;
        const float up = std::min(in > 0 ? u / in : 1.0f, 1.0f);
        if (hold < 0 || u < hold) return up;
        const float top = std::min(in > 0 ? hold / in : 1.0f, 1.0f);
        return std::max(0.0f, top - (out > 0 ? (u - hold) / out : 1.0f));
    }
    // A standing start's opening (RaceDisplay::vf29 0x39BE08: 0x39C188 when the conductor's vf10 answers 1, no start speed; a
    // rolling start has none, its display full from the first frame), H the hold's seconds (the organization's +0xB8): the
    // course's logo (member 0x11B0) from 0.5 s for clamp(H - 5, 0, 5) s, in over 0.5 s and out over 1; the rest of the display
    // (its fader +0xBC, set to 0) in over 0.5 s from H - 4.5 s; the A-spec points (vf43) in `fill`. A license test's display
    // (RaceLicenseDisplay, the same vf29) has the same opening, its target times on their own faders (license_targets).
    // (❓ B-spec's is not read for it; Prologue's license display is its own.)
    bool standing_opening() const {
        return flow_.hold_total() > 0 && !replaying_ && !demonstrating() && !menu_scene_ && !watched_ && !(gt3_road_ && is_license(setup_.sequence));
    }
    // A license test's target times on their own faders (RaceLicenseDisplay members 0x423C + 0x1C k, started by vf9 0x3BD150:
    // nothing for 0.5 s, then in over 0.5 s and held): up through a standing start's opening, and still up as the rest of the
    // display goes out at the test's end (vf36 0x3BD330 fades only +0xBC).
    float license_targets() const {
        return !standing_opening() ? 1 : display_window(float(shown_steps_) / float(steps_a_second()), 0.5f, -1, 0.5f, 0);
    }
    // The race opens from black. A replay already has its opening card and ends under the recording's last second.
    float picture_cover() const {
        if (replaying()) {
            if (rerun_ && world_->license_state() >= 1) return 0; // the test's own fade as the staff come out
            return race::replay_end_cover(float(s64(replay_last_step()) - s64(replay_step())) / float(steps_a_second()));
        }
        if (demo_run_) return race::replay_end_cover(float(s64(demo_run_->steps()) - s64(demo_step_)) / float(steps_a_second()));
        if (viewing() || menu_scene_ || setup_.section || setup_.skip > 0) return 0;
        return race::start_cover(float(shown_steps_) / float(steps_a_second()));
    }
    float opening_display() const {
        if (!standing_opening()) return 1;
        return std::clamp((float(shown_steps_) / float(steps_a_second()) - (float(flow_.hold_total()) / float(steps_a_second()) - 4.5f)) / 0.5f, 0.0f, 1.0f);
    }
    float opening_logo() const {
        const float length = std::clamp(float(flow_.hold_total()) / float(steps_a_second()) - 5, 0.0f, 5.0f);
        return standing_opening() && length > 0 ? display_window(float(shown_steps_) / float(steps_a_second()), 0.5f, length, 0.5f, 1.0f) : 0;
    }
    bool menu_scene() const { return menu_scene_; }


private:
    App* app_ = nullptr;
    Setup setup_;
    std::vector<menu::FieldEntry> field_;
    std::vector<int> entrants_; // Original field index per car after a trim. Empty for an untrimmed grid.
    std::unique_ptr<RaceWorld> world_;
    input::HShifter shifter_;
    float clutch_throw_ = 0;
    bool clutch_shown_ = false; // the player's clutch is bound, his gearbox manual and his car's clutch the pedal's
    std::vector<race::CarInput> inputs_;
    Disc* disc_ = nullptr;
    db::SpecDb* db_ = nullptr;
    sim::rules::PadMail mail_; // what the player asks for the next step (B-spec's commands, the pit menu's choice)
    std::vector<replay::PadRecord> records_; // the run's records, one a step
    std::shared_ptr<const GhostLap> ghost_best_; // the ghost's lap (kept for the sequence's next runs)
    GhostLap ghost_current_;                    // the open lap's seed, frames and driver inputs
    u8 ghost_flags_ = 0;
    race::BestRunRecord best_run_;
    std::shared_ptr<const GhostLap> logger_b_;   // the Analyzer's Track B (a lap loaded from the card)
    bool ghost_held_ = false;                    // held to the start's pace at the lap's moment
    LapRun ghost_run_;                           // the ghost's car while its lap runs
    std::optional<race::CarState> ghost_now_, ghost_prev_; // it as shown after the last step and the one before (show_ghost)
    bool ghost_option_ = true, ghost_on_ = false, ghost_shown_ = true, ghost_lap_open_ = false, ghost_run_done_ = false, ghost_pads_ = true;
    int ghost_counter_ = 0, ghost_counter_at_start_ = 0;
    float ghost_v0_ = 0;
    size_t ghost_at_ = 0;
    bool recording_ = false;
    std::optional<std::array<u8, 0x40>> bspec_start_; // the B-spec driver's record at the run's start
    race::PadRecord player_frame_; // the player's frame of this step (inputs_[0].pad)
    race::DriveCamera camera_;
    race::ReplayScript replay_script_;
    race::ReplayCamera replay_camera_;
    race::ViewPose tv_pose_;
    race::ReplayEffectSettings effect_settings_;
    race::ReplayView view_; // watching a replay
    race::ReplayStyle replay_style_ = race::ReplayStyle::Plain;
    bool replay_display_ = false;     // the options' display on (a normal replay's, when their mode is Dive)
    std::optional<bool> export_dive_; // a video export's replay camera (set_export_dive)
    race::ReplayPad view_pad_;
    race::DiveDirector dive_;
    race::DiveClock dive_clock_;
    race::MusicMarkers markers_; // of the piece `markers_for_`, played for music_time_ seconds
    std::string markers_for_;
    float music_time_ = 0, music_before_ = 0;
    bool dive_tried_ = false, dive_loaded_ = false, dive_asked_ = false;
    size_t replay_focus_ = 0;
    float name_time_ = -1; // a replay: seconds since its display was set up for another car (its name), -1 none
    std::string mode_word_; // the playback mode's plate, and its seconds shown (-1 none); the seconds watched
    float mode_time_ = -1, view_time_ = 0;
    bool music_off_ = false;
    bool tv_valid_ = false, snapshot_ = false;
    // The last step but one, for frames shown between steps.
    std::deque<std::vector<race::CarState>> shown_past_; // the free photo mode's past (note_shown_step)
    std::vector<race::CarState> prev_cars_, blended_, free_blend_; // (free_blend_: the free photo mode's cars at a picture's time)
    // A video export's render under way (render_export): its lens and its point of the aperture.
    struct ExportLens {
        RaceWorld::Lens lens;
        float x = 0, y = 0;
    };
    std::optional<ExportLens> export_lens_;
    static constexpr float kExportFocalMm = 24; // (the replay's lens: ReplayEffects' kFocalMm, 0x371CA8)
    race::DriveCamera camera_prev_;
    race::StartCamera start_prev_;
    race::ViewPose tv_prev_;
    bool tv_prev_valid_ = false;
    bool view_cut_ = false; // the last step cut the replay cameras' view
    audio::CameraVelocity heard_vel_;
    bool before_ = false; // the pose asked for is the last step but one's
    float blend_ = 1;
    int dissolve_total_ = 0, dissolve_left_ = 0;
    race::CameraMotion start_motion_, replay_motion_;
    std::array<race::ReplayScript, 2> start_paths_; // Prologue's: the race's and the replay's
    race::PrologueFinishCamera finish_camera_;
    race::StartCamera start_camera_;
    race::RaceFlow flow_;
    net::NetRace* net_ = nullptr; // an online race's other machines
    s64 net_step_clock_ = 0;      // (the race's clock at the step's start)
    bool pit_pending_ = false;    // `pit=1` not taken yet
    std::vector<std::string> player_names_;
    std::vector<gt3r::OnlineRaceLabel> labels_; // and where its cars are in the picture
    race::ResultBoard board_;
    float distance_ = 0, bspec_distance_ = 0;
    int shown_steps_ = 0; // since the run began, its hold included
    std::vector<int> car_start_initial_; // each car's own start count at the run's start
    int pit_start_steps_ = -1;           // steps since the display's car came out of the pits (-1: not yet)
    int player_start_steps_ = -1;        // steps since the player's car was let go (-1 before)
    bool player_was_held_ = false;       // the player's car still held: the race's count or its own
    int hand_over_step_ = -1; // the run's step of a free run's hand-over (its START), for its replay; -1 none
    bool built_ = false, last_race_ = false, license_sounded_ = false; // (the race's music: a series' last race, a test's result heard)
    bool replay_sounded_ = false; // a license test's result heard in its replay
    int tire_index_ = 4;   // the race's tires (the scripts' index: 4 sports medium)
    std::string race_word_ = "ARCADE_SINGLE_RACE"; // the race's name in the race's words
    int race_number_ = -1;                          // and its number after it ("%s%d" when above 0: a mission's)
    bool throttle_held_ = false;
    bool stale_ = false; // the cars were set up before the player's last choice
    int gear_shown_ = 1;
    float gear_flash_ = 0;
    bool stop_area_ = false, license_failed_ = false; // a license test's stopping box
    sim::Release release_ = sim::Release::Us;          // the disc's release (its own license rules)
    bool wrong_way_ = false;
    float wrong_prev_ = -1;
    float judge_v_ = -1; // the car's distance at the license judge's last step (-1: none)
    bool run_ended_ = false, run_driven_ = false;     // Prologue's test is over (the end given to the car's driver)
    float goal_v_ = -1, goal_prev_ = -1;              // a license test's goal distance (judge_goal)
    race::LicenseRoad judge_road_; // the course's pit zone and direction rules
    race::prologue::DrivingLine driving_line_;
    bool gt3_road_ = false;                           // the road is Gran Turismo 3's (Prologue's courses)
    race::LicenseJudge judge_;
    std::vector<std::vector<float>> run_dist_; // per car, per step since the start: its distance from the line
    size_t focus_ = 0; // B-spec: the car the views follow
    std::optional<sim::ai::DemoRun> demo_run_; // a demonstration's recording
    bool demo_lead_ = false; // the steps before a license test's best lap (enter_demo)
    bool live_demo_ = false;                   // the time trial's and free run's Demonstration (begin_run's `shown`)
    bool narration_option_ = true, narrating_ = false; // the car narration: the option (a new game's on without the menus), on
    size_t run_steps_ = 0, lens_steps_ = 0;
    bool demo_bspec_ = false;                  // of a B-spec run: its car by its driver
    int cones_met_ = 0;
    int graded_place_ = 0; // (the player's place after the last step of his run: what the judge and Prologue's grade read)
    size_t demo_step_ = 0;
    bool demo_logged_ = false;
    int bspec_pace_ = 3, overtake_steps_ = 0;
    bool bspec_display_ = true;
    bool bspec_help_ = true;
    struct MonitorBest { s64 ms = -1; bool improved = false; };
    std::vector<MonitorBest> monitor_bests_;
    float lateral_g_ = 0;
    course::Vec3 last_v_;
    race::ResultBoard::Words result_words_;
    race::ReplayScript scenic_script_;
    race::ScenicCamera scenic_;
    // A replay's states and pit stages (RaceWorld::pit_stage) about the step it shows; a film's frames whole.
    StepWindow<std::vector<race::CarState>> history_;
    StepWindow<PitFrame> pit_history_;
    size_t ran_steps_ = 0; // the run's steps (its record's)
    // The run's record (a saved replay's, or the last run's once its replay is asked for) and whether a replay is running its
    // race again from it (a film's frames are states only).
    std::shared_ptr<const WorldRecord> record_;
    bool rerun_ = false, rerun_more_ = false; // (more: the record's log not yet run out)
    std::string notice_;      // a line of the race's text on the event line (the photo pause's refusal)
    double notice_time_ = -1; // seconds it has been up
    bool notice_waits_ = false; // posted while the lap's or a section's line shows: waiting for it (the event line's queue)
    bool line_waits_ = false;   // the lap's or a section's line posted while a notice shows: waiting for it
    int notice_car_ = -1;     // the line is the race word PitIn for this car's stop (-1: the text above)
    bool replaying_ = false, replay_done_ = false, over_ = false, ran_ = false, menu_scene_ = false, watched_ = false;
    bool reset_overlays_ = true;
    gt3r::overlay::SoundQueue overlay_sounds_;
    std::shared_ptr<const gt3r::overlay::CarSheet> overlay_car_; // this race's, for Lua HUD mods
    std::shared_ptr<const gt3r::overlay::CourseSheet> overlay_course_; // once per world
    bool manual_camera_ = false;
    bool keyframes_disabled_ = false;
    bool start_recorded_ = false; // (the run's start a recent event)
    bool page_replay_ = false; // the replay runs behind a license test's page (stand)
    bool page_demo_ = false;   // the test's demonstration runs behind a license test's page (stand)
    bool demo_history_ = false; // the run's history is a demonstration's
    bool preview_ = false; // the scene behind the menus is Prologue's run (stand)
    // Prologue's lesson's recorded run (read once), and the one the page plays at its step.
    struct RecordedRun {
        replay::prologue::Entry entry;
        std::vector<race::PadRecord> pads;
    };
    const RecordedRun& recorded_run() {
        if (recorded_) return *recorded_;
        recorded_.emplace();
        if (!is_license(setup_.sequence) || setup_.race.empty() || !app_->vfs() || !app_->disc()) return *recorded_;
        try {
            const std::optional<Bytes> file = app_->vfs()->read(replay::prologue::run_path(setup_.race));
            if (!file) return *recorded_;
            const std::optional<replay::prologue::Run> run = replay::prologue::Run::parse(*file, replay::prologue::delta_bases(sim::Program::load(*app_->disc())));
            if (!run || run->entries.empty() || run->streams.empty()) return *recorded_;
            recorded_->entry = run->entries[0];
            for (const replay::PadRecord& f : run->streams[0].frames) recorded_->pads.push_back({f.bytes});
        } catch (const std::exception& e) {
            LOG_WARN("Drive: the recorded run of %s: %s", setup_.race.c_str(), e.what());
        }
        return *recorded_;
    }
    // The player's car as the recording has it (its gearbox and aids).
    std::vector<std::optional<WorldEntry>> recorded_entry() {
        std::vector<std::optional<WorldEntry>> over(world_->car_count());
        const replay::prologue::Entry& r = recorded_run().entry;
        WorldEntry e = world_->setup().entries[0];
        e.automatic = r.pedal_style != 1, e.pedal_style = r.pedal_style;
        e.asm_on = r.asm_on != 0, e.tcs_on = r.tcs_on != 0;
        over[0] = e;
        return over;
    }
    std::optional<RecordedRun> recorded_;
    const RecordedRun* lesson_pads_ = nullptr; // (GT4R_LESSON_DRIVE)
    size_t lesson_at_ = 0;
    const RecordedRun* preview_pads_ = nullptr;
    race::RaceFlow preview_flow_;
    race::RaceFlow replay_flow_; // a replay's: the race counted again over its states
    size_t preview_at_ = 0;
    int guide_ = 0, guide_steps_ = 0; // the guide film: 1 its shots, 2 its run
    bool guide_done_ = false;
    int preview_hold_ = 0;
    size_t replay_at_ = 0;
    bool seeking_ = false; // a seek runs the replay's steps (nothing heard)
    bool picture_held_ = false, picture_freeze_ = false; // hold_picture
    // A replay's keyframes (keyframes()): every kKeyframeStride steps, at most kKeyframeEntries of them and kKeyframeBytes in all (past
    // either the store keeps every other one, its stride doubled).
    static constexpr u32 kKeyframeStride = gt3r::race::KeyframeStore<int>::kDefaultStride;
    static constexpr size_t kKeyframeEntries = gt3r::race::KeyframeStore<int>::kDefaultMaxEntries;
    static constexpr size_t kKeyframeBytes = gt3r::race::KeyframeStore<int>::kDefaultMaxBytes;
    gt3r::race::KeyframeStore<ReplayKeyframe> keyframes_;
    int section_place_ = 0;
    struct SectionStart;
    std::shared_ptr<const SectionStart> section_start_;
    int event_steps_ = -1, event_lap_ = 0;
    int name_steps_ = -1; // B-spec's Select Car: steps since the display was set up for another car (its name on the strip)
    std::map<int, std::pair<s64, size_t>> lap_first_; // laps done -> the clock (ms) when the first car completed them, and that car
    std::vector<int> laps_seen_;   // each car's laps done as last seen
    std::map<int, int> lap_through_; // laps done -> how many cars have completed them
    s64 lead_gap_ms_ = 0;          // the display's car's lead at the last line it crossed first (under 0)
    int lead_gap_car_ = -1, lead_gap_steps_ = -1; // the car behind it, and steps since its lead came up (-1 none)
    int gap_line_steps_ = -1;      // a mission's lap line: steps since its gap alone came up (-1 none)
    s64 event_gap_ms_ = 0;         // the display's car's gap at its last lap's line
    int event_gap_car_ = -1;       // the car that gap is to (its picture beside it: ✔ the original's chase race, the Beetle's)
    bool lap_word_ = false;        // the option race_display_config: the lap's line names the lap ("L1/3")
    // The lists of the cars through each section's end by round (vf18 0x3578B0: the split points, then the line), for the Race
    // Monitor's pace-up marks (0x3FA508); each car's last place along the lap and crossings.
    race::SplitLists pace_lists_;
    int logged_mark_ = 0, logged_stage_ = 0; // (the log's: the player's pit mark and stage)
    std::vector<std::pair<float, int>> pace_prev_;
    void step_pace_lists() {
        if (setup_.conductor != race::Conductor::Other || flow_.steps_since_start() < 0) return; // (vf18 is the race's and the battles')
        const std::span<const race::CarState> cars = world_->cars();
        pace_prev_.resize(cars.size(), {-1.0f, 0});
        const s64 t = flow_.time_ms();
        const int line = pace_lists_.sections() - 1;
        for (size_t i = 0; i < cars.size(); ++i) {
            const float v = cars[i].course_v;
            const int counter = flow_.car(i).counter;
            const auto [before, was] = pace_prev_[i];
            pace_prev_[i] = {v, counter};
            if (before < 0 || flow_.car(i).finished) continue;
            if (counter > was && was >= 1) pace_lists_.pass(int(i), was, line, t);
            if (counter < 1 || !(v > before)) continue;
            for (size_t k = 0; k < splits_.size(); ++k)
                if (before < splits_[k] && splits_[k] <= v) pace_lists_.pass(int(i), counter, int(k), t);
        }
    }
public:
    // A car's section now (F +0x4AE: the split points it is past on this lap).
    int car_section(size_t car) const {
        if (car >= world_->car_count()) return 0;
        const float v = world_->cars()[car].course_v;
        int section = 0;
        for (const float s : splits_) section += s <= v;
        return section;
    }
    // Car a gaining on car b (0x3FA508).
    bool pace_up(size_t a, size_t b) const {
        if (a >= world_->car_count()) return false;
        return pace_lists_.pace_up(int(a), int(b), car_section(a), flow_.car(a).counter);
    }
    // The Race Monitor's sector bars (0x3DC7B0): the lap's sections, and car `car`'s bar colour in section k, its best there
    // ranked among every car's (race::sector_color).
    int sections() const { return pace_lists_.sections(); }
    u32 sector_color(size_t car, int k) const {
        const s64 mine = pace_lists_.best(int(car), k);
        int faster = 0;
        const int cars = int(world_->car_count());
        if (mine >= 0)
            for (int c = 0; c < cars; ++c) {
                const s64 b = pace_lists_.best(c, k);
                faster += b >= 0 && u32(b) < u32(mine);
            }
        return race::sector_color(k, mine >= 0, faster, cars);
    }
private:
    std::vector<float> splits_, split_prev_;          // the split points (m along the lap); each car's last place
    struct Crossed { size_t car; int lap, section; s64 ms; };
    std::vector<Crossed> crossed_;                    // the last step's section times, for the overlays' events
    race::SessionBestLap session_best_;               // overall best lap and its section times (race +0x928 .. +0x968)
    std::map<std::pair<int, int>, std::pair<s64, size_t>> split_first_; // (crossings, split) -> the race clock when the first car passed, and that car
    std::map<std::pair<int, int>, int> split_through_;                  // (crossings, split) -> how many cars have passed
    int split_steps_ = -1, split_index_ = 0;
    s64 split_ms_ = 0, split_gap_ms_ = 0;
    bool split_to_best_ = false; // the split's gap is to the best lap's time there
    bool split_timed_ = true;    // the split's line shows its time (a mission's: the gap alone)
    bool event_to_best_ = false; // the lap line's gap is to the best lap's time
    int split_gap_car_ = -1; // the car the gap is to (its picture beside it)
    int mount_ = race::DriveCamera::kChase;
    std::vector<gt3r::race::CustomCamera> customs_;
    bool editing_ = false; // the camera editor's race (set_editing)
    float rock_ = 0;       // set_rock
    std::vector<race::CarState> rocked_;
    bool all_views_ = false;
    std::optional<int> own_view_; // the player's view before a B-spec run
    std::optional<int> before_tv_; // the view before tv_view
};

// A replay keyframe's part of the race's screen (Race::capture_keyframe).
#define GT4R_REPLAY_STATE(X)                                                                                                          \
    X(replay_at_) X(history_) X(pit_history_) X(rerun_more_) X(prev_cars_) X(replay_flow_) X(laps_seen_) X(lap_first_) X(lap_through_)  \
    X(split_prev_) X(split_first_) X(split_through_) X(session_best_) X(event_steps_) X(event_lap_) X(split_steps_) X(lead_gap_steps_)  \
    X(gap_line_steps_) X(license_line_ms_) X(machine_line_) X(machine_speed_) X(event_gap_ms_) X(event_gap_car_) X(event_to_best_)     \
    X(split_index_) X(split_ms_) X(split_timed_) X(split_gap_ms_) X(split_gap_car_) X(split_to_best_) X(lead_gap_ms_) X(lead_gap_car_) \
    X(gear_shown_) X(gear_flash_) X(camera_) X(camera_prev_) X(start_camera_) X(start_prev_) X(replay_camera_) X(tv_pose_) X(tv_prev_)  \
    X(tv_valid_) X(tv_prev_valid_) X(view_cut_) X(dive_clock_) X(dive_asked_) X(music_time_) X(music_before_) X(view_time_)            \
    X(mode_time_) X(name_time_) X(mode_word_) X(pit_shows_) X(pit_cut_) X(replay_sounded_) X(ghost_prev_) X(ghost_now_)                \
    X(fail_orbit_deg_) X(fail_orbit_prev_)
struct Race::ReplayState {
    std::optional<race::DiveDirector> director;
#define GT4R_REPLAY_MEMBER(m) std::remove_cvref_t<decltype(Race::m)> m;
    GT4R_REPLAY_STATE(GT4R_REPLAY_MEMBER)
#undef GT4R_REPLAY_MEMBER
};

void Race::capture_keyframe() {
    if (!keeps_keyframes()) return;
    ReplayKeyframe k;
    k.session = world_->session();
    k.world = world_->save_state();
    if (!k.world) return;
    auto st = std::make_shared<ReplayState>();
    if (view_.style() == race::ReplayStyle::Dive && dive_loaded_) st->director = dive_;
#define GT4R_REPLAY_SAVE(m) st->m = m;
    GT4R_REPLAY_STATE(GT4R_REPLAY_SAVE)
#undef GT4R_REPLAY_SAVE
    const size_t bytes = RaceWorld::saved_bytes(*k.world) + sizeof(ReplayState) + (replay_flow_.car_count() * sizeof(race::CarState) + sizeof(u8)) * (history_.kept.size() + 1);
    k.screen = std::move(st);
    const u32 stride_before = keyframes_.stride();
    const u32 frame = replay_step();
    keyframes_.put(frame, std::move(k), bytes);
    if (keyframes_.size() == 1 || keyframes_.size() % 20 == 0 || keyframes_.stride() != stride_before)
        LOG_INFO("Drive: replay keyframe at step %u, %.2f MiB; %zu keyframes, %.1f MiB in all (every %u steps, at most %.0f MiB)", frame,
                 double(bytes) / 1048576.0, keyframes_.size(), double(keyframes_.bytes()) / 1048576.0, keyframes_.stride(),
                 double(keyframes_.max_bytes()) / 1048576.0);
}

bool Race::restore_keyframe(const ReplayKeyframe& k) {
    if (!keeps_keyframes() || !k.world || !k.screen || k.session != world_->session() || !world_->load_state(*k.world)) return false;
    const ReplayState& st = *k.screen;
    mod_camera_cut_ = true;
#define GT4R_REPLAY_LOAD(m) m = st.m;
    GT4R_REPLAY_STATE(GT4R_REPLAY_LOAD)
#undef GT4R_REPLAY_LOAD
    // Only Dive chooses the car as part of its shot. Across a change of mode the viewer keeps the current car.
    const bool dive = view_.style() == race::ReplayStyle::Dive && dive_loaded_;
    if (dive && st.director) {
        dive_ = *st.director;
        replay_focus_ = dive_.car();
    } else if (dive || st.director) {
        if (dive) begin_dive();
        if (!start_camera_.active()) {
            const auto cars = shown();
            camera_.reset(cars[focus()]);
            replay_camera_.reset();
            step_race_camera(cars, true);
            view_cut_ = true;
        }
    }
    clear_dissolve(); // the frozen picture of a cut isn't part of the keyframe
    replay_done_ = false;
    shown_past_.clear(); // (the photo mode's past starts again from here)
    return true;
}

// The race's own per-step state beside a replay's.
#define GT4R_LIVE_STATE(X)                                                                                                            \
    X(flow_) X(shown_steps_) X(ran_steps_) X(distance_) X(lateral_g_) X(last_v_) X(run_dist_) X(player_start_steps_) X(pit_start_steps_) \
    X(player_was_held_) X(opening_was_) X(graded_place_) X(inputs_) X(dive_) X(snapshot_) X(dissolve_total_) X(dissolve_left_)
struct Race::SectionStart {
    std::shared_ptr<const RaceWorld::Saved> world;
    ReplayState screen;
#define GT4R_REPLAY_MEMBER(m) std::remove_cvref_t<decltype(Race::m)> m;
    GT4R_LIVE_STATE(GT4R_REPLAY_MEMBER)
#undef GT4R_REPLAY_MEMBER
};

void Race::note_section_step() {
    if (++section_place_ != gt3r::render::device_test::Runner::kLeadSteps || section_start_) return;
    auto st = std::make_shared<SectionStart>();
    st->world = world_->save_live_state();
    if (!st->world) LOG_WARN("Device test: the race's state cannot be kept");
#define GT4R_REPLAY_SAVE(m) st->screen.m = m;
    GT4R_REPLAY_STATE(GT4R_REPLAY_SAVE)
#undef GT4R_REPLAY_SAVE
#define GT4R_LIVE_SAVE(m) st->m = m;
    GT4R_LIVE_STATE(GT4R_LIVE_SAVE)
#undef GT4R_LIVE_SAVE
    section_start_ = std::move(st);
}

void Race::back_to_section_start() {
    if (!section_start_ || !section_start_->world || !world_->load_live_state(*section_start_->world)) return;
    const SectionStart& st = *section_start_;
#define GT4R_REPLAY_LOAD(m) m = st.screen.m;
    GT4R_REPLAY_STATE(GT4R_REPLAY_LOAD)
#undef GT4R_REPLAY_LOAD
#define GT4R_LIVE_LOAD(m) m = st.m;
    GT4R_LIVE_STATE(GT4R_LIVE_LOAD)
#undef GT4R_LIVE_LOAD
    section_place_ = gt3r::render::device_test::Runner::kLeadSteps;
}
#undef GT4R_LIVE_STATE
#undef GT4R_REPLAY_STATE

class RaceScreen : public Screen {
public:
    // (`env`: a race without the menus takes GT4R_RACE's set-up)
    explicit RaceScreen(App& app, const RaceStart* chosen = nullptr, bool env = true, BenchmarkSession* benchmark = nullptr)
        : setup_(chosen || !env || benchmark ? Setup{} : setup_from_env()), app_(app), benchmark_(benchmark) {
        if (benchmark_) {
            setup_.replay_file = benchmark_->config().replay_path;
            setup_.scripted = true;
        }
        wheel_ = input::WheelSettings::load(app.config());
        if (chosen) {
            setup_.course = chosen->course, setup_.car = chosen->car;
            setup_.paint = u32(std::max(0, chosen->paint));
            setup_.cars = std::clamp(chosen->cars, 1, kMaxRaceCars), setup_.laps = db::event_laps(chosen->laps);
            setup_.scripted = true;
            from_menus_ = true;
            // GT4R_AUTODRIVE=1: the computer drives the player's car in every race the menus start (scripted
            // play through Gran Turismo mode, license tests included).
            if (const char* e = SDL_getenv("GT4R_AUTODRIVE"); e && *e == '1') setup_.auto_drive = true;
            menus_ = chosen->menus, sequence_ = chosen->sequence, attract_ = chosen->attract;
            setup_.sequence = chosen->sequence;
            setup_.is_quick_race = chosen->quick_race;
            setup_.start_choice = chosen->start_choice;
            setup_.tire_wear = chosen->tire_wear;
            setup_.fuel_usage = chosen->fuel_usage;
            if (chosen->online) {
                const Setup env = setup_from_env(); // (a scripted run: `drive`, `view`, `hud`, `pit`)
                setup_.auto_drive = setup_.auto_drive || env.auto_drive, setup_.view = env.view, setup_.hud = env.hud, setup_.pit = env.pit;
                online_set_up(setup_, chosen->online);
                setup_.playlist = chosen->playlist;
                if (const menu::GameState* game = chosen->online_game) {
                    setup_.options = game->options;
                    setup_.spec_ii = game->spec_ii;
                    if (app.disc()) setup_.monitor = race::MonitorLens::from_options(sim::Program::load(*app.disc()), game->monitor_params);
                    if (!setup_.options.empty()) pictures_from_options(setup_.options);
                }
            }
            if (menus_) setup_.race = menus_->game().race.race;
            if (menus_) {
                const menu::RaceRequest q = menu::kept_race_request(menus_->game(), sequence_);
                setup_.options = menus_->game().options;
                pictures_from_options(setup_.options);
                // The garage car's own parts and settings (the sheet in use).
                if (q.garage_slot >= 0) {
                    setup_.player_equipment = menu::race_equipment(menus_->game(), q.garage_slot);
                    setup_.player_condition = menu::race_condition(menus_->game(), q.garage_slot);
                }
                career_linked_ = !setup_.is_quick_race && race::suspend::career_launch(q);
                // Prologue's arcade: the tire grip chosen.
                if (sequence_ == "single_race" && app.db()) {
                    const sim::Program program = sim::Program::load(*app.disc());
                    sim::Equipment eq;
                    if (setup_.player_equipment) eq = *setup_.player_equipment;
                    else sim::stock_equipment(*app.db(), q.car, eq);
                    if (!program.known() && sim::prologue::fit_grip_tires(*app.db(), program, q.tire_type, eq)) setup_.player_equipment = eq;
                }
                setup_.bspec_book = q.bspec_book, setup_.bspec_course_marks = q.bspec_course_marks, setup_.bspec_course_known = q.bspec_course_known;
                setup_.playlist = playlist_from(menus_->game().bgm_playlist);
                setup_.playlist_bytes = save::playlist_block(menus_->game().bgm_playlist);
                // The Replay Theater's Play: the saved replay, then the menus again.
                if (sequence_ == "replay") setup_.replay_file = q.replay_file.empty() ? menus_->game().replay_file : q.replay_file;
                // An event's Preview (the sequence "race_view"): the event's own race with a field of its pool alone
                // (preview_field), shown as the Demonstration is (Race::begin_demonstration).
                if (sequence_ == "race_view") setup_.auto_drive = true;
                if (!(sequence_ == "race_view" && preview_field(app, setup_, q))) {
                    setup_.opponents.clear();
                    test_car(app, setup_, q);
                    entry_row_car(app, setup_, q);
                    // A championship's field is its session's race's (the series' label with the race's number, 0x3BB440): that
                    // row's pool and drivers, not the series row's (Spec II's GT300, GT500, Clubman League and Eight+
                    // Cylinder Shootout series rows have no pool of their own). Entered again after it was left: the field it
                    // raced (its entrants kept in the save).
                    menu::RaceRequest grid_q = q;
                    if (sequence_ == "championship") {
                        grid_q.race = menu::championship_session_race(*menus_, q.race);
                        menu::resumed_championship_field(*menus_, grid_q);
                    }
                    draw_grid(app, setup_, grid_q);
                    if (!chosen->grid_slots.empty() && chosen->grid_slots.size() == setup_.opponents.size() + 1) setup_.grid_slots = chosen->grid_slots;
                    // A kept championship taken up again lines up by its entrants' cars; a new one in its drawn order
                    // (menu::championship_start_places).
                    else if (std::optional<std::vector<int>> places = sequence_ == "championship" ? menu::championship_start_places(*menus_, grid_entries()) : std::nullopt)
                        setup_.grid_slots = std::move(*places);
                    else mod_event_grid(app, q);
                }
                arcade_tires(app, setup_, q);
                if (sequence_ == "single_race") apply_arcade_options(setup_);
                if (sequence_ == "photo_develop") develop_setup();
                // A request without laps (menu::laps_without_request): Arcade's single race the Options' Race laps, not
                // its row's; any other race its event's row's (a test one run).
                if (q.laps <= 0) {
                    int row_laps = 0;
                    if (db::SpecDb* sdb = app.db(); sdb && !q.race.empty()) {
                        gt3r::Vfs* vfs = app.vfs();
                        try {
                            const db::RaceEvents events(*sdb, [vfs](const std::string& path) { return vfs->read(path); });
                            const std::string event_code = sequence_ == "championship" ? championship_race() : q.race;
                            if (const std::optional<db::RaceEvent> e = db::find_event(events, event_code, region_of(app))) row_laps = e->laps;
                        } catch (const std::exception& e) {
                            LOG_WARN("Drive: the event's laps: %s", e.what());
                        }
                    }
                    const int laps = menu::laps_without_request(menus_->game(), sequence_, app.db() && app.db()->prologue(), row_laps);
                    if (laps > 0) setup_.laps = db::event_laps(laps);
                }
            }
            setup_.course_start = !setup_.online;
            if (setup_.online) {
                // The LAN race: a standing start from the grid with the 10 s hold whatever the course's start code (RACE row
                // sample_entry_1, its start type +0x40 = 2: docs/specs/net.md "Race"), that row its event.
                setup_.start = race::StartType::Ten, setup_.start_given = true;
                if (db::SpecDb* sdb = app.db()) {
                    gt3r::Vfs* vfs = app.vfs();
                    try {
                        if (const std::optional<db::RaceEvent> e = db::RaceEvents(*sdb, [vfs](const std::string& path) { return vfs->read(path); }).event("sample_entry_1")) setup_.event_row = e->bytes;
                    } catch (const std::exception& e) {
                        LOG_WARN("Drive: the LAN race's row: %s", e.what());
                    }
                }
            }
            // A reversed layout is its own course file (crs/r_<name>); one the disc does not have is
            // driven forward.
            if (!app.vfs()->exists("crs/" + setup_.course) && setup_.course.rfind("r_", 0) == 0) {
                LOG_WARN("Drive: the disc has no reversed layout crs/%s: the course is driven forward", setup_.course.c_str());
                setup_.course = setup_.course.substr(2);
            }
        }
        // The sequences that run the player's car alone (RaceFreeRun, the tests); the free run's race
        // code is "freerun" (0x116E20).
        int test_grid = 0;
        const bool test_cars = test_with_cars(app, setup_, test_grid);
        if (test_grid > 1) setup_.cars = test_grid;
        if (setup_.sequence == "time_trial" || setup_.sequence == "freerun" || (is_license(setup_.sequence) && !test_cars) || setup_.sequence == "machinetest" ||
            setup_.sequence == "photo_drive")
            setup_.cars = 1, setup_.opponents.clear();
        if (setup_.sequence == "freerun" && setup_.race.empty()) setup_.race = "freerun";
        // A race of the menus (or `start=course`): the start the course's start code gives, rolling
        // at the program's speed, else a standing start whose hold the event's row gives (start).
        if (!setup_.start_given && !setup_.sequence.empty()) setup_.course_start = true;
        apply_course_start(app, setup_, setup_.course_start);
        if (setup_.course_start && menus_)
            apply_start_override(app, setup_, sequence_ == "championship" ? championship_race() : setup_.race);
        // The photo drive's race has no number of laps: its display shows the lap alone (✔ the original's GT mode photo drive at
        // Tsukuba: "Lap 1", the position, the lap clock, the best and last lap), and no count ends it.
        if (setup_.sequence == "photo_drive") setup_.laps = 0;
        // The photo drive's start (RaceGTmode on the single player's conductor, the race's label "photo_drive" its RACE row): the
        // row gives car 0 a distance (+0x14, -30 m) and a speed (+0x42, 30 km/h), so the car starts there on the move, kind 2,
        // driven by its computer driver to the line (vf30 0x347618); no hold (vf10 0x3475B8 answers 0 with a speed for car 0); the
        // course's rolling speed cleared (vf28 0x34D490, a car with a place of its own), so the clock is not held for the line
        // (vf27 0x3477C8) and runs from the first step, the first lap timed from it. ✔ The original's: "0'13.1" at about 14 s.
        if (setup_.sequence == "photo_drive" && !setup_.start_given)
            if (db::SpecDb* sdb = app.db(); sdb && !sdb->prologue()) {
                gt3r::Vfs* vfs = app.vfs();
                const db::RaceEvents events(*sdb, [vfs](const std::string& path) { return vfs->read(path); });
                if (const std::optional<db::RaceEvent> e = db::find_event(events, "photo_drive", region_of(app))) {
                    const race::RowStart rs = race::RowStart::from_row(e->bytes);
                    if (rs.distance[0] != 0 && rs.speed[0] > 0) {
                        setup_.start = race::StartType::Moving;
                        setup_.row_start_kmh = rs.speed[0], setup_.row_start_m = rs.distance[0];
                        setup_.start_speed = float(rs.speed[0]) / 3.6f;
                    }
                }
            }
        read_catalog(app);
        // A scripted run with the race's menus: menus of its own, booted as the game's.
        if (!chosen && !setup_.sequence.empty() && !menu::quick_project(setup_.sequence).empty()) {
            gt3r::Vfs* vfs = app.vfs();
            boot_own_menus(app, app.games_dir());
            sequence_ = setup_.sequence;
            setup_.options = menus_->game().options;
            setup_.playlist = playlist_from(menus_->game().bgm_playlist);
            setup_.playlist_bytes = save::playlist_block(menus_->game().bgm_playlist);
            menu::RaceRequest& q = menus_->game().race;
            q.course = setup_.course, q.car = setup_.car, q.paint = int(setup_.paint), q.laps = setup_.laps, q.max_entry = setup_.cars;
            q.race = setup_.race, q.sequence = setup_.sequence;
            q.assist_tcs = 1, q.assist_asm = 1, q.tire = 4;
            test_car(app, setup_, q);
            menu::start_quick_work(*menus_, q); // (the sequence's work as its start fills it: the B-spec button and the rest)
            // An event's grid from its pool (`race=<label>`, no `opponents`).
            if (!setup_.race.empty() && setup_.opponents.empty() && setup_.cars > 1) draw_grid(app, setup_, q);
            if (sequence_ == "single_race" && !setup_.event_row.empty()) apply_arcade_options(setup_);
            if (!setup_.race.empty() && setup_.event_row.empty()) // (a race of one car: its event's rules)
                if (db::SpecDb* sdb = app.db())
                    if (const std::optional<db::RaceEvent> e = db::RaceEvents(*sdb, [vfs](const std::string& path) { return vfs->read(path); }).event(setup_.race))
                        setup_.event_row = e->bytes;
        }
        // A saved replay: its course and cars, then its steps played.
        std::optional<race::ReplayFile> saved;
        if (!setup_.entries_file.empty()) load_entries(app, setup_);
        if (benchmark_) {
            if (setup_.replay_file.rfind("replay/", 0) == 0) {
                benchmark_->fail("benchmark replay must be a host GT4RRPL2 file, not a disc replay path");
            } else {
                try {
                    std::optional<Bytes> read = host::read(setup_.replay_file);
                    if (!read) throw FormatError("cannot open " + setup_.replay_file);
                    if (!race::ReplayFile::is_replay(*read)) throw FormatError("benchmark replay must be a GT4RRPL2 file with a WorldRecord");
                    saved = race::ReplayFile::decode(*read);
                    const Bytes* record = saved->world_record();
                    if (!record) throw FormatError("the saved replay has no race record");
                    app.db(); // load the installed paint IDs before resolving the recorded grid
                    setup_.world_record = std::make_shared<const WorldRecord>(WorldRecord::decode(*record));
                    if (setup_.world_record->steps == 0) throw FormatError("the saved replay has no recorded steps");
                    if (setup_.world_record->end.empty()) throw FormatError("the saved replay has no final car positions");
                    setup_.course = saved->course, setup_.laps = std::max(0, saved->laps);
                    setup_.cars = int(saved->cars.size());
                    setup_.opponents.clear(), setup_.paints.clear();
                    for (size_t i = 0; i < saved->cars.size(); ++i) {
                        if (i == 0) setup_.car = saved->cars[i].label;
                        else setup_.opponents.push_back(saved->cars[i].label);
                        const auto& entries = setup_.world_record->setup.entries;
                        setup_.paints.push_back(i < entries.size() ? entries[i].paint : saved->cars[i].paint);
                    }
                    setup_.skip = 0, setup_.replay = 0;
                    take_saved_race(app, *saved);
                    saved_replay_ = true;
                } catch (const std::exception& e) {
                    saved.reset();
                    setup_.world_record.reset();
                    benchmark_->fail(e.what());
                }
            }
        } else if (setup_.replay_file.rfind("replay/", 0) == 0) {
            try {
                saved_replay_ = load_recorded_race(app, setup_, app.vfs()->read(setup_.replay_file));
            } catch (const std::exception& e) {
                LOG_WARN("Drive: the recorded race: %s", e.what());
            }
        } else if (!setup_.replay_file.empty()) {
            try {
                std::optional<Bytes> read = host::read(setup_.replay_file);
                if (!read) throw FormatError("cannot open " + setup_.replay_file);
                const Bytes b = std::move(*read);
                // (a replay of the original's, from its memory card: run again from its records)
                if (!race::ReplayFile::is_replay(b)) saved_replay_ = card_replay_ = load_recorded_race(app, setup_, b);
                else {
                    saved = race::ReplayFile::decode(b);
                    const Bytes* record = saved->world_record();
                    if (!record) throw FormatError("the saved replay has no race record");
                    app.db(); // load the installed paint IDs before resolving the recorded grid
                    setup_.world_record = std::make_shared<const WorldRecord>(WorldRecord::decode(*record));
                    setup_.course = saved->course, setup_.laps = std::max(0, saved->laps);
                    setup_.cars = int(saved->cars.size());
                    setup_.opponents.clear(), setup_.paints.clear();
                    for (size_t i = 0; i < saved->cars.size(); ++i) {
                        if (i == 0) setup_.car = saved->cars[i].label;
                        else setup_.opponents.push_back(saved->cars[i].label);
                        const auto& entries = setup_.world_record->setup.entries;
                        setup_.paints.push_back(i < entries.size() ? entries[i].paint : saved->cars[i].paint);
                    }
                    setup_.skip = 0, setup_.replay = 0;
                    take_saved_race(app, *saved);
                    saved_replay_ = true;
                }
            } catch (const std::exception& e) {
                LOG_WARN("Drive: the saved replay: %s", e.what());
            }
        }
        settings_ = menu::settings_from(setup_.options);
        controllers_ = settings_.controllers;
        read_spec_ii(app);
        if (menus_) setup_.player = player_choice(true);
        if (setup_.online) { // (the wheel's forces are this machine's)
            const input::DeviceConfig& wheel = controllers_.port[0].of(input::Device::Cheetah);
            setup_.player.wheel_strength = gt3r::s16(std::clamp(input::get_feedback(wheel, input::Device::Cheetah, "POWER"), 0, 2));
            setup_.player.wheel_assist = gt3r::s16(input::get_feedback(wheel, input::Device::Cheetah, "POWER_ASSIST"));
        }
        // The first view of a race of the menus: the options' (view_type: SUBJECTIVE the nose,
        // BONNET the higher one, OVERLOOK the chase view), which the last race left as its player's view. With all
        // the views on ([cameras] race_views), ours: the last race's own view ([cameras] last_view) while view_type
        // is still the one it left.
        if (from_menus_ && (!setup_.online || !setup_.options.empty())) {
            setup_.view = first_view(app);
        }
        if (from_menus_ && setup_.spec_ii) {
            // (Spec II's views past the options' three words: the last race's own while its switch is on)
            const std::vector<int> views = setup_.spec_ii->views();
            const int own = std::atoi(app.config().get("cameras", "last_view").value_or("-1").c_str());
            const auto has = [&](int v) { return std::find(views.begin(), views.end(), v) != views.end(); };
            if (has(own) && settings_.view == race::DriveCamera::option(own)) setup_.view = own;
            else setup_.view = setup_.spec_ii->start_view(setup_.view);
        }
        if (sequence_ == "race_view") setup_.view = kTvView;
        // A race without the menus: the races' music by the play list a new game has (the
        // configuration script's, run by menus booted for it).
        if (!setup_.playlist) setup_.playlist = new_game_playlist(app);
        if (setup_.scripted && (!benchmark_ || (saved && setup_.world_record))) start(app);
        // A new championship's field kept in its series from its start (menu::record_championship_field), so that leaving it
        // before its first race keeps the same opponents.
        if (menus_ && sequence_ == "championship" && race_)
            menu::record_championship_field(*menus_, race_->championship_field());
        if (saved && race_) race_->play_saved(saved_start_);
        if (benchmark_) {
            if (!race_ || !race_->replaying() || !race_->world().playing() || !setup_.world_record) {
                if (!benchmark_->complete()) benchmark_->fail("benchmark replay could not start playback");
            } else {
                race_->set_keyframes_disabled(true);
                gt3r::benchmark::ReplayFacts facts;
                facts.course = saved ? saved->course : setup_.course;
                facts.car = saved && !saved->cars.empty() ? saved->cars[0].label : setup_.car;
                facts.input_frames = setup_.world_record->steps;
                facts.exact_record_frames = setup_.world_record->steps;
                facts.tick_hz = race_->steps_a_second();
                benchmark_->note_playback_start(facts, true);
            }
        }
        if (setup_.demo_run && race_) race_->play_demo(*setup_.demo_run, setup_.demo_skip), demo_ = true;
        if (setup_.save_replay && race_ && race_->has_run()) save_replay(app);
        if (menus_ && sequence_ == "photo_develop") {
            // A film's development: its photo at once, its page, then Photo Lab again (0x1C7BF8).
            if (race_ && film_) open_develop(app);
            if (!photo_) leave_to_menus(app);
        } else if (menus_ && sequence_ == "replay") {
            // A saved replay: no race menus; the menus again at its end (or at once without it).
            if (!saved_replay_ || !race_) leave_to_menus(app);
        } else if (menus_ && sequence_ == "race_view") {
            // (mode 4, as the Demonstration: 0x106FE8; the replay's card and cameras on car 0, the car in the player's place)
            if (!race_) leave_to_menus(app);
            else race_->begin_demonstration();
        } else if (menus_ && race_) {
            make_painter(app);
            enter_quick(0, true, prologue_hud_ && is_license(sequence_)); // (Prologue's lesson: its guide film first)
        } else if (menus_) {
            leave_to_menus(app);
        }
    }
    // Replacement-shell resume constructor: reconstructs RaceScreen from GLCH + optional owned/attached Runtime,
    // starts the world, installs GRCP + GSNP + GBRN/GGHO with hash verification, and opens paused at tick T.
    RaceScreen(App& app, race::suspend::Checkpoint&& cp, menu::Runtime* menus, std::unique_ptr<menu::Runtime> owned_menus)
        : app_(app), own_menus_(std::move(owned_menus)) {
        const sim::suspend::LaunchShell& v = cp.launch;
        wheel_ = input::WheelSettings::load(app.config());
        from_menus_ = true;
        menus_ = own_menus_ ? own_menus_.get() : menus;
        sequence_ = v.sequence;
        setup_.sequence = v.sequence;
        setup_.course = v.course;
        // Restore the course's off-road rules without applying a new race start.
        if (app.db()) setup_.course_kind = race::course_start(*app.db(), v.course).kind;
        setup_.race = v.race;
        setup_.car = v.car;
        setup_.paint = u32(std::max(0, v.paint));
        setup_.laps = v.menu_laps >= 0 ? v.menu_laps : v.laps;
        setup_.spec_ii = v.spec_ii;
        setup_.cars = std::clamp(int(cp.snapshot.car_count), 1, kMaxRaceCars);
        setup_.scripted = true;
        setup_.start = race::StartType::None;
        setup_.start_given = true;
        setup_.is_quick_race = v.is_quick_race != 0;
        // A retry after resume uses the recorded start, even if the Quick race settings changed.
        if (setup_.is_quick_race && (sequence_ == "single_race" || sequence_ == "solo_event"))
            setup_.start_choice = (cp.snapshot.feature_flags & sim::suspend::kFeatureRollingStart)
                                      ? race::StartChoice::Rolling : race::StartChoice::Standing;
        setup_.qualify = v.qualify != 0;
        setup_.machine_test = v.machine_test;
        setup_.grid_slots = v.grid_slots;
        setup_.bspec = v.spectator != 0;
        setup_.bspec_book = v.bspec_book;
        setup_.bspec_course_marks = v.bspec_course_marks;
        setup_.bspec_course_known = v.bspec_course_known != 0;
        // Build the flow and result board with the saved event's time limit.
        // Installing the snapshot later restores elapsed time only.
        const WorldRecord record = WorldRecord::decode(cp.record);
        setup_.event_row = record.setup.event_row;
        setup_.limit_seconds = v.limit_minutes > 0 ? v.limit_minutes * 60 : 0;
        setup_.player.automatic = v.manual == 0;
        setup_.player.asm_on = v.assist_asm != 0;
        setup_.player.tcs_on = v.assist_tcs != 0;
        for (size_t i = 0; i < v.entries.size(); ++i) {
            if (i == 0) {
                if (v.car.empty()) setup_.car = v.entries[0];
                if (i < v.entry_paints.size()) setup_.paint = u32(std::max(0, v.entry_paints[0]));
                if (i < v.entry_wings.size()) setup_.wing = v.entry_wings[0];
                if (i < v.entry_wheels.size()) setup_.wheel = v.entry_wheels[0];
                if (i < v.entry_equipment.size() && v.entry_equipment[0].size() == sizeof(sim::Equipment::bytes)) {
                    sim::Equipment eq;
                    std::copy(v.entry_equipment[0].begin(), v.entry_equipment[0].end(), eq.bytes.begin());
                    setup_.player_equipment = eq;
                }
                if (i < v.entry_conditions.size() && v.entry_conditions[0].size() == 0x20) {
                    std::array<u8, 0x20> cond{};
                    std::copy(v.entry_conditions[0].begin(), v.entry_conditions[0].end(), cond.begin());
                    setup_.player_condition = cond;
                }
            } else {
                setup_.opponents.push_back(v.entries[i]);
                if (i < v.entry_paints.size()) setup_.paints.push_back(u32(std::max(0, v.entry_paints[i])));
                std::optional<sim::Equipment> eq;
                if (i < v.entry_equipment.size() && v.entry_equipment[i].size() == sizeof(sim::Equipment::bytes)) {
                    eq.emplace();
                    std::copy(v.entry_equipment[i].begin(), v.entry_equipment[i].end(), eq->bytes.begin());
                }
                setup_.opponent_equipment.push_back(std::move(eq));
            }
        }
        if (setup_.paints.size() == setup_.opponents.size() && !setup_.paints.empty())
            setup_.paints.insert(setup_.paints.begin(), setup_.paint);
        if (!menus_ && !setup_.sequence.empty() && !menu::quick_project(setup_.sequence).empty()) boot_own_menus(app, app.save_dir());
        if (menus_) {
            menu::GameState& g = menus_->game();
            if (v.spec_ii) g.spec_ii = *v.spec_ii;
            g.menu_stack = v.menu_stack;
            g.major_menu_project = v.menu_project, g.major_menu_page = v.menu_page, g.major_menu_widget = v.menu_widget;
            g.next_menu_project = v.next_project, g.next_menu_arg = v.next_arg;
            g.next_sequence = v.sequence;
            g.saved_menu_depth = v.saved_menu_depth, g.saved_menu_stack = v.saved_menu_stack;
            menu::RaceRequest& q = g.race;
            q = {};
            q.sequence = v.sequence, q.course = v.course, q.race = v.race, q.game = v.game, q.car = v.car;
            q.paint = v.paint, q.laps = setup_.laps, q.difficulty = v.difficulty, q.enemy_level = v.enemy_level;
            q.max_entry = std::max(1, v.max_entry), q.overwrite_enemy_num = v.overwrite_enemy_num;
            q.assist_type = v.assist_type, q.assist_asm = v.assist_asm, q.assist_tcs = v.assist_tcs;
            q.manual = v.manual, q.vibration = v.vibration, q.tire = v.tire, q.tire_type = v.tire_type;
            q.entries = v.entries, q.entry_paints = v.entry_paints, q.entry_enemies = v.entry_enemies;
            q.car_enemy = v.car_enemy, q.garage_slot = v.garage_slot;
            q.bspec_book = v.bspec_book, q.bspec_course_marks = v.bspec_course_marks;
            q.bspec_course_known = v.bspec_course_known != 0;
            setup_.options = menus_->game().options;
            pictures_from_options(setup_.options);
            setup_.playlist = playlist_from(menus_->game().bgm_playlist);
            setup_.playlist_bytes = save::playlist_block(menus_->game().bgm_playlist);
            settings_ = menu::settings_from(setup_.options);
            controllers_ = settings_.controllers;
            setup_.player = player_choice(true);
            setup_.view = first_view(app);
            menu::start_quick_work(*menus_, q, menu::QuickStart::ResumeRun);
        }
        if (!setup_.playlist) setup_.playlist = new_game_playlist(app);
        if (setup_.playlist && setup_.playlist->rows().size() == v.playlist_played.size()) {
            setup_.playlist->set_position(v.playlist_position);
            for (size_t i = 0; i < v.playlist_played.size(); ++i) setup_.playlist->rows()[i].played = v.playlist_played[i] != 0;
        }
        read_catalog(app);
        start(app);
        if (race_ && menus_) race_->set_ghost_option(menu::settings_of(menus_->game()).ghost);
        if (!race_ || !race_->install_suspension(cp, record))
            throw FormatError(error_.empty() ? "Could not restore suspended race state." : error_);
        LOG_INFO("Suspend: resumed at %lld ms, limit %lld ms", (long long)race_->flow().time_ms(), (long long)race_->flow().setup().limit_ms);
        const bool last = last_championship_race();
        race_->set_last_race(last);
        if (audio::RaceSound* sound = race_->world().sound())
            sound->resume_run(audio::race_music(sequence_, setup_.race, last), v.player_was_held != 0);
        // The record's rules survive a retry or restart: the next run resolves from the record's event row, and a Quick
        // Race keeps its choice (a GT Mode sequence resolves each race's mod scale again).
        if (v.is_quick_race) setup_.tire_wear = race_->world().setup().tire_wear;
        if (v.is_quick_race) setup_.fuel_usage = race_->world().setup().fuel_usage;
        setup_.event_row = race_->world().setup().event_row;
        run_tire_wear_ = race_->world().setup().tire_wear;
        run_fuel_usage_ = race_->world().setup().fuel_usage;
        // The restored run was built without a start of its own (the snapshot holds where it is): the next run on this screen
        // builds the race again (rebuild_resumed). The player's settings stay the player's; without the menus, Exit leaves.
        resumed_ = true;
        setup_.scripted = menus_ == nullptr;
        career_linked_ = v.career_linked != 0;
        if (menus_) {
            // A resumed event bypasses enter_quick. Rebuild the same rows, labels and original laps before its result.
            fill_quick_work(0);
            make_painter(app);
        }
        open_pause(app);
    }
    // Settings -> Cameras: the camera editor (engine app/camera_editor.h) over a moment of a race on the course of the player's
    // last race with its car ([cameras] preview_*; Tsukuba and the disc's first car before any race): the computer drives it
    // alone for kEditorSteps from a standing start, unseen, then it is held still: nothing more is simulated or heard, and
    // nothing is kept. The picture is drawn through the camera being edited, its HUD and mirror too, with the editor over it;
    // Save writes the camera to config.ini ([custom_camera<n>]: its id's replaced, or added last when new); either way the
    // screen closes.
    static constexpr int kEditorSteps = 180;
    RaceScreen(App& app, gt3r::race::CustomCamera edit, bool is_new) : RaceScreen(app, nullptr, false) {
        // Reset's places, by anchor: following the car, the chase view; fixed to it, the roof view; the bonnet's centred seat
        // at 55 degrees, half its body roll; the driver's seat, the in-car view.
        editor_ = std::make_unique<gt3r::CameraEditor>(std::move(edit), is_new, [this](gt3r::race::CustomCamera::Mount m) {
            using gt3r::race::CustomCamera;
            const std::span<const race::CameraMount> mounts = race_ ? std::span<const race::CameraMount>(race_->world().visual(0).mounts()) : std::span<const race::CameraMount>();
            CustomCamera c;
            switch (m) {
            case CustomCamera::Mount::Body: c = race::DriveCamera::preset(race::DriveCamera::kRoof, mounts); break;
            case CustomCamera::Mount::Hood:
                c.offset = {};
                c.fov = 55;
                c.body_roll = 0.5f;
                break;
            case CustomCamera::Mount::Roof: { // (pitch and field of view as the game's roof view)
                const CustomCamera roof = race::DriveCamera::preset(race::DriveCamera::kRoof, mounts);
                c.offset = {};
                c.pitch = roof.pitch, c.fov = roof.fov;
                break;
            }
            case CustomCamera::Mount::Incar: c = race::DriveCamera::preset(race::DriveCamera::kInCar, mounts); break;
            case CustomCamera::Mount::Follow:
            default: c = race::DriveCamera::preset(race::DriveCamera::kChase, mounts); break;
            }
            c.mount = m;
            c.clamp();
            return c;
        });
        const auto preview = [&](const char* key) { return app.config().get("cameras", key).value_or(""); };
        if (const std::string course = preview("preview_course"); !course.empty()) setup_.course = course;
        if (std::none_of(courses_.begin(), courses_.end(), [&](const db::CourseEntry& c) { return c.label == setup_.course; }) && !courses_.empty())
            setup_.course = courses_.front().label;
        setup_.car = preview("preview_car");
        if (std::none_of(cars_.begin(), cars_.end(), [&](const db::CarEntry& c) { return c.label == setup_.car; }) && !cars_.empty())
            setup_.car = cars_.front().label;
        setup_.paint = u32(std::max(0, std::atoi(preview("preview_paint").c_str())));
        setup_.cars = 1, setup_.laps = 1, setup_.hud = true, setup_.auto_drive = true;
        setup_.skip = kEditorSteps; // (from a standing start, unseen)
        setup_.scripted = true;
        start(app);
        if (!race_) return;
        race_->silence();
        race_->set_editing(true);
        race_->set_blend(1);
        editor_->begin();
        race_->set_editor_camera(editor_->camera());
        LOG_INFO("Camera editor: %s, %s with %s", editor_->camera().name.c_str(), setup_.course.c_str(), setup_.car.c_str());
    }
    ~RaceScreen() override {
        if (race_) finish_export(app_, true); // (a screen gone mid-export: what was written is kept; sound, pacing back)
        feedback_.stop(app_.input(), 0);
        report();
        // Keep only classified finishers. An abandoned race must not replace the last result.
        if (online_ && race_ && net::lobby().host()) {
            const std::vector<net::NetRace::Standing> standing = online_->standings();
            std::vector<u8> ids;
            for (size_t car : race_->flow().order())
                if (car < standing.size() && standing[car].finished) ids.push_back(standing[car].id);
            if (!ids.empty()) net::lobby().note_result(std::move(ids));
        }
    }

    bool landscape_ui() const override { return !race_; }
    bool menu_input_any_device() const override { return !race_; }
    bool follows_aspect() const override { return race_ != nullptr; } // (Drive's lists are the app's own page)
    bool view_fills_narrow() const override { return race_ != nullptr && !quick_; } // (the race's menus: at 4:3 at least)
    bool active_race() const override {
        return race_ && !quick_ && !paused_ && !replay_paused_ && !editor_ && !free_photo_ && !export_ && !results_shown();
    }
    // The driving controls while the player drives, the pad over the race's menus and pauses, none over Drive's lists (tapped).
    gt3r::TouchLayout touch_layout() const override {
        if (editor_) return gt3r::TouchLayout::None; // (the editor is tapped and dragged directly)
        if (export_ || export_setup_ || (paused_ && online_ && online_ui_.list_open())) return gt3r::TouchLayout::None; // Direct controls over the replay.
        if (race_ && free_photo_) return gt3r::TouchLayout::Photo;
        // (The pad while the PIT STOP menu is up, the computer driving the car down the pit lane, and while the car is refueled, whose
        // button stops it; the driving controls otherwise.)
        const bool pit = (pit_open_ && pit_) || (race_ && race_->world().refuelling(0));
        return !race_ ? gt3r::TouchLayout::None : playing() && !pit ? gt3r::TouchLayout::Driving : gt3r::TouchLayout::Menu;
    }
    bool touch_nitrous() const override { return playing() && race_->world().nitrous_share(0).has_value(); } // (its meter shown)
    gt3r::TouchSwitches touch_switches() const override {
        if (!playing()) return {};
        return {.ghost = race_->ghost_to_switch(), .line = race_->line_to_switch(), .ghost_off = race_->ghost_off(), .line_off = race_->line_off()};
    }
    // The pit stop menu's items, tapped before any on-screen control over them.
    bool takes_touch(float x, float y) const override { return pit_open_ && pit_ && !race_->replaying() && RaceHud::movie_button_at(*pit_, x, y); }
    TouchTop touch_top(const gt3r::TouchControls& controls) const override {
        if (!race_) return {};
        if (monitor_ && race_->watched() && !race_->replaying()) return TouchTop::monitor(controls.screen().w, controls.config().size);
        if (panel_ && !results_shown()) return TouchTop::pace(controls.screen(), controls.config().size, paused_);
        return TouchTop::race();
    }
    // A replay, a demonstration or a Prologue lesson's guide film watched: not a pause, a quick menu, the results or a replay
    // held still, which are used.
    bool touch_fades() const override {
        if (quick_) return race_ && guide_page_ && !guide_told_;
        if (free_photo_) return true; // (the photo mode's controls fade off the picture; SAVE stays)
        return race_ && race_->viewing() && !paused_ && !replay_paused_ && !results_shown();
    }
    bool back_is_start() const override { return playing(); } // (Android's back while driving: the pause, never the reverse gear)
    // The Discord status (app/presence.h): the kind of run and the course, the car, the lap and the place.
    bool presence(App& app, net::PresenceText& t) override {
        if (!race_) return false;
        net::RacePresence r;
        r.sequence = sequence_.empty() ? setup_.sequence : sequence_;
        r.online = online_ != nullptr, r.replay = race_->replaying() || saved_replay_, r.demonstration = demo_ || race_->demonstrating();
        r.course = course_title(app, setup_.course);
        r.car = race_->car_name(0);
        const race::RaceFlow& f = race_->flow();
        r.cars = int(f.car_count()), r.place = r.cars > 0 ? f.place(0) : 0, r.lap = r.cars > 0 ? f.lap_shown(0) : 0;
        r.laps = race_->laps(), r.finished = f.player_finished();
        if (r.online) r.players = r.cars;
        t = net::race_presence(r);
        return true;
    }

    bool holds_dynamic_resolution() const override { return benchmark_ != nullptr; }
    bool leaves_scene_out() const override { return race_ && !race_->picture_drawn(); }

    void update(App& app, double dt) override {
        // (The time from the last frame's drawing to this update: its present and the events.)
        if (render_end_ns_) outside_ns_ = SDL_GetTicksNS() - render_end_ns_;
        // The photo modes' and the video export's hints: a pad's buttons where player 1 plays with one (a phone's too).
        pad_hints_ = !app.touch_ui() || app.input().kind(0) != gt3r::DeviceKind::Keyboard;
        const MenuInput& m = app.menu();
        if (editor_) return update_camera_editor(app, dt);
        // (`section=1`: the race runs on from where the skipped steps left it; the device test told it is ready)
        if (setup_.section && race_ && !section_told_) {
            section_told_ = true;
            app.device_test_ready([this] { race_->back_to_section_start(), clock_ = 0; });
        }
        // (a race that can come to the results page: not the menus' scene, a demonstration or a replay; results_shown's)
        if (race_ && !results_asked_ && !setup_.section && app.vfs() && !race_->menu_scene() && !race_->replaying() && !race_->demonstrating() && !demo_ && !saved_replay_)
            results_asked_ = true, read_results_ahead(app);
        if (race_) {
            const auto word = [&](const char* key, const char* otherwise) { return gt3r::to_lower(app.config().get("cameras", key).value_or(otherwise)); };
            race_->set_view_options(word("race_views", "original") == "all", word("in_car_shake", "on") != "off");
            race_->allow_mod_visuals(!editor_ && !free_photo_ && !benchmark_);
        }
        if (race_) race_->set_lap_named(settings_.display.config), race_->age_notice(dt);
        gt4_photo_pause_ = gt3r::to_lower(app.config().get("replays", "gt4_photo_pause").value_or("on")) != "off";
        if (race_) race_->set_effect_settings(app.effect_settings()), race_->set_replay_style(settings_.replay_mode == "DIVE" ? race::ReplayStyle::Dive : settings_.replay_display ? race::ReplayStyle::Display : race::ReplayStyle::Plain), race_->set_replay_display(settings_.replay_display);
        if (benchmark_) {
            if (!race_ || !race_->replaying() || benchmark_->complete()) {
                app.pop();
                return;
            }
            player_input_ = {};
            run_steps(app, dt);
            if (race_->replay_done()) {
                benchmark_->finish(race_->world().played_end_match(), unsigned(race_->world().played_steps()));
                app.pop();
            }
            return;
        }
        if (!playing()) feedback_.stop(app.input(), 0);
        else app.note_driving(); // (mouse steering: the arrow kept in view and in the window)
        if (online_) {
            online_->frame(dt);
            online_ui_.frame(*online_, dt);
            if (online_->over()) return app.pop(); // (the host is back in its lobby)
        }
        if (quick_ && race_) return update_quick(app, m, dt);
        // Keep playing through a requested exit. No new camera, seek or photo commands during the fade.
        if (replay_exit_.active()) {
            if (!replay_exit_.advance(dt) && !race_->demo_over() && !(race_->replaying() && race_->replay_done()))
                return run_steps(app, dt);
            replay_exit_ = {};
            return finish_view(app);
        }
        // An event's Preview: the replay's buttons; Start ends it (code 1, as the Demonstration's), and so does the race's end, the
        // car in the player's place finished (❓ judged: the original's ended as its field crossed the line together).
        if (menus_ && sequence_ == "race_view" && race_ && !paused_ && !replay_paused_) {
            if (!race_->demonstrating()) return leave_to_menus(app);
            if (m.pressed(PadButton::Start) || race_->flow().player_finished()) return replay_exit_.begin();
        }
        if (!race_) {
            prepare_lists();
            const auto choice = drive_lists_.update(app.window(), m, app.pointer(), dt, course_sel_, car_sel_, false);
            if (choice == gt3r::DriveLists::Result::Back) return app.pop();
            if (choice == gt3r::DriveLists::Result::Drive) {
                setup_.course = courses_[size_t(course_sel_)].label;
                setup_.car = cars_[size_t(car_sel_)].label;
                start(app);
            }
            return;
        }
        sync_export_preview();
        // The video export's setup (over the photo mode, it is kept as it was: back from the setup goes back to it).
        if (export_setup_) {
            if (!export_source() || !replay_paused_) export_setup_.reset();
            else return update_export_setup(app, m, dt);
        }
        if (free_photo_) {
            // R3 (or its button tapped): Gran Turismo 4's photo pause instead, kept as the setting.
            if (gt4_switch_allowed() && !photo_buttons_hidden() && (m.pressed(PadButton::R3) || hint_tapped(app, free_photo_hint_)))
                return switch_photo_pause(app, true);
            // Its "Video export" button (a tap or a click; on a pad Triangle + Right): the setup over the replay held still.
            if (export_allowed() && hint_tapped(app, export_hint_)) return open_export_setup(app);
            free_photo_->update(app, m, dt);
            if (free_photo_->video_asked() && export_allowed() && !photo_buttons_hidden()) return open_export_setup(app);
            if (free_photo_->closed()) {
                free_photo_.reset();
                // Opened in place of Gran Turismo 4's photo pause: the replay goes on, as after that pause. Opened over a replay
                // held still (R3): it stays held. The race's pause comes back.
                if (std::exchange(free_photo_held_, false) && race_->viewing() && !paused_ && !race_->replay_done())
                    set_replay_held(false);
            }
            return;
        }
        if (photo_) return update_photo(app, m, dt);
        if (update_export(app, m)) return;
        // A replay's and a demonstration's keys; Select holds it still (SimplePause: Select again goes on), or opens the photo pause
        // in the Replay Theater and the photo drive (PhotoPause, RaceBasic::vf149 0x38B0E0 with the race's +0xE404).
        if (export_) {
            // (a video export: no replay keys meanwhile, update_export's own)
        } else if (race_->viewing() && !paused_ && !results_shown()) {
            // (Ours: with [replays] gt4_photo_pause off, our photo mode there instead, the replay held still while it is up.)
            if (m.pressed(PadButton::Select) && !race_->replay_done() && photo_pause_place() && !replay_paused_) {
                if (gt4_photo_pause_) return open_photo(app);
                return open_free_photo_held(app);
            }
            // (SimplePause::vf4 0x3C3A90: Select or cancel ends it)
            if ((m.pressed(PadButton::Select) || (replay_paused_ && m.pressed(PadButton::Triangle))) && !race_->replay_done())
                set_replay_held(!replay_paused_);
            if (replay_paused_ && (m.pressed(PadButton::R3) || hint_tapped(app, free_photo_hint_)) && free_photo_allowed()) return open_free_photo(app);
            if (scrub_check_due()) return scrub_check();
            if (replay_paused_ || scrubber_.seek().active()) return update_scrub(app, m, dt);
            scrubber_.transport().tick_ui(dt);
            scrub_preset();
            race::ReplayPad pad;
            const int v = m.pressed(PadButton::Up) ? -1 : m.pressed(PadButton::Down) ? 1 : 0;
            pad.up = v < 0, pad.down = v > 0;
            pad.cross = m.pressed(PadButton::Cross), pad.square = m.pressed(PadButton::Square), pad.circle = m.pressed(PadButton::Circle);
            pad.l1 = m.pressed(PadButton::L1), pad.r1 = m.pressed(PadButton::R1), pad.l2 = m.pressed(PadButton::L2), pad.r2 = m.pressed(PadButton::R2);
            pad.l3 = m.pressed(PadButton::L3) && scrubber_.transport().normal_speed(); // (at another speed of ours L3 does nothing)
            pad.left_held = m.held(PadButton::Left), pad.right_held = m.held(PadButton::Right), pad.triangle_held = m.held(PadButton::Triangle);
            race_->view_input(pad);
        } else {
            replay_paused_ = false;
        }
        // A demonstration ends when its recording runs out, or on Start; the title's time-out's on any button, and the time-out with
        // it (0x10BBB0's end code 2).
        const bool attract_left = attract_ && menus_ && race_->demonstrating() && any_button_pressed(m);
        if (attract_left) menus_->game().menu_result = "terminate";
        if (race_->demonstrating()) {
            if (race_->demo_over()) return finish_view(app);
            if (m.pressed(PadButton::Start) || attract_left) return replay_exit_.begin();
        }
        // A license test's run ended with a time: its staff come out, passed or not (0x3BC6E0 → 0x409138; a run failed by the rules
        // has no result and brings no one out; nor does a demonstration, which has no result either).
        if (is_license(sequence_) && !prologue_hud_ && !race_->replaying() && !race_->demonstrating() && race_->flow().player_finished() && !race_->license_failed())
            race_->world().license_result(prize_level() < 3);
        // A replay: Start ends it; the title's time-out's any button, and the time-out with it (0x10BBB0's end code 2).
        if (race_->replaying()) {
            if (is_license(sequence_) && !prologue_hud_ && menus_) race_->license_replay_sound(prize_level());
            else if (saved_replay_ && is_license(setup_.sequence) && !prologue_hud_) race_->license_replay_sound(saved_prize_level());
            const bool terminate = attract_ && menus_ && any_button_pressed(m);
            if (terminate) menus_->game().menu_result = "terminate";
            if (m.pressed(PadButton::Start)) replay_quit_ = true;
            if (race_->replay_done()) return finish_view(app);
            if (terminate || m.pressed(PadButton::Start)) return replay_exit_.begin();
        } else if (results_shown()) {
            if (is_license(sequence_)) race_->license_sound(prize_level());
            // The results page (the game's results movie, else a plain page): leaving it ends the run.
            if (!result_ && !result_tried_) {
                // Record a passed GT4 test once, even if the player closes the app on this page.
                if (sequence_ == "license" && menus_ && !setup_.is_quick_race && !prologue_hud_ && prize_level() < 3) report_result();
                open_results(app);
            }
            bool leave = false;
            if (points_exit_.active()) {
                if (!points_exit_.advance(dt)) return;
                leave = true;
            } else if (result_) {
                race_->board().follow(race_->flow());
                if (m.vertical()) result_->key(m.vertical() < 0 ? 0x26 : 0x28);
                if (prologue_license_ && license_page()) { // (its RETRY and EXIT side by side; a letter of the name taken back)
                    if (m.horizontal()) result_->key(m.horizontal() < 0 ? 0x25 : 0x27);
                    if (m.pressed(PadButton::Triangle)) result_->key(0x1B);
                }
                if (race_->car_count() > size_t(menu::kGridRows) && !is_license(sequence_) && !online_) turn_results(m.pressed(PadButton::Cross), m.horizontal(), dt);
                else if (m.pressed(PadButton::Cross) && !online_) result_->key(0x20);
                if (license_page()) RaceHud::point_movie(app, *result_); // (its RETRY and EXIT, as the pause's entries)
                result_->advance(float(dt));
                // (an online race's page stays until the players leave it: the movie's own end starts it again)
                if (online_ && result_exit_) result_exit_ = false, result_->restart(), race_->board().touch();
                leave = result_exit_;
                // Drivers Point clears the rows only. Point Ranking and ordinary results already fade the whole picture.
                if (leave && points_phase_ == 1) return points_exit_.begin();
            } else if (m.pressed(PadButton::Cross) && !online_) {
                const size_t rows = race_->board().rows().size();
                if (race::results_page_range(rows, results_page_ + 1).first != race::results_page_range(rows, results_page_).first)
                    ++results_page_;
                else
                    leave = true;
            }
            if (online_ && m.pressed(PadButton::Cross) && !paused_) { // (back to the lobby: the host takes everyone there)
                result_.reset();
                return app.pop();
            }
            if (online_ && paused_) close_pause("continue"); // (finished behind the pause window)
            if (leave && is_license(sequence_) && license_retry_) {
                // RETRY: the result given, the test again at once (end code 4).
                end_suspended_run(app, race_->run_id_u64());
                license_retry_ = false;
                result_.reset(), result_tried_ = false;
                report_result();
                if (!rebuild_resumed(app)) return app.pop();
                race_->set_player(player_choice());
                race_->begin_run(false);
                reported_ = false;
                clock_ = 0;
                return;
            }
            if (leave) {
                result_.reset();
                report_result();
                race_->end_run(!demo_ && (sequence_.empty() || sequence_ == "single_race" || sequence_ == "solo_event" || sequence_ == "championship"));
                if (!race_->replaying()) return finish_run(app);
            }
        } else if (m.pressed(PadButton::Start) && !paused_) {
            LOG_INFO("Drive: paused by Start%s", app.touch_held("drive.pause") ? " (the on-screen pause)" : "");
            open_pause(app);
            return;
        }
        if (paused_) {
            read_controls(app, false); // (what is held as the pause ends is not pressed anew)
            if (online_) player_input_ = {}, run_steps(app, dt); // (an online race waits for nobody)
            return update_pause(app, m, dt);
        }
        if (setup_.save_replay > 1 && race_->run_steps() >= size_t(setup_.save_replay)) setup_.save_replay = 0, save_replay(app);
        const bool pit_menu = update_pit_menu(app, m, dt);
        const char* bspec_se = nullptr; // B-spec's UI / command sound for this frame (0x3D8DB8 +0x9C -> 0x393548)
        if (race_->watched() && !pit_menu) {
            if (photo_pause_here() && m.pressed(PadButton::Select)) return open_photo(app); // (the photo drive's B-spec run)
            // B-spec's keys (the help strip's): Left / Right the pace, Triangle overtake, Cross the view,
            // R2 the display, Up / Down the car the views follow, Circle the pit (the player's car in at the
            // next pit entry), R1 the Race Monitor.
            // The Race Monitor's view speed (0x3D95F0): L1 held, Left one slower, Right one faster, x1 .. x3 (0x3DA008, 0x3D9FB8);
            // the pace is not changed then.
            // While L1 is held the speed's "x N" blinks: the monitor's count +0x90 (60ths of a second, mod 32, from L1's press or the
            // last change: 0x3D8EA8, 0x3D9668) shows it while its bit 4 is clear (0x3DBC14).
            monitor_l1_ = monitor_ && m.held(PadButton::L1);
            monitor_blink_ = std::fmod(monitor_blink_ + dt * 60.0, 32.0);
            if (monitor_ && m.pressed(PadButton::L1)) monitor_blink_ = 0, bspec_se = "cursor";
            if (monitor_l1_) {
                if (m.pressed(PadButton::Left)) {
                    if (monitor_speed_ >= 2) --monitor_speed_, monitor_blink_ = 0, bspec_se = "cursor";
                    else bspec_se = "disable";
                }
                if (m.pressed(PadButton::Right)) {
                    if (monitor_speed_ < 3) ++monitor_speed_, monitor_blink_ = 0, bspec_se = "cursor";
                    else bspec_se = "disable";
                }
            } else if (m.horizontal()) bspec_se = race_->bspec_pace(m.horizontal()) ? "cursor" : "disable";
            if (m.pressed(PadButton::Triangle)) bspec_se = race_->bspec_overtake() ? "ok" : "disable";
            // (Cross with the Race Monitor up: Show Map, 0x3D95F0 bits 0xC00 turning the monitor's +0x70 over)
            if (m.pressed(PadButton::Cross)) {
                if (monitor_) monitor_map_ = !monitor_map_, bspec_se = "cursor";
                else race_->next_view();
            }
            if (!monitor_ && !race_->replaying() && m.pressed(PadButton::R2)) {
                race_->toggle_bspec_display();
                bspec_se = "ok";
            }
            if (m.vertical()) {
                race_->select_car(m.vertical());
                if (monitor_) bspec_se = "cursor";
            }
            if (m.pressed(PadButton::Circle)) bspec_se = race_->bspec_pit() ? "ok" : "disable";
            if (m.pressed(PadButton::R1)) bspec_se = toggle_monitor(app) ? "ok" : "disable";
        }
        if (monitor_) monitor_->advance(float(dt));
        // The player's controls: the views and the pause by the controller's own buttons, as they go down.
        const auto [views, menu_buttons] = read_controls(app, pit_menu);
        const bool mine = !race_->watched() && !race_->replaying();
        if (mine ? (views & input::RaceInput::kPlayView) != 0 && !race_->viewing() : !race_->watched() && !race_->viewing() && (m.pressed(PadButton::R1) || m.pressed(PadButton::Select))) {
            race_->next_view(); // (nothing during the opening shots)
            LOG_INFO("Drive: the view now %d%s%s", race_->mount(), app.touch_camera() ? " (the on-screen CAM)" : "", race_->opening() || race_->opening_tv() ? ", unchanged under the opening shots" : "");
        }
        if (playing()) {
            // (the player's pad or wheel unplugged: the race waits)
            const std::string device = app.input().kind(0) == gt3r::DeviceKind::Keyboard ? std::string() : app.input().device_name(0);
            const bool lost = !device_.empty() && device != device_ && !online_;
            device_ = device;
            if (lost) LOG_INFO("Drive: the player's controller is gone: paused");
            if (lost || (menu_buttons & input::RaceInput::kPause)) {
                if (!lost) LOG_INFO("Drive: paused by the race's pause button");
                open_pause(app);
                return;
            }
        }
        // The refuelling stopped (0x3BAC80: the bar's accept; the help strip's "%Be" is Cross).
        if (!pit_menu && race_->world().refuelling(0) && (m.pressed(PadButton::Cross) || m.pressed(PadButton::Circle)) && !race_->replaying()) {
            LOG_INFO("Drive: the refuelling stopped at %.1f s", double(race_->flow().time_ms()) / 1000);
            race_->stop_refuel();
        }
        update_panel(app, dt);
        // Into the pits, or at the player's finish, the live view again: FINISH and the results page are seen over the race
        // (✔ the original's championship race watched in the monitor at x3: its last lap, then FINISH on the live view).
        if (monitor_ && (race_->world().pit_stage(0) != 0 || race_->flow().player_finished())) monitor_.reset();
        if (mine && !race_->viewing()) {
            // (a headset's head looks round; the on-screen controls' look around on every layout)
            const bool free_stick = (touch_look_ || (!app.input().wheel_steering(0) && !input::console_layout(app.input(), 0))) && !vr::head_looks(app);
            race_->set_look((player_input_.views & input::RaceInput::kLeftView) != 0, (player_input_.views & input::RaceInput::kRightView) != 0, free_stick ? player_input_.stick[2] : 0,
                            free_stick ? player_input_.stick[3] : 0);
        } else {
            race_->set_look(false, false, 0, 0);
        }
        look_back_ = mine ? (player_input_.views & (input::RaceInput::kBackView | input::RaceInput::kRearView)) != 0 : gt3r::race::look_back_held(app.input().race_pad(0), false);
        song_controls(app, dt);
        run_steps(app, dt);
        // B-spec's position-change chime (0x3D9A80 -> 0x3D9104: effect 0x30 "chime") and command /
        // Race Monitor effects (0x3D9118 -> 0x393548, at the menus' effect level).
        if (race_->watched() && !race_->replaying() && !race_->flow().player_finished()) {
            if (bspec_chime_.step(race_->flow().order(), race_->flow().time_ms())) bspec_se = "chime";
        } else {
            bspec_chime_.reset();
        }
        if (bspec_se)
            if (audio::AppSound* sound = app.sound()) sound->menu().play(bspec_se);
    }

    // Keep the PS2 view on the simulation clock. In particular, an
    // accelerated B-spec race still has one sample per original step.
    void achievement_frame() {
        auto* memory = app_.achievements.memory();
        // Menu launches also set setup_.scripted to bypass the car/course
        // picker. from_menus_ separates them from GT4R_RACE launches.
        if (!memory || !from_menus_ || !menus_ || online_ || demo_ || attract_ || setup_.auto_drive ||
            setup_.is_quick_race || setup_.world_record || quick_ || race_->viewing() || race_->menu_scene() ||
            !race_->run_steps()) return;
        const auto& world = race_->world();
        const auto* session = world.session();
        const auto& flow = race_->flow();
        if (!session || !session->gt4_rules() || !flow.car_count()) return;
        const auto& g = menus_->game();
        auto& r = achievement_run_;
        if (race_->run_steps() == 1 || !r.mode) {
            r = {};
            r.mode = race::gt4_sequence(sequence_);
            if (!r.mode || !app_.db()) return;
            r.event = sequence_ == "championship" ? championship_race() : g.race.race;
            if (r.event.empty()) r.event = setup_.race;
            if (r.event.empty() && sequence_ == "single_race") r.event = "sample_entry_6";
            if (r.event.empty() && sequence_ == "time_trial") r.event = "sample_timetrial";
            r.course = setup_.course;
            if (!race::gt4_identify(r, *app_.db(), region_of(app_))) return;
            r.count = std::min({flow.car_count(), world.session_entries().size(), r.cars.size()});
            r.laps = flow.setup().laps;
            for (size_t i = 0; i < r.count; ++i) {
                auto& car = r.cars[i];
                car.id = u32(world.session_entries()[i].equipment.part(sim::Equipment::Car));
                car.paint = race_->entry(i).paint;
            }
        }
        if (!r.count) return;
        for (size_t i = 0; i < r.count; ++i) {
            auto& car = r.cars[i];
            const auto& body = session->record(i);
            car.x = body.pos.x.host(), car.y = body.pos.y.host(), car.z = body.pos.z.host();
            car.control = u8(body.control);
            car.driver = body.driver_kind;
            car.front = world.fitted_tire(i, 0);
            car.rear = world.fitted_tire(i, 1);
            car.set_timing(flow, i);
        }
        if (r.grid) {
            // Publish the configured field before the first driving tick,
            // including on a retry that went straight to the grid.
            race::gt4_race(*memory, g, r);
            app_.achievements.frame();
            r.grid = false;
        }
        const auto& me = session->record(0);
        r.clock = u32(flow.clock());
        r.lap_ms = u32(std::max<s64>(0, flow.lap_ms(0)));
        r.position = flow.place(0);
        r.camera = race_->player_view().value_or(0);
        r.mini = !race_->car_view();
        r.bspec = race_->watched();
        r.aids = me.ascc_status || me.tcs_status;
        r.gear = me.gear;
        r.speed_kmh = world.cars()[0].speed * 3.6f;
        r.penalty = session->gt4_record(0).aids.start_count;
        r.hit = session->gt4_record(0).phases.hit.host();
        for (size_t w = 0; w < 4; ++w) r.road[w] = me.g[w].material;
        r.finished = flow.player_finished();
        r.finish_ms = r.finished ? u32(std::max<s64>(0, flow.run_ms(0))) : 0;
        r.score = race_->aspec_taken();
        if (r.finished && is_license(sequence_)) {
            const int grade = prize_level();
            r.result = race_->license_failed() ? -1 : grade < 3 ? grade + 2 : 0;
            if (r.result >= 0) r.result_ms = u32(flow.run_ms(0));
        }
        race::gt4_race(*memory, g, r);
        app_.achievements.frame();
    }

    void run_steps(App& app, double dt) {
        // Whole simulation steps for the time that has passed (at most four a frame).
        const Uint64 t0 = SDL_GetTicksNS();
        // Whole simulation steps for the time the shown frames advance (paced by the display's
        // refresh: the shared engine's pacer), the frame drawn between the last two.
        // (An online race steps by the clock its machines share.)
        const double paced = pacer_.step(dt);
        clock_ += paced;
        const float length = race_->step_length(); // (a recording of Europe's own: 50 steps a second)
        int due = online_ ? online_->steps(paced) : std::min(4, int(clock_ / length));
        if (due > 0 && !online_) clock_ = due == 4 ? 0 : clock_ - due * double(length);
        // (A video of an online race: one step a frame, the frames held to the clock by the recording; video_recorder.h.)
        // (A replay's video export: a step whenever the last one's renders are drawn, a few a frame at most, as fast as the
        // frames draw; each step's sound captured after it.)
        const bool filmed = (online_ && app.recording() && online_->phase() == net::NetRace::Phase::Racing) || export_ || benchmark_ != nullptr;
        if (filmed) due = benchmark_ ? 1 : !export_ ? 1 : export_->want_step() ? 1 : 0;
        for (int n = 0; n < due; ++n) {
            // (the Race Monitor up: its speed's steps a frame, RaceBase::vf74 0x389A48 with vf30's scale from 0x3D8B00)
            int steps = race_->viewing() ? race_->view().speed() : monitor_ && race_->watched() && !race_->replaying() ? monitor_speed_ : 1;
            if (export_ || benchmark_) steps = 1; // (one step per frame, whatever the replay's speed)
            if (!benchmark_ && scrub_speed_applies()) { // (ours: the replay at 1/4x .. 4x, the original's x4 set aside meanwhile)
                scrub_steps_ += scrubber_.transport().speed();
                steps = int(scrub_steps_);
                scrub_steps_ -= steps;
            }
            for (int k = steps; k-- > 0;) {
                race_->step(player_input_, setup_.auto_drive || spectator_ || (setup_.auto_after > 0 && race_->run_steps() >= size_t(setup_.auto_after)));
                if (app.achievements.active()) achievement_frame();
                // The monitor closes at the finish or pit entry. Extra accelerated steps here make mileage and wear
                // depend on which slot of a 2x/3x frame crossed the line.
                if (monitor_ && (race_->flow().player_finished() || race_->world().pit_stage(0) != 0)) {
                    monitor_.reset();
                    break;
                }
            }
            if (benchmark_) benchmark_->note_sim_ticks(steps);
            if (setup_.section) race_->note_section_step();
            if (const sim::Session* session = race_->world().session(); session && playing()) feedback_.step(input::car_feel(*session, 0), length);
            if (export_) {
                export_->stepped(app.audio(), race_->replay_done());
                if (n + 1 == due && due < 8 && export_->want_step()) ++due; // (a step with no renders: the next at once)
            }
        }
        const Uint64 feedback_start = SDL_GetTicksNS();
        gt3r::hitch::work.steps_ms += double(feedback_start - t0) / 1e6;
        if (playing()) feedback_.frame(app.input(), 0, input::FeedbackOptions::from(controllers_.port[0], wheel_.wheel), dt);
        else feedback_.stop(app.input(), 0);
        gt3r::hitch::work.feedback_ms += double(SDL_GetTicksNS() - feedback_start) / 1e6;
        float blend = filmed ? 1.0f : online_ ? online_->alpha() : float(clock_ / length);
        if (scrub_speed_applies() && scrubber_.transport().speed() < 1)
            blend = std::min(1.0f, float(scrub_steps_ + clock_ / length * scrubber_.transport().speed()));
        race_->set_blend(blend);
        step_ns_ += SDL_GetTicksNS() - t0;
        if (setup_.section) app.device_test_race({race_->section_place(), due, double(SDL_GetTicksNS() - t0) / 1e6});
    }

    // Another window in front: the player's input stops coming, so the race he drives waits (with the motors and the wheel
    // still), unless his controllers are read in the background.
    void on_event(App& app, const SDL_Event& e) override {
        if (!race_) drive_lists_.event(e);
        if (editor_) { // the camera editor takes the pointer (and the race never pauses)
            if (race_) editor_->event(e, editor_scene());
            return;
        }
        if (e.type == SDL_EVENT_DID_ENTER_FOREGROUND) {
            bg_episode_.foreground();
            return;
        }
        if (e.type == SDL_EVENT_WILL_ENTER_BACKGROUND || e.type == SDL_EVENT_DID_ENTER_BACKGROUND) {
            save_background_suspend(app);
#if GT3R_XR
            if (e.type == SDL_EVENT_DID_ENTER_BACKGROUND && app.xr() && playing() && !online_) { // (a headset's system menu came up: app_xr.cpp)
                feedback_.stop(app.input(), 0);
                open_pause(app);
            }
#endif
            return;
        }
        if (e.type != SDL_EVENT_WINDOW_FOCUS_LOST || !playing() || online_) return;
        SDL_Window* window = SDL_GetWindowFromID(e.window.windowID);
        if (window && (SDL_GetWindowFlags(window) & SDL_WINDOW_NOT_FOCUSABLE)) return; // (a scripted run's)
        if (gt3r::race::focus_loss(true, app.input().reads_background(), false) != gt3r::race::FocusLoss::Pause) return;
        LOG_INFO("Drive: paused, the window lost the focus");
        feedback_.stop(app.input(), 0);
        open_pause(app);
    }

    void on_quit(App& app) override { save_background_suspend(app); }

    // The player drives now: not a menu, a pause, a replay or demonstration, B-spec or a scripted run, nor a run that is over.
    bool playing() const {
        return race_ && !quick_ && !paused_ && !demo_ && !setup_.auto_drive && !race_->watched() && !race_->replaying() && !race_->demonstrating() && !race_->over() &&
               !race_->flow().player_finished();
    }

    // The player's controller this frame (player_input_), and its views and menu buttons that went down.
    std::pair<u32, u32> read_controls(App& app, bool directions_taken) {
        const bool mine = !race_->watched() && !race_->replaying();
        player_input_ = input::read_player(app.input(), 0, wheel_, !mine ? input::Mode::Watch : directions_taken ? input::Mode::DriveNoDirections : input::Mode::Drive);
        if (mine && app.touch_camera()) player_input_.views |= input::RaceInput::kPlayView; // (the on-screen CAM, on every layout)
        if (mine && (app.touch_look_back() || rear_zone_held(app))) player_input_.views |= input::RaceInput::kBackView; // (REAR button or adjustable touch zone)
        touch_look_ = mine && app.touch_look();
        if (touch_look_) player_input_.stick[2] = (*app.touch_look())[0], player_input_.stick[3] = (*app.touch_look())[1]; // (and the look around)
        if (mine && app.touch_action(gt3r::TouchAction::Ghost)) player_input_.special |= input::RaceInput::kGhost;
        if (mine && app.touch_action(gt3r::TouchAction::Line)) player_input_.special |= input::RaceInput::kBestLine;
        const std::pair<u32, u32> down{player_input_.views & ~last_views_, player_input_.menu & ~last_menu_};
        // Up (BUTTON_GHOST): the best lap's ghost shown or hidden.
        if (mine && (player_input_.special & ~last_special_ & input::RaceInput::kGhost)) race_->toggle_ghost();
        // R3, the Modern layout's Down (BUTTON_LICENCE_BEST_LINE): a license test's driving line shown or hidden.
        if (mine && !paused_ && !quick_ && (player_input_.special & ~last_special_ & input::RaceInput::kBestLine)) race_->toggle_driving_line();
        last_views_ = player_input_.views, last_menu_ = player_input_.menu, last_special_ = player_input_.special;
        return down;
    }

    void render(App& app, Ui& ui) override {
        free_photo_hint_ = {}, export_hint_ = {}; // (drawn again below where they are shown)
        if (!race_) {
            prepare_lists();
            drive_lists_.draw(ui, error_);
            return;
        }
        race_->hold_picture(scrubber_.picture_held(), scrubber_.take_freeze()); // (a seek in flight: the picture before it)
        if (!paused_) race_->update_overlay_sounds();
        const Uint64 t0 = SDL_GetTicksNS();
        if (free_photo_ && !export_setup_) {
            free_photo_->render(app, ui, {0, 0, ui.width(), float(Ui::kHeight)});
            if (!photo_buttons_hidden()) {
                const bool gt4 = gt4_switch_allowed();
                draw_free_photo_hint(app, ui, gt4 ? "{R3} GT4 photo pause" : nullptr, "GT4 photo pause", export_allowed(),
                                     free_photo_->ui_alpha(app)); // (fading as the photo mode's own UI fades when idle)
            }
            last_frame_ns_ = 0;
            return;
        }
        if (photo_) {
            // The photo pause: its finder and movie; the photo's page over them.
            photo_->render(ui);
            if (free_switch_allowed()) draw_free_photo_hint(app, ui, "{R3} free photo mode", "Free photo mode");
            if (photo_saving_ && menus_) {
                const float scale = float(Ui::kHeight) / 480.0f, x = (ui.width() - 640 * scale) / 2;
                if (!painter_) painter_ = make_menu_painter(app);
                painter_->draw(*menus_, x, scale);
                if (const float cover = menus_->fade_cover(); cover > 0) ui.fill(0, 0, ui.width(), Ui::kHeight, Color{0, 0, 0, u8(std::clamp(cover, 0.0f, 1.0f) * 255.0f)});
            }
            last_frame_ns_ = 0;
            return;
        }
        if (license_page() && !prologue_hud_) {
            // The test's results page: the race in its live inset (the movie's picture, 300 x 225 at
            // its scale; it starts over the whole picture and shrinks into place) on black.
            // A passed test's page has no inset (no "screen" picture in the movie's PASSED part): the
            // race fills the picture, the trophy turns in front (0x3E0E38).
            ui.fill(0, 0, ui.width(), Ui::kHeight, Color{0, 0, 0, 255});
            const SDL_FRect c = RaceHud::canvas();
            if (inset_shown_) {
                const float k = c.h / 480.0f, w = 300 * inset_.scale * k, h = 225 * inset_.scale * k;
                race_->render(ui, {c.x + inset_.x * k - w / 2, c.y + inset_.y * k - h / 2, w, h}, false);
            } else {
                race_->render(ui, {0, 0, ui.width(), float(Ui::kHeight)}, false);
            }
            // The race display's three target times stay over a passed test's page.
            if (hud_ && hud_->ready() && prize_level() < 3) {
                HudState t;
                t.license = true;
                for (int q = 0; q < 3; ++q) t.targets[q] = test_time(q);
                hud_->draw_license_targets(ui, t);
            }
        } else if (quick_ && is_license(sequence_) && !race_->players_run() && !race_->page_demo() && !prologue_hud_) {
            // (A license test's page with no run and no demonstration to play has no scene behind it; Prologue's shows the
            // recorded run.)
            ui.fill(0, 0, ui.width(), Ui::kHeight, Color{0, 0, 0, 255});
        } else {
            if (export_) {
                // (Its own renders of the race, the preview and its panel alone: none of the race's 2D, the replay's
                // display, the notices or the hints over it.)
                export_frame(app, ui, {0, 0, ui.width(), float(Ui::kHeight)});
                last_frame_ns_ = 0;
                return;
            }
            // (As the menus come up after a run, before they are drawn: the picture a saved replay shows.)
            const bool keep_picture = menus_ && replay_picture_.empty() && quick_ && race_->has_run() && !race_->replaying();
            race_->render(ui, {0, 0, ui.width(), float(Ui::kHeight)}, look_back_, !quick_, monitor_covers() || (app.leaves_race_out() && !keep_picture));
            if (keep_picture)
                replay_picture_ = replay_picture(app.renderer());
        }
        if (quick_) {
            if (guide_page_ && race_->guide_run() && prologue_hud_ && hud_) { // (the recorded run's monitors)
                race_->fill(hud_state_, *hud_);
                hud_state_.lap_ms = s64(race_->guide_time() * 1000);
                PrologueHud::Extra e = prologue_extra();
                e.live = false, e.guide = e.pedals = true, e.onboard = false, e.over_t = -1, e.penalty = 0, e.wrong_way = false;
                hud_state_.replay_display = true;
                prologue_hud_->draw(ui, hud_state_, e);
            }
            // The race's menus over the scene.
            const float scale = float(Ui::kHeight) / 480.0f, x = (ui.width() - 640 * scale) / 2;
            if (painter_) painter_->draw(*menus_, x, scale);
            if (const float cover = menus_->fade_cover(); cover > 0) ui.fill(0, 0, ui.width(), Ui::kHeight, Color{0, 0, 0, u8(std::clamp(cover, 0.0f, 1.0f) * 255.0f)});
            last_frame_ns_ = 0; // (the race's frame times count the race's frames only)
            return;
        }
        // The results page goes up at the player's finish over the race display, which goes on under it: its
        // movie's first 3.3 s show nothing (result.strb's root waits on its sprite 1), so FINISH and the A-spec
        // points are seen first (✔ the original's: the page up at the FINISH state, the rows ~3.5 s after the line).
        // A license test's display goes out over 0.25 s from the test's end under its page (RaceLicenseDisplay 0x3BCFF0 and
        // virtual 36: its fader +0xBC), its words on their own times. (Nor is it drawn under the Race Monitor.)
        const bool monitor_up = monitor_ && race_->watched() && !race_->replaying();
        // Display belongs to the live B-spec view. Keep the pit controls and finish, and let camera mods
        // keep directing the race even while their HUD drawings are hidden.
        const bool hidden = race_->bspec_display_hidden() && !results_shown();
        const bool license_fading = is_license(sequence_) && !prologue_hud_ && results_shown();
        if (setup_.hud && !monitor_up && (!results_shown() || !is_license(sequence_) || (prologue_hud_ && license_page()) || license_fading)) {
            std::span<const gt3r::overlay::Command> overlays;
            const auto prepare_overlays = [&] {
                if (!paused_ && !quick_ && !editor_ && !benchmark_ && !setup_.section && !pit_open_ && (!results_shown() || !is_license(sequence_)))
                    overlays = race_->prepare_overlays(ui, hud_state_);
            };
            if (hud_ && hud_->ready()) {
                race_->fill(hud_state_, *hud_);
                clear_line_under_rows();
                // At the player's finish the display stays full 1 s, then fades out over 0.25 s (RaceDisplay::vf41 0x3A1568,
                // its fader +0xBC); its words stay on their own times (RaceHud: draw_words). A standing start's opening holds it
                // back at first (Race::opening_display).
                hud_state_.opacity = race_->opening_display();
                if (const race::RaceFlow& f = race_->flow(); !race_->viewing() && f.player_finished()) {
                    const float t = float(f.steps_since_player_finish()) / float(race_->steps_a_second());
                    hud_state_.opacity = license_fading ? std::max(0.0f, 1 - t / 0.25f) : t < 1 ? 1.0f : std::max(0.0f, 1 - (t - 1) / 0.25f);
                }
                // The display's parts the options switch off; a replay's display as they say.
                const menu::GameSettings::Display& d = settings_.display;
                hud_state_.show_map = d.map, hud_state_.show_time = d.time, hud_state_.show_lap = d.lap;
                hud_state_.show_position = d.position, hud_state_.show_meter = d.meter, hud_state_.show_car_name = d.car_name;
                hud_state_.show_position_total = app.config().get("hud", "position_style").value_or("number") == "with_total";
                hud_state_.show_suggested_gear = d.suggested_gear, hud_state_.show_g_meter = d.g_meter;
                {
                    const std::optional<float> wheel = d.steering && !hud_state_.replay ? race_->steering_wheel() : std::nullopt;
                    steering_seen_ = wheel && (steering_seen_ || *wheel != 0); // (from the wheel's first turn)
                    hud_state_.steering_shown = steering_seen_, hud_state_.steering = wheel.value_or(0);
                    if (steering_seen_) hud_state_.driver_view = false; // (the small panel in the car's own views too)
                }
                hud_state_.replay_display = race_->viewing() && race_->view().style() == race::ReplayStyle::Display;
                hud_state_.replay_paused = replay_paused_;
                hud_state_.touch_controls = app.touch_control_bounds(); // (the meters clear of them)
                // A license test: the targets (the page's gold, silver and bronze times).
                hud_state_.license = is_license(sequence_);
                hud_state_.cones = race_->license_judge().cones(), hud_state_.cones_total = is_license(sequence_) ? race_->license_judge().rules().pylons : 0;
                for (int k = 0; k < 3; ++k) hud_state_.targets[k] = test_time(k);
                // (Their own faders through the opening; at the test's end they go out with the display under its page, a
                // passed test's page drawing them itself.)
                hud_state_.targets_opacity = license_fading ? hud_state_.opacity : race_->license_targets();
                hud_state_.refuel = !race_->replaying() && race_->world().refuelling(0);
                hud_state_.refuel_fuel = race_->world().fuel(0), hud_state_.refuel_tank = race_->world().tank(0);
                hud_state_.tooltip = race_->replaying() ? std::string() : pit_open_ ? hud_->word("TOOLTIP|PitMenu") : hud_state_.refuel ? hud_->word("TOOLTIP|Refuel") : race_->watched() && race_->world().pit_stage(0) != 0 ? " " : std::string();
                if (race_->replay_shown()) {
                    if (caption_for_.empty()) music_caption(app);
                    hud_state_.caption_title = caption_title_, hud_state_.caption_artist = caption_artist_;
                } else {
                    caption_for_.clear();
                }
                prepare_overlays();
                if (!hidden) hud_->draw(ui, hud_state_);
                else if (pit_open_ || hud_state_.refuel) hud_->draw_pit_controls(hud_state_);
                // The gap's car picture beside a section time (RaceCarIconDisplay 0x2D14, set by 0x3A1098): the other car's
                // picture from the front at an angle (kind 0 in 64 x 32 units), its left edge 89 units left of the event line
                // and its middle 22 below it, for 2.85 s with fades of
                // 0.15 s (here with the gap's own fades). Like the line's words, not under the display's fade (✔ the original's
                // chase race: the leader's picture by the gap over FINISH, the map gone).
                if (float ex = 0, ey = 0; !hidden && hud_state_.event_gap_car >= 0 && hud_state_.event_gap_opacity > 0 && hud_->event_line_at(hud_state_, ex, ey)) {
                    RaceWorld::Icon icon{size_t(hud_state_.event_gap_car), ex - 89 + 32, ey + 22, hud_state_.event_gap_opacity};
                    icon.gap = true;
                    race_->draw_icons(ui, RaceHud::canvas(), std::span<const RaceWorld::Icon>(&icon, 1));
                }
            } else if (!hidden && prologue_hud_ && hud_) {
                race_->fill(hud_state_, *hud_);
                clear_line_under_rows();
                hud_state_.replay_display = race_->viewing() && race_->view().display();
                prepare_overlays();
                prologue_hud_->draw(ui, hud_state_, prologue_extra()); // (Prologue's own display)
            } else if (!hidden) {
                draw_overlay(ui);
            }
            if (!hidden && !overlays.empty()) race_->draw_overlays(ui, hud_state_, *hud_, overlays);
        }
        result_rows_up_ = false;
        if (results_shown()) {
            if (result_ && hud_) {
                // The rows' car icons (_EXT_CARICON<row + 1>) and the license trophies at their place among the movie's
                // layers: the movie's fade-out covers them.
                const auto& rows = race_->board().rows();
                if (license_page()) inset_shown_ = false;
                hud_->draw_movie(license_page() && license_movie_ ? *license_movie_ : *result_movie_, *result_, nullptr,
                                 [&](std::span<const RaceHud::MovieExternal> ext) {
                                     std::vector<RaceWorld::Icon> icons;
                                     for (const RaceHud::MovieExternal& e : ext) {
                                         if (e.name == "screen" || e.name == "_EXT") inset_ = e, inset_shown_ = true; // the license page's live inset
                                         if (e.name == "TropyPanel" && license_page()) draw_trophy(app, ui, e);
                                         if (e.name == "BRONZ" && license_page() && prologue_license_) draw_trophy(app, ui, e);
                                         if (e.name.rfind("_EXT_CARICON", 0) == 0) {
                                             if (e.opacity > 0) result_rows_up_ = true;
                                             int row = std::atoi(e.name.c_str() + 12) - 1;
                                             if (row >= 0) row += result_first_;
                                             // (a points page's row: the car whose name it shows)
                                             if (points_phase_ >= 2 && row >= 0 && size_t(row) < ranking_shown_.size()) row = int(ranking_shown_[size_t(row)]);
                                             if (row >= 0 && size_t(row) < rows.size() && rows[size_t(row)].car >= 0) icons.push_back({size_t(rows[size_t(row)].car), e.x, e.y, e.opacity, false, false, e.h});
                                         }
                                     }
                                     race_->draw_icons(ui, RaceHud::canvas(), icons);
                                 });
            }
            // The plain page only where the disc has no results movie: the frame the car finishes in, its movie is not open
            // yet (the next update opens it), and nothing is drawn in its place.
            else if (result_tried_) draw_results(ui);
        }
        if (panel_ && hud_ && !results_shown()) hud_->draw_pace(*monitor_movie_, *panel_);
        if (monitor_covers()) {
            ui.fill(0, 0, ui.width(), Ui::kHeight, Color{0, 0, 0, 255}); // (the monitor is the whole picture)
            RaceHud::fit_monitor(app.touch_control_bounds(), [&] { draw_monitor(ui); });
        }
        if (pit_open_ && pit_ && hud_ && !results_shown() && !race_->replaying()) hud_->draw_movie(*pit_movie_, *pit_);
        if (!hidden && !paused_ && song_shown_ > 0) draw_song(app, ui, false);
        if (!paused_ && !export_setup_) draw_scrub(ui);
        if (!editor_ && !benchmark_ && !replay_paused_ && !scrubber_.picture_held()) {
            // Online the simulation waits for the other players. The frame clock runs from entry even while waiting.
            const float cover = online_ ? race::start_cover(float(clock_)) : std::max({race_->picture_cover(), replay_exit_.replay_cover(), points_exit_.points_cover()});
            if (cover > 0) ui.fill(0, 0, ui.width(), ui.height(), Color{0, 0, 0, u8(std::lround(255 * cover))});
        }
        if (online_) {
            if (!results_shown()) {
                if (setup_.hud) {
                    std::vector<int> places;
                    for (size_t i = 0; i < race_->world().car_count(); ++i) places.push_back(race_->flow().place(i));
                    online_ui_.draw_race(ui, *online_, race_->labels(), places);
                }
                online_ui_.draw_messages(ui, *online_);
            }
        }
        if (paused_) {
            if (online_ && online_ui_.list_open()) {
                online_ui_.draw_list(ui, race_->view_name(), race_->automatic());
            } else if (pause_ && hud_) {
                hud_->draw_movie(*pause_shown_, *pause_);
            } else {
                ui.fill(0, 0, ui.width(), Ui::kHeight, Color{0, 0, 0, 120});
                ui.text_center(Ui::kHeight / 2 - 10, "PAUSED", colors::kText);
                ui.text_center(Ui::kHeight / 2 + 6, Ui::expand_prompts(suspend_offered() ? "{Start}: go on   {Square}: suspend and exit   {Triangle}: leave the race"
                                                                                    : "{Start}: go on   {Triangle}: leave the race"),
                               colors::kDim);
            }
            if (online_ && !online_ui_.list_open()) online_ui_.draw_pause_note(ui);
            draw_song(app, ui, true);
            if (free_photo_allowed()) draw_free_photo_hint(app, ui);
            draw_suspend_error(ui);
        }
        if (export_setup_) render_export_setup(app, ui); // (over the held replay)
        else if (!paused_ && replay_paused_ && free_photo_allowed()) draw_free_photo_hint(app, ui); // (a replay held still)
        // Frame times: the work of this frame, and the time from the last frame to this one.
        const Uint64 now = SDL_GetTicksNS();
        const double work = double(now - t0 + step_ns_) / 1e6;
        step_ns_ = 0;
        if (last_frame_ns_ && !paused_) {
            const double interval = double(now - last_frame_ns_) / 1e6;
            work_ms_.push_back(float(work));
            interval_ms_.push_back(float(interval));
            if (const auto* d = app.dynamic_scale()) scale_.push_back(d->scale()); // (dynamic resolution's share of the 3D size)
            // GT4R_HITCH=<ms>: every frame longer than that in the log, with this screen's work in it.
            static const double hitch = [] { const char* e = SDL_getenv("GT4R_HITCH"); return e ? std::atof(e) : 0.0; }();
            if (hitch > 0 && interval > hitch)
                LOG_INFO("Drive: frame %zu took %.1f ms (the race's work %.1f ms, the last present and events %.1f ms)", interval_ms_.size(), interval, work,
                         double(outside_ns_) / 1e6);
        }
        last_frame_ns_ = now;
        ui_w_ = ui.width();
        if (editor_) editor_->draw(ui, editor_scene());
        render_end_ns_ = SDL_GetTicksNS();
    }

    // ---- The camera editor's race (the constructor above).
    void update_camera_editor(App& app, double dt) {
        if (!race_) { // (the race could not be made: its error on the lists' page)
            if (app.menu().pressed(PadButton::Triangle) || app.menu().pressed(PadButton::Cross)) app.pop();
            return;
        }
        switch (editor_->update(app.menu(), app.menu_pad(), editor_scene(), dt)) {
        case gt3r::CameraEditor::Result::Save: {
            std::vector<gt3r::race::CustomCamera> cams = gt3r::race::load_custom_cameras(app.config());
            const gt3r::race::CustomCamera& c = editor_->camera();
            auto it = std::find_if(cams.begin(), cams.end(), [&](const gt3r::race::CustomCamera& k) { return k.id == c.id; });
            if (it != cams.end()) *it = c;
            else cams.push_back(c);
            gt3r::race::save_custom_cameras(app.config(), cams);
            app.save_config();
            LOG_INFO("Camera editor: saved %s", c.name.c_str());
            app.pop();
            return;
        }
        case gt3r::CameraEditor::Result::Cancel: app.pop(); return;
        case gt3r::CameraEditor::Result::None: break;
        }
        // The held moment through the camera as it is now; while Body roll is being set the car rocks gently side to side so
        // the setting's effect shows (kRockAngle each way, every kRockPeriod seconds).
        constexpr float kRockAngle = 4.0f * 3.14159265f / 180.0f;
        constexpr double kRockPeriod = 2.0;
        rock_time_ = editor_->rocking() ? rock_time_ + dt : 0.0;
        race_->set_rock(rock_time_ > 0 ? kRockAngle * float(std::sin(rock_time_ * 2 * 3.14159265 / kRockPeriod)) : 0.0f);
        race_->set_editor_camera(editor_->camera());
        race_->set_look(false, false, 0, 0);
        look_back_ = false;
    }
    gt3r::CameraEditor::Scene editor_scene() const {
        gt3r::CameraEditor::Scene s;
        s.frame = {0, 0, ui_w_, float(Ui::kHeight)};
        const SDL_FRect m = Race::mirror_rect(&editor_->camera());
        s.mirror = {m.x, m.y, m.w, m.h};
        // The car's middle (0.4 of its height over its lowest point), from the driver's eye; the eye 0.15 m over the road (the
        // model's y = 0) at least.
        const race::CarVisual& v = race_->world().visual(0);
        const gt3r::render::Vec3 lo = v.bounds_min(), hi = v.bounds_max(), eye = race::DriveCamera::driver_eye(v.mounts());
        s.pivot = gt3r::render::Vec3{(lo.x + hi.x) * 0.5f, lo.y + (hi.y - lo.y) * 0.4f, (lo.z + hi.z) * 0.5f} - eye;
        s.min_y = 0.15f - eye.y;
        return s;
    }
    // A race of the player's (not the editor's, an attract run or a replay): its course and car the editor's next scene.
    void remember_editor_scene(App& app) const {
        if (editor_ || attract_ || demo_ || saved_replay_ || setup_.course.empty() || setup_.car.empty()) return;
        gt3r::IniDocument& cfg = app.config();
        const std::string paint = std::to_string(setup_.paint);
        if (cfg.get("cameras", "preview_course") == setup_.course && cfg.get("cameras", "preview_car") == setup_.car && cfg.get("cameras", "preview_paint") == paint) return;
        cfg.set("cameras", "preview_course", setup_.course);
        cfg.set("cameras", "preview_car", setup_.car);
        cfg.set("cameras", "preview_paint", paint);
        app.save_config();
    }

private:
    // The disc's cars and the courses it has, and the setup's car and course among them.
    void read_catalog(App& app) {
        if (db::SpecDb* sdb = app.db()) {
            cars_ = sdb->cars();
            for (db::CourseEntry& c : sdb->courses())
                if (app.vfs()->exists("crs/" + c.label)) courses_.push_back(std::move(c));
        }
        if (cars_.empty() || courses_.empty()) throw FormatError("This disc's cars and courses are not read yet.");
        for (size_t i = 0; i < courses_.size(); ++i)
            if (courses_[i].label == setup_.course) course_sel_ = int(i);
        for (size_t i = 0; i < cars_.size(); ++i)
            if (!setup_.car.empty() && (cars_[i].label == setup_.car || cars_[i].model == setup_.car)) car_sel_ = int(i);
    }
    // Menus of the screen's own, booted as the game's (their data in `data_dir`).
    void boot_own_menus(App& app, const std::string& data_dir) {
        menu::Runtime::Config config;
        gt3r::Vfs* vfs = app.vfs();
        config.list = [vfs](const std::string& folder) { return vfs->list_dir(folder); };
        if (Disc* disc = app.disc()) {
            config.program_image = [disc] { return disc->program_image(); };
            config.region = disc->info().region, config.language = disc->info().language, config.product = disc->info().product;
        }
        config.data_dir = data_dir;
        own_menus_ = std::make_unique<menu::Runtime>([vfs](const std::string& path) { return vfs->read(path); }, config);
        own_menus_->boot();
        menus_ = own_menus_.get();
    }
    // The first view of a race of the menus: the options' (settings_.view), or the last race's own ([cameras] last_view)
    // while the options' view is still the one it left: one of ours with all the views on ([cameras] race_views).
    int first_view(App& app) const {
        int view = race::DriveCamera::of_option(settings_.view);
        const auto camera = [&](const char* key) { return gt3r::to_lower(app.config().get("cameras", key).value_or("")); };
        const std::string last = camera("last_view");
        const int own = last.empty() ? -1 : std::atoi(last.c_str());
        const bool known = own == race::DriveCamera::kInCarNoMirror || own == race::DriveCamera::kBumper || own == race::DriveCamera::kFarChase;
        if (camera("race_views") == "all" && known && settings_.view == race::DriveCamera::option(own)) view = own;
        // (a camera of the player's: whatever the views; the race takes the in-car view when it is no longer enabled)
        if (race::DriveCamera::custom(own) && settings_.view == race::DriveCamera::option(own)) view = own;
        return view;
    }
    // The menus' painter, with the Analyzer's course map (RaceCourseMapFace): the course's map at the face's place, the tracks'
    // marks at the middle once the analysis is done (display_main_point); ❓ the face's own drawing (its size, the span shown)
    // is not read: the map at its picture's size from the face's top left.
    void make_painter(App& app) {
        painter_ = make_menu_painter(app);
        painter_->course_map = [this](const menu::LiveWidget& face, const SDL_FRect& dst, float k, float opacity) {
            if (!hud_ || !hud_->ready()) return;
            std::vector<RaceHud::Mark> marks;
            if (menu::face_value(face, "display_main_point").truthy())
                for (int t = 0; t < 2; ++t) {
                    const std::string n = t ? "logger_b" : "logger_a";
                    if (face.get(n).truthy()) marks.push_back({face.get(n + "x").as_float(), face.get(n + "z").as_float(), t == 1});
                }
            hud_->draw_map_on_screen(dst.x, dst.y, k, marks, opacity);
        };
    }

    // ---- B-spec's Race Monitor (menu/common/racemonitor.strb, R1): the program fills the movie's named
    // instances (0x3D8DB8 each frame: 0x3DAF60 the current car, the lap and the total; 0x3DBF90 the rows and
    // the map's letters; 0x3DC5D8). Here: the followed car's name and pace, the total time, the lap, up to six rows
    // in race order (name fitted to its field with "...", grid letter, last lap, gap to the leader; the
    // followed car's row lit), the map's letters, the gap strip, the pit panel and the replay speed.

    // The monitor over the whole picture, on its own black.
    bool monitor_covers() const { return monitor_ && hud_ && race_ && race_->watched() && !race_->replaying(); }

    bool toggle_monitor(App& app) {
        if (monitor_) {
            monitor_.reset();
            return true;
        }
        if (race_->flow().player_finished() || race_->world().pit_stage(0) != 0 || !load_monitor_movie(app)) return false; // (none after the finish or in the pits)
        monitor_speed_ = 1, monitor_map_ = true; // (each opening at x1 with the map: 0x3D91C0, 0x3D8614)
        monitor_ = std::make_unique<race::StrobePlayer>(monitor_movie_, race::StrobePlayer::Host{});
        // The rows' car names are fitted to their field (0x3DA668): the field the tree names BARn.NAME.
        if (hud_)
            for (const std::string& line : monitor_->tree())
                if (line.rfind("BAR", 0) == 0 && line.find(".NAME ") != std::string::npos)
                    if (const size_t at = line.find("text "); at != std::string::npos) {
                        const size_t field = size_t(std::atoi(line.c_str() + at + 5));
                        if (field < monitor_movie_->texts.size()) hud_->fit_field(&monitor_movie_->texts[field]);
                    }
        return true;
    }

    int monitor_grid(size_t car) const {
        const int grid = race_->grid_place(car);
        return grid < 0 ? int(car) : grid;
    }

    void draw_monitor(Ui& ui) {
        // Fill after the race steps. A pass during this frame must move the row, sector bars,
        // paint chip and gap-strip picture together, even at x3.
        const size_t me = race_->focus();
        const race::MonitorRows rows = race::monitor_rows(race_->flow().order(), me);
        fill_monitor(rows, me);
        // The followed car's picture at the movie's CURRENTCAR_ICON, the course map at MAP_PANEL, the rows' chips and
        // sector bars, the gap strip's cars.
        std::vector<RaceHud::MovieExternal> ext;
        hud_->draw_movie(*monitor_movie_, *monitor_, &ext);
        std::vector<RaceHud::Letter> letters;
        if (monitor_map_ || rows.large()) {
            const auto cars = race_->shown();
            letters.reserve(cars.size());
            for (const auto& c : cars) letters.push_back({c.position.x, c.position.z});
            for (size_t car : rows.cars) letters[car].grid = monitor_grid(car);
            if (rows.large()) hud_->draw_monitor_places(rows, letters, me);
        }
        std::vector<RaceWorld::Icon> icons;
        for (const RaceHud::MovieExternal& e : ext) {
            if (e.name == "CURRENTCAR_ICON") icons.push_back({me, e.x, e.y, e.opacity, true, false, e.h});
            // The gap strip's cars, the rows' paint chips.
            if (e.name.rfind("CARPOS_", 0) == 0) {
                const size_t at = size_t(e.name.back() - 'A');
                if (at < rows.cars.size()) {
                    const size_t car = rows.cars[at];
                    icons.push_back({car, e.x, e.y, e.opacity, false, false, e.h});
                    if (rows.large()) hud_->draw_monitor_letter(e.x + 14, e.y - 26, letters[car].grid, car == me, e.opacity);
                }
            }
            // A row's sector bars (0x3D7930 "sector": the external's box cut in the lap's sections, each in its colour, a
            // 0x80C8C8C8 strip over the box's lowest fifth under the car's section now). Under the map's panel while it
            // is shown (the panel's black covers that column in the original's).
            if (e.name == "sector" && !monitor_map_) {
                const size_t row = size_t(std::clamp(int(std::lround((e.y - 200) / 32)), 0, 5));
                const int n = race_->sections();
                if (row < rows.cars.size() && n > 0)
                    for (const race::StrobeMovie::External& x : monitor_movie_->externals)
                        if (x.name == "sector") {
                            using gt3r::ee::F;
                            const size_t car = rows.cars[row];
                            const float x0 = e.x + x.x0 * e.scale, y0 = e.y + x.y0 * e.scale, y1 = e.y + x.y1 * e.scale;
                            const F w = F(x.x1 * e.scale) - F(x.x0 * e.scale), nf = gt3r::ee::int_to_f(n), step = w / nf;
                            const int now = race_->car_section(car);
                            for (int k = 0; k < n; ++k) {
                                const float left = x0 + (w * gt3r::ee::int_to_f(k) / nf).host();
                                hud_->draw_box(left, y0, step.host(), y1 - y0, race_->sector_color(car, k), e.opacity);
                                if (k == now) {
                                    const float top = y0 + (y1 - y0) * F::raw(0x3F4CCCCC).host();
                                    hud_->draw_box(left, top, step.host(), y1 - top, 0x80C8C8C8u, e.opacity);
                                }
                            }
                            break;
                        }
            }
            if (e.name == "chip") {
                const size_t row = size_t(std::clamp(int(std::lround((e.y - 189) / 32)), 0, 5));
                if (row < rows.cars.size()) hud_->draw_chip(e.x - 5, e.y - 16, 10, 32, race_->world().paint_chip(rows.cars[row]));
            }
            if (e.name == "TIRE_PANEL") { // (the pit panel's cover, its 80 frames: the external "tire", the diagram and the gauge on it)
                for (const race::StrobeMovie::External& x : monitor_movie_->externals)
                    if (x.name == "tire") {
                        race_->fill(hud_state_, *hud_);
                        hud_->draw_monitor_tires(e.x + x.x0 * e.scale, e.y + x.y0 * e.scale, e.opacity, hud_state_);
                        break;
                    }
            }
            if (e.name == "MAP_PANEL") hud_->draw_map_box(e.x0, e.y0, e.w, e.h, letters, me, e.opacity);
        }
        if (!icons.empty()) race_->draw_icons(ui, RaceHud::canvas(), icons);
        hud_->draw_strip(hud_->word("RaceMonitorToolTip1"));
    }

    // The B-spec commands' panel (the movie's PACEPANEL, 0x3DB520): the pace's, the overtake's and the pit's keys lit, the word of
    // what is asked.
    void fill_pace(race::StrobePlayer& m) {
        using V = race::StrobePlayer::Value;
        const int pace = std::clamp(race_->bspec_pace(), 1, 5);
        const bool overtake = race_->bspec_overtaking(), pit = race_->world().pit_requested(0);
        m.set("PACEPANEL.PACETEXT", "text", V::string(hud_->word(pit ? "key_pitin" : overtake ? "key_overtake" : "key_pace" + std::to_string(pace))));
        for (int k = 1; k <= 7; ++k) m.call("PACEPANEL.PACE" + std::to_string(k), "gotoAndStop", {V::number((k <= 5 ? k == pace : k == 6 ? overtake : pit) ? 2 : 1)});
    }
    // The panel over the live race: the monitor's movie at its second frame (0x3D92B0), down while the car is in the pits
    // (0x3D9998).
    void update_panel(App& app, double dt) {
        // (0x3D8C18: the commands' panel only while the player's car is followed and out of the pits)
        const bool up = race_ && hud_ && setup_.hud && race_->watched() && !race_->replaying() && !race_->bspec_display_hidden() &&
                        !monitor_ && !quick_ && race_->world().pit_stage(0) == 0 && race_->display_car() == 0;
        if (!up) return panel_.reset();
        if (!panel_ && load_monitor_movie(app)) {
            panel_ = std::make_unique<race::StrobePlayer>(monitor_movie_, race::StrobePlayer::Host{});
            panel_->go_to(1);
        }
        if (panel_) panel_->advance(float(dt)), fill_pace(*panel_);
    }
    bool load_monitor_movie(App& app) {
        if (!monitor_movie_) {
            try {
                if (const std::optional<Bytes> file = app.vfs()->read("menu/common/racemonitor.strb"); file && race::StrobeMovie::is_movie(*file))
                    monitor_movie_ = std::make_shared<const race::StrobeMovie>(race::StrobeMovie::parse(*file));
            } catch (const std::exception& e) {
                LOG_WARN("Race monitor: %s", e.what());
            }
        }
        return monitor_movie_ != nullptr;
    }
    void fill_monitor(const race::MonitorRows& rows, size_t me) {
        using V = race::StrobePlayer::Value;
        race::StrobePlayer& m = *monitor_;
        const race::RaceFlow& f = race_->flow();
        auto text = [&](const std::string& path, const std::string& t) { m.set(path, "text", V::string(t)); };
        auto show = [&](const std::string& path, bool on) { m.set(path, "_visible", V::boolean(on)); };
        // A larger field draws its own letters over the movie in draw_monitor.
        auto letter = [&](const std::string& path, size_t car) {
            show(path, !rows.large());
            if (!rows.large()) m.call(path, "gotoAndStop", {V::number(std::min(monitor_grid(car), 5) + 1)});
        };
        text("CURRENTCAR", race_->car_short_name(me));
        letter("CURRENTCARGRID", me);
        {
            const s64 t = std::max<s64>(0, f.time_ms()) / 1000;
            char b[32];
            std::snprintf(b, sizeof b, "%d:%02d'%02d", int(t / 3600), int(t / 60 % 60), int(t % 60));
            text("TOTAL", b);
        }
        {
            const int lap = f.lap_shown(me), laps = race_->laps();
            std::string line = hud_->word(laps > 0 ? "RaceMonitorLapFormat1" : "RaceMonitorLapFormat2");
            char b[64];
            if (line.empty()) std::snprintf(b, sizeof b, "Lap %d/%d", lap, laps);
            else std::snprintf(b, sizeof b, line.c_str(), lap, laps);
            text("LAP", b);
        }
        {
            char b[16];
            std::snprintf(b, sizeof b, "x %d", monitor_speed_); // (0x3DBBD0: the monitor's +0x74)
            text("SPEED", monitor_l1_ && (int(monitor_blink_) >> 4 & 1) ? std::string() : std::string(b));
        }
        fill_pace(m);
        for (size_t r = 1; r <= race::MonitorRows::kCount; ++r) {
            const std::string bar = "BAR" + std::to_string(r);
            const bool has = r <= rows.cars.size();
            show(bar, true); // (a row without a car stays, blank: the original's one-car Practice)
            if (!has) {
                for (const char* part : {".NAME", ".TIME", ".DIFF"}) text(bar + part, "");
                for (const char* part : {".GRID", ".ICON", ".LAP", ".PIT", ".BEST", ".BESTMARK"}) show(bar + part, false);
                m.call(bar, "gotoAndStop", {V::number(1)});
                continue;
            }
            const size_t car = rows.cars[r - 1];
            text(bar + ".NAME", race_->car_short_name(car));
            const auto& record = f.car(car);
            const s64 last = record.last_lap_ms, best = record.best_lap_ms;
            // BARn.TIME shows the car's latest completed lap time (0x3DAA9C: entry +0x11DC),
            // while BARn.BEST shows the car's best lap time (0x3DAD04: 0x35E3F0).
            text(bar + ".TIME", last > 0 ? race::format_lap_time(last) : "--'--.---");
            const s64 gap = race_->gap_ms(car);
            text(bar + ".DIFF", rows.first + r == 1 || gap < 0 ? "" : race::format_lap_time(gap));
            letter(bar + ".GRID", car);
            m.call(bar, "gotoAndStop", {V::number(car == me ? 2 : 1)}); // (the followed car's row lit: 0x3DAF60, the monitor's +0x64)
            // L, P, Best (0x3DA7C8): the lap (0x343B50), pit stops (0x3FA498), best lap and new-best mark.
            const int lap = record.finished ? record.counter - 1 : std::max(1, record.counter);
            text(bar + ".LAP", std::to_string(lap));
            text(bar + ".PIT", std::to_string(race_->pit_stops(car)));
            text(bar + ".BEST", best > 0 ? race::format_lap_time(best) : "--'--.---");
            // (0x3DA7C8 fills and shows them whatever Show Map says: the map's panel covers that column while it is up)
            for (const char* part : {".LAP", ".PIT", ".BEST"}) show(bar + part, true);
            show(bar + ".BESTMARK", race_->monitor_best(car));
        }
        show("MAP_PANEL", monitor_map_);
        fill_gap_strip(rows, me);
        // The pit panel (0x3DB7B8): the followed car's stops, up to three, the oldest first: the lap ("-" none) and the
        // tires fitted front and rear (TireShort_nn, "-" none), alternating with the tire wear diagram (TIRE_PANEL).
        {
            const std::array<sim::ai::PitStops::StopRecord, 4> rec = race_->pit_record(me);
            int count = 0;
            for (int k = 0; k < 3; ++k) count += rec[size_t(k)].lap > 0;
            auto tire = [&](int code) {
                if (code < 0 || code > 12) return std::string("-");
                char b[32];
                std::snprintf(b, sizeof b, "TireShort_%02d", code);
                const std::string w = hud_->word(b);
                return w.empty() ? std::string("-") : w;
            };
            for (int row = 1; row <= 3; ++row) {
                const std::string p = "PITPANEL.PIT" + std::to_string(row);
                const sim::ai::PitStops::StopRecord* r = row - 1 < count ? &rec[size_t(count - row)] : nullptr;
                text(p + "LAP", r && r->lap > 0 ? std::to_string(r->lap) : "-");
                text(p + "F", r ? tire(r->front) : "-");
                text(p + "R", r ? tire(r->rear) : "-");
            }
            show("PITPANEL", true);
            // (TIRE_PANEL plays on its own, 80 frames at 12 a second: a cover over the stops with the external "tire" on it)
        }
    }

    // The Race Monitor's gap strip (0x3DBF90): the cars' letters in race order along the bottom, each further right by
    // the gap to the car ahead (0x3DBE98: 62 canvas units + 38 x clamp((d - 20 m) x 0.0125, 0, 1)), the row centred at
    // (640 - the sum) / 2 + 20; between two letters the gap (0x3DBDF0: laps x the lap + the distance along, ahead less
    // behind) in the options' unit (0x3DBEE8: feet x 3.2808, else meters; a lap or more: "N LAP"), the followed car's
    // letter lit (GRID frame 2 g + 2, else 2 g + 1); the pace-up mark on a car gaining on the one ahead (0x3FA508); the
    // cars' pictures under the letters (draw_monitor).
    void fill_gap_strip(const race::MonitorRows& rows, size_t me) {
        const auto order = rows.cars;
        using V = race::StrobePlayer::Value;
        race::StrobePlayer& m = *monitor_;
        const race::RaceFlow& f = race_->flow();
        const float len = race_->lap_length();
        const bool feet = hud_->mph();
        const std::span<const race::CarState> cars = race_->shown();
        auto progress = [&](size_t car) { return float(f.car(car).counter) * len + (car < cars.size() ? cars[car].course_v : 0.0f); };
        auto spacing = [](float d) { return std::clamp((d - 20.0f) * 0.0125f, 0.0f, 1.0f) * 38.0f + 62.0f; };
        for (char c = 'A'; c <= 'F'; ++c) m.set(std::string("CARPOS_") + c, "_visible", V::boolean(false));
        for (int g = 1; g <= 5; ++g) m.set("GAP" + std::to_string(g), "_visible", V::boolean(false));
        float sum = 0;
        for (size_t k = 1; k < order.size(); ++k) sum += spacing(progress(order[k - 1]) - progress(order[k]));
        float x = (640.0f - sum) * 0.5f + 20.0f, prev_x = x;
        for (size_t k = 0; k < order.size(); ++k) {
            const size_t car = order[k];
            float d = 0;
            if (k > 0) d = progress(order[k - 1]) - progress(car), x += spacing(d);
            const std::string pos = std::string("CARPOS_") + char('A' + k); // (the strip's k-th place; its letter the car's)
            m.set(pos, "_x", V::number(x));
            m.set(pos, "_visible", V::boolean(true));
            if (rows.large()) m.set(pos + ".GRID", "_visible", V::boolean(false));
            else m.call(pos + ".GRID", "gotoAndStop", {V::number(2 * std::min(monitor_grid(car), 5) + (car == me ? 2 : 1))});
            // The pace-up mark (0x3DC2AC): the car gaining on the one ahead of it (0x3FA508).
            m.set(pos + ".PACEUP_MARK", "_visible", V::boolean(k > 0 && race_->pace_up(car, order[k - 1])));
            if (k > 0) {
                const std::string gap = "GAP" + std::to_string(k);
                std::string t;
                if (d > 0) {
                    char b[32];
                    if (len > 0 && d >= len) std::snprintf(b, sizeof b, "%d LAP", int(d / len));
                    else std::snprintf(b, sizeof b, "%d", int(d * (feet ? 3.2808f : 1.0f) + 0.5f));
                    t = b;
                }
                m.set(gap + ".TEXT", "text", V::string(t));
                m.set(gap, "_x", V::number((x + prev_x) * 0.5f));
                m.set(gap, "_visible", V::boolean(true));
            }
            prev_x = x;
        }
        std::string unit = hud_->word("DistanceFormat");
        char b[64];
        if (unit.find("%s") != std::string::npos) std::snprintf(b, sizeof b, unit.c_str(), feet ? "ft" : "m");
        else std::snprintf(b, sizeof b, "(%s)", feet ? "ft" : "m");
        m.set("DISTUNIT", "text", V::string(b));
    }

    // ---- The PIT STOP menu (menu/common/pitmenu.strb, 0x3DCC50 .. 0x3DD688): up from the pit lane's start until the choice is
    // made or the car is out again, the race going on. True while it is up.

    struct PitChoice {
        bool tires = false, fuel = false;      // what may be chosen (+0xE8, +0xEC)
        bool mode = true;                      // the driving mode may be (+0x100: the race's +0x970, 0x110498: an event only without its license, which its entry asks for)
        std::array<std::vector<int>, 2> kinds; // the front and rear kinds offered; one past them: no change
        std::array<int, 2> tire{};             // +0xF0 / +0xF4
        int feed = 1, bspec = 0;               // +0xF8, +0xFC
    };

    static bool rear_zone_held(App& app) {
        const auto on = app.config().get("touch", "rear_zone_on");
        if (!on || (*on != "1" && *on != "on" && *on != "true")) return false;
        const float rw = std::clamp(std::strtof(app.config().get("touch", "rear_zone_w").value_or("0.36").c_str(), nullptr), 0.10f, 1.00f);
        const float rh = std::clamp(std::strtof(app.config().get("touch", "rear_zone_h").value_or("0.18").c_str(), nullptr), 0.06f, 0.60f);
        const float rx = std::clamp(std::strtof(app.config().get("touch", "rear_zone_x").value_or("0.50").c_str(), nullptr), rw * 0.5f, 1.0f - rw * 0.5f);
        const float ry = std::clamp(std::strtof(app.config().get("touch", "rear_zone_y").value_or("0.10").c_str(), nullptr), rh * 0.5f, 1.0f - rh * 0.5f);
        const float x0 = rx - rw * 0.5f, x1 = rx + rw * 0.5f;
        const float y0 = ry - rh * 0.5f, y1 = ry + rh * 0.5f;
        int n_dev = 0;
        if (SDL_TouchID* devs = SDL_GetTouchDevices(&n_dev)) {
            bool hit = false;
            for (int d = 0; d < n_dev && !hit; ++d) {
                int n_f = 0;
                if (SDL_Finger** fingers = SDL_GetTouchFingers(devs[d], &n_f)) {
                    for (int f = 0; f < n_f; ++f) {
                        if (fingers[f] && fingers[f]->x >= x0 && fingers[f]->x <= x1 && fingers[f]->y >= y0 && fingers[f]->y <= y1) {
                            hit = true; break;
                        }
                    }
                    SDL_free(fingers);
                }
            }
            SDL_free(devs);
            if (hit) return true;
        }
        return false;
    }

    bool update_pit_menu(App& app, const MenuInput& m, double dt) {
        // (No menu while a replay or a recorded race plays: a replay's race has no pit menu object, RaceArcade::vf38 0x3870E8 in
        // modes 2 and 3; the recording's own choice is taken.)
        if (!race_ || race_->replaying() || race_->playing_recording() || quick_ || results_shown()) return pit_open_ = false;
        RaceWorld& world = race_->world();
        if (const std::optional<RaceWorld::PitOffer> offer = world.pit_offer(0)) open_pit_menu(app, *offer);
        if (!pit_open_) return false;
        if (world.pit_offer_over(0)) {
            pit_open_ = false;
            return false;
        }
        if (!pit_) return true;
        pit_->advance(float(dt));
        bool touched = false;
        auto key = [&](int code) { pit_->key(code), touched = true; };
        if (m.vertical()) key(m.vertical() < 0 ? 0x26 : 0x28);
        if (m.horizontal()) key(m.horizontal() < 0 ? 0x25 : 0x27);
        if (m.pressed(PadButton::Cross)) key(0x20);
        // (a mouse that steers points nowhere here: its arrow and buttons drive the car, and a finger still chooses)
        if (RaceHud::point_movie(app, *pit_, app.input().mouse_steering(0) == gt3r::InputManager::MouseSteering::Off)) touched = true;
        if (touched && !pit_touched_) world.pit_wait(0), pit_touched_ = true;
        return pit_open_;
    }

    void open_pit_menu(App& app, const RaceWorld::PitOffer& offer) {
        if (!pit_movie_) {
            try {
                if (const std::optional<Bytes> file = app.vfs()->read("menu/common/pitmenu.strb"); file && race::StrobeMovie::is_movie(*file))
                    pit_movie_ = std::make_shared<const race::StrobeMovie>(race::StrobeMovie::parse(*file));
            } catch (const std::exception& e) {
                LOG_WARN("Pit stop menu: %s", e.what());
            }
        }
        RaceWorld& world = race_->world();
        pit_choice_ = PitChoice{};
        pit_choice_.tires = offer.tires, pit_choice_.fuel = offer.fuel;
        for (int a = 0; a < 2; ++a) {
            std::vector<int>& kinds = pit_choice_.kinds[size_t(a)];
            kinds = world.pit_tire_kinds(0, a);
            const int own = world.fitted_tire(0, a);
            // A Gran Turismo mode race offers the kinds the garage's car has (0x4078D0), and the fitted one.
            if (menus_ && sequence_ != "single_race" && !sequence_.empty())
                if (const int at = menus_->game().race.garage_slot; at >= 0 && size_t(at) < menus_->game().garage.size() && menus_->game().garage[size_t(at)].record) {
                    const menu::CarRecord& car = *menus_->game().garage[size_t(at)].record;
                    // (the tires' owned bits: 0x43F270's for types 0x19 / 0x1A, by the release)
                    const int from = menu::parts_owned_from(a == 0 ? 25 : 26, race_->release() == sim::Release::Japan);
                    std::erase_if(kinds, [&](int k) { return k != own && !car.owned(from + k); });
                }
            const auto at = std::find(kinds.begin(), kinds.end(), own);
            pit_choice_.tire[size_t(a)] = offer.tires && at != kinds.end() ? int(at - kinds.begin()) : int(kinds.size());
        }
        pit_choice_.feed = offer.fuel ? 1 : 0;
        pit_choice_.bspec = offer.bspec ? 1 : 0;
        // (SCPS-17001 v1.05: no driving mode at the pit, its menu has no such item and its program no command to change it)
        if (race_->release() == sim::Release::Japan) pit_choice_.mode = false;
        pit_open_ = true, pit_touched_ = false;
        LOG_INFO("Drive: the pit stop menu at %.1f s (tires %d, fuel %d)", double(race_->flow().time_ms()) / 1000, int(offer.tires), int(offer.fuel));
        if (!pit_movie_) return;
        // A row by its name (DEFAULTVAL, NITEM, ITEM) or its number from the top, 0 .. 3 (RETURNVAL).
        auto kind_of = [](const std::string& n) { return n == "FTIRE" || n == "0" ? 0 : n == "RTIRE" || n == "1" ? 1 : n == "FEED" || n == "2" ? 2 : 3; };
        auto host = [this, &app, kind_of](const std::string& name, const std::vector<race::StrobePlayer::Value>& args) {
            using V = race::StrobePlayer::Value;
            std::string n = name;
            for (char& c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
            auto text = [&](size_t i) { return i < args.size() ? args[i].to_string() : std::string(); };
            auto number = [&](size_t i) { return i < args.size() ? args[i].to_int() : 0; };
            PitChoice& c = pit_choice_;
            const int kind = args.empty() ? 3 : kind_of(text(0));
            const bool allowed = kind < 2 ? c.tires : kind == 2 ? c.fuel : c.mode;
            if (n == "PLAY_SOUND") {
                if (audio::AppSound* sound = app.sound()) sound->menu().play(text(0));
            } else if (n == "NITEM") {
                return V::number(!allowed ? 1 : kind < 2 ? int(c.kinds[size_t(kind)].size()) + 1 : 2);
            } else if (n == "DEFAULTVAL") {
                return V::number(kind < 2 ? c.tire[size_t(kind)] : kind == 2 ? (c.feed ? 1 : 0) : c.mode && c.bspec ? 1 : 0);
            } else if (n == "ITEM") {
                const int at = number(1);
                if (!allowed) return V::string("---");
                if (kind < 2) {
                    const std::vector<int>& kinds = c.kinds[size_t(kind)];
                    if (at < 0 || size_t(at) >= kinds.size()) return V::string(hud_->word("Tire_NoChange"));
                    char b[16];
                    std::snprintf(b, sizeof b, "Tire_%02d", kinds[size_t(at)]);
                    return V::string(hud_->word(b));
                }
                return V::string(hud_->word(kind == 2 ? (at == 1 ? "DoFeed" : "DontFeed") : at == 1 ? "BSpecMode" : "ASpecMode"));
            } else if (n == "RETURNVAL" && args.size() >= 2) {
                const int v = number(1);
                if (kind < 2) c.tire[size_t(kind)] = v;
                else if (kind == 2) c.feed = v != 0;
                else c.bspec = v != 0;
            } else if (n == "EXIT") {
                auto chosen = [&](size_t a) { return u8(size_t(c.tire[a]) < c.kinds[a].size() && c.tires ? c.kinds[a][size_t(c.tire[a])] : 0xFF); };
                LOG_INFO("Drive: the pit stop's choice at %.1f s: tires %d / %d, fuel %d", double(race_->flow().time_ms()) / 1000, chosen(0), chosen(1), c.feed);
                race_->pit_choose(chosen(0), chosen(1), c.feed != 0);
                if (c.mode && !setup_.auto_drive) spectator_ = c.bspec != 0, race_->set_driving_mode(spectator_);
                pit_open_ = false;
            }
            return V{};
        };
        pit_ = std::make_unique<race::StrobePlayer>(pit_movie_, host);
        pit_->navigate(true, false); // (0x3DCC50: the movie's +0x18 set, +0x14 clear)
    }

    // ---- Ours: the free photo mode (app/race_free_photo.h): R3 in a replay held still, in the photo pause and in the race's
    // pause of an offline race; never online, in a demonstration, the race's menus or a film's development.
    bool free_photo_allowed() const {
        if (!race_ || online_ || quick_ || attract_ || !race_->has_run()) return false;
        if ((demo_ || race_->demonstrating()) && !card_replay_) return false;
        if (photo_) return false; // (Gran Turismo 4's photo pause: as the original; [replays] gt4_photo_pause off gives ours instead)
        return race_->viewing() ? replay_paused_ : paused_;
    }
    void open_free_photo(App& app) {
        if (vr::head_looks(app)) { // (a headset's view is the wearer's head, not a camera to fly)
            if (audio::AppSound* sound = app.sound()) sound->menu().play("disable");
            race_->post_notice("Photo mode is not available in VR");
            return;
        }
        free_photo_held_ = false;
        free_photo_ = std::make_unique<RaceFreePhoto>(app, race_->free_photo_race(), race_->free_photo_from());
    }
    // ---- Ours: a replay's video export (the shared engine's app/video_export.h: its setup panel, its frames' renders across
    // the shutter, its MP4 or PNG frames and its sound). Its entry is the free photo mode's "Video export" button over a replay
    // held still (a tap or a click; on a pad Triangle + Right): the setup panel over the replay (export_setup_; the choices kept
    // in [video_export], the replay camera Normal or Dive among them); Record plays the replay again from its start, a step at
    // a time as each step's renders are drawn, with vsync and the frame limit off (App::set_unpaced). Each render is drawn as
    // the free photo mode draws a photo's (Race::render_export): the cars and the camera between the last two steps at its
    // time, nudged by its fraction of a pixel and, where the camera asks for the replay's depth of field, through its point of
    // the camera's aperture. The passes that fake these are off meanwhile (RaceWorld::Lens::video: the post pass's depth of
    // field, the bokeh one, the shutter blur, Drive's trail), and the showroom wheels' turned copies (the lens's still wheels).
    // The renders go into the race view's running mean (DrawOptions::accumulate) at the video's size
    // (RaceWorld::set_export_size), shown over a rectangle of its shape; the sound is captured on the export's clock
    // (AudioEngine::begin_capture: the device silent meanwhile). The video: videos/gt4r-video-<date>-<time>.mp4 in the user
    // data folder (PNG frames where there is no MP4 encoder). A panel shows its progress; Circle, Start or a tap on it stops
    // it, the frames written kept as a playable video.
    static std::span<const std::string> export_cameras() {
        static const std::string kCameras[] = {"Normal", "Dive"}; // (Dive: the director's cameras, cut to the music)
        return kCameras;
    }
    struct ExportHost final : gt3r::VideoExportHost {
        RaceScreen& s;
        App& app;
        ExportHost(RaceScreen& s, App& app) : s(s), app(app) {}
        std::span<const std::string> cameras() const override { return export_cameras(); }
        bool camera_choosable() const override { return s.race_->dive_available(); } // (Prologue: no Dive)
        gt3r::UiRect draw_song(Ui& ui, float y) override { return s.render_export_song(ui, y); }
        void skip_song(int dir) override { s.step_export_song(app, dir); }
        void menu_sound(Sound k) override {
            if (audio::AppSound* sound = app.sound())
                sound->menu().play(k == Sound::Cursor ? "cursor" : k == Sound::Ok ? "ok" : k == Sound::Cancel ? "cancel" : "disable");
        }
        void notice(const std::string& text) override { s.race_->post_notice(text); }
        void settings_changed(const gt3r::VideoExportSettings& v) override {
            v.save(app.config(), export_cameras());
            app.save_config();
        }
    };
    // The choices before any are kept: on phones and tablets 720p, 16 samples and 4 reflections a frame (a render there costs
    // several times a PC's), elsewhere 1080p, 32 and 8; 30 fps and a 360 degree shutter on both.
    static gt3r::VideoExportSettings export_defaults() {
        const bool phone = gt3r::platform::is_mobile();
        gt3r::VideoExportSettings d;
        d.height = phone ? 720 : 1080, d.samples = phone ? 16 : 32, d.reflections = phone ? 4 : 8, d.shutter = 360;
        return d;
    }
    // What a video export can be made of: a replay, or a time trial's replay off the memory card (played as a demonstration).
    bool export_source() const { return race_->replaying() || (card_replay_ && race_->demonstrating()); }
    bool export_allowed() const { return free_photo_allowed() && !photo_ && export_source(); }
    // The setup panel: the last choices ([video_export]).
    void open_export_setup(App& app) {
        if (vr::head_looks(app)) {
            if (audio::AppSound* sound = app.sound()) sound->menu().play("disable");
            race_->post_notice("Video export is not available in VR");
            return;
        }
        export_setup_ = std::make_unique<gt3r::VideoExportSetup>();
        export_setup_->open(gt3r::VideoExportSettings::load(app.config(), export_defaults(), export_cameras()));
        export_song_at_.reset(); // (the replay's own song)
        if (audio::AppSound* sound = app.sound()) sound->menu().play("ok");
    }
    // Back (Circle, Triangle, Select) returns to the photo mode it was opened from.
    void update_export_setup(App& app, const MenuInput& m, double dt) {
        ExportHost host(*this, app);
        switch (export_setup_->update(host, m, app.pointer(), dt)) {
        case gt3r::VideoExportSetup::Result::Record: return start_export(app);
        case gt3r::VideoExportSetup::Result::Back: export_setup_.reset(); return;
        case gt3r::VideoExportSetup::Result::None: return;
        }
    }
    // The video's first song: the run's racing songs in the order heard (the replay's own first), past them the list's next.
    size_t export_song_index() {
        audio::RaceSound* sound = race_->world().sound();
        return export_song_at_.value_or(sound ? sound->first_song_at() : 0);
    }
    void step_export_song(App& app, int dir) {
        audio::RaceSound* sound = race_->world().sound();
        const size_t at = export_song_index();
        if (!sound || (dir < 0 && at == 0) || !sound->song_at(dir > 0 ? at + 1 : at - 1).valid()) {
            if (audio::AppSound* s = app.sound()) s->menu().play("disable");
            return;
        }
        export_song_at_ = dir > 0 ? at + 1 : at - 1;
        if (audio::AppSound* s = app.sound()) s->menu().play("cursor");
    }
    // The song box's song heard while the box shows, at half its level; the replay's own music back when it goes (none when a
    // recording starts: start_export ends it first, the replay starting its own).
    void sync_export_preview() {
        audio::RaceSound* sound = race_ ? race_->world().sound() : nullptr;
        if (!sound) return;
        const bool want = export_setup_ && export_setup_->settings().sound && export_setup_->settings().music;
        if (!want) {
            if (sound->previewing()) sound->end_preview(!export_);
            export_heard_.reset();
            return;
        }
        const size_t at = export_song_index();
        if (export_heard_ == at && sound->previewing()) return;
        export_heard_ = at;
        sound->preview_song(sound->song_at(at), 0.5f);
    }
    // The song box under the setup panel (the shared panel draws it with the sound and the music on), from `y` down.
    gt3r::UiRect render_export_song(Ui& ui, float y) {
        audio::RaceSound* sound = race_->world().sound();
        if (!sound) return {};
        const audio::RaceSong song = sound->song_at(export_song_index());
        std::string title, artist;
        if (!song.valid() || !sound->song_info(song, title, artist)) title = "(no song)", artist.clear();
        if (title.empty()) title = artist, artist.clear();
        const SDL_FRect q = draw_song_box(ui, title, artist, y, Ui::expand_prompts("{L1}  Previous"), Ui::expand_prompts("Next  {R1}"));
        return {q.x, q.y, q.w, q.h};
    }
    void render_export_setup(App& app, Ui& ui) {
        ExportHost host(*this, app);
        // (A memory card's replay: its length known once its race has run to the recording's end.)
        const std::optional<u64> steps = card_replay_ && race_->demonstrating() ? std::nullopt : std::optional<u64>(race_->run_steps());
        export_setup_->render(host, ui, steps, double(race_->steps_a_second()));
    }
    void start_export(App& app) {
        const gt3r::VideoExportSettings s = export_setup_->settings();
        export_setup_.reset();
        free_photo_.reset(); // (the photo mode it was opened from: the export ends on the replay held still)
        // (A memory card's replay played from its recording: its race run to the recording's end first, unseen, and kept as a
        // replay, so the video has all of it from its start.)
        if (card_replay_ && race_->demonstrating()) {
            const Uint64 t0 = SDL_GetTicksNS();
            if (!race_->demo_to_replay()) {
                race_->post_notice("Video export could not start");
                return;
            }
            LOG_INFO("Video export: the recorded race run to its end in %.1f s, %zu steps", double(SDL_GetTicksNS() - t0) / 1e9, race_->run_steps());
        }
        // The output first: when it cannot start, the replay stays held where it was.
        auto e = std::make_unique<gt3r::VideoExport>();
        gt3r::VideoExport::Start st;
        st.folder = app.data_dir();
        st.prefix = "gt4r";
        st.title = "GT4 Revisited";
        st.settings = s;
        st.tick_hz = double(race_->steps_a_second());
        st.ticks = race_->run_steps();
        if (!e->start(st)) {
            if (audio::AppSound* sound = app.sound()) sound->menu().play("disable");
            race_->post_notice(e->error());
            return;
        }
        if (!e->error().empty()) race_->post_notice(e->error()); // (no MP4 encoder: PNG frames)
        replay_paused_ = false;
        race_->pause_sound(false);
        race_->set_export_dive(s.camera == 1 && race_->dive_available()); // (the replay camera chosen, as the replay starts again)
        audio::RaceSound* song_sound = race_->world().sound();
        if (song_sound) song_sound->end_preview(false), export_heard_.reset(); // (the song box's: the replay starts its own)
        if (song_sound && s.sound && s.music) song_sound->set_replay_song(export_song_index()); // (the song chosen to start with)
        race_->restart_replay();
        if (song_sound) song_sound->set_replay_song(std::nullopt);
        if (!race_->replaying()) { // (it could not be played again: no video)
            race_->set_export_dive(std::nullopt);
            race_->post_notice(e->discard());
            return;
        }
        race_->world().set_export_size(s.width(), s.height);
        race_->world().reset_accumulation();
        if (audio::RaceSound* sound = race_->world().sound(); sound && !s.music) sound->set_music_muted(true); // (the race's music plays on the game's own voices)
        app.set_unpaced(true);
        app.audio().begin_capture();
        clock_ = 0;
        export_ = std::move(e);
    }
    // This app frame's renders of the step just made (as many as the export gives: gt3r::VideoExport::next), the preview of the
    // mean, and at a frame's end its picture to the video.
    void export_frame(App& app, Ui& ui, const SDL_FRect& screen) {
        using A = gt3r::render::DrawOptions::Accumulate;
        gt3r::VideoExport& e = *export_;
        RaceWorld& world = race_->world();
        const SDL_FRect rect = e.preview_rect(screen); // (the video's own size is drawn off the screen; only the shown picture is smaller)
        ui.fill(screen.x, screen.y, screen.w, screen.h, Color{0, 0, 0, 255});
        e.begin_frame();
        while (const std::optional<gt3r::VideoExport::Render> r = e.next()) {
            RaceWorld::Lens lens;
            lens.photo_lists = false, lens.photo_map = false; // (the race's own lists and reflections, as the replay draws them)
            lens.full_detail = true;
            lens.video = true;
            lens.accumulate = r->mode;
            if (r->mode == A::Add) {
                if (r->reset_first) world.reset_accumulation();
                RaceWorld::soft_points(lens, r->index); // (the gloss, the shadows' light, the smoke's depth)
                lens.jitter_x = r->sample.dx, lens.jitter_y = r->sample.dy;
                lens.quiet = r->quiet;
                lens.same_frame = !r->first_in_tick; // (the course's animations: a step a picture)
                lens.keep_env = !r->env;
                race_->render_export(ui, rect, r->sample.t, lens, r->sample.lens_x, r->sample.lens_y);
            } else { // (nothing to add now: the mean so far, or the step as it is)
                race_->render_export(ui, rect, 0, lens, 0, 0);
            }
            e.rendered(*r);
            if (r->ends_frame) {
                std::vector<u32> px;
                int w = 0, h = 0;
                if (!world.read_picture(px, w, h)) e.fail();
                else e.push_frame(std::move(px), w, h);
            }
            if (r->wait_gpu)
                if (gt3r::render::GpuContext* gpu = app.gpu()) SDL_WaitForGPUIdle(gpu->device()); // (gt3r::VideoExport::kQueued)
        }
        e.render_panel(ui, !pad_hints_);
    }
    // Circle or Start (or a tap on its panel) stops it (the replay held still there); the replay's end finishes it.
    bool update_export(App& app, const MenuInput& m) {
        if (!export_) return false;
        const bool stopped = export_->stop_asked(m, app.pointer());
        if (stopped || export_->failed() || !race_->replaying()) {
            finish_export(app, stopped);
            replay_paused_ = race_->replaying() && !race_->replay_done();
            race_->pause_sound(replay_paused_);
            return true;
        }
        if (export_->finished()) finish_export(app, false); // (the replay's end follows)
        return false;
    }
    void finish_export(App& app, bool stopped) {
        if (!export_) return;
        race_->set_export_dive(std::nullopt); // (the options' replay mode again, the next time the replay starts)
        race_->post_notice(export_->finish(stopped));
        export_.reset();
        race_->world().set_export_size(0, 0);
        if (audio::RaceSound* sound = race_->world().sound()) sound->set_music_muted(false);
        race_->world().reset_accumulation();
        race_->world().release_accumulation(); // (the video's size, maybe 4K: off the GPU)
        app.audio().end_capture();
        app.set_unpaced(false);
        clock_ = 0;
    }
    // ---- Replay scrubbing: the engine's (app/replay_scrubber.h); the race gives its keyframes and their save and restore ----
    bool scrub_possible() const { return race_ && race_->viewing() && race_->replaying() && race_->scrub_possible() && !online_; }
    bool scrub_speed_applies() const { // (ours: not in a video export, whose frames step the replay once each)
        return scrub_possible() && !replay_paused_ && !export_ && !scrubber_.transport().normal_speed();
    }
    // The replay's side of a seek (the engine's KeyframeSeekHost: the latest keyframe at or before the target put back, then steps).
    struct ScrubGame {
        Race& r;
        u32 frame() const { return r.replay_step(); }
        bool step() { return r.seek_step(); }
        void capture() { r.capture_keyframe(); }
        bool restore(const Race::ReplayKeyframe& k) { return r.restore_keyframe(k); }
        void restart() { r.seek_restart(); }
    };
    using ScrubHost = gt3r::race::KeyframeSeekHost<Race::ReplayKeyframe, ScrubGame>;
    // The pad's buttons in the line's prompts: Circle the speed; Select (the game's own line under the bar) plays on.
    static gt3r::ReplayScrubPrompts scrub_prompts() {
        gt3r::ReplayScrubPrompts p;
        p.speed = "{Circle}";
        return p;
    }
    // While the replay is held still (or a seek runs): the scrub buttons, the timeline's pointer, the seek's share of this frame.
    void update_scrub(App& app, const MenuInput& m, double dt) {
        if (!scrub_possible()) return;
        gt3r::race::ReplayTransport& transport = scrubber_.transport();
        transport.tick_ui(dt);
        scrubber_.timeline().tick(float(dt));
        scrub_preset();
        transport.set_paused(replay_paused_);
        gt3r::race::ReplayScrubPad p;
        p.speed = m.pressed(PadButton::Circle);
        p.back = m.held(PadButton::L2), p.fwd = m.held(PadButton::R2);
        p.back_pressed = m.pressed(PadButton::L2), p.fwd_pressed = m.pressed(PadButton::R2);
        p.jump_back = m.pressed(PadButton::L1), p.jump_fwd = m.pressed(PadButton::R1);
        if (scrubber_.update(p, app.pointer(), race_->replay_step(), race_->replay_last_step(), dt)) set_replay_held(!replay_paused_);
        if (scrubber_.seek().active()) {
            ScrubGame game{*race_};
            ScrubHost host{game, race_->keyframes()};
            scrubber_.run(host);
            race_->set_blend(1.0f);
        }
    }
    void set_replay_held(bool held) {
        if (held && !replay_paused_) scrubber_.timeline().close(); // (held still: the line alone)
        replay_paused_ = held;
        race_->pause_sound(replay_paused_ || !scrubber_.transport().normal_speed());
    }
    // The timeline while the replay is held still or a seek runs; the speed's tag while it plays at another speed than 1x.
    void draw_scrub(Ui& ui) {
        const gt3r::race::ReplayTransport& transport = scrubber_.transport();
        gt3r::ReplayTimeline& timeline = scrubber_.timeline();
        const bool held = replay_paused_ || scrubber_.seek().active();
        if (!scrub_possible() || (!held && transport.normal_speed())) return timeline.forget();
        // (the sound held while the replay plays at another speed; heard again at 1x)
        if (!held && scrub_quiet_ != !transport.normal_speed()) scrub_quiet_ = !transport.normal_speed(), race_->pause_sound(scrub_quiet_);
        if (!held) {
            timeline.forget();
            return timeline.draw_speed(ui, transport.speed_label());
        }
        gt3r::ReplayTimelineView v = scrubber_.view(race_->replay_step(), race_->replay_last_step(), double(race_->steps_a_second()), scrub_prompts());
        v.paused = true; // (Select's own "resume" line, the game's, is under the bar: the bar stands above it)
        v.width = 270.0f; // (the replay's logo at the foot on the right stays clear)
        const gt3r::UiRect safe = ui.safe();
        gt3r::UiRect above = safe;
        above.h = std::max(0.0f, std::min(safe.bottom(), ui.height() * 0.925f) - safe.y);
        const bool touch = ui.touch();
        ui.set_layout(ui.width(), ui.height(), above, touch || scrubber_.preset_touch());
        timeline.draw(ui, v);
        ui.set_layout(ui.width(), ui.height(), safe, touch);
    }
    // Screenshots: the scrub= preset's actions at their frames of the replay.
    void scrub_preset() {
        if (!scrub_possible()) return;
        if (const std::optional<bool> held = scrubber_.preset(setup_.scrub, race_->replay_last_step())) set_replay_held(*held);
    }
    // `scrub_check=1`: the replay played through unseen (each step's cars and count kept), then seeks back and on, each checked
    // against it; a log line gives the first seek apart or that every one is equal.
    bool scrub_check_due() const { return setup_.scrub_check && !scrub_checked_ && scrub_possible(); }
    void scrub_check() {
        scrub_checked_ = true;
        const auto t0 = std::chrono::steady_clock::now();
        const u32 last = race_->replay_last_step();
        std::vector<std::pair<u64, u64>> want;
        want.reserve(last + 1);
        ScrubGame game{*race_};
        ScrubHost host{game, race_->keyframes()};
        host.restore_for(0);
        want.emplace_back(race_->shown_hash(), race_->replay_count_hash());
        while (race_->replay_step() < last && host.step()) want.emplace_back(race_->shown_hash(), race_->replay_count_hash());
        const double through_s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        const int end_laps = race_->replay_laps_done(0);
        if (want.size() != size_t(last) + 1) {
            LOG_WARN("Drive: replay seek check: the replay ran %zu of its %u steps", want.size(), last + 1);
            return;
        }
        const u32 targets[] = {last - std::min<u32>(last, 10), last / 3, 5, last / 2, last * 2 / 3, last * 2 / 3 - 1, 0, last, last / 4};
        size_t n = 0;
        std::string times;
        for (const u32 t : targets) {
            const auto s0 = std::chrono::steady_clock::now();
            gt3r::race::ReplaySeek seek;
            seek.request(t);
            gt3r::race::ReplaySeek::Result r;
            do r = seek.run(host, 1.0);
            while (r == gt3r::race::ReplaySeek::Result::Working);
            char ms[48];
            std::snprintf(ms, sizeof ms, "%s%u %.0f ms", times.empty() ? "" : ", ", t,
                          std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s0).count());
            times += ms;
            const u32 at = race_->replay_step();
            const std::pair<u64, u64> got{race_->shown_hash(), race_->replay_count_hash()};
            ++n;
            if (at != t || got != want[t]) {
                LOG_WARN("Drive: replay seek check: the seek to step %u of %u is apart (at %u, cars %s, laps %s)", t, last, at,
                         got.first == want[t].first ? "equal" : "apart", got.second == want[t].second ? "equal" : "apart");
                return;
            }
        }
        LOG_INFO("Drive: replay seek check: %zu seeks back and on in %u steps (%.1f s through; the first car's laps at the end %d), every "
                 "car's state and the laps, places and lap times equal to the replay played through",
                 n, last + 1, through_s, end_laps);
        LOG_INFO("Drive: replay seek check: each seek's steps (to step, time): %s", times.c_str());
    }

    // R3 opens photo mode. A tap or click on its hint does the same.
    // (Ours: in either photo mode of the Replay Theater and the photo drive, the same button switches to the other one; none
    // where there is no other, `pad_text` null.) In the free photo mode over a replay that can be filmed (`video`), "Video
    // export" beside it: Triangle+Right, or a tap or a click on it.
    // (`alpha`: in our photo mode, its own UI's fade: RaceFreePhoto::ui_alpha.)
    void draw_free_photo_hint(const App& app, Ui& ui, const char* pad_text = "{R3} photo mode", const char* touch_text = "Photo mode",
                              bool video = false, float alpha = 1.0f) const {
        const bool touch = app.touch_ui(); // (its size: a finger's)
        const bool first = pad_text != nullptr;
        const std::string hint = !first ? std::string() : !pad_hints_ ? std::string(touch_text) : Ui::expand_prompts(pad_text);
        const std::string video_hint = !pad_hints_ ? std::string("Video export") : Ui::expand_prompts("{Triangle}+{Right} video export");
        const float pad = touch ? 32 : 16, gap = touch ? 8 : 6, h = touch ? 36.0f : 18.0f;
        const float w = first ? std::ceil(Ui::text_width(hint)) + pad : 0, w2 = video ? std::ceil(Ui::text_width(video_hint)) + pad : 0;
        const float all = w + (first && video ? gap : 0) + w2, x = std::floor((ui.width() - all) / 2), x2 = x + w + (first ? gap : 0);
        if (all <= 0 || alpha <= 0.01f) return;
        const auto faded = [&](Color c) { return Color{c.r, c.g, c.b, u8(std::lround(float(c.a) * alpha))}; };
        // When paused over the B-spec commands, leave them visible. The shortcut
        // fits between the pause menu and the song title.
        const bool commands = paused_ && !free_photo_ && (panel_ || monitor_);
        float y = !commands ? 6.f : pause_ && pause_shown_ != pause_movie_ ? 242.f : 222.f; // (SUSPEND's row is one more)
        for (bool moved = touch; moved;) {
            moved = false;
            for (const SDL_FRect& c : app.touch_control_bounds())
                if (c.x < x + all && x < c.x + c.w && c.y < y + h && y < c.y + c.h) y = std::ceil(c.y + c.h) + 6, moved = true;
        }
        // With large thumb controls on a narrow screen the lower gap can close.
        // The pause layout leaves space above the menu, below the lap clock.
        if (commands && y + h > Ui::kHeight * 0.78f) y = 92;
        const float slack = touch ? 4.0f : 0.0f; // (a tap a little off the button still counts)
        const auto button = [&](float bx, float bw, const std::string& text) {
            ui.fill(bx, y, bw, h, faded(Color{0, 0, 0, 150}));
            if (touch) ui.frame(bx, y, bw, h, faded(colors::kDim));
            ui.text(bx + pad / 2, y + std::floor((h - 8) / 2), text, faded(colors::kText));
            const gt3r::UiRect r{bx - slack, y - slack, bw + 2 * slack, h + 2 * slack};
            ui.touch_first(r); // (before the on-screen controls, should any reach it)
            return r;
        };
        if (first) free_photo_hint_ = button(x, w, hint);
        if (video) export_hint_ = button(x2, w2, video_hint);
    }
    // A hint (free_photo_hint_, export_hint_) tapped or clicked this frame.
    static bool hint_tapped(const App& app, const gt3r::UiRect& hint) {
        for (const gt3r::PointerInput::Action& a : app.pointer())
            if (a.kind == gt3r::PointerInput::Action::Kind::Click && hint.contains(a.x, a.y)) return true;
        return false;
    }

    // ---- The photo pause (app/race_photo.h): the Replay Theater's replays and the photo drive's (0x10CA50, 0x11ABE0 set it as the
    // race's second pause, +0xE404), Select in a replay or in the photo drive's B-spec run.
    // The race's mode on a photo's record (+0xD8: the race's +0xD68; ✔ 13 in the original's photo drive).
    gt3r::s8 photo_race_mode() const {
        if (sequence_ == "photo_drive") return 13;
        static const std::pair<const char*, int> kModes[] = {{"single_race", 1}, {"time_trial", 2}, {"solo_event", 13}, {"championship", 14}, {"freerun", 11}, {"practice", 12}};
        for (const auto& [q, m] : kModes)
            if (sequence_ == q || setup_.sequence == q) return gt3r::s8(m);
        return 0;
    }
    // (Ours: [replays] gt4_photo_pause off, Select holds these replays still as every other's, with our photo mode and the video
    // export instead.)
    bool photo_pause_here() const { return gt4_photo_pause_ && photo_pause_place(); }
    bool photo_pause_place() const { return (sequence_ == "replay" || sequence_ == "photo_drive" || setup_.photo_pause) && !online_ && !prologue_hud_; }
    // Ours: the switch between the two photo modes where Gran Turismo 4's photo pause can open, in a replay (the setting
    // [replays] gt4_photo_pause changed with it, as Settings changes it). From Gran Turismo 4's photo pause (not while a photo
    // is saved or a film developed) to the free photo mode, the replay held still...
    bool free_switch_allowed() const {
        if (!photo_ || photo_saving_ || photo_->developing() || !photo_pause_place() || !race_->viewing() || paused_) return false;
        if (online_ || quick_ || attract_ || !race_->has_run()) return false;
        return !((demo_ || race_->demonstrating()) && !card_replay_);
    }
    // ...and back from the free photo mode over a replay held still.
    bool gt4_switch_allowed() const {
        return free_photo_ && race_ && photo_pause_place() && race_->viewing() && replay_paused_ && !paused_ && !race_->replay_done() &&
               !results_shown() && !export_;
    }
    void switch_photo_pause(App& app, bool gt4) {
        gt4_photo_pause_ = gt4;
        app.config().set("replays", "gt4_photo_pause", gt4 ? "on" : "off");
        app.save_config();
        if (audio::AppSound* sound = app.sound()) sound->menu().play("ok");
        if (gt4) {
            free_photo_.reset();
            replay_paused_ = false; // (as Select opens it from the replay going on)
            open_photo(app);
            if (!photo_) replay_paused_ = true; // (refused: the replay stays held)
            return;
        }
        photo_.reset();
        open_free_photo_held(app);
    }
    // Our photo mode's two buttons (GT4 photo pause, video export) are hidden and do nothing while its camera menu is up.
    bool photo_buttons_hidden() const { return free_photo_ && free_photo_->menu_open(); }
    // Our photo mode in place of Gran Turismo 4's photo pause: the replay held while it is up, going on when it closes.
    void open_free_photo_held(App& app) {
        set_replay_held(true);
        open_free_photo(app);
        free_photo_held_ = free_photo_ != nullptr;
        if (!free_photo_) set_replay_held(false); // (refused: the replay goes on)
    }
    void open_photo(App& app) {
        // The pause's first step (PhotoPause::vf4 0x3C4A48) refuses, and the pause ends at once: while the race's B-spec panel
        // (race +0xE424) shows the Race Monitor (its state +0x28 at 1, 0x3D8AB0: the state its fade switched to, 0x3DA380; the
        // monitor's opening 0x3D91C0) with the sound `disable`; with the followed car in a pit visit (0x35BBD8; the program's
        // override 0x6201A8 is 0 and never set) with the race's text CantCaptureWhenPitSequence for 3 s.
        if (race_->watched() && monitor_) {
            if (audio::AppSound* sound = app.sound()) sound->menu().play("disable");
            return;
        }
        if (race_->shown_pit_stage() != 0) {
            if (hud_ && hud_->ready()) race_->post_notice(hud_->word("CantCaptureWhenPitSequence"));
            return;
        }
        race_->photo_next_step();
        RacePhotoPause::Race r;
        Race* race = race_.get();
        r.draw = [race](Ui& ui, const SDL_FRect& rect, const race::ViewPose& pose, const RaceWorld::Lens* lens, const render::DrawOptions::PostGrade& grade, float ahead) {
            race->draw_photo(ui, rect, pose, lens, grade, ahead);
        };
        r.world.middle_depth = [race](const RVec& eye, const render::Mat4& view) { return race->photo_middle_depth(eye, view); };
        r.world.car_focus = [race](const render::Mat4& view, float f_number, float fov) { return race->photo_car_focus(view, f_number, fov); };
        r.world.in_car = [race](const RVec& point, float margin) { return race->photo_in_car(point, margin); };
        r.car_motion = [race] { return race->photo_car_motion(); };
        r.car_frame = [race](const render::Mat4& view, float px, float py) { return race->photo_car_frame(view, px, py); };
        race_->pause_sound(true);
        photo_ = std::make_unique<RacePhotoPause>(app, hud_.get(), std::move(r), race_->photo_scene(u32(SDL_GetTicksNS() >> 10) | 1), menus_ ? &menus_->game() : nullptr);
        photo_saving_ = false;
    }
    // A film's development (0x1C7BF8: RacePhotoDevelop reads the film into a race of its course and cars, 0x335248): the film
    // Photo Lab loaded, its course and cars set up (the first the player's).
    void develop_setup() {
        menu::GameState& g = menus_->game();
        film_ = photo::film::Film::decode(g.develop_film);
        g.develop_film.clear(), g.menu_result.clear();
        if (!film_ || film_->cars.empty()) {
            LOG_WARN("Photo: the film does not read");
            film_.reset();
            return;
        }
        setup_.course = film_->course;
        setup_.cars = int(film_->cars.size());
        setup_.opponents.clear(), setup_.paints.clear(), setup_.opponent_equipment.clear();
        for (size_t i = 0; i < film_->cars.size(); ++i) {
            if (i == 0) setup_.car = film_->cars[i].label, setup_.paint = film_->cars[i].b;
            else setup_.opponents.push_back(film_->cars[i].label);
            setup_.paints.push_back(film_->cars[i].b);
        }
        setup_.laps = 0, setup_.start = race::StartType::None, setup_.start_given = true, setup_.course_start = false;
        setup_.player_equipment.reset(), setup_.player_condition.reset();
    }
    void open_develop(App& app) {
        RacePhotoPause::Race r;
        Race* race = race_.get();
        r.draw = [race](Ui& ui, const SDL_FRect& rect, const race::ViewPose& pose, const RaceWorld::Lens* lens, const render::DrawOptions::PostGrade& grade, float ahead) {
            race->draw_photo(ui, rect, pose, lens, grade, ahead);
        };
        race_->play_film(*film_);
        race_->pause_sound(true);
        photo_ = std::make_unique<RacePhotoPause>(app, hud_.get(), std::move(r), *film_, &menus_->game());
        photo_saving_ = false;
    }
    void update_photo(App& app, const MenuInput& m, double dt) {
        // Ours: R3 (or its button tapped) the free photo mode instead, the replay then held still as Select holds it, kept as
        // the setting ([replays] gt4_photo_pause off).
        if (free_switch_allowed() && (m.pressed(PadButton::R3) || hint_tapped(app, free_photo_hint_))) return switch_photo_pause(app, false);
        if (photo_saving_) {
            // The photo's page (photo_save with "filmphoto": START saves it, Square goes back to the camera).
            try {
                send_menu_keys(*menus_, m);
                if (painter_) painter_->pointer(app, *menus_); // (taps on the page)
                step_menus(app, dt);
            } catch (const std::exception& e) {
                menus_->note(std::string("stopped: ") + e.what());
                menus_->finish();
            }
            if (!menus_->finished()) return;
            photo_saving_ = false;
            menus_->photo_picture.reset();
            if (photo_->developing()) {
                // Photo Lab again (the photo_labo sequence's next project, 0x1C7A88), on its Film folder as it was left.
                menu::GameState& g = menus_->game();
                g.next_menu_project = "labomode", g.next_menu_arg.clear(), g.menu_result.clear();
                return leave_to_menus(app);
            }
            photo_->back_from_saving();
            return;
        }
        photo_->update(m, app.menu_pad(), dt);
        if (photo_->wants_saving()) {
            if (!menus_) return photo_->back_from_saving();
            // The race's display state kept, the menus' project over the still race (0x3C51A0).
            std::shared_ptr<menu::PhotoPicture> p = photo_->picture();
            p->course = setup_.course, p->car_label = race_->photo_car_label();
            p->mode = photo_race_mode();
            if (photo_->developing() && film_) p->course = film_->course, p->car_label = film_->cars.front().label;
            if (!photo_->developing()) {
                photo::film::Film f = photo_->film();
                db::SpecDb* db = app.db();
                race_->photo_film(f, sequence_.empty() ? setup_.sequence : sequence_, [db](const std::string& car) { return paint_set(db, car); });
                p->film = f.encode();
            }
            menus_->photo_picture = p;
            menus_->game().next_menu_arg = photo_->developing() ? "" : "filmphoto"; // (a development's photo: photo_save without it)
            try {
                menus_->start_project("photo_save");
                photo_saving_ = true;
            } catch (const std::exception& e) {
                menus_->note(std::string("stopped: ") + e.what());
                photo_->back_from_saving();
            }
            return;
        }
        if (photo_->closed()) {
            photo_.reset();
            race_->pause_sound(replay_paused_);
        }
    }

    // ---- Ours: the race songs' controls (Settings > Controls: the songs' own chords; the on-screen song buttons), held to
    // skip again every 0.3 s; the pause's L1 / R1 under the song's title (Settings > Audio: Song on the race's pause).

    void song_controls(App& app, double dt) {
        int pressed = 0, held = 0;
        for (int p = 0; p < gt3r::InputManager::kMaxPlayers; ++p) {
            if (!pressed) pressed = app.input().action_pressed(p, gt3r::PadAction::NextSong) ? 1 : app.input().action_pressed(p, gt3r::PadAction::PreviousSong) ? -1 : 0;
            if (!held) held = app.input().action_held(p, gt3r::PadAction::NextSong) ? 1 : app.input().action_held(p, gt3r::PadAction::PreviousSong) ? -1 : 0;
        }
        const auto [touch_pressed, touch_held] = app.touch_song_buttons();
        if (!pressed) pressed = touch_pressed;
        if (!held) held = touch_held;
        if (pressed) held = pressed; // (the press's own direction is the one that repeats)
        if (const int dir = song_hold_.update(pressed, held, dt)) skip_song(dir);
        song_shown_ = std::max(0.0, song_shown_ - dt);
    }
    void skip_song(int dir) {
        audio::RaceSound* sound = race_ ? race_->world().sound() : nullptr;
        if (!sound || !sound->skip_song(dir)) return;
        song_shown_ = paused_ ? 0.0 : kSongShown;
    }
    // The song playing: on the pause with its keys (under the pause's entries), else for a moment after a skip while driving
    // (at the top, under the mirror's place).
    void draw_song(App& app, Ui& ui, bool controls) {
        if (!app.show_song() || !race_) return;
        audio::RaceSound* sound = race_->world().sound();
        const audio::RaceSong song = sound ? sound->now_playing() : audio::RaceSong{};
        std::string title, artist;
        if (!song.valid() || !sound->song_info(song, title, artist)) return;
        if (title.empty()) title = artist, artist.clear();
        const std::string prev = controls ? Ui::expand_prompts("{L1}  Previous") : "", next = controls ? Ui::expand_prompts("Next  {R1}") : "";
        draw_song_box(ui, title, artist, std::floor(controls ? Ui::kHeight * 0.78f : Ui::kHeight * 0.2f), prev, next);
    }
    // A song's box (the pause's, the video export's): its title and artist in the middle, `prev` and `next` (the keys) at its
    // sides; centred, its top `py`. Its place.
    static SDL_FRect draw_song_box(Ui& ui, const std::string& title, const std::string& artist, float py, const std::string& prev,
                                   const std::string& next) {
        const bool controls = !prev.empty() || !next.empty();
        const float W = ui.width();
        const float side = controls ? std::ceil(std::max(Ui::text_width(prev), Ui::text_width(next))) + 14 : 0;
        const float text_w = std::max(Ui::text_width(title), Ui::text_width(artist));
        const float pw = std::min(W - 24, std::max(controls ? 300.0f : 160.0f, std::ceil(text_w) + 2 * side + 32));
        const float ph = artist.empty() ? 22.0f : 32.0f, px = std::floor((W - pw) / 2);
        ui.fill_round(px, py, pw, ph, 6, Color{12, 14, 20, 215});
        ui.frame_round(px, py, pw, ph, 6, 1, Color{255, 255, 255, 40});
        const float ty = std::floor(py + ph / 2 - Ui::kChar / 2.0f);
        if (controls) {
            ui.text(px + 10, ty, prev, colors::kDim);
            ui.text_right(px + pw - 10, ty, next, colors::kDim);
        }
        const float cw = pw - 2 * side - 16, cx = px + side + 8;
        if (artist.empty()) {
            ui.text_center_in(cx, cw, ty, Ui::elide(title, cw), colors::kText);
        } else {
            ui.text_center_in(cx, cw, py + 5, Ui::elide(title, cw), colors::kText);
            ui.text_center_in(cx, cw, py + 18, Ui::elide(artist, cw), colors::kDim);
        }
        return {px, py, pw, ph};
    }

    // ---- The pause: the game's pause movie (menu/common/pause.strb) and its entries.

    void open_pause(App& app) {
        paused_ = true;
        pause_result_.clear();
        suspend_target_ = {};
        pause_song_hold_ = {}; // (L1 / R1 repeat only after a press on this pause)
        online_ui_.close_list();
        if (!online_) race_->pause_sound(true); // (an online race goes on under the window, and is heard)
        if (!pause_movie_) {
            try {
                for (const std::string& path : race_movie(app, "pause.strb"))
                    if (const std::optional<Bytes> file = app.vfs()->read(path); file && race::StrobeMovie::is_movie(*file)) {
                        pause_movie_ = std::make_shared<const race::StrobeMovie>(race::StrobeMovie::parse(*file));
                        break;
                    }
            } catch (const std::exception& e) {
                LOG_WARN("Pause: %s", e.what());
            }
        }
        if (!pause_movie_) return;
        // Ours: SUSPEND above EXIT and its question, where the race can be suspended.
        pause_shown_ = pause_movie_;
        if (suspend_offered()) {
            suspend_target_ = suspend_saves_of(app).manual_target(race_->run_id_u64());
            const bool other = suspend_target_.replacing_run.has_value();
            std::shared_ptr<const race::StrobeMovie>& movie = pause_suspend_movies_[other ? 1 : 0];
            if (!movie) {
                std::string language = app.disc()->info().language;
                if (const auto l = setup_.options.find("language"); l != setup_.options.end())
                    if (const auto* code = std::get_if<std::string>(&l->second); code && !code->empty()) language = *code;
                race::DiscWords words;
                try {
                    words = race::read_disc_words([&app](const std::string& path) { return app.vfs()->read(path); }, language);
                } catch (const std::exception& e) {
                    LOG_WARN("Pause: the disc's words: %s", e.what());
                }
                if (auto made = race::with_suspend_row(*pause_movie_, other ? race::kReplaceQuestion : race::kSuspendQuestion, language, words))
                    movie = std::make_shared<const race::StrobeMovie>(std::move(*made));
                else LOG_WARN("Pause: no place for SUSPEND in this disc's pause menu");
            }
            if (movie) pause_shown_ = movie;
        }
        // The entries by the race's class (docs/formats/strobe.md "Entries per mode"): a retry in the
        // license tests, missions and machine tests; Exit asks first in Gran Turismo mode's races (RaceGTmode: the events' 0x113B48
        // and the photo drive's 0x11ABE0; the championship's).
        const bool retry = is_license(sequence_) || sequence_ == "mission" || sequence_ == "machinetest";
        const bool confirm = sequence_ == "solo_event" || sequence_ == "championship" || sequence_ == "photo_drive";
        auto host = [this, &app, retry, confirm](const std::string& name, const std::vector<race::StrobePlayer::Value>& args) {
            using V = race::StrobePlayer::Value;
            std::string n = name;
            for (char& c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
            auto text = [&](size_t i) { return i < args.size() ? args[i].to_string() : std::string(); };
            if (n == "RETRYENABLE") return V::number(retry ? 1 : 0);
            if (n == "SCREENSETTINGENABLE") return V::number(1);
            if (n == "CONFIRMEXIT") return V::number(confirm ? 1 : 0);
            if (n == "EXIT_MENU") pause_result_ = text(0);
            else if (n == "PLAY_SOUND") {
                if (audio::AppSound* sound = app.sound()) sound->menu().play(text(0));
            } else if (n == "NAVIGATEVERTICAL" && pause_) pause_->navigate(true, false);
            else if (n == "NAVIGATEALL" && pause_) pause_->navigate(true, true);
            else if (n == "DEFAULTVAL") return V::number(picture_settings(spectator_).v[text(0) == "BRIGHTNESS" ? 0 : 1]);
            else if (n == "SETVAL" && args.size() >= 2) picture_settings(spectator_).v[text(0) == "BRIGHTNESS" ? 0 : 1] = std::clamp(args[1].to_int(), -5, 5);
            return V{};
        };
        pause_ = std::make_unique<race::StrobePlayer>(pause_shown_, host);
    }

    void update_pause(App& app, const MenuInput& m, double dt) {
        if (online_ && online_ui_.list_open()) {
            using Choice = OnlineRaceUi::Choice;
            switch (online_ui_.update_list(app, m)) {
            case Choice::Resume: return close_pause("continue");
            case Choice::Camera: race_->next_view(); break;
            case Choice::Gearbox: race_->set_automatic(!race_->automatic()); break;
            case Choice::Retire: return retire_online(app);
            case Choice::None: break;
            }
            return;
        }
        if (online_ && (m.pressed(PadButton::Select) || online_ui_.options_tapped(app))) return online_ui_.open_list();
        if (online_ && m.pressed(PadButton::Start)) return close_pause("continue");
        // Ours: R3 (or its hint tapped) the free photo mode over the race held still; it comes back to this pause.
        if ((m.pressed(PadButton::R3) || hint_tapped(app, free_photo_hint_)) && free_photo_allowed()) return open_free_photo(app);
        // Ours: L1 / R1 skip the race song shown under the entries (the paused music stays silent until the race goes on).
        if (app.show_song()) {
            const int pressed = m.pressed(PadButton::R1) ? 1 : m.pressed(PadButton::L1) ? -1 : 0;
            const int held = pressed ? pressed : m.held(PadButton::R1) ? 1 : m.held(PadButton::L1) ? -1 : 0;
            if (const int dir = pause_song_hold_.update(pressed, held, dt)) skip_song(dir);
        }
        if (!pause_) {
            // No movie: Start goes on, Triangle leaves.
            if (m.pressed(PadButton::Start)) close_pause("continue");
            else if (m.pressed(PadButton::Triangle)) close_pause("exit");
            else if (m.pressed(PadButton::Square) && suspend_offered()) perform_manual_suspend(app);
        } else {
            // Cancel goes on at once, whatever page is shown.
            if (m.pressed(PadButton::Triangle)) pause_result_ = "continue";
            else {
                if (m.vertical()) pause_->key(m.vertical() < 0 ? 0x26 : 0x28);
                if (m.horizontal()) pause_->key(m.horizontal() < 0 ? 0x25 : 0x27);
                if (m.pressed(PadButton::Cross)) pause_->key(0x20);
                RaceHud::point_movie(app, *pause_); // (a tap or a click: GT3R's pause takes them too)
                pause_->advance(float(dt));
            }
            if (pause_result_ == "suspend" && pause_shown_ != pause_movie_) perform_manual_suspend(app);
            else if (!pause_result_.empty()) close_pause(pause_result_);
        }
        if (!paused_ && pause_retry_) {
            // Retry (end code 4): the run again at once, without the menus.
            end_suspended_run(app, race_->run_id_u64());
            pause_retry_ = false;
            if (!rebuild_resumed(app)) return app.pop();
            if (menus_ && !sequence_.empty()) race_->set_bspec_book(menus_->game().race.bspec_book, menus_->game().race.bspec_course_marks);
            if (menus_ && !sequence_.empty()) race_->set_player_condition(menu::race_condition(menus_->game(), menus_->game().race.garage_slot));
            race_->set_player(player_choice());
            race_->begin_run(spectator_);
            result_tried_ = false, result_.reset(), reported_ = false;
            clock_ = 0;
            return;
        }
        if (!paused_ && pause_exit_) {
            pause_exit_ = false;
            if (online_) return retire_online(app);
            leaving_ = true;
            end_suspended_run(app, race_->run_id_u64());
            // Exit: the run ends (end code 2); the sequence's menus again.
            if (menus_) return run_over();
            report();
            prologue_hud_.reset();
            hud_.reset();
            race_.reset();
            if (setup_.scripted) app.pop();
        }
    }
    // An online race left before its end: back to the lobby.
    void retire_online(App& app) {
        close_pause("continue");
        online_->retire();
        app.pop();
    }
    void close_pause(std::string result) { // (by value: the result given is often pause_result_ itself)
        suspend_error_.clear();
        paused_ = false;
        pause_.reset();
        pause_result_.clear();
        race_->pause_sound(false);
        pause_exit_ = result == "exit";
        pause_retry_ = result == "retry";
    }

    // A resumed race's next run (RETRY, the race's START): the race built again with its start worked out as a launch works
    // it out (the constructor's course start), as the next race of a sequence is built. False: it did not start.
    bool rebuild_resumed(App& app) {
        if (!resumed_) return true;
        resumed_ = false;
        setup_.start = Setup{}.start, setup_.start_seconds = 0, setup_.start_speed = 0, setup_.start_given = false;
        setup_.course_start = !setup_.sequence.empty();
        apply_course_start(app, setup_, setup_.course_start);
        if (setup_.course_start && menus_) apply_start_override(app, setup_, sequence_ == "championship" ? championship_race() : setup_.race);
        auto laps = race_->visit_laps();
        start(app, close_race());
        if (race_) race_->set_visit_laps(std::move(laps));
        else LOG_WARN("Drive: the resumed race did not start again (%s)", error_.c_str());
        return race_ != nullptr;
    }

    // The pause offers SUSPEND: an offline race the capture can hold.
    bool suspend_offered() const { return !online_ && race_ && race_->suspend_capture_eligible(); }

    // Why the race was not suspended, over the pause it stays on.
    void draw_suspend_error(Ui& ui) const {
        if (suspend_error_.empty()) return;
        const float w = 300.0f, x = (ui.width() - w) * 0.5f;
        const std::vector<std::string> lines = Ui::wrap(suspend_error_, w - 16);
        float y = 108.0f - 12.0f * float(lines.size());
        ui.fill(x, y - 6, w, 12.0f * float(lines.size()) + 8, Color{0, 0, 0, 190});
        for (const std::string& line : lines) {
            ui.text_center_in(x, w, y, line, colors::kBad);
            y += 12.0f;
        }
    }

    static bool is_disk_full_error(const std::string& err) {
        return err.find("No space") != std::string::npos || err.find("space") != std::string::npos || err.find("ENOSPC") != std::string::npos;
    }

    void perform_manual_suspend(App& app) {
        if (!suspend_offered() || writing_suspend_) return;
        suspend_error_.clear();
        const race::suspend::SuspendSaves saves = suspend_saves_of(app);
        const auto target = saves.manual_target(race_->run_id_u64());
        if (target.needs_confirmation(suspend_target_)) {
            if (!pause_) {
                suspend_target_ = target;
                suspend_error_ = "This replaces your suspended race. Press again to go on.";
            } else {
                // Another save appeared while paused. Show the current question before writing.
                open_pause(app);
                if (pause_ && pause_shown_ != pause_movie_) {
                    pause_->go_to(pause_shown_->sprites[0].label(race::kSuspendPage));
                    pause_->play();
                }
            }
            return;
        }
        writing_suspend_ = true;
        const std::optional<u64> gen = target.next_generation;
        bool ok = false;
        std::string err;
        if (gen) {
            if (const std::optional<Bytes> bytes = race_->capture_suspension(1, *gen, menus_)) {
                ok = saves.store(race::suspend::SaveKind::Manual).write(*bytes, &err);
            } else {
                err = "capture unavailable";
            }
        } else {
            err = "generation unavailable";
        }
        writing_suspend_ = false;
        if (race::suspend::manual_capture_result_action(ok) == race::suspend::ManualCaptureResultAction::StayPaused) {
            LOG_WARN("Suspend: manual save failed: %s", err.c_str());
            suspend_error_ = race::suspend::failure_message(is_disk_full_error(err) ? race::suspend::FailureKind::SaveDiskFull
                                                                                     : race::suspend::FailureKind::SaveWriteFailed);
            open_pause(app); // (the menu from its start again)
            return;
        }
        saves.remove_background_of(race_->run_id_u64());
        leaving_ = true;
        pause_result_.clear();
        paused_ = false;
        pause_.reset();
        race_->pause_sound(false);
        if (menus_) {
            menus_->request_suspend_exit();
            leave_to_menus(app);
        } else {
            report();
            app.pop();
        }
    }

    void save_background_suspend(App& app) {
        const race::suspend::BackgroundCaptureFacts facts{race_ && race_->suspend_capture_eligible(), leaving_, writing_suspend_};
        if (!bg_episode_.take_capture(facts)) return;
        if (!paused_) open_pause(app);
        writing_suspend_ = true;
        const race::suspend::SuspendSaves saves = suspend_saves_of(app);
        if (const std::optional<u64> gen = saves.store(race::suspend::SaveKind::Background).next_generation()) {
            if (const std::optional<Bytes> bytes = race_->capture_suspension(2, *gen, menus_)) {
                std::string err;
                if (!saves.store(race::suspend::SaveKind::Background).write(*bytes, &err))
                    LOG_WARN("Suspend: background save failed: %s", err.c_str());
            }
        }
        writing_suspend_ = false;
    }

    // ---- The race's menus (the sequence's quick-* project) over the standing race.

    // Gran Turismo mode's races whose menus show the run's result (IsSessionFinished).
    bool session_kind() const { return sequence_ == "solo_event" || sequence_ == "championship" || sequence_ == "mission"; }

    // The menus before a run (can_replay 0) or after one (1 driven, 2 watched). `refill`: the
    // page's rows from the grid (else they stay as the run's result left them).
    void enter_quick(int can_replay, bool refill = true, bool guide = false) {
        race_->stand(guide, is_license(sequence_) && !prologue_hud_ ? license_code() : std::string());
        guide_page_ = guide, guide_told_ = false;
        quick_ = true, option_ = false, spectator_ = false, paused_ = false;
        if (refill) fill_quick_work(can_replay);
        else menu::quick_work(menus_->game()).set("canReplay", can_replay);
        menu::quick_work(menus_->game()).set("dispGuidePage", guide ? 1 : 0); // (Prologue's lesson: its guide film's page)
        if (prologue_hud_ && is_license(sequence_)) menu::quick_work(menus_->game()).set("canSaveGhost", can_replay ? 1 : 0); // (✔ lit after a run)
        // Gran Turismo 4's time trial, free run and license test: once a run made a best lap, Save Best Lap Replay and the Analyzer
        // (canSaveGhost +0x474, CanLogger +0x4B0: 0x1128E0, 0x117110, 0x11CE1C; ✔ 18-round4-gt, the B-1 page after a bronze run).
        if (!prologue_hud_ && (sequence_ == "time_trial" || sequence_ == "freerun" || sequence_ == "license") && race_->has_run() && race_->ghost_available()) {
            menu::QuickWork& w = menu::quick_work(menus_->game());
            w.set("canSaveGhost", 1), w.set("CanLogger", 1);
        }
        last_can_replay_ = can_replay;
        grid_time_ = 0;
        menus_->game().during_quick_menu = true;
        try {
            menus_->start_project(menu::quick_project(sequence_));
        } catch (const std::exception& e) {
            menus_->note(std::string("stopped: ") + e.what());
            menus_->finish(); // (the page's command stays COMMAND_NOTHING: the sequence ends)
        }
    }

    // MQuickWork as the sequence fills it before its menu: the single race's (0x111A40, 0x111B50),
    // the others' (the event's 0x114250: rows by grid place, the race's label, its laps and length,
    // no prize, no result yet).
    void fill_quick_work(int can_replay) {
        menu::QuickWork& w = menu::quick_work(menus_->game());
        const menu::RaceRequest& q = menus_->game().race;
        const size_t n = race_->car_count();
        std::vector<int> places(n);
        for (size_t i = 0; i < n; ++i) places[i] = std::clamp(race_->entry(i).grid_place, 0, int(n) - 1);
        w.rows.assign(n, menu::QuickRow{});
        for (size_t i = 0; i < n; ++i) {
            menu::QuickRow& row = w.rows[size_t(places[i])];
            row.car = race_->entry(i).label, row.paint = int(race_->entry(i).paint);
            row.tire = q.tire;
        }
        w.set("numberOfEntries", s32(n)); // (more than the page's six rows are shown in turn: menu/grid_rows.h)
        w.set("playerGridNumber", places[0]);
        w.set("canReplay", can_replay);
        w.course_label = setup_.course;
        w.race_label = q.race;
        w.player_car = q.car;
        w.set("Laps", setup_.laps);
        menu::fill_player_car(*menus_, w, race_->entry(0).label);
        if (sequence_ == "championship") {
            // The series' session (0x119918): the races run, whether this is its last.
            const menu::GameState& g = menus_->game();
            w.set("SessionNumber", g.series.races_run);
            w.set("IsFinalSession", g.series.race_count > 0 && g.series.races_run + 1 >= g.series.race_count ? 1 : 0);
            // The grid's Pts column (the page reads getPower: the work's +0x364, which holds each entrant's points so
            // far in a championship, 0x11A168; none before the first race).
            for (size_t i = 0; i < n; ++i) {
                const size_t entrant = size_t(menu::race_entry_number(race_->entrants(), int(i)));
                w.rows[size_t(places[i])].power = entrant < g.series.entrants.size() ? g.series.entrants[entrant].points : 0;
            }
            w.race_label = championship_race();
        }
        if ((sequence_ == "single_race" || sequence_ == "time_trial") && !quick_tune_filled_) fill_quick_tune(w);
        if (sequence_ != "single_race") {
            w.set("prize", 0);
            w.set("IsSessionFinished", 0);
            w.set("CourseLength", s32(race_->lap_length()));
            return;
        }
        // (IsBSpec and IsDryCourse: the sequence's start sets them, menu::start_quick_work)
    }

    // The Quick Tune's values as Arcade's race and time trial fill them once, before their first menus (0x111B50, 0x112FE8; the
    // sequence's work made anew, menu::start_quick_work, the same): no change of power or weight, the race's tire kind (12 on
    // snow) front and rear, the transmission and the aids as asked, the gearbox's slider of the player's car with its range,
    // whether the course is dry (the page's tire lists offered).
    // They are not filled again after a run: the page shows the choice made (its script reads them back).
    void fill_quick_tune(menu::QuickWork& w) {
        quick_tune_filled_ = true;
        menu::fill_arcade_quick_tune(w, menus_->game().race, setup_.course_kind);
        sim::GearSliderRange gears;
        if (db::SpecDb* sdb = app_.db(); sdb && !sdb->prologue() && app_.disc()) {
            try {
                const sim::Program program = sim::Program::load(*app_.disc());
                sim::Equipment eq;
                if (setup_.player_equipment) eq = *setup_.player_equipment;
                else if (!sim::stock_car(*sdb, program, setup_.car, eq)) eq = {};
                gears = sim::quick_tune_gears(*sdb, eq);
            } catch (const std::exception& e) {
                LOG_WARN("Drive: the Quick Tune's gears: %s", e.what());
            }
        }
        w.set("QuickTuneGearMaxSpeed", gears.value), w.set("QuickTuneGearMaxSpeedMin", gears.min), w.set("QuickTuneGearMaxSpeedMax", gears.max);
    }

    // Arcade's race and time trial: the Quick Tune chosen on their menus, onto the player's car as the run starts (0x111DC0,
    // 0x113248, after the aids: player_choice), when the page's OK set IsQuickTuned; then cleared. The car keeps it for the
    // sequence's next runs; the other cars are not touched.
    void apply_quick_tune() {
        if (!menus_ || (sequence_ != "single_race" && sequence_ != "time_trial")) return;
        db::SpecDb* sdb = app_.db();
        menu::QuickWork& w = menu::quick_work(menus_->game());
        if (!sdb || sdb->prologue() || !app_.disc() || w.get("IsQuickTuned") == 0) return;
        w.set("IsQuickTuned", 0);
        try {
            const sim::Program program = sim::Program::load(*app_.disc());
            sim::Equipment eq;
            if (setup_.player_equipment) eq = *setup_.player_equipment;
            else if (!sim::stock_car(*sdb, program, setup_.car, eq)) return;
            sim::QuickTune t;
            t.power_level = w.get("QuickTunePowerLevel"), t.weight_level = w.get("QuickTuneWeightLevel");
            t.front_tire = w.get("QuickTuneFrontTireType"), t.rear_tire = w.get("QuickTuneRearTireType");
            t.gear_top_speed = w.get("QuickTuneGearMaxSpeed");
            gt3r::Vfs* vfs = app_.vfs();
            sim::apply_quick_tune(*sdb, program, [vfs](const std::string& path) { return vfs->read(path); }, eq, t, setup_.course_kind);
            setup_.player_equipment = eq;
            race_->set_player_equipment(eq);
            LOG_INFO("Drive: the Quick Tune: power %d%%, weight %d%%, tire kinds %d / %d, gearbox slider %d", int(eq.b(sim::Equipment::PowerPct)),
                     int(eq.b(sim::Equipment::WeightPct)), int(sim::tire_kind(*sdb, eq, 0)), int(sim::tire_kind(*sdb, eq, 1)), int(eq.b(sim::Equipment::GearSlider)));
        } catch (const std::exception& e) {
            LOG_WARN("Drive: the Quick Tune: %s", e.what());
        }
    }

    // The race stays loaded behind the pre-race page. Options can change both the game's settings and the app's
    // custom cameras and steering wheel settings before the next run.
    void options_back() {
        if (setup_.spec_ii && app_.disc()) {
            setup_.monitor = race::MonitorLens::from_options(sim::Program::load(*app_.disc()), menus_->game().monitor_params);
            if (race_) race_->set_monitor(setup_.monitor);
        }
        setup_.options = menus_->game().options;
        menu::GameSettings next = menu::settings_from(setup_.options);
        // Only changed options replace choices already made for this race, including Quick Tune and a custom lap count.
        if ((sequence_ == "single_race" || sequence_ == "time_trial") && !menus_->is_prologue()) {
            menu::QuickWork& w = menu::quick_work(menus_->game());
            if (next.automatic != settings_.automatic) w.set("QuickTuneTransmission", next.automatic ? 0 : 1);
            if (next.asm_on != settings_.asm_on || next.tcs_on != settings_.tcs_on)
                w.set("QuickTuneDrivingAssist", next.asm_on ? 2 : next.tcs_on ? 1 : 0);
            if (sequence_ == "single_race") {
                if (next.laps != settings_.laps && setup_.laps > 0) {
                    setup_.laps = menu::laps_without_request(menus_->game(), sequence_, false, 0);
                    w.set("Laps", setup_.laps);
                }
                if (next.penalty != settings_.penalty || next.tire_damage != settings_.tire_damage) apply_arcade_options(setup_);
            }
        }
        settings_ = std::move(next);
        pictures_from_options(setup_.options);
        wheel_ = input::WheelSettings::load(app_.config());
        if (race_) {
            race_->load_custom_cameras(app_.config());
            race_->set_sound_options(setup_.options);
        }
        if (hud_ && !setup_.options.empty()) hud_->set_mph(std::string(settings_.velocity.name).find("mph") != std::string::npos);
    }

    // Back from the car's settings on the race's menus: the garage car's sheet in use, as the settings left it, is the
    // player's car from the next run on (its gears, parts and settings). Only here: the runs' own changes to the car
    // (Arcade's Quick Tune, Prologue's grip tires) stay for the sequence's next runs.
    void settings_back() {
        car_settings_ = false;
        const int slot = menus_->game().race.garage_slot;
        const std::optional<sim::Equipment> eq = menu::race_equipment(menus_->game(), slot);
        if (!eq || !race_ || (setup_.player_equipment && eq->bytes == setup_.player_equipment->bytes)) return;
        race_->set_player_equipment(*eq);
        setup_.player_equipment = eq;
        LOG_INFO("Drive: the player's car's settings changed on the race's menus (garage place %d)", slot);
    }

    bool last_championship_race() const {
        if (!menus_ || sequence_ != "championship") return false;
        const auto& series = menus_->game().series;
        return series.race_count > 0 && series.races_run + 1 >= series.race_count;
    }

    // A run of the race: driven (mode 0), watched (1, B-spec) or a demonstration (watched, no result).
    // `shown`: the time trial's and free run's Demonstration (Race::begin_demonstration).
    void start_run(bool watched, bool demo = false, bool shown = false) {
        quick_ = false;
        leaving_ = false; // (an Exit of an earlier run on this screen: this run may be suspended again)
        if (!rebuild_resumed(app_)) return app_.pop();
        spectator_ = watched;
        demo_ = demo;
        reported_ = false;
        replay_picture_.clear();
        if (menus_ && !sequence_.empty()) race_->set_bspec_book(menus_->game().race.bspec_book, menus_->game().race.bspec_course_marks);
        if (menus_ && !sequence_.empty()) race_->set_player_condition(menu::race_condition(menus_->game(), menus_->game().race.garage_slot));
        race_->set_last_race(last_championship_race());
        if (setup_.spec_ii && menus_) setup_.spec_ii->laps = menus_->game().spec_ii.laps;
        race_->set_run_options(run_laps(), setup_, run_tire_wear_, run_fuel_usage_);
        race_->set_player(player_choice());
        if (menus_) {
            race_->set_ghost_option(settings_.ghost);
            race_->set_narration_option(settings_.narration);
            race_->set_sound_options(setup_.options);
        }
        if (shown) race_->begin_demonstration();
        else race_->begin_run(watched);
        clock_ = 0;
    }

    // What the player chose for his car, as the race's sequence takes it (0x10F770 for every sequence; 0x111DC0 / 0x113248 the
    // arcade's race and time trial from their menus; 0x10F848, 0x10F880 the others from the options).
    // `asked`: before the race's menus (their work not made yet): as the request has them.
    RaceWorld::PlayerChoice player_choice(bool asked = false) {
        if (!menus_) return setup_.player;
        RaceWorld::PlayerChoice c;
        const menu::GameSettings s = menu::settings_of(menus_->game());
        controllers_ = s.controllers; // (the Key Configuration, the vibration, the wheel's forces: the options' now)
        if (sequence_ == "single_race" && app_.db() && app_.db()->prologue()) {
            // Prologue's arcade, its settings popup's (0x10A360 with 0x402348): the stability control by the driving assist, the
            // traction control by the option word Status + 0x2F560 (the options' +0x50): 1 from their constructor (0x3FFA50)
            // and no other store to it found, so on.
            const menu::RaceRequest& q = menus_->game().race;
            c.automatic = q.manual == 0, c.asm_on = q.assist_type != 0, c.tcs_on = true;
        } else if (asked && (sequence_ == "single_race" || sequence_ == "time_trial")) {
            const menu::RaceRequest& q = menus_->game().race;
            c.automatic = q.manual == 0, c.asm_on = q.assist_asm != 0, c.tcs_on = q.assist_asm != 0 || q.assist_tcs != 0;
        } else if (sequence_ == "single_race" || sequence_ == "time_trial") {
            const menu::QuickWork& w = menu::quick_work(menus_->game());
            c.automatic = w.get("QuickTuneTransmission") == 0;
            const int assist = w.get("QuickTuneDrivingAssist"); // (0x110B90)
            c.asm_on = assist == 2, c.tcs_on = assist == 1 || assist == 2;
        } else {
            c.automatic = app_.db() && app_.db()->prologue() && is_license(sequence_) ? !s.license_manual : s.automatic;
        }
        // Honor the launch's choices when restoring a run. After that, only GT4R_RACE can force mt=1, asm=0
        // or tcs=0 over the menus' current choices.
        if (setup_.scripted && (asked || !from_menus_)) {
            c.automatic = c.automatic && setup_.player.automatic;
            c.asm_on = c.asm_on && setup_.player.asm_on;
            c.tcs_on = c.tcs_on && setup_.player.tcs_on;
        }
        c.wheel_lock = s.steering_assist_kind(), c.wheel_aid = s.active_steering;
        const input::DeviceConfig& wheel = s.controllers.port[0].of(input::Device::Cheetah);
        c.wheel_strength = gt3r::s16(std::clamp(input::get_feedback(wheel, input::Device::Cheetah, "POWER"), 0, 2));
        c.wheel_assist = gt3r::s16(input::get_feedback(wheel, input::Device::Cheetah, "POWER_ASSIST"));
        return c;
    }

    // A run's end (0x388CC8: a race's or a B-spec race's, not a replay's): the player's view is the next race's first, the next
    // race of the sequence's and, through the options' view_type, the next race the menus start; ours exactly ([cameras] last_view).
    void keep_player_view() {
        if (!race_ || demo_ || sequence_ == "replay" || sequence_ == "race_view") return;
        const std::optional<int> view = race_->player_view();
        if (!view) return;
        setup_.view = *view;
        if (menus_) menus_->game().options["view_type"] = std::string(race::DriveCamera::option(*view));
        if (const std::string own = std::to_string(*view); app_.config().get("cameras", "last_view").value_or("") != own) {
            app_.config().set("cameras", "last_view", own);
            app_.save_config();
        }
        LOG_INFO("Drive: the player's view %d kept for the next race (view_type %s)", *view, race::DriveCamera::option(*view));
    }

    // The run is over (its results page left and its replay played, or the pause's Exit): its
    // result to Gran Turismo mode, then the sequence's menus.
    void run_over() {
        keep_player_view();
        if (setup_.qualify) return end_qualify(app_);
        // The photo drive's driven run (0x11ABE0, its command 1): its replay at once, with the photo pause; then its menus.
        if (sequence_ == "photo_drive" && !spectator_ && !demo_ && !photo_drive_replayed_ && race_->has_run()) {
            report_result();
            photo_drive_replayed_ = true;
            quick_ = false;
            race_->start_replay();
            return;
        }
        photo_drive_replayed_ = false;
        int can = spectator_ ? 2 : 1;
        // A license test's page after a demonstration has no Replay (0x11CED8: canReplay 0; ✔ 34-b3-demo, the Replay icon a
        // run added is gone after the demo), nor after a run that ended before 2 s on the race clock (0x11CE3C: 0x358440,
        // cond + 0xF898 / 3, under 2,001 ms). Both then load the test's settings again (0x1100D0: the test's demonstration file,
        // replay/license/<label>, its entry's transmission and aids, +0x1A0 .. +0x1A4, into the race information and its
        // equipment into the player's entry, the race's virtual 0x4D8), as the sequence did at its start: here the
        // demonstration's entries leave the race (end_demo) and every START takes the test's car (its pool's, the same
        // equipment as the demonstration's entry: replay.md) and the player's choices anew (0x10F880), so a short run leaves
        // nothing to undo.
        if (sequence_ == "license" && (demo_ || race::clock_ms(race_->flow().clock()) < 2001)) {
            can = 0;
            if (demo_) race_->end_demo();
        }
        // (The time trial's and free run's Demonstration: its run is not offered as the page's replay; ❓ not read.)
        if (demo_ && (sequence_ == "time_trial" || sequence_ == "freerun")) can = 0;
        report_result();
        if (session_kind() && !demo_) return enter_quick(can, false);
        enter_quick(can);
    }

    // The run's result as the sequence's result routine gives it (Runtime::race_finished; the
    // event's 0x114498, the license's 0x1105A8, the mission's 0x11C328, a course run's 0x115A90),
    // and the page's rows after the run (0x114390: in finishing order, the times, the player's
    // place).
    void report_result() {
        if (reported_ || demo_ || !menus_ || !race_->has_run()) return;
        reported_ = true;
        if (race_->flow().player_finished()) end_suspended_run(app_, race_->run_id_u64());
        const race::RaceFlow& flow = race_->flow();
        const menu::RaceRequest& q = menus_->game().race;
        menu::QuickWork& w = menu::quick_work(menus_->game());
        menu::RaceResult r;
        r.race = q.race;
        r.watched = spectator_;
        r.course = q.course.empty() ? setup_.course : q.course;
        r.garage_slot = q.garage_slot;
        r.finished = flow.player_finished();
        r.place = std::max(0, flow.place(0) - 1);
        r.time_ms = r.finished ? u32(flow.run_ms(0)) : 0;
        r.distance_m = race_->player_distance();
        // The garage car's condition block as the step left it (Gran Turismo 4's step only: it started from the car's).
        if (const sim::Session* ss = race_->world().session(); ss && ss->gt4_rules() && setup_.player_condition && q.garage_slot >= 0) r.condition = ss->condition(0);
        r.bspec_distance_m = race_->bspec_distance();
        if (race_->aspec_race() && !r.watched) r.score = race_->aspec_taken();
        if (is_license(sequence_)) {
            r.kind = menu::RaceResult::Kind::License;
            // ❓ The test's grading: the time against the page's gold, silver and bronze times.
            const int level = prize_level();
            r.result = level == 0 ? "gold" : level == 1 ? "silver" : level == 2 ? "bronze" : "failed";
            r.name = entered_name_;
            if (r.finished && level <= 2) race_->ghost_run_graded(s64(r.time_ms));
        } else if (sequence_ == "mission") {
            r.kind = menu::RaceResult::Kind::Mission;
        } else if (sequence_ == "championship") {
            // A championship's race: the series' label and the race of it run now.
            r.kind = menu::RaceResult::Kind::Championship;
            r.series = q.race, r.race = championship_race();
        } else if (sequence_ == "solo_event") {
            r.kind = menu::RaceResult::Kind::Event;
        } else {
            r.kind = menu::RaceResult::Kind::Course;
            r.course_kind = sequence_ == "freerun" ? 1 : sequence_ == "practice" ? 3 : sequence_ == "photo_drive" ? 4 : sequence_ == "machinetest" ? 6 : 7;
            if (const s64 best = flow.car(0).best_lap_ms; best > 0) r.time_ms = u32(best);
        }
        if (const s64 best = flow.car(0).best_lap_ms; best > 0) r.best_lap_ms = u32(best);
        if (!race_->world().session_entries().empty()) r.equipment = race_->world().session_entries()[0].equipment;
        if (setup_.machine_test == 3 && r.finished) r.max_speed = race_->machine_speed().host(); // (the top speed test's, car +0x6CC)
        // A race the B-spec driver drove in: his record back for the book (0x468860), the car's class.
        if (const std::optional<std::array<u8, 0x40>> rec = race_->bspec_record()) {
            r.bspec_record = rec, r.bspec_class = race_->bspec_class(), r.bspec_course = setup_.bspec_course_known;
            r.bspec_start = race_->world_setup().bspec_book, r.bspec_start_marks = race_->world_setup().bspec_course_marks;
        }
        // Every car in finishing order.
        for (const race::RaceFlow::ResultRow& row : flow.results()) {
            menu::RaceResult::Finisher f;
            f.entry = int(row.car); // the car's number is its entry's (0 the player)
            f.car = race_->entry(row.car).label, f.paint = int(race_->entry(row.car).paint);
            f.finished = row.finished;
            if (row.finished) f.time_ms = u32(row.total_ms);
            r.order.push_back(std::move(f));
        }
        menu::map_result_entries(r, race_->entrants());
        try {
            const s64 prize = menus_->race_finished(r); // (the single race keeps its course's best A-spec score: 0x111E98)
            if (sequence_ == "license" && r.result != "failed" && !setup_.is_quick_race) menu::autosave_license(*menus_);
            if (session_kind()) w.set("prize", s32(std::clamp<s64>(prize, 0, 0x7FFFFFFF)));
            if (achievement_run_.count && r.finished && app_.achievements.active()) {
                race::gt4_payout(*app_.achievements.memory(), menus_->game(), prize,
                                 sequence_ == "championship" ? w.get("GrandPrize") : 0);
                app_.achievements.frame();
            }
        } catch (const std::exception& e) {
            LOG_WARN("Race result: %s", e.what());
        }
        // (The time trial's and the free run's BestTime: the result routine's, with the course ranking's insert.)
        // A machine test the car finished (0x115A90, its +0x5B6): the top speed test keeps the most of BestMaxSpeed and its top
        // speed as trunc((v x 60 x 60 + 5) / 10) (car +0x6CC, m/s: km/h x 100), the others the least of BestTime and the run's
        // time (0x35E3F0).
        if (sequence_ == "machinetest" && setup_.machine_test == 3) {
            if (r.finished) {
                using gt3r::ee::F;
                const F sixty = F::raw(0x42700000);
                const s32 v = s32(gt3r::ee::to_int((((race_->machine_speed() * sixty) * sixty + F::raw(0x40A00000)) / F::raw(0x41200000)).bits));
                if (v > w.get("BestMaxSpeed")) w.set("BestMaxSpeed", v);
            }
        } else if (sequence_ == "machinetest" || is_license(sequence_) || (menus_->is_prologue() && (sequence_ == "time_trial" || sequence_ == "freerun"))) {
            // (A license test's best is its run's time when it passed; the others' their best lap.)
            const s64 best = is_license(sequence_) ? (r.finished && r.result != "failed" ? s64(r.time_ms) : -1) : flow.car(0).best_lap_ms;
            s32 have = w.get("BestTime");
            // (A license page's Best: 0'00.000 before any run, then the visit's best passed time, its dashes until there is one:
            // the sequence 0x11CB38 keeps it from 0x157529FF and posts it after each run, 0x1105A8 taking a graded run's time.)
            if (is_license(sequence_) && have == 0) w.set("BestTime", have = menu::QuickWork::kNoTime);
            if (best > 0 && (have <= 0 || have == menu::QuickWork::kNoTime || best < have)) w.set("BestTime", s32(best));
        }
        // A mission's sequence (0x11BB60) counts its session over only when the player's car finished (its +0x5B6): then
        // the result routine 0x11C328 and the rows; a run left by the pause's Exit (end code 2), timed out or not finished
        // records the attempt (0x11C2E0) and goes back to the mission's page with Replay and Save (canReplay).
        // (✔ The original's mission 1 exited: its page again with the two icons added, reference 21-gtmode-deep.)
        if (session_kind() && !(sequence_ == "mission" && !r.finished)) {
            w.set("IsSessionFinished", 1); // (the page's rows: race_finished's)
        }
    }

    // The guide page's picture of the buttons is not drawn (✔ the original's; ❓ why its face is not).
    void hide_guide_buttons() {
        const std::function<void(const std::shared_ptr<menu::LiveWidget>&)> hide = [&](const std::shared_ptr<menu::LiveWidget>& w) {
            if (!w) return;
            if (w->is("ImageFace") && w->name == "ButtonTex") w->set_property("visible", script::Value::integer(0));
            for (const std::shared_ptr<menu::LiveWidget>& c : w->children) hide(c);
        };
        for (const std::shared_ptr<menu::LiveWidget>& page : menus_->open_pages()) hide(page);
    }

    // The guide film's page told its scene is over: its script's end (COMMAND_CONTINUE).
    void end_guide() {
        const std::function<bool(const std::shared_ptr<menu::LiveWidget>&)> tell = [&](const std::shared_ptr<menu::LiveWidget>& w) {
            if (!w) return false;
            if (w->is("SceneViewFace")) {
                auto e = std::make_shared<menu::Object>("MScriptEvent");
                e->set("module", menu::widget_value(w->self()));
                e->set("function", script::Value::string("onSceneViewFinish"));
                menus_->push_event(menu::object_value(e));
                return true;
            }
            for (const std::shared_ptr<menu::LiveWidget>& c : w->children)
                if (tell(c)) return true;
            return false;
        };
        for (const std::shared_ptr<menu::LiveWidget>& page : menus_->open_pages())
            if (tell(page)) {
                guide_told_ = true;
                return;
            }
    }

    // The race's menus run at the program's 60 pictures a second, whatever the display's rate. The pad as the pages read it
    // (the Analyzer's sticks) is given with each step: what went down in a frame without one counts in the next.
    void step_menus(App& app, double dt) {
        menus_time_ += dt;
        const menu::Runtime::Pad pad = menu_runtime_pad(app.menu_pad());
        for (int steps = take_sixtieths(menus_time_); steps > 0 && !menus_->finished(); --steps) menus_->set_pad(pad), menus_->update();
    }

    void update_quick(App& app, const MenuInput& m, double dt) {
        try {
            // The Options (app/options_tiles.h): Screen and Settings ask, OK opens ours over the race.
            options_tiles_.tidy(*menus_);
            send_menu_keys(*menus_, m);
            if (painter_) painter_->pointer(app, *menus_); // (taps and drags on the pages, as on the menus' own screen)
            options_tiles_.take_accept(*menus_);
            step_menus(app, dt);
            options_tiles_.tidy(*menus_); // (drawn as ours after the page's own changes this picture)
            menu::turn_grid_rows(*menus_, grid_time_ += dt);
            if (const OptionsTiles::Tile tile = options_tiles_.take_wanted(); tile == OptionsTiles::Tile::Screen) return app.push(make_settings_screen(app, kDisplayPage));
            else if (tile == OptionsTiles::Tile::Controller) return app.push(make_controls_screen(app, 0, true, ControlsSection::Top, running_game_options(menus_->game())));
        } catch (const std::exception& e) {
            menus_->note(std::string("stopped: ") + e.what());
            return leave_to_menus(app);
        }
        clock_ += dt;
        for (int n = 0; clock_ >= race_->step_length() && n < 4; ++n) clock_ -= race_->step_length(), race_->step({}, true);
        clock_ = std::min(clock_, double(race_->step_length()));
        if (guide_page_ && !guide_told_) hide_guide_buttons();
        // The guide film ends with the recording or on Start (✔ "スタートボタンを押すと終了します").
        if (guide_page_ && !guide_told_ && (race_->guide_done() || m.pressed(PadButton::Start))) end_guide();
        if (!menus_->finished()) return;
        menu::QuickWork& w = menu::quick_work(menus_->game());
        if (option_ && loading_ghost_) {
            loading_ghost_ = false;
            load_best_lap(app, menus_->game().replay_file, [&](const std::string& path, const replay::Demonstration& d) {
                if (!race_->load_ghost(d)) return false;
                LOG_INFO("Drive: the ghost loaded from %s (%d ms)", path.c_str(), d.time_ms);
                return true;
            });
        }
        if (logger_) return logger_back(app, w);
        if (option_) options_back();
        if (option_ && car_settings_) settings_back();
        if (option_) return menus_->game().pending_replay.reset(), enter_quick(w.get("canReplay"), false);
        // The command the scripts chose (the sequences' tables: docs/formats/race_flow.md).
        const std::string command = w.take_command();
        menus_->game().during_quick_menu = false;
        // The pause's picture changes into the options before a project of the menus opens (its Options page shows them, and
        // options_back reads them again on the way back).
        pictures_to_options(menus_->game().options);
        // Quick Tune also writes the transmission and aids to the game's options. These are the values to record
        // if we start now, and the ones to compare with on the way back from Options.
        setup_.options = menus_->game().options;
        settings_ = menu::settings_from(setup_.options);
        const bool session_over = session_kind() && w.get("IsSessionFinished") == 1;
        if ((command == "COMMAND_START" || command == "COMMAND_SPECTATOR") && session_over) {
            // A Gran Turismo mode race already run: the page as before a race, no run.
            enter_quick(0);
        } else if (command == "COMMAND_START" || command == "COMMAND_SPECTATOR") {
            apply_quick_tune();
            start_run(command == "COMMAND_SPECTATOR" || (setup_.scripted && setup_.bspec));
        } else if (command == "COMMAND_CONTINUE" && guide_page_) {
            enter_quick(last_can_replay_, false);
        } else if (command == "COMMAND_DEMONSTRATION" && prologue_hud_ && is_license(sequence_)) {
            enter_quick(last_can_replay_, false, true);
        } else if (command == "COMMAND_DEMONSTRATION" && (sequence_ == "time_trial" || sequence_ == "freerun")) {
            // Japan's time trial and free run pages (0x112A70, 0x1172E8): the player's car and settings (the time trial's quick tune
            // too), run in race mode 4; nothing of the run is kept.
            apply_quick_tune();
            start_run(false, true, true);
        } else if (command == "COMMAND_DEMONSTRATION") {
            // The test's recorded run (the event's label names its file), else the computer drives.
            const std::string code = license_code();
            quick_ = false, spectator_ = false, demo_ = true, reported_ = false, clock_ = 0;
            race_->set_sound_options(menus_->game().options);
            if (!race_->begin_demo(app, code)) start_run(true, true);
        } else if (command == "COMMAND_REPLAY" && race_->has_run()) {
            quick_ = false;
            race_->set_narration_option(menu::settings_of(menus_->game()).narration);
            race_->set_sound_options(menus_->game().options);
            race_->start_replay();
        } else if ((command == "COMMAND_SAVE_REPLAY" || (prologue_hud_ && command == "COMMAND_SAVE_GHOST")) && race_->has_run()) {
            // Save Replay (Prologue's Save Ghost too): the program's project labomode on its save page (MODE_SAVE_FULL_REPLAY: "Create new file" or over
            // one there, a title typed), here into the data folder's replays; then the menus again.
            pend_replay(app);
            if (menus_->is_prologue()) { // (no labomode there: its memcard project's save page is not run, the file is written at once)
                menus_->game().pending_replay->save("", "");
                menus_->game().pending_replay.reset();
                enter_quick(w.get("canReplay"), !session_over);
            } else {
                option_ = true;
                menus_->game().next_menu_arg = "MODE_SAVE_FULL_REPLAY";
                menus_->start_project("labomode");
            }
        } else if (command == "COMMAND_SAVE_GHOST" && !prologue_hud_ && race_->ghost_available()) {
            // Save Best Lap Replay (0x112B50, 0x11CF78): labomode's save page in MODE_SAVE_BESTLAP_REPLAY with the ghost's lap.
            pend_replay(app, true);
            option_ = true;
            menus_->game().next_menu_arg = "MODE_SAVE_BESTLAP_REPLAY";
            menus_->start_project("labomode");
        } else if (command == "COMMAND_LOAD_GHOST") {
            // Load Best Lap Replay: the program's project labomode on its load page (0x11CF08, 0x10FEE8: next_menu_arg
            // MODE_LOAD_BESTLAP_REPLAY: the best lap replays of this course and car), then the menus again; the replay chosen is the
            // ghost (load_ghost: update_quick on the way back).
            option_ = true, loading_ghost_ = !prologue_hud_;
            menus_->game().replay_file.clear();
            menus_->game().ghost_course = setup_.course, menus_->game().ghost_car = race_->world().setup().entries[0].label;
            menus_->game().next_menu_arg = "MODE_LOAD_BESTLAP_REPLAY";
            menus_->start_project(prologue_hud_ ? "memcard" : "labomode");
        } else if (command == "COMMAND_LOGGER" && !prologue_hud_) {
            // The Analyzer (0x10FEE8): the project logger with the race's two tracks; CanLogger kept to be put back.
            logger_ = true, logger_load_ = -1, logger_can_ = w.get("CanLogger"), logger_loaded_a_ = false;
            open_logger();
        } else if (command == "COMMAND_OPTION" || command == "COMMAND_SETTINGS") {
            // The options, or the car's settings (the project `setting`), then the menus again.
            option_ = true, car_settings_ = command == "COMMAND_SETTINGS";
            menus_->start_project(command == "COMMAND_OPTION" ? "option" : "setting");
        } else if (command == "COMMAND_FREE_QUALIFY" && sequence_ == "championship" && !setup_.qualify) {
            free_qualify(app);
        } else if (command == "COMMAND_NEXT_RACE" && next_race(app)) {
            // The series' or license's next race at once: its menus (0x119428, 0x10FCD0).
        } else if (command == "COMMAND_EXIT" || command == "COMMAND_NOTHING" || command == "COMMAND_RETIRE_CHAMPIONSHIP" || command == "COMMAND_NEXT_RACE" ||
                   command == "COMMAND_RETURN_MENU") {
            if (sequence_ == "championship") {
                // The series kept to go on later (left before its last race), or closed (retired,
                // or run to its end): 0x119BD8.
                menu::GameState& g = menus_->game();
                const bool over = g.series.race_count > 0 && g.series.races_run >= g.series.race_count;
                if (command == "COMMAND_RETIRE_CHAMPIONSHIP" || command == "COMMAND_NEXT_RACE" || over) g.suspend_series(false);
                else if (command == "COMMAND_EXIT") g.suspend_series(true);
            }
            leave_to_menus(app);
        } else {
            enter_quick(w.get("canReplay"), !session_over);
        }
    }

    // ---- The Analyzer (the sequence's side, 0x10FEE8): the project logger; leaving it with a track to load (its
    // load_track 0 or 1) the card's best lap replays (labomode, MODE_LOAD_BESTLAP_REPLAY), CanLogger 1 when one was loaded,
    // and the logger again; leaving it otherwise the race's menus again with CanLogger as it was.
    void open_logger() {
        auto src = std::make_shared<menu::LoggerSource>();
        for (int t = 0; t < 2; ++t) {
            const Race::GhostLap* lap = race_->logger_lap(t);
            menu::LoggerTrackInfo& i = src->info[size_t(t)];
            i.has = lap && lap->seed && !lap->frames.empty();
            i.car = race_->world().car_label(0), i.ms = lap ? lap->ms : -1;
            if (const menu::QuickWork& w = menu::quick_work(menus_->game()); !w.rows.empty() && w.rows[0].power > 0) i.power = w.rows[0].power;
        }
        Race* race = race_.get();
        src->lap = [race](int t) { return race->logger_run(t); };
        src->course_length = race_->lap_length();
        src->course_label = setup_.course;
        std::tie(src->race_mode_label, src->race_mode_subnumber) = race_mode();
        menus_->game().logger = src;
        menus_->start_project("logger");
    }
    // The best lap replay chosen from the card's list (`path`, cleared after), read with the disc's program and given to
    // `take` (path, replay): one that does not read, or that `take` turns down, is logged.
    template <class Take>
    void load_best_lap(App& app, std::string& path, Take take) {
        if (path.empty()) return;
        try {
            const Bytes b = host::read(path).value_or(Bytes{});
            const std::optional<Bytes> body = save::unscramble(b, 0, save::FileKind::Replay);
            std::string why;
            const std::optional<replay::Demonstration> d = body && app.disc() ? replay::Demonstration::parse(*body, sim::Program::load(*app.disc()), &why) : std::nullopt;
            if (!d || !take(path, *d)) LOG_WARN("Drive: the best lap replay %s does not load%s%s", path.c_str(), why.empty() ? "" : ": ", why.c_str());
        } catch (const std::exception& e) {
            LOG_WARN("Drive: the best lap replay %s: %s", path.c_str(), e.what());
        }
        path.clear();
    }
    void logger_back(App& app, menu::QuickWork& w) {
        menu::GameState& g = menus_->game();
        if (logger_load_ >= 0) {
            // Back from the card's list: the file chosen loaded into the track (0x10FFE4 .. 0x110030).
            const int t = logger_load_;
            logger_load_ = -1;
            load_best_lap(app, g.replay_file, [&](const std::string& path, const replay::Demonstration& d) {
                if (!race_->load_logger_track(d, t)) return false;
                w.set("CanLogger", 1);
                if (t == 0) logger_loaded_a_ = true;
                LOG_INFO("Drive: the Analyzer's Track %c loaded from %s (%d ms)", t == 0 ? 'A' : 'B', path.c_str(), d.time_ms);
                return true;
            });
            return open_logger();
        }
        if (g.logger && g.logger->load_track >= 0) {
            logger_load_ = g.logger->load_track;
            g.replay_file.clear();
            g.ghost_course = setup_.course, g.ghost_car = race_->world().setup().entries[0].label; // (the race's course and car's files)
            g.next_menu_arg = "MODE_LOAD_BESTLAP_REPLAY";
            menus_->start_project("labomode");
            return;
        }
        logger_ = false;
        g.logger.reset();
        w.set("CanLogger", logger_can_);
        if (logger_loaded_a_) {
            // (0x10FEE8 after its loop, 0x3EB0D0: the run's replay, best lap and logger gone)
            logger_loaded_a_ = false;
            race_->forget_laps();
            w.set("canSaveGhost", 0), w.set("CanLogger", 0), w.set("canReplay", 0);
        }
        enter_quick(w.get("canReplay"), false);
    }
    bool logger_ = false;  // the Analyzer's pages (or its card list) are up
    int logger_load_ = -1; // the track the card's list loads into
    s32 logger_can_ = 0;   // CanLogger before it
    bool logger_loaded_a_ = false; // a file was loaded into Track A

    // FREE_QUALIFY (0x119310 .. 0x119420): a free practice of the race's field (RaceFreePractice on the race's information,
    // driven in mode 0: no laps, no hold, the pause's Exit ends it), then every car's best lap sorts the grid (0x3EE808) unless
    // the player made no time, the race again behind the menus (mode 4) and the page filled again (0x119918).
    void free_qualify(App& app) {
        qualify_saved_ = {setup_.laps, setup_.start, setup_.start_seconds, setup_.start_given};
        setup_.qualify = true, setup_.laps = 0, setup_.start = race::StartType::None, setup_.start_given = true;
        result_.reset(), result_tried_ = false, reported_ = false;
        start(app, close_race());
        if (!race_) return;
        start_run(false);
    }
    void end_qualify(App& app) {
        std::vector<s64> best;
        for (size_t i = 0; i < race_->flow().car_count(); ++i) best.push_back(race_->flow().car(i).best_lap_ms);
        setup_.qualify = false;
        std::tie(setup_.laps, setup_.start, setup_.start_seconds, setup_.start_given) = qualify_saved_;
        if (!best.empty() && best[0] > 0) {
            setup_.grid_slots = race::qualify_places(best);
            std::string line;
            for (size_t i = 0; i < best.size(); ++i) line += " " + std::to_string(best[i]) + "->" + std::to_string(setup_.grid_slots[i]);
            LOG_INFO("Drive: Free Qualify's grid by best laps (ms -> place):%s", line.c_str());
        }
        result_.reset(), result_tried_ = false, reported_ = false;
        start(app, close_race());
        if (!race_) return;
        enter_quick(0);
    }
    std::tuple<int, race::StartType, int, bool> qualify_saved_{};

    // NEXT_RACE: a championship's next race (0x119428: when the series has one, the race rebuilt on
    // its course with the same entrants, the menus before it) or a license's next test (the license
    // sequence ends with NEXT_RACE and 0x10FCD0 names the next test, run at once). False when there
    // is none: the sequence ends.
    bool next_race(App& app) {
        menu::GameState& g = menus_->game();
        menu::RaceRequest q = g.race;
        LOG_INFO("Drive: NEXT_RACE in the %s sequence after %s", sequence_.c_str(), q.race.c_str());
        // The next race's laps: its own row's. They stay out of the menus' request, whose laps are the scripts' (none in
        // Gran Turismo mode): a later event's race takes its own row's laps, not this race's.
        int laps = 0;
        std::optional<db::RaceEvent> next_event;
        if (sequence_ == "championship") {
            if (g.series.race_count <= 0 || g.series.races_run >= g.series.race_count) return false;
            // The series' next race (the series' label with the race's number): its course and laps.
            db::SpecDb* sdb = app.db();
            if (!sdb) return false;
            gt3r::Vfs* vfs = app.vfs();
            const db::RaceEvents events(*sdb, [vfs](const std::string& path) { return vfs->read(path); });
            next_event = events.event(championship_race());
            if (!next_event || next_event->course.empty()) return false;
            q.course = next_event->course;
            laps = next_event->laps;
        } else if (sequence_ == "license") {
            if (!menu::next_license_request(*menus_, q)) {
                LOG_WARN("Drive: no test after %s: the sequence ends", q.race.c_str());
                return false;
            }
            if (q.course.empty() || q.car.empty()) {
                LOG_WARN("Drive: the next test %s has no %s: the sequence ends", q.race.c_str(), q.course.empty() ? "course" : "car");
                return false;
            }
            laps = std::exchange(q.laps, g.race.laps); // (a Prologue test's are its row's: menu::complete_race_request)
            // The test's own run loop ends here (0x11CB38 puts its day, 0x110800); the next test's starts afresh (its best,
            // its day).
            g.end_race_sequence();
            g.race_session = {};
            g.race_session.sequence = sequence_, g.race_session.license_open = true;
            menu::start_quick_work(*menus_, q);
        } else {
            return false;
        }
        g.race = q;
        g.race.sequence.clear(); // (the next test's "license" is this sequence's, not a later race's)
        // The race again on the new course: a championship's with the same entrants, a test with its own car and field.
        report();
        setup_.course = q.course, setup_.race = q.race;
        if (laps > 0) setup_.laps = db::event_laps(laps);
        if (sequence_ == "license") {
            setup_.car = q.car, setup_.paint = u32(std::max(0, q.paint)), setup_.player_equipment.reset(), setup_.player_condition.reset(), test_car(app, setup_, q);
            // The next test's own field, not the last test's: a pace car test's cars from its pool, else the player's car alone.
            setup_.opponents.clear(), setup_.opponent_equipment.clear(), setup_.paints.clear(), setup_.grid_slots.clear();
            setup_.cars = 1;
            int grid = 0;
            if (test_with_cars(app, setup_, grid)) {
                if (grid > 1) setup_.cars = grid;
                draw_grid(app, setup_, q);
            }
        }
        if (sequence_ == "championship") { // the start places from the second race on (0x3EE9F8); the entries keep their numbers
            setup_.grid_slots = g.series.races_run >= 1 ? menu::championship_grid_places(*menus_, grid_entries()) : std::vector<int>{};
            setup_.event_row = next_event->bytes;
            setup_.pace = sim::ai::pace_for(*next_event);
        }
        if (!app.vfs()->exists("crs/" + setup_.course) && setup_.course.rfind("r_", 0) == 0) setup_.course = setup_.course.substr(2);
        apply_course_start(app, setup_, true);
        if (sequence_ == "championship") apply_start_override(app, setup_, championship_race());
        result_.reset(), result_tried_ = false, reported_ = false;
        hud_.reset(), race_.reset();
        start(app);
        if (!race_) {
            LOG_WARN("Drive: the next race %s did not start (%s): the sequence ends", q.race.c_str(), error_.c_str());
            return false;
        }
        LOG_INFO("Drive: on to the next race, %s", q.race.c_str());
        enter_quick(0);
        return true;
    }

    // The music's caption for a replay: the playing piece's title and artist from the streamed
    // music's index (bgm/<region>/ads.inf).
    void music_caption(App& app) {
        caption_title_.clear(), caption_artist_.clear();
        audio::RaceSound* sound = race_->sound();
        audio::AppSound* app_sound = app.sound();
        caption_for_ = sound ? sound->report().music : std::string();
        if (caption_for_.empty()) caption_for_ = "-";
        // (one of the player's songs: its tags; nothing playing yet, a recorded race's piece chosen for its start, a replay's
        // after a standing start: the run's first)
        const audio::RaceSong song = !sound ? audio::RaceSong{} : sound->now_playing().valid() ? sound->now_playing() : sound->first_song();
        if (song.yours() || (song.valid() && !sound->now_playing().valid())) {
            sound->song_info(song, caption_title_, caption_artist_);
            return;
        }
        if (!sound || !app_sound) return;
        const std::string& file = sound->report().music;
        const std::string base = file.substr(file.find_last_of("/\\") + 1);
        for (const auto& group : app_sound->library().streams().groups)
            for (const sound::MusicRecord& r : group)
                if (!base.empty() && (r.file == base || r.file + ".ads" == base || base.rfind(r.file, 0) == 0)) {
                    caption_title_ = r.title, caption_artist_ = r.artist;
                    return;
                }
    }

    // The race's mode by the program's names (0x6A0020) and its number (the license tests' and missions'), as a replay
    // file and the Analyzer's page name it.
    std::pair<std::string, int> race_mode() const {
        const menu::RaceRequest& q = menus_->game().race;
        std::pair<std::string, int> m{"NOTHING", -1};
        static const std::pair<const char*, const char*> kModes[] = {
            {"single_race", "ARCADE_SINGLE_RACE"}, {"time_trial", "ARCADE_TIME_TRIAL"},    {"solo_event", "GTMODE_EVENT_RACE"}, {"championship", "GTMODE_CHAMPIONSHIP"},
            {"freerun", "GTMODE_FREE_RUN"},        {"practice", "GTMODE_FREE_PRACTICE"}, {"mission", "GTMODE_LICENSE_MISSION"},
            {"photo_drive", "GTMODE_EVENT_RACE"}, // (the race's +0xD68 13: ✔ a photo of the original's photo drive)
        };
        for (const auto& [sequence, mode] : kModes)
            if (sequence_ == sequence) m.first = mode;
        if (sequence_ == "machinetest") // ("mt400_testcourse")
            m.first = q.race.find("mt1000") != q.race.npos ? "GTMODE_MACHINE_TEST_0_1000" : q.race.find("mtmax") != q.race.npos ? "GTMODE_MACHINE_TEST_MAX_SPEED" : "GTMODE_MACHINE_TEST_0_400";
        const std::string label = q.race.size() > 7 ? q.race.substr(q.race.size() - 7) : q.race; // "l0b0001"
        if (is_license(sequence_)) {
            static const std::pair<const char*, const char*> kTests[] = {{"l0b", "GTMODE_LICENSE_B"},   {"l0a", "GTMODE_LICENSE_A"}, {"lib", "GTMODE_LICENSE_IB"},
                                                                        {"lia", "GTMODE_LICENSE_IA"}, {"l0s", "GTMODE_LICENSE_S"}, {"l0c", "GTMODE_LICENSE_COFFEE_BREAK"}};
            m.first = "GTMODE_LICENSE";
            for (const auto& [prefix, mode] : kTests)
                if (label.rfind(prefix, 0) == 0) m.first = mode;
        }
        if ((is_license(sequence_) || sequence_ == "mission") && label.size() == 7) m.second = std::atoi(label.c_str() + 3);
        return m;
    }

    // The run for the menus' save page (menu::GameState::pending_replay; the modes by the program's names, 0x6A0020; ❓ the
    // number given for the license tests and missions alone).
    void pend_replay(App& app, bool best_lap = false) {
        const menu::RaceRequest& q = menus_->game().race;
        auto pending = std::make_shared<menu::GameState::PendingReplay>();
        auto file = std::make_shared<race::ReplayFile>(race_->replay_file(sequence_, q.race));
        std::tie(pending->mode, pending->submode) = race_mode();
        pending->course = file->course, pending->car = file->cars.empty() ? std::string() : file->cars[0].label;
        if (race_->flow().player_finished()) pending->time_ms = u32(race_->flow().run_ms(0));
        if (best_lap && race_->ghost_best()) pending->time_ms = u32(race_->ghost_best()->ms), pending->best_lap = true;
        pending->bspec = spectator_, pending->picture = replay_picture_;
        file->mode = pending->mode, file->submode = pending->submode, file->time_ms = pending->time_ms, file->bspec = pending->bspec, file->picture = replay_picture_;
        pending->kb = int((file->encode().size() + 1023) / 1024);
        pending->save = [this, &app, file](const std::string& title, const std::string& path) {
            file->title = title;
            return write_replay(app, *file, path);
        };
        if (best_lap) {
            // Save Best Lap Replay: the program's GhostData in a card's folder (save/best_lap_card.h), beside the game's save.
            const Bytes data = race_->ghost_recording();
            pending->kb = int((save::scrambled_size(data.size()) + 0x100 + 1023) / 1024) + 2;
            save::ReplayParticulars p;
            size_t course_row = 0x1FF; // the program's missing row (-1) in nine bits
            if (db::SpecDb* sdb = app.db()) {
                const db::Labels *cars = sdb->labels("GENERIC_CAR"), *courses = sdb->labels("COURSE");
                if (const std::optional<u32> id = cars ? cars->id(pending->car) : std::nullopt) p.car = u64(cars->table_id) << 32 | *id;
                if (const std::optional<u32> id = courses ? courses->id(pending->course) : std::nullopt) {
                    p.course = u64(courses->table_id) << 32 | *id;
                    const db::Table* table = sdb->table("COURSE");
                    size_t row;
                    if (table && table->rows(*id, row)) course_row = row;
                }
            }
            p.car_name = race_->world().car_short_name(0);
            p.course_label = pending->course, p.time_ms = pending->time_ms, p.submode = pending->submode, p.license = is_license(sequence_);
            for (size_t m = 0; m < std::size(save::kReplayModes); ++m)
                if (pending->mode == save::kReplayModes[m]) p.mode = int(m);
            pending->save = [&app, data, p, course_row, picture = replay_picture_, this](const std::string& title, const std::string& path) {
                save::ReplayParticulars q = p;
                q.title = title;
                const std::string card = menus_->data_dir().empty() ? std::string() : menus_->data_dir() + "/memorycard";
                const std::string product = menus_->config().product.empty() ? std::string("BASCUS-97328") : menus_->config().product;
                gt3r::Vfs* vfs = app.vfs();
                const save::GameSave::Reader disc = [vfs](const std::string& path) { return vfs->read(path); };
                std::string folder;
                const std::string over = path.empty() ? std::string() : std::filesystem::path(path).filename().string();
                const save::Result r = save::write_best_lap(card, product, disc, data, q, course_row, picture, "Best lap replay", over, &folder);
                LOG_INFO("Drive: the best lap replay saved to %s/%s: %s (%zu bytes)", card.c_str(), folder.c_str(), save::result_name(r), data.size());
                return r == save::Result::Ok;
            };
        }
        menus_->game().pending_replay = pending;
    }

    // The last run as a file of the data folder's `replays` (the Drive screen plays one with
    // GT4R_RACE="replay_file=<path>").
    void save_replay(App& app) {
        const menu::RaceRequest* q = menus_ ? &menus_->game().race : nullptr;
        write_replay(app, race_->replay_file(sequence_, q ? q->race : std::string()), {});
    }
    bool write_replay(App& app, const race::ReplayFile& file, const std::string& over) {
        const std::string folder = app.games_dir() + "replays";
        host::make_dirs(folder);
        char stamp[32];
        const std::time_t now = std::time(nullptr);
        std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&now));
        const std::string path = over.empty() ? folder + "/" + setup_.course + "-" + stamp + ".gt4rrep" : over;
        const Bytes b = file.encode();
        if (host::write(path, b)) {
            LOG_INFO("Drive: the replay saved to %s (%zu bytes)", path.c_str(), b.size());
            return true;
        }
        LOG_WARN("Drive: cannot write %s", path.c_str());
        return false;
    }

    // A saved replay's race as it was run: its sequence and event, its start, its event's rules (its time limit, a machine test's
    // goal, a license test's times).
    void take_saved_race(App& app, const race::ReplayFile& f) {
        const WorldRecord& r = *setup_.world_record;
        const WorldEntry me = !r.overrides.empty() && r.overrides[0] ? *r.overrides[0] : r.setup.entries.empty() ? WorldEntry{} : r.setup.entries[0];
        saved_start_ = race::replay_start(r.log, r.setup.conductor, me.start_speed, me.start_kind, r.setup.rate.hz);
        setup_.sequence = f.sequence, setup_.race = f.race, setup_.event_row = r.setup.event_row;
        setup_.start = saved_start_.type, setup_.start_seconds = saved_start_.seconds, setup_.start_given = true, setup_.course_start = false;
        setup_.start_speed = me.start_speed, setup_.start_kind = me.start_kind;
        setup_.qualify = f.sequence == "championship" && (me.start_kind == 6 || me.start_kind == 3); // (its Free Qualify: a pit start, a run-up without pits)
        if (f.sequence == "photo_drive" && saved_start_.type == race::StartType::Rolling) {
            // (the photo drive's moving start is the row's own, on the single player's conductor)
            setup_.start = saved_start_.type = race::StartType::Moving;
            setup_.row_start_kmh = int(std::lround(me.start_speed * 3.6f)), setup_.row_start_m = int(std::lround(me.start_distance));
        }
        setup_.test_starts.clear();
        if (app.db() && app.db()->prologue() && is_license(f.sequence) && saved_start_.type == race::StartType::Rolling)
            for (const WorldEntry& e : r.setup.entries) setup_.test_starts.push_back({e.start_speed * 3.6f, e.start_distance});
        saved_mode_ = {f.mode, f.submode}, saved_ms_ = f.time_ms;
    }

    // The race sequence is over: the menus go on where the scripts said (their next project), as
    // after the program's sequence routine (last_sequence = the race's, next_sequence = menu).
    void leave_to_menus(App& app) {
        quick_ = false;
        if (menus_) {
            menu::GameState& g = menus_->game();
            if (setup_.playlist) playlist_to(*setup_.playlist, g.bgm_playlist);
            pictures_to_options(g.options);
            keep_player_view();
            g.during_quick_menu = false;
            g.next_sequence.clear();
            g.last_sequence = sequence_;
            // The Replay Theater's play list: its next replay, unless the player ended this one (menu::play_list_next).
            if (sequence_ == "replay") menu::play_list_next(*menus_, false, replay_quit_ || !saved_replay_);
            // A replay the Replay Theater played: the theater again (the load_replay sequence's loop, 0x10CA50), not the
            // major menu project, which there is labomode on its first page, the photo album.
            if (sequence_ == "replay" && g.next_menu_project.empty() && menus_->sequence() == "load_replay")
                menus_->ask_replay_theater();
            if (g.next_menu_project.empty()) g.next_menu_project = g.major_menu_project;
            if (!menus_->finished()) menus_->finish();
        }
        report();
        app.pop();
    }

    // A mod event's race's grid (db::ModRaceRules): the opponents in their pool's order from the front, leaving the player's
    // requested place open; a championship's first race only (the later ones line up by the standings).
    void mod_event_grid(App& app, const menu::RaceRequest& q) {
        db::SpecDb* sdb = app.db();
        if (!sdb || !menus_ || setup_.opponents.empty()) return;
        const std::string code = sequence_ == "championship" ? championship_race() : q.race;
        const db::ModRaceRules* m = sdb->mod_events().rules(code);
        if (!m || (!m->grid && !m->place)) return;
        // grid_for has already chosen the listed opponents in entry order.
        setup_.grid_slots = gt3r::data::mod_event_places(setup_.opponents.size(), m->place);
    }

    // The race's entries as the championship's grid reads them: entry 0 the player's car, then the opponents, each with its
    // race equipment (none: as sold).
    std::vector<std::pair<std::string, std::optional<sim::Equipment>>> grid_entries() const {
        std::vector<std::pair<std::string, std::optional<sim::Equipment>>> entries{{setup_.car, setup_.player_equipment}};
        for (size_t i = 0; i < setup_.opponents.size(); ++i)
            entries.emplace_back(setup_.opponents[i], i < setup_.opponent_equipment.size() ? setup_.opponent_equipment[i] : std::nullopt);
        return entries;
    }

    // A championship's race now: the series' label ("..._0500") with the race's number for its last
    // two digits (the races run + 1).
    std::string championship_race() const {
        const menu::GameState& g = menus_->game();
        return race::championship_race_code(g.race.race, g.series.races_run + 1);
    }

    // The test's title: its class's race word and its number ("%s%d", 0x28FA20 in the 2006 build's program, the word through the
    // race's words): GTMODE_LICENSE_B "License B-" + 1, "Permis B-1" in French (✔ the original's B-1 page in both), from its race
    // code (usl0b0001 or l0b0001: a region's two letters, 'l', '0' or 'i' for the international class, the class letter, the
    // number). (❓ a coffee break's word, GTMODE_LICENSE_COFFEE_BREAK, as the key for class C: not seen.)
    std::string license_title() const {
        const std::string code = setup_.world_record ? setup_.race : menus_ ? menus_->game().race.race : std::string();
        const size_t l = code.size() > 2 && code[2] == 'l' ? 2 : 0;
        const auto word = [this](const std::string& key, const std::string& otherwise) {
            const std::string w = hud_ ? hud_->word(key) : key;
            return w == key ? otherwise : w;
        };
        if (code.size() < l + 7 || code[l] != 'l') return word("GTMODE_LICENSE", "License");
        std::string cls;
        if (code[l + 1] == 'i') cls += 'I';
        cls += char(std::toupper(static_cast<unsigned char>(code[l + 2])));
        const std::string key = "GTMODE_LICENSE_" + (cls == "C" ? std::string("COFFEE_BREAK") : cls);
        return word(key, "License " + cls + "-") + std::to_string(std::atoi(code.c_str() + code.size() - 4));
    }

    // Prologue's license record (prologue_license.cpp) through the menus' script: the test's unit's method with a number.
    int license_call(const char* method, s32 arg) {
        if (!menus_) return -1;
        script::Vm& vm = menus_->vm();
        const script::Value lic = vm.attribute(vm.lookup("game"), "license");
        if (!lic.p) return -1;
        const script::Value code[1] = {script::Value::string(menus_->game().race.race)};
        const script::Value get = vm.attribute(lic, "getUnit");
        const script::Value unit = get.kind == script::Kind::Function ? vm.call(get, code) : script::Value{};
        const script::Value m = unit.p ? vm.attribute(unit, method) : script::Value{};
        if (m.kind != script::Kind::Function) return -1;
        const script::Value a[1] = {script::Value::integer(arg)};
        const script::Value r = vm.call(m, a);
        return r.kind == script::Kind::Int ? int(r.i) : -1;
    }
    std::string license_name() {
        if (!menus_) return {};
        script::Vm& vm = menus_->vm();
        const script::Value lic = vm.attribute(vm.lookup("game"), "license");
        const script::Value m = lic.p ? vm.attribute(lic, "getDefaultName") : script::Value{};
        if (m.kind != script::Kind::Function) return {};
        const script::Value r = vm.call(m, {});
        return r.kind == script::Kind::String ? r.as_string() : std::string();
    }
    void set_license_name(const std::string& name) {
        if (!menus_) return;
        script::Vm& vm = menus_->vm();
        const script::Value lic = vm.attribute(vm.lookup("game"), "license");
        const script::Value m = lic.p ? vm.attribute(lic, "setDefaultName") : script::Value{};
        const script::Value a[1] = {script::Value::string(name)};
        if (m.kind == script::Kind::Function) vm.call(m, a);
    }

    // The race code that names the test's demonstration (the event's label).
    std::string license_code() const { return !menus_ || menus_->game().race.race.empty() ? setup_.race : menus_->game().race.race; }

    // The race display's lap line and its gaps (the leader's lead as the second car crosses after the player's finish, among
    // them) go once the results page's rows are up: they stay over FINISH only, not over the rows.
    void clear_line_under_rows() {
        if (!result_rows_up_ || !results_shown()) return;
        HudState& h = hud_state_;
        h.event.clear(), h.event_opacity = 0, h.event_gap.clear(), h.event_gap_opacity = 0, h.event_gap_car = -1, h.event_gap_lead = false;
    }
    // The license test's results page is up (its live inset of the race).
    bool license_page() const { return is_license(sequence_) && results_shown() && result_; }

    // The test's grade (the movie's PrizeLevel: 0 gold, 1 silver, 2 bronze, 3 failed) by the time against the page's three
    // times; a run that broke the test's rules failed, and Prologue's grade also takes the rules, the place and the mileage.
    int prize_level() const {
        const menu::QuickWork& w = menu::quick_work(menus_->game());
        const race::RaceFlow& f = race_->flow();
        if (!f.player_finished() || race_->license_failed()) return 3;
        const s64 t = f.run_ms(0);
        (void)w;
        const s64 g = test_time(0), sv = test_time(1), b = test_time(2);
        auto known = [](s64 v) { return v > 0; };
        // (Prologue's tests may have no bronze time: any finish is bronze then, as the original's lesson 1; a test of no time
        // at all has no grade)
        if (prologue_hud_) // (0x3C1050)
            return race::prologue::grade({g, sv, b}, t, race_->license_judge().rules(), race_->graded_place(), race_->mileage(), mileage_wanted_);
        if (!known(b) && !known(g) && !known(sv)) return 3; // (ours: a test whose times are not read is not graded)
        // The license's end (0x3F8AB0, a test without other cars): gold, silver, bronze in turn, the first whose time the run
        // is not over; a grade with no time holds the "none" time 0x157529FF, which no run is over, so a coffee break without a
        // bronze time gives bronze to any run through it (✔ the original's display: the bronze line's dashes).
        const s64 times[3] = {g, sv, b};
        for (int k = 0; k < 3; ++k)
            if (!known(times[k]) || t <= times[k]) return k;
        return 3;
    }

    // A saved replay's: the time its file keeps against the test's own times, as prize_level.
    int saved_prize_level() const {
        if (saved_ms_ == 0) return 3;
        for (int k = 0; k < 3; ++k)
            if (targets_[k] <= 0 || s64(saved_ms_) <= targets_[k]) return k;
        return 3;
    }

    // A test's target time k (0 gold, 1 silver, 2 bronze), ms: the page's (MQuickWork goldTime ..),
    // else the event's row; -1 none.
    s64 test_time(int k) const {
        if (menus_) {
            const char* names[3] = {"goldTime", "silverTime", "bronzeTime"};
            const s32 v = menu::quick_work(menus_->game()).get(names[k]);
            if (v > 0 && v != menu::QuickWork::kNoTime) return v;
        }
        return targets_[k];
    }

    // The results page goes up at the player's finish (ResultArcade::vf7).
    bool results_shown() const { return race_ && !race_->replaying() && !race_->demonstrating() && !race_->over() && race_->flow().player_finished(); }

    // The results movie (menu/common/result.strb) with the race's rows: its callbacks answer from the
    // race's results (docs/formats/strobe.md "The results movie").
    // The paths here, the reading on a thread (ResultMovies).
    std::vector<std::string> license_result_paths(App& app) const {
        if (!is_license(sequence_)) return {};
        std::string chosen;
        if (const auto l = setup_.options.find("language"); l != setup_.options.end())
            if (const std::string* code = std::get_if<std::string>(&l->second)) chosen = *code;
        return race::license_results_paths(chosen, app.disc() ? app.disc()->info().language : std::string(), app.db() && app.db()->prologue());
    }
    void read_results_ahead(App& app) {
        results_read_ = std::async(std::launch::async, [vfs = app.vfs(), result = race_movie(app, "result.strb"), license = license_result_paths(app)] {
            return read_result_movies(*vfs, result, license);
        });
    }

    void open_results(App& app) {
        result_tried_ = true, result_exit_ = false, points_phase_ = 0, ranking_shown_.clear(), results_page_ = 0;
        result_first_ = 0, result_page_ = -1, result_turns_ = 0, result_time_ = 0, result_pressed_ = false;
        if (hud_)
            hud_->number_movie([this](const std::string& owner) { // (ours: the rows of a bigger field's other places, R1 .. R6)
                RaceHud::MovieNumber n;
                if (result_first_ > 0 && result_ && owner.size() > 5 && owner[0] == 'R' && owner.compare(owner.size() - 5, 5, ".RANK") == 0) {
                    const int row = result_first_ + std::atoi(owner.c_str() + 1) - 1;
                    // (in a championship's ranking the player's row is the one that shows his car)
                    const int car = points_phase_ >= 2 && size_t(row) < ranking_shown_.size() ? int(ranking_shown_[size_t(row)]) : row;
                    n.number = row + 1, n.lit = car == race_->board().player_row();
                }
                return n;
            });
        trophy_kind_ = -1, inset_shown_ = true;
        entered_name_.clear();
        const bool ahead = results_read_.valid();
        if (ahead) { // (read while the race ran: waited for here only if it is still reading)
            const ResultMovies read = results_read_.get();
            if (!result_movie_) result_movie_ = read.result;
            if (!license_movie_ && read.license) license_movie_ = read.license, prologue_license_ = app.db() && app.db()->prologue();
        }
        if (!result_movie_ && !ahead) {
            try {
                for (const std::string& path : race_movie(app, "result.strb"))
                    if (const std::optional<Bytes> file = app.vfs()->read(path); file && race::StrobeMovie::is_movie(*file)) {
                        result_movie_ = std::make_shared<const race::StrobeMovie>(race::StrobeMovie::parse(*file));
                        break;
                    }
            } catch (const std::exception& e) {
                LOG_WARN("Results: %s", e.what());
            }
        }
        if (is_license(sequence_) && !license_movie_ && !ahead) {
            for (const std::string& path : license_result_paths(app))
                try {
                    if (const std::optional<Bytes> file = app.vfs()->read(path); file && race::StrobeMovie::is_movie(*file)) {
                        license_movie_ = std::make_shared<const race::StrobeMovie>(race::StrobeMovie::parse(*file));
                        prologue_license_ = app.db() && app.db()->prologue();
                        break;
                    }
                } catch (const std::exception& e) {
                    LOG_WARN("License results: %s", e.what());
                }
        }
        if (!result_movie_ && !license_movie_) return;
        auto host = [this, &app](const std::string& name, const std::vector<race::StrobePlayer::Value>& args) {
            using V = race::StrobePlayer::Value;
            std::string n = name;
            for (char& c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
            race::ResultBoard& board = race_->board();
            const int i = args.empty() ? -1 : args[0].to_int(-1) + result_first_; // (a bigger field's six rows shown in turn: turn_results)
            const race::ResultBoard::Row* row = i >= 0 && size_t(i) < board.rows().size() ? &board.rows()[size_t(i)] : nullptr;
            // A championship's points pages (result.strb from frame 31; docs/formats/strobe.md): Drivers Point, each row's
            // points for its place (getPoint("R1") .. "R6": "+10 pt"); past the first race (isStage1) the Point Ranking,
            // the rows in order of the points so far with this race's added ("20 pt" in the time's place).
            if (sequence_ == "championship" && menus_) {
                const menu::GameState& g = menus_->game();
                auto entrant_of = [this](int car) {
                    return car <= 0 ? size_t(0) : size_t(menu::race_entry_number(race_->entrants(), car));
                };
                auto before_of = [&](size_t r) {
                    const size_t e = entrant_of(board.rows()[r].car);
                    return e < g.series.entrants.size() ? g.series.entrants[e].points : 0;
                };
                auto total_of = [&](size_t r) { return before_of(r) + menus_->points_for_place(int(r)); };
                // A points text by the race's words ("%c%d pt": a sign or a space, the number).
                auto point_text = [&](char sign, int n) {
                    std::string f = hud_->word("ChampionShipPointFormat");
                    if (f.find("%d") == std::string::npos) f = "%c%d pt";
                    if (const size_t at = f.find("%c"); at != std::string::npos) f.replace(at, 2, 1, sign);
                    f.replace(f.find("%d"), 2, std::to_string(n));
                    return f;
                };
                // The rows in order of points (0x40C538): the most first, a tie in this race's order; before this race, or
                // with its points.
                auto ranking = [&](bool with_race) {
                    std::vector<size_t> order(board.rows().size());
                    for (size_t r = 0; r < order.size(); ++r) order[r] = r;
                    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
                        return with_race ? total_of(a) > total_of(b) : before_of(a) > before_of(b);
                    });
                    return order;
                };
                if (n == "ISCHAMPIONSHIP") return V::boolean(true);
                // ResultChampionship::vf17 (0x40C940): no entrant brought points into this race.
                if (n == "ISSTAGE1") return V::boolean(std::all_of(g.series.entrants.begin(), g.series.entrants.end(), [](const auto& e) { return e.points == 0; }));
                if (n == "TOPOINTDISP") points_phase_ = 1;
                // (the rows read again for this part, from the first place)
                if (n == "TOPOINTADDPHASE") points_phase_ = 2, result_first_ = 0, board.touch();
                if (n == "TOPOINTRANKINGPHASE") points_phase_ = 3, result_first_ = 0, board.touch();
                if (n == "GETPOINT") {
                    // (a row's point text: "+10 pt" by its place; once the points are added the totals, in the order before
                    // this race)
                    const std::string at = args.empty() ? std::string() : args[0].to_string();
                    const int r = at.size() > 1 && (at[0] == 'R' || at[0] == 'r') ? std::atoi(at.c_str() + 1) - 1 + result_first_ : -1;
                    if (r < 0 || size_t(r) >= board.rows().size()) return V::string({});
                    if (points_phase_ >= 2) return V::string(point_text(' ', total_of(ranking(false)[size_t(r)])));
                    return V::string(point_text('+', menus_->points_for_place(r)));
                }
                // (ours: a bigger field's row read again as Drivers Point comes up shows its points too)
                if (points_phase_ == 1 && row && board.rows().size() > size_t(menu::kGridRows) && n == "CB_GETTIME") return V::string(point_text('+', menus_->points_for_place(i)));
                if (points_phase_ >= 2 && i >= 0 && size_t(i) < board.rows().size()) {
                    const size_t r = ranking(points_phase_ == 3)[size_t(i)];
                    if (n == "CB_GETNAME") {
                        for (size_t k = ranking_shown_.size(); k < board.rows().size(); ++k) ranking_shown_.push_back(k);
                        ranking_shown_[size_t(i)] = r;
                        const int car = board.rows()[r].car;
                        return V::string(car >= 0 ? race_->car_short_name(size_t(car)) : std::string());
                    }
                    if (n == "CB_GETTIME")
                        return V::string(points_phase_ == 3 ? point_text(' ', total_of(r))
                                                            : std::to_string(before_of(r)) + " +" + point_text(' ', menus_->points_for_place(int(r))));
                }
                if (points_phase_ >= 2 && n == "CB_PLAYERRANK") {
                    const std::vector<size_t> order = ranking(points_phase_ == 3);
                    for (size_t k = 0; k < order.size(); ++k)
                        if (int(order[k]) == board.player_row()) return V::number(double(k) - result_first_);
                }
            }
            // (docs/formats/race_flow.md "The results": the program's callbacks over its rows.)
            if (n == "CB_ISVISIBLE") return V::boolean(row != nullptr);
            if (n == "CB_STABLE") return V::boolean(row && board.take_changed(size_t(i)));
            if (n == "CB_PLAYERRANK") return V::number(board.player_row() - result_first_);
            if (n == "CB_GETNAME") return V::string(row && row->car >= 0 ? race_->car_short_name(size_t(row->car)) : std::string());
            if (n == "CB_GETTIME") return V::string(row ? row->time : std::string());
            if (n == "CB_ENABLEEXIT") return V::number(1);
            if (n == "CB_RACEEXIT") result_exit_ = true;
            if (n == "PLAY_SOUND")
                if (audio::AppSound* sound = app.sound()) sound->menu().play(args.empty() ? std::string() : args[0].to_string());
            if (n == "NAVIGATEALL" && result_) result_->navigate(true, true);
            return V::number(0); // isChampionship, isStage1, ...: no
        };
        if (is_license(sequence_) && license_movie_) {
            // The live picture behind the page: a run that ended with a time keeps the race's own view until the staff's
            // cameras take over (✔ the original's pass, 18-round4-gt, and slow finish, 05-gtmode `license_b1_test_run_fail.mp4`:
            // the chase view on); a run failed by the rules has the camera circling the car (license_fail_view).
            if (prologue_license_) race_->tv_view();
            // ResultLicense (0x3E1BF8: result_license.strb): the grade, the time and its gap, the
            // test's title, RETRY / EXIT.
            auto lhost = [this, &app](const std::string& name, const std::vector<race::StrobePlayer::Value>& args) {
                using V = race::StrobePlayer::Value;
                std::string n = name;
                for (char& c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
                const race::RaceFlow& f = race_->flow();
                const s64 t = f.player_finished() ? f.run_ms(0) : f.time_ms();
                if (n == "PRIZELEVEL") return V::number(prize_level());
                if (prologue_license_) {
                    // Prologue's ResultLicense (0x3D95D8): the time as the program writes it (0x409D88: M'SS.mmm), the
                    // run's place in the test's ranking (0x3FE3B0, -1 none: no name entry), the name offered (the
                    // profile's, 0x402428) and the name entered (NameEntry: into the run's record and the profile's).
                    if (n == "GETTIME") return V::string(race::format_lap_time(race_->license_failed() || !f.player_finished() ? -1 : t)); // (the run's dashes when it failed)
                    if (n == "GETRANK") return V::number(f.player_finished() && prize_level() < 3 ? license_call("getRankOf", s32(t)) : -1);
                    if (n == "GETDEFAULTNAME") return V::string(license_name()); // (none before any entry: one letter at a time from A)
                    if (n == "NAMEENTRY" && !args.empty()) {
                        entered_name_ = args[0].to_string();
                        set_license_name(entered_name_);
                        return V::number(1);
                    }
                }
                // The page's time and gap (ResultLicense: 0x3E1C80 for a graded run, 0x3E1EA0 at the run's end otherwise), both
                // written as 0x42E478 writes a time (M'SS.mmm, dashes for none; ❓ its H:MM'SS.mmm past an hour is not kept). A graded run shows its
                // time alone; a timed run without a grade, its time and "+" its gap to the bronze time (✔ the original's B-1:
                // "0'10.832" on a pass, 18-round4-gt; "1'33.366" and "+1'22.066" on a slow run, 05-gtmode
                // `37_license_test_fail_page.png`). A test not driven to its end, or failed by its rules, keeps the page's
                // first words, the dashes and no gap (ResultLicense::vf2 0x3E08D0; a rule failure's end 0x3F8980 posts no time,
                // conductor +0x8C = 0x157529FF).
                const bool timed = f.player_finished() && !race_->license_failed();
                if (n == "GETTIME") return V::string(race::format_lap_time(timed ? t : -1));
                if (n == "GETTIMEDIF") {
                    const s64 bronze = test_time(2);
                    return V::string(timed && prize_level() >= 3 && bronze > 0 ? "+" + race::format_lap_time(t - bronze) : std::string());
                }
                if (n == "GETTITLE") return V::string(license_title());
                if (n == "EXIT_MENU") {
                    result_exit_ = true;
                    license_retry_ = !args.empty() && args[0].to_string() == "retry";
                }
                if (n == "PLAY_SOUND")
                    if (audio::AppSound* sound = app.sound()) sound->menu().play(args.empty() ? std::string() : args[0].to_string());
                if (n == "NAVIGATEALL" && result_) result_->navigate(true, true);
                return V::number(0);
            };
            result_ = std::make_unique<race::StrobePlayer>(license_movie_, lhost);
            result_->navigate(true, true);
            return;
        }
        // The page up (ResultArcade::vf7 0x3DFE20: the movie at its frame 0, 0x4751D0): the root stops there and waits for its
        // sprite 1 (40 frames at the movie's 12 a second, Prologue's 60) to play it on, so the rows come ~3.4 s after the line.
        result_ = std::make_unique<race::StrobePlayer>(result_movie_, host);
        result_->smooth(true); // (its 12 frames a second drawn between)
    }

    void finish_view(App& app) {
        if (menus_ && sequence_ == "race_view") return leave_to_menus(app);
        if (race_->demonstrating()) {
            race_->end_demo();
            race_->end_run(false);
        } else if (race_->replaying()) race_->stop_replay();
        finish_run(app);
    }

    // After the run and its replay: the race's menus, back to the menus that asked for the race, or the
    // same race again.
    void finish_run(App& app) {
        if (race_ && race_->flow().player_finished()) end_suspended_run(app, race_->run_id_u64());
        result_tried_ = false, result_.reset();
        if (menus_ && saved_replay_) return leaving_ = true, leave_to_menus(app);
        if (menus_) return run_over();
        if (from_menus_ || saved_replay_) {
            leaving_ = true;
            report();
            app.pop();
            return;
        }
        race_->begin_run();
    }

    // The results of a field bigger than the movie's six rows (ours): each of the movie's pages (race::kResultPages: a race's one, a
    // championship's times and ranking) shows its places six at a time in turn, 1 to 6, 7 to 12, ... and from the first again, its rows coming in
    // each time as they first did. A press while they come is kept for then, and leaves the page as in the original. `way`: left and
    // right turn the places at once.
    void turn_results(bool press, int way, double dt) {
        constexpr double kFirst = 5.6, kTurn = 5.5; // (seconds from the rows' coming in)
        constexpr double kShort = 3.5;              // (with more than two turns)
        const int cars = int(race_->board().rows().size()), turns = (cars + menu::kGridRows - 1) / menu::kGridRows, frame = result_->frame();
        const auto* const page = std::find_if(std::begin(race::kResultPages), std::end(race::kResultPages), [&](const race::ResultPage& p) { return frame >= p.rows && frame <= p.wait; });
        if (page == std::end(race::kResultPages)) { // (between the pages: the button as the movie takes it)
            if (press) result_->key(0x20);
            return;
        }
        const bool rows_in = frame == page->wait;
        if (page->wait != result_page_) result_page_ = page->wait, result_turns_ = 0, result_time_ = 0, result_pressed_ = false;
        result_time_ += dt;
        if (press && !result_pressed_ && (rows_in || result_turns_ > 0)) result_pressed_ = true, result_time_ = 1;
        if (result_pressed_) { // (once; again if the page is still there a second later)
            if (rows_in && result_time_ >= 1) result_->key(0x20), result_time_ = 0;
            return;
        }
        if (!rows_in && result_turns_ == 0) way = 0; // (the page still opening)
        if (way == 0 && result_time_ < (result_turns_ == 0 ? kFirst : turns > 2 ? kShort : kTurn)) return;
        result_time_ = 0, ++result_turns_;
        result_first_ += way < 0 ? -menu::kGridRows : menu::kGridRows;
        if (result_first_ < 0) result_first_ = (turns - 1) * menu::kGridRows;
        else if (result_first_ >= cars) result_first_ = 0;
        race_->board().touch(); // (the rows asked again)
        result_->go_to(page->rows), result_->play();
    }

    // The results: each car's place, name and time, the player's row marked. (A plain page in place of
    // the game's results movie.)
    void draw_results(Ui& ui) {
        const std::vector<race::RaceFlow::ResultRow> rows = race_->flow().results();
        constexpr size_t per_page = race::kResultsPerPage;
        const auto [begin, end] = race::results_page_range(rows.size(), results_page_, per_page);
        const size_t pages = rows.empty() ? 0 : (rows.size() + per_page - 1) / per_page;
        const float w = 360, row = 16, h = 40 + row * float(end - begin), x = (ui.width() - w) / 2, y = (Ui::kHeight - h) / 2;
        ui.fill(x, y, w, h, Color{0, 0, 0, 170});
        std::string title = hud_ ? hud_->word("RaceResult") : std::string();
        if (title.empty() || title == "RaceResult") title = "Race results";
        ui.text_center(y + 8, title, colors::kText);
        if (pages > 1) ui.text_right(x + w - 12, y + 8, "Page " + std::to_string(results_page_ + 1) + "/" + std::to_string(pages), colors::kDim);
        for (size_t i = begin; i < end; ++i) {
            const race::RaceFlow::ResultRow& r = rows[i];
            const float ry = y + 30 + row * float(i - begin);
            const Color c = r.car == 0 ? colors::kAccent : colors::kText;
            ui.text(x + 12, ry, std::to_string(i + 1), c);
            ui.text(x + 40, ry, Ui::clip(race_->car_name(r.car), 200), c);
            const std::string t = r.finished ? race::format_lap_time(r.total_ms) : std::string("--'--.---");
            ui.text_right(x + w - 12, ry, t, c);
        }
        ui.text_center(y + h + 4, Ui::expand_prompts(end < rows.size() ? "{Cross}: Next page" : "{Cross}: OK"), colors::kDim);
    }

    // Prologue's license tests that start on the move: the player's car from its row, the others' from the test's case.
    void prologue_test_start(App& app) {
        setup_.test_starts.clear();
        mileage_wanted_ = 0;
        if (!app.db() || !app.db()->prologue() || !app.disc() || !is_license(sequence_.empty() ? setup_.sequence : sequence_)) return;
        try {
            const sim::RaceRules r = sim::race_rules(setup_.event_row, sim::Program::load(*app.disc()));
            mileage_wanted_ = r.mileage;
            if (r.start_speed[0] == 0 || r.start_distance[0] >= 0) return;
            for (size_t k = 0; k < r.start_speed.size() && int(k) < setup_.cars; ++k) setup_.test_starts.push_back({float(r.start_speed[k]), float(r.start_distance[k])});
            setup_.start = race::StartType::Rolling;
            setup_.start_speed = float(r.start_speed[0]) / 3.6f;
            LOG_INFO("Drive: the test starts on the move: %d km/h, %d m before the line", r.start_speed[0], -r.start_distance[0]);
        } catch (const std::exception& e) {
            LOG_WARN("Drive: the test's start: %s", e.what());
        }
    }

    // Spec II's switches as the menus' scripts have them now, or as the lobby or GT4R_RACE supplied them.
    void read_spec_ii(App& app) {
        if (!app.disc() || app.disc()->info().mod != DiscMod::SpecII) setup_.spec_ii.reset();
        else if (menus_) {
            setup_.spec_ii = menus_->game().spec_ii;
            setup_.monitor = race::MonitorLens::from_options(sim::Program::load(*app.disc()), menus_->game().monitor_params);
        } else if (!setup_.spec_ii) setup_.spec_ii.emplace();
    }

    // The laps of the next run: the race's own (setup_.laps), or Spec II's overrideLaps (the conductor's virtual 38), for every race but those
    // whose conductors count their own (a free run, a practice, a test) and an online race's. The race's own menus set it too as
    // they open (an event's length multiplier), after the race was made: read again as each run starts.
    int run_laps() const {
        if (!setup_.spec_ii || setup_.online || setup_.demo_run || setup_.world_record || setup_.qualify || free_run(setup_.sequence) || is_license(setup_.sequence) ||
            setup_.sequence == "mission" || setup_.sequence == "machinetest" || setup_.sequence == "photo_drive")
            return setup_.laps;
        return setup_.spec_ii->race_laps(setup_.laps);
    }

    // The race let go but for its course and cars, for the same race built again.
    RaceParts close_race() {
        hud_.reset();
        RaceParts parts;
        if (race_) parts = race_->world().take_parts();
        race_.reset();
        return parts;
    }

    void start(App& app, RaceParts kept = {}) {
        error_.clear();
        if (!app.gpu()) {
            error_ = "3D drawing is not available on this system.";
            return;
        }
        prologue_test_start(app);
        read_spec_ii(app);
        // The B-spec driver's book as it is now (race_finished keeps the request's up to date between a sequence's races).
        if (menus_ && !sequence_.empty()) setup_.bspec_book = menus_->game().race.bspec_book, setup_.bspec_course_marks = menus_->game().race.bspec_course_marks;
        // A standing start's hold as the event's row gives it (the machine tests' 7 s; every other race's row but the tests'
        // says 10); a rolling start stays one (RaceBase::vf38), a test's start is its conductor's (load_test).
        if (!setup_.start_given && setup_.start_choice == race::StartChoice::Default && setup_.start == race::StartType::Ten && app.db() && !app.db()->prologue())
            race::row_start(setup_.event_row, setup_.start, setup_.start_seconds);
        try {
            load_test(app, setup_, menus_ && !setup_.demo_run && !setup_.world_record ? menus_->game().race.race : setup_.race);
            // The request keeps the championship label. Use the same round for wear, fuel and offline rules.
            const auto race_code = menus_ && sequence_ == "championship"
                ? menu::championship_session_race(*menus_, setup_.race) : setup_.race;
            run_tire_wear_ = race_tire_wear(app, setup_, race_code);
            run_fuel_usage_ = race_fuel_usage(app, setup_, race_code);
            if (setup_.penalty_given && !setup_.event_row.empty()) race::arcade_rules(setup_.event_row, setup_.penalty_option, setup_.tire_damage);
            // An endurance race of a time limit (RACE +0x18 minutes, its laps +0x43 0): no number of laps, the time ends it.
            if (!setup_.online && race::row_time_limit_ms(setup_.event_row) > 0 && setup_.event_row.size() > 0x43 && setup_.event_row[0x43] == 0) setup_.laps = 0;
            if (setup_.limit_seconds > 0) setup_.laps = 0;
            // A machine test (DynamicsConductorMachineTest): its row's laps are the test's kind (0x3F69F8), no laps run (vf37).
            const int preset_machine_test = setup_.start_given ? setup_.machine_test : 0;
            setup_.machine_test = preset_machine_test;
            if (preset_machine_test == 0 && setup_.sequence == "machinetest" && setup_.event_row.size() > 0x43) setup_.machine_test = std::max(1, int(setup_.event_row[0x43]) < 4 ? int(setup_.event_row[0x43]) : 1), setup_.laps = 0;
            {
                Setup run = setup_;
                run.tire_wear = run_tire_wear_;
                run.fuel_usage = run_fuel_usage_;
                run.laps = run_laps();
                race_ = std::make_unique<Race>(app, run, cars_, race_code, std::move(kept));
            }
            { // a recent event: the kind of run (the Discord status's words), its course and the player's car
                net::RacePresence r;
                r.sequence = sequence_.empty() ? setup_.sequence : sequence_;
                r.online = setup_.online != nullptr, r.replay = saved_replay_, r.demonstration = demo_ || race_->demonstrating();
                gt3r::flight_recorder::record("race", "load %s: %s / %s", net::race_kind(r).c_str(), setup_.course.c_str(), race_->world().car_label(0).c_str());
            }
            remember_editor_scene(app);
            if (setup_.online) {
                online_ = std::make_unique<net::NetRace>(gt3r::net::online(), *setup_.online);
                race_->attach_online(online_.get());
                std::vector<std::string> names;
                for (const net::NetRace::Standing& c : online_->standings()) names.push_back(c.player);
                race_->set_player_names(std::move(names));
            }
            if (setup_.bspec) spectator_ = true;
            hud_ = std::make_unique<RaceHud>(app, race_->course().section(course::kSlotMiniMap));
            prologue_hud_.reset();
            if (!hud_->ready()) { // (Prologue's display)
                auto p = std::make_unique<PrologueHud>(app, race_->course().section(course::kSlotMiniMap));
                if (p->ready()) prologue_hud_ = std::move(p);
                if (prologue_hud_)
                    if (const ByteSpan logo = race_->course().section(kSlotLogo); gt3r::has_magic(logo, "Tex1")) prologue_hud_->set_course_logo(logo);
            }
            race_->set_result_words({hud_->word("WordOfLap"), hud_->word("WordOfLaps"), hud_->word("Running")});
            // A test's gold, silver and bronze times.
            for (int k = 0; k < 3; ++k) targets_[k] = setup_.targets[k];
            // (Prologue's license race writes them into the menus' work from the row as it sets up: 0x409B70 .. 0x409BF0)
            if (menus_ && is_license(sequence_) && targets_[0] > 0 && menu::quick_work(menus_->game()).get("goldTime") == menu::QuickWork::kNoTime) {
                const char* names[3] = {"goldTime", "silverTime", "bronzeTime"};
                for (int k = 0; k < 3; ++k) menu::quick_work(menus_->game()).set(names[k], targets_[k] > 0 ? s32(targets_[k]) : menu::QuickWork::kNoTime);
            }
            // The options' speed unit (unit_velocity), when the race came with the game's options.
            if (!setup_.options.empty()) hud_->set_mph(std::string(settings_.velocity.name).find("mph") != std::string::npos);
            if (const auto l = setup_.options.find("language"); l != setup_.options.end())
                if (const std::string* code = std::get_if<std::string>(&l->second)) hud_->set_language(app, *code);
            if (const std::optional<Bytes> logo = app.vfs()->read("piece/crs_logo/" + setup_.course + ".img")) hud_->set_course_logo(*logo);
            // The replay card's tires and race name: the race's mode by its name in the race's words and its number (RaceDisplay::vf45
            // 0x39C838 with the race's vf97: RaceBase's 0x38A328 the name of vf95's mode, the race's +0xD68 its class sets: Arcade's
            // 1, the free run's 11, the free practice's 12, RaceGTmode's 13 (an event's race, the photo drive), the championship's
            // 14; a mission's with its number, 0x3BFA78: "Mission 5"). ✔ The original's photo drive replay: "Event Race".
            const std::string& seq = setup_.sequence;
            std::pair<std::string, int> mode = menus_ && !is_license(seq) ? race_mode() : std::pair<std::string, int>{"NOTHING", -1};
            if (setup_.world_record && !saved_mode_.first.empty()) mode = saved_mode_; // (a saved replay's, as its file says)
            race_->set_card(menus_ ? menus_->game().race.tire : 4, is_license(seq) ? "=" + license_title() : mode.first != "NOTHING" ? mode.first : "ARCADE_SINGLE_RACE",
                            seq == "mission" ? mode.second : -1);
            work_ms_.clear(), interval_ms_.clear(), scale_.clear();
            last_frame_ns_ = 0, clock_ = 0;
        } catch (const std::exception& e) {
            error_ = e.what();
            LOG_WARN("Drive: %s", e.what());
        }
    }

    // The run's frame times in the log: the mean, the 99th percentile and the worst.
    void report() {
        // What the race's menus' scripts stopped on.
        if (menus_)
            for (const std::string& line : menus_->log())
                if (line.find("error") != std::string::npos || line.find("stopped") != std::string::npos) LOG_WARN("Race menus: %s", line.c_str());
        if (race_)
            if (audio::RaceSound* sound = race_->sound()) {
                const audio::RaceSound::Report& r = sound->report();
                LOG_INFO("Drive: the race's sound: %d count beeps, %d starts, music \"%s\", master %.2f", r.beeps, r.starts, r.music.c_str(), double(sound->master()));
            }
        if (interval_ms_.size() < 10) return;
        auto stats = [](std::vector<float> v, const char* what) {
            std::sort(v.begin(), v.end());
            double sum = 0;
            for (float x : v) sum += x;
            LOG_INFO("Drive: %s over %zu frames: mean %.2f ms, median %.2f, 99%% %.2f, worst %.2f", what, v.size(), sum / double(v.size()),
                     double(v[v.size() / 2]), double(v[v.size() * 99 / 100]), double(v.back()));
        };
        // (The first frames load textures: left out.)
        const size_t skip = std::min<size_t>(30, interval_ms_.size() / 2);
        stats({work_ms_.begin() + ptrdiff_t(skip), work_ms_.end()}, "work per frame");
        stats({interval_ms_.begin() + ptrdiff_t(skip), interval_ms_.end()}, "frame interval");
        // With dynamic resolution: its share of the 3D size over the same frames, for the frame rate it bought.
        if (scale_.size() > skip) {
            double sum = 0;
            float low = 1e9f;
            for (size_t i = skip; i < scale_.size(); ++i) sum += scale_[i], low = std::min(low, scale_[i]);
            LOG_INFO("Drive: dynamic resolution over %zu frames: mean %.0f%%, lowest %.0f%%", scale_.size() - skip,
                     100.0 * sum / double(scale_.size() - skip), 100.0 * double(low));
        }
        interval_ms_.clear(), work_ms_.clear(), scale_.clear();
    }

    void prepare_lists() {
        if (drive_lists_.cars.size() == cars_.size() && drive_lists_.courses.size() == courses_.size()) return;
        drive_lists_.courses.clear();
        drive_lists_.cars.clear();
        for (const auto& c : courses_) {
            auto name = c.name;
            if (name.empty() || name == c.label) {
                name = c.label;
                std::replace(name.begin(), name.end(), '_', ' ');
                for (size_t i = 0; i < name.size(); ++i)
                    if ((!i || name[i - 1] == ' ') && name[i] >= 'a' && name[i] <= 'z') name[i] = char(name[i] - 'a' + 'A');
            }
            // Some alternate layouts share their display name on the disc.
            if (std::count_if(courses_.begin(), courses_.end(), [&](const auto& course) { return course.name == name; }) > 1)
                name += "  (" + c.label + ")";
            drive_lists_.courses.push_back({std::move(name), c.label});
        }
        for (const auto& c : cars_) drive_lists_.cars.push_back({c.name.empty() ? c.label : c.name, c.label + c.model});
        drive_lists_.open(course_sel_, car_sel_);
    }

    // What Prologue's display shows besides the race's state: the count from the message the race
    // writes ("3", "2", "1", then START), the finish, the run's kind.
    PrologueHud::Extra prologue_extra() const {
        PrologueHud::Extra e;
        const HudState& h = hud_state_;
        if (is_license(setup_.sequence) || is_license(sequence_)) e.run = gt3r::race::HudRun::License;
        else if (setup_.sequence == "time_trial") e.run = gt3r::race::HudRun::TimeTrial;
        else if (setup_.sequence == "freerun") e.run = gt3r::race::HudRun::FreeRun;
        e.live = !h.replay;
        if (h.replay) e.car_label = race_->world().car_label(race_->focus());
        if (race_ && results_shown() && is_license(sequence_)) e.over_t = float(race_->flow().steps_since_player_finish()) / float(race_->steps_a_second()), e.passed = prize_level() < 3;
        const race::RaceFlow& flow = race_->flow();
        if (flow.holding()) e.start_left = double(flow.hold_left()) / race_->steps_a_second(), e.start_total = double(flow.hold_total()) / race_->steps_a_second();
        else e.since_start = double(flow.steps_since_start()) / race_->steps_a_second();
        // Best and Last called up by START, then by each lap of the display's car (its lap line's event_steps_).
        if (!flow.holding() && flow.steps_since_start() >= 0) {
            e.times_steps = flow.steps_since_start();
            if (const int lap = race_->lap_line_steps(); lap >= 0 && lap <= e.times_steps)
                e.times_from = race::prologue_times_opacity(e.times_steps - lap), e.times_steps = lap;
        }
        if (flow.player_finished()) e.finish_t = double(flow.steps_since_player_finish()) / race_->steps_a_second();
        for (int k = 0; k < 3; ++k) e.targets[size_t(k)] = test_time(k);
        e.penalty = h.replay ? 0 : race_->penalty_seconds();
        race_->aid_status(e.asm_status, e.tcs_status);
        if (float limit = 0, shift = 0; race_->rev_marks(limit, shift), limit > 0 && shift > 0) e.rev_limit = limit, e.shift_rpm = shift;
        e.onboard = race_->car_view() && !race_->opening() && !h.replay; // (Prologue: the car's own views)
        const race::CarState& me = race_->player();
        e.accelerator = me.throttle, e.brake = me.brake, e.pedals = race_->viewing() && race_->view().pedals();
        e.clutch_shown = !h.replay && h.clutch_shown, e.clutch = h.clutch;
        if (!h.replay) {
            e.wrong_way = race_->wrong_way();
            e.auto_drive = race_->handing_over();
            if (is_license(sequence_)) {
                e.time_left = std::max(0, race_->license_judge().seconds_left());
                e.cones = race_->license_judge().cones(), e.cones_total = race_->license_judge().rules().pylons;
            }
        }
        race_->world().boost(0, e.turbo, e.boost);
        e.hybrid = race_->world().hybrid(0, e.hybrid_flags, e.hybrid_store, e.hybrid_fuel);
        if (e.hybrid) e.hybrid_mileage = mileage_wanted_ > 0 ? float(race_->mileage()) * 0.1f : race_->world().mileage_now(0); // (0x3CC1F8)
        return e;
    }

    // A plain read-out until the game's own race display is drawn.
    void draw_overlay(Ui& ui) {
        const race::CarState& s = race_->player();
        char line[160];
        std::snprintf(line, sizeof line, "%3.0f km/h   gear %s   %4.0f rpm   lap %d", std::fabs(s.speed) * 3.6f,
                      s.gear < 0 ? "R" : s.gear == 0 ? "N" : std::to_string(s.gear).c_str(), s.engine_rpm, s.lap + 1);
        ui.fill(0, Ui::kHeight - 16, ui.width(), 16, Color{10, 11, 14, 150});
        ui.text(8, Ui::kHeight - 13, line, colors::kText);
        ui.text_right(ui.width() - 8, Ui::kHeight - 13, race_->car_name(0), colors::kDim);
    }

    Setup setup_;
    std::vector<db::CarEntry> cars_;
    std::vector<db::CourseEntry> courses_;
    int course_sel_ = 0, car_sel_ = 0;
    gt3r::DriveLists drive_lists_;
    std::unique_ptr<Race> race_;
    bool section_told_ = false; // (`section=1`: the device test was told the scene is ready)
    OnlineRaceUi online_ui_;
    std::unique_ptr<net::NetRace> online_; // an online race between its machines (null: a race of this one)
    std::unique_ptr<RaceHud> hud_;
    std::unique_ptr<PrologueHud> prologue_hud_; // (Prologue's display, when the disc's is not Gran Turismo 4's)
    HudState hud_state_;
    bool steering_seen_ = false; // the steering display: the player's wheel has been turned
    std::string error_;
    bool paused_ = false, look_back_ = false, from_menus_ = false;
    bool touch_look_ = false; // a finger on the on-screen controls' open screen looks around (read_controls)
    bool attract_ = false; // a recorded race the title's time-out plays (RaceStart::attract)
    bool replay_paused_ = false; // a replay held still (Select)
    // Replay scrubbing (the engine's app/replay_scrubber.h): while a replay is held still, L2 / R2 a step back / on, L1 10 s back,
    // R1 5 s on, Circle the speed, the timeline's pointer and buttons. A seek runs a share each frame; its progress shows once it has
    // run a moment, and the picture before it stays meanwhile.
    gt3r::ReplayScrubber scrubber_ = [] {
        gt3r::ReplayScrubber s;
        s.set_options({.short_labels = true}); // (the line 270 wide)
        return s;
    }();
    double scrub_steps_ = 0;   // the speed's part of a step carried to the next frame
    bool scrub_quiet_ = false; // the replay's sound held for the speed
    bool scrub_checked_ = false;
    std::unique_ptr<RacePhotoPause> photo_; // the photo pause (Select in the Replay Theater and the photo drive)
    mutable gt3r::UiRect free_photo_hint_; // where its hint was drawn this frame (none: not shown)
    std::unique_ptr<RaceFreePhoto> free_photo_; // ours: the free photo mode (R3 from a held replay, the photo pause, the race's pause)
    std::unique_ptr<gt3r::VideoExport> export_;            // ours: a replay's video export under way (start_export)
    std::unique_ptr<gt3r::VideoExportSetup> export_setup_; // its setup panel open over a held replay
    std::optional<size_t> export_song_at_; // the video's first song chosen (export_song_index), none: the replay's own
    std::optional<size_t> export_heard_;   // the song heard from the box now (sync_export_preview)
    mutable gt3r::UiRect export_hint_;          // where the hint's "video export" half was drawn this frame (none: not shown)
    bool free_photo_held_ = false; // the free photo mode opened in place of Gran Turismo 4's photo pause (the replay goes on when it closes)
    bool gt4_photo_pause_ = true;               // [replays] gt4_photo_pause: Gran Turismo 4's photo pause where the original has it
    bool pad_hints_ = true;                     // the hints show a pad's buttons (not a touch screen's words)
    std::unique_ptr<gt3r::CameraEditor> editor_; // Settings -> Cameras: the camera editor's race
    double rock_time_ = 0;
    float ui_w_ = 640; // the UI's width at the last frame (the editor's picture)
    bool photo_saving_ = false;             // its photo's page (photo_save) up
    bool photo_drive_replayed_ = false;     // the photo drive's run has gone on into its replay
    std::optional<photo::film::Film> film_; // a film being developed (the sequence photo_develop)
    std::shared_ptr<const race::StrobeMovie> pause_movie_, monitor_movie_, pit_movie_;
    std::shared_ptr<const race::StrobeMovie> pause_shown_;             // the pause's: the disc's, or one of
    std::shared_ptr<const race::StrobeMovie> pause_suspend_movies_[2]; // with SUSPEND: nothing to replace, another race to replace
    race::suspend::ManualSaveTarget suspend_target_;
    std::unique_ptr<race::StrobePlayer> panel_; // B-spec's commands over the live race
    std::unique_ptr<race::StrobePlayer> pit_; // the PIT STOP menu
    PitChoice pit_choice_;
    bool pit_open_ = false, pit_touched_ = false;
    std::unique_ptr<race::StrobePlayer> monitor_; // B-spec's Race Monitor, while it is up
    int monitor_speed_ = 1;                       // its view speed (the monitor's +0x74): the race's steps a frame while it is up
    bool monitor_map_ = true;                     // the course map shown (the monitor's +0x70: MAP_PANEL), else the rows' L / P / Best
    bool monitor_l1_ = false;                     // L1 held over it (+0x5C): the speed's text blinks
    double monitor_blink_ = 0;                    // the blink's count (+0x90, 60ths of a second mod 32)
    audio::BspecOrderChime bspec_chime_;          // B-spec's car-order tracker (+0xC4 -> +0x6C "chime")
    std::unique_ptr<race::StrobePlayer> pause_;
    std::string pause_result_;
    bool pause_exit_ = false, pause_retry_ = false;
    bool writing_suspend_ = false, leaving_ = false, career_linked_ = false;
    TireWearSetting run_tire_wear_ = TireWearSetting::Default; // the current race's resolved tire wear (Race::set_run_options)
    FuelUsageSetting run_fuel_usage_ = FuelUsageSetting::Default; // the current race's resolved fuel usage (Race::set_run_options)
    bool resumed_ = false; // a resumed race's world, built without a start of its own (rebuild_resumed)
    race::suspend::BackgroundSuspendEpisode bg_episode_;
    std::string suspend_error_;
    bool saved_replay_ = false; // the screen plays a saved replay (then leaves)
    race::ReplayStart saved_start_;                  // that replay's start (take_saved_race),
    std::pair<std::string, int> saved_mode_{"", -1}; // its race's mode and number by its file,
    u32 saved_ms_ = 0;                               // and its time
    // ...one of the original's, from the memory card (a time trial's best lap: save::write_best_lap), its race run again
    // from its recording as a demonstration is: our photo mode and the video export as a replay's (not a disc's
    // demonstrations).
    bool card_replay_ = false;
    race::ExitFade replay_exit_, points_exit_;
    bool replay_quit_ = false;  // the player ended it (Start)
    menu::GameSettings settings_; // the game's options as the race reads them
    App& app_;
    BenchmarkSession* benchmark_ = nullptr;
    // The player's controls and what is sent back to them (src/gt4r/input).
    input::Controllers controllers_;
    input::WheelSettings wheel_;
    input::RaceInput player_input_;
    u32 last_special_ = 0;
    bool loading_ghost_ = false; // the race's menus' Load Best Lap Replay page is up
    u32 last_views_ = 0, last_menu_ = 0;
    input::RaceFeedback feedback_;
    std::string device_; // the player's pad or wheel as last seen while driving
    s64 targets_[3] = {-1, -1, -1}; // a test's gold, silver and bronze times from its event (ms)
    std::string caption_for_, caption_title_, caption_artist_; // the replay's music caption (for the piece caption_for_)
    race::AchievementRun achievement_run_;
    bool demo_ = false, reported_ = false; // the run is a demonstration; its result was given
    gt3r::race::SongSkipHold song_hold_, pause_song_hold_; // (ours: the song controls held)
    double song_shown_ = 0;                                // a skip while driving shows the song this long more
    static constexpr double kSongShown = 4.0;
    int last_can_replay_ = 0;
    bool quick_tune_filled_ = false; // the Quick Tune's values filled for this sequence (fill_quick_tune)
    std::shared_ptr<const race::StrobeMovie> result_movie_;
    std::future<ResultMovies> results_read_; // the results movies being read ahead (read_results_ahead)
    bool results_asked_ = false;
    std::unique_ptr<race::StrobePlayer> result_;
    bool result_tried_ = false, result_exit_ = false;
    int result_first_ = 0, result_page_ = -1, result_turns_ = 0; // a bigger field's results: the first of the six places shown, the movie's page (its `wait`), its turns so far
    double result_time_ = 0;                  // since the last turn
    bool result_pressed_ = false;             // the page's button pressed: no more turns
    size_t results_page_ = 0;
    int points_phase_ = 0; // a championship's results movie: 0 the times, 1 Drivers Point, 2 the points added, 3 Point Ranking
    std::vector<size_t> ranking_shown_; // the finishing row each row of the points pages names
    std::shared_ptr<const race::StrobeMovie> license_movie_;
    bool license_retry_ = false;
    bool guide_page_ = false, guide_told_ = false; // the guide film's page is up
    int mileage_wanted_ = 0;        // Prologue's test asks for a mileage (tenths of a kilometer per liter)
    bool prologue_license_ = false; // the license results movie is Prologue's
    std::string entered_name_;      // the name entered on Prologue's results page
    RaceHud::MovieExternal inset_{"_EXT", 320, 240, 640.0f / 300.0f, 1};
    bool inset_shown_ = true;
    bool result_rows_up_ = false; // the results page's rows were on the picture last frame (its car icons shown)
    // A passed license test's trophy (race/trophy.mdl in the movie's TropyPanel, 0x3E0FF8).
    std::unique_ptr<render::GpuModel> trophy_;
    int trophy_kind_ = -1;
    race::LicenseTrophy trophy_motion_;
    Uint64 trophy_ticks_ = 0;
    void draw_trophy(App& app, Ui& ui, const RaceHud::MovieExternal& panel) {
        const int kind = race::LicenseTrophy::kind_for(prize_level());
        if (kind <= 0 || !app.gpu()) return;
        if (kind != trophy_kind_) {
            trophy_kind_ = kind, trophy_.reset();
            trophy_motion_.start(kind);
            trophy_ticks_ = App::frame_time_ns();
            try {
                const std::optional<Bytes> f = app.vfs()->read("race/trophy.mdl");
                gt3r::gtm1::Options o;
                o.program_alpha_test = true, o.static_env_maps = true, o.gs_mip_levels = true; // (its reflection picture its own)
                if (f && gt3r::has_magic(*f, "GTM1")) { // (Prologue's: Gran Turismo 3's model, 0x572B68's sets)
                    o.paint = race::LicenseTrophy::material_for(kind, 3);
                    trophy_ = std::make_unique<render::GpuModel>(*app.gpu(), gt3r::gtm1::build_model(gt3r::gtm1::Gtm1::parse(*f), o, "trophy"));
                } else if (f && mdls::is_mdls(*f)) {
                    // Its reflection picture is its own (the file's one Tex1 picture, a sphere map in three palettes: gold,
                    // silver, bronze by the paint), not the course's.
                    o.paint = race::LicenseTrophy::material_for(kind, int(mdls::read_header(*f).variations));
                    trophy_ = std::make_unique<render::GpuModel>(*app.gpu(), mdls::build_model(*f, o, mdls::Scene{}, "trophy"));
                }
            } catch (const std::exception& e) {
                LOG_WARN("Trophy: %s", e.what());
            }
        }
        if (!trophy_) return;
        // The trophy's 640 x 448 picture covers the whole frame (0x3E1FF0), wherever the movie puts its panel: the canvas.
        const SDL_FRect rect = RaceHud::canvas();
        const render::Mat4 proj = race::LicenseTrophy::projection();
        // Its own light (0x3E1780, light set 0x66 alone: ambient 0.3, diffuse and specular 0.5, from above in the trophy's view).
        static const render::ItemLights kTrophyLight = [] {
            render::ItemLights l;
            l.count = 1;
            for (int c = 0; c < 3; ++c) l.ambient[c] = 0.3f, l.diffuse[0][c] = 0.5f, l.specular[0][c] = 0.5f;
            l.dir[0][1] = 1;
            return l;
        }();
        race_->draw_model(ui, rect, *trophy_, trophy_motion_.matrix(), proj, std::clamp(trophy_motion_.fade.value, 0.0f, 1.0f) * panel.opacity, true, // (its reflection picture its own)
                          prologue_license_ ? nullptr : &kTrophyLight);
        // Stepped by the time shown, 1/60 s a picture of the original's (two half steps a picture).
        const Uint64 now = App::frame_time_ns();
        float dt = std::min(float(double(now - trophy_ticks_) / 1e9), 0.1f);
        trophy_ticks_ = now;
        while (dt > 0) {
            const float d = std::min(dt, 1.0f / 120);
            trophy_motion_.step(d), dt -= d;
        }
    }
    menu::Runtime* menus_ = nullptr;    // the race's menus run on these (from the menus that asked)
    OptionsTiles options_tiles_;        // the Options' Screen and Settings tiles there
    double grid_time_ = 0;              // since the race's page opened: a bigger field's rows shown in turn (menu/grid_rows.h)
    std::unique_ptr<menu::Runtime> own_menus_; // a scripted run's
    std::string sequence_;              // the race sequence ("single_race")
    std::unique_ptr<MenuPainter> painter_;
    std::vector<u32> replay_picture_; // the run's, for a saved replay (replay_picture.h)
    bool quick_ = false, option_ = false, car_settings_ = false, spectator_ = false;
    double clock_ = 0;
    double menus_time_ = 0; // display time not yet stepped by the race's menus (step_menus)
    gt3r::race::FramePacer pacer_;
    Uint64 step_ns_ = 0, last_frame_ns_ = 0, render_end_ns_ = 0, outside_ns_ = 0;
    std::vector<float> work_ms_, interval_ms_, scale_;
};

} // namespace

std::unique_ptr<Screen> make_race_screen(App& app) {
    if (const char* e = SDL_getenv("GT4R_RACE"); e && (std::string(",") + e).find(",players=2") != std::string::npos) return make_split_screen(app, nullptr);
    return std::make_unique<RaceScreen>(app);
}
std::unique_ptr<Screen> make_camera_editor_screen(App& app, gt3r::race::CustomCamera camera, bool is_new) {
    return std::make_unique<RaceScreen>(app, std::move(camera), is_new);
}
std::unique_ptr<Screen> make_race_screen(App& app, const RaceStart& start) {
    if (start.sequence == "split_battle") return make_split_screen(app, &start);
    return std::make_unique<RaceScreen>(app, &start);
}
std::unique_ptr<Screen> make_benchmark_race_screen(App& app, BenchmarkSession* benchmark) {
    return std::make_unique<RaceScreen>(app, nullptr, false, benchmark);
}
std::unique_ptr<Screen> make_suspended_race_screen(App& app, race::suspend::Checkpoint&& cp, menu::Runtime* menus,
                                                   std::unique_ptr<menu::Runtime> owned_menus) {
    return std::make_unique<RaceScreen>(app, std::move(cp), menus, std::move(owned_menus));
}

} // namespace gt4r
