#pragma once

// The model faces of the running menus (MModelFace): each one's model set drawn with its camera
// and lights where its rectangle is, turned as the runtime steps it (menu/faces_model.h). docs/formats/menu.md, "Models".

#include "gt4r/menu/faces_model.h"
#include "gt4r/menu/project.h"
#include "render/gpu_model.h"
#include "render/view3d.h"

#include <SDL3/SDL_render.h>

#include <map>
#include <memory>
#include <string>

namespace gt4r {

class App;

class MenuModels {
public:
    explicit MenuModels(App& app);
    ~MenuModels();

    void begin_frame();
    void end_frame();
    void draw(const menu::LiveWidget& face, menu::Project* project, const std::string& page, const menu::Rect& at, const SDL_FRect& dst, float opacity);
    size_t shown() const { return faces_.size(); }
    // Every face's picture and view, and the pictures' views, let go (another screen covers the menus, so end_frame
    // does not run); the models stay loaded, and a face drawn again makes its picture afresh.
    void release_pictures();
    // How much a transition grows the pages this picture (1 none): a face drawn through its own view is made at the size it
    // has once the page is in and stretched, so the view's targets are not made anew picture by picture while the page grows.
    void set_page_scale(float k) { page_scale_ = k > 0 ? k : 1; }

private:
    float page_scale_ = 1;
    // What a face's picture is drawn from: while all of it stays the same, the picture drawn last
    // is shown again (a page's faces stand still but for the focused one; a face moved across the
    // page keeps its picture, its projection being centred on it).
    struct PictureKey {
        const gt3r::render::GpuModel* model = nullptr;
        SDL_GPUTexture* env = nullptr;
        gt3r::render::Mat4 placed, view, proj;
        gt3r::render::Vec3 eye;
        float light[3 * 3 + 3 + 3 * 3 * 3 + 1] = {}; // the lights as DrawOptions holds them, the fill count last
        int width = 0, height = 0, msaa = 0;
        bool operator==(const PictureKey& o) const;
        // The same model seen the same way, whatever part of it the picture covers (proj, width, height).
        bool same_scene(const PictureKey& o) const;
    };
    // A face's own picture (the context's colour format) and the 2D renderer's texture over it.
    struct Picture {
        SDL_GPUTexture* gpu = nullptr;
        SDL_Texture* texture = nullptr;
        int width = 0, height = 0;
        PictureKey key;
        bool valid = false;
        bool sharp = false; // drawn at the 3D resolution
        float kx = 0, ky = 0; // its pixels a page unit
    };
    struct Face {
        std::weak_ptr<script::Heap> widget;
        bool seen = false;
        int unseen = 0; // pictures in a row it was not drawn in
        u64 drawn = 0; // the shown picture (shown_) it was last drawn in
        Picture picture;
        SDL_Point shown{}; // drawn through its own view: the size on the screen it last drew at
    };
    // A face not drawn keeps its picture this many pictures (a page drawn once while a transition holds, then again as it
    // comes in; one shown again soon after).
    static constexpr int kUnseenPictures = 120;
    const gt3r::render::GpuModel* model(menu::Project* project, const std::string& page, const menu::ModelFaceSettings& s);
    SDL_GPUTexture* env_texture(menu::Project* project, const std::string& page, const std::string& path);
    // The radius of the sphere about the model's origin that holds all of it (its meshes' spheres).
    float model_radius(const gt3r::render::GpuModel& m);
    // The face's picture brought up to date and laid on the page; false when it cannot be kept
    // (the caller draws the face through a view of its own instead).
    bool draw_kept(Face& f, const SDL_FRect& shown, const SDL_FRect& src, int width, int height, const gt3r::render::Mat4& view,
                   const gt3r::render::Mat4& proj, const gt3r::render::Vec3& eye, const gt3r::render::DrawOptions& o, float opacity);
    void release(Picture& p);
    // What a face's picture is drawn from (draw_kept): the model as items_ holds it, `o`'s lights and reflection.
    PictureKey key_of(const gt3r::render::Mat4& view, const gt3r::render::Mat4& proj, const gt3r::render::Vec3& eye, const gt3r::render::DrawOptions& o,
                      int width, int height) const;
    // The pictures of faces gone (their page closed), kept a while: a page opened again makes its faces anew, and a face
    // that would draw the same picture takes its old one, so the page's first picture does not draw every model again.
    struct Spare {
        Picture picture;
        int idle = 0; // pictures since it was let go
    };
    std::vector<Spare> spare_;
    static constexpr size_t kSparePictures = 64;
    static constexpr int kSpareFor = 60 * 60 * 5; // (pictures: five minutes)
    void keep_spare(Picture& p);

    App& app_;
    std::unique_ptr<gt3r::render::View3D> view_;
    // A view of its own for each face drawn without a kept picture: the 2D renderer reads a view's
    // picture when the frame is submitted, so two faces drawn through one view in a frame both
    // showed the last one's (Japan's showroom with Korea's flag); kept while the face is shown.
    std::map<const menu::LiveWidget*, std::unique_ptr<gt3r::render::View3D>> views_;
    // The views of faces gone, for new faces (a page opened again): a view keeps its targets, made again only for another size.
    struct SpareView {
        std::unique_ptr<gt3r::render::View3D> view;
        SDL_Point shown{}; // the size on the screen it last drew at
    };
    std::vector<SpareView> spare_views_;
    static constexpr size_t kSpareViews = 8;
    void keep_spare_view(const menu::LiveWidget* face, SDL_Point shown);
    // The views that draw the kept pictures, one for each picture size (their multisampled colour
    // and depth are that size; each picture is resolved into its own texture), dropped after 300
    // frames unused.
    struct PictureView {
        std::unique_ptr<gt3r::render::View3D> view;
        bool used = false;
        int idle = 0;
    };
    std::map<std::pair<int, int>, PictureView> picture_views_;
    std::map<std::string, std::unique_ptr<gt3r::render::GpuModel>> models_; // by page and path (null: did not load)
    std::map<const gt3r::render::GpuModel*, float> radii_;                 // model_radius, by model
    std::map<const menu::LiveWidget*, Face> faces_;
    std::map<u64, SDL_GPUTexture*> env_; // by image_key
    std::vector<gt3r::render::DrawItem> items_;
    // Dirty kept pictures within a frame share one command buffer, submitted once in end_frame().
    SDL_GPUCommandBuffer* batch_cmd_ = nullptr;
    void flush_batch();
    u64 shown_ = 0; // the pictures shown (begin_frame calls)
};

} // namespace gt4r
