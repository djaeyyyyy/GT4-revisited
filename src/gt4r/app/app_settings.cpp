// App's settings: what the Settings page changes, applied to the window, the 3D device, the sound, the discs and the mods.

#include "gt4r/app/app.h"
#include "gt4r/app/game_area.h"
#include "gt4r/app/picture_shape.h"
#include "gt4r/race/replay_effects.h"
#include "gt4r/save/host_files.h"
#include "gt4r/settings/pcsx2_pack.h"

#include "audio/audio_engine.h"
#include "audio/voice_mixer.h"
#include "base/file.h"
#include "base/log.h"
#include "formats/texture_pack.h"
#include "game/save_folder.h"
#include "gt4r/formats/sound/sound_index.h"
#include "platform/document_tree.h"
#include "platform/music_folder.h"
#include "platform/render_scale.h"
#include "render/mod_shader_source.h"
#include "vfs/vfs.h"

#include <SDL3/SDL_error.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace gt4r {


namespace {

float level_of(const gt3r::IniDocument& c, const char* key, float otherwise) {
    const std::optional<std::string> v = c.get("audio", key);
    if (!v) return otherwise;
    const float f = std::strtof(v->c_str(), nullptr);
    return std::isfinite(f) ? std::clamp(f, 0.0f, 1.0f) : otherwise;
}

std::string two_digits(float v) {
    char b[16];
    std::snprintf(b, sizeof b, "%.2f", double(v));
    return b;
}

} // namespace

void App::load_settings() {
    video_ = settings::Video::load(config_);
    video_started_ = video_.gpu;
    sound_settings_.device = config_.get("audio", "device").value_or("");
    sound_settings_.music = level_of(config_, "music_volume", sound_settings_.music);
    sound_settings_.effects = level_of(config_, "effects_volume", sound_settings_.effects);
    sound_settings_.rear_cue = gt3r::to_lower(config_.get("audio", "rear_cue").value_or("on")) != "off";
    {
        const std::string i = gt3r::to_lower(config_.get("audio", "interpolation").value_or(""));
        sound_settings_.interpolation = i == "sinc" ? 2 : i == "cubic" ? 1 : 0;
        const int v = std::atoi(config_.get("audio", "voices").value_or("").c_str());
        sound_settings_.voices = std::clamp(v, gt3r::VoiceMixer::kVoices, gt3r::VoiceMixer::kMaxVoices);
    }
    // The player's music.
    SDL_CreateDirectory(default_music_dir().c_str());
    music_.set_files(data_dir_);
    music_.set_source(audio::parse_song_source(config_.get("music", "source").value_or("")));
    music_.set_same_song(gt3r::to_lower(config_.get("music", "next_race").value_or("")) == "same");
    music_.set_last_song(audio::RaceSong::parse(config_.get("music", "race_song").value_or("")));
    music_.set_list_position(std::atoi(config_.get("music", "list_position").value_or("").c_str()));
    follow_music_folder(false);
}

// --- the player's music ---

std::string App::music_folder() const {
    const std::string f = config_.get("music", "folder").value_or("");
    return f.empty() ? default_music_dir() : f;
}

bool App::music_folder_chosen() const { return !config_.get("music", "folder").value_or("").empty(); }

void App::prepare_rendering_passes() {
    if (!gpu_) return;
    const auto effects = effect_settings();
    if (effects.use_engine_passes()) gpu_->prepare_cinema(effects.rt_mode() > 0);
}

void App::set_music_folder(const std::string& path) {
    // The game's own folder picked in a picker (Android's shows it) is the default.
    if (path.empty() || gt3r::race::same_folder(path, default_music_dir())) config_.remove("music", "folder");
    else config_.set("music", "folder", path);
    save_config();
    follow_music_folder(false);
}

void App::follow_music_folder(bool rescan) {
    const std::string folder = music_folder();
    music_access_ = gt3r::platform::music_access(folder, data_dir_);
    const std::string use = music_access_ ? folder : std::string();
    if (use == music_.library().folder()) {
        if (rescan) music_.rescan();
    } else {
        music_.set_folder(use);
    }
}

bool App::show_song() const { return gt3r::to_lower(config_.get("music", "show_song").value_or("on")) != "off"; }

void App::measure_disc_music(const std::vector<int>& enabled) {
    audio::AppSound* s = vfs_ ? sound() : nullptr;
    if (!s) return;
    const int g = sound::stream_group("racing");
    const auto& groups = s->library().streams().groups;
    if (g < 0 || size_t(g) >= groups.size()) return;
    std::vector<int> pieces = enabled;
    if (pieces.empty())
        for (size_t n = 0; n < groups[size_t(g)].size(); ++n) pieces.push_back(int(n));
    std::sort(pieces.begin(), pieces.end());
    // At most eight, spread over the list: a piece takes seconds to measure (a phone many more); the list's level is their
    // mean (race_35 measures -7.7 LUFS).
    constexpr size_t kMeasured = 8;
    if (pieces.size() > kMeasured) {
        std::vector<int> some;
        for (size_t i = 0; i < kMeasured; ++i) some.push_back(pieces[i * pieces.size() / kMeasured]);
        pieces = std::move(some);
    }
    std::vector<gt3r::race::MusicLibrary::StreamOpener> songs;
    std::string names;
    for (const int n : pieces) {
        const std::string path = s->library().stream_file(g, n);
        std::optional<gt3r::Vfs::Stream> stream = path.empty() ? std::nullopt : vfs_->open_stream(path);
        if (!stream) continue;
        names += path + ':' + std::to_string(stream->size) + '\n';
        songs.push_back(audio::disc_piece_opener(*vfs_, path));
    }
    char key[24];
    std::snprintf(key, sizeof key, "%016llx", static_cast<unsigned long long>(gt3r::race::custom_song_id(names, 0)));
    if (songs.empty() || measured_key_ == key) return;
    measured_key_ = key;
    music_.library().set_disc_songs(key, std::move(songs));
    // (the loudest level a racing piece streams at: the mix table's stream level at the full option)
    music_.set_loudest_level(s->library().levels().level(0, sound::VolumeTable::Stream));
}

void App::forget_disc_music() {
    music_.library().set_disc_songs({}, {}); // (its measuring reads the disc)
    measured_key_.clear();
}

// --- the display ---

void App::set_video(const settings::Video& v) {
    const settings::Video was = video_;
    video_ = v;
    video_.save(config_);
    save_config();
    if (v.fullscreen != was.fullscreen && !scripted_ && !gt3r::platform::is_mobile() && fullscreen() != v.fullscreen) SDL_SetWindowFullscreen(window_, v.fullscreen);
    if (v.vsync != was.vsync && !run_.windowless) SDL_SetRenderVSync(renderer_, v.vsync ? 1 : 0);
    const bool restart = v.frame_rate_target != was.frame_rate_target || v.thermal != was.thermal;
    if (restart) thermal_start();
    if (restart || v.vsync != was.vsync) apply_frame_limit();
    if (v.msaa != was.msaa) apply_msaa(msaa());
    if (gpu_ && v.anisotropy != was.anisotropy) gpu_->set_anisotropy(v.anisotropy);
    if (gpu_ && v.texture_compression != was.texture_compression) gpu_->set_texture_compression(v.texture_compression);
    if (gpu_ && v.scenery_sort != was.scenery_sort) gpu_->set_scenery_sort(gt3r::render::scenery_sort_on(v.scenery_sort, gt3r::platform::is_mobile()));
    if (v.render_scale != was.render_scale || v.dynamic_resolution != was.dynamic_resolution) reset_dynamic_scale();
    if (v.texture_packs != was.texture_packs) use_texture_packs();
    log_display();
}

void App::log_display() {
    int pw = 0, ph = 0;
    if (window_) SDL_GetWindowSizeInPixels(window_, &pw, &ph);
    char head[160];
    std::snprintf(head, sizeof head, "window %dx%d pixels%s, %.0f Hz, 3D at %s of it%s", pw, ph, fullscreen() ? " (full screen)" : "", refresh_rate(),
                  gpu_ ? settings::percent(gpu_->render_scale()).c_str() : "none", dynamic_on_ ? " (dynamic)" : "");
    // (the settings in effect: the performance benchmark's where the player set none)
    settings::Video shown = video_;
    shown.msaa = gpu_ ? gpu_->msaa() : msaa(), shown.car_detail = car_detail();
    std::string line = std::string(head) + "; " + settings::describe(shown) + ", " + race::describe(effect_settings());
    if (line == display_logged_) return;
    LOG_INFO("Display: %s", line.c_str());
    display_logged_ = std::move(line);
}

bool App::fullscreen() const { return window_ && (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN); }

double App::refresh_rate() const {
    const SDL_DisplayMode* mode = window_ ? SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_)) : nullptr;
    return mode ? double(mode->refresh_rate) : 0;
}

void App::apply_frame_limit() {
#if GT3R_XR
    if (xr_) return; // (a headset paces the frames: a rate under its refresh would make it miss frames)
#endif
    if (unpaced_ || run_.windowless || device_testing()) return;
    const double hz = refresh_rate();
    const bool fixed = benchmark_ || recorder_ || !shot_path_.empty() || !sweep_.empty();
    auto rates = gt3r::render::frame_rates(video_.frame_rate_target, hz, 0, fixed, race_logging_ ? thermal_apply(float(hz)) : 0);
    detail_.set_refresh(float(hz), float(rates.draw));
    if (dynamic_on_) dynamic_.set_refresh(float(hz), float(rates.draw));
    if (unseen_) rates = gt4r::unseen_rates(rates, hz);
    if (rates == rates_) return;
    rates_ = rates;
    draw_clock_ = {};
#if defined(SDL_PLATFORM_IOS)
    display_link_ = {};
#else
    if (rates.update > 0) SDL_SetHint(SDL_HINT_MAIN_CALLBACK_RATE, std::to_string(rates.update).c_str());
    else SDL_ResetHint(SDL_HINT_MAIN_CALLBACK_RATE);
#endif
}

// Asked before every picture, so that nothing but the window's own state decides, and the first one back has its scene.
void App::follow_window() {
    const SDL_WindowFlags flags = SDL_GetWindowFlags(window_);
    UnseenRun run;
    run.minimized = flags & SDL_WINDOW_MINIMIZED, run.hidden = flags & SDL_WINDOW_HIDDEN;
    run.shown_again = window_back_, run.focused = flags & SDL_WINDOW_INPUT_FOCUS;
    run.mobile = gt3r::platform::is_mobile();
    run.windowless = run_.windowless, run.driven = run_.driven, run.recording = recorder_ != nullptr;
    run.unpaced = unpaced_, run.device_test = device_testing();
#if GT3R_XR
    run.headset = xr_ != nullptr;
#endif
    run.loading = shader_wait_.active() || (gpu_ && !gpu_->warm_progress().ready());
    if (const bool now = gt4r::unseen(run); now != unseen_) unseen_ = now, apply_frame_limit();
}

void App::set_unpaced(bool on) {
#if GT3R_XR
    if (xr_) return;
#endif
    if (run_.windowless || !renderer_ || on == unpaced_) return;
    unpaced_ = on;
    if (on) {
        SDL_SetRenderVSync(renderer_, 0);
        SDL_ResetHint(SDL_HINT_MAIN_CALLBACK_RATE);
        rates_ = {};
        draw_clock_ = {};
        // No multisampling: the export's own jittered renders smooth every edge, and each render's targets are a quarter
        // the size (the sample count is part of every pipeline: they are built again, as the setting's change does).
        if (gpu_ && gpu_->msaa() > 1) {
            gpu_->set_msaa(1);
        }
        LOG_INFO("Video export: vsync, the frame limit and multisampling off");
    } else {
        SDL_SetRenderVSync(renderer_, video_.vsync ? 1 : 0);
        unjudged_frames_ = 2; // (the export's last frame and the one after it: not the car detail's or the resolution's to judge)
        apply_frame_limit();
        apply_msaa(msaa());
        LOG_INFO("Video export done: vsync, the frame limit and multisampling put back");
    }
}

// The 3D views' size: the setting's, or the dynamic one under it. Pictures (--shot) keep the setting's.
void App::reset_dynamic_scale() {
    dynamic_on_ = false;
    if (!gpu_) return;
#if GT3R_XR
    if (xr_) return; // (the eyes are sized by [vr] resolution)
#endif
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(window_, &pw, &ph);
    // With 3D resolution on Automatic, how low dynamic resolution may go: lower on a device whose test missed 60 frames a second
    // with every setting lowered (app/device_test.cpp).
    const float lowest = !video_.render_scale && gt3r::render::device_test::result_low_floor(device_result_, device_text_) ? gt3r::platform::kMinRenderScale
                                                                                                                           : gt3r::render::DynamicScale::kMin;
    const float scale = video_.render_scale ? *video_.render_scale : gt3r::platform::auto_render_scale(pw, ph, gt3r::platform::is_mobile());
    gpu_->set_render_scale(scale);
    gpu_->set_render_ceiling(0);
    // (A scripted run keeps the setting's size for its pictures; GT4R_DYNAMIC=1 lets one use dynamic resolution, to measure it.)
    if (!video_.dynamic_resolution || (scripted_ && !SDL_getenv("GT4R_DYNAMIC"))) return;
    dynamic_on_ = true;
    const float top = video_.render_scale ? scale : std::max(scale, gt3r::platform::dynamic_ceiling(pw, ph));
    const float hz = float(refresh_rate());
    dynamic_.reset(top, hz, scale, lowest);
    if (rates_.draw > 0) dynamic_.set_refresh(hz, float(rates_.draw));
    gpu_->set_render_scale(dynamic_.scale());
    gpu_->set_render_ceiling(top); // (the targets sized once)
}

// The picture of the frame being drawn: the game's (Screen::follows_aspect) as wide as the aspect ratio makes it (a race's picture,
// Screen::view_fills_narrow, with fill down to 1:1). Revisited pages use the full window and adapt to the input device.
void App::layout_ui(bool game, bool view, bool landscape) {
    int pw = 0, ph = 0;
    SDL_GetRenderOutputSize(renderer_, &pw, &ph);
#if GT3R_XR
    if (xr_) SDL_GetCurrentRenderOutputSize(renderer_, &pw, &ph); // (the canvas stands in for the window)
#endif
    if (landscape && ui_ && pw > 0 && ph > 0) {
        int ww = 0, wh = 0;
        SDL_GetWindowSize(window_, &ww, &wh);
#if GT3R_XR
        if (xr_) ww = pw, wh = ph;
#endif
        const float scale = touch_ui_ && !gt3r::platform::is_mobile() ? float(ph) / 360 : SDL_GetWindowDisplayScale(window_);
        const gt3r::MenuDevice device = menu_devices_.current(touch_ui_, input_->kind(0) != gt3r::DeviceKind::Keyboard);
        const SDL_FRect safe = touch_ui_ ? safe_area_window() : SDL_FRect{0, 0, float(ww), float(wh)};
        ui_->landscape_layout(pw, ph, ww, wh, safe, device, scale);
        return;
    }
    const int w = game ? settings::picture_width(video_.aspect, pw, ph, view) : Ui::kWidth;
    int cur_w = 0, cur_h = 0;
    SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
    SDL_GetRenderLogicalPresentation(renderer_, &cur_w, &cur_h, &mode);
    if (cur_w != w || cur_h != Ui::kHeight || mode != SDL_LOGICAL_PRESENTATION_LETTERBOX)
        SDL_SetRenderLogicalPresentation(renderer_, w, Ui::kHeight, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    // The disc's aspect stays fixed. Its Revisited controls (replays,
    // camera editor and capture) still need to know about finger input.
    const bool touch = touch_ui_ && menu_devices_.current(true, input_ && input_->kind(0) != gt3r::DeviceKind::Keyboard)
                                       == gt3r::MenuDevice::Touch;
    if (ui_) ui_->set_layout(float(w), float(Ui::kHeight), {0, 0, float(w), float(Ui::kHeight)}, touch);
    if (touch_ui_) touch_.controls().set_game_area(float(w), float(Ui::kHeight)); // (the on-screen controls lay out beside it)
    game_area::set_width(float(w));
    shape::g_widen = stretches_16_9(); // (mods' pictures drawn narrow for a 16:9 TV drawn wider)
}

// The window clear of a phone's display cutout and rounded corners (window units): where the on-screen controls go. SDL's own safe
// area counts the system's gesture bands too, so the cutout comes from the activity where it can be read.
SDL_FRect App::safe_area_window() const {
#if GT3R_XR
    if (xr_) return {0, 0, float(xr_->canvas_width()), float(xr_->canvas_height())};
#endif
    int ww = 0, wh = 0;
    SDL_GetWindowSize(window_, &ww, &wh);
    SDL_FRect r{0, 0, float(ww), float(wh)};
    SDL_Rect sa{};
    float corner = 0;
    if (display_insets_ && ww > 0) {
        int pw = 0, ph = 0;
        SDL_GetWindowSizeInPixels(window_, &pw, &ph);
        const float k = pw > 0 ? float(ww) / float(pw) : 1.0f;
        const gt3r::platform::DisplayInsets& d = *display_insets_;
        r = {d.left * k, d.top * k, float(ww) - float(d.left + d.right) * k, float(wh) - float(d.top + d.bottom) * k};
        corner = float(d.corner_radius) * k;
    } else if (SDL_GetWindowSafeArea(window_, &sa) && sa.w > 0 && sa.h > 0) {
        r = {float(sa.x), float(sa.y), float(sa.w), float(sa.h)};
    }
    // A rectangle inset by 0.3 x the corners' radius from both edges keeps its corner on the screen (an unknown radius: about a
    // tenth of the short side).
    const float c = corner > 0 ? 0.3f * corner : 0.03f * float(std::min(ww, wh));
    const float x0 = std::max(r.x, c), y0 = std::max(r.y, c);
    const float x1 = std::min(r.x + r.w, float(ww) - c), y1 = std::min(r.y + r.h, float(wh) - c);
    return {x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
}

// The gamma: the frame goes into the pass's target, which its end puts on the window just before it is shown.
void App::begin_gamma_frame() {
    gamma_frame_ = false;
    bool headset = false;
#if GT3R_XR
    headset = xr_ != nullptr; // (the headset shows the canvases as they are)
#endif
    if (!gpu_ || headset || !gt3r::render::gamma_changes(video_.gamma)) {
        gamma_pass_.reset();
        return;
    }
    if (!gamma_pass_) gamma_pass_ = std::make_unique<gt3r::render::GammaPass>(*gpu_);
    int pw = 0, ph = 0;
    SDL_GetRenderOutputSize(renderer_, &pw, &ph);
    gamma_frame_ = gamma_pass_->begin(pw, ph);
}

// The frames drawn a second, over everything: at the top left of the window, on the app's own pages (whose header is there) at the
// bottom right.
void App::draw_fps(bool own_page) {
    if (!video_.show_fps || fps_shown_ <= 0) return;
    int lw = 0, lh = 0;
    SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
    SDL_GetRenderLogicalPresentation(renderer_, &lw, &lh, &mode);
    SDL_SetRenderLogicalPresentation(renderer_, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    int pw = 0, ph = 0;
    SDL_GetCurrentRenderOutputSize(renderer_, &pw, &ph);
    const float k = std::max(0.25f, std::min(float(pw) / Ui::kWidth, float(ph) / Ui::kHeight)); // pixels per UI unit
    char text[32];
    // Developer tools' Resolution beside the frame rate ([video] fps_resolution): the 3D views' size now (the dynamic
    // resolution's, or the setting's).
    if (video_.fps_resolution && gpu_)
        std::snprintf(text, sizeof text, "%d FPS  %d%%", int(std::lround(fps_shown_)), int(std::lround(gpu_->render_scale() * 100)));
    else
        std::snprintf(text, sizeof text, "%d FPS", int(std::lround(fps_shown_)));
    const float w = std::ceil(Ui::text_width(text)) + 8, h = Ui::kChar + 4;
    // The area it keeps to (UI units): the whole output, or on phones and tablets the part clear of the cutout and rounded corners.
    float x0 = 0, y0 = 0, x1 = float(pw) / k, y1 = float(ph) / k;
    int ww = 0, wh = 0;
    if (gt3r::platform::is_mobile() && SDL_GetWindowSize(window_, &ww, &wh) && ww > 0 && wh > 0) {
        const SDL_FRect sa = safe_area_window();
        const float sx = float(pw) / float(ww) / k, sy = float(ph) / float(wh) / k; // window units to UI units
        x0 = sa.x * sx, y0 = sa.y * sy, x1 = (sa.x + sa.w) * sx, y1 = (sa.y + sa.h) * sy;
    }
    const float x = own_page ? x1 - 2 - w : x0 + 2, y = own_page ? y1 - 2 - h : y0 + 2;
    SDL_SetRenderScale(renderer_, k, k);
    ui_->fill_round(x, y, w, h, 3, Color{0, 0, 0, 150});
    ui_->text(x + 4, y + 2, text);
    SDL_SetRenderScale(renderer_, 1, 1);
    SDL_SetRenderLogicalPresentation(renderer_, lw, lh, mode);
}

// --- the mouse ---

// The cursor goes 2 s after the mouse was last used, and comes back with it. Mouse steering (ours, as GT3 Revisited's), a
// player driving last frame: the arrow shows where the mouse steers and cannot leave the window (a pause lets it go).
void App::idle_cursor(Uint64 now) {
    const bool steering = std::exchange(driving_, false) && !scripted_ && !gt3r::platform::is_mobile() && input_ && input_->any_mouse_steering();
    if (steering != mouse_grabbed_ && window_) SDL_SetWindowMouseGrab(window_, steering), mouse_grabbed_ = steering;
    if (steering) {
        if (cursor_hidden_) SDL_ShowCursor(), cursor_hidden_ = false;
        mouse_used_ns_ = now;
        return;
    }
    if (cursor_hidden_ || scripted_) return;
    if (!mouse_used_ns_) mouse_used_ns_ = now;
    if (now - mouse_used_ns_ < 2'000'000'000) return;
    SDL_HideCursor();
    cursor_hidden_ = true;
}

void App::mouse_event(const SDL_Event& e) {
    const bool used = (e.type == SDL_EVENT_MOUSE_MOTION && e.motion.which != SDL_TOUCH_MOUSEID) ||
                      ((e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) && e.button.which != SDL_TOUCH_MOUSEID) ||
                      (e.type == SDL_EVENT_MOUSE_WHEEL && e.wheel.which != SDL_TOUCH_MOUSEID);
    if (!used) return;
    mouse_used_ns_ = SDL_GetTicksNS();
    if (cursor_hidden_) SDL_ShowCursor(), cursor_hidden_ = false;
}

// The mouse in a script (--keys): "move:<x>:<y>", "click:<x>:<y>", "back:<x>:<y>" (the right button), "wheel:<turns>:<x>:<y>",
// "drag:<x0>:<y0>:<x1>:<y1>", in UI units. Use mousedown, move and mouseup to hold a drag across frames.
bool App::pointer_token(const std::string& token) {
    const std::vector<std::string_view> part = gt3r::split(token, ':');
    const auto num = [&part](size_t i) { return float(std::atof(std::string(part[i]).c_str())); };
    const std::string_view what = part.empty() ? std::string_view() : part[0];
    // Deliver the same sequence to both input paths. The lobby and the camera tools
    // read SDL events directly, while most screens use the app's gestures.
    auto send = [&](const SDL_Event& e) {
        pointer_.event(e, ui_ && ui_->landscape());
        screen_event(e);
    };
    auto button = [&](bool down, Uint8 which, float x, float y) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.down = down, e.button.button = which, e.button.x = x, e.button.y = y;
        send(e);
    };
    if ((what == "click" || what == "back") && part.size() == 3) {
        const Uint8 which = what == "back" ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
        button(true, which, num(1), num(2));
        button(false, which, num(1), num(2));
    } else if ((what == "mousedown" || what == "mouseup") && part.size() == 3) {
        button(what == "mousedown", SDL_BUTTON_LEFT, num(1), num(2));
    } else if (what == "wheel" && part.size() == 4) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_WHEEL;
        e.wheel.y = num(1), e.wheel.mouse_x = num(2), e.wheel.mouse_y = num(3);
        send(e);
    } else if ((what == "move" && part.size() == 3) || (what == "drag" && part.size() == 5)) {
        const bool drag = what == "drag";
        if (drag) button(true, SDL_BUTTON_LEFT, num(1), num(2));
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.x = num(drag ? 3 : 1), e.motion.y = num(drag ? 4 : 2);
        if (drag) {
            e.motion.state = SDL_BUTTON_LMASK;
            e.motion.xrel = num(3) - num(1), e.motion.yrel = num(4) - num(2);
        }
        send(e);
        if (drag) button(false, SDL_BUTTON_LEFT, num(3), num(4));
    } else return false;
    return true;
}

// --- the sound ---

void App::set_sound(const Sound& s) {
    sound_settings_ = s;
    if (s.device.empty()) config_.remove("audio", "device");
    else config_.set("audio", "device", s.device);
    config_.set("audio", "music_volume", two_digits(s.music));
    config_.set("audio", "effects_volume", two_digits(s.effects));
    config_.set("audio", "rear_cue", s.rear_cue ? "on" : "off");
    static const char* kInterp[] = {"gaussian", "cubic", "sinc"};
    config_.set("audio", "interpolation", kInterp[std::clamp(s.interpolation, 0, 2)]);
    config_.set("audio", "voices", std::to_string(s.voices));
    save_config();
    apply_sound();
}

void App::apply_sound() {
    if (!audio_) return;
    if (audio_->output_device() != sound_settings_.device) audio_->set_output_device(sound_settings_.device);
    audio_->set_music_volume(recorder_ ? 0.0f : sound_settings_.music); // (a recording has no music: video_recorder.h)
    audio_->set_sfx_volume(sound_settings_.effects);
    if (sound_) audio_->voices().set_surround_cue(sound_settings_.rear_cue); // (AppSound puts the game's on)
    audio_->voices().set_interpolation(gt3r::VoiceMixer::Interpolation(std::clamp(sound_settings_.interpolation, 0, 2)));
    audio_->voices().set_voice_limit(sound_settings_.voices);
}

// --- discs ---

std::vector<std::string> App::recent_discs() const {
    std::vector<std::string> list = gt3r::platform::load_recent_discs(config_);
    if (list.empty())
        if (const auto d = config_.get("game", "disc"); d && !d->empty()) list.push_back(*d); // (a config from before the list)
    return list;
}

std::optional<gt3r::platform::DiscRecord> App::disc_record(const std::string& path) const { return gt3r::platform::load_disc_record(config_, path); }

void App::forget_disc(const std::string& path) {
    gt3r::platform::save_recent_discs(config_, gt3r::platform::remove_recent_disc(recent_discs(), path));
    save_config();
}

// --- saves ---

bool App::save_dir_chosen() const { return !config_.get("saves", "folder").value_or("").empty(); }

std::string App::save_dir() const {
    std::string dir = config_.get("saves", "folder").value_or("");
    if (dir.empty()) return data_dir_;
    if (dir.back() != '/' && dir.back() != '\\') dir += '/';
    return dir;
}

std::string App::games_dir() const { return save_dir() + (disc_ ? own_games_folder(disc_->info()) : std::string()); }

std::string App::set_save_dir(const std::string& path, bool* has_its_own) {
    std::string to = path;
    if (!to.empty() && to.back() != '/' && to.back() != '\\') to += '/';
    // (The data folder picked in a picker, as Android's and iOS's show it: the default.)
    if (to == data_dir_ || gt3r::game::same_save_folder(to, data_dir_)) to.clear();
    const std::string from = save_dir(), target = to.empty() ? data_dir_ : to;
    if (from == target || gt3r::game::same_save_folder(from, target)) return {};
    // (Android: a folder picked in the system's picker, its tree URI: read and written through its provider, save/host_files.h.)
    const std::string shown = gt3r::platform::is_document_tree_path(target) ? std::string("the selected folder") : target;
    host::make_dirs(target);
    // It can be written in: a file made and taken away again.
    {
        const std::string probe = target + ".gt4r-folder-check";
        const u8 byte = 0;
        if (!host::write(probe, gt3r::ByteSpan(&byte, 1))) return "Cannot save files in " + shown;
        host::remove(probe);
    }
    if (has_its_own) *has_its_own = host::exists(target + "memorycard") || host::exists(target + "games") || host::exists(target + "spec-ii/memorycard") ||
                                     host::exists(target + "spec-ii/games") || host::exists(target + "campaigns");
    // What the new folder does not have is copied there; nothing of either is written over or taken away (a copy that fails is
    // taken away again).
    std::vector<std::string> copied;
    std::vector<std::string> parts{"campaigns"};
    for (const char* games : {"", "spec-ii/"}) // (own_games_folder: the other Gran Turismo 4 discs', and Spec II's)
        for (const char* part : {"memorycard", "memorycard2", "games", "replays", "photos", "usb"}) parts.push_back(std::string(games) + part);
    for (const std::string& part : parts) {
        const std::string a = from + part, b = target + part;
        if (!host::exists(a) || host::exists(b)) continue;
        if (part.rfind("spec-ii/", 0) == 0) host::make_dirs(target + "spec-ii");
        if (!host::copy_all(a, b)) {
            const std::string why = SDL_GetError();
            LOG_WARN("Save folder: %s: %s", a.c_str(), why.c_str());
            host::remove_all(b);
            for (const std::string& done : copied) host::remove_all(done);
            return "Could not copy saves to " + shown + (why.empty() ? std::string() : " (" + why + ")");
        }
        copied.push_back(b);
    }
#if defined(SDL_PLATFORM_ANDROID)
    // The access to a picked folder the game leaves.
    if (const std::string old = gt3r::platform::document_tree_of(from); !old.empty() && old != gt3r::platform::document_tree_of(target))
        gt3r::platform::forget_document_tree(old);
#endif
    if (to.empty()) config_.remove("saves", "folder");
    else config_.set("saves", "folder", to);
    save_config();
    if (disc_ && !own_games_folder(disc_->info()).empty()) host::make_dirs(games_dir());
    LOG_INFO("Save folder: %s", target.c_str());
    return {};
}

bool App::save_dir_reachable() const {
    if (!save_dir_chosen()) return true;
    const std::string dir = save_dir();
#if defined(SDL_PLATFORM_ANDROID)
    if (const std::string tree = gt3r::platform::document_tree_of(dir); !tree.empty())
        return gt3r::platform::document_tree_access(tree) && host::is_dir(tree);
#endif
    return host::is_dir(dir);
}

// --- mods ---

// The enabled mods' pictures stand in for the game's textures from what loads next on.
void App::use_texture_packs() {
    course_ahead_.forget(); // (built with the pictures before)
    gt3r::texture_pack::set_pack(vfs_ && video_.texture_packs ? vfs_->textures() : nullptr);
    // (Stretch images to 16:9's automatic: whether these mods have pictures squeezed for a 16:9 TV)
    mods_squeezed_ = false;
    if (vfs_ && video_.texture_packs)
        for (const auto& m : vfs_->mods())
            if (m.active() && settings::mod_squeezed_for_16_9(m)) {
                mods_squeezed_ = true;
                LOG_INFO("Mod %s: pictures drawn for a 16:9 TV (Stretch images to 16:9, automatic: on)", m.id.c_str());
                break;
            }
}

void App::apply_mod_effects() {
    overlays.set_language(disc_->info().language);
    overlays.reload(vfs_.get(), config_, disc_->info().key);
    if (gpu_) gpu_->set_mod_shaders(vfs_ ? vfs_->shader_passes() : std::vector<gt3r::render::ModShaderPass>{});
}

void App::rescan_mods(std::vector<gt3r::ModInfo>* scanned) {
    if (!vfs_) return;
    forget_disc_music(); // (mods may replace the pieces)
    course_ahead_.forget();
    if (scanned) vfs_->apply_mods(std::move(*scanned));
    else vfs_->scan_mods(mods_dir(), &config_);
    apply_mod_effects();
    pcsx2_relister_.start(*vfs_);
    use_texture_packs();
    sound_.reset(); // (its banks are read again, as the database is)
    db_.reset(), db_tried_ = false;
    ++mods_generation_;
}

void App::set_mod_enabled(const std::string& id, bool on) {
    if (!vfs_) return;
    forget_disc_music();
    course_ahead_.forget();
    config_.set(vfs_->mods_section(), id, on ? "on" : "off");
    save_config();
    vfs_->set_mod_enabled(id, on);
    if (on) pcsx2_relister_.start(*vfs_); // Refresh a newly enabled pack loaded from its saved listing.
    apply_mod_effects();
    use_texture_packs();
    sound_.reset(); // (its banks are read again, as the database is)
    db_.reset(), db_tried_ = false;
    ++mods_generation_;
}

void App::push_dropped_mod(const std::string& path) {
    SDL_LockMutex(dialog_mutex_);
    dropped_mod_ = path;
    SDL_UnlockMutex(dialog_mutex_);
}

} // namespace gt4r
