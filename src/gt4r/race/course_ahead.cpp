#include "gt4r/race/course_ahead.h"

#include "base/log.h"
#include "gt4r/race/course_scene.h"
#include "vfs/vfs.h"

#include <chrono>
#include <exception>
#include <optional>
#include <system_error>
#include <utility>

namespace gt4r::race {

CourseJob::CourseJob(const gt3r::Vfs& vfs, std::string course, int section) : vfs_(vfs), course_(std::move(course)), section_(section) {}
CourseJob::~CourseJob() = default;

std::shared_ptr<const Bytes> CourseJob::file() {
    std::unique_lock lock(mutex_);
    changed_.wait(lock, [this] { return read_; });
    return file_;
}

bool CourseJob::ready() {
    std::lock_guard lock(mutex_);
    return done_;
}

std::unique_ptr<CourseScene> CourseJob::scene() {
    {
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [this] { return done_; });
    }
    uploads_.run(); // (the thread is past them)
    return std::move(scene_);
}

// The thread's work.
void CourseJob::make(gt3r::render::GpuContext& gpu) {
    const auto start = std::chrono::steady_clock::now();
    const auto ms = [&start] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); };
    std::shared_ptr<const Bytes> file;
    gt3r::render::DeferredUploads uploads;
    std::unique_ptr<CourseScene> scene; // (after its uploads: gone before them)
    double read_ms = 0;
    const auto dropped = [this] {
        std::lock_guard lock(mutex_);
        return dropped_;
    };
    try {
        if (!dropped())
            if (std::optional<Bytes> f = vfs_.read("crs/" + course_)) file = std::make_shared<const Bytes>(std::move(*f));
        read_ms = ms();
        {
            std::lock_guard lock(mutex_);
            read_ = true;
            if (!dropped_) file_ = file;
        }
        changed_.notify_all();
        if (file && !dropped()) {
            gt3r::render::DeferredUploads::Scope scope(uploads);
            scene = std::make_unique<CourseScene>(gpu, *file, course_, section_);
        }
    } catch (const std::exception& e) { // (the race's load reads or builds it itself, and says what is wrong)
        LOG_WARN("Course %s not built ahead: %s", course_.c_str(), e.what());
        scene.reset(), uploads = {};
    }
    if (scene) LOG_INFO("Course %s built ahead: read in %.0f ms, built in %.0f ms", course_.c_str(), read_ms, ms() - read_ms);
    {
        std::lock_guard lock(mutex_);
        if (!dropped_) uploads_ = std::move(uploads), scene_ = std::move(scene);
        read_ = done_ = true;
    }
    changed_.notify_all();
}

void CourseJob::drop() {
    gt3r::render::DeferredUploads uploads;
    std::unique_ptr<CourseScene> scene; // (after its uploads, as in make())
    std::lock_guard lock(mutex_);
    dropped_ = true;
    file_.reset();
    scene = std::move(scene_), uploads = std::exchange(uploads_, {});
}

void CourseAhead::want(const gt3r::Vfs* vfs, gt3r::render::GpuContext* gpu, std::string course) {
    if (!vfs || !gpu || course.empty()) return;
    constexpr int kNoSection = -1; // (a license test's and a mission's are known only to their race)
    const auto begun = [&] { return job_ && !job_->dropped_ && &job_->vfs_ == vfs && job_->course_ == course && job_->section_ == kNoSection; };
    // The one there, by the label it was asked for: before the disc is asked, as this is called every frame.
    if (job_ && !job_->dropped_ && &job_->vfs_ == vfs && job_->asked_ == course) return;
    std::string asked = course;
    // A reversed course the disc does not have is driven forward (as the race takes it).
    if (!vfs->exists("crs/" + course) && course.starts_with("r_")) course.erase(0, 2);
    if (begun()) {
        job_->asked_ = std::move(asked);
        return;
    }
    if (!vfs->exists("crs/" + course)) return;
    if (job_) {
        std::lock_guard lock(job_->mutex_);
        job_->dropped_ = true;
    }
    std::unique_ptr<CourseJob> job(new CourseJob(*vfs, std::move(course), kNoSection));
    job->asked_ = std::move(asked);
    try {
        job->thread_ = std::async(std::launch::async, [made = job.get(), gpu, before = std::move(job_)]() mutable {
            before.reset(); // (waits for its thread: one course at a time)
            made->make(*gpu);
        });
    } catch (const std::system_error& e) { // no thread to give: the race's load builds the course itself
        LOG_WARN("Course %s not built ahead: %s", job->course_.c_str(), e.what());
        job->read_ = job->done_ = true;
    }
    job_ = std::move(job);
}

std::unique_ptr<CourseJob> CourseAhead::take(const gt3r::Vfs* vfs, const std::string& course, int section) {
    if (job_ && !job_->dropped_ && &job_->vfs_ == vfs && job_->course_ == course && job_->section_ == section) return std::move(job_);
    drop();
    return nullptr;
}

void CourseAhead::drop() {
    if (job_) job_->drop();
}

void CourseAhead::forget() {
    drop();
    job_.reset();
}

} // namespace gt4r::race
