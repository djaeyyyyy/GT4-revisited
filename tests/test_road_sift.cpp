// The road triangles left out of the program's arithmetic (src/gt4r/sim/road_sift.h): never one that the program's side
// tests keep, and the road query answers the same bits with them as with every triangle tested.

#include "test_framework.h"

#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway_gtrw.h"
#include "gt4r/sim/ground.h"
#include "gt4r/sim/road_sift.h"
#include "net_machines.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cfloat>
#include <cmath>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

using namespace gt4r;
using gt3r::ee::F;

namespace {

using Corners = std::vector<std::array<F, 3>>;

Corners corners_of(const course::Runway& r) {
    Corners c;
    for (const course::Runway::Vertex& v : r.vertices) c.push_back({F(v.pos.x), F(v.pos.y), F(v.pos.z)});
    return c;
}

// The three side tests of the program's triangle test (0x3E5FD8), as RoadGround has them.
bool sides_keep(const Corners& c, const course::Runway::Triangle& t, const F a[3], const F d[3]) {
    F p[3][3];
    for (size_t i = 0; i < 3; ++i)
        for (size_t k = 0; k < 3; ++k) p[i][k] = c[t.v[i]][k] - a[k];
    const auto cross = [](F o[3], const F x[3], const F y[3]) {
        o[0] = (x[1] * y[2]) - (x[2] * y[1]), o[1] = (x[2] * y[0]) - (x[0] * y[2]), o[2] = (x[0] * y[1]) - (x[1] * y[0]);
    };
    const auto dot = [](const F x[3], const F y[3]) { return ((x[0] * y[0]) + (x[1] * y[1])) + (x[2] * y[2]); };
    const F zero;
    F n[3];
    cross(n, d, p[0]);
    if (zero < dot(p[1], n) || dot(p[2], n) < zero) return false;
    cross(n, p[1], p[2]);
    return !(zero < dot(d, n));
}

// Every road of the discs of GT4R_DISC, in either format.
template <typename Body>
void each_road(Body body) {
    for (const auto& disc : test::discs())
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 4, "crs/") != 0 || e.path.find('.') != std::string::npos) continue;
            const Bytes data = disc->volume().read(e);
            if (!course::CourseFile::looks_like_course(data)) continue;
            const std::optional<course::Runway> r = course::course_road(course::CourseFile::parse(data), data);
            if (r && !r->triangles.empty()) body(e.path, *r);
        }
}

// The road with a place too far away for any triangle to be left out: every one is tested.
course::Runway all_tested(course::Runway r) {
    r.vertices.push_back({{1e6f, 0, 0}, 0, 0, 0});
    return r;
}

bool same(const sim::GroundHit& a, const sim::GroundHit& b) {
    const auto f = [](float x, float y) { return std::bit_cast<u32>(x) == std::bit_cast<u32>(y); };
    return f(a.point.x, b.point.x) && f(a.point.y, b.point.y) && f(a.point.z, b.point.z) && a.material == b.material && a.flags == b.flags &&
           f(a.attr_a, b.attr_a) && f(a.attr_b, b.attr_b) && f(a.normal.x, b.normal.x) && f(a.normal.y, b.normal.y) &&
           f(a.normal.z, b.normal.z) && f(a.plane_d, b.plane_d) && a.triangle == b.triangle && a.cluster == b.cluster;
}

} // namespace

// Made-up triangles of every size and shape around lines upright and leaning, on roads from 100 m to the largest told: fans
// whose corners stand almost in one line with the line's start, where the program's rounding keeps triangles it does not
// pass through.
TEST(road_sift_keeps_what_the_program_keeps) {
    std::mt19937 rng(20040); // (the engine's own numbers are the same on every platform; the distributions' are not)
    const auto unit = [&] { return float(rng() >> 8) * 0x1p-24f; };
    const auto span = [&](float lo, float hi) { return lo + (hi - lo) * unit(); };
    const auto power = [&](float lo, float hi) { return std::exp2(span(lo, hi)); };
    size_t left_out = 0, wrong = 0, kept_beside = 0, tested = 0;
    for (int round = 0; round < 400; ++round) {
        const float size = power(6, 15.9f), tall = power(0, std::min(9.0f, std::log2(size)));
        const float ax = span(-size, size), az = span(-size, size), ay = span(0, tall);
        course::Runway r;
        r.max.y = tall;
        const auto corner = [&](float x, float z) {
            r.vertices.push_back({{std::clamp(x, -size, size), span(0, tall), std::clamp(z, -size, size)}, 0, 0, 0});
        };
        for (int i = 0; i < 600; ++i) {
            const u16 b = u16(r.vertices.size());
            const float turn = span(0, 6.2831853f), cx = std::cos(turn), cz = std::sin(turn);
            const float from = power(-6, 9), across = (i & 1) ? power(-24, 0) : power(-3, 5);
            for (int j = 0; j < 3; ++j) {
                // Odd: in one line with the start but for a sliver's width; even: any triangle that far away.
                const float along = from + ((i & 1) ? power(-4, 7) : span(-across, across));
                const float off = span(-across, across) * ((i & 1) ? along : 1.0f);
                corner(ax + cx * along - cz * off, az + cz * along + cx * off);
            }
            r.triangles.push_back({{b, u16(b + 1), u16(b + 2)}, 0, 0, 0});
        }
        const Corners c = corners_of(r);
        const sim::RoadSift sift(r);
        for (int i = 0; i < 24; ++i) {
            // The road's own upright lines, the parts of one cut by the tree (a few last places aside), and leaning ones.
            const float drop = -power(-12, std::log2(tall) + 1), lean = i % 3 == 0 ? 0.0f : i % 3 == 1 ? size * 0x1p-23f * span(0, 8) : -drop * power(-14, -3);
            const float way = span(0, 6.2831853f);
            const F a[3] = {F(ax), F(ay), F(az)}, d[3] = {F(lean * std::cos(way)), F(drop), F(lean * std::sin(way))};
            const sim::RoadSift::Line line = sift.line(a, d);
            for (size_t t = 0; t < r.triangles.size(); ++t) {
                const bool out = sift.misses(line, t), keep = sides_keep(c, r.triangles[t], a, d);
                ++tested, left_out += out, wrong += out && keep;
                if (!keep) continue;
                float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
                for (u16 v : r.triangles[t].v) {
                    const course::Vec3& p = r.vertices[v].pos;
                    x0 = std::min(x0, p.x), x1 = std::max(x1, p.x), z0 = std::min(z0, p.z), z1 = std::max(z1, p.z);
                }
                kept_beside += i % 3 == 0 && (x0 > ax || x1 < ax || z0 > az || z1 < az);
            }
        }
    }
    CHECK(wrong == 0);
    CHECK(left_out * 10 > tested);  // (the test is not empty: triangles are left out)
    CHECK(kept_beside > 100);       // (and the program does keep triangles beside an upright line, which must stay)
    if (wrong || left_out * 10 <= tested || kept_beside <= 100)
        std::printf("  %zu tested, %zu left out, %zu of them wrongly, %zu kept beside the line\n", tested, left_out, wrong, kept_beside);
}

// What the bound counts on: a sum, a difference and a product of the program's arithmetic are off by under 2^-22 of the
// larger operand and of the product.
TEST(road_sift_rounding) {
    std::mt19937 rng(22);
    const u32 ends[] = {0, 1, 2, 3, 0x3FFFFF, 0x400000, 0x7FFFFD, 0x7FFFFE, 0x7FFFFF};
    const auto fraction = [&] { return rng() % 4 ? rng() & 0x7FFFFF : ends[rng() % std::size(ends)]; };
    double sum = 0, product = 0;
    for (int i = 0; i < 4000000; ++i) {
        const u32 e = 100 + rng() % 50, less = rng() % 28;
        const F x = F::raw((rng() & 1) << 31 | e << 23 | fraction()), y = F::raw((rng() & 1) << 31 | (e - less) << 23 | fraction());
        const double a = x.value(), b = y.value(), most = std::max(std::fabs(a), std::fabs(b));
        sum = std::max({sum, std::fabs((x + y).value() - (a + b)) / most, std::fabs((y - x).value() - (b - a)) / most});
        product = std::max(product, std::fabs((x * y).value() - a * b) / std::fabs(a * b));
    }
    CHECK(sum > 0 && sum < 0x1p-22 && product > 0 && product < 0x1p-22);
}

// Any 32 bits as a line's start and direction (exponent 255, exponent 0 and either zero among them) and any float as a
// road's corner.
TEST(road_sift_any_bits) {
    std::mt19937 rng(255);
    const u32 odd[] = {0, 0x80000000u, 1, 0x807FFFFFu, 0x00800000u, 0x80800000u, 0x7F7FFFFFu, 0x7F800000u, 0xFF800000u, 0x7FC00000u, 0x7FFFFFFFu, 0xFFFFFFFFu,
                       0x47800000u, 0x47800001u, 0xC7800000u, 0x35800000u, 0xB5800000u, 0x49800000u, 0xC9800000u};
    const auto place = [&] { return (float(rng() >> 8) * 0x1p-24f - 0.5f) * 200.0f; };
    const auto word = [&]() -> u32 { return rng() % 3 == 0 ? u32(rng()) : rng() % 2 ? odd[rng() % std::size(odd)] : std::bit_cast<u32>(place()); };
    size_t left_out = 0, wrong = 0;
    for (int road = 0; road < 3000; ++road) {
        course::Runway r;
        r.min.y = -100, r.max.y = 100;
        for (int i = 0; i < 60; ++i) {
            const auto corner = [&] {
                if (rng() % 8) return place();
                const float v = std::bit_cast<float>(odd[rng() % std::size(odd)]);
                return road % 4 == 0 || std::fabs(v) <= 65536.0f ? v : 0.0f; // (one road in four with what no road has)
            };
            course::Vec3 p;
            p.x = corner(), p.y = corner(), p.z = corner();
            r.vertices.push_back({p, 0, 0, 0});
        }
        for (u16 i = 0; i < 60; i = u16(i + 3)) r.triangles.push_back({{i, u16(i + 1), u16(i + 2)}, 0, 0, 0});
        const Corners c = corners_of(r);
        const sim::RoadSift sift(r);
        for (int i = 0; i < 60; ++i) {
            F a[3], d[3];
            const bool upright = i % 2;
            for (F& k : a) k = F::raw(upright && rng() % 4 ? std::bit_cast<u32>(place()) : word());
            for (F& k : d) k = F::raw(upright && rng() % 4 ? rng() & 0x80000000u : word());
            if (upright) d[1] = F(place());
            const sim::RoadSift::Line line = sift.line(a, d);
            for (size_t t = 0; t < r.triangles.size(); ++t)
                if (sift.misses(line, t)) ++left_out, wrong += sides_keep(c, r.triangles[t], a, d);
        }
    }
    CHECK(wrong == 0 && left_out > 10000);
    if (wrong || left_out <= 10000) std::printf("  %zu left out, %zu of them wrongly\n", left_out, wrong);
}

// What is not certain is left to the program: a start off the road, a line that is not upright, a road too large.
TEST(road_sift_tells_nothing_uncertain) {
    course::Runway r;
    r.max.y = 10;
    for (const course::Vec3& p : {course::Vec3{10, 0, 10}, course::Vec3{20, 0, 10}, course::Vec3{10, 0, 20}, course::Vec3{100, 0, 100}})
        r.vertices.push_back({p, 0, 0, 0});
    r.triangles.push_back({{0, 1, 2}, 0, 0, 0});
    r.triangles.push_back({{0, 1, 1}, 0, 0, 0}); // (no area)
    r.triangles.push_back({{0, 1, 9}, 0, 0, 0}); // (a corner that is not there)
    const auto told = [](const course::Runway& road, size_t t, std::array<float, 3> a, std::array<float, 3> d) {
        const F fa[3] = {F(a[0]), F(a[1]), F(a[2])}, fd[3] = {F(d[0]), F(d[1]), F(d[2])};
        const sim::RoadSift sift(road);
        return sift.misses(sift.line(fa, fd), t);
    };
    CHECK(told(r, 0, {0, 5, 0}, {0, -5, 0}));
    CHECK(!told(r, 0, {12, 5, 12}, {0, -5, 0}));     // under the start
    CHECK(!told(r, 0, {19, 5, 19}, {0, -5, 0}));     // inside its outline's box
    CHECK(!told(r, 0, {10, 5, 0}, {0, 0, 0}));       // no line
    CHECK(!told(r, 0, {0, 5, 0}, {4, -5, 4}));       // leaning
    CHECK(!told(r, 0, {0, 11, 0}, {0, -5, 0}) && !told(r, 0, {0, -1, 0}, {0, -5, 0})); // above and below the road
    CHECK(!told(r, 0, {-101, 5, 0}, {0, -5, 0}));    // beyond its places
    const float nan = std::bit_cast<float>(0x7FC00000u), inf = std::bit_cast<float>(0x7F800000u);
    for (const float x : {nan, inf, -inf}) {
        CHECK(!told(r, 0, {x, 5, 0}, {0, -5, 0}) && !told(r, 0, {0, x, 0}, {0, -5, 0}) && !told(r, 0, {0, 5, x}, {0, -5, 0}));
        CHECK(!told(r, 0, {0, 5, 0}, {x, -5, 0}) && !told(r, 0, {0, 5, 0}, {0, x, 0}));
        course::Runway odd = r;
        odd.vertices[3].pos.x = x;
        CHECK(!told(odd, 0, {0, 5, 0}, {0, -5, 0}));
    }
    CHECK(!told(r, 1, {0, 5, 0}, {0, -5, 0}) && !told(r, 2, {0, 5, 0}, {0, -5, 0}));
    CHECK(!told(all_tested(r), 0, {0, 5, 0}, {0, -5, 0}));
}

namespace {

struct Compared {
    size_t asked = 0, met = 0, different = 0, listed = 0, left_out = 0;
};

// The query against itself with every triangle tested: over places anywhere on the road's ground, at corners, on edges and a
// last place to either side of them, and far off the course.
void compare(const course::Runway& r, int places, std::mt19937& rng, Compared& n) {
    const auto unit = [&] { return float(rng() >> 8) * 0x1p-24f; };
    const course::Runway full = all_tested(r);
    const sim::RoadGround quick(r), plain(full);
    const sim::RoadSift sift(r);
    const float wide = r.max.x - r.min.x, deep = r.max.z - r.min.z;
    for (int i = 0; i < places; ++i) {
        const course::Runway::Triangle& t = r.triangles[rng() % r.triangles.size()];
        const course::Vec3 &v0 = r.vertices[t.v[0]].pos, &v1 = r.vertices[t.v[1]].pos, &v2 = r.vertices[t.v[2]].pos;
        const float s = unit(), q = (1 - s) * unit();
        course::Vec3 p{v0.x + (v1.x - v0.x) * s, 0, v0.z + (v1.z - v0.z) * s}; // on an edge
        if (i % 4 == 0) p = {r.min.x + wide * unit(), 0, r.min.z + deep * unit()};
        if (i % 4 == 1) p = {v0.x + (v1.x - v0.x) * s + (v2.x - v0.x) * q, 0, v0.z + (v1.z - v0.z) * s + (v2.z - v0.z) * q};
        if (i % 4 == 2) p = v0;
        if (i % 40 == 20) p.x += wide * (unit() * 8 - 4), p.z += deep * (unit() * 8 - 4);
        if (i % 40 == 0) p.x = (unit() - 0.5f) * 1e6f;
        if (i % 8 > 4) p.x = std::nextafter(p.x, i & 8 ? -1e9f : 1e9f), p.z = std::nextafter(p.z, i & 16 ? -1e9f : 1e9f);
        p.y = i % 3 == 0 ? r.max.y + 1000.0f : i % 3 == 1 ? v0.y + 5.0f : v0.y + unit() * 0.5f;
        sim::GroundHit a, b;
        const bool on = quick.cast_down(p, a), on_plain = plain.cast_down(p, b);
        ++n.asked, n.met += on_plain, n.different += on != on_plain || !same(a, b);
        if (!on || a.cluster < 0) continue;
        const F from[3] = {F(p.x), F(std::min(p.y, r.max.y)), F(p.z)}, down[3] = {F(), F(r.min.y) - from[1], F()};
        const sim::RoadSift::Line line = sift.line(from, down);
        for (u16 k : r.clusters[size_t(a.cluster)].triangles) ++n.listed, n.left_out += sift.misses(line, k);
    }
}

} // namespace

// Every road of the discs: the query's whole answer is the same bits with every triangle tested, and most of a cluster's
// triangles are left out.
TEST(disc_road_sift_same_answers) {
    if (test::discs().empty()) SKIP("needs a disc (GT4R_DISC)");
    std::mt19937 rng(97328);
    size_t roads = 0;
    Compared n;
    each_road([&](const std::string& path, const course::Runway& r) {
        ++roads;
        const size_t before = n.different;
        compare(r, 1200, rng, n);
        if (n.different != before) std::printf("  %s: %zu answers differ\n", path.c_str(), n.different - before);
    });
    CHECK(roads > 40 && n.met * 2 > n.asked);
    CHECK(n.different == 0);
    CHECK(n.left_out * 10 > n.listed * 7);
    std::printf("  %zu roads, %zu places (%zu on the road), %zu of %zu triangles left out\n", roads, n.asked, n.met, n.left_out, n.listed);
}

// The same on roads no disc has: a course made larger, smaller, mirrored, steeper or moved far from the origin, as a mod may
// have it, and damaged ones: corners thrown about, triangles of the wrong corners, cells of the wrong triangles, a
// lookup tree and bounds that do not fit.
TEST(disc_road_sift_changed_roads) {
    if (test::discs().empty()) SKIP("needs a disc (GT4R_DISC)");
    std::mt19937 rng(1997);
    size_t roads = 0;
    Compared mod, damaged;
    each_road([&](const std::string& path, const course::Runway& r) {
        if (roads++ % 5) return;
        const size_t before = mod.different + damaged.different;
        for (int kind = 0; kind < 5; ++kind) {
            course::Runway m = r;
            const float size = kind == 0 ? 6.0f : kind == 1 ? 0.05f : 1.0f, flip = kind == 2 ? -1.0f : 1.0f, tall = kind == 3 ? 20.0f : size;
            const float away = kind == 4 ? 50000.0f : 0.0f;
            const auto change = [&](course::Vec3& p) { p = {p.x * size * flip + away, p.y * tall, p.z * size - away}; };
            for (course::Runway::Vertex& v : m.vertices) change(v.pos);
            change(m.min), change(m.max);
            if (kind == 2) { // (the triangles face up again)
                std::swap(m.min.x, m.max.x);
                for (course::Runway::Triangle& t : m.triangles) std::swap(t.v[1], t.v[2]);
            }
            compare(m, 200, rng, mod);
        }
        for (int kind = 0; kind < 4; ++kind) {
            course::Runway m = r;
            const auto some = [&](size_t of) { return of ? rng() % of : 0; };
            const float odd[] = {0.0f, -0.0f, FLT_TRUE_MIN, -FLT_MIN, 65536.0f, -65536.0f, 1e30f, -FLT_MAX};
            for (size_t i = 0; i < m.triangles.size() / 10 + 1; ++i) {
                course::Vec3& p = m.vertices[some(m.vertices.size())].pos;
                float& k = rng() % 3 == 0 ? p.x : rng() % 2 ? p.y : p.z;
                if (kind == 0) k = odd[some(6)];                  // (within what is told)
                if (kind == 1 && i < 3) k = odd[some(std::size(odd))]; // (or past it: every triangle tested)
                if (kind == 2) m.triangles[some(m.triangles.size())].v[some(3)] = u16(some(m.vertices.size()));
                if (kind == 3 && !m.clusters.empty())
                    if (auto& list = m.clusters[some(m.clusters.size())].triangles; !list.empty()) list[some(list.size())] = u16(some(m.triangles.size()));
                if (kind >= 2 && !m.tree.empty()) m.tree[some(m.tree.size())] = u8(rng());
            }
            if (kind == 3) m.min.y += 3, m.max.y -= 3;
            compare(m, 200, rng, damaged);
        }
        if (mod.different + damaged.different != before) std::printf("  %s: answers differ\n", path.c_str());
    });
    CHECK(mod.different == 0 && damaged.different == 0);
    CHECK(mod.met * 3 > mod.asked && damaged.met * 4 > damaged.asked);
    CHECK(mod.left_out * 2 > mod.listed && damaged.left_out * 10 > damaged.listed); // (damage leaves more to the program)
    std::printf("  changed: %zu places (%zu on the road), %zu of %zu triangles left out; damaged: %zu (%zu), %zu of %zu\n", mod.asked, mod.met,
                mod.left_out, mod.listed, damaged.asked, damaged.met, damaged.left_out, damaged.listed);
}

namespace {

// The bits of every car of a session: its record's place, axes, speeds and the ground under its wheels.
std::vector<u32> bits_of(const sim::Session& s) {
    std::vector<u32> out;
    for (size_t i = 0; i < s.cars().size(); ++i) {
        const gt3r::sim::exact::Car& c = s.record(i);
        for (const gt3r::sim::exact::Vec3* v : {&c.pos, &c.fwd, &c.lat, &c.up, &c.vel}) out.insert(out.end(), {v->x.bits, v->y.bits, v->z.bits});
        for (const F f : {c.pitch, c.roll, c.heading, c.yaw_rate, c.omega, c.speed, c.lat_speed}) out.push_back(f.bits);
        for (const auto& g : c.g) out.insert(out.end(), {g.height.bits, u32(g.material), u32(g.flags)});
        for (const race::WheelState& w : s.cars()[i].wheels)
            for (const float f : {w.center.x, w.center.y, w.center.z, w.spin, w.travel}) out.push_back(std::bit_cast<u32>(f));
    }
    return out;
}

} // namespace

// A field of computer drivers on each disc, run twice side by side, one with every triangle tested: the same bits at every step.
TEST(disc_road_sift_same_race) {
    if (test::discs().empty()) SKIP("needs a disc (GT4R_DISC)");
    for (const auto& disc : test::discs()) {
        if (!sim::Program::load(*disc).known()) continue;
        test::net::World w(*disc, "nurburgring");
        if (!w.road) continue;
        const std::shared_ptr<const course::Runway> road = w.road, full = std::make_shared<const course::Runway>(all_tested(*road));
        const std::vector<sim::Entry> entries = w.entries(std::vector<std::string>{"civic_r_98", "impreza_wrc_03", "civic_r_98", "impreza_wrc_03"});
        const std::vector<size_t> computer{0, 1, 2, 3};
        struct Side {
            std::unique_ptr<sim::Session> session;
            std::unique_ptr<sim::ai::Field> field;
            std::vector<race::CarInput> in;
        } side[2];
        for (int k = 0; k < 2; ++k) {
            w.road = k ? full : road;
            side[k].session = w.session(entries);
            side[k].field = sim::ai::Field::open(*disc, w.course, *side[k].session, computer);
            side[k].in.resize(entries.size());
        }
        int parted = -1;
        for (int step = 0; step < 40 * 60 && parted < 0; ++step) {
            for (Side& s : side) s.field->step(*s.session, s.in);
            if (bits_of(*side[0].session) != bits_of(*side[1].session)) parted = step;
        }
        const course::Vec3 a = side[0].session->cars()[0].position, b = road->grid.empty() ? a : road->grid[0].pos;
        std::printf("  %s: 40 s, %.0f m from the start\n", disc->info().serial.c_str(), std::hypot(double(a.x - b.x), double(a.z - b.z)));
        CHECK(parted < 0);
    }
}

// An online race of four machines, two of them with every triangle tested, against the same race with all four so: on each
// machine every car, its own and the ones it is sent, has the same bits at every step.
TEST(net_race_road_sift_mixed_machines) {
    Disc* disc = test::net::gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    test::net::World w(*disc, "tsukuba");
    const std::shared_ptr<const course::Runway> road = w.road, full = std::make_shared<const course::Runway>(all_tested(*road));
    const std::vector<std::string> labels{"nsx_r_02", "r34_gtr_v2_nur_02", "mtr_gmv_04", "s500_63"};
    std::unique_ptr<test::net::Race> races[2];
    for (int k = 0; k < 2; ++k) {
        size_t made = 0;
        w.road = full;
        // (called as each machine's session is made: the road of the next)
        races[k] = std::make_unique<test::net::Race>(w, labels, test::net::Link{40, 8, 0.05}, 60, std::function<void(std::vector<sim::Entry>&)>{},
                                                     [&](sim::Session&) { w.road = k == 0 && ++made % 2 ? road : full; });
        for (size_t m = 0; m < labels.size(); ++m) races[k]->machines[m]->drive = test::net::weaving(1.0f, 0.2f, double(m));
    }
    size_t quick = 0;
    for (const auto& m : races[0]->machines) quick += &m->session->ground().road() == road.get();
    CHECK(quick == 2);
    int parted = -1;
    for (int step = 0; step < 20 * 60 && parted < 0; ++step) {
        for (const auto& r : races) r->step_all();
        for (size_t m = 0; m < labels.size(); ++m)
            if (bits_of(*races[0]->machines[m]->session) != bits_of(*races[1]->machines[m]->session)) parted = step;
    }
    CHECK(parted < 0);
    CHECK(races[0]->lost > 0 && races[0]->machines[0]->session->cars()[0].speed > 5);
}
