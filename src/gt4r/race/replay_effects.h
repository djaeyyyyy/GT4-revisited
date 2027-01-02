#pragma once

// The passes over the 3D picture of the views the player does not drive in (race +0xCC8 not 0: replays, B-spec races,
// demonstrations, the scene behind a race's menus): the depth of field, the heat haze and the vignette.
// docs/formats/course.md "The passes of a replay".

#include "gt4r/race/drive_camera.h"
#include "race/replay_post.h"
#include "render/view3d.h"

#include <string>

namespace gt3r {
class IniDocument;
}
namespace gt3r::race {
struct SunParams;
}

namespace gt4r::race {

// The player's choices ([video] of config.ini):
//   heat_haze = on | off (default off: sharp pictures show its lenses slide)
//   replay_vignette = on | off (default on)
//   replay_trail = off | trail | on (default on): trail, the trail as the game draws it; on, with Full lighting a
//       shutter blur from each pixel's motion in its place (not in the driver's own views), else the trail
//   depth_of_field = off | standard | high (default high); with Full lighting drawn as a bokeh depth of field
//   lighting_shading = original | hdr | full (default original)
//   ray_tracing = off | shadows | standard | full (default off; requires lighting_shading = full)
//   tire_spray = original | original_plus | volumetric (default original)
struct ReplayEffectSettings {
    bool haze = false, vignette = true;
    enum class MotionBlur { Off, Trail, Shutter } motion_blur = MotionBlur::Shutter;
    enum class DepthOfField { Off, Standard, High } depth_of_field = DepthOfField::High;
    enum class LightingShading { Original, Hdr, Full } lighting_shading = LightingShading::Original;
    enum class RayTracing { Off, Shadows, Standard, Full } ray_tracing = RayTracing::Off;
    enum class TireSpray { Original, OriginalPlus, Volumetric } tire_spray = TireSpray::Original;
    bool operator==(const ReplayEffectSettings&) const = default;
    static ReplayEffectSettings load(const gt3r::IniDocument& config);

    bool use_hdr() const { return lighting_shading != LightingShading::Original; }
    bool use_full_lighting() const { return lighting_shading == LightingShading::Full; }
    // The ray tracing tier the passes draw (0 off .. 3 full): the setting's, with Full lighting only. The models loaded
    // for a race keep the triangles to trace when it is above 0 (GpuContext::set_ray_tracing).
    int rt_mode() const { return use_full_lighting() ? int(ray_tracing) : 0; }
    bool use_thick_original_spray() const { return tire_spray == TireSpray::OriginalPlus; }
    bool use_volumetric_spray() const { return tire_spray == TireSpray::Volumetric; }
    bool use_ps2_trail() const {
        return motion_blur == MotionBlur::Trail || (motion_blur == MotionBlur::Shutter && !use_full_lighting());
    }
    bool use_shutter_blur() const { return use_full_lighting() && motion_blur == MotionBlur::Shutter; }
    // The engine's optional passes draw them (GpuContext::prepare_cinema builds their pipelines).
    bool use_engine_passes() const { return use_hdr() || use_volumetric_spray(); }
};
// As config.ini's words, for the log: "heat_haze off, replay_vignette on, replay_trail on, depth_of_field high".
std::string describe(const ReplayEffectSettings& s);

// Where a frame is drawn: what the program's frame (0x33F2E8, 0x33E520) asks of it.
struct EffectView {
    bool replay = false; // the race's play mode is not 0 (0x3431B8, 0x33F78C)
    bool several = false; // a half of the screen or a linked one: none of the passes
};

// GT4R_CINEMA's switches the race's own drawing reads (`active`: the variable is set): its tiers 2 to 4 and its
// "nolights", "noshadows" and "nospray" words.
struct CinemaEnvSwitches {
    bool active = false, t2 = false, t3 = false, t4 = false;
    bool no_lights = false, no_shadows = false, no_spray = false;
};
CinemaEnvSwitches cinema_env_switches();

class ReplayEffects {
public:
    // A race's set-up: the lenses from the course's Env0 +0xB0 (0x496488, 0x496548).
    void setup(const gt3r::race::SunParams& env);
    // One picture of 1/60 s (RacePS2Base::vf74 -> 0x4965D8): the lenses drift, whatever the camera.
    void step() { haze_.step(); }
    // The passes of a frame from `pose` (its haze and depth-of-field wishes, focus and aperture), put into `o`; the batches are
    // kept until the next.
    void apply(gt3r::render::DrawOptions& o, const ViewPose& pose, const gt3r::render::Mat4& proj, const EffectView& view, const ReplayEffectSettings& s, float far_clip);

private:
    gt3r::race::HeatHaze haze_;
    std::vector<gt3r::race::HazeLens> lenses_;
    gt3r::render::ScreenBatch haze_batch_, vignette_batch_;
    bool vignette_ = false, haze_on_ = false;
    float nearest_focus_ = 0;
};

} // namespace gt4r::race
