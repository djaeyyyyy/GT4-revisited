#include "gt4r/race/replay_effects.h"

#include "base/config.h"
#include "race/sun_glare.h"

#include <algorithm>
#include <cstdlib>

namespace gt4r::race {

namespace {
constexpr float kFocalMm = 24; // (0x371CA8: the screen's aspect x 24 / 1000, metres; the aspect is 1 in a race)

struct CinemaEnvConfig {
    bool active = false;
    bool tier1 = false, tier2 = false, tier3 = false, tier4 = false;
    bool bloom = true, tonemap = true, auto_exposure = true;
    bool gtao = true, motion_blur = true, bokeh_dof = true;
    bool pbr = true, shadows = true, dyn_lights = true, volumetrics = true;
    bool ssgi = true, glare = true, volumetric_spray = true;

    static const CinemaEnvConfig& get() {
        static const CinemaEnvConfig cfg = [] {
            CinemaEnvConfig c;
            if (const char* env = std::getenv("GT4R_CINEMA"); env && *env) {
                const std::string e = gt3r::to_lower(env);
                c.active = true;
                c.tier1 = e.find('1') != std::string::npos || e.find("all") != std::string::npos;
                c.tier2 = e.find('2') != std::string::npos || e.find("all") != std::string::npos;
                c.tier3 = e.find('3') != std::string::npos || e.find("all") != std::string::npos;
                c.tier4 = e.find('4') != std::string::npos || e.find("all") != std::string::npos;
                if (e.find("nobloom") != std::string::npos) c.bloom = false;
                if (e.find("notonemap") != std::string::npos) c.tonemap = false;
                if (e.find("noadapt") != std::string::npos) c.auto_exposure = false;
                if (e.find("nogtao") != std::string::npos) c.gtao = false;
                if (e.find("nomblur") != std::string::npos) c.motion_blur = false;
                if (e.find("nodof") != std::string::npos) c.bokeh_dof = false;
                if (e.find("nopbr") != std::string::npos) c.pbr = false;
                if (e.find("noshadows") != std::string::npos) c.shadows = false;
                if (e.find("nolights") != std::string::npos) c.dyn_lights = false;
                if (e.find("novol") != std::string::npos) c.volumetrics = false;
                if (e.find("nossgi") != std::string::npos) c.ssgi = false;
                if (e.find("noglare") != std::string::npos) c.glare = false;
                if (e.find("nospray") != std::string::npos) c.volumetric_spray = false;
            }
            return c;
        }();
        return cfg;
    }

    void apply(gt3r::render::CinemaOptions& c) const {
        c.tier1 = tier1;
        c.tier2 = tier2;
        c.tier3 = tier3;
        c.tier4 = tier4;
        if (!bloom) c.bloom = false;
        if (!tonemap) c.tonemap = false;
        if (!auto_exposure) c.auto_exposure = false;
        if (!gtao) c.gtao = false;
        if (!motion_blur) c.motion_blur = false;
        if (!bokeh_dof) c.bokeh_dof = false;
        if (!pbr) c.pbr = false;
        if (!shadows) c.shadows = false;
        if (!dyn_lights) c.dyn_lights = false;
        if (!volumetrics) c.volumetrics = false;
        if (!ssgi) c.ssgi = false;
        if (!glare) c.glare = false;
        if (!volumetric_spray) c.volumetric_spray = false;
    }
};
}

CinemaEnvSwitches cinema_env_switches() {
    const CinemaEnvConfig& c = CinemaEnvConfig::get();
    return {c.active, c.tier2, c.tier3, c.tier4, !c.dyn_lights, !c.shadows, !c.volumetric_spray};
}

ReplayEffectSettings ReplayEffectSettings::load(const gt3r::IniDocument& config) {
    ReplayEffectSettings s;
    auto word = [&](const char* key, const char* otherwise) { return gt3r::to_lower(config.get("video", key).value_or(otherwise)); };
    s.haze = word("heat_haze", "off") == "on";
    s.vignette = word("replay_vignette", "on") != "off";
    const std::string mb = word("replay_trail", "on");
    s.motion_blur = mb == "off" ? MotionBlur::Off : mb == "trail" ? MotionBlur::Trail : MotionBlur::Shutter;
    const std::string dof = word("depth_of_field", "high");
    s.depth_of_field = dof == "off" ? DepthOfField::Off : dof == "standard" ? DepthOfField::Standard : DepthOfField::High;
    const std::string ls = word("lighting_shading", "original");
    s.lighting_shading = ls == "hdr" ? LightingShading::Hdr : ls == "full" ? LightingShading::Full : LightingShading::Original;
    const std::string rt = word("ray_tracing", "off");
    s.ray_tracing = rt == "shadows" ? RayTracing::Shadows
                  : rt == "standard" ? RayTracing::Standard
                  : rt == "full" ? RayTracing::Full
                                 : RayTracing::Off;
    const std::string spray = word("tire_spray", "original");
    s.tire_spray = spray == "volumetric" ? TireSpray::Volumetric
                 : (spray == "original_plus" || spray == "thick") ? TireSpray::OriginalPlus
                                                                  : TireSpray::Original;
    return s;
}

std::string describe(const ReplayEffectSettings& s) {
    using D = ReplayEffectSettings::DepthOfField;
    using M = ReplayEffectSettings::MotionBlur;
    using L = ReplayEffectSettings::LightingShading;
    using R = ReplayEffectSettings::RayTracing;
    const auto on = [](bool b) { return std::string(b ? "on" : "off"); };
    const std::string trail_s = s.motion_blur == M::Off ? "off" : s.motion_blur == M::Trail ? "trail" : "on";
    std::string out = "heat_haze " + on(s.haze) + ", replay_vignette " + on(s.vignette) + ", replay_trail " + trail_s + ", depth_of_field " +
                      (s.depth_of_field == D::Off ? "off" : s.depth_of_field == D::Standard ? "standard" : "high");
    if (s.lighting_shading != L::Original)
        out += std::string(", lighting_shading ") + (s.lighting_shading == L::Hdr ? "hdr" : "full");
    if (s.ray_tracing != R::Off)
        out += std::string(", ray_tracing ") + (s.ray_tracing == R::Shadows ? "shadows" : s.ray_tracing == R::Standard ? "standard" : "full");
    if (s.use_volumetric_spray())
        out += ", tire_spray volumetric";
    else if (s.use_thick_original_spray())
        out += ", tire_spray original_plus (thick)";
    return out;
}

void ReplayEffects::setup(const gt3r::race::SunParams& env) {
    haze_.setup(env);
    haze_on_ = env.has_env && env.haze, vignette_ = env.has_env && env.vignette;
    nearest_focus_ = env.has_env ? env.dof_min_focus : 0;
    vignette_batch_.clear();
    if (vignette_) gt3r::race::add_vignette(vignette_batch_, env);
    haze_batch_.clear();
}

void ReplayEffects::apply(gt3r::render::DrawOptions& o, const ViewPose& pose, const gt3r::render::Mat4& proj, const EffectView& view, const ReplayEffectSettings& s, float far_clip) {
    if (view.several) return;
    // The haze is asked for by the camera alone (0x33F568: flag 0x2000 and Env0 bit 5); only the replay script's shots have it.
    haze_batch_.clear();
    if (s.haze && haze_on_ && pose.haze && haze_.active()) {
        haze_.lenses(pose.view, proj, lenses_);
        gt3r::race::add_haze_lenses(haze_batch_, lenses_);
        o.haze = &haze_batch_;
    }
    // Lighting & shading and Tire spray & dust (the Display page) apply in races and replays alike.
    o.cinema.tier1 = s.use_hdr();
    o.cinema.tier2 = s.use_full_lighting();
    o.cinema.tier3 = s.use_full_lighting();
    o.cinema.tier4 = s.use_volumetric_spray();
    o.cinema.rt_mode = s.rt_mode();
    // The shutter blur in the replays and race cameras alone: in the driver's own views the road ahead moves over 3 pixels a
    // frame everywhere, and the blur took the place of its whole texture, a smooth patch low in the middle of the screen.
    o.cinema.motion_blur = s.use_shutter_blur() && view.replay;
    o.cinema.bokeh_dof = false;
    if (view.replay) {
        if (s.depth_of_field != ReplayEffectSettings::DepthOfField::Off && pose.depth_of_field) {
            // (0x33E520: the lens of the camera's own aperture and 24 mm, focused no nearer than Env0 +0x938.)
            o.dof.on = true, o.dof.pyramid = s.depth_of_field == ReplayEffectSettings::DepthOfField::Standard;
            o.dof.focal_mm = kFocalMm, o.dof.f_number = pose.f_number;
            o.dof.focus = std::max(pose.focus, nearest_focus_);
            o.dof.far = far_clip;
        }
        if (s.vignette && vignette_) o.vignette = &vignette_batch_;
        // With Full lighting the depth of field is the bokeh one: Standard where the camera asks for it, High also
        // focused at the camera's focus distance from the outside cameras. Not drawn: none.
        if (s.use_full_lighting() && s.depth_of_field != ReplayEffectSettings::DepthOfField::Off) {
            o.cinema.bokeh_dof = true;
            if (s.depth_of_field == ReplayEffectSettings::DepthOfField::High && !pose.on_board && pose.focus > 1.0f && pose.focus < 140.0f) {
                o.cinema.auto_dof_focus = std::max(pose.focus, nearest_focus_);
                o.cinema.auto_dof_fnumber = 2.8f;
                o.cinema.auto_dof_far = far_clip;
            }
        }
    }
    // GT4R_CINEMA (for checks and measurements) sets the tiers in place of the settings: its digits 1 to 4, or "all";
    // words such as "nobloom" or "nospray" turn single passes off (CinemaEnvConfig).
    if (const auto& env = CinemaEnvConfig::get(); env.active) {
        env.apply(o.cinema);
        if (o.cinema.tier2 && env.motion_blur) o.cinema.motion_blur = true;
        if (o.cinema.tier2 && env.bokeh_dof && view.replay) {
            o.cinema.bokeh_dof = true;
            if (!pose.on_board && pose.focus > 1.0f && pose.focus < 140.0f) {
                o.cinema.auto_dof_focus = std::max(pose.focus, nearest_focus_);
                o.cinema.auto_dof_fnumber = 2.8f;
                o.cinema.auto_dof_far = far_clip;
            }
        }
    }
}

} // namespace gt4r::race
