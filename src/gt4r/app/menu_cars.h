#pragma once

// The car faces of the running menus (MCarFace): the car's showroom model (car/menu/<model>) in
// its paint, placed and turned as its car model says, lit by the face's lights, reflecting the
// face's picture, drawn over the page with the face's camera. docs/formats/menu.md, "Cars".

#include "gt4r/formats/model/mdls_skin.h"
#include "gt4r/menu/faces_car.h"
#include "gt4r/menu/model_motion.h"
#include "gt4r/menu/model_stream_prologue.h"
#include "gt4r/menu/prize_roulette.h"
#include "gt4r/menu/project.h"
#include "gt4r/menu/stage_motion.h"
#include "gt4r/race/car_visual.h"
#include "gt4r/race/mod_car_body.h"
#include "gt4r/race/posed_figure.h"
#include "render/view3d.h"

#include <SDL3/SDL_render.h>

#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>

namespace gt4r {

class App;
class MenuMovies;

class MenuCars {
public:
    explicit MenuCars(App& app);
    ~MenuCars();

    // `frame`: the menus' picture count (Runtime::frame()): the motions step once a picture; `motion_frame`: the model
    // motions' (Runtime::motion_frame()).
    void begin_frame(u64 frame, u64 motion_frame);
    void end_frame();
    // Draws a car face (PageDrawer::draw_live): `at` its rectangle in the page, `dst` on the screen.
    void draw(const menu::LiveWidget& face, menu::Project* project, const std::string& page, const menu::Rect& at, const SDL_FRect& dst, float opacity);
    // The faces' views and the drawing targets let go (another screen covers the menus, so end_frame does not run); the
    // cars stay built, and the next draw makes the targets again.
    void release_pictures();
    // While still, the cars' motions (their turning, their fading in) do not step: while a transition brings their page
    // in, so a car fades in once its page is in, as in a recording of the original's course pages.
    void set_still(bool still) { still_ = still; }
    // How much a transition grows the pages this picture (1 none): the faces' 3D pictures are made at the size they have
    // once the page is in and stretched, so their targets are not made anew picture by picture while the page grows.
    void set_page_scale(float k) { page_scale_ = k > 0 ? k : 1; }
    // Whether a car was fading in in the last picture, or a normal face's car was loading (its fade comes next): the pages
    // are then drawn into a picture of their own, so the car's face can read what is behind it (draw). (Through a new
    // car's loading too: the pages' drawing does not change between two cars, and nothing is made again for the next.)
    bool fading() const { return fading_ || waiting_; }
    // Whether a car face was drawn in the last picture: the pictures fading in takes are kept while one is (each a
    // full-screen target, a new one some tens of ms on a phone's Vulkan driver, a stall as each new car came in).
    bool has_faces() const { return any_face_; }
    // Whether a car of a face drawn in the last picture is still being built (it goes on only while its face is
    // drawn; a car whose face is no longer drawn is not waited for).
    bool loading() const {
        for (const auto& [w, f] : faces_)
            if (const auto it = cars_.find(f.car); it != cars_.end() && it->second && !it->second->failed && !it->second->visual) return true;
        return false;
    }
    // For a face with a model stream (Prologue's new-car page): the film it stands in, and the
    // scripts' onStreamFinish told at the stream's end.
    const MenuMovies* movies = nullptr;
    std::function<void(menu::LiveWidget& face, const std::string& function)> on_event;

private:
    struct Car {
        std::unique_ptr<race::CarVisual> visual;
        race::CarSpec spec;
        bool failed = false;
        std::future<std::unique_ptr<race::CarVisual>> loading; // being built on a worker
        std::unique_ptr<race::CarVisual> building;              // built, being sent to the GPU
        u64 asked = 0;                                          // when it was asked for (ns)
        u64 used = 0;                                           // the shown picture (shown_) it was last asked for in
        // Waiting for a worker (start): what it was asked for, read and built once a worker is free.
        bool waiting = false;
        std::string code, wing, wheel;
        race::AxleWheels wheels; // each axle's rim (wheel: the front's)
        int color = 0;
        bool per_pixel = false; // the reflections per pixel (App::per_pixel_reflections)
        race::CarVisual::Shadow shadow;                         // the shadow's look last set
        bool shadow_set = false;
    };
    struct Face {
        std::weak_ptr<script::Heap> widget;
        std::string car; // car_code#paint#wing#wheel[#p]: the one drawn (while another of the same car loads, the last one ready)
        bool seen = false;
        u64 stepped = 0; // the picture its motion was last stepped to
        std::string stream; // the model stream it stands in, "" : none
        std::optional<menu::ModelStream> stream_file;
        bool stream_told = false;
        // The posed copies of its skinned sets, one per model motion (two motions of one set are
        // two copies in a picture).
        std::vector<race::PosedFigure> posed;
        // Its own 3D view: the car drawn once a shown picture, at the render scale (MenuCars::draw).
        std::unique_ptr<gt3r::render::View3D> view;
        u64 drawn = 0; // the shown picture (shown_) it was last drawn in
    };
    // A model set of a page's packs (loadModelSet): its models as stored, and for a skinned set
    // its bones and the skinned model bound to them.
    struct ModelSet {
        std::vector<std::unique_ptr<gt3r::render::GpuModel>> models; // by model index
        std::vector<mdls::Bone> bones;
        std::vector<mdls::Symbol> symbols;
        race::FigureSkin skin;
        int skinned_model = -1; // the model drawn with the bones (symbol SKINNING)
    };
    // `wing`: a fitted wing's WING label, "" none; `wheel`: a fitted wheel's WHEEL label, "" the mod's default rim or the car's own.
    Car* car(const std::string& code, int color, const std::string& wing, const std::string& wheel);
    // Reads a waiting car's files and sends its model to be built on a worker.
    void start(Car& c);
    // Lets go of the cars no face draws and not asked for in this picture, past the few last asked for, and starts the
    // waiting ones, the last asked for first, while workers are free (end_frame).
    void keep_cars();
    // The prize cars' roulette in a car face's place (menu/prize_roulette.h): the cars black on their carousel, a light on the
    // floor under the one it is on.
    void draw_roulette(menu::PrizeRoulette& roulette, const menu::Rect& at, const SDL_FRect& dst, float opacity);
    // The light on the floor (page_rect: the page on the screen; to_page: the camera), brightest in its middle.
    void roulette_light(const gt3r::render::Mat4& to_page, const SDL_FRect& page_rect, float x, float z, float half, float alpha);
    std::unique_ptr<gt3r::render::View3D> roulette_views_[2]; // the other cars', the lit car's (kept while one runs)
    u64 roulette_drawn_ = 0; // the shown picture (shown_) one was last drawn in
    // The face's camera and lights by its model stream; false: it has none.
    bool stream_view(const menu::LiveWidget& face, menu::CarFaceSettings& s);
    SDL_GPUTexture* env_texture(menu::Project* project, const std::string& page, const std::string& path);

    struct Target {
        SDL_GPUTexture* gpu = nullptr;
        SDL_Texture* texture = nullptr;
        int w = 0, h = 0;
    };
    bool ensure_target(Target& t, int w, int h, bool wrap = true);
    void release_target(Target& t);

    App& app_;
    bool still_ = false;
    float page_scale_ = 1;
    bool fading_ = false, fading_now_ = false; // a car fading in: in the last picture, in this one
    bool waiting_ = false, waiting_now_ = false; // a normal face's car loading: in the last picture, in this one
    bool loading_now_ = false; // any face's car loading in this picture (an "advanced" one's too)
    bool any_face_ = false; // a car face drawn in the last picture
    // The views of faces no longer drawn, for the next face's (a face is let go while its new car loads, and a new view's
    // targets, the picture's colour, multisampled and depth textures, took 30-50 ms on a phone's Vulkan driver as each
    // new car came in). Kept while a car face is drawn (has_faces()).
    std::vector<std::unique_ptr<gt3r::render::View3D>> spare_views_;
    // A car fading in (a normal face): what the page shows behind its face, read before the car is drawn, laid back over it.
    SDL_Texture* behind_ = nullptr;
    bool copy_page_picture(); // the pages' own picture as drawn so far into behind_; false when they have none
    void lay_dissolve(float alpha); // that picture over the page (CarMotion::dissolve)
    std::unique_ptr<gt3r::render::View3D> view_;
    std::unique_ptr<gt3r::render::View3D> mirror_view_; // the cars' mirrored copies (`mirror`)
    Target mirror_target_; // its picture, added to the page (on phones and tablets at most 640 x 480, one sample)
    std::map<std::string, std::unique_ptr<Car>> cars_; // by code#paint#wing#wheel, #p: with the reflections per pixel
    std::map<const menu::LiveWidget*, Face> faces_;
    u64 frame_ = 0, motion_frame_ = 0;
    u64 shown_ = 0; // the pictures shown (begin_frame calls): a menu frame can be shown more than once
    u32 mods_seen_ = 0;
    std::map<std::string, std::string> models_; // car label -> model file name
    std::map<u64, SDL_GPUTexture*> env_; // by image_key
    std::vector<gt3r::render::DrawItem> items_;
    void load_stage();
    // The stage's backdrops at their weights over the page, softened (0x1D5588, 0x1D5620, 0x1D56B0).
    // When `batch_cmd` is given, records GPU passes into it without compositing yet; call composite_backdrops()
    // after submitting `batch_cmd`.
    bool draw_backdrops(const std::vector<gt3r::render::DrawItem>& backdrops, const gt3r::render::Mat4& view, const gt3r::render::Mat4& proj,
                        const gt3r::render::Vec3& eye, const SDL_FRect& page_rect, float opacity, SDL_GPUCommandBuffer* batch_cmd = nullptr);
    void composite_backdrops(const SDL_FRect& page_rect, float opacity);
    std::unique_ptr<gt3r::render::View3D> stage_view_;
    std::unique_ptr<gt3r::render::View3D> shadow_view_;
    // The stage's reflection picture (menu/select/env.mdl) at its time: each model's sphere map made once on a worker, added
    // at the backdrops' weights (0x1D5AE8). Null until made.
    SDL_GPUTexture* stage_environment();
    using SphereMap = std::vector<std::array<float, 3>>;
    std::future<std::vector<SphereMap>> env_loading_;
    std::vector<SphereMap> env_maps_;
    std::vector<float> env_weights_;
    std::vector<u32> env_pixels_;
    SDL_GPUTexture* env_picture_ = nullptr;
    u64 env_made_ = 0; // the picture it was last made in
    Target stage_target_;        // the backdrops' picture (the page's size with MSAA; on phones and tablets at most 640 x 480, one sample)
    Target focus_targets_[2];    // its blurred 320x224 copies (1-sample)
    Target shadow_target_;       // the stage's thrown shadow on phones and tablets (640 x 480, one sample)
    std::unique_ptr<gt3r::render::GpuModel> shadow_quad_; // full-viewport quad laying shadow_target_ behind the car in v3
    std::vector<gt3r::render::DrawItem> shadow_items_;
    // The car-selection stage: its backdrops (menu/select/bg.mdl's models), camera and light
    // motions, and its time.
    std::vector<std::unique_ptr<gt3r::render::GpuModel>> stage_;
    std::unique_ptr<menu::StageMotion> camera_motion_, light_motion_;
    std::unique_ptr<gt3r::render::GpuModel> stage_tire_; // menu/select/tire.mdl: what a wheel throws its shadow with
    std::unique_ptr<gt3r::render::GpuModel> stage_tire_depth_; // the same writing depth only (each throw once where it covers)
    float stage_time_ = 0;
    u64 stage_stepped_ = 0; // the picture the stage's time was last stepped to
    void step_stage();
    // The stage's camera at its time (menu/select/camera.mot); false without one.
    bool stage_camera(const menu::FaceView& v, gt3r::render::Mat4& view, gt3r::render::Mat4& proj, gt3r::render::Vec3& eye) const;
    std::vector<gt3r::render::DrawItem> backdrops() const;
    bool stage_tried_ = false;
    // A face's camera motion and model sets (loadModelOptionMotion, loadModelSet), read from the
    // page's packs once (null: not there).
    const menu::StageMotion* option_motion(menu::Project* project, const std::string& page, const std::string& path);
    const ModelSet* model_set(menu::Project* project, const std::string& page, const std::string& path);
    const menu::SkeletonMotion* skeleton_motion(menu::Project* project, const std::string& page, const std::string& path);
    // The model sets drawn by their motions (loadModelMotion) into `out` (0x156AA0); `fade` their
    // opacity.
    void add_model_motions(Face& f, const menu::CarFaceSettings& s, const menu::CarMotion& m, menu::Project* project, const std::string& page,
                           const gt3r::render::Mat4& car, const race::CarSpec& spec, float fade, std::vector<gt3r::render::DrawItem>& out);
    std::map<std::string, std::unique_ptr<menu::StageMotion>> option_motions_;
    std::map<std::string, std::unique_ptr<ModelSet>> model_sets_;
    std::map<std::string, std::unique_ptr<menu::SkeletonMotion>> skeleton_motions_;
    std::array<float, 2> body_length(const std::string& code, const race::CarSpec& spec);
    std::map<std::string, std::array<float, 2>> body_lengths_; // car code -> metres ahead of and behind its middle
    // How far each axle's wheels can hang below the body while a jack raises it (metres; the car as
    // sold built as the program's showroom car, sim/showroom.h): {0, 0} when unknown.
    std::array<float, 2> wheel_droop(const std::string& code);
    std::map<std::string, std::array<float, 2>> droops_;
    struct Sim; // the program and the showroom car's builder (made when a lift first needs them)
    std::unique_ptr<Sim> sim_;
};

} // namespace gt4r
