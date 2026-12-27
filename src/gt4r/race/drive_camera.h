#pragma once

// The driving views: the in-car view, the chase view and the roof view, each at one of the
// car's camera places. docs/formats/camera.md "The driving views"; Prologue's: docs/formats/prologue.md "The cameras of a race".

#include <algorithm>
#include <cmath>

#include "gt4r/race/car_spec.h"
#include "gt4r/race/simulation.h"
#include "race/custom_cameras.h"
#include "race/hood_camera.h"
#include "render/math3d.h"

#include <span>
#include <string_view>
#include <vector>

namespace gt4r::sim { class Program; }

namespace gt4r::race {

// One of a car's 25 camera places (CAR4 info +0x40, stored with x to the car's left), turned into the model's frame: x right,
// y up, the front at -z; angles in degrees.
struct CameraMount {
    gt3r::render::Vec3 pos;
    float pitch = 0, yaw = 0, roll = 0;
    float zoom = 0; // 1 / tan(half the view angle)
    u32 flags = 0;  // 0: unused; bit 1: the car's own body is drawn
};
// The places of a car file (car/lod/<model>); empty when it has none.
std::vector<CameraMount> read_camera_mounts(ByteSpan car_file);

// What a lens of A radians of the program's shows across a 4:3 picture: tan(A / 2) x 1.4556 to a side. The view's size factor K (0x456918,
// kept at 0x8465E4) of the original's states is 293.1175 / tan(A / 2) for every camera whose lens the disc gives (the replay shots, the
// scenic ones, the start clips, the roof view), and a picture's half width is 426.667 / K (docs/formats/camera.md).
inline float shown_angle(float lens) { return 2 * std::atan(std::tan(lens * 0.5f) * (426.6667f / 293.1175f)); }

// Spec II's Monitor page changes the lens, leaving the camera in the same place. The two
// factors multiply the tangent of the half angle (docs/formats/camera.md "Spec II's Monitor settings").
struct MonitorLens {
    float driving = 1, scaled = 1;
    static MonitorLens from_options(const sim::Program& program, ByteSpan params);
    // The bumper and chase views already have their displayed angle. Other views use the screen scale.
    float angle(float lens, bool use_scale = true) const;
};

// The in-car view's rear-view mirror: the view's own lens zoomed 1.3 times (race + 0xE2F0, set at 0x33EFBC; RacePS2Base::vf120
// 0x341E50 scales the camera's projection by it, square in the mirror's picture).
inline constexpr float kMirrorZoom = 1.3f;

// The near plane (docs/formats/camera.md "Near and far"): the screen's 0.1 m (0x3FB48C), which the on-board camera keeps; every
// other camera multiplies it by tan(35 degrees) / tan(A / 2) for its angle A (CameraVariable::vf12 0x3794A8), so a telephoto shot's
// near plane moves away. The photo camera takes A no narrower than 45 degrees there (CameraPhotoBase::vf12 0x400CB8).
inline constexpr float kScreenNear = 0.1f;
inline float lens_near(float lens) { return kScreenNear * 0.70020831f / std::max(std::tan(lens * 0.5f), 1e-4f); }

// A camera for one drawn frame.
struct ViewPose {
    gt3r::render::Vec3 eye;
    gt3r::render::Mat4 view;      // course space -> view space (x right, y up, looking along -z)
    float fov = 1.2f;       // radians across a 4:3 picture's width
    float near = kScreenNear; // the projection's near plane, metres (lens_near for the cameras other than the on-board ones)
    bool on_board = false;    // one of a car's places (the on-board camera, DriveCamera): the screen's near plane as it is
    bool body_hidden = false; // the camera's own car is not drawn (the in-car view)
    bool cars_hidden = false; // no cars are drawn (the scenic shots, camera mode 5: CameraDesigner +0x16D, vf30 0x37CA2C)
    // The car is heard as from inside it (its sound's in-car view): every place of the car's but the chase view's, 1 and 20
    // (CameraOnBoard::vf21 0x37BA90), so the roof and bumper views too.
    bool heard_in_car = false;
    // What the camera asks of the picture (its +0xEC bits), its focus (+8, metres) and its aperture (an f-number, +0x150 / 100):
    // the views the player does not drive in take them (race/replay_effects.h).
    bool haze = false, depth_of_field = false;
    float focus = 100, f_number = 8;

    // The vertical angle for the renderer on a 4:3 picture.
    float fovy() const { return 2 * std::atan(std::tan(fov * 0.5f) * 0.75f); }
    // On a picture `aspect` wide a unit of height (ours): one wider than 4:3 shows more at the sides (the vertical angle stays);
    // a narrower one keeps 4:3's width of the scene and shows more above and below.
    float fovy(float aspect) const { return 2 * std::atan(std::tan(fov * 0.5f) * (aspect >= 4.0f / 3.0f ? 0.75f : 1.0f / std::max(aspect, 0.1f))); }
};

// A pose between two steps' for a frame shown between them (`t` 0 at `a`, 1 at `b`): the eye and
// the view's turn blended (the turn made square again), the lens blended; `b` itself when the two
// are a cut apart (the eye more than `cut` metres away, or another lens or body setting).
ViewPose blend_poses(const ViewPose& a, const ViewPose& b, float t, float cut = 3.0f);

class DriveCamera {
public:
    // The views the change-view button steps through, as camera places of the car.
    static constexpr int kViews[3] = {0, 1, 6};
    static constexpr int kInCar = 0, kChase = 1, kRoof = 6;
    // Prologue's (0x424BF8 in SCAJ-20066, 0x504668 in SCPS-15055): its third is a chase view from higher up, at no place of the
    // car's: the program's own view 20, the one the replay's third place on the car shows too (ReplayView). Gran Turismo 4's
    // replays put view 20 on too (its places 0x621200, 0x621228), each game with its own place and look down.
    static constexpr int kPrologueViews[3] = {0, 1, 20};
    static constexpr int kHighChase = 20;
    // Ours: the in-car view without the mirror, and a chase view from farther back.
    static constexpr int kInCarNoMirror = 100, kFarChase = 101;
    // The front bumper's place.
    static constexpr int kBumper = 5;
    // Spec II's views of the car's own places (docs/formats/spec_ii.md): its bonnet view is at place 6, its roof view at 7, its
    // interior view at 18; its raised chase view is the high one.
    static constexpr int kSpecBonnet = 6, kSpecRoof = 7, kSpecInterior = 18;
    // Ours: the player's own cameras (engine race/custom_cameras.h) as views: kCustom + the camera's id.
    static constexpr int kCustom = 1000;
    static bool custom(int view) { return view >= kCustom; }
    static bool chase(int view) { return view == kChase || view == kFarChase || view == kHighChase; }
    static bool in_car(int view) { return view == kInCar || view == kInCarNoMirror; }
    // The options' view_type as a view (0x388D40: OVERLOOK the chase view, BONNET the roof view, else the in-car view), and a
    // view as view_type (0x388D80); ours as the game's view nearest them (the far chase view OVERLOOK, the others SUBJECTIVE).
    static int of_option(std::string_view option) { return option == "OVERLOOK" ? kChase : option == "BONNET" ? kRoof : kInCar; }
    // Prologue's program has no such option: its third view is kept as BONNET too (`prologue_view`).
    static const char* option(int view) { return view == kRoof || view == kHighChase ? "BONNET" : chase(view) ? "OVERLOOK" : "SUBJECTIVE"; }
    static int prologue_view(int view) { return view == kRoof ? kHighChase : view; }

    // Prologue's cameras: its high chase view's place, the chase view's heading on a softer spring, the in-car view without the
    // nod and the hits' jolt.
    void set_prologue(bool on) { prologue_ = on; }
    // Spec II: the car is left out while looking back from its places 6 and up (0x68AC50).
    void set_spec_ii(bool on) { spec_ii_ = on; }

    // The start of a race, or a car placed anew.
    void reset(const CarState& car);
    // Once per simulation step (h seconds), after the car has moved.
    void step(const CarState& car, float h);
    // Looking sideways in the in-car view (0x37AF94): left or right held, 60 degrees. And ours, for a pad whose right stick is
    // free: the stick's direction (x right, y up, -1 .. 1) is where the view turns, in the in-car and chase views.
    void set_sideways(bool left, bool right) { side_held_ = (right ? 60.0f : 0.0f) - (left && !right ? 60.0f : 0.0f); }
    void set_stick(float x, float y) { stick_x_ = x, stick_y_ = y; }
    // The in-car view's shake with the speed and the tires' slips (0x37A7A8); off: steady.
    void set_shake(bool on) { shake_on_ = on; }
    // Turned aside (no mirror).
    bool aside() const;
    // The view from the car's place `mount` of `mounts`, for the body's frame `body`
    // (car_pose.h body_matrix). `look_back`: held.
    ViewPose pose(const CarState& car, const gt3r::render::Mat4& body, std::span<const CameraMount> mounts, int mount, bool look_back) const;

    // Ours: one of the player's own cameras (engine race/custom_cameras.h): its eye an offset from the driver's eye (the in-car
    // place) in its mount's frame at the model's origin, that frame the body's (Body, Hood, Roof, Incar) or the chase view's own
    // heading and pitch, level (Follow); a bonnet or roof camera at the seat `body_shape`'s profile gives. Looking aside or back turns it
    // round the driver's eye. The car is left out when the camera hides it, or when a non-roof camera is on or in the body looking
    // back across it (`body_shape`'s box). Its sound: the chase's for Follow, the in-car one for the others.
    struct BodyShape {
        const gt3r::race::HoodCameraProfile* hood = nullptr;
        gt3r::render::Vec3 lo{-0.9f, 0, -2.2f}, hi{0.9f, 1.3f, 2.2f}; // the body's box in the model's frame
        float wheelbase = 2.6f;
    };
    ViewPose custom_pose(const CarState& car, const gt3r::render::Mat4& body, std::span<const CameraMount> mounts, const gt3r::race::CustomCamera& cam,
                         const BodyShape& shape, bool look_back) const;
    // A custom camera placed as built-in view `view` of a car with these places (the camera editor's starting points): the
    // in-car views fixed to the body at the driver's eye, the chase views following it, the car's other places fixed to it.
    static gt3r::race::CustomCamera preset(int view, std::span<const CameraMount> mounts, bool prologue = false);
    // The driver's eye: the in-car place (a stand-in for a car without it), in the model's frame.
    static gt3r::render::Vec3 driver_eye(std::span<const CameraMount> mounts);

private:
    // The chase view's frame: the car's heading and pitch, each following through a spring.
    bool prologue_ = false, spec_ii_ = false;
    float heading_ = 0, heading_rate_ = 0, heading_accel_ = 0;
    float pitch_ = 0, pitch_rate_ = 0;
    // The in-car view's nod: the body's pitch against the road's, on a spring.
    float nod_ = 0, nod_rate_ = 0;
    float road_pitch_ = 0;
    // The sideways look, degrees (+ right), and the stick's, radians.
    float side_held_ = 0, side_ = 0, stick_x_ = 0, stick_y_ = 0, look_ = 0;
    struct Shaker {
        float x = 0, v = 0, u = 0;
        void step(float input); // 0x384B70
    } shake_pitch_, shake_yaw_;
    // A hit's jolt of the in-car view (0x37A8E4 ..): three turns and three shifts, each a spring (0x3853A0) kicked for the
    // hit's step: pitch, yaw, roll (degrees), then across, up, along (metres).
    struct Spring {
        float x = 0, v = 0;
        void step(float input);
    };
    Spring jolt_[6];
    // The places without bit 2 (0x37B690): two wobbles that the speed drives (0x384A70: each sixtieth, on a draw under 0.3,
    // a new target in -1 .. 1; 0.4 x the strength of the way to it), and two shakers that the body's lateral and heave
    // accelerations drive (0x37AAB8: x 0.5, x 2).
    struct Wobble {
        float x = 0, target = 0;
    } wobble_pitch_, wobble_yaw_;
    Shaker shake_side_, shake_heave_;
    float shake_speed_ = 0;
    bool shake_on_ = true;
    u32 seed_ = 0x87654321u;
    float draw();
};

// A car's heading (radians about the vertical, + to the right of +z... as atan2 of its forward
// axis' x and z) and pitch (+ nose up).
float car_heading(const CarState& car);
float car_pitch(const CarState& car);

} // namespace gt4r::race
