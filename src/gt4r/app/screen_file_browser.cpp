// The game's own file browser (the engine's platform/file_window.h): the folders and files on this computer, on a page of the
// game, for a file to open, a folder, or a place to save a file. A VR headset shows only the game's pages, so there it takes the
// place of the system's file window; elsewhere it opens when the system's file window cannot.

#include "gt4r/app/app.h"
#include "gt4r/app/page.h"

#include "base/file.h"
#include "platform/file_window.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace gt4r {

namespace {

using Request = gt3r::platform::FileWindowRequest;

class FileBrowserScreen : public Screen {
public:
    FileBrowserScreen(Request request, gt3r::platform::FileWindowAnswer answer) : request_(std::move(request)), answer_(std::move(answer)) {
        go(gt3r::platform::browse_start_folder(request_.browse_start.empty() ? request_.start : request_.browse_start));
    }
    ~FileBrowserScreen() override { finish(""); } // (closed with the pages under it: cancelled)

    bool menu_input_any_device() const override { return true; }

    bool landscape_ui() const override { return true; }
    void update(App& app, double) override {
        build(app);
        if (app.menu().pressed(PadButton::Circle) || app.menu().pressed(PadButton::Triangle)) {
            close(app, "");
            return;
        }
        rows_.update(app);
        if (!next_.empty()) go(std::exchange(next_, {}));
        build(app);
    }

    void render(App& app, Ui& ui) override {
        page_header(app, ui, title(), dir_, "Cancel");
        rows_.render(ui, gt3r::menu_body(ui));
        ui.footer("{Up/Down} Select   {Cross} Choose   {Triangle} Cancel");
    }

private:
    std::string title() const {
        std::string t = !request_.title.empty() ? request_.title
                        : request_.kind == Request::Kind::OpenFolder ? "Choose a folder"
                        : request_.kind == Request::Kind::SaveFile   ? "Save a file"
                                                                     : "Choose a file";
        return t;
    }

    void finish(const std::string& path) {
        if (!answer_) return;
        auto answer = std::move(answer_);
        answer_ = nullptr;
        answer(path, "");
    }

    void close(App& app, const std::string& path) {
        app.pop();
        finish(path);
    }

    void go(std::string dir) {
        dir_ = std::move(dir);
        folders_.clear(), files_.clear();
        for (const gt3r::HostDirEntry& e : gt3r::host_dir_entries(dir_)) {
            if (e.name.empty() || e.name[0] == '.') continue;
            if (e.dir) folders_.push_back(e);
            else if (request_.kind != Request::Kind::OpenFolder && gt3r::platform::browse_matches(e.name, request_.extensions)) files_.push_back(e);
        }
        places_ = gt3r::platform::browse_places();
        rows_.selected = -1;
        rows_.scroll = {};
    }

    void build(App& app) {
        namespace fw = gt3r::platform;
        App* a = &app;
        rows_.rows.clear();
        if (request_.kind == Request::Kind::OpenFolder) rows_.action("Choose this folder", "", "", [this, a] { close(*a, dir_); });
        if (request_.kind == Request::Kind::SaveFile) {
            const std::string path = fw::browse_child(dir_, request_.name, false);
            rows_.action((gt3r::host_path_exists(path) ? "Replace " : "Save here as ") + request_.name, "", "", [this, a, path] { close(*a, path); });
        }
        if (!files_.empty()) {
            rows_.heading(request_.kind == Request::Kind::SaveFile ? "Replace a file" : "Files here");
            for (const gt3r::HostDirEntry& e : files_) {
                const std::string path = fw::browse_child(dir_, e.name, false);
                rows_.action(e.name, fw::browse_size_text(e.size), "", [this, a, path] { close(*a, path); });
            }
        }
        rows_.heading("Folders");
        if (std::string up = fw::browse_parent(dir_); !up.empty()) rows_.action("Up one folder", "..", "", [this, up] { next_ = up; });
        for (const gt3r::HostDirEntry& e : folders_) {
            const std::string dir = fw::browse_child(dir_, e.name, true);
            rows_.action(e.name, "", "", [this, dir] { next_ = dir; });
        }
        rows_.heading("Places");
        for (const fw::BrowsePlace& p : places_) {
            const std::string dir = p.dir;
            rows_.action(p.name, p.dir, "", [this, dir] { next_ = dir; });
        }
    }

    Request request_;
    gt3r::platform::FileWindowAnswer answer_;
    PageRows rows_;
    std::string dir_, next_;
    std::vector<gt3r::HostDirEntry> folders_, files_;
    std::vector<gt3r::platform::BrowsePlace> places_;
};

} // namespace

std::unique_ptr<Screen> make_file_browser_screen(gt3r::platform::FileWindowRequest request, gt3r::platform::FileWindowAnswer answer) {
    return std::make_unique<FileBrowserScreen>(std::move(request), std::move(answer));
}

} // namespace gt4r
