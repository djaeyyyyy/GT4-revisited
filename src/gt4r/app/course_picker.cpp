#include "gt4r/app/course_picker.h"

#include "gt4r/app/car_icon.h"
#include "gt4r/audio/app_sound.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway_gtrw.h"
#include "gt4r/menu/faces_movie.h"
#include "video/ipu.h"
#include "video/yuv.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <future>
#include <map>

namespace gt4r {

namespace {

// Prefer the variant's own assets. Some reverse and TT layouts share
// their course's original pictures, but keep a separate road file.
template<class Exists>
std::string picture_key(const std::string& label, Exists exists) {
    if (exists(label)) return label;
    const auto base = label.starts_with("r_") ? label.substr(2) : label.starts_with("tt_") ? label.substr(3) : label;
    if (base != label && exists(base)) return base;
    if (base == "gymkhana_free" && exists("gymkhana")) return "gymkhana";
    return {};
}

u32 read_distance(const gt3r::Vfs& vfs, const std::string& label) {
    try {
        const auto file = vfs.read("crs/" + label);
        if (!file) return 0;
        const auto course_file = course::CourseFile::parse(*file);
        const auto road = course_file.section(*file, course::kSlotRunway);
        const auto legacy = course_file.section(*file, course::kSlotRoadGtrw);
        // Read only the lap length. Prologue uses the older GTRW header.
        const float m = course::Runway::is_runway(road) ? std::bit_cast<float>(rd32(road, 0x14))
                      : course::is_gtrw(legacy) ? std::bit_cast<float>(rd32(legacy, 0x18)) : 0;
        return m > 0 && m < 1e6f ? u32(m + 0.5f) : 0;
    } catch (const std::exception&) {
        return 0;
    }
}

} // namespace

// Constructed only on the first visit. Keep the compressed archive, but
// only one decoded still, one map and one logo, independent of catalog size.
struct CoursePicker::Pictures {
    explicit Pictures(App& app) : vfs(*app.vfs()), tt(app.ui().title() == gt3r::MenuTitle::TT) {
        prologue = !tt && app.db() && app.db()->prologue();
        const char* project = tt ? "tt" : prologue ? "prologue" : "main";
        for (const char* root : {project, "preview"}) {
            try {
                auto data = vfs.read(menu::movie_stills_path(root));
                if (!data) continue;
                auto entries = gt3r::video::parse_ipua(*data);
                for (const auto& e : entries) stills.emplace(e.name, e);
                archive = std::move(*data);
                break;
            } catch (const std::exception&) {
                // Missing or malformed previews must never prevent selection.
            }
        }
    }

    void select(App& app, const std::string& label) {
        if (label == current) return;
        current = label;
        const auto piece = [&](const std::string& folder) {
            const auto path = "piece/" + folder + "/";
            const auto key = picture_key(label, [&](const std::string& s) { return vfs.exists(path + s + ".img"); });
            return key.empty() ? std::string{} : path + key + ".img";
        };
        map_path = piece("crs_map");
        logo_path = piece("crs_logo");
        photo.reset();
        const auto key = picture_key(label, [&](const std::string& s) { return stills.contains(s); });
        if (key.empty()) return;
        const auto& e = stills.at(key);
        try {
            const auto frame = gt3r::video::decode_ipum(ByteSpan(archive).subspan(e.offset, e.size));
            const auto pixels = gt3r::video::frame_to_rgba(frame);
            photo.reset(SDL_CreateTexture(app.renderer(), SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, frame.width, frame.height));
            if (!photo) return;
            if (!SDL_UpdateTexture(photo.get(), nullptr, pixels.data(), frame.width * 4)) photo.reset();
            else SDL_SetTextureScaleMode(photo.get(), SDL_SCALEMODE_LINEAR);
        } catch (const std::exception&) {
            photo.reset();
        }
    }

    u32 distance(const std::string& label) {
        // Packed courses can take longer than a frame to read. Keep at most
        // one road read in flight, even while holding a direction.
        if (reading.valid() && reading.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
            distances[requested] = reading.get();
        if (auto i = distances.find(label); i != distances.end()) return i->second;
        if (!reading.valid()) {
            requested = label;
            reading = std::async(std::launch::async, read_distance, std::cref(vfs), label);
        }
        return 0;
    }

    const gt3r::Vfs& vfs;
    const bool tt;
    bool prologue = false;
    std::string current, map_path, logo_path;
    Bytes archive;
    std::map<std::string, gt3r::video::IpuArchiveEntry> stills;
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> photo{nullptr, SDL_DestroyTexture};
    DiscPicture map{true}, logo{true};
    std::map<std::string, u32> distances;
    std::string requested;
    std::future<u32> reading;
};

CoursePicker::CoursePicker(App& app) : app_(app) {}
CoursePicker::~CoursePicker() = default;

void CoursePicker::open(const std::vector<gt3r::PickerCourse>& courses, int current, std::string origin) {
    load_pictures();
    page_.set_origin(std::move(origin));
    page_.open(*this, courses, current, [this](const std::string& label) {
        return pictures_ ? pictures_->distance(label) : 0;
    });
}

void CoursePicker::reset_pictures() {
    pictures_.reset(); // Destroying the async future waits for the reader using the current VFS.
}

void CoursePicker::load_pictures() {
    if (!pictures_ && app_.vfs()) pictures_ = std::make_unique<Pictures>(app_);
}

bool CoursePicker::draw_preview(const std::string& course, const SDL_FRect& dst) {
    load_pictures();
    return course_still(course, dst, true, 1);
}

void CoursePicker::sound(const char* name) {
    if (auto* audio = app_.sound()) audio->menu().play(name);
}

bool CoursePicker::course_has_diagram(const std::string& label) {
    if (!pictures_) return false;
    pictures_->select(app_, label);
    return !pictures_->map_path.empty() || !pictures_->logo_path.empty();
}

bool CoursePicker::course_still(const std::string& label, const SDL_FRect& dst, bool cover, float alpha) {
    if (!pictures_ || dst.w <= 0 || dst.h <= 0) return false;
    pictures_->select(app_, label);
    SDL_Texture* photo = pictures_->photo.get();
    if (!photo) return false;
    // GT4 places a second, scaled view inside the still. Use the inner
    // picture to avoid repeating the scenery at its edges. TT and Prologue
    // instead have black borders and an off-center active image.
    const SDL_FRect area = pictures_->tt ? SDL_FRect{24, 14, 592, 300}
                           : pictures_->prologue ? SDL_FRect{64, 50, 384, 300}
                                                 : SDL_FRect{80, 75, 480, 298};
    // Coordinates refer to the native 448-line frames. Scale the same
    // area for 512-line frames and account for the 4:3 display aspect.
    const float frame_w = pictures_->prologue ? 512.0f : 640.0f;
    const float sx = float(photo->w) / frame_w, sy = float(photo->h) / 448;
    SDL_FRect src{area.x * sx, area.y * sy, area.w * sx, area.h * sy};
    const float aspect = (4.0f / 3) * (area.w / frame_w) / (area.h / 448);
    const float target = dst.w / dst.h;
    SDL_FRect at = dst;
    if (cover) {
        if (target > aspect) {
            const float h = src.h * aspect / target;
            // Keep the start gantry visible on a wide display.
            src.y += (src.h - h) * (pictures_->tt || pictures_->prologue ? 0.40f : 0.21f);
            src.h = h;
        } else {
            const float w = src.w * target / aspect;
            src.x += (src.w - w) * 0.5f;
            src.w = w;
        }
    } else {
        if (target > aspect) at.w = dst.h * aspect, at.x += (dst.w - at.w) * 0.5f;
        else at.h = dst.w / aspect, at.y += (dst.h - at.h) * 0.5f;
    }
    SDL_SetTextureAlphaModFloat(photo, alpha);
    return SDL_RenderTexture(app_.renderer(), photo, &src, &at);
}

bool CoursePicker::course_map(const std::string& label, const SDL_FRect& dst, float alpha) {
    if (!pictures_) return false;
    pictures_->select(app_, label);
    return pictures_->map.draw_in(app_, pictures_->map_path, dst, alpha);
}

bool CoursePicker::course_logo(const std::string& label, const SDL_FRect& dst, float alpha) {
    if (!pictures_) return false;
    pictures_->select(app_, label);
    return pictures_->logo.draw_in(app_, pictures_->logo_path, dst, alpha);
}

namespace {

class CourseScreen final : public Screen {
public:
    CourseScreen(App& app, std::string origin, std::vector<gt3r::PickerCourse> courses, const std::string& current,
                 std::function<void(const std::string&)> chosen)
        : courses_(std::move(courses)), chosen_(std::move(chosen)), picker_(app) {
        const auto i = std::find_if(courses_.begin(), courses_.end(), [&](const auto& c) { return c.label == current; });
        picker_.open(courses_, i == courses_.end() ? 0 : int(i - courses_.begin()), std::move(origin));
    }

    bool landscape_ui() const override { return true; }
    void on_event(App&, const SDL_Event& e) override { picker_.event(e); }
    void cancel_contact() override { picker_.cancel_contact(); }
    void render(App&, Ui& ui) override { picker_.render(ui); }
    void update(App& app, double) override {
        const auto result = picker_.update();
        if (result == CoursePicker::Result::None) return;
        if (result == CoursePicker::Result::Chosen) chosen_(courses_[size_t(picker_.course())].label);
        app.pop();
    }

private:
    std::vector<gt3r::PickerCourse> courses_;
    std::function<void(const std::string&)> chosen_;
    CoursePicker picker_;
};

} // namespace

std::unique_ptr<Screen> make_course_picker(App& app, std::string origin, std::vector<gt3r::PickerCourse> courses,
                                           const std::string& current, std::function<void(const std::string&)> chosen) {
    return std::make_unique<CourseScreen>(app, std::move(origin), std::move(courses), current, std::move(chosen));
}

} // namespace gt4r
