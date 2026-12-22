#pragma once

// The free photo mode (ours; the shared engine's race/photo_camera.h): a camera that leaves the race's views and flies freely
// round the frozen moment, steered by the pad or by touch, in every replay and in a paused offline race (never online, nor in a
// VR headset). In the Replay Theater and the photo drive Select opens it (with [replays] gt4_photo_pause off; R3 from Gran
// Turismo 4's own photo pause), R3 from a replay held still and from the race's pause. Select, Circle or Triangle closes it:
// a replay then goes on (the screen's), the race's pause comes back.
//
// The pad: the left stick moves level, the right stick turns, L2 / R2 down / up, L1 / R1 zoom, Triangle held with L1 / R1 rolls,
// L3 a faster move, Square held half a second focuses at the crosshair (on the course or a car's body), Start the camera menu
// (Camera, Shutter, Aperture, Aspect, Orientation, Grid: Up / Down a row, Left / Right its value), Cross saves. Touch: the engine's Photo layout (input/touch_controls.h): a stick, UP / DOWN, ROLL L / R, BACK, MENU, SAVE,
// the crosshair a focus button, a finger on the open screen aims, two pinch the zoom.
//
// Once the camera has been still for a second the photo builds: race::kPhotoSamples renders, one a frame, each at its own time
// while the shutter is open (the cars between the steps kept for the replay, up to the shutter's length before the moment),
// its own fraction of a pixel and its own point of a thin lens (the depth of field: the 35 mm equivalent focal length over the
// menu's f-number, focused at the crosshair's last focus or the followed car), into the race view's running mean
// (DrawOptions::accumulate). The car the focus hit, or none, decides what the camera does meanwhile (race::photo_follow_mode).
// Every car is drawn at its nearest detail; the course's animations (flags, people, signs and lights) run on from the
// moment by each render's time past the shutter's opening, and the moment's are put back after. Cross saves the 3D picture
// alone as screenshots/GT4R photo <date> <time>.png in the save folder.

#include "gt4r/app/app.h"
#include "gt4r/app/race_world.h"
#include "race/photo_camera.h"

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gt4r {

class RaceFreePhoto {
public:
    using Vec3 = gt3r::render::Vec3;
    using Mat4 = gt3r::render::Mat4;

    // What it asks of the race.
    struct Race {
        RaceWorld* world = nullptr;
        // The race drawn over `rect` from `pose` through `lens`, its cars `t` steps from the moment shown (0; negative: before it)
        // and the course's animations `opened` steps on from the moment (they only run forward: the render's time past the
        // shutter's opening).
        std::function<void(Ui& ui, const SDL_FRect& rect, const race::ViewPose& pose, const RaceWorld::Lens& lens, float t, int opened)> draw;
        // Car `car`'s body (its course-space matrix) `t` steps from the moment.
        std::function<Mat4(int car, float t)> car_matrix;
        // What the ray from `o` along unit `d` meets first within `max` metres: its distance, and the car it is (-1: the course).
        std::function<std::optional<std::pair<float, int>>(const Vec3& o, const Vec3& d, float max)> hit;
        gt3r::race::GroundHeight ground;
        int followed = 0;   // the car the race's views follow
        float earliest = 0; // how far back the steps kept reach (0 or negative)
    };

    // From the view shown (`from`: an on-board one starts behind and above the followed car instead).
    RaceFreePhoto(App& app, Race race, const race::ViewPose& from);
    ~RaceFreePhoto();
    RaceFreePhoto(const RaceFreePhoto&) = delete;
    RaceFreePhoto& operator=(const RaceFreePhoto&) = delete;

    void update(App& app, const MenuInput& m, double dt);
    // The race through the camera over `screen` (the frame the aspect cuts from it, black round it) and the finder over it.
    void render(App& app, Ui& ui, const SDL_FRect& screen);
    // Circle or Triangle: back to where it was opened from.
    bool closed() const { return closed_; }
    // Triangle + the D-pad's Right this frame: the video export asked for (the screen opens it where a replay can be filmed).
    bool video_asked() const { return video_asked_; }
    bool menu_open() const { return menu_; } // its camera menu up
    // How much of its own UI shows now (0 to 1), for what the screen lays over it: on a touch screen the on-screen controls'
    // fade, on a pad (or keys) its legend's (shown, or gone once the photo is finished and nothing was pressed a while).
    float ui_alpha(App& app) const;

private:
    static constexpr int kMenuRows = 6;
    static constexpr double kFocusHold = 0.5, kFocusFlashTime = 0.9, kMenuIdleHide = 3, kLegendIdleHide = 3, kMessageTime = 2;
    static constexpr int kFocusFlashes = 3;

    float focus_distance() const;
    float frame_aspect() const;
    float focal_mm() const;
    bool finished() const;
    race::ViewPose pose(const Vec3& eye, const Mat4& view, float aspect) const;
    void focus();
    void resolve_follow();
    void save(App& app);
    void say(std::string text) { message_ = std::move(text), message_time_ = kMessageTime; }
    std::vector<std::string> menu_values() const;
    std::string status() const;
    void draw_finder(App& app, Ui& ui, const SDL_FRect& frame);

    Race race_;
    gt3r::race::PhotoCamera camera_;
    gt3r::race::PhotoMode mode_ = gt3r::race::PhotoMode::Free;
    int target_ = 0, focus_car_ = -1;
    std::optional<float> focus_;
    int fstop_ = gt3r::race::kDefaultFStop;
    gt3r::race::PhotoAspect aspect_ = gt3r::race::PhotoAspect::Wide;
    gt3r::race::PhotoOrientation orientation_ = gt3r::race::PhotoOrientation::Landscape;
    gt3r::race::PhotoGrid grid_ = gt3r::race::PhotoGrid::Off;
    bool menu_ = false, legend_ = true, fast_ = false, save_ = false, closed_ = false, triangle_rolled_ = true, video_asked_ = false;
    int menu_row_ = 0;
    u16 buttons_ = 0;
    double focus_hold_ = 0, focus_flash_ = 0, input_idle_ = 0, message_time_ = 0;
    std::string message_;
    SDL_FRect frame_{};
    float ui_height_ = 360; // (the last frame's: a drag across it turns the view by its angle)
};

} // namespace gt4r
