#pragma once

// The same disc-backed course page can be pushed as a screen or embedded
// in the lobby while that screen continues to handle network events.
#include "app/course_pages.h"
#include "gt4r/app/app.h"

namespace gt4r {

class CoursePicker final : private gt3r::CourseSide {
public:
    explicit CoursePicker(App& app);
    ~CoursePicker() override;
    using Result = gt3r::CoursePages::Result;
    void open(const std::vector<gt3r::PickerCourse>& courses, int current, std::string origin = "Online battle");
    // The lobby uses the same cropped disc still and cache as the picker.
    bool draw_preview(const std::string& course, const SDL_FRect& dst);
    Result update() { return page_.update(); }
    int course() const { return page_.course(); }
    void render(Ui& ui) { page_.render(ui); }
    void event(const SDL_Event& e) { page_.event(e); }
    void close() { page_.close(); }
    // Finish any asynchronous road read and drop cached assets before a mod rescan.
    void reset_pictures();
    void cancel_contact() { page_.cancel_contact(); }
    bool clickable(float x, float y) const { return page_.clickable(x, y); }

private:
    SDL_Renderer* renderer() override { return app_.renderer(); }
    const gt3r::MenuInput& menu() override { return app_.menu(); }
    void sound(const char* name) override;
    bool course_has_diagram(const std::string&) override;
    bool course_map(const std::string&, const SDL_FRect&, float) override;
    bool course_logo(const std::string&, const SDL_FRect&, float) override;
    bool course_still(const std::string&, const SDL_FRect&, bool, float) override;

    void load_pictures();
    struct Pictures;
    App& app_;
    std::unique_ptr<Pictures> pictures_;
    gt3r::CoursePages page_;
};

std::unique_ptr<Screen> make_course_picker(App& app, std::string origin, std::vector<gt3r::PickerCourse> courses,
                                           const std::string& current, std::function<void(const std::string&)> chosen);

} // namespace gt4r
