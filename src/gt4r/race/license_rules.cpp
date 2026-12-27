#include "gt4r/race/license_rules.h"

#include "base/ee_float.h"
#include "base/ee_math.h"
#include "gt4r/race/race_display.h"
#include "gt4r/sim/ai/course_lines.h"
#include "gt4r/sim/session.h"

#include <algorithm>
#include <cmath>

namespace gt4r::race {

LicenseRules LicenseRules::from_row(std::span<const u8> r, bool online_test) {
    LicenseRules l;
    if (r.size() < 0x8C) return l;
    l.kind = r[0x44];
    l.opponents = r[0x3E] > 0 ? r[0x3E] - 1 : 0;
    l.x41 = r[0x86];
    l.time_limit = r[0x87];
    l.x4a = r[0x88];
    l.pylons = r[0x75];
    l.wall_limit = r[0x8A];
    l.car_limit = r[0x8B];
    if (online_test) {
        if (l.wall_limit == 0) l.wall_limit = 0xFF;
        if (l.car_limit == 0) l.car_limit = 0xFF;
        l.wrong_way_steps = 300, l.lasting_contact = true;
    }
    l.section = std::max(-1, int(gt3r::s8(r[0x89])));
    return l;
}

bool hit_over(int limit, float value) {
    if (limit == 0) return true;
    if (limit == 0xFF) return false;
    return int(std::trunc(value)) >= limit;
}

void LicenseRoad::set_pit_zone(const sim::ai::CourseLines& lines) {
    lap = lines.lap();
    const auto& p = lines.line(sim::ai::CourseLines::kPitStop);
    pit_from = pit_to = 0;
    if (p.size() < 6) return;
    pit_from = p[1].dist, pit_to = p[p.size() - 3].dist;
}

bool LicenseRoad::in_pits(float v) const {
    // 0x42A670 in Prologue, 0x2DF3E0 in the online public test. Both ends are excluded.
    using gt3r::ee::F;
    if (pit_from >= pit_to) return false;
    const F s = F(v) < F(lap) * F::raw(0x3F000000) ? F(v) + F(lap) : F(v);
    return F(pit_from) < s && s < F(pit_to);
}

void LicenseRoad::online_step(LicenseStep& s, float was, float now) const {
    // 0x21C048 skips the lap pass on open test areas. At 0x222FE0, four pit markings there
    // or on a course without pits count as leaving the course. With pits the zone decides.
    s.backward = has_distance && was >= 0 && went_back(was, now, lap);
    if (s.wheels == 0 || s.wheels_pit != s.wheels) return;
    if (!has_distance || !has_pits) {
        s.wheels_pit = 0, s.wheels_off = s.wheels, s.off_counts = true;
    } else if (!in_pits(now)) s.wheels_pit = 0;
}

static LicenseStep license_contacts(const CarState& c, int course_kind, float mass, int cones) {
    LicenseStep s;
    s.off_counts = course_kind != 2 && course_kind != 3;
    if (c.wall_hit > 0) s.wall_hit = mass > 0 ? c.wall_hit / mass : 1e9f;
    s.car_hit = c.car_hit;
    s.cones = cones;
    return s;
}

LicenseStep license_step(const sim::Session& session, int course_kind, int cones) {
    LicenseStep s = license_contacts(session.cars()[0], course_kind, session.record(0).p.mass.host(), cones);
    // 0x369888 counts each wheel's road hit even while the suspension is unloaded.
    const auto& phase = session.gt4_record(0).phases;
    s.wheels = session.wheel_layout(0).count;
    s.wheels_off = phase.soft_wheels;
    s.wheels_pit = phase.pit_wheels;
    return s;
}

LicenseStep license_step(const CarState& c, const std::function<bool(u8)>& soft, int course_kind, float mass, int cones) {
    LicenseStep s = license_contacts(c, course_kind, mass, cones);
    for (const WheelState& w : c.wheels) {
        if (!w.on_ground) continue;
        if (soft(w.material)) ++s.wheels_off;
        if (w.surface & 1) ++s.wheels_pit;
    }
    return s;
}

std::optional<float> stopped_in_box(const CarState& c, sim::Release release) {
    using gt3r::ee::F;
    for (const WheelState& w : c.wheels)
        if ((w.surface & 4) == 0) return std::nullopt;
    // (the record's x, y, z: the course's x, -z, y)
    const F x(c.velocity.x), y(c.velocity.z), z(c.velocity.y), limit = F::raw(release == sim::Release::Europe ? 0x3ED55554 : 0x3E8E38E3);
    const F v = gt3r::ee::sqrt((x * x + y * y) + z * z);
    if (limit < v) return std::nullopt;
    return (v / limit).host();
}

bool LicenseProgress::valid() const {
    // The cone target and time limit are bytes. At five seconds of wrong-way driving
    // or the end of a timed test the run is already over.
    if (cones < 0 || cones >= 255 || frames < 0 || frames >= 255 * 60 || wrong_steps < 0 || wrong_steps >= 300) return false;
    if (contact_timer == 0) return contact_steps == 0;
    // A touch reloads the 12-step timer. Between touches one counter rises as the other falls.
    return contact_timer > 0 && contact_timer <= 12 && contact_steps >= 12 - contact_timer && contact_steps <= 30 - contact_timer;
}

bool LicenseJudge::resume(const LicenseProgress& progress) {
    if (!progress.valid() || (progress.cones && progress.cones >= rules_.pylons) ||
        (progress.frames && progress.frames >= rules_.time_limit * hz_) ||
        (progress.wrong_steps && progress.wrong_steps >= rules_.wrong_way_steps) ||
        (progress.contact_timer && !rules_.lasting_contact))
        return false;
    progress_ = progress;
    bits_ = 0, off_count_ = 0, fail_ = LicenseFail::None;
    return true;
}

LicenseFail LicenseJudge::step(const LicenseStep& s) {
    if (fail_ != LicenseFail::None) return LicenseFail::None;
    // The hits (0x35FE80): kind 0 a wall, the impulse over the car's mass against CFG +0x49; kind 1 a car,
    // the strength x 100 against CFG +0x48; kind 2 a cone, counted toward the test's cones or, without
    // a count, a fail.
    bool hit = false;
    if (s.backward && rules_.wrong_way_steps > 0) ++progress_.wrong_steps;
    if (progress_.contact_timer > 0) { // (0x222E00, each step before its contacts)
        if (--progress_.contact_timer == 0) progress_.contact_steps = 0;
        else ++progress_.contact_steps;
    }
    if (s.wall_hit > 0 && hit_over(rules_.wall_limit, s.wall_hit)) hit = true;
    else if (s.wall_hit > 0 && rules_.lasting_contact) { // (0x222E40)
        progress_.contact_timer = 12;
        hit = progress_.contact_steps + 12 > 30;
    }
    if (s.car_hit > 0 && hit_over(rules_.car_limit, s.car_hit * 100)) hit = true;
    for (int k = 0; k < s.cones; ++k) {
        if (rules_.pylons <= 0) hit = true;
        else if (progress_.cones < rules_.pylons) ++progress_.cones;
    }
    if (hit) bits_ |= 1;
    // The wheels (vf49 0x35FA98, while no rule bit is set): every wheel on the pit lane (vf46: 1), or on
    // an off-course material where the course counts it (vf47); the step's count goes up (1) or is
    // held at -1 (2), and any count sets the bit: 4 for the pit lane, 2 off the course.
    if (bits_ == 0) {
        const bool pit = s.wheels > 0 && s.wheels_pit == s.wheels;
        int v = pit ? 1 : 0;
        if (s.wheels > 0 && s.wheels_off == s.wheels) v = std::max(v, s.off_counts ? 1 : 0);
        if (v == 1) ++off_count_;
        else if (v == 2) off_count_ = -1;
        else off_count_ = 0;
        if (off_count_ != 0) bits_ = pit ? 4 : 2;
    }
    // The judge (0x3F8D70): bit 2 fails with kind 3, bit 4 with kind 5, bit 1 with kind 4.
    if (rules_.wrong_way_steps > 0 && progress_.wrong_steps >= rules_.wrong_way_steps) fail_ = LicenseFail::WrongWay;
    else if (bits_ & 2) fail_ = LicenseFail::OffCourse;
    else if (bits_ & 4) fail_ = LicenseFail::PitLane;
    else if (bits_ & 1) fail_ = LicenseFail::Hit;
    return fail_;
}

void LicenseJudge::count_time(bool counting) {
    if (!counting) {
        progress_.frames = 0;
        return;
    }
    if (rules_.time_limit != 0 && progress_.frames < rules_.time_limit * hz_) ++progress_.frames;
}

int LicenseJudge::seconds_left() const {
    if (rules_.time_limit == 0) return -1;
    if (progress_.frames == 0) return -1;
    return rules_.time_limit - progress_.frames / hz_;
}

} // namespace gt4r::race

namespace gt4r::race {

int license_end_mode(const LicenseRules& r, bool failed, bool japan) {
    if (r.x41 >= 1 && r.x41 <= 3) return r.x41 == 1 ? 3 : r.x41 == 2 ? 1 : 2;
    int m = r.kind == 1 ? (failed || japan ? 1 : 2) : r.kind == 3 || r.kind == 4 || r.kind == 6 ? 3 : 1;
    if (r.pylons != 0) m = 2;
    if (r.opponents != 0) m = 3;
    return m;
}

int license_fail_mode(const LicenseRules& r, LicenseFail fail, bool japan) {
    if (fail != LicenseFail::OffCourse && fail != LicenseFail::Hit && fail != LicenseFail::Kind6) return 2;
    const int m = license_end_mode(r, true, japan);
    return r.opponents == 0 && m == 3 ? 1 : m;
}

std::vector<std::string> race_movie_paths(const std::string& name, const std::string& disc_language, bool prologue) {
    std::vector<std::string> paths{"menu/common/" + name};
    if (prologue && !disc_language.empty() && disc_language != "JP") paths.push_back("menu/" + disc_language + "/" + name);
    paths.push_back("menu/" + name);
    return paths;
}

std::vector<std::string> license_results_paths(const std::string& chosen, const std::string& disc_language, bool prologue) {
    std::vector<std::string> paths;
    for (const std::string& l : {chosen, disc_language, std::string("US")})
        if (const std::string p = "menu/" + l + "/result_license.strb"; !l.empty() && std::find(paths.begin(), paths.end(), p) == paths.end()) paths.push_back(p);
    if (prologue) paths.push_back("menu/result_license.strb");
    return paths;
}

} // namespace gt4r::race
