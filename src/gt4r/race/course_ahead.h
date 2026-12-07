#pragma once

// A race's course, read and built on a thread while the menus are still up: the race's load (RaceWorld) takes it and only
// uploads it. One course at a time, none kept during a race.

#include "gt4r/base/types.h"
#include "render/deferred_uploads.h"

#include <condition_variable>
#include <future>
#include <memory>
#include <mutex>
#include <string>

namespace gt3r {
class Vfs;
}
namespace gt3r::render {
class GpuContext;
}

namespace gt4r::race {

class CourseScene;

// A course's reading and building. Its destructor waits for the thread.
class CourseJob {
public:
    ~CourseJob();

    // The course file once read (waiting for it); null when it could not be.
    std::shared_ptr<const Bytes> file();
    // Whether scene() returns at once.
    bool ready();
    // The scene once built (waiting for it), its uploads done here, on the GPU's thread; null when it could not be built.
    std::unique_ptr<CourseScene> scene();

private:
    friend class CourseAhead;
    CourseJob(const gt3r::Vfs& vfs, std::string course, int section);
    void make(gt3r::render::GpuContext& gpu);
    void drop();

    const gt3r::Vfs& vfs_;
    const std::string course_;
    const int section_;
    std::string asked_; // the label want() was given ("r_" before a reversed course the disc lacks); the main thread's
    std::mutex mutex_; // what follows
    std::condition_variable changed_;
    bool read_ = false, done_ = false, dropped_ = false;
    std::shared_ptr<const Bytes> file_;
    gt3r::render::DeferredUploads uploads_;
    std::unique_ptr<CourseScene> scene_;
    std::future<void> thread_; // (last: ended before the rest goes)
};

// The main thread's.
class CourseAhead {
public:
    // Starts on the course (a label as the menus give it, "r_" before a reversed one's) unless it is the one there; another one
    // there is let go first. Does not wait for it: may be called every frame. Nothing, the one there kept, when `course` is empty
    // or not on the disc, or `vfs` or `gpu` is null.
    void want(const gt3r::Vfs* vfs, gt3r::render::GpuContext* gpu, std::string course);
    // The job of exactly this course file (crs/<course>) and road section (CourseScene's); null when there is none, another one
    // being let go.
    std::unique_ptr<CourseJob> take(const gt3r::Vfs* vfs, const std::string& course, int section);
    // Lets go of the course without waiting: the menus are left.
    void drop();
    // The same, waiting for the thread: before the disc, its mods, the texture packs or the 3D device change or go.
    void forget();

private:
    std::unique_ptr<CourseJob> job_;
};

} // namespace gt4r::race
