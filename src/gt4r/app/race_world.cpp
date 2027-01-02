#include "gt4r/app/race_world.h"
#include "gt4r/app/world_record.h"

#include "gt4r/net/lan_rules.h"
#include "gt4r/net/net_field.h"

#include "gt4r/race/car_liveries.h"
#include "gt4r/race/aspec_points.h"
#include "gt4r/race/race_flow.h"

#include "gt4r/sim/showroom.h"
#include "gt4r/sim/car_spec.h"
#include "gt4r/sim/program_tables_prologue.h"

#include "base/hitch.h"
#include "base/log.h"
#include "gt4r/audio/race_sound.h"
#include "gt4r/audio/app_sound.h"
#include "gt4r/audio/race_tables.h"
#include "audio/audio_engine.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/db/car_parts.h"
#include "gt4r/formats/db/mod_wheels.h"
#include "base/file.h"
#include "gt4r/menu/game_bspec.h"
#include "gt4r/sim/ai/bspec_skill.h"
#include "gt4r/sim/ai/pit_tire_change.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/race/car_spec.h"
#include "gt4r/race/course_ahead.h"
#include "gt4r/race/course_sheet.h"
#include "gt4r/race/exhaust_flames.h"
#include "gt4r/sim/race_rules.h"
#include "gt4r/sim/record_image.h"
#include "gt4r/race/driver_figure.h"
#include "gt4r/race/driver_state.h"
#include "gt4r/race/license_scene.h"
#include "gt4r/sim/program_prologue.h"
#include "gt4r/race/picture_scale.h"
#include "gt4r/race/race_particles.h"
#include "gt4r/photo/film.h"
#include "gt4r/race/light_model.h"
#include "gt4r/race/mod_car_body.h"
#include "gt4r/race/pit_scene.h"
#include "gt4r/race/reflection_streaks.h"
#include "gt4r/race/road_reflection.h"
#include "gt4r/race/sections.h"
#include "gt4r/race/start_rule.h"
#include "gt4r/settings/wheel_choice.h"
#include "gt4r/sim/rules_drive.h"
#include "gt4r/sim/rules_wear.h"
#include "gt4r/sim/session.h"
#include "overlay/car_sheet.h"
#include "race/billboards.h"
#include "race/lamp_glows.h"
#include "race/sun_disc.h"
#include "race/sun_glare.h"
#include "race/tyre_smoke.h"
#include "race/cinema_scene.h"
#include "race/volumetric_spray.h"
#include "race/weather.h"
#include "render/detail_plan.h"
#include "render/view3d.h"
#include "sim/exact/tick.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <future>
#include <map>
#include <mutex>
#include <system_error>
#include <thread>
#include <unordered_map>

namespace gt4r {

namespace {

// The pace car's label, which the race's set-up lights whatever the course (RaceBase::vf38, the program's string 0x68D018).
const std::string kPaceCar = "r34_gtr_v_gtcolor_pc_01";

// A file of the pit folder: the European disc's names end in "_PAL" (pit/pit_001_PAL, pit/license_001_PAL).
std::optional<Bytes> read_pit_file(gt3r::Vfs& vfs, const std::string& name) {
    if (std::optional<Bytes> file = vfs.read(name)) return file;
    return vfs.read(name + "_PAL");
}


namespace render = gt3r::render;
using RVec = render::Vec3;

constexpr float kPi = 3.14159265f;

// Where the course's light throws a point a meter up: along the shadow's direction (elevation and azimuth in degrees),
// its length per meter of height.
RVec shadow_shear(const gt3r::race::SunParams& env) {
    const float el = -env.shadow_elev * kPi / 180, az = -env.shadow_az * kPi / 180;
    return RVec{std::sin(az), 0, std::cos(az)} * (env.shadow_len * std::cos(el));
}

// A car being made for the race: what it is made from, and its shapes once decoded.
struct CarJob {
    std::string key, label;
    std::optional<Bytes> file, cockpit, pat, wing, wheel, wheel_blur, showroom_car, showroom_wheel; // (showroom_*: Options::showroom_car, showroom_wheel)
    std::optional<Bytes> wheel_rear, wheel_rear_blur, showroom_wheel_rear; // (the rear's own rim: Options::own_rear_wheel)
    race::CarSpec spec;
    race::CarVisual::Options options;
    std::promise<std::unique_ptr<race::CarVisual>> made;
};

// The race's cars, their shapes decoded on a few threads as soon as each one's files are read, while the main thread goes on to
// the course; each is handed to the GPU as it is taken. Every car may be decoded before the first is taken, so all of them can
// be held at once in the form that is not yet on the GPU.
class CarJobs {
public:
    explicit CarJobs(render::GpuContext& gpu) : gpu_(gpu) {}
    ~CarJobs() {
        {
            std::lock_guard lock(mutex_);
            next_ = ready_, closed_ = true; // (a load given up: the cars not begun stay unmade)
        }
        more_.notify_all();
        threads_.clear(); // (they end before what they read)
    }

    size_t size() const { return jobs_.size(); }
    CarJob& operator[](size_t at) { return *jobs_[at]; }
    // A car to be filled in, then begun with ready().
    CarJob& add() {
        std::lock_guard lock(mutex_);
        return *jobs_.emplace_back(std::make_unique<CarJob>());
    }
    void ready() {
        {
            std::lock_guard lock(mutex_);
            ready_ = jobs_.size();
        }
        more_.notify_one();
        if (threads_.size() >= std::clamp<size_t>(std::thread::hardware_concurrency() / 4, 1, 3) + 1) return;
        try {
            threads_.push_back(std::async(std::launch::async, [this] {
                while (make_next(true)) {}
            }));
        } catch (const std::system_error&) { // (no thread to be had: take() makes the cars)
        }
    }
    void close() {
        {
            std::lock_guard lock(mutex_);
            closed_ = true;
        }
        more_.notify_all();
    }

    // Car `at`, on the GPU. While it is not ready this thread makes cars too.
    std::unique_ptr<race::CarVisual> take(size_t at) {
        CarJob& j = *jobs_[at]; // (the job itself stays: its thread may still be on its way out of the promise)
        std::future<std::unique_ptr<race::CarVisual>> made = j.made.get_future();
        while (made.wait_for(std::chrono::seconds(0)) != std::future_status::ready && make_next(false)) {}
        std::unique_ptr<race::CarVisual> car = made.get();
        car->upload();
        for (std::optional<Bytes>* file : {&j.file, &j.pat, &j.wing, &j.wheel, &j.showroom_car, &j.showroom_wheel}) file->reset();
        return car;
    }

    // Makes a car on this thread while it waits for something else; false when none is left to begin.
    bool help() { return make_next(false); }

private:
    // Makes the next car no thread has begun (`wait`: once there is one); false when there is none.
    bool make_next(bool wait) {
        CarJob* j;
        {
            std::unique_lock lock(mutex_);
            if (wait) more_.wait(lock, [this] { return next_ < ready_ || closed_; });
            if (next_ >= ready_) return false;
            j = jobs_[next_++].get();
        }
        try {
            j->made.set_value(race::CarVisual::make_unuploaded(gpu_, *j->file, j->pat ? ByteSpan(*j->pat) : ByteSpan{}, j->spec, j->options, j->label));
        } catch (...) {
            j->made.set_exception(std::current_exception());
        }
        return true;
    }

    render::GpuContext& gpu_;
    std::vector<std::unique_ptr<CarJob>> jobs_;
    std::mutex mutex_; // jobs_ and the counts
    std::condition_variable more_;
    size_t next_ = 0, ready_ = 0;
    bool closed_ = false;
    std::vector<std::future<void>> threads_;
};

} // namespace

struct RaceWorld::Impl {
    std::map<std::string, std::unique_ptr<race::CarVisual>> visuals_by_model;
    std::unique_ptr<audio::RaceSound> sound;
    // The afterfire's flames and their glow on the road (race/after_fire.mdl under the course's color and sizes), drawn as the
    // cars' sounds start them.
    std::unique_ptr<race::ExhaustFlameLook> flame_look;
    // What each of the screen's views keeps from picture to picture: the race's one view, or a split screen's two.
    struct ViewState {
        gt3r::race::SceneryFade fade; // the scenery models it draws (GT4's list, models coming and going dithered: docs/formats/course.md "Visibility lists")
        gt3r::race::SceneryFade env_fade; // the cars' reflection picture's, the same way (docs/formats/course.md "Visibility lists")
        std::unique_ptr<render::View3D> view, mirror;
        bool env_ready = false;
        int frame = 0;
    };
    std::array<ViewState, 2> views;
    std::array<std::unique_ptr<render::View3D>, 2> eye_views; // a VR headset's (render_eyes)
    std::vector<audio::SoundListener> more_cameras; // a split screen's second view's, while it is heard
    std::unique_ptr<render::View3D> icon_view; // the results' car icons
    std::unique_ptr<render::View3D> large_view; // the Race Monitor's followed car
    SDL_GPUTexture* icon_env = nullptr;        // their reflection picture (icon_env_picture)
    // The gap's car pictures, by car (prepare_gap_pictures), their size in pixels, and the view that makes them.
    struct GapPicture {
        SDL_GPUTexture* gpu = nullptr;
        SDL_Texture* texture = nullptr;
    };
    std::vector<GapPicture> gap_pictures;
    int gap_picture_w = 0, gap_picture_h = 0;
    std::unique_ptr<render::View3D> gap_view;
    render::DetailPlan detail; // automatic car detail, by car
    std::vector<race::HubTrack> hub_tracks; // the wheel blur's: each car's wheels on the main view's screen, by car
    bool eyes = false;         // collect(): a headset's eyes
    std::vector<render::DrawItem> mirror_items;
    std::vector<render::DrawItem> items, env_items, wet_items;
    gt3r::race::SunGlare sun;
    gt3r::race::SunDisc sun_disc;
    gt3r::race::LampGlows lamps;
    std::vector<gt3r::race::LampGlows::WorldLamp> world_lamps;
    bool world_lamps_ready = false;
    std::vector<render::CinemaLight> cinema_lights;
    gt3r::race::Billboards billboards;
    gt3r::race::CarLampGlows car_lamps;
    gt3r::race::CarLampGlows car_lamps_lit; // a daytime race's: the cars lit whatever the course (CarVisual::lamp_level)
    std::vector<gt3r::race::CarLampGlows::Car> glow_cars;
    std::vector<gt3r::race::CarOccluder> glow_blockers; // the drawn cars, bodies and wheels
    // The sun's and the glows' ray tests' histories (OcclusionHistory), one per view (by its View3D).
    std::unordered_map<const render::View3D*, gt3r::race::OcclusionHistory> occlusion;
    gt3r::race::TyreSmoke smoke;
    gt3r::race::VolumetricSpray vol_spray;
    // A mod course's weather (the shared engine's race/weather.h): what its [weather] asks for at the player's level
    // ([video] weather_effects), the lightning's schedule from the course's label, the rain's streaks, the sounds made for it.
    // weather_steps is its clock (Animations::weather_steps), weather_heard where its thunder has been played to; the views'
    // eyes, for the streaks' slant by the camera's movement.
    gt3r::course::CourseWeather weather;
    gt3r::render::WeatherEffects weather_level = gt3r::render::WeatherEffects::Off;
    mutable gt3r::race::LightningSchedule lightning;
    gt3r::race::Rain rain;
    gt3r::race::WeatherSound weather_sound;
    u32 weather_steps = 0;
    double weather_heard = 0;
    struct WeatherEye {
        RVec eye, velocity;
        bool known = false;
        u32 step = 0;
    };
    std::array<WeatherEye, 2> weather_eyes;
    bool weather_on() const { return weather_level != gt3r::render::WeatherEffects::Off && weather.any(); }
    render::CinemaFluidFrame fluid_frame;
    bool smoke_fog = false; // the course's fog thins the smoke (Env0 +0x10 bit 18)
    std::unique_ptr<race::RaceParticles> particles; // the sparks and the leaves
    std::unique_ptr<race::RaceParticles> mod_particles;
    std::vector<gt3r::overlay::Contact> contacts;
    bool leaf_ground = false;                       // the road has ground with leaves on it
    race::RoadReflection wet; // the road reflection (GT4's blur and composite over the shared engine's picture)
    SDL_GPUTexture* wet_picture = nullptr; // its last picture (null: it failed)
    race::ReflectionStreaks streaks; // the cars' lamp streaks in it
    std::vector<std::vector<race::StreakLamp>> streak_lamps; // per car, this view's
    std::vector<race::ReflectionStreaks::Car> streak_cars;
    std::vector<race::CarLight> lights; // the cars', this frame
    race::CarLight ghost_light;         // the ghost's
    // The drivers that move (race/driver_figure.h): a car's figures and what each does.
    struct MovingDriver {
        size_t car = 0;
        const race::CarVisual* visual = nullptr;
        race::posture::Cockpit cockpit;
        bool co_driver = false;
        race::posture::DriverState state;
        std::unique_ptr<race::DriverFigure> figure;
        bool posed = false;
        std::optional<race::posture::Skeleton> given; // a film's figure, in place of the posture
        race::posture::F follow, follow_rate; // the steering command's follower (0x40CC58), here of the front wheels' angle
        // The gear change's: the lever's layout (from the car's GEAR part, at the first step), the engine speed as the race
        // shows it (car +0x738, 0x350ED0: kept here beside the driver, the race display's own is not this).
        bool gear_known = false;
        race::posture::GearInput gear;
        race::posture::ShownRpm shown_rpm;
    };
    std::vector<MovingDriver> drivers;
    // Each car's body's moving parts (a few cars' scripts: null for the others).
    std::vector<std::unique_ptr<race::CarVisual::Motion>> motions;
    const race::CarVisual::Motion* motion(size_t i) const { return i < motions.size() ? motions[i].get() : nullptr; }
    // Each car's brake ramp (the model's, docs/formats/model.md "Brake lamps"): up 0.25 a step while the brake lamps are
    // on, down 0.25 while off, 0..1; the ghost's of its own. It lights the lamp materials and the brake lamps' glows.
    std::vector<float> brake_ramps;
    float ghost_ramp = 0;
    static float ramp_step(float r, bool on) { return std::clamp(r + (on ? 0.25f : -0.25f), 0.0f, 1.0f); }
    // The ramp of car i; before its first step, the brake lamps' state.
    float brake_ramp(size_t i, const race::CarState& s) const { return i < brake_ramps.size() ? brake_ramps[i] : s.brake_lamps ? 1.0f : 0.0f; }
    void add_drivers(std::vector<render::DrawItem>& items, size_t car, const race::CarState& s, const RVec& eye, const race::CarVisual::LodView* view);
    // The pit crew, and what each car's is told; the sounds its steps asked for (the car last watched's).
    std::unique_ptr<race::PitScene> pit_scene;
    std::vector<race::PitScene::CarSizes> pit_sizes;
    std::vector<race::PitScene::Car> pit_cars;
    std::vector<const char*> pit_sounds;
    int pit_shown = 0;
    bool live_cars = true;
    bool license_live = true; // a license test's staff drawn: only in the race's modes below 2 (RaceLicense::vf141 0x3BC868), so not in a replay or a demonstration
    std::vector<race::PitScene::Wheel> pit_wheels;
    void add_pit_crew(std::vector<render::DrawItem>& items, size_t car, const race::CarVisual& visual);
    // A license test's staff (one car on a road section of a license test: RaceLicense virtual 38, 0x3BC5D0).
    std::unique_ptr<race::LicenseScene> license_scene;
    race::LicenseScene::CarSizes license_sizes;
    render::ScreenBatch overlay;
    // Each car's body transform the frame before (and whether there is one): the optional passes' motion blur.
    std::vector<render::Mat4> prev_car_body;
    std::vector<u8> prev_car_valid;
    std::vector<std::pair<float, size_t>> near_lamps;
    bool vol_spray_active = false;
};

RaceWorld::RaceWorld(App& app, const WorldSetup& setup, RaceParts kept) : app_(app), setup_(setup), computer_player_(setup.computer_player), impl_(std::make_unique<Impl>()) {
    Impl& m = *impl_;
    render::GpuContext& gpu = *app.gpu();
    app.begin_race_load(setup.course);
    // Ray tracing chosen: the race's models keep the triangles its trees are built from (before any is loaded).
    gpu.set_ray_tracing(app.effect_settings().rt_mode() > 0 || app.device_test_ray_tracing()); // (the device test's copy: its trial)
    source_ = RaceParts::Source::of(app, setup);
    if (!(kept.source == source_)) kept = {}; // (before anything is loaded)
    course_ = std::move(kept.course);
    if (course_) course_->begin_again();
    // The course the menus had read and built ahead, or still are; else read and built here.
    std::unique_ptr<race::CourseJob> ahead = course_ ? nullptr : app.course_ahead().take(app.vfs(), setup.course, setup.section);
    std::shared_ptr<const Bytes> course = ahead ? ahead->file() : nullptr;
    if (!course && !course_)
        if (std::optional<Bytes> file = app.vfs()->read("crs/" + setup.course)) course = std::make_shared<const Bytes>(std::move(*file));
    if (!course_ && (!course || !course::CourseFile::looks_like_course(*course))) throw FormatError("There is no course file crs/" + setup.course + ".");
    if (setup.entries.empty()) throw FormatError("A race needs a car.");
    float reflection_c0 = -1, reflection_c1 = 0;
    {
        const ByteSpan env = course_ ? course_->section(course::kSlotEnv) : course::CourseFile::parse(*course).section(*course, course::kSlotEnv);
        night_ = env.size() >= 0x14 && (rd32(env, 0x10) & 0x8000) != 0;
        // The cars' reflection passes are weighted by the course's factors (0x397CE0 sets the draw's: C0 = +0x34,
        // C1 = +0x34 x +0x30).
        if (env.size() >= 0x38) {
            float k[2];
            std::memcpy(k, env.data() + 0x30, 8);
            reflection_c0 = k[1], reflection_c1 = k[1] * k[0];
        }
    }

    const std::vector<db::CarEntry>& cars = app.db()->cars();
    std::map<std::string, std::optional<Bytes>> character_files;
    std::optional<Bytes> brake_parts; // race/brake.bin, for Gran Turismo 3 car files (Prologue's)
    CarJobs jobs(gpu); // (after what the cars are made from)
    std::map<std::string, size_t> job_of;
    std::vector<std::pair<const db::CarEntry*, std::string>> entries; // each entry's car and its visual's key
    // The open bodies (car/open/<model>): by the race's cars, its course's surface and the split screen (race::open_body).
    const bool dirt_course = !app.db()->prologue() && race::course_start(*app.db(), setup.course).kind == 2;
    const bool spec_ii = app.disc() && app.disc()->info().mod == DiscMod::SpecII;
    // ([video] showroom_wheels; Photo Travel's car always)
    const bool showroom_wheels = app.video().showroom_wheels || setup.showroom_wheels;
    // The cars whose showroom wheels keep their own texture (Developer tools' Car wheel texture choice, in the save folder).
    const std::vector<std::string> own_rims = showroom_wheels ? settings::load_wheel_choice(app.save_dir()) : std::vector<std::string>{};
    for (const WorldEntry& e : setup.entries) {
        const db::CarEntry* entry = nullptr;
        for (const db::CarEntry& c : cars)
            if (c.label == e.label) entry = &c;
        if (!entry) throw FormatError("The car database has no car " + e.label + ".");
        const race::CarSpec spec = race::read_car_spec(*app.db(), entry->label);
        // A fitted part: `given`, else the equipment's part at record `slot` when it is of `table`, by its row's label.
        const auto fitted = [&](const std::string& given, u32 slot, db::PartTable table, const char* labels) {
            std::string label = given;
            if (label.empty() && e.equipment) {
                const db::PartId part = e.equipment->part(slot);
                if (part != db::kNoPart && db::part_table(part) == u32(table))
                    if (const db::Labels* l = app.db()->labels(labels))
                        if (const std::string* name = l->label(db::part_row_id(part))) label = *name;
            }
            return label;
        };
        // A fitted wing: the entry's, else its equipment's WING part (record +0x100, table 30).
        std::string wing = fitted(e.wing, 0x100, db::PartTable::Wing, "WING");
        // A fitted wheel: the entry's, else its equipment's WHEEL part (record +0xF0, table 29); none: a mod car's `[model] wheel`, else the car's own.
        std::string wheel = fitted(e.wheel, 0xF0, db::PartTable::Wheel, "WHEEL");
        // A mod car's default rims (each axle's), unless this entry or its equipment fits another on all four.
        const race::AxleWheels wheels = race::mod_car_wheels(*app.db(), entry->label, wheel);
        wheel = wheels.front;
        // The car's lamp level (RaceBase::vf38 0x3882F8, through RaceCarModel::vf43): the course's night flag, but the pace car
        // (the program's name for it, 0x68D018) always lit: its glows and lit lenses in a daytime race too.
        const int lamp_level = night_ || entry->label == kPaceCar ? 1 : 0;
        // A mod car's body (race/mod_car_body.h): stretched, or one of its own (the time of day's: night or day).
        const race::CarPaint car_paint = race::car_paint(*app.db(), entry->label, e.paint);
        std::shared_ptr<const race::ModCarBody> mod_body;
        std::optional<race::ModCarBody> own_body = race::mod_car_body(*app.db(), entry->label, false, night_ ? 2 : 0, car_paint.index);
        race::colour_mod_body(own_body, car_paint);
        if (own_body) mod_body = std::make_shared<const race::ModCarBody>(std::move(*own_body));
        const bool open = !app.db()->prologue() && race::open_body(race::open_top_kind(*app.db(), entry->label), setup.entries.size(), dirt_course, setup.split_screen) &&
                          app.vfs()->exists("car/open/" + entry->model);
        const std::string folder = open ? "car/open/" : "car/lod/";
        const std::string key = folder + entry->model + "#" + std::to_string(e.paint) + "#" + wing + "#" + wheel + (wheels.own_rear() ? "/rear:" + wheels.rear : std::string()) + "#" + std::to_string(lamp_level) + (mod_body ? "#" + mod_body->key() : std::string());
        if (auto it = kept.cars.find(key); it != kept.cars.end()) {
            it->second->restart_animation();
            m.visuals_by_model.insert(kept.cars.extract(it));
        }
        const bool again = m.visuals_by_model.count(key) != 0;
        if (!again && job_of.try_emplace(key, jobs.size()).second) {
            CarJob& job = jobs.add();
            job.key = key, job.label = entry->label, job.spec = spec;
            job.file = race::read_race_body(*app.vfs(), folder + entry->model, spec_ii);
            job.pat = app.vfs()->read(folder + entry->model + ".pat");
            const std::optional<Bytes>& file = job.file;
            if (!file || (!car::CarFile::is_car(*file) && !race::CarVisual::is_gt3_car(*file))) throw FormatError("This car has no race model on the disc (" + entry->model + ").");
            race::CarVisual::Options& o = job.options;
            o.paint = car_paint.paint, o.livery = car_paint.livery, o.computed = car_paint.computed;
            o.lamp_level = lamp_level;
            o.hood_profile = true; // (a custom camera on the bonnet: the car's own shape)
            o.clamp_rim_highlights = true; // (the course's light: no rim's highlight layer wraps)
            o.generate_mod_lods = app.video().generate_mod_lods && app.car_detail() != settings::CarDetail::Full;
            o.frame_alpha = app.per_pixel_reflections();
            if (car::CarFile::is_car(*file)) o.reflection_c0 = reflection_c0, o.reflection_c1 = reflection_c1, o.mod_body = mod_body, o.spec_ii_places = spec_ii;
            if (!wing.empty()) job.wing = app.vfs()->read("wing/lod/" + wing);
            if (job.wing) o.wing = *job.wing;
            if (!wheel.empty() && car::CarFile::is_car(*file)) {
                const std::string wheel_path = "wheel/lod/" + wheel;
                job.wheel = app.vfs()->read(wheel_path);
                if (!job.wheel) LOG_WARN("Race car %s: no wheel model %s", entry->label.c_str(), wheel_path.c_str());
            }
            if (job.wheel) o.wheel = *job.wheel;
            // A mod wheel's turning rim ([wheel] race_blur), for its .glb race rim.
            const auto read_blur = [&](const std::string& rim, std::optional<Bytes>& blur, ByteSpan& to) {
                if (const db::ModWheel* mw = app.db()->mod_wheels().find(rim); mw && !mw->race_blur.empty()) {
                    blur = gt3r::read_host_file(mw->race_blur);
                    if (blur) to = *blur;
                    else LOG_WARN("Race car %s: no turning rim %s", entry->label.c_str(), mw->race_blur.c_str());
                }
            };
            if (job.wheel) read_blur(wheel, job.wheel_blur, o.wheel_blur);
            // A mod car's own rear rim ([model] wheel_rear or wheel_front), its turning rim: as the front's above. One not read
            // leaves the rear on the body car's rims.
            if (wheels.own_rear() && car::CarFile::is_car(*file)) {
                o.own_rear_wheel = true;
                if (!wheels.rear.empty()) {
                    job.wheel_rear = app.vfs()->read("wheel/lod/" + wheels.rear);
                    if (!job.wheel_rear) LOG_WARN("Race car %s: no rear wheel model wheel/lod/%s", entry->label.c_str(), wheels.rear.c_str());
                }
                if (job.wheel_rear) o.wheel_rear = *job.wheel_rear, read_blur(wheels.rear, job.wheel_rear_blur, o.wheel_rear_blur);
            }
            // Showroom wheels in races: the showroom model's wheels and tires up close (a fitted wheel's showroom file).
            if (showroom_wheels && car::CarFile::is_car(*file)) {
                job.showroom_car = app.vfs()->read("car/menu/" + entry->model);
                if (job.showroom_car && car::CarFile::is_car(*job.showroom_car)) {
                    o.showroom_car = *job.showroom_car;
                    o.showroom_rim_own_colors = std::binary_search(own_rims.begin(), own_rims.end(), gt3r::to_lower(entry->label));
                    if (!wheel.empty()) job.showroom_wheel = app.vfs()->read("wheel/menu/" + wheel);
                    if (const db::ModWheel* mw = wheel.empty() ? nullptr : app.db()->mod_wheels().find(wheel)) o.showroom_rim_race_texture = mw->race_texture;
                    if (job.showroom_wheel) o.showroom_wheel = *job.showroom_wheel;
                    if (o.own_rear_wheel && !wheels.rear.empty()) {
                        job.showroom_wheel_rear = app.vfs()->read("wheel/menu/" + wheels.rear);
                        if (job.showroom_wheel_rear) o.showroom_wheel_rear = *job.showroom_wheel_rear;
                        if (const db::ModWheel* mw = app.db()->mod_wheels().find(wheels.rear)) o.showroom_rim_race_texture_rear = mw->race_texture;
                    }
                }
            }
            // (Prologue's cars: the showroom file's own rim and tire; it has no fitted wheels)
            if (showroom_wheels && race::CarVisual::is_gt3_car(*file)) {
                job.showroom_car = app.vfs()->read("car/menu/" + entry->model);
                if (job.showroom_car && race::CarVisual::is_gt3_car(*job.showroom_car)) o.showroom_car = *job.showroom_car;
            }
            o.driver = setup.drivers;
            if (race::CarVisual::is_gt3_car(*file)) {
                if (!brake_parts) brake_parts = app.vfs()->read("race/brake.bin");
                if (brake_parts) o.brake_parts = *brake_parts;
            }
            // A mod body's driver from another car ([model] cockpit): its open body's, else its closed one's.
            if (setup.drivers && mod_body && !mod_body->cockpit.empty() && car::CarFile::is_car(*file)) {
                for (const char* from : {"car/open/", "car/lod/"})
                    if (!job.cockpit) job.cockpit = race::read_race_body(*app.vfs(), from + mod_body->cockpit, spec_ii);
                if (job.cockpit && car::CarFile::is_car(*job.cockpit)) o.cockpit = *job.cockpit;
                else LOG_WARN("Race car %s: [model] cockpit: %s has no race model", entry->label.c_str(), mod_body->cockpit.c_str());
            }
            const ByteSpan seat_file = o.cockpit.empty() ? ByteSpan(*file) : o.cockpit;
            if (setup.drivers && car::CarFile::is_car(seat_file) && !car::CarFile::parse(seat_file).driver) try {
                    // A car without a driver of its own: a character file by its cockpit kind (0x3B5438).
                    const race::CockpitBytes cp = race::read_cockpit_bytes(seat_file);
                    const std::string path = race::character_driver_file(cp.kind, cp.co_driver, race::kCharacterFigure);
                    if (!path.empty()) {
                        auto [it, fresh] = character_files.try_emplace(path);
                        if (fresh) it->second = app.vfs()->read(path);
                        if (it->second) o.driver_set = *it->second;
                    }
                } catch (const std::exception&) {
                }
            jobs.ready();
        }
        entries.push_back({entry, key});
        // What the pit crew needs of it.
        if (again) {
            m.pit_sizes.push_back(kept.pit_sizes[entries.size() - 1]);
            continue;
        }
        race::PitScene::CarSizes sizes;
        for (int a = 0; a < 2; ++a) sizes.tire_width[a] = spec.tire_width[a], sizes.tire_radius[a] = spec.tire_radius[a];
        if (const auto box = race::car_box(*app.db(), entry->label)) sizes.width = (*box)[1], sizes.front = (*box)[2], sizes.rear = (*box)[3];
        if (const std::optional<Bytes>& file = jobs[job_of[key]].file; file && car::CarFile::is_car(*file)) try {
                race::PitScene::read_car_file(*file, sizes);
            } catch (const std::exception&) {
            }
        m.pit_sizes.push_back(sizes);
    }
    jobs.close();
    if (ahead) {
        while (!ahead->ready() && jobs.help()) {}
        course_ = ahead->scene();
    }
    if (!course_) course_ = std::make_unique<race::CourseScene>(gpu, *course, setup.course, setup.section);
    // Release raw course file buffer & CourseJob immediately before cars/simulation/audio allocate (prevents iOS Jetsam OOM).
    ahead.reset();
    course.reset();
    // The course's glow filter (Env0 +0x1750); Prologue's program reads none of it.
    if (!(app.db() && app.db()->prologue())) glow_ = race::GlowFilter::from_env(course_->section(course::kSlotEnv));
    if (glow_) LOG_INFO("Course: glow filter a %.2f, radius %.4f of the diagonal, %d x %d points, sum %.3f, gain %.3f", glow_->threshold, glow_->radius, glow_->samples, glow_->samples, glow_->sum, glow_->gain);
    if (course_->road().checkpoints.size() < 3) throw FormatError("This place has no lap to drive.");
    if (const std::optional<Bytes> fire = app.vfs()->read("race/after_fire.mdl")) try {
            impl_->flame_look = std::make_unique<race::ExhaustFlameLook>(gpu, *fire, course_->section(course::kSlotEnv));
        } catch (const std::exception& e) {
            LOG_WARN("Race: the exhaust's flame: %s", e.what());
        }
    for (const auto& [entry, key] : entries) {
        std::unique_ptr<race::CarVisual>& visual = m.visuals_by_model[key];
        if (!visual) {
            visual = jobs.take(job_of[key]);
            // The course's strengths of the three lamp lists (Env0 +0x1794: lights, brake, tail).
            if (const ByteSpan e0 = course_->section(course::kSlotEnv); e0.size() >= 0x17A4) {
                float v[3];
                std::memcpy(v, e0.data() + 0x1794, 12);
                visual->set_lamp_strengths(v[0], v[1], v[2]);
                float power;
                std::memcpy(&power, e0.data() + 0x17A0, 4);
                visual->set_lamp_type_factor(power);
                // The brake discs' glow: heat^2 x Env0 +0x4C / +0x38 (the race's sponsor, 0x3D75F0).
                float gain, scale;
                std::memcpy(&gain, e0.data() + 0x4C, 4), std::memcpy(&scale, e0.data() + 0x38, 4);
                visual->set_brake_glow_gain(scale > 0 ? gain / scale : 0.0f);
                // The wheels' turn per step weighed by Env0 +0xEA0 (RaceCarParamSponsor::vf14), for their blur.
                float blur_time;
                std::memcpy(&blur_time, e0.data() + 0xEA0, 4);
                if (std::isfinite(blur_time) && blur_time >= 0) visual->set_wheel_blur_time(blur_time);
            }
            const gt3r::race::SunParams& env = course_->env();
            if (env.has_shadow) {
                race::CarVisual::Shadow sh;
                sh.on = true;
                // Its color over the picture's scale where the engine multiplies the picture (0x38F240: Env0 +0xA60 / +0x38; the
                // lamps' the same, 0x38F168), the alpha as it is.
                const float over = course_->color_scale() / race::stored_color_scale(course_->color_scale());
                const float div = over > 0 ? over : 1.0f;
                for (int k = 0; k < 3; ++k) sh.rgb[k] = env.shadow_rgb[size_t(k)] / div;
                sh.alpha = env.shadow_alpha;
                sh.lamps = !course_->road().lamps.empty();
                for (size_t t = 0; t < sh.lamp_rgb.size() && t < env.lamps.size(); ++t)
                    for (size_t k = 0; k < 3; ++k) sh.lamp_rgb[t][k] = std::max(env.lamps[t].shadow_rgb[k], 0.0f) / div;
                // The thrown shape's second factor in full light, as the course gives it (each car's light takes it down
                // where the road is shaded: CarLight::shadow). Past 1 the blend holds at full.
                sh.light_factor = env.shadow_f_lit;
                sh.shear = shadow_shear(env);
                sh.headlamps = night_ ? env.headlamp_pool : 0.0f;
                visual->set_shadow(sh);
            }
        }
        visual->set_road(&course_->road());
        car_visuals_.push_back(visual.get());
        impl_->motions.push_back(visual->make_motion());
        if (const race::DriverModels* models = visual->moving_driver()) {
            for (size_t seat = 0; seat < visual->cockpits().size(); ++seat) {
                Impl::MovingDriver d;
                d.car = car_visuals_.size() - 1;
                d.visual = visual.get();
                d.cockpit = visual->cockpits()[seat];
                d.co_driver = seat == 1;
                d.state.reset(d.cockpit);
                d.figure = std::make_unique<race::DriverFigure>(*models);
                m.drivers.push_back(std::move(d));
            }
        }
        names_.push_back(entry->name.empty() ? entry->label : entry->name);
        // The short name, in the race's language as the race's words are (the "language" option, else the disc's); Prologue's
        // in the disc's language's table as the program's car names take it (the replay's names, race_hud_prologue.cpp).
        db::SpecDb& sdb = *app.db();
        std::string language;
        if (sdb.prologue()) {
            language = db::prologue_names_language(app.disc() ? app.disc()->info().region : std::string());
        } else {
            std::string code = app.disc() ? app.disc()->info().language : std::string();
            if (const auto l = setup.options.find("language"); l != setup.options.end())
                if (const std::string* c = std::get_if<std::string>(&l->second); c && !c->empty()) code = *c;
            language = db::names_language(code);
        }
        const std::string short_name = sdb.short_car_name(entry->id, entry->name, language);
        short_names_.push_back(short_name.empty() ? names_.back() : short_name);
    }
    gadget_bodies_.reset(course_->gadgets(), course_->road());
    course_->set_gadget_bodies(&gadget_bodies_);
    line_job_ = std::async(std::launch::async, [road = &course_->road()] { return race::RailLine(*road); });
    build_simulation();
    open_license_scene();
    // The race's sound: every car, the course's ambience, the count and the music.
    if (audio::AppSound* sound = app.sound()) {
        gt3r::AudioEngine& engine = app.audio();
        gt3r::Vfs& vfs = *app.vfs();
        const audio::StreamPlayer music = sound->streams();
        std::shared_ptr<const gt3r::CoreImage> program;
        try {
            if (app.disc()) program = app.disc()->program_image();
        } catch (const std::exception&) { // (the sound's tables stay flat)
        }
        audio::RaceSoundTables tables = audio::RaceSoundTables::from_program(program ? ByteSpan(program->program) : ByteSpan{});
        if (setup.spec_ii) tables.set_transmission_volume(setup.spec_ii->transmission_volume);
        m.sound = std::make_unique<audio::RaceSound>(vfs, engine.voices(), sound->driver(), sound->library_ptr(), tables, music);
        for (const WorldEntry& e : setup.entries)
            if (!m.sound->add_car(*app.db(), e.label, e.equipment ? &*e.equipment : nullptr)) LOG_WARN("Drive: no engine sound for %s", e.label.c_str());
        if (!session_road_) session_road_ = std::make_shared<const course::Runway>(course_->road());
        m.sound->set_course(course_->section(course::kSlotSound), session_road_);
        // The volumes and output of the game's options, and the player's play list of racing music.
        m.sound->set_options(audio::race_sound_options(setup.options));
        if (setup.playlist) m.sound->set_playlist(setup.playlist);
        // Ours: the player's own songs, as loud as the game's list's pieces.
        if (setup.your_music) {
            m.sound->set_your_music(&app.your_music(), setup.remember_song);
            std::vector<int> enabled;
            if (setup.playlist)
                for (size_t i = 0; i < setup.playlist->rows().size(); ++i)
                    if (setup.playlist->rows()[i].enabled) enabled.push_back(int(i));
            app.measure_disc_music(enabled);
        }
    }
    for (int i = 0; i < std::clamp(setup.players, 1, 2); ++i) m.views[size_t(i)].view = std::make_unique<render::View3D>(gpu);
    // The sun, the lamps' glows (their meshes are the course's own, slot 37; Prologue's, whose slot 37 is a driver set, the disc's
    // race/flare.bin) and the billboards: the shared engine's layouts, read by its own code.
    const ByteSpan env0 = course_->section(course::kSlotEnv);
    const Bytes flare_file = app.db()->prologue() ? app.vfs()->read("race/flare.bin").value_or(Bytes{}) : Bytes{};
    const ByteSpan flare = app.db()->prologue() ? ByteSpan(flare_file) : course_->section(course::kSlotFlareShape);
    m.sun.load(*app.vfs(), app.renderer(), &gpu, env0);
    m.sun_disc.load(gpu, m.sun.params());
    effects_.setup(course_->env());
    m.lamps.load(app.renderer(), &gpu, course_->section(course::kSlotEffects), env0, course_->section(course::kSlotWorldVis),
                 flare);
    m.billboards.load(gpu, course_->section(course::kSlotBillboards), setup.course);
    m.car_lamps.load(app.renderer(), &gpu, env0, flare);
    // A daytime race's lit cars (the pace car): their glows by the same lamp type of the course (Env0 +0x9F0 ..), which every
    // course has; the shared glows read it at night only, so they are given the course's block with its night flag on.
    if (!night_ && env0.size() >= 0x14) {
        Bytes lit(env0.begin(), env0.end());
        lit[0x11] = u8(lit[0x11] | 0x80);
        m.car_lamps_lit.load(app.renderer(), &gpu, lit, flare);
    }
    // (Prologue's pass, not read: with slot 9 only.)
    if (const bool gt4 = !(app.db() && app.db()->prologue());
        setup.reflection && !course_->reflection_course().empty() && (gt4 || course_->reflection_scenery())) {
        m.wet.load(gpu, *app.vfs(), course_->reflection_course(), env0, gt4, course_->reflection_scenery());
        // The cars' lamp streaks in it (Env0 +0x10 bit 17, slot 40's picture; Prologue's pass is not read).
        if (gt4 && m.wet.active()) m.streaks.load(gpu, env0, course_->section(course::kSlotReflectionStreak));
    }
    // A mod course's weather (none for the disc's courses: nothing loaded, drawn or played).
    if (app.db()) m.weather = app.db()->course_weather(setup.course);
    if (m.weather.any()) {
        m.weather_level = gt3r::render::weather_effects_level(app.video().weather_effects, gt3r::platform::is_mobile());
        m.lightning = gt3r::race::LightningSchedule(gt3r::race::weather_seed(setup.course));
        if (m.weather_on() && m.weather.rain > 0)
            m.rain.load(gpu, m.weather_level == gt3r::render::WeatherEffects::Full ? gt3r::race::Rain::kFull : gt3r::race::Rain::kReduced);
        if (m.weather_on() && app.sound()) m.weather_sound.load(m.weather);
        LOG_INFO("Race: weather rain %.2f, lightning %s, darkness %.2f (%s)", double(m.weather.rain), m.weather.lightning ? "on" : "off",
                 double(m.weather.darkness), gt3r::render::weather_effects_word(m.weather_level));
    }
    if (setup.smoke) {
        // The puffs straight into every view, blended as Env0 +0x918 says (course::smoke_blend): added on `tsukuba_wet`.
        gt3r::race::TyreSmoke::LoadOptions smoke_options;
        smoke_options.blend = course::smoke_blend(env0);
        m.smoke.load(gpu, env0, course_->section(course::kSlotSmoke), smoke_options);
        m.vol_spray.load(env0);
        m.smoke_fog = env0.size() >= 0x14 && (rd32(env0, 0x10) & 0x40000) != 0;
        const bool prologue = app.db()->prologue();
        m.particles = std::make_unique<race::RaceParticles>(prologue);
        const ByteSpan pictures = course_->section(course::kSlotParticles);
        if (prologue) m.particles->load(gpu, app.vfs()->read("race/particle.img"));
        else if (!pictures.empty()) {
            const std::optional<Bytes> image(std::in_place, pictures.begin(), pictures.end());
            m.particles->load(gpu, image);
            // Prepare the separate streak history and GPU buffers before the first collision.
            if (app.overlays.effects_active()) {
                m.mod_particles = std::make_unique<race::RaceParticles>();
                m.mod_particles->load_sparks(gpu, image);
            }
        }
        for (const course::Runway::Triangle& t : course_->road().triangles) m.leaf_ground |= (t.kind & 0x20) != 0;
    }
    LOG_INFO("Drive: %zu lamps, %zu billboards, sun %s", m.lamps.count(), m.billboards.count(), m.sun.params().enabled ? "on" : "off");
}

RaceParts RaceWorld::take_parts() {
    return {std::move(source_), std::move(course_), std::move(impl_->visuals_by_model), std::move(impl_->pit_sizes)};
}

RaceWorld::~RaceWorld() {
    release_gap_pictures();
    if (impl_->icon_env && app_.gpu()) app_.gpu()->release_texture(impl_->icon_env);
    if (impl_->weather_sound.loaded()) impl_->weather_sound.stop(app_.audio().voices()); // (the rain's loop ends with the race)
}

// The cars move by the simulation; the stand-in serves when it cannot be set up for this disc,
// course or car (and when asked for).
void RaceWorld::build_simulation() {
    if (setup_.behavior && (setup_.lan_wear >= 0 || setup_.players != 1 || setup_.rail || setup_.split_screen ||
        setup_.conductor != race::Conductor::Other || setup_.entries.size() > gt3r::rules::Book::kCars ||
        std::any_of(setup_.entries.begin(), setup_.entries.end(), [](const auto& e) { return e.remote; })))
        setup_.behavior.reset();
    const sim::StepRate::Scope at_rate(setup_.rate);
    // (the log begins again with what the race is built from; a record playing back keeps its own)
    if (!playing_) log_.clear(), checked_.clear(), start_ = {setup_, overrides_, choices_, commands_, computer_player_};
    sim_ = nullptr;
    field_.reset();
    session_.reset(), rail_.reset();
    starts_.assign(setup_.entries.size(), {});
    ended_.clear();
    if (!start_course_) start_course_ = std::make_unique<race::StartCourse>(course_->road(), course_->section(course::kSlotRunway), race::course_start(*app_.db(), setup_.course).way);
    start_course_->set_race(setup_.conductor, setup_.event_row, setup_.section);
    if (!setup_.rail && app_.disc()) {
        // A program that is neither Gran Turismo 4's nor a placed Prologue build races nothing (no stand-in): the race says so.
        if (const sim::Program p = sim::Program::load(*app_.disc()); !p.known() && !sim::PrologueProgram::locate(p).recognized()) {
            LOG_WARN("Drive: %s", p.issue().c_str());
            throw std::runtime_error("This release of the game isn't supported yet.");
        }
        try {
            const sim::Program program = sim::Program::load(*app_.disc());
            if (program.known() && !hand_speeds_ && !impl_->drivers.empty()) {
                hand_speeds_.emplace();
                for (u32 k = 0; k < 11; ++k) (*hand_speeds_)[k] = race::posture::F::raw(program.w(0x622A20 + 4 * k));
            }
            // The materials off the course (0x622430, read by 0x3F4EA0; Prologue's 0x503E28, by 0x3B4738).
            for (u32 m = 0; m < soft_.size(); ++m)
                soft_[m] = program.prologue_values() ? (m < sim::kPrologueSoftCount ? program.w(sim::kPrologueSoft + 4 * m) : 0)
                                                     : program.w(sim::Program::kSoft + 4 * m);
            std::vector<sim::Entry> entries(setup_.entries.size());
            const bool fuel_allowed = race::course_start(*app_.db(), setup_.course).fuel;
            const bool fuel_forced = fuel_usage_forced(setup_.fuel_usage) && fuel_allowed;
            for (size_t i = 0; i < entries.size(); ++i) {
                const WorldEntry& we = i < overrides_.size() && overrides_[i] ? *overrides_[i] : setup_.entries[i];
                if (we.equipment) entries[i].equipment = *we.equipment; // a garage car's own
                else if (!sim::stock_car(*app_.db(), program, we.label, entries[i].equipment)) throw std::runtime_error("no parts for " + we.label);
                entries[i].condition = we.condition;
                entries[i].grid_place = we.grid_place;
                entries[i].automatic = we.automatic, entries[i].pedal_style = we.pedal_style;
                entries[i].asm_on = we.asm_on, entries[i].tcs_on = we.tcs_on, entries[i].wheel_aid = we.wheel_aid;
                entries[i].driver = we.driver;
                if (setup_.behavior) entries[i].event_ballast = setup_.behavior->cars[i].ballast_kg;
                entries[i].control = players_car(i) ? 0 : i == 0 ? 1 : 2;
                // An event's race counts fuel (0x35E108 sets the rule block's +0x4C to 80; vf26 0x34CA20 clears it on a course
                // whose row's +0x14 is 0, a loose course and in a run alone, 0x3F7058 a training's and a mission's); a run
                // without laps (practice, a free run) runs on the free-run conductor, whose rule block holds 0 there (the
                // original's Practice state); an endurance race of a time limit has no laps and counts it.
                const bool row_fuel = setup_.event_row.size() > 0x43 &&
                                      (setup_.event_row[0x43] != 0 || race::row_time_limit_ms(setup_.event_row) > 0);
                entries[i].fuel = (row_fuel || fuel_forced) && setup_.conductor == race::Conductor::Other && !setup_.pace.solo && fuel_allowed;
            }
            counts_fuel_ = !entries.empty() && entries[0].fuel;
            plan_starts(program, entries);
            entries_ = entries;
            // The player's car's power as built (the replay's card).
            try {
                sim::Spec spec;
                sim::build_spec(*app_.db(), program, entries[0].equipment, 0, spec);
                player_ps_ = sim::spec_figures(spec).ps;
            } catch (const std::exception&) {
                player_ps_ = 0;
            }
            sim::Session::Options options;
            if (setup_.own_hold) options.hold_steps = 0;
            if (!session_road_) session_road_ = std::make_shared<const course::Runway>(course_->road());
            options.start_grid = &start_grid_;
            options.pit_ghosting = setup_.pit_ghosting;
            options.rules = race::event_rule_block(setup_.event_row);
            if (fuel_forced && counts_fuel_) options.fuel_scale = fuel_usage_multiplier(setup_.fuel_usage);
            if (!setup_.event_row.empty()) options.rules[0x40] = u8(entries.size() - 1); // (the cars on the grid less one: 5 of six, 1 of two in the original's states)
            session_ = std::make_unique<sim::Session>(*app_.db(), program, session_road_, entries,
                                                      sim::course_row(*app_.db(), setup_.course), &options);
            session_->set_loose_chase(setup_.spec_ii && setup_.spec_ii->loose_chase);
            if (!noted_)
                for (const std::string& note : session_->notes()) LOG_INFO("Drive: %s", note.c_str());
            sim_ = session_.get();
            for (size_t i = 0; i < choices_.size(); ++i) session_->set_wheel_options(i, choices_[i].wheel_strength, choices_[i].wheel_assist);
            const sim::RaceRules race_rules = sim::race_rules(setup_.event_row, program);
            session_->set_race_rules(race_rules.hits, race_rules.speed_cap, race_rules.penalty_cap);
            session_->set_pit_rule(setup_.pit_rule);
            { // the race's class grips (the rule block's +0x18 .. +0x1B from the row's +0x53 .. +0x56, 0x35E108)
                std::array<gt3r::s8, 4> grip{};
                if (setup_.event_row.size() > 0x56)
                    for (size_t k = 0; k < 4; ++k) grip[k] = gt3r::s8(setup_.event_row[0x53 + k]);
                // (Prologue's program has no rule that turns a 0 into 20, 0x3BC048: its single races' rows carry the 20)
                session_->set_class_grip(setup_.event_grips || app_.db()->prologue() ? grip : sim::rules::single_race_class_grip(grip));
            }
            if (setup_.event_row.size() >= 0x74) { // the event's tire wear (the rule block's +0x2C .. +0x34, 0x35E108)
                u8 rule_block[0x80] = {};
                const bool wear_allowed = race::course_start(*app_.db(), setup_.course).fuel;
                const bool forced = tire_wear_forced(setup_.tire_wear);
                std::vector<u8> forced_row;
                const u8* row = setup_.event_row.data();
                if (forced) {
                    forced_row = setup_.event_row;
                    race::force_wear_curve(forced_row);
                    row = forced_row.data();
                }
                sim::rules::event_wear_bytes(row, rule_block);
                // (vf26 sets the wear's rules on a course that counts fuel alone)
                if (!wear_allowed && !forced && !app_.db()->prologue()) std::memset(rule_block, 0, sizeof rule_block);
                session_->set_wear_rules(rule_block, !session_->loose(), program,
                                         forced ? tire_wear_multiplier(setup_.tire_wear) : 1.0f);
            }
            if (setup_.lan_wear >= 0) { // (a battle between machines: 0x354F30 in place of the event's)
                u8 rule_block[0x80] = {};
                // (vf26: no wear's rules on a course without pits or a loose one)
                const std::array<u8, 9> wear = net::lan_wear(program, race::course_start(*app_.db(), setup_.course).fuel ? setup_.lan_wear : 0);
                std::copy(wear.begin(), wear.end(), rule_block + 0x2C);
                session_->set_wear_rules(rule_block, false, program);
                net::lan_boost(program, setup_.lan_boost, setup_.pace);
            }
            // The computer drivers: every car but the player's (his too when he watches).
            // The player's own car keeps a driver that plans but does not drive (the program's pad car: its decision each
            // step, the suggested gear from it).
            std::vector<size_t> computer;
            for (size_t i = 0; i < setup_.entries.size(); ++i) computer.push_back(i);
            field_.reset(), pits_.reset(), bspec_driven_ = false;
            if (!computer.empty()) {
                try {
                    sim::ai::Pace pace = setup_.pace;
                    const WorldEntry& first = !overrides_.empty() && overrides_[0] ? *overrides_[0] : setup_.entries[0];
                    for (const WorldEntry& e : setup_.entries) pace.own.push_back(e.driver_pace);
                    pace.start_speed = u8(std::lround(std::clamp(first.start_speed * 3.6f, 0.0f, 255.0f)));
                    const race::CourseStart cs = race::course_start(*app_.db(), setup_.course);
                    pace.strip = cs.strip, pace.way = u8(cs.way), pace.start_look = u8(std::max(0, race::start_code_digit(cs.code, 3)));
                    field_ = sim::ai::Field::open(*app_.disc(), [v = app_.vfs()](const std::string& p) { return v->read(p); }, setup_.course, *session_, computer, pace);
                    // B-spec: the player's car's driver takes his commands.
                    if (computer_player_) field_->set_bspec(0);
                    for (size_t i = 0; i < setup_.entries.size(); ++i)
                        if (players_car(i)) field_->set_shadow(i);
                    for (size_t c = 0; c < commands_.size(); ++c) field_->command(c, {commands_[c].pace - 1, commands_[c].overtake ? 1 : 0});
                    // (their aids: the player's too, which a car its driver drives in its rolling start takes)
                    for (size_t car : computer) session_->set_driver_aids(car, field_->params(car).aids, field_->params(car).grip);
                    first_lines(program);
                    // (its record and skill at the race's start, the conductor's virtual 28 0x3F1E60: after the set-up's plans)
                    if (computer_player_) arm_bspec(program);
                    field_->apply_start_delays(*session_); // (a mission's held places)
                    // Their pit stops (the program's pit pass, request and stop, the fuel, wear and tires the session's).
                    sim::ai::PitHooks pit_hooks;
                    if (program.known()) {
                        pit_hooks = sim::ai::session_pit_hooks(*session_);
                        program_ = std::make_shared<const sim::Program>(program);
                        gt3r::Volume* vol = &app_.disc()->volume();
                        sim::ai::add_tire_change(pit_hooks, *session_, *app_.db(), *program_, [vol](const std::string& path) -> std::optional<Bytes> {
                            const gt3r::Volume::Entry* e = vol->find(path);
                            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
                        });
                    }
                    // (an online race: what the stop does to a car run here outside its state, for the others: net/car_service.h)
                    {
                        using K = net::ServiceEvent::Kind;
                        auto note = [this](size_t car, bool after, K kind, u32 value) {
                            if (notes_service(car) && service_.size() < 1024) service_.push_back({after, kind, value, car});
                        };
                        if (auto f = pit_hooks.hold) pit_hooks.hold = [f, note](size_t i, u16 h) { f(i, h), note(i, false, K::Hold, h); };
                        if (auto f = pit_hooks.change_tires)
                            pit_hooks.change_tires = [f, note](size_t i, u8 front, u8 rear, u8 axles) {
                                f(i, front, rear, axles), note(i, false, K::Tires, u32(front) | u32(rear) << 8 | u32(axles) << 16);
                            };
                        if (auto f = pit_hooks.retune_tires) pit_hooks.retune_tires = [f, note](size_t i, u8 axles) { f(i, axles), note(i, false, K::Grips, axles); };
                        if (auto f = pit_hooks.new_tire) pit_hooks.new_tire = [f, note](size_t i, int w) { f(i, w), note(i, false, K::NewTires, 1u << w); };
                        if (auto f = pit_hooks.place_in_box) pit_hooks.place_in_box = [f, note](size_t i, gt3r::ee::F h) { f(i, h), note(i, true, K::Box, h.bits); };
                        if (auto f = pit_hooks.face_box) pit_hooks.face_box = [f, note](size_t i, gt3r::ee::F h) { f(i, h), note(i, true, K::Face, h.bits); };
                        if (auto f = pit_hooks.set_fuel) pit_hooks.set_fuel = [f, note](size_t i, gt3r::ee::F l) { f(i, l), note(i, true, K::Fuel, l.bits); };
                        if (auto f = pit_hooks.flags) pit_hooks.flags = [f, note](size_t i, u8 x) { f(i, x), note(i, true, K::Flags, x); };
                    }
                    pit_hooks.display_event = [this](size_t i, int event) {
                        if (event == 6 && i < left_pits_.size()) left_pits_[i] = 1;
                        if (event == 1 && i < pitted_.size()) pitted_[i] = 1;
                    };
                    sim::ai::PitRace pr;
                    pr.laps = setup_.laps;
                    pr.mode = computer_player_ ? 1 : 0; // (K +0xCBDC: a B-spec race)
                    pr.limit_minutes = u32(race::row_time_limit_ms(setup_.event_row) / 60000); // (the conductor's +0xF850)
                    pr.pit_menu = setup_.players < 2; // (a two-player battle has no pit menu: 0x32F028 makes none)
                    if (std::any_of(setup_.entries.begin(), setup_.entries.end(), [](const WorldEntry& e) { return e.remote; }))
                        for (const WorldEntry& e : setup_.entries) pr.box_places.push_back(std::max(e.grid_place, 0)); // (an online race's)
                    pit_asked_.assign(setup_.entries.size(), 0);
                    left_pits_.assign(setup_.entries.size(), 0);
                    pitted_.assign(setup_.entries.size(), 0);
                    tires_fitted_ = pit_hooks.tires;
                    pits_ = std::make_unique<sim::ai::PitStops>(*field_, program, setup_.entries.size(), pit_hooks, pr);
                    if (setup_.behavior) pits_->set_refuel_rate(u8(setup_.behavior->refuel_dl_s));
                    open_pit_scene();
                } catch (const std::exception& e) {
                    if (!noted_) LOG_WARN("Drive: no computer drivers (%s); the simple driver drives", e.what());
                }
            }
        } catch (const std::exception& e) {
            if (!noted_) LOG_WARN("Drive: the simulation could not be set up (%s); the cars follow the road's line", e.what());
            session_.reset();
        }
    }
    if (setup_.behavior && (!pits_ || !pits_->available())) {
        for (size_t i = 0; i < setup_.entries.size(); ++i)
            if (setup_.behavior->required(int(i))) throw FormatError("Mandatory stops require a course with pit service");
    }
    if (!sim_) {
        std::vector<race::RailCar> rails;
        for (const race::CarVisual* v : car_visuals_) rails.push_back(race::rail_car(v->spec()));
        rail_ = std::make_unique<race::RailSimulation>(course_->road(), std::move(rails));
        sim_ = rail_.get();
    }
    noted_ = true;
    // A rolling start's cars (0x3452F0 gives each its driver kind 1 and the start's driver line).
    pace_kmh_.assign(setup_.entries.size(), 0.0f);
    for (size_t i = 0; i < pace_kmh_.size(); ++i) {
        const WorldEntry& we = i < overrides_.size() && overrides_[i] ? *overrides_[i] : setup_.entries[i];
        pace_kmh_[i] = we.start_speed * 3.6f;
    }
}

// The cars' starts by the race's rule, into the session's entries.
void RaceWorld::plan_starts(const sim::Program& program, std::vector<sim::Entry>& entries) {
    const course::Runway& road = course_->road();
    const race::StartRace& r = start_course_->race();
    // The driving lines, when a car may start on one (the drivers' own need the session).
    bool on_line = start_course_->may_need_lines(entries.size());
    for (size_t i = 0; i < entries.size(); ++i) {
        const WorldEntry& we = i < overrides_.size() && overrides_[i] ? *overrides_[i] : setup_.entries[i];
        const int grid_place = we.grid_place >= 0 ? we.grid_place : int(i);
        on_line = on_line || we.start_speed > 0 || !std::isnan(we.start_distance) || we.start_kind == 6; // (a pit start: the stop line's box)
        // (standing fields wider than the road's grid need the course's driver file for their extension places' lines)
        if (program.known() && !road.gtrw && grid_place >= int(road.grid.size())) on_line = true;
    }
    if (on_line && !start_course_->has_lines() && app_.disc())
        if (const std::optional<course::AiData> data = sim::ai::Field::read([v = app_.vfs()](const std::string& p) { return v->read(p); }, setup_.course)) start_course_->add_lines(*data, sim::ai::Tables::load(program));
    starts_.clear();
    for (size_t i = 0; i < entries.size(); ++i) {
        const WorldEntry& we = i < overrides_.size() && overrides_[i] ? *overrides_[i] : setup_.entries[i];
        std::optional<race::CarStart> rolling;
        if (we.start_kind == 6) rolling.emplace(), rolling->kind = 6; // (a pit start in its box: the free practice's player)
        else if ((we.start_speed > 0 || we.start_kind == 1) && !std::isnan(we.start_distance)) { // a single race's rolling start (0x347618), a two-player battle's handicap (0x347108)
            rolling.emplace();
            rolling->kind = we.start_kind ? we.start_kind : we.start_distance < 0 ? 2 : road.gtrw && we.start_distance == 0 ? 0 : 1; // (Prologue: at the line the grid)
            rolling->distance = int(we.start_distance), rolling->speed = int(std::lround(we.start_speed * 3.6f));
        }
        starts_.push_back(race::plan_start(r, i, we.grid_place >= 0 ? we.grid_place : int(i), rolling));
        const race::PlannedStart& p = starts_.back();
        entries[i].start_speed = p.line ? 0.0f : we.start_speed;
        race::put_start(entries[i], r, p, players_car(i), we.grid_place >= 0 ? we.grid_place : int(i), program);
        if (rolling && !p.line && rolling->kind != 6) entries[i].start_distance = we.start_distance; // (no driving line: the road's middle)
    }
}

int RaceWorld::start_crossings(size_t car) const { return car < starts_.size() ? start_crossings(car, sim_->cars()[car].course_v) : 0; }
int RaceWorld::start_crossings(size_t car, float course_v) const {
    return car < starts_.size() ? race::planned_crossings(start_course_->race(), starts_[car], course_v) : 0;
}

int RaceWorld::start_back(size_t car) const { return car < starts_.size() ? start_back(car, sim_->cars()[car].course_v) : 0; }
int RaceWorld::start_back(size_t car, float course_v) const {
    return car < starts_.size() ? race::planned_back(start_course_->race(), starts_[car], course_v) : 0;
}

// The line each car's driver starts on, and the cars their drivers hold in a rolling start.
void RaceWorld::first_lines(const sim::Program& program) {
    if (course_->road().gtrw) { // (Prologue, 0x3C93A0: kinds 2 .. 5 the main line, else by the grid place)
        for (size_t i = 0; i < starts_.size(); ++i) {
            const WorldEntry& we = i < overrides_.size() && overrides_[i] ? *overrides_[i] : setup_.entries[i];
            const int kind = starts_[i].line ? starts_[i].start.kind : 0;
            if (kind >= 2 && kind <= 5) field_->start_line(i, sim::ai::CourseLines::kMain);
            else field_->start_grid_line(i, we.grid_place >= 0 ? we.grid_place : int(i));
            if (kind == 2) field_->hold_rolling(i);
        }
        return;
    }
    if (!program.known()) return;
    for (size_t i = 0; i < starts_.size(); ++i) {
        const WorldEntry& we = i < overrides_.size() && overrides_[i] ? *overrides_[i] : setup_.entries[i];
        field_->start_line(i, race::first_line(start_course_->race(), starts_[i], players_car(i), we.grid_place >= 0 ? we.grid_place : int(i), program,
                                               session_->cars()[i].course_v, &session_->cars()[i].position));
        if (session_->cars()[i].rolling) field_->hold_rolling(i);
        // (a pit start, kinds 6 and 7: its driver onto the stop line, 0x345400, the computer driving it out of its box)
        if (starts_[i].start.kind == 6 || starts_[i].start.kind == 7) field_->pit_stop(i);
    }
}

void RaceWorld::set_entry_overrides(std::vector<std::optional<WorldEntry>> overrides) {
    overrides_ = std::move(overrides);
    restart();
}

bool RaceWorld::set_player(const PlayerChoice& c, size_t player) {
    race::ByteWriter b;
    b.s32v(s32(player)), b.u8v(c.automatic), b.u8v(c.asm_on), b.u8v(c.tcs_on), b.u8v(c.wheel_aid), b.u8v(c.wheel_lock);
    b.u16v(u16(c.wheel_strength)), b.u16v(u16(c.wheel_assist));
    const LogScope log(*this, race::LogOp::SetPlayer, b);
    if (player >= setup_.entries.size()) return false;
    WorldEntry& e = setup_.entries[player];
    const bool anew = e.automatic != c.automatic || e.asm_on != c.asm_on || e.tcs_on != c.tcs_on || e.wheel_aid != c.wheel_aid || e.driver != c.wheel_lock;
    if (choices_.size() <= player) choices_.resize(player + 1);
    choices_[player] = c;
    e.automatic = c.automatic, e.asm_on = c.asm_on, e.tcs_on = c.tcs_on, e.wheel_aid = c.wheel_aid, e.driver = c.wheel_lock;
    if (session_) session_->set_wheel_options(player, c.wheel_strength, c.wheel_assist);
    return anew;
}

void RaceWorld::set_gearbox(bool automatic, size_t player) {
    race::ByteWriter b;
    b.s32v(s32(player)), b.u8v(automatic);
    const LogScope log(*this, race::LogOp::SetGearbox, b);
    if (player >= setup_.entries.size()) return;
    setup_.entries[player].automatic = automatic;
    if (choices_.size() > player) choices_[player].automatic = automatic;
    if (session_) session_->set_pedal_style(player, automatic ? 0 : 1);
}

void RaceWorld::restart() {
    playing_ = false, player_.reset(); // (a record playing back ends: the race is logged anew)
    restart_world();
}

void RaceWorld::restart_world() {
    build_simulation();
    open_license_scene();
    gadget_bodies_.reset(course_->gadgets(), course_->road());
    course_->restart_animations();
    impl_->weather_steps = 0, impl_->weather_heard = 0;
    for (auto& [key, visual] : impl_->visuals_by_model)
        if (visual) visual->restart_animation();
    for (size_t i = 0; i < impl_->motions.size() && i < car_visuals_.size(); ++i)
        if (impl_->motions[i]) car_visuals_[i]->restart_motion(*impl_->motions[i]);
    impl_->brake_ramps.clear(), impl_->ghost_ramp = 0;
    clear_effects();
    for (Impl::MovingDriver& d : impl_->drivers) d.state.reset(d.cockpit), d.follow = d.follow_rate = race::posture::F(0.0f), d.gear_known = false;
}

void RaceWorld::begin_animations(float countdown_seconds) {
    course_->restart_animations();
    course_->restart_colors(countdown_seconds);
    impl_->weather_steps = 0, impl_->weather_heard = 0;
    impl_->billboards.clut_animations().restart(countdown_seconds), impl_->wet.clut_animations().restart(countdown_seconds);
}

void RaceWorld::animate_colors(float seconds) {
    course_->animate_colors(seconds);
    impl_->billboards.clut_animations().animate(seconds), impl_->wet.clut_animations().animate(seconds);
}

RaceWorld::Animations RaceWorld::animations() const {
    return {course_->animation_state(), impl_->billboards.clut_animations().state(), impl_->wet.clut_animations().state(), impl_->weather_steps};
}

void RaceWorld::set_animations(const Animations& a) {
    course_->set_animation_state(a.course);
    impl_->billboards.clut_animations().set_state(a.billboards), impl_->wet.clut_animations().set_state(a.wet);
    // (a jump of the weather's clock: no thunder for the strikes it passed)
    impl_->weather_steps = a.weather_steps, impl_->weather_heard = weather_seconds();
}

double RaceWorld::weather_seconds() const { return double(impl_->weather_steps) * (setup_.rate.fifty() ? 1.0 / 50 : 1.0 / 60); }

float RaceWorld::weather_flash() const {
    const Impl& m = *impl_;
    return m.weather_on() && m.weather.lightning ? m.lightning.flash(weather_seconds()) : 0.0f;
}

void RaceWorld::pause_sound(bool paused) {
    if (impl_->sound) impl_->sound->pause(paused);
    if (paused && impl_->weather_sound.loaded()) impl_->weather_sound.stop(app_.audio().voices());
}

void RaceWorld::animate_on(int steps, std::span<const race::CarState> cars) {
    for (int i = 0; i < steps; ++i) course_->animate(setup_.rate.length(), cars), animate_colors(setup_.rate.length());
    impl_->weather_steps += u32(std::max(steps, 0));
}

void RaceWorld::step(std::span<const race::CarInput> inputs, bool hold, bool player_by_computer, u32 hold_left) {
    bool logged = false;
    if (const LogScope log(*this); log.outer) log_.step(inputs, hold, player_by_computer, hold_left), logged = true;
    // The computer drivers write their own cars' inputs (the player's too while they drive it).
    std::vector<race::CarInput> driven;
    if (field_) {
        driven.assign(inputs.begin(), inputs.end());
        driven.resize(car_visuals_.size());
        if (const auto* book = setup_.behavior.get(); book && session_) {
            // Run inside the world step so re-simulation sees the same decisions without
            // extra log operations. The human player's shadow driver keeps its usual plan.
            for (size_t i = 0; i < session_->cars().size(); ++i) {
                const int stops = pit_stops(i);
                const bool drive = !hold && !players_car(i) && field_->kind(i) < 2 && (i >= ended_.size() || !ended_[i]);
                field_->set_event_profile(i, drive ? book->profile(int(i), session_->cars()[i].course_v, stops)
                                                   : gt3r::rules::Driving{}, soft_);
                if (drive && pits_ && book->due(int(i), stops, session_->crossings(i), setup_.laps))
                    pits_->request(i);
            }
        }
        if (!hold && pits_) pits_->before(*field_, driven); // (a stop's timing, 0x35C0B8: the car standing in its box held)
        // B-spec: the driver's shift speeds into the gearbox (0x3F1E30, control source 1).
        if (computer_player_ && session_) session_->set_shift_factor(0, field_->shift_factor(0));
        inputs = driven;
    }
    // A rolling start's pace on the stand-in simulation (the game's caps its cars itself: Session's start pace
    // 0x3F7880 / 0x3F76E8): a car not yet over the line and more than 3 s at the start's speed short of it is capped
    // at that speed (judged: the throttle eased toward the speed, a touch of brake above it); from 3 s out it runs free.
    std::vector<race::CarInput> capped;
    if (!hold && !session_ && std::any_of(pace_kmh_.begin(), pace_kmh_.end(), [](float k) { return k > 0; })) {
        capped.assign(inputs.begin(), inputs.end());
        capped.resize(car_visuals_.size());
        const std::span<const race::CarState> now = sim_->cars();
        const float len = lap_length();
        for (size_t i = 0; i < capped.size() && i < now.size() && i < pace_kmh_.size(); ++i) {
            if (!(pace_kmh_[i] > 0) || !(len > 0)) continue;
            const race::CarState& c = now[i];
            const float to_line = c.course_v > len * 0.5f ? len - c.course_v : 0.0f;
            const float mps = pace_kmh_[i] / 3.6f;
            if (!(to_line > 3 * mps)) continue;
            const float gap = mps - c.speed;
            race::CarInput& in = capped[i];
            in.throttle = std::min(in.throttle, std::clamp(0.3f + gap * 0.5f, 0.0f, 1.0f));
            in.brake = std::max(in.brake, std::clamp((-gap - 1.0f) * 0.15f, 0.0f, 0.4f));
        }
        inputs = capped;
    }
    for (size_t i = 0; field_ && session_ && i < ended_.size(); ++i)
        if (ended_[i]) session_->set_ended_kind(i, u8(field_->kind(i)));
    if (field_ && session_) // (each driver deciding within the step; the player's own input kept once he drives)
        field_->step(*session_, driven, computer_player_ && !player_by_computer ? 0 : -1, hold ? std::max(1u, hold_left) : 0);
    else if (hold && session_) session_->hold_once(inputs);
    else if (hold) {
        // The stand-in has no hold: the cars stand on their brakes.
        std::vector<race::CarInput> held(car_visuals_.size());
        for (race::CarInput& in : held) in.brake = 1;
        sim_->step(held, setup_.rate.length());
    } else sim_->step(inputs, setup_.rate.length());
    if (field_ && session_) taken_ = std::move(driven); // (the drivers' decisions written in)
    else taken_.assign(inputs.begin(), inputs.end());
    std::fill(left_pits_.begin(), left_pits_.end(), u8(0));
    std::fill(pitted_.begin(), pitted_.end(), u8(0));
    if (!hold && pits_ && session_) pits_->after(*session_, *field_);
    // (an online race: the pace and shift factor its drivers gave each car run here for the step, for the others)
    if (session_ && !hold)
        for (size_t i = 0; i < setup_.entries.size(); ++i)
            if (notes_service(i) && service_.size() < 1024)
                service_.push_back({false, net::ServiceEvent::Driver, u32(session_->gt4_record(i).aids.tcs_class) | u32(session_->gt4_record(i).drive.shift_factor) << 8, i});
    if (!hold) step_pit_scene();
    if (!hold) step_license_scene();
    animate_on(1, sim_->cars()); // (through the hold too: 0x389B08's tick of the course has no word of it)
    // The cones and boards the cars run into: each car's box (0x3E5108) at its center of mass, by its heading,
    // its body's extents (❓ the program reads them from its car record +0x48C .. +0x494, taken here as the
    // collision body's: P +0x00 .. +0x08, half the width).
    gadget_hits_ = 0;
    if (!course_->gadgets().placements.empty()) {
        std::vector<race::GadgetBodies::Car> boxes;
        const std::span<const race::CarState> now = sim_->cars();
        for (size_t i = 0; i < now.size() && i < car_visuals_.size(); ++i) {
            const race::CarState& c = now[i];
            race::GadgetBodies::Car b;
            b.right = c.right, b.up = c.up, b.forward = c.forward, b.vel = c.velocity;
            if (session_) b = race::gadget_box(session_->record(i), c);
            else {
                const race::CarSpec& spec = car_visuals_[i]->spec();
                b.pos = {(c.wheels[0].center.x + c.wheels[1].center.x + c.wheels[2].center.x + c.wheels[3].center.x) / 4,
                         (c.wheels[0].center.y + c.wheels[1].center.y + c.wheels[2].center.y + c.wheels[3].center.y) / 4,
                         (c.wheels[0].center.z + c.wheels[1].center.z + c.wheels[2].center.z + c.wheels[3].center.z) / 4};
                b.front = b.rear = spec.wheelbase / 2 + 0.9f;
                b.half_width = std::max(spec.half_track[0], spec.half_track[1]) + spec.tire_width[0] / 2;
            }
            boxes.push_back(b);
        }
        gadget_hits_ = gadget_bodies_.step(course_->gadgets(), course_->road(), boxes, setup_.rate.length());
    }
    if (logged && checking_)
        for (const race::CarState& c : cars()) checked_.push_back(c.position);
}

const race::RailLine& RaceWorld::line() const {
    if (!line_) line_.emplace(line_job_.valid() ? line_job_.get() : race::RailLine(course_->road()));
    return *line_;
}

void RaceWorld::stand_car(size_t car, float x, float z, float heading) {
    race::ByteWriter b;
    b.s32v(s32(car)), b.f(x), b.f(z), b.f(heading);
    const LogScope log(*this, race::LogOp::StandCar, b);
    if (!session_ || course_->road().gtrw) return;
    float y = 0;
    if (!course_->road().height_at(x, z, 1000, y)) y = 0;
    using gt3r::ee::F;
    session_->place_standing(car, F(x), F(-z), F(y), F(heading));
}

void RaceWorld::set_equipment(size_t car, const sim::Equipment& eq) {
    race::ByteWriter b;
    b.s32v(s32(car)), b.bytes(eq.bytes), b.u32v(u32(eq.grip_front)), b.u32v(u32(u64(eq.grip_front) >> 32)), b.u32v(u32(eq.grip_rear)),
        b.u32v(u32(u64(eq.grip_rear) >> 32));
    const LogScope log(*this, race::LogOp::SetEquipment, b);
    if (car < setup_.entries.size()) setup_.entries[car].equipment = eq;
}

void RaceWorld::set_condition(size_t entry, const std::optional<std::array<u8, 0x20>>& c) {
    race::ByteWriter b;
    b.s32v(s32(entry)), b.u8v(c.has_value());
    if (c) b.bytes(*c);
    const LogScope log(*this, race::LogOp::SetCondition, b);
    if (entry < setup_.entries.size()) setup_.entries[entry].condition = c;
}

void RaceWorld::set_bspec_book(const std::array<u16, 3 * 64>& book, const std::array<u8, 8>& marks) {
    race::ByteWriter b;
    for (u16 v : book) b.u16v(v);
    b.bytes(marks);
    const LogScope log(*this, race::LogOp::SetBspecBook, b);
    setup_.bspec_book = book, setup_.bspec_course_marks = marks;
}

// ---- The race's record and its playback (app/world_record.h).

bool RaceWorld::recordable() const {
    return std::none_of(setup_.entries.begin(), setup_.entries.end(), [](const WorldEntry& e) { return e.remote; });
}

WorldRecord RaceWorld::record_header() const {
    WorldRecord r;
    r.setup = start_.setup, r.setup.playlist = nullptr;
    r.overrides = start_.overrides, r.choices = start_.choices, r.computer_player = start_.computer_player;
    for (const Command& c : start_.commands) r.commands.emplace_back(c.pace, c.overtake);
    r.steps = log_.steps();
    for (const race::CarState& c : cars()) r.end.push_back(c.position);
    return r;
}

WorldRecord RaceWorld::record() const {
    WorldRecord r = record_header();
    r.log = log_.bytes();
    return r;
}

std::pair<u32, Bytes> RaceWorld::encoded_record() const {
    const WorldRecord header = record_header();
    return {header.steps, header.encode_with_log(log_.bytes())};
}

bool RaceWorld::suspend_capture_possible() const {
    return session_ && sim_ == session_.get() && session_->gt4_rules() && field_ && recordable() && !playing_;
}

bool RaceWorld::fill_suspension(sim::suspend::RaceSnapshot& out, bool check_log) const {
    if (!suspend_capture_possible()) return false;
    // The log the capture pins must sweep back to the state its writer is in: a mismatch is the sweep's or the
    // writer's bug, and the checkpoint would encode the steps to come wrong.
    if (check_log && !log_.matches_sweep(log_.bytes())) {
        LOG_WARN("Drive: the race log does not sweep to the writer's state: no suspend capture");
        return false;
    }
    sim::suspend::capture_session(*session_, out.global, out.cars);
    if (field_) out.field = sim::suspend::capture_field(*field_);
    if (pits_) out.pits = sim::suspend::capture_pits(*pits_);
    sim::suspend::WorldSnapshot& w = out.world;
    w.commands.clear();
    for (size_t i = 0; i < commands_.size(); ++i)
        w.commands.emplace_back(s32(i), u8((commands_[i].pace & 0x7F) | (commands_[i].overtake ? 0x80 : 0)));
    w.computer_player = computer_player_ ? 1 : 0;
    w.ended.assign(ended_.begin(), ended_.end());
    w.pace_kmh = pace_kmh_;
    w.left_pits = left_pits_;
    w.pit_asked = pit_asked_;
    w.bspec_driven = bspec_driven_ ? 1 : 0;
    w.player_ps = player_ps_;
    w.oil_from_valid = oil_from_ ? 1 : 0;
    if (oil_from_) w.oil_from = *oil_from_;
    w.gadget_hits = u32(gadget_hits_);
    w.gadget_bodies = gadget_bodies_.bodies();
    w.weather_steps = impl_->weather_steps;
    return true;
}

void RaceWorld::apply_setup_mutation(WorldSetup& setup, std::vector<PlayerChoice>& choices, race::LogOp op, ByteSpan payload) {
    race::ByteReader p{payload};
    switch (op) {
    case race::LogOp::SetPlayer: {
        const size_t player = size_t(u32(p.s32v()));
        PlayerChoice ch;
        ch.automatic = p.u8v(), ch.asm_on = p.u8v(), ch.tcs_on = p.u8v(), ch.wheel_aid = p.u8v(), ch.wheel_lock = p.u8v();
        ch.wheel_strength = gt3r::s16(p.u16v()), ch.wheel_assist = gt3r::s16(p.u16v());
        if (player < setup.entries.size()) {
            WorldEntry& e = setup.entries[player];
            if (choices.size() <= player) choices.resize(player + 1);
            choices[player] = ch;
            e.automatic = ch.automatic, e.asm_on = ch.asm_on, e.tcs_on = ch.tcs_on, e.wheel_aid = ch.wheel_aid, e.driver = ch.wheel_lock;
        }
        break;
    }
    case race::LogOp::SetEquipment: {
        const size_t c = size_t(u32(p.s32v()));
        sim::Equipment eq;
        const ByteSpan b = p.bytes(eq.bytes.size());
        std::copy(b.begin(), b.end(), eq.bytes.begin());
        const u64 f = p.u32v() | u64(p.u32v()) << 32, g = p.u32v() | u64(p.u32v()) << 32;
        eq.grip_front = db::PartId(f), eq.grip_rear = db::PartId(g);
        if (c < setup.entries.size()) setup.entries[c].equipment = eq;
        break;
    }
    case race::LogOp::SetCondition: {
        const size_t e = size_t(u32(p.s32v()));
        std::optional<std::array<u8, 0x20>> c;
        if (p.u8v()) {
            c.emplace();
            const ByteSpan b = p.bytes(c->size());
            std::copy(b.begin(), b.end(), c->begin());
        }
        if (e < setup.entries.size()) setup.entries[e].condition = c;
        break;
    }
    case race::LogOp::SetBspecBook: {
        std::array<u16, 3 * 64> book{};
        for (u16& v : book) v = p.u16v();
        std::array<u8, 8> marks{};
        const ByteSpan b = p.bytes(marks.size());
        std::copy(b.begin(), b.end(), marks.begin());
        setup.bspec_book = book, setup.bspec_course_marks = marks;
        break;
    }
    default: throw FormatError("suspend: an operation that is no setup change");
    }
    if (!p.done()) throw FormatError("suspend: a setup change's bytes overlong");
}

void RaceWorld::install_suspension(const WorldRecord& rec, const sim::suspend::RaceSnapshot& state) {
    if (rec.setup.entries.empty() || rec.setup.entries.size() != state.cars.size())
        throw FormatError("suspend: the record's cars disagree with the snapshot");
    for (const auto& car : state.flow.cars)
        if (car.steward.has_value() != bool(rec.setup.behavior)) throw FormatError("suspend: inconsistent event rules");
    if (rec.setup.course != setup_.course) throw FormatError("suspend: the checkpoint's course is not this race's");
    if (state.global.gt4_rules != 1 || state.global.step_rate_fifty != (rec.setup.rate.fifty() ? 1 : 0))
        throw FormatError("suspend: the snapshot's rules or step rate disagree with the record");
    // Pre-validate the log, its setup changes (on scratch copies), and SWLD bounds before mutating this world.
    const race::LogSweep sweep = race::sweep_log(rec.log);
    if (sweep.steps != rec.steps) throw FormatError("suspend: the record's steps disagree with its log");
    WorldSetup next_setup = rec.setup;
    std::vector<PlayerChoice> next_choices = rec.choices;
    for (const auto& [op, payload] : sweep.setup_mutations) apply_setup_mutation(next_setup, next_choices, op, payload);
    const sim::suspend::WorldSnapshot& w = state.world;
    std::vector<Command> next_commands;
    for (const auto& [car, packed] : w.commands) {
        if (car < 0 || car >= 64) throw FormatError("suspend: a command's car out of range");
        if (size_t(car) >= next_commands.size()) next_commands.resize(size_t(car) + 1);
        next_commands[size_t(car)] = {int(packed & 0x7F), (packed & 0x80) != 0};
    }
    if (w.gadget_bodies.size() != course_->gadgets().placements.size())
        throw FormatError("suspend: the course's gadgets disagree with the snapshot");
    adopt_record(rec);
    next_setup.spec_ii = setup_.spec_ii;
    next_setup.playlist = setup_.playlist;
    // Built again at the tick before the first: the log cleared, what it was built from frozen — as it was, before
    // the changes the log holds — then the pre-validated changes installed over setup_/choices_ without altering start_.
    restart();
    if (!session_ || sim_ != session_.get()) throw FormatError("suspend: the race does not simulate");
    if (bool(field_) != state.field.has_value() || bool(pits_) != state.pits.has_value())
        throw FormatError("suspend: the snapshot's drivers and pit stops are not the race's");
    sim::suspend::install_session(*session_, state.global, state.cars);
    if (field_) sim::suspend::install_field(*field_, *state.field);
    if (pits_) sim::suspend::install_pits(*pits_, *state.pits);
    setup_ = std::move(next_setup);
    choices_ = std::move(next_choices);
    commands_ = std::move(next_commands);
    computer_player_ = w.computer_player != 0;
    ended_.assign(w.ended.begin(), w.ended.end());
    pace_kmh_ = w.pace_kmh;
    left_pits_ = w.left_pits;
    pit_asked_ = w.pit_asked;
    bspec_driven_ = w.bspec_driven != 0;
    player_ps_ = w.player_ps;
    oil_from_ = w.oil_from_valid ? std::optional<float>(w.oil_from) : std::nullopt;
    gadget_hits_ = w.gadget_hits;
    gadget_bodies_.set_bodies(w.gadget_bodies);
    // (a jump of the weather's clock: no thunder for the strikes it passed)
    impl_->weather_steps = w.weather_steps, impl_->weather_heard = weather_seconds();
    // The inputs the cars took in the last step, as the log has them (the drivers' rewrites are the first step's own
    // to make again); the log taken over for the steps to come without re-sweeping.
    taken_.assign(sweep.last.size(), {});
    for (size_t i = 0; i < sweep.last.size(); ++i) {
        taken_[i] = sweep.last[i].first;
        taken_[i].pad = nullptr;
    }
    log_.resume_from(rec.log, sweep);
}

void RaceWorld::adopt_record(const WorldRecord& r) {
    std::shared_ptr<audio::RacePlaylist> playlist = setup_.playlist;
    const std::optional<race::SpecIISwitches> spec_ii = setup_.spec_ii;
    setup_ = r.setup;
    if (!setup_.playlist) setup_.playlist = std::move(playlist);
    setup_.spec_ii = spec_ii;
    overrides_ = r.overrides, choices_ = r.choices, computer_player_ = r.computer_player;
    commands_.clear();
    for (const auto& [pace, overtake] : r.commands) commands_.push_back({pace, overtake});
}

void RaceWorld::play_record(const WorldRecord& r) {
    adopt_record(r);
    playing_ = true;
    played_log_ = std::make_shared<const Bytes>(r.log);
    played_end_ = r.end, played_steps_ = r.steps, played_ = 0;
    played_end_match_.reset();
    played_checked_ = checked_, played_check_ = {};
    restart_world();
    player_ = std::make_unique<race::LogReader>(*played_log_);
}

bool RaceWorld::play_step() {
    if (!player_) return false;
    try {
        race::ByteReader p;
        while (!player_->done()) {
            const race::LogOp op = player_->next(p);
            if (op != race::LogOp::Step) {
                apply(op, p);
                continue;
            }
            const race::LoggedStep& st = player_->step(p);
            step(st.inputs, st.hold, st.player_by_computer, st.hold_left);
            ++played_;
            check_played_step();
            return true;
        }
    } catch (const std::exception& e) {
        LOG_WARN("Drive: the replay's log: %s", e.what());
        player_.reset();
        played_end_match_ = false;
        return false;
    }
    // The log's end: the cars where the record left them, bit for bit.
    player_.reset();
    const std::span<const race::CarState> now = cars();
    if (played_ != played_steps_ || played_end_.empty() || now.size() != played_end_.size()) {
        LOG_WARN("Drive: the replay ran %zu of %u steps with %zu cars (record expects %zu)", played_, played_steps_, now.size(), played_end_.size());
        played_end_match_ = false;
        return false;
    }
    for (size_t i = 0; i < now.size(); ++i)
        if (std::memcmp(&now[i].position, &played_end_[i], sizeof played_end_[i]) != 0) {
            LOG_WARN("Drive: the replay ran %zu of %u steps and ends with car %zu elsewhere than its race did", played_, played_steps_, i);
            played_end_match_ = false;
            return false;
        }
    played_end_match_ = true;
    LOG_INFO("Drive: the replay ran its %zu steps to the race's end", played_);
    return false;
}

struct RaceWorld::Saved {
    sim::Session session;
    std::optional<sim::ai::Field> field;
    std::optional<sim::ai::PitStops> pits;
    std::optional<race::LogReader> player; // (a live race: none)
    std::shared_ptr<const gt3r::race::TyreSmoke::State> smoke; // (a live race's: save_live_state)
    Bytes particles;
    WorldSetup setup;
    std::vector<std::optional<WorldEntry>> overrides;
    std::vector<PlayerChoice> choices;
    std::vector<Command> commands;
    bool computer_player = false;
    size_t played = 0;
    StepCheck played_check;
    std::vector<bool> ended;
    std::vector<race::CarInput> taken;
    std::vector<float> pace_kmh;
    std::vector<u8> pit_asked;
    std::vector<ServiceNote> service;
    bool service_on = false, bspec_driven = false;
    float player_ps = 0;
    std::array<u32, 32> soft{};
    std::optional<float> oil_from;
    race::GadgetBodies gadget_bodies;
    unsigned gadget_hits = 0;
    Animations animations;
    std::optional<race::PitScene::Running> pit_scene;
    std::optional<race::LicenseScene::Running> license;
    size_t bytes = 0;

    explicit Saved(const RaceWorld& w)
        : session(*w.session_), setup(w.setup_), overrides(w.overrides_), choices(w.choices_), commands(w.commands_),
          computer_player(w.computer_player_), played(w.played_), played_check(w.played_check_), ended(w.ended_), taken(w.taken_),
          pace_kmh(w.pace_kmh_), pit_asked(w.pit_asked_), service(w.service_), service_on(w.service_on_), bspec_driven(w.bspec_driven_),
          player_ps(w.player_ps_), soft(w.soft_), oil_from(w.oil_from_), gadget_bodies(w.gadget_bodies_), gadget_hits(w.gadget_hits_),
          animations(w.animations()) {
        if (w.player_) player.emplace(*w.player_);
        if (w.field_) field.emplace(*w.field_);
        if (w.pits_) pits.emplace(*w.pits_);
        if (w.impl_->pit_scene) pit_scene = w.impl_->pit_scene->running();
        if (w.impl_->license_scene) license = w.impl_->license_scene->running();
        auto v = [](const auto& list) { return list.capacity() * sizeof(list[0]); };
        bytes = sizeof(Saved) + session.heap_bytes() + (field ? field->heap_bytes() : 0) + v(setup.entries) + v(overrides) + v(taken) +
                v(service) + (pit_scene ? v(pit_scene->cars) : 0) + v(animations.billboards) + v(animations.wet) +
                v(ended) / 8 + v(pace_kmh) + v(pit_asked);
    }
};

std::shared_ptr<const RaceWorld::Saved> RaceWorld::save_state() const {
    if (!playing_ || !player_ || !session_ || sim_ != session_.get()) return nullptr;
    return std::make_shared<const Saved>(*this);
}

size_t RaceWorld::saved_bytes(const Saved& s) { return s.bytes; }

bool RaceWorld::load_state(const Saved& s) {
    if (!playing_ || !player_ || !session_ || sim_ != session_.get() || bool(field_) != s.field.has_value() || bool(pits_) != s.pits.has_value())
        return false;
    put_back(s);
    *player_ = *s.player;
    clear_effects();
    return true;
}

std::shared_ptr<const RaceWorld::Saved> RaceWorld::save_live_state() const {
    if (playing_ || !session_ || sim_ != session_.get()) return nullptr;
    auto s = std::make_shared<Saved>(*this);
    s->smoke = impl_->smoke.state(), s->particles = particles_payload();
    return s;
}

bool RaceWorld::load_live_state(const Saved& s) {
    if (playing_ || !s.smoke || !session_ || sim_ != session_.get() || bool(field_) != s.field.has_value() || bool(pits_) != s.pits.has_value()) return false;
    put_back(s);
    impl_->vol_spray.clear();
    impl_->smoke.set_state(*s.smoke);
    restore_particles(s.particles);
    return true;
}

void RaceWorld::put_back(const Saved& s) {
    *session_ = s.session;
    if (field_) *field_ = *s.field;
    if (pits_) *pits_ = *s.pits;
    setup_.entries = s.setup.entries, setup_.bspec_book = s.setup.bspec_book, setup_.bspec_course_marks = s.setup.bspec_course_marks;
    overrides_ = s.overrides, choices_ = s.choices, commands_ = s.commands, computer_player_ = s.computer_player;
    played_ = s.played, played_check_ = s.played_check;
    ended_ = s.ended, taken_ = s.taken, pace_kmh_ = s.pace_kmh, pit_asked_ = s.pit_asked, service_ = s.service;
    service_on_ = s.service_on, bspec_driven_ = s.bspec_driven, player_ps_ = s.player_ps, soft_ = s.soft, oil_from_ = s.oil_from;
    gadget_bodies_ = s.gadget_bodies, gadget_hits_ = s.gadget_hits;
    set_animations(s.animations);
    impl_->pit_sounds.clear();
    if (impl_->pit_scene && s.pit_scene) impl_->pit_scene->set_running(*s.pit_scene);
    if (impl_->license_scene && s.license) impl_->license_scene->set_running(*s.license);
}

void RaceWorld::check_steps(bool on) {
    checking_ = on;
    if (!on) checked_.clear();
}

// The step just played against the same step of the run (its cars' places as kept while it ran, when they were).
void RaceWorld::check_played_step() {
    const std::span<const race::CarState> now = cars();
    if (!checking_ || now.empty() || played_check_.apart_step || played_check_.compared >= played_checked_.size() / now.size()) return;
    const size_t base = played_check_.compared * now.size();
    ++played_check_.compared;
    for (size_t i = 0; i < now.size() && base + i < played_checked_.size(); ++i)
        if (std::memcmp(&now[i].position, &played_checked_[base + i], sizeof(race::Vec3)) != 0) {
            const race::Vec3& was = played_checked_[base + i];
            played_check_.apart_step = played_, played_check_.car = i;
            played_check_.metres = std::hypot(now[i].position.x - was.x, now[i].position.y - was.y, now[i].position.z - was.z);
            LOG_WARN("Drive: the replay's step %zu has car %zu %.6f m from its place in the run", played_, i, double(played_check_.metres));
            return;
        }
}

void RaceWorld::play_to_end() {
    while (play_step()) {}
}

void RaceWorld::apply(race::LogOp op, race::ByteReader& p) {
    using race::LogOp;
    const auto car = [&p]() { return size_t(u32(p.s32v())); };
    switch (op) {
    case LogOp::Step: break;
    case LogOp::SetBackCrossings: { const size_t c = car(); set_back_crossings(c, u8(p.s32v())); break; }
    case LogOp::SetCrossings: { const size_t c = car(); set_crossings(c, p.s32v()); break; }
    case LogOp::SetRank: { const size_t c = car(); set_rank(c, p.s32v()); break; }
    case LogOp::CountRolling: count_rolling(car()); break;
    case LogOp::FinishCar: { const size_t c = car(); const int mode = p.s32v(); finish_car(c, mode, p.s32v() != 0); break; }
    case LogOp::ReleaseStart: release_start(car()); break;
    case LogOp::Command: { const size_t c = car(); const int pace = p.s32v(); command(c, pace, p.s32v() != 0); break; }
    case LogOp::Pit: pit(car()); break;
    case LogOp::PitOffer: pit_offer(car()); break;
    case LogOp::PitWait: pit_wait(car()); break;
    case LogOp::PitChoose: {
        const size_t c = car();
        const u8 front = u8(p.s32v()), rear = u8(p.s32v());
        pit_choose(c, front, rear, p.s32v() != 0);
        break;
    }
    case LogOp::SetDrivingMode: set_driving_mode(p.s32v() != 0); break;
    case LogOp::FinishRun: { const size_t c = car(); const bool test = p.s32v() != 0; finish_car(c, test, p.s32v()); break; }
    case LogOp::PitCommand: { const size_t c = car(); pit_command(c, p.s32v() != 0); break; }
    case LogOp::Resume: {
        replay::RecorderState st;
        const ByteSpan car = p.bytes(p.d.size() - p.at);
        st.car.assign(car.begin(), car.end());
        resume(st);
        break;
    }
    case LogOp::PitsByRecord: pits_by_record(); break;
    case LogOp::RefuelBegun: refuel_begun(car()); break;
    case LogOp::StopRefuel: stop_refuel(car()); break;
    case LogOp::LicenseResult: license_result(p.s32v() != 0); break;
    case LogOp::StandCar: {
        const size_t c = car();
        const float x = p.f(), z = p.f();
        stand_car(c, x, z, p.f());
        break;
    }
    case LogOp::SetPlayer: {
        const size_t player = car();
        PlayerChoice ch;
        ch.automatic = p.u8v(), ch.asm_on = p.u8v(), ch.tcs_on = p.u8v(), ch.wheel_aid = p.u8v(), ch.wheel_lock = p.u8v();
        ch.wheel_strength = gt3r::s16(p.u16v()), ch.wheel_assist = gt3r::s16(p.u16v());
        set_player(ch, player);
        break;
    }
    case LogOp::SetEquipment: {
        const size_t c = car();
        sim::Equipment eq;
        const ByteSpan b = p.bytes(eq.bytes.size());
        std::copy(b.begin(), b.end(), eq.bytes.begin());
        const u64 f = p.u32v() | u64(p.u32v()) << 32, g = p.u32v() | u64(p.u32v()) << 32;
        eq.grip_front = db::PartId(f), eq.grip_rear = db::PartId(g);
        set_equipment(c, eq);
        break;
    }
    case LogOp::SetCondition: {
        const size_t e = car();
        std::optional<std::array<u8, 0x20>> c;
        if (p.u8v()) {
            c.emplace();
            const ByteSpan b = p.bytes(c->size());
            std::copy(b.begin(), b.end(), c->begin());
        }
        set_condition(e, c);
        break;
    }
    case LogOp::SetComputerPlayer: set_computer_player(p.s32v() != 0); break;
    case LogOp::SetBspecBook: {
        std::array<u16, 3 * 64> book{};
        for (u16& v : book) v = p.u16v();
        std::array<u8, 8> marks{};
        const ByteSpan b = p.bytes(marks.size());
        std::copy(b.begin(), b.end(), marks.begin());
        set_bspec_book(book, marks);
        break;
    }
    case LogOp::SetGearbox: {
        const size_t player = car();
        set_gearbox(p.u8v() != 0, player);
        break;
    }
    }
}

void RaceWorld::load_driving_line(ByteSpan set, const std::string& name) {
    if (app_.gpu()) course_->load_driving_line(*app_.gpu(), set, name);
}
float RaceWorld::lap_length() const { return course_->road().length; }

int RaceWorld::gadget_contacts(size_t i) const {
    const std::vector<int>& c = gadget_bodies_.contacts();
    return i < c.size() ? c[i] : 0;
}

float RaceWorld::gadget_impulse(size_t i) const {
    const std::vector<float>& j = gadget_bodies_.impulses();
    return i < j.size() ? j[i] : 0.0f;
}

float RaceWorld::car_top_speed(size_t i) const {
    return session_ && i < car_visuals_.size() ? session_->record(i).p.top_speed.host() : 0.0f;
}

bool RaceWorld::car_rev_dial(size_t i, float& red_line, float& dial_maximum) const {
    if (!session_ || i >= car_visuals_.size()) return false;
    const sim::ParamBlock& p = session_->params(i);
    if (!p.b(0x1074) || !p.b(0x1075)) return false;
    red_line = float(p.b(0x1074)) * 100.0f, dial_maximum = float(p.b(0x1075)) * 1000.0f;
    return true;
}

gt3r::ee::F RaceWorld::car_max_speed(size_t i) const {
    if (!session_ || i >= car_visuals_.size()) return gt3r::ee::F();
    const auto& c = session_->record(i);
    return c.max_speed < c.speed_abs ? c.speed_abs : c.max_speed; // (vf23 0x3F6C30: with the speed now)
}

void RaceWorld::arm_bspec(const sim::Program& program) {
    // The driver's record of the book for the car's class (0x468710) and its skill from it (0x468C50).
    const int k = sim::ai::bspec_class(gt3r::ee::F(session_->rating(0)));
    // (the skill weighs the record's course marks where the race's course flag is set: cond + 0xCBE7, the
    // start code's second digit, 0x34C7E0; without marks they are 0)
    const bool course_flag = race::start_code_digit(race::course_start(*app_.db(), setup_.course).code, 1) > 0;
    const std::array<u8, 0x40> rec = setup_.bspec_info ? *setup_.bspec_info : menu::bspec::race_record(setup_.bspec_book, k, setup_.bspec_course_known ? setup_.bspec_course_marks.data() : nullptr);
    field_->set_bspec_record(0, rec, k);
    if (const std::optional<sim::ai::BSpecSkill> sk =
            sim::ai::bspec_skill(sim::ai::BSpecTables::load(program), sim::ai::BSpecRecord::from_bytes(rec.data()), gt3r::ee::F(session_->rating(0)), course_flag))
        field_->set_bspec_skill(0, sk->corner, sk->brake, sk->alongside);
    bspec_driven_ = true;
}

int RaceWorld::aspec_points(bool mission) const {
    if (!session_) return 0;
    std::vector<gt3r::ee::F> ratings;
    for (size_t i = 0; i < car_visuals_.size(); ++i) ratings.push_back(gt3r::ee::F(session_->rating(i)));
    // (0x445E20: the DRIVETRAIN row's +0x10, 2 four wheel drive; 0x447550: the COURSE row's +0x10)
    bool loose = race::course_start(*app_.db(), setup_.course).kind == 2;
    if (const db::PartId train = session_->equipment(0).part(sim::Equipment::Drivetrain); loose && train != db::kNoPart)
        if (const db::Table* t = app_.db()->table("DRIVETRAIN"))
            if (const ByteSpan r = t->row(db::part_row_id(train)); r.size() > 0x10) loose = r[0x10] != 2;
    return race::aspec_points(ratings, 0, mission, loose);
}

void RaceWorld::set_driving_mode(bool bspec) {
    const LogScope log(*this, race::LogOp::SetDrivingMode, {bspec});
    if (!field_ || !session_ || !program_ || computer_player_ == bspec) return;
    computer_player_ = bspec;
    if (bspec && !bspec_driven_) arm_bspec(*program_);
    field_->set_control(0, bspec ? 1 : 0);
    session_->set_shift_factor(0, field_->shift_factor(0));
}

std::optional<std::array<u8, 0x40>> RaceWorld::bspec_record(size_t car) const {
    if (!field_ || car != 0 || !bspec_driven_) return std::nullopt;
    return field_->bspec_record(car);
}

int RaceWorld::bspec_class(size_t car) const { return session_ && car < car_visuals_.size() ? sim::ai::bspec_class(gt3r::ee::F(session_->rating(car))) : 0; }

int RaceWorld::suggested_gear(size_t i) const {
    // The car's driver's suggestion (0x469E58) and the gearbox's gear for its speed (0x36BF68); -1 none.
    if (!field_ || !session_ || i >= car_visuals_.size()) return -1;
    const sim::ai::Field::Suggestion sg = field_->suggestion(i);
    return sg.on ? session_->gear_for_speed(i, sg.speed) : -1;
}

int RaceWorld::forward_gears(size_t i) const {
    return session_ && i < session_->cars().size() ? session_->record(i).p.d.gears : 7;
}

bool RaceWorld::clutch_pedal_works(size_t i) const {
    if (!session_ || i >= session_->cars().size()) return false;
    const auto& p = session_->record(i).p.d; // (the kind and layout as the step has them, Prologue's too)
    return !(gt3r::u8(p.kind - 1) < 4) && p.layout != 7 && session_->gt4_record(i).drive.d.x13 != 4;
}

bool RaceWorld::suggested_gear_blinks(size_t i) const {
    return field_ && session_ && i < car_visuals_.size() && field_->suggestion(i).firm;
}

bool RaceWorld::shift_lamp(size_t i) const {
    // (0x3F3758 also lights it for the byte F +0x625, ❓ not identified.)
    if (!session_ || i >= car_visuals_.size()) return false;
    const auto& rec = session_->record(i);
    return s32(rec.rpm) > s32(rec.p.d.up_rpm);
}

std::optional<RaceWorld::PitOffer> RaceWorld::pit_offer(size_t car) {
    const LogScope log(*this, race::LogOp::PitOffer, {s32(car)}); // (it takes the menu's request in)
    if (!pits_ || car >= pit_asked_.size()) return std::nullopt;
    const sim::ai::PitCar& c = pits_->car(car);
    const bool asked = (c.service & 0x10) != 0, was = std::exchange(pit_asked_[car], asked) != 0;
    if (!asked || was) return std::nullopt;
    return PitOffer{(c.service & 4) != 0, (c.service & 8) != 0, field_ && field_->control(car) == 1};
}

bool RaceWorld::pit_offer_over(size_t car) const {
    if (!pits_ || car >= pit_asked_.size()) return true;
    const sim::ai::PitCar& c = pits_->car(car);
    return !(c.flags & 0x10) || c.x64C == 1;
}

void RaceWorld::pit_wait(size_t car) {
    const LogScope log(*this, race::LogOp::PitWait, {s32(car)});
    if (!pits_ || car >= pit_asked_.size()) return;
    sim::ai::PitCar& c = pits_->car(car);
    c.x64C = c.x64C <= 0 ? -1 : 0;
}

int RaceWorld::fitted_tire(size_t car, int axle) const {
    if (!tires_fitted_ || car >= pit_asked_.size()) return -1;
    const std::pair<int, int> t = tires_fitted_(car);
    return axle == 0 ? t.first : t.second;
}

std::vector<int> RaceWorld::pit_tire_kinds(size_t car, int axle) const {
    // 0x441300 (Japan's 0x439B88, the same): a kind's class, 0 for kinds 0 .. 5, 1 for 6 .. 10, 2 for 11, 3 for 12 (its
    // switch's branches; the table of them, 0x6A69E0, is the code's, not a value served by sim::Program).
    constexpr int kKinds = 13;
    auto class_of = [](int k) { return k <= 5 ? 0 : k <= 10 ? 1 : k == 11 ? 2 : 3; };
    const int own = fitted_tire(car, axle);
    if (own < 0 || own >= kKinds || !program_) return {};
    std::vector<int> out;
    for (int k = 0; k < kKinds; ++k)
        if (class_of(k) == class_of(own)) out.push_back(k);
    return out;
}

std::array<int, 3> RaceWorld::signs(size_t i) const {
    std::array<int, 3> out{};
    if (!session_ || i >= car_visuals_.size()) return out;
    const sim::rules::AidExtra& a = session_->gt4_record(i).aids;
    const int aid = std::max(a.ascc_status, a.tcs_status);
    out[0] = aid == 2 ? 3 : aid == 1 ? 1 : 0;
    const auto& c = session_->record(i);
    out[1] = c.handbrake.host() > 0.25f ? 2 : 0;
    if (program_ && program_->known() && !oil_from_) oil_from_ = sim::condition_limits(*program_).oil_from.host(); // (Gran Turismo 4's static block)
    out[2] = oil_from_ && c.oil.host() >= *oil_from_ ? 2 : 0;
    return out;
}

std::shared_ptr<const gt3r::overlay::CourseSheet> RaceWorld::course_sheet(std::span<const float> sectors, float goal) const {
    race::CourseSheetRace r;
    const race::StartRace& start = start_race();
    r.way = start.way;
    if (r.way == 2) return nullptr;
    r.sectors.assign(sectors.begin(), sectors.end());
    r.goal = goal;
    if (start.section_start >= 1) r.start = start.section_start;
    // (the drag strips and slaloms cut from a circuit keep its stop line)
    r.pits = pits_ && pits_->available() && race::course_start(*app_.db(), setup_.course).pits;
    if (field_) r.lines = &field_->lines();
    if (session_) return race::course_sheet(session_->ground(), r);
    return race::course_sheet(sim::RoadGround(course_->road()), r);
}

int RaceWorld::pit_stage(size_t car) const {
    if (!pits_ || !field_ || car >= pit_asked_.size()) return 0;
    const sim::ai::PitCar& c = pits_->car(car);
    const int kind = field_->kind(car);
    if (kind == 0 || !(c.flags & 0x10)) return 0;
    if (kind == 2) return 1;
    if (kind == 4) return 5;
    if (kind != 3) return 0;
    if (c.hold == 0) return c.service ? 1 : 5;
    return c.hold == 0x2D1 ? 1 : c.hold >= 0x285 ? 2 : c.hold >= 0x3C ? 3 : 4;
}

void RaceWorld::pit_command(size_t car) { pit_command(car, !pit_requested(car)); }

Bytes RaceWorld::car_record() const {
    if (!session_) return {};
    Bytes b(0x10A0, 0);
    sim::store_car_record(session_->whole_record(0), b);
    if (field_) field_->store_plan(0, b);
    return b;
}

bool RaceWorld::resume(const replay::RecorderState& state) {
    race::ByteWriter b;
    b.bytes(state.car);
    const LogScope log(*this, race::LogOp::Resume, b);
    if (!session_) return false;
    sim::Record r = session_->whole_record(0);
    sim::load_car_record(r, state.car);
    if (field_ && r.car.driver_kind != 1) field_->release_rolling(0); // (1: a license test's car still held on its moving start)
    session_->load_moment(0, r.car, r.x);
    if (field_) field_->load_plan(0, state.car); // (where the car stands now)
    if (!pace_kmh_.empty()) pace_kmh_[0] = 0;
    return true;
}

// The pit's crew (race/pit_scene.h), on a course with a pit to stop in.
void RaceWorld::open_pit_scene() {
    Impl& m = *impl_;
    m.pit_sounds.clear();
    m.pit_shown = 0;
    if (!m.pit_scene && app_.gpu() && field_ && field_->lines().has(sim::ai::CourseLines::kPitStop)) {
        const std::optional<Bytes> file = read_pit_file(*app_.vfs(), "pit/pit_001");
        if (!file) return;
        try {
            m.pit_scene = std::make_unique<race::PitScene>(app_.gpu(), *file);
        } catch (const std::exception& e) {
            LOG_WARN("Drive: no pit crew (%s)", e.what());
            return;
        }
        for (size_t i = 0; i < m.pit_sizes.size(); ++i) m.pit_scene->set_car(i, m.pit_sizes[i]);
        if (const gt3r::race::SunParams& env = course_->env(); env.has_shadow) m.pit_scene->set_shadow_shear(shadow_shear(env));
    }
    if (m.pit_scene) m.pit_scene->reset();
}

void RaceWorld::step_pit_scene() {
    Impl& m = *impl_;
    m.pit_sounds.clear(); // a seek can run many steps without presenting any of them
    if (!m.pit_scene || !pits_ || !field_) return;
    const std::span<const race::CarState> now = sim_->cars();
    const auto& stop = field_->lines().line(sim::ai::CourseLines::kPitStop);
    m.pit_cars.resize(std::min(now.size(), car_visuals_.size()));
    for (size_t i = 0; i < m.pit_cars.size(); ++i) {
        race::PitScene::Car& c = m.pit_cars[i];
        const sim::ai::PitCar& pc = pits_->car(i);
        c.stage = pits_->in_stretch(i, field_->lines().lap()) ? pit_stage(i) : 0;
        if (const int was = m.pit_scene->stage(i); was != c.stage)
            LOG_INFO("Drive: car %zu's pit stop: stage %d to %d (service %03X, hold %03X)", i, was, c.stage, pc.service, pc.hold);
        c.kind = u8(field_->kind(i));
        c.service = pc.service;
        c.refuelling = refuelling(i);
        race::PitScene::place_car(c, *car_visuals_[i], now[i]);
        // Its box: the point of the stop line the car stops at.
        c.has_box = pc.box >= 0 && size_t(pc.box) < stop.size();
        if (c.has_box) {
            const sim::ai::LinePoint& p = stop[size_t(pc.box)];
            c.box = {p.x, p.height, -p.y}, c.box_heading = p.heading;
            // The pit's stand: the course's nearest pit stop, else the box itself (0x3CB070).
            c.gantry = c.box, c.gantry_heading = c.box_heading;
            float best = -1;
            for (const course::Runway::Place& at : course_->road().pit_stops) {
                const RVec d{at.pos.x - c.box.x, at.pos.y - c.box.y, at.pos.z - c.box.z};
                if (best >= 0 && !(render::dot(d, d) < best)) continue;
                best = render::dot(d, d);
                c.gantry = {at.pos.x, at.pos.y, at.pos.z}, c.gantry_heading = at.heading + 3.1415f;
            }
        }
    }
    m.pit_scene->step(m.pit_cars, m.pit_shown, setup_.rate.length(), [&](const char* name) { m.pit_sounds.push_back(name); });
}

// The license test's staff (race/license_scene.h): set up as the test starts, the men placed by the test car's seat and front wheels.
void RaceWorld::open_license_scene() {
    Impl& m = *impl_;
    std::vector<course::Runway::Place> places;
    if (setup_.conductor == race::Conductor::License && setup_.section >= 0 && car_visuals_.size() < 2 && session_ && app_.gpu() && !course_->road().gtrw) {
        const std::vector<race::RoadSection> sections = race::road_sections(course_->section(course::kSlotRunway));
        if (size_t(setup_.section) < sections.size()) places = sections[size_t(setup_.section)].staff;
    }
    if (!places.empty() && !m.license_scene) {
        if (const std::optional<Bytes> file = read_pit_file(*app_.vfs(), "pit/license_001")) try {
                m.license_scene = std::make_unique<race::LicenseScene>(app_.gpu(), *file);
                if (const gt3r::race::SunParams& env = course_->env(); env.has_shadow) m.license_scene->set_shadow_shear(shadow_shear(env));
            } catch (const std::exception& e) {
                LOG_WARN("Drive: no license staff (%s)", e.what());
            }
    }
    if (!m.license_scene) return;
    // The front wheels across and along the car as it stands (0x344AA8, 0x344C08).
    race::LicenseScene::CarSizes sizes = m.license_sizes;
    if (!places.empty()) {
        race::PitScene::Car c;
        race::PitScene::place_car(c, *car_visuals_[0], sim_->cars()[0]);
        for (int w = 0; w < 2; ++w) sizes.wheel_x[w] = c.hub[w].x, sizes.wheel_z[w] = c.hub[w].z;
    }
    m.license_scene->start(places, sizes, [road = &course_->road()](float x, float z, float& y, RVec* normal) {
        int t = -1;
        if (!road->height_at(x, z, 1000, y, &t)) return false;
        // The road triangle's plane (0x409B68).
        if (normal && t >= 0 && size_t(t) < road->triangles.size()) {
            const auto& tri = road->triangles[size_t(t)];
            const auto p = [&](int k) { const auto& v = road->vertices[tri.v[size_t(k)]].pos; return RVec{v.x, v.y, v.z}; };
            RVec n = render::cross(p(1) - p(0), p(2) - p(0));
            if (n.y < 0) n = n * -1.0f;
            if (const float l = render::length(n); l > 0) *normal = n * (1 / l);
        }
        return true;
    });
    if (m.license_scene->on())
        LOG_INFO("Drive: the license staff at (%.2f, %.2f), %zu places", double(m.license_scene->place().x), double(m.license_scene->place().z), places.size());
}

void RaceWorld::step_license_scene() {
    Impl& m = *impl_;
    if (!m.license_scene || !m.license_scene->on()) return;
    const int was = m.license_scene->state();
    // The men at the stopping place: the test car put there at the scene's heading (0x3FAB10).
    if (m.license_scene->step(setup_.rate.length())) {
        const RVec& at = m.license_scene->place();
        stand_car(0, at.x, at.z, m.license_scene->heading());
        LOG_INFO("Drive: the license staff come out (%s)", m.license_scene->result() == 1 ? "passed" : "slower than the targets");
    }
    if (m.license_scene->state() != was) LOG_INFO("Drive: the license staff's state %d", m.license_scene->state());
}

void RaceWorld::set_license_scene_shown(bool on) { impl_->license_live = on; }

void RaceWorld::license_result(bool passed) {
    const LogScope log(*this, race::LogOp::LicenseResult, {passed});
    if (impl_->license_scene) impl_->license_scene->set_result(passed);
}

bool RaceWorld::license_camera(race::ViewPose& out, bool before) const {
    const Impl& m = *impl_;
    race::LicenseScene::CameraShot shot;
    if (!m.license_scene || !m.license_scene->on() || !m.license_scene->camera(shot, before)) return false;
    out = {};
    out.eye = shot.eye, out.view = shot.view, out.fov = shot.angle;
    return true;
}

float RaceWorld::license_brightness() const { return impl_->license_scene && impl_->license_scene->on() ? impl_->license_scene->brightness() : 1.0f; }
int RaceWorld::license_state() const { return impl_->license_scene && impl_->license_scene->on() ? impl_->license_scene->state() : -1; }
int RaceWorld::license_outcome() const { return impl_->license_scene && impl_->license_scene->on() ? impl_->license_scene->result() : 0; }

int RaceWorld::pit_leaving_view(size_t car) const {
    const Impl& m = *impl_;
    const int view = m.pit_scene && car < car_visuals_.size() ? m.pit_scene->leaving_view(car) : -1;
    if (view <= 0) return view;
    const std::vector<race::CameraMount>& mounts = car_visuals_[car]->mounts();
    return size_t(view) < mounts.size() && mounts[size_t(view)].flags != 0 ? view : 0; // (a place the car does not have: in the car)
}

bool RaceWorld::pit_camera(size_t car, race::ViewPose& out, bool before, int* cut) const {
    const Impl& m = *impl_;
    race::PitScene::CameraShot shot;
    if (!m.pit_scene || !m.pit_scene->camera(car, shot, before)) return false;
    if (cut) *cut = shot.shot;
    out = {};
    out.eye = shot.eye, out.view = shot.view, out.fov = shot.angle;
    return true;
}

bool RaceWorld::refuel_begun(size_t car) {
    const LogScope log(*this, race::LogOp::RefuelBegun, {s32(car)}); // (it takes the refuelling's start in)
    if (!pits_ || car >= pit_asked_.size() || !(pits_->car(car).service & 0x20)) return false;
    pits_->car(car).service ^= 0x20;
    return true;
}

bool RaceWorld::refuelling(size_t car) const {
    if (!pits_ || car >= pit_asked_.size()) return false;
    const sim::ai::PitCar& c = pits_->car(car);
    return (c.service & 0x100) && u32(c.hold - 0x5A) < 0x22C;
}

float RaceWorld::fuel_share(size_t i) const {
    if (!session_ || i >= car_visuals_.size()) return 1.0f;
    const float tank = session_->tank(i);
    return tank > 0 ? std::clamp(session_->fuel(i) / tank, 0.0f, 1.0f) : 1.0f;
}

std::optional<float> RaceWorld::nitrous_share(size_t i) const {
    if (!session_ || !session_->gt4_rules() || i >= session_->cars().size()) return std::nullopt;
    const auto& fuel = session_->gt4_record(i).drive.fuel;
    const float capacity = fuel.nitrous_stock.host();
    if (capacity <= 0 || fuel.nitrous_share.host() <= 0) return std::nullopt;
    return std::clamp(fuel.nitrous_left.host() / capacity, 0.0f, 1.0f);
}

int RaceWorld::penalty_seconds(size_t i) const { return session_ && i < car_visuals_.size() ? session_->penalty_seconds(i) : 0; }

void RaceWorld::aid_status(size_t i, u8& asm_status, u8& tcs_status) const {
    asm_status = tcs_status = 0;
    if (!session_ || i >= car_visuals_.size()) return;
    asm_status = u8(session_->record(i).ascc_status), tcs_status = u8(session_->record(i).tcs_status);
}

std::shared_ptr<const gt3r::overlay::CarSheet> RaceWorld::car_sheet(size_t i) const {
    namespace ex = gt3r::sim::exact;
    if (!session_ || i >= car_visuals_.size()) return nullptr;
    const ex::Params& p = session_->record(i).p;
    if (!session_->gt4_rules()) // (Prologue's, whose cars keep the engine's own blocks)
        return gt3r::overlay::car_sheet(p.e, p.d, p.mass.host(), [&](float w) {
            const ex::F omega(w);
            return ex::power_cap(p.e, ex::lookup_bisect(p.e.torque, omega), omega).host();
        });
    const sim::rules::DriveExtra& x = session_->gt4_record(i).drive;
    return gt3r::overlay::car_sheet(x.e, x.d, p.mass.host(), [&](float w) {
        const ex::F omega(w), t = ex::lookup_bisect(x.e.torque, omega);
        return (x.e.power_cap_on ? sim::rules::power_capped(t, omega, x.e.power_cap, x.e.power_cap_soft) : t).host();
    });
}

void RaceWorld::rev_marks(size_t i, float& limit, float& shift) const {
    limit = shift = 0;
    if (!session_ || i >= car_visuals_.size()) return;
    limit = float(session_->record(i).p.e.rev_limit), shift = float(session_->record(i).p.d.up_rpm);
}

float RaceWorld::car_mass(size_t i) const {
    // The parameter block's mass, P +0x48 (what the license rule 0x35FE80 divides a wall hit by).
    return session_ && i < car_visuals_.size() ? session_->record(i).p.mass.host() : 0.0f;
}

namespace {

// A car's axes (right, up, back: the columns) as a quaternion.
race::posture::Quat turn_of(const race::CarState& c) {
    const float m[3][3] = {{c.right.x, c.up.x, -c.forward.x}, {c.right.y, c.up.y, -c.forward.y}, {c.right.z, c.up.z, -c.forward.z}};
    float w, x, y, z;
    if (const float t = m[0][0] + m[1][1] + m[2][2]; t > 0) {
        const float s = std::sqrt(t + 1) * 2;
        w = s / 4, x = (m[2][1] - m[1][2]) / s, y = (m[0][2] - m[2][0]) / s, z = (m[1][0] - m[0][1]) / s;
    } else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) {
        const float s = std::sqrt(1 + m[0][0] - m[1][1] - m[2][2]) * 2;
        w = (m[2][1] - m[1][2]) / s, x = s / 4, y = (m[0][1] + m[1][0]) / s, z = (m[0][2] + m[2][0]) / s;
    } else if (m[1][1] > m[2][2]) {
        const float s = std::sqrt(1 + m[1][1] - m[0][0] - m[2][2]) * 2;
        w = (m[0][2] - m[2][0]) / s, x = (m[0][1] + m[1][0]) / s, y = s / 4, z = (m[1][2] + m[2][1]) / s;
    } else {
        const float s = std::sqrt(1 + m[2][2] - m[0][0] - m[1][1]) * 2;
        w = (m[1][0] - m[0][1]) / s, x = (m[0][2] + m[2][0]) / s, y = (m[1][2] + m[2][1]) / s, z = s / 4;
    }
    using F = race::posture::F;
    return {F(x), F(y), F(z), F(w)};
}

// The first n cars in the order the cars' pass draws them (RacePS2Base::vf112 0x340950, the race
// view's and, through vf120, the mirror's): far to near, by each car's position along the view's
// direction (the camera's vf9: its -z axis), the largest first. Each car's passes are drawn in
// model order (DrawItem::model_order), its glass leaving its depth, so the cars behind come first (the ghost too).
std::vector<size_t> far_to_near(std::span<const race::CarState> cars, size_t n, const RVec& forward) {
    std::vector<size_t> order(n);
    std::vector<float> d(n);
    for (size_t i = 0; i < n; ++i) {
        order[i] = i;
        d[i] = render::dot(RVec{cars[i].position.x, cars[i].position.y, cars[i].position.z}, forward);
    }
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return d[a] > d[b]; });
    return order;
}

} // namespace

// Smoke and dust from the wheels for a step: each wheel's puff as strong as the simulation's smoke and dust measure
// (WheelState::smoke: the program's wheel +0xBC, from its sliding and, on loose ground, its speed). A car without
// that measure puffs where a tire slides and on a loose or wet surface by its speed. The kind of puff is the
// course's, by the surface under the wheel.
void RaceWorld::present(std::span<const race::CarState> cars, std::span<const audio::SoundListener> cameras, bool live) {
    impl_->more_cameras.assign(cameras.begin() + (cameras.empty() ? 0 : 1), cameras.end());
    present(cars, cameras.empty() ? nullptr : &cameras[0], 0, live);
    impl_->more_cameras.clear();
}
void RaceWorld::present(std::span<const race::CarState> cars, const audio::SoundListener* camera, int target, bool live, const sim::Session* heard) {
    Impl& m = *impl_;
    m.live_cars = live;
    effects_.step();
    if (camera && m.sound) {
        const Uint64 start = SDL_GetTicksNS();
        m.sound->set_more_cameras(m.more_cameras);
        if (live && session_) m.sound->update(*session_, *camera, target);
        else if (heard) m.sound->update(*heard, *camera, target);
        else m.sound->update(cars, *camera, target);
        // In the race, acknowledge the stop's "tires on" bit (0x3CFA98 through 0x35BE38). Playback only reads it.
        if (live && pits_ && target >= 0 && size_t(target) < car_visuals_.size()) pits_->car(size_t(target)).service &= u16(~0x200);
        const bool hear_pit = (live || playing_) && target == m.pit_shown && m.pit_scene;
        if (hear_pit)
            for (const char* name : m.pit_sounds) m.sound->pit_effect(name);
        m.sound->refueling(hear_pit && m.pit_scene->hose());
        gt3r::hitch::work.sound_ms += double(SDL_GetTicksNS() - start) / 1e6;
    }
    // A mod course's weather sounds: the rain's hiss while the race's sound plays, a peal of thunder for each strike whose
    // thunder time the weather's clock passed since the last picture (none across a jump).
    if (m.weather_sound.loaded() && m.sound) {
        const double t = weather_seconds();
        if (t < m.weather_heard || t - m.weather_heard > 1.0) m.weather_heard = t;
        std::vector<float> thunder;
        if (m.weather.lightning)
            for (size_t k : m.lightning.thunder_between(m.weather_heard, t)) {
                const gt3r::race::LightningStrike& st = m.lightning.strike(k);
                thunder.push_back(0.45f + 0.55f * st.strength);
                LOG_INFO("Race: thunder of strike %zu (its flash at %.3f s, %d pulses, strength %.2f) at %.3f s", k + 1, st.t, st.pulses,
                         double(st.strength), t);
            }
        m.weather_heard = t;
        m.weather_sound.update(app_.audio().voices(), camera && !m.sound->paused(), 0.5f * m.weather.rain, thunder);
    }
    m.pit_sounds.clear();
    // The cars' own scripts (a pace car's light bar), each model once a step shown: a model's time runs on with its
    // draws (0x451110), the start's hold and the replays too.
    for (auto& [key, visual] : m.visuals_by_model)
        if (visual) visual->animate(setup_.rate.length());
    m.brake_ramps.resize(cars.size());
    for (size_t i = 0; i < cars.size(); ++i) m.brake_ramps[i] = Impl::ramp_step(m.brake_ramps[i], cars[i].brake_lamps);
    m.ghost_ramp = ghost_state_ ? Impl::ramp_step(m.ghost_ramp, ghost_state_->brake_lamps) : 0.0f;
    // The moving drivers' step: their cars' steering (the program's follower of 11.25 x the command).
    if (hand_speeds_)
        for (Impl::MovingDriver& d : m.drivers) {
            if (d.car >= cars.size()) continue;
            using F = race::posture::F;
            const F aim(-11.25f * 0.5f * (cars[d.car].wheels[0].steer + cars[d.car].wheels[1].steer)), dt(setup_.rate.length());
            d.follow_rate = d.follow_rate + (((aim - d.follow) * F(200.0f)) - (d.follow_rate * F(20.0f))) * dt;
            d.follow = d.follow + d.follow_rate * dt;
            // The car's place and turn (a quaternion of its axes).
            const race::CarState& car = cars[d.car];
            race::posture::DriverMotion motion;
            motion.pos = {F(car.position.x), F(car.position.y), F(car.position.z)};
            motion.velocity = {F(car.velocity.x), F(car.velocity.y), F(car.velocity.z)};
            motion.turn = turn_of(car);
            motion.roll = F(-std::atan2(car.right.y, car.up.y));
            // The gaze's: the front wheels' angle, the computer driver's aim (its x, -z; 🔎 at the car's own height, the
            // program's is the height where the car was put on the road) when the car has one.
            motion.front_wheels = F(-0.5f * (car.wheels[0].steer + car.wheels[1].steer)); // (the program's + is to the left)
            motion.co_driver = d.co_driver;
            if (field_ && d.car < field_->size()) {
                const sim::ai::Field::Probe p = field_->probe_get(d.car);
                if (!(p.aim_x == F(0.0f) && p.aim_y == F(0.0f))) motion.aim = race::posture::V3{p.aim_x, F(car.position.y), -p.aim_y};
            }
            // The gear change's inputs (a Gran Turismo 4 race's cars; the lever stays in a replay without its session).
            const sim::Session* sim_cars = live ? session_.get() : heard;
            if (sim_cars && d.car < sim_cars->cars().size() && sim_cars->gt4_rules()) {
                const gt3r::sim::exact::Car& rec = sim_cars->record(d.car);
                const sim::rules::DriveExtra& drive = sim_cars->gt4_record(d.car).drive;
                if (!d.gear_known) { // (0x385410 at the set-up; 0x402320 puts the lever at the gear's place, 0x350EB0 the shown speed at the rpm)
                    d.gear_known = true;
                    d.gear.layout = race::posture::gear_layout(db::part_row(*app_.db(), sim_cars->equipment(d.car).part(sim::Equipment::Gear)));
                    d.state.reset(d.cockpit, d.gear.layout, rec.gear);
                    d.shown_rpm.start(rec.rpm);
                }
                d.shown_rpm.step(rec.rpm, dt);
                race::posture::ShiftInputs si;
                si.rpm = gt3r::ee::to_int(d.shown_rpm.value), si.top = drive.d.gears, si.gear = rec.gear;
                si.throttle = rec.throttle_pedal, si.brake = rec.brake_pedal;
                const std::optional<F> target = live && field_ ? field_->least_target(d.car) : std::nullopt;
                si.suggested = target ? sim_cars->gear_for_speed(d.car, *target) : 0;
                si.up_rpm = sim::rules::up_shift_rpm(rec, drive);
                si.down_rpm = rec.gear >= 2 ? sim::rules::down_shift_rpm(rec, drive, rec.gear) : 0;
                d.gear.gear = rec.gear, d.gear.reach = race::posture::shift_reach(si), d.gear.start_hold = sim_cars->countdown() > 0;
                motion.gear = &d.gear;
            }
            d.state.step(d.cockpit, d.follow, dt, *hand_speeds_, &motion);
        }
    // Each car's moving parts by its values (RaceCarModel vf22 / vf31): the brake, the engine's speed as the race display
    // shows it (int(F +0x738)), the pedals (0: the cockpits that give them, styles 1 and 3, run the driver's gear change and
    // feet, not here).
    for (size_t i = 0; i < m.motions.size() && i < cars.size() && i < car_visuals_.size(); ++i)
        if (m.motions[i]) {
            race::CarVisual::MotionInput in;
            in.brake = cars[i].brake, in.brake_lamps = cars[i].brake_lamps;
            in.engine_rpm = std::trunc(cars[i].engine_rpm);
            for (size_t k = 0; k < 4; ++k) in.flaps[k] = cars[i].flaps[k], in.speed_parts[k] = cars[i].speed_parts[k];
            // The driver's seat's steering wheel and lever (vf31: a car with a driver; the record as this step left it).
            for (const Impl::MovingDriver& d : m.drivers)
                if (d.car == i && !d.co_driver) {
                    const race::posture::ModelBlock b = race::posture::model_block(d.cockpit, d.state.after, false);
                    in.steering_wheel = -b.wheel_angle.host();
                    if (b.lever)
                        for (size_t k = 0; k < 16; ++k) in.lever[k] = b.lever_matrix[k].host();
                }
            car_visuals_[i]->step_motion(*m.motions[i], setup_.rate.length(), in);
        }
    const course::Runway& road = course_->road();
    if (m.particles) {
        for (size_t c = 0; c < cars.size() && c < car_visuals_.size(); ++c)
            if (m.leaf_ground) m.particles->emit_leaves(cars[c], road);
        for (size_t c = 0; c < cars.size() && c < car_visuals_.size(); ++c) {
            const race::CarVisual& v = *car_visuals_[c];
            if (v.spark_points().empty()) continue;
            render::Mat4 ground;
            const bool on_road = v.ground_matrix(cars[c], ground, 0);
            m.particles->emit_sparks(cars[c], v.body_matrix(cars[c]), v.spark_points(), on_road ? &ground : nullptr, road);
        }
        m.particles->update();
    }
    if (!m.smoke.loaded()) return;
    bool want_vol_spray = false;
    const bool modern_gpu = app_.gpu() != nullptr && app_.gpu()->cinema_ready();
    if (modern_gpu && m.vol_spray.loaded()) {
        if (const race::CinemaEnvSwitches ce = race::cinema_env_switches(); ce.active) {
            want_vol_spray = ce.t4 && !ce.no_spray;
        } else {
            want_vol_spray = effect_settings_.use_volumetric_spray();
        }
    }
    if (want_vol_spray && !m.vol_spray_active) m.vol_spray.clear();
    m.vol_spray_active = want_vol_spray;
    if (want_vol_spray) m.vol_spray.begin_step();
    for (size_t c = 0; c < cars.size() && c < car_visuals_.size(); ++c) {
        const float radius_f = car_visuals_[c]->spec().tire_radius[0];
        const float radius_r = car_visuals_[c]->spec().tire_radius[1] > 0.1f ? car_visuals_[c]->spec().tire_radius[1] : radius_f;
        const RVec cvel{cars[c].velocity.x, cars[c].velocity.y, cars[c].velocity.z};
        const RVec cfwd{cars[c].forward.x, cars[c].forward.y, cars[c].forward.z};
        const RVec cright{cars[c].right.x, cars[c].right.y, cars[c].right.z};
        const RVec cup{cars[c].up.x, cars[c].up.y, cars[c].up.z};
        float car_ground_y = cars[c].position.y;
        int ground_cnt = 0;
        float ground_sum = 0.0f;

        for (int w = 0; w < 4; ++w) {
            const race::WheelState& ws = cars[c].wheels[w];
            if (!ws.on_ground) continue;
            const float radius = (w >= 2) ? radius_r : radius_f;
            // The wheel's emit (physics.md "The wheels' emits"): the hub's x and z on the ground under it, the point the leaves
            // take too; off the road, the tire's foot.
            RVec contact{ws.center.x - cars[c].up.x * radius, ws.center.y - cars[c].up.y * radius, ws.center.z - cars[c].up.z * radius};
            int surface = 0;
            float light = 1; // the sun's on the road there: a puff made in a shadow stays darker
            if (const std::optional<race::RoadPoint> g = race::road_point(road, ws.center.x, ws.center.z, ws.center.y + 1.0f)) {
                contact = {ws.center.x, g->height, ws.center.z};
                surface = g->material, light = g->light;
                if ((g->flags & 2) && surface == 0) surface = 12; // the wet road
            }
            ground_sum += contact.y;
            ++ground_cnt;
            const float speed = std::fabs(ws.spin_rate) * radius;
            float amount = ws.smoke;
            if (amount < 0) {
                amount = std::max(0.0f, ws.slip - 0.6f) * 1.25f;
                if (surface != 0) amount = std::max(amount, std::min(0.25f, speed / 120.0f) * (w >= 2 ? 1.0f : 0.5f));
            }
            // With the volumetric spray, the puffs only where the ground throws no spray (the course's smoke kinds).
            if (!(want_vol_spray && m.vol_spray.throws_spray(surface))) {
                if (effect_settings_.use_thick_original_spray() && amount > 0.0f) {
                    // Lightweight Original+ (Thick) smoke/spray: thicker emission + lateral puff for all surfaces
                    // (tire smoke, water spray, sand, grass, gravel, snow) without volumetric shader cost.
                    const float mult = (surface != 0) ? 1.85f : 1.65f;
                    const float boosted = std::min(2.0f, amount * mult);
                    m.smoke.emit(contact, surface, boosted, light, (w & 1) != 0);
                    if (amount > 0.10f) {
                        const float spread = (surface != 0) ? 0.18f : 0.14f;
                        const RVec side_off = cright * ((w & 1) != 0 ? spread : -spread);
                        m.smoke.emit(contact + side_off, surface, boosted * 0.88f, light, (w & 1) == 0);
                    }
                } else {
                    m.smoke.emit(contact, surface, amount, light, (w & 1) != 0);
                }
            }
            if (want_vol_spray) {
                const float cs = std::cos(ws.steer), sn = std::sin(ws.steer);
                const RVec wfwd = cfwd * cs + cright * sn;
                const RVec wright = cright * cs - cfwd * sn;
                m.vol_spray.set_wheel(c, w, contact, cvel, wfwd, wright, radius, speed, ws.slip_speed, ws.slip_angle,
                                      ws.travel, surface, amount, light);
            }
        }
        if (want_vol_spray) {
            if (ground_cnt > 0) car_ground_y = ground_sum / float(ground_cnt);
            const RVec bmin = car_visuals_[c]->bounds_min(), bmax = car_visuals_[c]->bounds_max();
            const render::Mat4 body = car_visuals_[c]->body_matrix(cars[c]);
            const RVec center = body.transform_point((bmin + bmax) * 0.5f);
            const RVec half_ext = (bmax - bmin) * 0.5f;
            m.vol_spray.set_car(c, center, cvel, cright, cup, cfwd, half_ext, car_ground_y);
        }
    }
    m.smoke.update(setup_.rate.length());
    if (want_vol_spray) m.vol_spray.end_step(setup_.rate.length());
}

void RaceWorld::step_mod_effects(const sim::Session* simulation) {
    Impl& m = *impl_;
    if (!m.mod_particles) return;
    if (!simulation || !simulation->gt4_rules() || !app_.overlays.effects_active()) {
        if (m.mod_particles->particles().active()) m.mod_particles->clear();
        return;
    }
    race::effect_contacts(simulation->bodies(), simulation->hits(), m.contacts);
    for (const auto& e : app_.overlays.contacts(m.contacts)) m.mod_particles->emit(e, course_->road());
    m.mod_particles->update();
}

Bytes RaceWorld::particles_payload() const {
    return impl_->particles ? photo::film::particles_payload(impl_->particles->particles()) : photo::film::no_particles();
}

void RaceWorld::restore_particles(const std::optional<Bytes>& payload) {
    if (!impl_->particles) return;
    impl_->particles->clear();
    if (impl_->mod_particles) impl_->mod_particles->clear();
    if (payload && !photo::film::read_particles(*payload, impl_->particles->particles())) LOG_WARN("Photo: the film's particles do not read");
}

void RaceWorld::clear_effects() {
    impl_->smoke.clear();
    impl_->vol_spray.clear();
    if (impl_->particles) impl_->particles->clear();
    if (impl_->mod_particles) impl_->mod_particles->clear();
}

void RaceWorld::quiet() {
    if (impl_->sound) impl_->sound->stop();
    impl_->weather_sound.stop(app_.audio().voices());
}

audio::RaceSound* RaceWorld::sound() { return impl_->sound.get(); }

const gt3r::render::DrawStats& RaceWorld::draw_stats() const { return impl_->views[0].view->stats(); }

namespace {

render::DrawOptions draw_options(const race::CourseScene& course, float far, bool gt4_lights) {
    const gt3r::race::SunParams& env = course.env();
    render::DrawOptions o;
    o.frustum_cull = true;
    o.sort_blended = true;
    o.far_clip = far;
    // The guard band's near plane is the projection's: the screen's 0.1 m (render() sets the camera's own).
    o.guard_near = race::kScreenNear;
    if (gt4_lights) race::use_gt4_light_model(o); // (Prologue's renderer keeps the shared one's)
    if (gt3r::platform::is_mobile()) o.spin_copy_gap = 3.0f; // (showroom wheels: half the turned copies)
    for (int i = 0; i < 3; ++i) o.clear[i] = 0;
    if (env.has_env) {
        // The course's fog: visibility = b + (1 - b) min(1, A / z) toward the fog color.
        o.fog = true;
        o.fog_gt3 = true;
        o.fog_start = std::max(env.fog_a, 0.0f);
        o.fog_max = std::clamp(1.0f - env.fog_b, 0.0f, 1.0f);
        for (int i = 0; i < 3; ++i) o.fog_color[i] = std::clamp(env.fog_rgb[size_t(i)], 0.0f, 1.0f);
        // The cars' lights and the panoramic reflection's factors.
        o.gt3_lighting = true;
        if (env.car_light_mask) env.day_car_lights(o);
        o.panorama[0] = env.panorama[0], o.panorama[1] = env.panorama[1];
    }
    const float* sky = course.sky_color();
    const float* ground = course.ground_color();
    for (int i = 0; i < 3; ++i) o.env_sky[i] = sky[i], o.env_horizon[i] = ground[i], o.env_ground[i] = ground[i];
    // The cars' reflection passes: weighted C0 + C1 min(cos, 0) with the course's C0 = Env0 +0x34 and C1 = +0x34 x +0x30 (put on the
    // passes' own rows: CarVisual's weigh_reflections); a pass without rows takes 1 + +0x30 min(cos, 0) here, at full strength.
    o.reflection_fresnel = 0.8f;
    if (const ByteSpan e0 = course.section(course::kSlotEnv); e0.size() >= 0x38) {
        float k;
        std::memcpy(&k, e0.data() + 0x30, 4);
        if (std::isfinite(k)) o.reflection_fresnel = std::clamp(k, 0.0f, 1.0f);
    }
    o.reflection_strength = 1.0f;
    return o;
}

// The light a car stands in, on its items from `first`.
void light_items(std::vector<render::DrawItem>& items, size_t first, const race::CarLight& light) {
    for (size_t k = first; k < items.size(); ++k) {
        std::copy(light.scale, light.scale + 3, items[k].light_scale);
        if (light.own) items[k].lights = &light.lights;
    }
}

// The brake ramp on a car's items from `first`: the lamp materials' light (their emission x the ramp, the body draw's
// tint D; docs/formats/model.md "Lamp materials"). Materials without the lamp flag take no part.
void set_lamp(std::vector<render::DrawItem>& items, size_t first, float ramp) {
    for (size_t k = first; k < items.size(); ++k) items[k].lamp = ramp;
}

// The ghost's items from `first`, see-through without a blend: each pass as a solid car's, its own hidden faces hidden, in half of
// each pixel's samples, the halves swapped each picture (DrawItem::half_samples). Without MSAA or on OpenGL ES: half the pixels
// by the ordered dither (DrawItem::fade, `share` of them). The showroom wheels' turned copies don't mix with either: the ghost is added with a step of 0.
void set_ghost_share(std::vector<render::DrawItem>& items, size_t first, float share, int picture) {
    for (size_t k = first; k < items.size(); ++k) items[k].fade = share, items[k].half_samples = u8(1 + (picture & 1));
}

} // namespace

// A car's moving drivers, posed once a picture.
void RaceWorld::Impl::add_drivers(std::vector<render::DrawItem>& out, size_t car, const race::CarState& s, const RVec& eye, const race::CarVisual::LodView* lod) {
    for (MovingDriver& d : drivers) {
        if (d.car != car || !d.visual->driver_shows(s, eye, lod)) continue;
        if (!d.posed) {
            namespace rp = race::posture;
            if (d.given) d.figure->set_skeleton(*d.given);
            else d.figure->pose(rp::driving_posture(d.cockpit, d.state.after, {}, {}, d.co_driver));
            d.posed = true;
        }
        d.figure->add_items(out, d.visual->body_matrix(s));
    }
}

std::optional<race::posture::Skeleton> RaceWorld::driver_skeleton(size_t car, size_t seat) const {
    if (car >= car_visuals_.size()) return std::nullopt;
    for (const Impl::MovingDriver& d : impl_->drivers)
        if (d.car == car && size_t(d.co_driver) == seat) {
            if (d.given) return d.given;
            if (d.posed) return d.figure->skeleton();
            namespace rp = race::posture;
            rp::PostureInput in = rp::driving_posture(d.cockpit, d.state.after, {}, {}, d.co_driver);
            rp::Skeleton sk = car_visuals_[car]->moving_driver()->skeleton();
            rp::solve(in.controls, sk, in.places, in.has_gaze ? &in.gaze : nullptr);
            return sk;
        }
    if (const race::posture::Skeleton* s = car_visuals_[car]->still_skeleton(seat)) return *s;
    return std::nullopt;
}

void RaceWorld::set_driver_skeleton(size_t car, size_t seat, const race::posture::Skeleton& s) {
    if (car >= car_visuals_.size()) return;
    for (Impl::MovingDriver& d : impl_->drivers)
        if (d.car == car && size_t(d.co_driver) == seat) d.given = s, d.posed = false;
    car_visuals_[car]->set_still_skeleton(seat, s);
}

// The car's pit crew and the wheels they have.
void RaceWorld::Impl::add_pit_crew(std::vector<render::DrawItem>& out, size_t car, const race::CarVisual& visual) {
    pit_wheels.clear();
    pit_scene->add_items(out, pit_wheels, car);
    for (const race::PitScene::Wheel& w : pit_wheels) visual.add_loose_wheel(out, w.wheel, w.frame);
}

void RaceWorld::render(Ui& ui, const SDL_FRect& rect, std::span<const race::CarState> cars, const race::ViewPose& pose, size_t focus, int hidden, int half,
                       bool covered, bool needed) {
    Impl& m = *impl_;
    const bool first_view = half <= 0;
    Impl::ViewState& v = m.views[first_view ? 0 : 1];
    if (!v.view) v.view = std::make_unique<render::View3D>(*app_.gpu());
    const float aspect = rect.w / std::max(rect.h, 1.0f);
    const Uint64 start = SDL_GetTicksNS();
    // (The passes with a history, the trail, the optional passes and the shader mods, take in every picture.)
    const bool history = trail_ > 0 || lens_ || effect_settings_.use_engine_passes() || race::cinema_env_switches().active || (app_.gpu() && app_.gpu()->mod_shaders());
    // (A view's first picture at a size makes its targets: drawn under the cover, as the ones after it use them.)
    std::array<int, 3> size{0, 0, int(std::lround(app_.gpu()->render_scale() * 1000))};
    SDL_GetRenderOutputSize(ui.renderer(), &size[0], &size[1]);
    const bool resized = size != std::exchange(view_size_, size);
    const bool drawn = covered_.next(covered, needed || history || snapshot_ || resized, keep_last_);
    Scene scene = collect(cars, pose, focus, hidden, half, aspect, rect.h, drawn);
    // The camera's near plane, where the guard band clips too (docs/formats/camera.md "Near and far"). (The backdrop's far plane
    // lies a hundred times as far as the scenery's.)
    scene.options.guard_near = pose.near;
    render::Mat4 proj = render::perspective(pose.fovy(aspect), aspect, pose.near, scene.far * 100.0f);
    if (lens_) {
        proj.at(0, 2) += lens_->shear_x, proj.at(1, 2) += lens_->shear_y;
        proj = proj * lens_->after;
        if ((lens_->jitter_x != 0 || lens_->jitter_y != 0) && v.view->pixel_width() > 0 && v.view->pixel_height() > 0) // (clip space: 2 across)
            proj = render::translate({2.0f * lens_->jitter_x / float(v.view->pixel_width()), 2.0f * lens_->jitter_y / float(v.view->pixel_height()), 0}) * proj;
    }
    const Uint64 draw = SDL_GetTicksNS();
    gt3r::hitch::work.setup_ms += double(draw - start) / 1e6;
    draw_view(ui, *v.view, rect, cars, pose, proj, render::Frustum::symmetric(pose.fovy(aspect), aspect), scene);
    gt3r::hitch::work.draw_ms += double(SDL_GetTicksNS() - draw) / 1e6;
    if (v.frame == 5) {
        const race::CarState& me = cars[std::min(focus, cars.size() - 1)];
        app_.log_display();
        LOG_INFO("Drive: the car at (%.1f, %.1f, %.1f) heading (%.2f, %.2f), eye (%.1f, %.1f, %.1f); %d meshes drawn, %zu triangles, 3D view %dx%d", me.position.x,
                 me.position.y, me.position.z, me.forward.x, me.forward.z, pose.eye.x, pose.eye.y, pose.eye.z, v.view->stats().meshes_drawn,
                 v.view->stats().triangles, v.view->pixel_width(), v.view->pixel_height());
    }
    ++v.frame;
}

void RaceWorld::render_eyes(Ui& ui, std::span<const race::CarState> cars, const race::ViewPose& head, const render::Mat4& reflection_view,
                            std::span<const Eye> eyes, size_t focus, int hidden) {
    Impl& m = *impl_;
    Impl::ViewState& v = m.views[0];
    if (eyes.empty() || eyes[0].h <= 0) return;
    const float aspect = float(eyes[0].w) / float(eyes[0].h);
    m.eyes = true;
    covered_ = {}; // (the eyes' pictures are all drawn)
    Scene scene = collect(cars, head, focus, hidden, -1, aspect, float(Ui::kHeight));
    m.eyes = false;
    scene.options.reflection_view = reflection_view;
    // The sky round each eye, not round the head between them: a dome tens of metres across centred between the eyes stands at
    // that distance in stereo, nearer than the scenery drawn over it; round the eye it has no parallax, as far as it should be.
    // (The items drawn round the camera are placed at its eye: course_scene.cpp, the sun's disc.)
    std::vector<std::pair<size_t, render::Mat4>> round_eye;
    for (size_t k = 0; k < m.items.size(); ++k) {
        const render::Mat4& t = m.items[k].transform;
        if (t.at(0, 3) == head.eye.x && t.at(1, 3) == head.eye.y && t.at(2, 3) == head.eye.z) round_eye.emplace_back(k, t);
    }
    SDL_Renderer* r = ui.renderer();
    for (size_t i = 0; i < eyes.size(); ++i) {
        const Eye& e = eyes[i];
        if (!e.canvas || e.w <= 0 || e.h <= 0) continue;
        if (!m.eye_views[i % m.eye_views.size()]) m.eye_views[i % m.eye_views.size()] = std::make_unique<render::View3D>(*app_.gpu());
        for (const auto& [k, t] : round_eye) m.items[k].transform = render::translate(e.eye - head.eye) * t;
        race::ViewPose pose = head;
        pose.eye = e.eye, pose.view = e.view;
        const render::Frustum& f = e.frustum;
        const render::Mat4 proj = render::frustum(f.left, f.right, f.down, f.up, 0.1f, scene.far * 100.0f);
        SDL_SetRenderTarget(r, e.canvas);
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        SDL_RenderClear(r);
        draw_view(ui, *m.eye_views[i % m.eye_views.size()], {0, 0, float(e.w), float(e.h)}, cars, pose, proj, f, scene);
        scene.new_frame = false;
    }
    for (const auto& [k, t] : round_eye) m.items[k].transform = t;
    ++v.frame;
}

bool RaceWorld::all_nearest() const { return (lens_ && lens_->full_detail) || app_.car_detail() == settings::CarDetail::Full; }

std::bitset<kMaxRaceCars> RaceWorld::hidden_at_boxes(std::span<const race::CarState> cars, size_t focus) const {
    if (!pits_ || !field_ || (!impl_->live_cars && !playing_) || cars.size() <= 6) return {};
    std::array<race::PitScene::Visit, kMaxRaceCars> visits;
    size_t count = 0;
    const size_t n = std::min({cars.size(), impl_->pit_sizes.size(), pit_asked_.size(), visits.size()});
    for (size_t i = 0; i < n; ++i) {
        // Remote drivers run their stop on the owner's machine. Their pose carries the driver kind and hold.
        const bool remote = session_ && session_->posed(i);
        const int kind = remote ? session_->record(i).driver_kind : field_->kind(i);
        if (kind != 3 && kind != 4) continue;
        const auto& car = pits_->car(i);
        const u16 hold = remote ? u16(session_->record(i).hold) : car.hold;
        if (car.box >= 3) visits[count++] = {i, car.box, hold, kind == 4 || (!remote && !hold && !car.service)};
    }
    if (count < 2) return {};
    return race::PitScene::hidden_at_boxes({visits.data(), count}, cars, impl_->pit_sizes, focus);
}

RaceWorld::Scene RaceWorld::collect(std::span<const race::CarState> cars, const race::ViewPose& pose, size_t focus, int hidden, int half, float aspect, float lines, bool drawn) {
    Impl& m = *impl_;
    Scene s;
    s.drawn = drawn;
    const bool split = half >= 0, first_view = half <= 0;
    s.split = split, s.hidden = hidden;
    s.pit_hidden = hidden_at_boxes(cars, focus);
    Impl::ViewState& v = m.views[first_view ? 0 : 1];
    const bool photo = lens_ && lens_->photo_lists;
    const bool unlimited = !split && !photo && app_.video().draw_distance == settings::DrawDistance::Unlimited;
    const race::CourseScene::View lists = split ? race::CourseScene::View::Half : photo ? race::CourseScene::View::Photo : race::CourseScene::View::Race;
    // (what both views show steps once a picture; a photo's lens: still wheels, Lens::still_wheels)
    const float dt = first_view && !(lens_ && lens_->still_wheels) ? setup_.rate.length() : 0.0f;
    const race::CarState& me = cars[std::min(focus, cars.size() - 1)];
    s.focus_car_pos = RVec{me.position.x, me.position.y + 0.6f, me.position.z};
    s.focus_car_dist = render::length(s.focus_car_pos - pose.eye);
    const gt3r::race::SunParams& env = course_->env();
    const float course_far = unlimited ? std::max(course_->far_clip(), 15000.0f) : course_->far_clip();
    const float far = course_far * (split ? 0.5f : 1.0f);
    s.far = far;

    m.pit_shown = int(focus);
    if (first_view && !(lens_ && lens_->same_frame)) {
        course_->upload_animations(cars);
        m.billboards.clut_animations().upload(), m.wet.clut_animations().upload();
    }
    if (first_view) {
        for (Impl::MovingDriver& d : m.drivers) d.posed = false;
    }
    // (A photo's pictures take their lists whole: a step of the fade's whole time.) Unlimited draw distance fades its own lists
    // the same way (a node of a far model the view's list swaps for its near one, and the near one, fade over and out).
    const std::vector<u16>* list = unlimited ? course_->unlimited_nodes(pose.eye, lists) : course_->visible_nodes(pose.eye, lists);
    v.fade.update(list, pose.eye, photo ? gt3r::race::SceneryFade::kSeconds : setup_.rate.length());
    const std::vector<u16>* solid = v.fade.solid();
    if (unlimited && solid && !m.eyes && aspect > 0.0f) // (the extra nodes outside the view or behind walls near it left out)
        solid = course_->cull_unlimited(solid, pose.eye, lists, render::perspective(pose.fovy(aspect), aspect, pose.near, far) * pose.view);
    m.items.clear();
    // The view's axes in course space (the rows of the view matrix's turn).
    const RVec cam_right{pose.view.at(0, 0), pose.view.at(0, 1), pose.view.at(0, 2)}, cam_up{pose.view.at(1, 0), pose.view.at(1, 1), pose.view.at(1, 2)};
    course_->add_items(m.items, pose.eye, lists, &v.fade, unlimited ? solid : nullptr, unlimited ? 15000.0f : 400.0f);
    if (m.sun_disc.active()) {
        // The sun's disc right after the sky (the first item), before the backdrop. GT4 draws it as the shared engine's routine does
        // (fn_00398650 -> 0x4986D8: the sun's RGB x gain / 2, added at As / 128) into the frame that is then multiplied by the
        // picture's scale (Env0 +0x38, docs/formats/course.md "The picture's scale"): once where the engine multiplies the picture;
        // where it does not, the stored colors carry the scale and the disc's passes go in once per unit of it (race::stored_color_scale).
        std::vector<render::DrawItem> disc;
        const int times = std::clamp(int(std::lround(race::stored_color_scale(course_->color_scale()))), 1, 4);
        for (int k = 0; k < times; ++k) m.sun_disc.add_items(disc, pose.eye, cam_right, cam_up);
        for (render::DrawItem& it : disc) it.background = false, it.in_order = true, it.no_fog = true;
        m.items.insert(m.items.begin() + 1, disc.begin(), disc.end());
    }
    if (m.billboards.count() && (course_->env().view_flags[split ? 1 : 0] & 1)) {
        m.billboards.add_items(m.items, cam_right, solid);
        for (const gt3r::race::SceneryFade::Group& g : v.fade.faded())
            if (!g.nodes.empty()) m.billboards.add_items(m.items, cam_right, &g.nodes, g.weight, g.leaving);
    }
    // The road's reflection goes here, after the scenery and before the cars (draw_view: each view its own).
    // (A split screen's halves have none but where the course asks for it: Env0 +0x10 bit 24.)
    const ByteSpan env0 = course_->section(course::kSlotEnv);
    s.wet = m.wet.active() && (!split || (env0.size() >= 0x14 && (rd32(env0, 0x10) & 0x1000000)));
    s.wet_at = m.items.size();
    // (Everything so far gets the frame's second multiply, Env0 +0x3C; the road's reflection too, below; not the cars.)
    race::scenery_multiply(m.items, 0, s.wet_at, course_->scenery_fix());
    // (Ours: the course's cut-outs, its fences, trees and crowds, by alpha-to-coverage where the view has MSAA: DrawItem::alpha_coverage.
    // Not the cars', whose alpha is their reflectivity.)
    for (size_t k = 0; k < s.wet_at; ++k) m.items[k].alpha_coverage = true;
    const size_t n = cars_hidden_ ? 0 : std::min(cars.size(), car_visuals_.size());
    race::CarVisual::ShadowView shadow_view{pose.eye, pose.near};
    if (lens_) shadow_view.spread_u = lens_->shadow_u, shadow_view.spread_v = lens_->shadow_v; // (a video export's soft shadows)
    bool skip_headlamp_pool = false;
    bool skip_cast_shadow = false;
    bool cinema_aux_active = false;
    // A night course: more than 20 lamps, or the night flag with the sun off or the light dim. A course with the night
    // flag that is lit by day (the cars' headlamps on, no lamps) is not one.
    const bool is_night_course =
        gt3r::race::night_course(m.lamps.count(), night_, m.sun.params().enabled, s.options.light_diffuse, s.options.light_ambient);
    const bool modern_gpu = app_.gpu() != nullptr && app_.gpu()->cinema_ready();
    if (modern_gpu) {
        if (const race::CinemaEnvSwitches ce = race::cinema_env_switches(); ce.active) {
            skip_headlamp_pool = ce.t3 && !ce.no_lights;
            skip_cast_shadow = ce.t3 && !is_night_course && !ce.no_shadows;
            cinema_aux_active = ce.t2 || ce.t3 || ce.t4;
        } else if (!effect_view_.several) {
            const bool full = effect_settings_.use_full_lighting();
            const bool vol = effect_settings_.use_volumetric_spray();
            skip_headlamp_pool = full;
            skip_cast_shadow = full && !is_night_course;
            cinema_aux_active = full || vol;
        }
    }
    m.lights.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const RVec at{cars[i].position.x, cars[i].position.y, cars[i].position.z};
        m.lights[i] = race::car_light(course_->road(), env, at, at.y + 1.0f);
        if (i != focus) race::keep_two_casts(m.lights[i]);
        // A car's shadows go with its body: the in-car view's own car has none (docs/formats/camera.md "In-car view").
        if (s.hides(i)) continue;
        car_visuals_[i]->add_shadow_items(m.items, cars[i], &m.lights[i], &shadow_view, skip_headlamp_pool, skip_cast_shadow);
    }
    if (ghost_state_ && !cars_hidden_ && !car_visuals_.empty()) {
        const RVec at{ghost_state_->position.x, ghost_state_->position.y, ghost_state_->position.z};
        m.ghost_light = race::car_light(course_->road(), env, at, at.y + 1.0f);
        race::keep_two_casts(m.ghost_light);
        const size_t first = m.items.size();
        car_visuals_[0]->add_shadow_items(m.items, *ghost_state_, &m.ghost_light, &shadow_view, skip_headlamp_pool, skip_cast_shadow);
        set_ghost_share(m.items, first, ghost_share_, v.frame);
    }
    // The afterfire's glow on the road under each exhaust end, with the shadows.
    const auto flames_of = [&](size_t i) -> const race::ExhaustFlames* {
        if (!m.flame_look || !m.sound || s.hides(i)) return nullptr;
        const race::ExhaustFlames* f = m.sound->flames(i);
        return f && f->showing() && !car_visuals_[i]->exhaust_ends().empty() ? f : nullptr;
    };
    for (size_t i = 0; i < n; ++i)
        if (const race::ExhaustFlames* f = flames_of(i); f) {
            render::Mat4 ground;
            if (car_visuals_[i]->ground_matrix(cars[i], ground)) m.flame_look->add_glow_items(m.items, ground, car_visuals_[i]->exhaust_ends(), *f);
        }
    // The cars' levels of detail by their size on screen (race::CarVisual::level): K, the program's
    // factor of the view (0x456918), one unit's height at depth 1 on a picture 448 lines high x 10 / 7:
    // 224 / (0.75 tan(A / 2)) x 10 / 7, A the lens across a 4:3 picture's width (721.2 in the original's
    // chase view, its 0x8465E4 in a saved state).
    race::CarVisual::LodView lod_view;
    lod_view.forward = RVec{-pose.view.at(2, 0), -pose.view.at(2, 1), -pose.view.at(2, 2)};
    lod_view.k = (224.0f / 0.75f) * (10.0f / 7.0f) / std::max(std::tan(pose.fov * 0.5f), 1e-3f);
    if (split) lod_view.k *= lines / float(Ui::kHeight); // (its lines of the picture)
    // Prologue's factor (0x4122C8) is one unit's width on a picture 640 across: 320 / tan(A / 2), 0.75 of the above.
    if (app_.db()->prologue()) lod_view.across = 0.75f;
    // The limit is the course's, half of it for the car the camera follows (0x340950; Prologue's 0x37F730).
    lod_view.limit = env.car_lod_size;
    // Every car at its nearest level: the free photo mode's, and [video] car_detail = full's in every view.
    race::CarVisual::LodView near_view = lod_view;
    near_view.k *= 1.0e4f, near_view.nearest = true; // (the k: their drivers too)
    if (all_nearest()) lod_view = near_view;
    // The wheel blur (GT4's main car pass, 0x340950: not the split screen's halves; a headset's eyes neither, ours): the
    // wheels' movement on this view's screen, the camera's car smearing its wheels' faces.
    const render::Mat4 view_proj = render::perspective(pose.fovy(aspect), aspect, 0.1f, 100.0f) * pose.view;
    race::CarVisual::LodView ghost_view = lod_view; // (the ghost: the player's car again, whose wheels' place it keeps)
    if (!split && !m.eyes && aspect > 0.0f) {
        // (each car's own record of its wheels' places, LodView::hubs: the first frame a wheel is seen again, after a
        // split screen, a headset, an on-board view hiding the car or the car out of the view, has no camera term)
        if (m.hub_tracks.size() < cars.size()) m.hub_tracks.resize(cars.size());
        lod_view.view_proj = near_view.view_proj = &view_proj;
        // (the displayed frames' time, smoothed, as the motion blur's; a recording's frames: the physics step)
        const float frame_dt = app_.scripted() ? setup_.rate.length() : cinema_ema_dt_;
        lod_view.moved_scale = near_view.moved_scale = (1.0f / 60.0f) / std::clamp(frame_dt, 1.0f / 240.0f, 0.1f);
    }
    race::CarVisual::LodView own_view = lod_view;
    own_view.limit *= 0.5f;
    own_view.focus = true;
    race::CarVisual::LodView near_own = near_view;
    near_own.focus = true;
    const auto view_of = [&](size_t i) -> const race::CarVisual::LodView& { return i == focus ? own_view : lod_view; };
    // High car detail ([video] car_detail = high, ours; the shared engine's render/detail_plan.h): the room the frame rate
    // leaves goes to the cars' nearest models here, and to their showroom rims' copies once the items are made. The one view's
    // only: a split screen, a headset, the mirror and the photo modes keep the game's rule (the free photo mode its own).
    // (A covered picture leaves the plan as the last drawn one had it: it has no triangles to count.)
    if (drawn && app_.car_detail() == settings::CarDetail::High && !split && !m.eyes && !lens_ && !app_.scripted() && app_.gpu() && v.view) {
        const float fovy = pose.fovy(aspect);
        m.detail.begin(app_.detail_budget(), {*app_.gpu(), *v.view, pose.eye, pose.view, render::perspective(fovy, aspect, 0.1f, 100.0f)}, v.view->stats().triangles, n);
        const int copies = m.detail.view().far_copies();
        for (size_t i = 0; i < n; ++i) {
            if (s.hides(i) || !m.detail.view().sees(RVec{cars[i].position.x, cars[i].position.y, cars[i].position.z}, 3.5f)) continue;
            const race::CarVisual& car = *car_visuals_[i];
            const int level = car.level(cars[i], pose.eye, &view_of(i)), nearest = car.level(cars[i], pose.eye, &near_view);
            const bool same = level == nearest;
            m.detail.car(i, car.screen_size(cars[i], pose.eye, lod_view), i == focus, level == 0, same ? 0 : car.triangles(cars[i], nearest, copies),
                         same ? 0 : car.triangles(cars[i], level, copies));
        }
        m.detail.share_models();
    } else if (drawn) {
        m.detail.stop();
    }
    const RVec ahead = -RVec{pose.view.at(2, 0), pose.view.at(2, 1), pose.view.at(2, 2)};
    // The ghost (the player's car's model again) among the cars by the same rule, before the cars nearer than it: their glass
    // leaves its depth, and would hide it drawn after them.
    bool ghost_due = ghost_state_ && !cars_hidden_ && !car_visuals_.empty();
    const float ghost_at = ghost_due ? render::dot(RVec{ghost_state_->position.x, ghost_state_->position.y, ghost_state_->position.z}, ahead) : 0.0f;
    const auto add_ghost = [&] {
        ghost_due = false;
        const size_t first = m.items.size();
        car_visuals_[0]->add_items(m.items, *ghost_state_, pose.eye, 0.0f, &ghost_view);
        set_lamp(m.items, first, m.ghost_ramp);
        set_ghost_share(m.items, first, ghost_share_, v.frame);
        light_items(m.items, first, m.ghost_light);
    };
    for (const size_t i : far_to_near(cars, n, ahead)) {
        if (ghost_due && render::dot(RVec{cars[i].position.x, cars[i].position.y, cars[i].position.z}, ahead) < ghost_at) add_ghost();
        if (s.hides(i)) continue;
        const size_t first = m.items.size();
        race::CarVisual::LodView lod_view_of = m.detail.nearest(i) ? (i == focus ? near_own : near_view) : view_of(i);
        if (lod_view_of.view_proj) lod_view_of.hubs = &m.hub_tracks[i], lod_view_of.frame = v.frame;
        m.add_drivers(m.items, i, cars[i], pose.eye, &lod_view_of);
        // The pit scene runs in the race and in playback of its log. Car states alone have no crew.
        const bool pit = (m.live_cars || playing_) && i == focus && m.pit_scene && m.pit_scene->active(i);
        const bool wheels = !(pit && m.pit_scene->wheels_off(i));
        const auto body_items = car_visuals_[i]->add_items(m.items, cars[i], pose.eye, dt, &lod_view_of, wheels, m.motion(i));
        m.detail.add_items(i, first, m.items.size());
        set_lamp(m.items, first, m.brake_ramp(i, cars[i]));
        if (const float a = car_alpha(i); a < 1)
            for (size_t k = first; k < m.items.size(); ++k) m.items[k].alpha = a;
        if (pit) m.add_pit_crew(m.items, i, *car_visuals_[i]);
        if (m.live_cars && m.license_live && i == 0 && m.license_scene) m.license_scene->add_items(m.items);
        light_items(m.items, first, m.lights[i]);
        // The flames at its exhaust ends, in the body's frame.
        if (const race::ExhaustFlames* f = flames_of(i); f) m.flame_look->add_flame_items(m.items, car_visuals_[i]->body_matrix(cars[i]), car_visuals_[i]->exhaust_ends(), *f);
        // For the optional passes: the car's items marked as a car's (DrawItem::cinema_class), with their transforms the
        // frame before (motion blur). Nothing is done when no pass needs them.
        if (cinema_aux_active) {
            if (m.prev_car_body.size() <= i) {
                m.prev_car_body.resize(i + 1, render::Mat4::identity());
                m.prev_car_valid.resize(i + 1, 0);
            }
            const render::Mat4 cur_body = car_visuals_[i]->body_matrix(cars[i]);
            body_items.mark_for_lighting(m.items, first, cur_body, m.prev_car_valid[i] ? &m.prev_car_body[i] : nullptr, skip_cast_shadow);
            m.prev_car_body[i] = cur_body;
            m.prev_car_valid[i] = 1;
        } else if (i < m.prev_car_valid.size()) {
            m.prev_car_valid[i] = 0;
        }
    }
    if (ghost_due) add_ghost(); // (nearer than every car)
    m.detail.finish(m.items);
    if (!split) course_->add_after_items(m.items);
    // The sparks and the leaves: the one-player view and the photos, not a split screen's halves (0x33EAB8).
    if (!split && m.mod_particles && !lens_)
        m.mod_particles->add_items(m.items, pose.view, effects_blend_, false, env, 1);
    if (!split && m.particles)
        m.particles->add_items(m.items, pose.view, effects_blend_, lens_.has_value(), env, race::engine_multiplies_picture() ? course_->color_scale() : 1.0f);
    if (m.smoke.loaded()) {
        // The puffs after everything else of the scene, facing the camera.
        gt3r::race::TyreSmoke::View sv;
        sv.forward = RVec{-pose.view.at(2, 0), -pose.view.at(2, 1), -pose.view.at(2, 2)};
        sv.proj_x = 1.0f / (std::tan(pose.fovy(aspect) * 0.5f) * std::max(aspect, 1e-3f));
        // GT4's cull (0x3E7F08): a puff's centre deeper than 0.01 m and nearer than the course's far plane (Env0 +0x20, the
        // whole of it in a split half too), under two screen widths across and on the screen.
        sv.near_m = 0.01f, sv.far_m = course_far;
        if (m.smoke_fog && env.has_env) sv.fog_a = env.fog_a, sv.fog_b = env.fog_b;
        const size_t smoke_first = m.items.size();
        m.smoke.add_items(m.items, pose.eye, cam_right, cam_up, sv);
        for (size_t k = smoke_first; k < m.items.size(); ++k) m.items[k].cinema_class = 4;
        // Ours, a video export's render: the puffs scaled about the eye (the same on the screen, nearer or farther by a tenth of
        // their distance), so where a puff cuts through a model moves from render to render and the mean fades it.
        if (lens_ && lens_->smoke_depth != 0) {
            const render::Mat4 at = render::translate(pose.eye) * render::scale({1 + 0.1f * lens_->smoke_depth, 1 + 0.1f * lens_->smoke_depth, 1 + 0.1f * lens_->smoke_depth}) *
                                    render::translate({-pose.eye.x, -pose.eye.y, -pose.eye.z});
            for (size_t k = smoke_first; k < m.items.size(); ++k) m.items[k].transform = at * m.items[k].transform;
        }
    }
    // A mod course's rain (the shared engine's race/weather.h): the main view, a split screen's halves, the replays and the
    // photos; not the mirrors nor the wet road's reflection (their items are gathered apart). Slanted by the eye's movement
    // over the weather's clock (none across a jump or a cut), lit by the lightning's flash.
    if (m.rain.loaded()) {
        Impl::WeatherEye& we = m.weather_eyes[first_view ? 0 : 1];
        if (!we.known || we.step != m.weather_steps) {
            const RVec moved = pose.eye - we.eye;
            const u32 steps = m.weather_steps - we.step;
            const bool fresh = we.known && m.weather_steps > we.step && steps <= 4 && render::length(moved) < 5.0f * float(steps);
            we.velocity = fresh ? we.velocity * 0.7f + moved * (0.3f / (float(steps) * setup_.rate.length())) : RVec{};
            we.eye = pose.eye, we.step = m.weather_steps, we.known = true;
        }
        gt3r::race::Rain::View rv;
        rv.eye = pose.eye, rv.right = cam_right, rv.velocity = we.velocity;
        rv.forward = RVec{-pose.view.at(2, 0), -pose.view.at(2, 1), -pose.view.at(2, 2)};
        rv.proj_x = 1.0f / (std::tan(pose.fovy(aspect) * 0.5f) * std::max(aspect, 1e-3f));
        rv.pixels_across = v.view && v.view->pixel_width() > 0 ? float(v.view->pixel_width()) : 1280.0f;
        m.rain.add_items(m.items, rv, weather_seconds(), m.weather.rain, weather_flash());
    }
    render::DrawOptions& o = s.options;
    o = draw_options(*course_, far, !app_.db()->prologue());
    const float scale = course_->color_scale();
    race::draw_at_picture_scale(o, scale);
    race::light_at_picture_scale(m.items, 0, scale);
    // The cars' reflection picture: the course around the car the view is about, drawn whole each picture as GT4 draws its
    // three panels each picture (RacePS2Base::vf105 0x33DEA8 -> 0x33E960, no frame skipped). Faces drawn a picture apiece came
    // from places metres apart at speed: blocks of other colors on the body, changing each picture. GT4's map camera (DynamicEnvmapCamera, 0x44EEA8 / 0x44E660) is the shared engine's: 0.8 m above the car, tilted
    // 15 degrees, three panels to 200 m warped at 0.9 into a sphere map, so the engine's lookup is GT4's; the map is 128 pixels
    // across (race + 0xE330: 256 / 2), twice that for a photo's pictures (512: 0x333808, back to 256 after them, 0x333900), and
    // 32 bits a pixel (its frame's format 0, PSMCT32), not GT3's 16: no 5-bit steps.
    if (lens_ && lens_->keep_env && v.env_ready) {
        o.env_cube = v.view->env_cube(), o.env_gt3_lookup = true;
    } else {
        m.env_items.clear();
        const RVec at{me.position.x, me.position.y + 0.8f, me.position.z};
        const render::Mat4 sky_rot = render::rotate_x(env.sky_pitch * kPi / 180) * render::rotate_y(env.sky_yaw * kPi / 180);
        if (course_->add_env_items(m.env_items, at, sky_rot, &v.env_fade, photo ? gt3r::race::SceneryFade::kSeconds : setup_.rate.length())) {
            if (focus < m.lights.size()) course_->add_env_highlights(m.env_items, at, m.lights[focus]);
            race::light_at_picture_scale(m.env_items, 0, scale);
            render::DrawOptions eo = draw_options(*course_, far, !app_.db()->prologue());
            race::draw_below_picture_scale(eo, scale);
            eo.env_cube = nullptr;
            eo.draw_distance = 200, eo.far_clip = 0;
            eo.fog = false;
            eo.quantize_rgb5 = false;
            const int size = lens_ && lens_->photo_map ? 256 : 128;
            if (drawn && !m.eyes) v.view->begin_batch();
            if (drawn && v.view->render_env_cube(at, m.env_items, eo, size, 0x3Fu)) o.env_cube = v.view->env_cube(), o.env_gt3_lookup = true, v.env_ready = true;
        }
    }
    if (first_view) m.lamps.tick(setup_.rate.length());
    return s;
}

void RaceWorld::soft_points(Lens& lens, int render) {
    const auto disc = [render](float a, float b) {
        const float u = std::fmod(0.5f + float(render) * a, 1.0f), v = std::fmod(0.5f + float(render) * b, 1.0f);
        const float r = std::sqrt(u), th = 6.2831853f * v;
        return std::pair<float, float>{r * std::cos(th), r * std::sin(th)};
    };
    std::tie(lens.gloss_u, lens.gloss_v) = disc(0.7548777f, 0.5698403f);
    std::tie(lens.shadow_u, lens.shadow_v) = disc(0.6180340f, 0.4142136f);
    lens.smoke_depth = 2 * std::fmod(0.5f + float(render) * 0.7071068f, 1.0f) - 1;
}

void RaceWorld::gloss_reflection(std::vector<render::DrawItem>& items, size_t sky_end, const std::vector<std::array<float, 3>>& car_mirrors,
                                 const RVec& eye) const {
    // A road's tiny faces tilted by up to kGloss (the tangent) the same way for the whole picture: a
    // point d under the mirror plane (as far over the road in the scene) slides 2 x the tilt x d, a point on the road not at
    // all; the sky, far off, turns by twice the tilt.
    constexpr float kGloss = 0.07f; // (about 4 degrees: High)
    const float kx = 2 * kGloss * lens_->gloss_u, kz = 2 * kGloss * lens_->gloss_v;
    auto shear = [&](float y0) {
        render::Mat4 s = render::Mat4::identity();
        s.at(0, 1) = -kx, s.at(0, 3) = kx * y0;
        s.at(2, 1) = -kz, s.at(2, 3) = kz * y0;
        return s;
    };
    float y0 = eye.y - 1.5f;
    course_->road().height_at(eye.x, eye.z, eye.y + 0.5f, y0);
    std::vector<bool> car_item(items.size(), false);
    for (const auto& c : car_mirrors) {
        const render::Mat4 s = shear(c[2]);
        for (size_t k = size_t(c[0]); k < size_t(c[1]) && k < items.size(); ++k) items[k].transform = s * items[k].transform, car_item[k] = true;
    }
    const render::Mat4 ground = shear(y0);
    for (size_t k = sky_end; k < items.size(); ++k)
        if (!car_item[k]) items[k].transform = ground * items[k].transform;
    // The sky: turned about the eye, on the axis across the tilt.
    const float turn = std::sqrt(kx * kx + kz * kz);
    if (turn > 0 && sky_end > 0) {
        const RVec a = render::normalize(RVec{kz, 0, -kx});
        const float c = std::cos(turn), s = std::sin(turn), t = 1 - c;
        render::Mat4 r = render::Mat4::identity();
        r.at(0, 0) = t * a.x * a.x + c, r.at(0, 1) = t * a.x * a.y - s * a.z, r.at(0, 2) = t * a.x * a.z + s * a.y;
        r.at(1, 0) = t * a.x * a.y + s * a.z, r.at(1, 1) = t * a.y * a.y + c, r.at(1, 2) = t * a.y * a.z - s * a.x;
        r.at(2, 0) = t * a.x * a.z - s * a.y, r.at(2, 1) = t * a.y * a.z + s * a.x, r.at(2, 2) = t * a.z * a.z + c;
        const render::Mat4 sky = render::translate(eye) * r * render::translate({-eye.x, -eye.y, -eye.z});
        for (size_t k = 0; k < sky_end && k < items.size(); ++k) items[k].transform = sky * items[k].transform;
    }
}

void RaceWorld::draw_view(Ui& ui, render::View3D& view3d, const SDL_FRect& rect, std::span<const race::CarState> cars, const race::ViewPose& pose,
                          const render::Mat4& proj, const render::Frustum& frustum, const Scene& scene) {
    Impl& m = *impl_;
    const float far = scene.far;
    const bool split = scene.split;
    const int hidden = scene.hidden;
    // The road's reflection: the mirrored scenery and its sky drawn into a small picture, which
    // goes on the road (where the road's mask lets it) after the scenery and before the cars.
    size_t wet_items = 0;
    const bool wet = scene.wet && m.wet.mask_visible(pose.view, proj, pose.eye);
    if (wet && !scene.drawn && m.wet_picture) {
        // (Under a cover its quads are still chosen: one made for a lens serves the lenses next to it, so the next picture's
        // depends on the ones before.)
        std::vector<render::DrawItem> unused;
        m.wet.add_frame_items(unused, pose.view, frustum, m.wet_picture, pose.near);
    } else if (wet && scene.drawn) {
        m.wet_items.clear();
        course_->add_reflection_sky_items(m.wet_items, pose.eye);
        const size_t sky_end = m.wet_items.size();
        std::vector<std::array<float, 3>> car_mirrors; // (ours, the gloss: each car's mirrored items, first and end, and its road's height)
        // The cars mirrored in the wet road when the course asks for them (Env0 +0x10 bit 16).
        if (m.wet.params().cars && !cars_hidden_)
            for (size_t i = 0; i < std::min(cars.size(), car_visuals_.size()); ++i)
                if (!scene.hides(i)) {
                    const size_t first = m.wet_items.size();
                    car_visuals_[i]->add_mirror_items(m.wet_items, cars[i], pose.eye, m.motion(i), all_nearest());
                    float gy = cars[i].position.y;
                    course_->road().height_at(cars[i].position.x, cars[i].position.z, cars[i].position.y + 1.0f, gy);
                    car_mirrors.push_back({float(first), float(m.wet_items.size()), gy});
                }
        m.wet.add_buffer_items(m.wet_items, pose.view, pose.eye);
        // The cars' lamp streaks, each car mirrored in the plane under its wheels (RacePS2Base::vf114, after the mirrored cars).
        if (m.streaks.active() && !cars_hidden_) {
            const size_t n = std::min(cars.size(), car_visuals_.size());
            m.streak_lamps.resize(n), m.streak_cars.clear();
            for (size_t i = 0; i < n; ++i) {
                render::Mat4 mirror;
                if (scene.hides(i) || !car_visuals_[i]->road_mirror(cars[i], mirror)) continue;
                car_visuals_[i]->streak_lamps(m.brake_ramp(i, cars[i]), cars[i].brake_lamps, m.streak_lamps[i]);
                if (!m.streak_lamps[i].empty()) m.streak_cars.push_back({mirror * car_visuals_[i]->body_matrix(cars[i]), &m.streak_lamps[i]});
            }
            m.streaks.add_items(m.wet_items, pose.view, m.streak_cars);
        }
        if (lens_ && (lens_->gloss_u != 0 || lens_->gloss_v != 0)) gloss_reflection(m.wet_items, sky_end, car_mirrors, pose.eye);
        // (GT4's at full strength: the composite's color weighs it, Env0 +0xC10..+0xC1C. Prologue's at the engine's composite.)
        if (!m.wet.gt4())
            for (render::DrawItem& it : m.wet_items) it.tint = course_->reflection_gain();
        race::light_at_picture_scale(m.wet_items, 0, course_->color_scale());
        render::DrawOptions wo = draw_options(*course_, far, !app_.db()->prologue());
        race::draw_below_picture_scale(wo, course_->color_scale());
        view3d.begin_batch();
        SDL_GPUTexture* const wet_t = m.wet_picture = m.wet.render(view3d, pose.view, proj, pose.eye, m.wet_items, wo);
        if (wet_t) {
            std::vector<render::DrawItem> frame;
            m.wet.add_frame_items(frame, pose.view, frustum, wet_t, pose.near);
            race::scenery_multiply(frame, 0, frame.size(), course_->scenery_fix());
            m.items.insert(m.items.begin() + std::ptrdiff_t(scene.wet_at), frame.begin(), frame.end());
            wet_items = frame.size();
        }
    }
    render::DrawOptions o = scene.options;
    o.prepass_first = true; // (the cars' depth before the course: what they hide of it is not shaded)
    // After the scene: the sun's glare by how much of it the scenery and the cars leave in sight, and
    // the lamps' glows.
    m.overlay.clear();
    m.overlay.rect = rect;
    const gt3r::race::Occluder& occluder = course_->occluder();
    const size_t n = cars_hidden_ ? 0 : std::min(cars.size(), car_visuals_.size());
    effects_.apply(o, pose, proj, effect_view_, effect_settings_, far);
    const gt3r::render::ScreenBatch* const effects_vignette = o.vignette;
    // The optional passes once their pipelines are built (App::prepare_rendering_passes); the original's picture until then.
    if (o.cinema.any() && app_.gpu()) app_.gpu()->prepare_cinema();
    if (!app_.gpu() || !app_.gpu()->cinema_ready())
        o.cinema = {};
    // With tier3 (lights, materials, shadows, SSGI) the cars' lamps glow from their own shapes (CinemaPass's emissive
    // pass): their glows are not drawn, and the course's lamps keep their halos without their stars.
    const bool hdr_forward = o.cinema.tier3;
    // What hides a glow: the scenery and the cars this view draws (their bodies and wheels), as the original's
    // occlusion test reads the finished picture. (The several-view draw tests none.)
    m.glow_blockers.clear();
    for (size_t i = 0; i < n; ++i)
        if (!scene.hides(i))
            if (const gt3r::race::CarOccluder car = car_visuals_[i]->occluder(cars[i]); !car.empty()) m.glow_blockers.push_back(car);
    const auto hits = [&](const RVec& a, const RVec& b) {
        for (const gt3r::race::CarOccluder& car : m.glow_blockers)
            if (car.segment_blocked(a, b)) return true;
        return occluder.segment_blocked(a, b);
    };
    const auto blocked = [&](const RVec& a, const RVec& b) { return !split && hits(a, b); };
    // Each view's own history: its grid shifted each frame, each light's occlusion the mean over the cycle.
    gt3r::race::OcclusionHistory& hist = m.occlusion[&view3d];
    hist.begin(pose.eye, pose.view);
    m.sun.add(m.overlay, rect, pose.view, frustum, m.sun.params().visibility(pose.eye, pose.fovy(), hits, &hist));
    m.lamps.add(m.overlay, rect, pose.view, pose.eye, frustum, blocked, &proj, &hist, hdr_forward);
    if (!hdr_forward) {
        if (gt3r::race::CarLampGlows& glows = m.car_lamps.active() ? m.car_lamps : m.car_lamps_lit; glows.active()) {
            // The cars' lamps (RaceCarModel::vf36: none at lamp level 0): at night every car's, by day the lit cars' (the pace
            // car's flashing lamps): the lights, the tail lamps, the brake lamps while braking.
            m.glow_cars.clear();
            for (size_t i = 0; i < n; ++i) {
                if (scene.hides(i) || car_visuals_[i]->lamp_level() == 0) continue;
                gt3r::race::CarLampGlows::Car g;
                g.lamps = &car_visuals_[i]->lamps();
                g.model = car_visuals_[i]->body_matrix(cars[i]);
                g.k = m.brake_ramp(i, cars[i]);
                g.brake_now = cars[i].brake_lamps;
                g.slot = int(i); // (the cars of one model share its lamps, not what hides them)
                m.glow_cars.push_back(g);
            }
            glows.add(m.overlay, rect, pose.view, pose.eye, frustum, m.glow_cars, blocked, &proj, &hist);
        }
    }
    // A mod course's darkness and lightning flash (race/weather.h): under the glare and the glows added above (drawn first).
    if (m.weather_on()) {
        gt3r::render::ScreenBatch w;
        w.rect = rect;
        gt3r::race::add_weather_overlay(w, m.weather.darkness, weather_flash());
        if (!w.empty()) {
            gt3r::render::ScreenBatch& ob = m.overlay;
            const u32 base = u32(w.verts.size());
            for (gt3r::render::ScreenBatch::Draw& d : ob.draws) d.first += u32(w.idx.size());
            for (u32& i : ob.idx) i += base;
            w.verts.insert(w.verts.end(), ob.verts.begin(), ob.verts.end());
            w.idx.insert(w.idx.end(), ob.idx.begin(), ob.idx.end());
            w.draws.insert(w.draws.end(), ob.draws.begin(), ob.draws.end());
            ob.verts.swap(w.verts), ob.idx.swap(w.idx), ob.draws.swap(w.draws);
        }
    }
    o.overlay = &m.overlay;
    o.post_grade = grade_;
    race::apply_glow(o, glow_);
    o.snapshot = snapshot_, o.dissolve = dissolve_, o.keep_last = keep_last_ || trail_ > 0, o.trail = trail_;
    o.cinema.wet_road = setup_.course.find("wet") != std::string::npos || setup_.course.find("rain") != std::string::npos;
    o.cinema.night_course = gt3r::race::night_course(m.lamps.count(), night_, m.sun.params().enabled, o.light_diffuse, o.light_ambient);
    course_->apply_road_sun(o.cinema);
    if (const gt3r::race::SunParams& env = course_->env(); env.has_shadow && !o.cinema.night_course) {
        o.cinema.shadow_dir = gt3r::race::sun_from_shadow_shear(shadow_shear(env));
        o.cinema.has_shadow_dir = true;
    }
    // The shadow maps are centered on the followed car, so its shadow stays sharp however far the camera is.
    o.cinema.focus_pos = scene.focus_car_pos;
    o.cinema.has_focus_pos = true;
    // The cars' shade from the course (CarLight::shadow): in the shade the sun's shadows fade.
    o.cinema.car_shade_count = int(std::min(cars.size(), std::min(m.lights.size(), size_t(6))));
    for (int i = 0; i < o.cinema.car_shade_count; ++i) {
        o.cinema.car_shade[i][0] = float(cars[size_t(i)].position.x);
        o.cinema.car_shade[i][1] = float(cars[size_t(i)].position.y);
        o.cinema.car_shade[i][2] = float(cars[size_t(i)].position.z);
        o.cinema.car_shade[i][3] = std::clamp(m.lights[size_t(i)].shadow, 0.0f, 1.0f);
    }
    o.cinema.on_board = pose.on_board;
    // The depth of field focused on the followed car, 6.5 to 180 m away, from the outside cameras (not on board, nor
    // with a hidden car).
    if (!pose.on_board && scene.hidden < 0 && scene.focus_car_dist > 6.5f && scene.focus_car_dist < 180.0f) {
        o.cinema.auto_dof_focus = scene.focus_car_dist;
        o.cinema.auto_dof_fnumber = 3.2f;
        o.cinema.auto_dof_far = far;
    }
    // The displayed frames' time, smoothed (motion blur's shutter, the auto-exposure's pace); a physics step when
    // scripted or split.
    if (!app_.scripted() && !scene.split) {
        const Uint64 now_ns = scene.new_frame ? SDL_GetTicksNS() : cinema_prev_ns_; // (both eyes: one time)
        if (cinema_prev_ns_ != 0 && now_ns > cinema_prev_ns_) {
            const float raw_dt = float(now_ns - cinema_prev_ns_) * 1e-9f;
            if (raw_dt > 0.002f && raw_dt < 0.1f) {
                cinema_ema_dt_ = cinema_ema_dt_ * 0.85f + raw_dt * 0.15f;
            }
        }
        cinema_prev_ns_ = now_ns;
        o.cinema.frame_dt = cinema_ema_dt_;
    } else {
        o.cinema.frame_dt = setup_.rate.length();
    }
    // Up to 48 lights for tier3: the cars' headlamp beams and brake and tail lamps, then the course's nearest lamps.
    if (o.cinema.tier3 && o.cinema.dyn_lights) {
        m.cinema_lights.clear();
        // Every car's headlamps and brake and tail lamps (the hidden car's headlamps too), then the course's lamps
        // nearest a point along the view at the followed car's distance (at most 40 m).
        for (size_t i = 0; i < n; ++i) {
            if (scene.pit_hidden[i]) continue;
            gt3r::race::CarLights car;
            car.lamps = &car_visuals_[i]->lamps();
            car.body = car_visuals_[i]->body_matrix(cars[i]);
            car.forward = render::normalize(RVec{cars[i].forward.x, cars[i].forward.y, cars[i].forward.z});
            car.up = render::normalize(RVec{cars[i].up.x, cars[i].up.y, cars[i].up.z});
            car.bounds_min = car_visuals_[i]->bounds_min(), car.bounds_max = car_visuals_[i]->bounds_max();
            car.lamps_on = car_visuals_[i]->lamp_level() > 0;
            car.braking = cars[i].brake_lamps;
            car.body_hidden = int(i) == hidden;
            car.ray_traced = o.cinema.tier3 && o.cinema.rt_mode > 0;
            gt3r::race::add_car_lights(m.cinema_lights, car, o.cinema.night_course, o.cinema.wet_road);
        }
        if (!m.world_lamps_ready) {
            m.lamps.collect_world_lamps(m.world_lamps);
            m.world_lamps_ready = true;
        }
        const RVec focus_pt = pose.eye + RVec{-pose.view.at(2, 0), -pose.view.at(2, 1), -pose.view.at(2, 2)} * std::min(scene.focus_car_dist, 40.0f);
        gt3r::race::add_course_lights(m.cinema_lights, m.world_lamps, focus_pt, m.near_lamps);
        o.cinema.lights = &m.cinema_lights;
    }
    if (o.cinema.tier4 && o.cinema.volumetric_spray && m.vol_spray.loaded()) {
        // Built once a frame: build_frame hands over the time since its last call, and each eye's view steps a spray of its
        // own by it. Both eyes get the same.
        if (scene.new_frame) m.vol_spray.build_frame(o.cinema.focus_pos, true, m.fluid_frame);
        o.cinema.fluid = &m.fluid_frame;
    } else {
        o.cinema.fluid = nullptr;
    }
    // The off-screen particles on the courses whose data divides the smoke's picture (CourseScene::smoke_division over 1, Env0
    // +0x914 / +0x91C: `ss_gion` and `tsukuba_wet`) with Reduced smoke (chosen by the player or device benchmark): a quarter
    // of the view's width and height whenever any puff is alive (none: no off-screen pass, View3D's offscreen_far 0); the depth
    // only of what may lie in front of the farthest puff. Drawn straight into the view elsewhere, and with smoke_picture full.
    // (Ours: not in the renders a video export or a photo adds up, whose time is not the frame's: the puffs at the picture's own
    // size, its jitter's.)
    const bool adding = lens_ && (lens_->video || lens_->accumulate == render::DrawOptions::Accumulate::Add);
    const int osp = course_->smoke_division() > 1 && app_.smaller_smoke() && !adding ? 4 : 0;
    o.offscreen_particles = osp;
    o.offscreen_far = osp ? m.smoke.farthest(pose.eye) : -1.0f;
    if (lens_) o.dof = lens_->dof, o.vignette = lens_->vignette, o.accumulate = lens_->accumulate, o.accumulate_quiet = lens_->quiet;
    if (lens_ && lens_->video) {
        o.vignette = effects_vignette; // (the replay's own: not a lens's)
        o.cinema.bokeh_dof = false, o.cinema.auto_dof_focus = 0, o.cinema.motion_blur = false;
        o.trail = 0, o.keep_last = keep_last_;
    }
    if (export_width_ > 0 && export_height_ > 0 && &view3d == m.views[0].view.get()) o.fixed_width = export_width_, o.fixed_height = export_height_;
    if (!scene.drawn) return;
    view3d.draw(ui.renderer(), rect, pose.view, proj, pose.eye, m.items, o);
    if (wet_items) m.items.erase(m.items.begin() + std::ptrdiff_t(scene.wet_at), m.items.begin() + std::ptrdiff_t(scene.wet_at + wet_items));
}

int RaceWorld::accumulated() const { return impl_->views[0].view->accumulated(); }
void RaceWorld::reset_accumulation() { impl_->views[0].view->reset_accumulation(); }
void RaceWorld::release_accumulation() { impl_->views[0].view->release_accumulation(); }
bool RaceWorld::read_picture(std::vector<u32>& rgba, int& w, int& h) { return impl_->views[0].view->read_picture(rgba, w, h); }

race::MusicMarkers RaceWorld::music_markers(const std::string& file) const {
    race::MusicMarkers m;
    const size_t dot = file.rfind('.');
    if (dot == std::string::npos || !app_.vfs()) return m;
    const std::optional<Bytes> data = app_.vfs()->read(file.substr(0, dot) + ".adm");
    if (!data) return m;
    try {
        const gt3r::sound::MadsMarkers markers = sound::parse_markers(*data);
        if (markers.rate == 0) return m;
        for (u32 s : markers.tracks[0]) m.at.push_back(float(s) / float(markers.rate));
        m.length = float(markers.length) / float(markers.rate);
    } catch (const std::exception& e) {
        LOG_WARN("Markers of %s: %s", file.c_str(), e.what());
    }
    return m;
}

bool RaceWorld::load_dive(race::DiveDirector& d) const {
    const std::shared_ptr<const gt3r::CoreImage> image = app_.disc() ? app_.disc()->program_image() : nullptr;
    return image && d.load(image->program, image->load_address);
}

race::DiveDirector::World RaceWorld::dive_world(std::span<const race::CarState> cars, const race::ReplayScript& script) const {
    race::DiveDirector::World w;
    w.cars = std::min(cars.size(), car_visuals_.size());
    w.script = &script, w.lap_length = lap_length();
    w.car = [this, cars](size_t i) {
        const race::CarVisual& v = *car_visuals_[i];
        return race::DiveDirector::Car{&cars[i], v.body_matrix(cars[i]), v.bounds_min(), v.bounds_max(), v.mounts()};
    };
    w.ground = [this](const RVec& at, float y_max, float& y) { return course_->road().height_at(at.x, at.z, y_max, y); };
    w.blocked = [this](const RVec& a, const RVec& b) { return course_->occluder().segment_blocked(a, b); };
    return w;
}

float RaceWorld::nearest_depth(size_t i, const race::CarState& state, const render::Mat4& view) const {
    if (i >= car_visuals_.size()) return 0;
    const race::CarVisual& v = *car_visuals_[i];
    const render::Mat4 to_view = view * v.body_matrix(state);
    const RVec lo = v.bounds_min(), hi = v.bounds_max();
    float nearest = 1e9f;
    for (int k = 0; k < 8; ++k) nearest = std::min(nearest, -to_view.transform_point({k & 1 ? hi.x : lo.x, k & 2 ? hi.y : lo.y, k & 4 ? hi.z : lo.z}).z);
    return nearest;
}

std::array<u32, 4> RaceWorld::paint_chip(size_t i) const {
    if (i >= setup_.entries.size() || !app_.db()) return {};
    const std::string& label = setup_.entries[i].label; // (the entry's paint: its place in the car's list)
    const race::CarPaint cp = race::car_paint(*app_.db(), label, setup_.entries[i].paint);
    std::array<u32, 4> chip = race::paint_chip(*app_.db(), label, cp.paint);
    if (cp.computed) chip = {(chip[0] & 0xFF000000u) | cp.computed->rgb, 0, 0, 0}; // (a mod's colour: that colour alone)
    return chip;
}

// CarIconMaker (0x393D20) draws the gap and the Race Monitor's followed car from the front at an angle,
// each through its own lens. The small icons share one orthographic view over the page. Each car faces
// left, centered vertically and scaled to 0.85 of its 64 x 32 box's width or height, whichever fills first. The program
// makes the pictures once at the race's set-up through a ShowRoomCar (0x364760), in a light of its own
// whatever the course (0x394A10: one light, the light set 0x66's ambient 0.8, diffuse 1.5 and specular
// 1.0 from 0x621480 / 0x621490 / 0x6214A0, toward (1, 0.5, -10.5) from 0x621470; the others off). The light
// is set once the car is turned (0x4ABEC0 takes its direction through the matrix of that moment), so it is
// the car's: from its front, its sides in the ambient light alone. The reflection is a picture of the
// maker's own (0x393F10: 128 x 128, eight strips of 8 lines from white at the top to black, the rest
// black): the roof, the hood and the edges facing up shine. Here the same light for all icons, no course fog,
// car lights or reflection of the course. ❓ The edge it darkens (eight faint copies) is not drawn.
namespace {
const RVec kIconLight{1, 0.5f, -10.5f}; // toward the light, in the car's frame (its front at -z)
// The maker's reflection picture (kIconEnv lines each way).
constexpr u32 kIconEnv = 128;
std::vector<u32> icon_env_picture() {
    std::vector<u32> px(size_t(kIconEnv) * kIconEnv, 0xFF000000u);
    for (u32 y = 0; y < 64; ++y) {
        const u32 c = (7 - y / 8) * 255 / 7;
        std::fill_n(px.begin() + ptrdiff_t(size_t(y) * kIconEnv), kIconEnv, 0xFF000000u | c << 16 | c << 8 | c);
    }
    return px;
}
constexpr float kIconMetre = 0.085f; // metres a page unit: a car of 4.4 m about 52 units long
// The gap's box (64 x 32 page units over `canvas`, the page on the screen in the 2D renderer's logical units) in the screen's
// pixels, as View3D sizes its picture.
std::pair<int, int> gap_picture_size(SDL_Renderer* renderer, const SDL_FRect& canvas) {
    float sx = 1, sy = 1;
    int lw = 0, lh = 0;
    SDL_RendererLogicalPresentation mode;
    SDL_FRect lr;
    if (SDL_GetRenderLogicalPresentation(renderer, &lw, &lh, &mode) && lw > 0 && lh > 0 && SDL_GetRenderLogicalPresentationRect(renderer, &lr))
        sx = lr.w / float(lw), sy = lr.h / float(lh);
    return {int(std::ceil(64 * canvas.w / 640 * sx)), int(std::ceil(32 * canvas.h / 480 * sy))};
}

// Orthographic over w x h page units, depth reversed as in the 3D view (1 at the near plane, 0 at the far one).
render::Mat4 icon_projection(float w_units, float h_units, float x0, float y0) {
    const float w = w_units * kIconMetre, h = h_units * kIconMetre, zn = 1, zf = 60;
    render::Mat4 proj;
    proj.m.fill(0);
    proj.at(0, 0) = 2 / w, proj.at(0, 3) = x0;
    proj.at(1, 1) = 2 / h, proj.at(1, 3) = y0;
    proj.at(2, 2) = 1 / (zf - zn), proj.at(2, 3) = zf / (zf - zn);
    proj.at(3, 3) = 1;
    return proj;
}

// Kind 0's lens (of 0x393D20): the picture's plane, 128 x 64 units, its height over tan 0.157 (the program's number)
// away, the car's middle on it. Here the eye is at the origin, the plane at -kLargeFar.
constexpr float kLargeHeight = 64 * kIconMetre;
const float kLargeFar = kLargeHeight / std::tan(0.157f);
render::Mat4 large_icon_projection() {
    const float w = 128 * kIconMetre, h = kLargeHeight, zn = 0.5f * kLargeFar, zf = 1.5f * kLargeFar;
    render::Mat4 proj;
    proj.m.fill(0);
    proj.at(0, 0) = 2 * kLargeFar / w;
    proj.at(1, 1) = 2 * kLargeFar / h;
    proj.at(2, 2) = zn / (zf - zn), proj.at(2, 3) = zn * zf / (zf - zn);
    proj.at(3, 2) = -1;
    return proj;
}
} // namespace

void RaceWorld::icon_items(const Icon& ic, std::vector<render::DrawItem>& items, render::Vec3& light) {
    constexpr float kIconWidth = 64, kIconHeight = 32, kFill = 0.85f;
    constexpr float kMetre = kIconMetre;
    race::CarVisual& v = *car_visuals_[ic.car];
    const race::CarSpec& spec = v.spec();
    race::CarIconSize size;
    if (session_) {
        const auto& eq = session_->equipment(ic.car);
        size = race::CarIconSize::read(db::part_row(*app_.db(), eq.part(sim::Equipment::Chassis)),
                                       db::part_row(*app_.db(), eq.part(sim::Equipment::RacingModify)));
    }
    const float units = std::min(kIconWidth / size.length, kIconHeight / size.height);
    float k = units * kFill * kMetre * (ic.box_h > 0 ? ic.box_h / kIconHeight : 1);
    const float x = ic.x;
    const bool kind0 = ic.large || ic.gap;
    const float x0 = kind0 ? 0 : x * kMetre, y0 = kind0 ? 0 : -ic.y * kMetre, z0 = kind0 ? -kLargeFar : -20; // (kind 0's: a picture of its own)
    const render::Mat4 at = render::translate({x0, y0, z0});
    render::Mat4 turn = render::rotate_y(kPi / 2);
    if (kind0) {
        turn = render::rotate_x(2 * kPi / 180) * render::rotate_y(size.yaw_degrees() * kPi / 180);
        // A tall truck's front tires and shadow can fall below the picture. Keep the nearest bottom corner
        // inside the lens, whose half-height at that corner is half * (1 - k * corner.z / kLargeFar).
        const RVec corner = turn.transform_point({-size.width / 2, -size.height / 2, -size.length / 2});
        constexpr float half = kLargeHeight / 2;
        k = std::min(race::CarIconSize::kUnitsPerMeter * kMetre, half / (half * corner.z / kLargeFar - corner.y));
    }
    light = render::normalize(turn.transform_point(kIconLight)); // (a turn alone: a direction as a point)
    const render::Mat4 model = at * turn * render::translate({0, -size.height / 2, 0});
    const render::Mat4 scaled = at * render::scale({k, k, k}) * render::translate({-x0, -y0, -z0});
    const size_t first = items.size();
    auto apply = [&](const RVec& p, float w) {
        return RVec{model.at(0, 0) * p.x + model.at(0, 1) * p.y + model.at(0, 2) * p.z + model.at(0, 3) * w,
                    model.at(1, 0) * p.x + model.at(1, 1) * p.y + model.at(1, 2) * p.z + model.at(1, 3) * w,
                    model.at(2, 0) * p.x + model.at(2, 1) * p.y + model.at(2, 2) * p.z + model.at(2, 3) * w};
    };
    auto cv = [](const RVec& a) { return course::Vec3{a.x, a.y, a.z}; };
    race::CarState st;
    st.position = cv(apply({0, spec.ride_height[0], 0}, 1));
    st.right = cv(render::normalize(apply({1, 0, 0}, 0)));
    st.up = cv(render::normalize(apply({0, 1, 0}, 0)));
    st.forward = cv(render::normalize(apply({0, 0, -1}, 0)));
    for (int w = 0; w < 4; ++w) {
        const int axle = w / 2;
        const float x = (w & 1) ? spec.half_track[axle] : -spec.half_track[axle];
        const float z = axle == 0 ? -spec.wheelbase / 2 : spec.wheelbase / 2;
        st.wheels[w].center = cv(apply({x, spec.tire_radius[axle], z}, 1));
    }
    if (kind0) v.add_icon_shadow(items, model);
    v.add_items(items, st, RVec{st.position.x, st.position.y, st.position.z + 100});
    for (size_t j = first; j < items.size(); ++j) items[j].transform = scaled * items[j].transform; // (the car's own metres to the icon's)
}

render::DrawOptions RaceWorld::icon_options(float opacity, const render::Vec3& light) {
    render::DrawOptions o;
    o.sort_blended = true;
    for (float& c : o.clear) c = 0;
    o.composite_alpha = std::clamp(opacity, 0.0f, 1.0f);
    o.gt3_lighting = true;
    for (int i = 0; i < 3; ++i) o.light_ambient[i] = 0.8f, o.light_diffuse[i] = 1.5f, o.light_specular[i] = 1.0f;
    o.light_dir = light;
    Impl& m = *impl_;
    if (!m.icon_env) {
        render::Uploader up(app_.gpu()->device());
        m.icon_env = up.texture_rgba(kIconEnv, kIconEnv, icon_env_picture().data(), false);
        up.submit();
    }
    // (the draw's own factors, C0 1 and C1 0: the maker sets none)
    o.env_sphere = m.icon_env, o.reflection_strength = m.icon_env ? 1.0f : 0.0f, o.reflection_fresnel = 0;
    return o;
}

void RaceWorld::draw_icons(Ui& ui, const SDL_FRect& canvas, std::span<const Icon> icons) {
    Impl& m = *impl_;
    if (icons.empty() || !app_.gpu()) return;
    std::vector<render::DrawItem> items;
    float opacity = 0;
    RVec light{0, 0, 1};
    for (const Icon& ic : icons) {
        if (ic.car >= car_visuals_.size() || ic.opacity <= 0) continue;
        if (ic.gap) {
            // The gap's picture: the car made once into a texture (prepare_gap_pictures), laid over its box.
            const auto [w, h] = gap_picture_size(app_.renderer(), canvas);
            if (w <= 0 || h <= 0) continue;
            if (m.gap_picture_w != w || m.gap_picture_h != h) release_gap_pictures(), m.gap_picture_w = w, m.gap_picture_h = h;
            if (m.gap_pictures.size() <= ic.car) m.gap_pictures.resize(car_visuals_.size());
            if (!m.gap_pictures[ic.car].texture && !make_gap_picture(ic.car, w, h)) continue;
            SDL_Texture* t = m.gap_pictures[ic.car].texture;
            const float sx = canvas.w / 640, sy = canvas.h / 480;
            const SDL_FRect dst{canvas.x + (ic.x - 32) * sx, canvas.y + (ic.y - 16) * sy, 64 * sx, 32 * sy};
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
            SDL_SetTextureAlphaModFloat(t, std::clamp(ic.opacity, 0.0f, 1.0f));
            SDL_RenderTexture(ui.renderer(), t, nullptr, &dst);
            continue;
        }
        if (ic.large) {
            // Its 128 x 64 about its place, through its own lens.
            std::vector<render::DrawItem> large;
            RVec from{0, 0, 1};
            icon_items(ic, large, from);
            if (!m.large_view) m.large_view = std::make_unique<render::View3D>(*app_.gpu());
            const float sx = canvas.w / 640, sy = canvas.h / 480, h = ic.box_h > 0 ? ic.box_h : 64;
            m.large_view->draw(ui.renderer(), {canvas.x + (ic.x - h) * sx, canvas.y + (ic.y - h / 2) * sy, 2 * h * sx, h * sy}, render::Mat4::identity(),
                               large_icon_projection(), RVec{0, 0, 0}, large, icon_options(ic.opacity, from));
            continue;
        }
        icon_items(ic, items, light), opacity = std::max(opacity, ic.opacity); // (a page's icons are turned alike)
    }
    if (items.empty()) return;
    if (!m.icon_view) m.icon_view = std::make_unique<render::View3D>(*app_.gpu());
    m.icon_view->draw(ui.renderer(), canvas, render::Mat4::identity(), icon_projection(640, 480, -1, 1), RVec{0, 0, 100}, items, icon_options(opacity, light));
}

void RaceWorld::prepare_gap_pictures(const SDL_FRect& canvas) {
    Impl& m = *impl_;
    if (!app_.gpu()) return;
    const auto [w, h] = gap_picture_size(app_.renderer(), canvas);
    if (w <= 0 || h <= 0) return;
    release_gap_pictures();
    m.gap_picture_w = w, m.gap_picture_h = h;
    m.gap_pictures.resize(car_visuals_.size());
    for (size_t i = 0; i < car_visuals_.size(); ++i) make_gap_picture(i, w, h);
}

// Render kind 0's whole 128 x 64 view straight into the screen pixels of the gap's 64 x 32 box.
bool RaceWorld::make_gap_picture(size_t car, int w, int h) {
    Impl& m = *impl_;
    Impl::GapPicture& p = m.gap_pictures[car];
    render::GpuContext& gpu = *app_.gpu();
    if (!p.gpu) {
        SDL_GPUTextureCreateInfo ti{};
        ti.type = SDL_GPU_TEXTURETYPE_2D;
        ti.format = render::GpuContext::kColorFormat;
        ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ti.width = u32(w), ti.height = u32(h);
        ti.layer_count_or_depth = 1;
        ti.num_levels = 1;
        ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
        p.gpu = SDL_CreateGPUTexture(gpu.device(), &ti);
        if (!p.gpu) return false;
    }
    std::vector<render::DrawItem> items;
    Icon ic;
    ic.car = car, ic.gap = true;
    RVec light{0, 0, 1};
    icon_items(ic, items, light);
    if (!m.gap_view) m.gap_view = std::make_unique<render::View3D>(gpu);
    if (!m.gap_view->draw_to(p.gpu, w, h, render::Mat4::identity(), large_icon_projection(), RVec{0, 0, 0}, items, icon_options(1, light)))
        return false;
    if (!p.texture) p.texture = render::wrap_texture(app_.renderer(), p.gpu, w, h);
    return p.texture != nullptr;
}

void RaceWorld::release_gap_pictures() {
    Impl& m = *impl_;
    for (Impl::GapPicture& p : m.gap_pictures) {
        if (p.texture) SDL_DestroyTexture(p.texture);
        if (p.gpu && app_.gpu()) SDL_ReleaseGPUTexture(app_.gpu()->device(), p.gpu);
    }
    m.gap_pictures.clear();
}

void RaceWorld::draw_model(Ui& ui, const SDL_FRect& rect, const render::GpuModel& model, const render::Mat4& place, const render::Mat4& proj, float alpha, bool own_reflection,
                           const render::ItemLights* lights) {
    Impl& m = *impl_;
    if (!app_.gpu() || alpha <= 0) return;
    if (!m.icon_view) m.icon_view = std::make_unique<render::View3D>(*app_.gpu());
    std::vector<render::DrawItem> items{render::DrawItem{&model, place, 0}};
    items[0].sphere_map = own_reflection; // (the reflection picture is in the model)
    items[0].lights = lights;
    render::DrawOptions o = draw_options(*course_, 100, !app_.db()->prologue());
    o.fog = false;
    o.frustum_cull = false;
    for (float& c : o.clear) c = 0;
    o.composite_alpha = std::clamp(alpha, 0.0f, 1.0f);
    if (!own_reflection && m.views[0].env_ready) o.env_cube = m.views[0].view->env_cube(), o.env_gt3_lookup = true;
    m.icon_view->draw(ui.renderer(), rect, render::Mat4::identity(), proj, RVec{0, 0, 0}, items, o);
}

// The rear-view mirror (docs/formats/course.md "The race view's frame", step 9: the mirror's fog, its sky,
// slot 1 by slot 3's list, the cars). Its lens and depth are the program's (RacePS2Base::vf120 0x341E50: the view's lens
// zoomed `zoom`, the far plane 120 m, 60 m in a split half; docs/formats/camera.md "The mirror in the program").
void RaceWorld::render_mirror(Ui& ui, const SDL_FRect& rect, std::span<const race::CarState> cars, const race::ViewPose& pose, int hidden, int half, float zoom,
                              float lines) {
    Impl& m = *impl_;
    if (!app_.gpu() || rect.w <= 0 || rect.h <= 0) return;
    Impl::ViewState& v = m.views[half <= 0 ? 0 : 1];
    if (!v.mirror) v.mirror = std::make_unique<render::View3D>(*app_.gpu());
    const float kDepth = half >= 0 ? 60 : 120;
    const float t = std::tan(pose.fovy() * 0.5f) / zoom;
    // Every car at level 2 (0x341E50 gives it to the cars' pass; Prologue's 0x380638). The size factor is recomputed for the
    // mirror's projection (0x456918: one unit's height at depth 1 in its `lines` x 10 / 7; 121.38 in the one view's): the drivers go by it.
    race::CarVisual::LodView lod_view;
    lod_view.forward = RVec{pose.view.at(2, 0), pose.view.at(2, 1), pose.view.at(2, 2)}; // (looking back)
    lod_view.k = (lines * 0.5f) * (10.0f / 7.0f) / std::max(t, 1e-3f);
    lod_view.forced = 2;
    if (all_nearest()) lod_view.k *= 1.0e4f, lod_view.nearest = true; // ([video] car_detail = full: their nearest level)
    m.mirror_items.clear();
    course_->add_items(m.mirror_items, pose.eye, half >= 0 ? race::CourseScene::View::HalfMirror : race::CourseScene::View::Mirror);
    race::scenery_multiply(m.mirror_items, 0, m.mirror_items.size(), course_->scenery_fix()); // (its own second multiply, step 9)
    const size_t n = std::min(cars.size(), car_visuals_.size());
    const auto pit_hidden = hidden_at_boxes(cars, size_t(hidden));
    // The ghost among the cars as in the race view: before the cars nearer than it.
    bool ghost_due = ghost_state_ && !car_visuals_.empty();
    const float ghost_at = ghost_due ? render::dot(RVec{ghost_state_->position.x, ghost_state_->position.y, ghost_state_->position.z}, lod_view.forward) : 0.0f;
    const auto add_ghost = [&] {
        ghost_due = false;
        const size_t first = m.mirror_items.size();
        const race::CarVisual::ShadowView shadow_view{pose.eye, race::kScreenNear};
        car_visuals_[0]->add_shadow_items(m.mirror_items, *ghost_state_, &m.ghost_light, &shadow_view);
        const size_t body = m.mirror_items.size();
        car_visuals_[0]->add_items(m.mirror_items, *ghost_state_, pose.eye, 0.0f, &lod_view);
        set_lamp(m.mirror_items, body, m.ghost_ramp);
        light_items(m.mirror_items, body, m.ghost_light);
        set_ghost_share(m.mirror_items, first, ghost_share_, v.frame);
    };
    for (const size_t i : far_to_near(cars, n, lod_view.forward)) { // (the mirror looks back)
        if (ghost_due && render::dot(RVec{cars[i].position.x, cars[i].position.y, cars[i].position.z}, lod_view.forward) < ghost_at) add_ghost();
        if (int(i) == hidden || pit_hidden[i]) continue;
        const race::CarLight* light = i < m.lights.size() ? &m.lights[i] : nullptr;
        const race::CarVisual::ShadowView shadow_view{pose.eye, race::kScreenNear}; // (the mirror's projection: the screen's near plane)
        car_visuals_[i]->add_shadow_items(m.mirror_items, cars[i], light, &shadow_view);
        const size_t first = m.mirror_items.size();
        m.add_drivers(m.mirror_items, i, cars[i], pose.eye, &lod_view);
        car_visuals_[i]->add_items(m.mirror_items, cars[i], pose.eye, half <= 0 ? setup_.rate.length() : 0.0f, &lod_view, true, m.motion(i));
        set_lamp(m.mirror_items, first, m.brake_ramp(i, cars[i]));
        if (light) light_items(m.mirror_items, first, *light);
        if (const float a = car_alpha(i); a < 1)
            for (size_t k = first; k < m.mirror_items.size(); ++k) m.mirror_items[k].alpha = a;
    }
    if (ghost_due) add_ghost(); // (nearer than every car)
    // (far: the program's far plane, the screen's depth, as the race view's)
    render::DrawOptions o = draw_options(*course_, kDepth, !app_.db()->prologue());
    o.mirrored = true;
    o.prepass_first = true;
    o.post_grade = grade_;
    const gt3r::race::SunParams& env = course_->env();
    if (env.has_env) {
        o.fog_start = std::max(env.mirror_fog_a, 0.0f);
        o.fog_max = std::clamp(1.0f - env.mirror_fog_b, 0.0f, 1.0f);
        for (int i = 0; i < 3; ++i) o.fog_color[i] = std::clamp(env.mirror_fog_rgb[size_t(i)], 0.0f, 1.0f);
    }
    race::draw_at_picture_scale(o, course_->color_scale());
    race::light_at_picture_scale(m.mirror_items, 0, course_->color_scale());
    if (v.view && v.env_ready) o.env_cube = v.view->env_cube(), o.env_gt3_lookup = true;
    const render::Mat4 proj = render::perspective(2.0f * std::atan(t), rect.w / rect.h, 0.1f, kDepth);
    const render::Mat4 view = render::scale({1, 1, -1}) * pose.view;
    SDL_SetRenderDrawColor(ui.renderer(), 0, 0, 0, 255);
    SDL_RenderFillRect(ui.renderer(), &rect);
    v.mirror->draw(ui.renderer(), rect, view, proj, pose.eye, m.mirror_items, o);
    // Its frame: a thin light edge (❓ judged from the original's in-car view).
    SDL_SetRenderDrawColor(ui.renderer(), 200, 200, 200, 255);
    SDL_RenderRect(ui.renderer(), &rect);
}

std::function<void(sim::Session& solo, net::RemoteCar& car)> RaceWorld::prediction_tire_change() const {
    db::SpecDb* db = app_.db();
    if (!program_ || !db || !app_.disc()) return {};
    gt3r::Volume* vol = &app_.disc()->volume();
    const std::shared_ptr<const sim::Program> program = program_;
    return [db, vol, program](sim::Session& solo, net::RemoteCar& car) {
        net::tire_change_on(*db, *program, [vol](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        })(solo, car);
    };
}

} // namespace gt4r
