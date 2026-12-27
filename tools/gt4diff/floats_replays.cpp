// The Replay Theater's demo replays (replay/Rdemo<n>/Rdemo<n>; floats.h).

#include "floats.h"
#include "orig.h"
#include "taps.h"

#include "gt4r/formats/replay/demonstration.h"
#include "gt4r/race/demonstration_run.h"
#include "gt4r/race/recorded_race.h"
#include "gt4r/race/replay_file.h"
#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/car_layout.h"
#include "gt4r/save/codec.h"
#include "gt4r/sim/program.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <utility>

namespace gt4r::diff {

namespace {

u32 get32(const u8* p) { return u32(p[0]) | u32(p[1]) << 8 | u32(p[2]) << 16 | u32(p[3]) << 24; }

// Use the same card reader as the app for both retail and Online replays.
std::optional<Bytes> unscramble_replay(ByteSpan file) { return save::unscramble(file, 0, save::FileKind::Replay); }

} // namespace

std::vector<std::string> theater_replays(Disc& disc) {
    std::vector<std::string> names;
    for (const std::string& n : disc.volume().list_dir("replay"))
        if (n.rfind("Rdemo", 0) == 0) names.push_back(n.back() == '/' ? n.substr(0, n.size() - 1) : n);
    return names;
}

// A recording's file: one of the disc's by its name, else a file by its path (a card's replay, or a saved replay of the app's:
// the recording it keeps).
std::optional<Bytes> replay_bytes(Disc& disc, const std::string& name) {
    if (const gt3r::Volume::Entry* e = disc.volume().find("replay/" + name + "/" + name)) return disc.volume().read(*e);
    std::ifstream in(name, std::ios::binary);
    if (!in) return std::nullopt;
    const Bytes b((std::istreambuf_iterator<char>(in)), {});
    if (!race::ReplayFile::is_replay(b)) return b;
    const race::ReplayFile f = race::ReplayFile::decode(b);
    return f.recording() ? std::optional<Bytes>(*f.recording()) : std::nullopt;
}

std::optional<replay::Demonstration> theater_replay(Disc& disc, const sim::Program& program, const std::string& name, std::string* error) {
    const std::optional<Bytes> file = replay_bytes(disc, name);
    if (!file) {
        if (error) *error = "no replay " + name;
        return std::nullopt;
    }
    const auto payload = unscramble_replay(*file);
    if (!payload) {
        if (error) *error = "does not unscramble";
        return std::nullopt;
    }
    return replay::Demonstration::parse(*payload, program, error);
}

std::vector<Image> images(Ee& ee, const OrigRace& o) {
    std::vector<Image> m;
    for (int i = 0; i < o.cars; ++i) m.push_back(read_image(ee, o.car(i)));
    return m;
}

// Our own race of the recording (race::RecordedRace) beside the program's: every car after each step, the first steps that differ.
struct Beside {
    int driver_lists = 0;
    int steps_listed = 0, first_bits = -1, first_apart = -1;
    double worst = 0;
    int worst_car = -1;
    // `cars`: the program's cars' records after the step.
    void compare(const std::vector<Image>& cars, int step, const sim::Session& session, const sim::ai::Field* field) {
        const int n = int(cars.size());
        auto w32 = [&](int i, u32 at) { u32 v = 0; std::memcpy(&v, &cars[size_t(i)].car[at], 4); return v; };
        auto w16 = [&](int i, u32 at) { u16 v = 0; std::memcpy(&v, &cars[size_t(i)].car[at], 2); return v; };
        auto w8 = [&](int i, u32 at) { return cars[size_t(i)].car[at]; };
        auto real = [&](int i, u32 at) { return double(gt3r::ee::F::raw(w32(i, at)).host()); };
        const int list = std::getenv("GT4R_FLOATS_OURS_LIST") ? std::atoi(std::getenv("GT4R_FLOATS_OURS_LIST")) : 0;
        bool any = false;
        for (int i = 0; i < n; ++i) {
            sim::Record theirs, mine;
            theirs.car = mine.car = session.record(size_t(i));
            theirs.x = mine.x = session.gt4_record(size_t(i));
            theirs.layout = mine.layout = session.wheel_layout(size_t(i));
            load(theirs, cars[size_t(i)]);
            const u32 F0 = kF;
            const auto& c = mine.car;
            const double dx = double(c.pos.x.host()) - real(i, F0), dy = double(c.pos.y.host()) - real(i, F0 + 4), dz = double(c.pos.z.host()) - real(i, F0 + 8);
            const double d = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (d > worst) worst = d, worst_car = i;
            if (d > 0.001 && first_apart < 0) first_apart = step, std::printf("  ours: car %d 1 mm apart after step %d\n", i, step);
            const bool same = c.pos.x.bits == w32(i, F0) && c.pos.y.bits == w32(i, F0 + 4) && c.pos.z.bits == w32(i, F0 + 8);
            if (!same && first_bits < 0) first_bits = step, std::printf("  ours: car %d's place differs after step %d\n", i, step);
            if (steps_listed < list && step >= (std::getenv("GT4R_FLOATS_LIST_FROM") ? std::atoi(std::getenv("GT4R_FLOATS_LIST_FROM")) : 0))
                for (const Slot& sl : slots()) {
                    const u8* a = reinterpret_cast<const u8*>(&theirs) + sl.member;
                    const u8* b = reinterpret_cast<const u8*>(&mine) + sl.member;
                    if (std::memcmp(a, b, sl.size) == 0) continue;
                    // (display's and the drivers' words the session does not keep)
                    if (sl.name.rfind("input.line_", 0) == 0 || sl.name.rfind("input.driver_", 0) == 0 || sl.name.rfind("input.pace_", 0) == 0 || sl.name == "input.overtake" || sl.name == "input.steer_kind" ||
                        sl.name == "near.driver_line" || sl.name == "lap_base" || sl.name == "aids.fuel" || sl.name == "start.line" || sl.name == "phases.wrong_way" || sl.name == "aids.scale_on" || sl.name == "start.x6c4" || sl.name == "aids.tcs_class")
                        continue;
                    u32 x = 0, y = 0;
                    std::memcpy(&x, a, std::min<u32>(sl.size, 4)), std::memcpy(&y, b, std::min<u32>(sl.size, 4));
                    std::printf("  ours step %d car %d: %s program %08X ours %08X (%g %g)\n", step, i, sl.name.c_str(), x, y, double(gt3r::ee::F::raw(x).host()), double(gt3r::ee::F::raw(y).host()));
                    any = true;
                }
        }
        // The drivers' decisions (their objects' words), the first that part.
        if (field && step >= (std::getenv("GT4R_FLOATS_LIST_FROM") ? std::atoi(std::getenv("GT4R_FLOATS_LIST_FROM")) : 0) && driver_lists < (std::getenv("GT4R_FLOATS_DRIVER") ? std::atoi(std::getenv("GT4R_FLOATS_DRIVER")) : 0))
            for (int i = 0; i < n; ++i) {
                const u32 D = sim::layout::kDriver, F0 = kF;
                const sim::ai::Field::Probe p = field->probe_get(size_t(i));
                std::string out;
                const bool all = std::getenv("GT4R_FLOATS_ALLCAR") && std::atoi(std::getenv("GT4R_FLOATS_ALLCAR")) == i; // (every word, equal or not)
                auto bits = [&](const char* what, u32 a, u32 b) {
                    char t[96];
                    if (a != b || all) std::snprintf(t, sizeof t, " %s %08X %08X (%g %g)", what, a, b, double(gt3r::ee::F::raw(a).host()), double(gt3r::ee::F::raw(b).host())), out += t;
                };
                auto num = [&](const char* what, int a, int b) {
                    char t[64];
                    if (a != b || all) std::snprintf(t, sizeof t, " %s %d %d", what, a, b), out += t;
                };
                const bool pad = w8(i, F0 + 0x466) == 0 && w8(i, F0 + 0x467) == 0;
                if (pad && !std::getenv("GT4R_FLOATS_SHADOW")) continue; // (a pad car's driver only plans)
                if (!pad) bits("steer", w32(i, D + 0x30), p.steer.bits), bits("throttle", w32(i, D + 0x34), p.throttle.bits), bits("brake", w32(i, D + 0x38), p.brake.bits), num("mode", w8(i, D + 0x1E), p.mode);
                num("arc ticks", w16(i, D + 0x22), p.arc_ticks), num("status", gt3r::s8(w8(i, D + 0x43)), p.status), num("cooldown", gt3r::s8(0) + s16(w16(i, D + 0x18)), p.cooldown), num("state", w8(i, D + 0x1B), p.state);
                num("follow", gt3r::s8(w8(i, D + 0x51)), p.follow), bits("contact", w32(i, D + 0x44), p.contact.bits), num("start flag", w8(i, D + 0x1A), p.start_flag), num("stop count", w8(i, D + 0x52), p.stop_count), num("kind", w8(i, F0 + 0x467), p.kind);
                num("rand", w16(i, D + 0x68), p.rand);
                if (w8(i, F0 + 0x466) != 0) bits("corner", w32(i, D + 0xB8), p.corner_mult.bits), bits("braking", w32(i, D + 0xBC), p.brake_mult.bits);
                bits("gap left", w32(i, D + 0x58), p.gap_left.bits), bits("gap right", w32(i, D + 0x5C), p.gap_right.bits);
                for (u32 k = 0; k < 8; ++k) num(("zone" + std::to_string(k)).c_str(), w8(i, D + 0x48 + k), p.zone[k]);
                num("next", w8(i, D + 0x1D), p.next), num("line", w8(i, D + 0x1C), p.line), num("prev", w8(i, D + 0x21), p.prev_line);
                bits("blend", w32(i, D + 0x2C), p.blend.bits), bits("offset", w32(i, D + 0x54), p.offset.bits), bits("v_cur", w32(i, D + 0x24), p.v_cur.bits), bits("v_next", w32(i, D + 0x28), p.v_next.bits);
                if (!pad) bits("aim x", w32(i, F0 + 0x61C), p.aim_x.bits), bits("aim y", w32(i, F0 + 0x620), p.aim_y.bits);
                if (!out.empty()) std::printf("  driver %d step %d (program ours, mode %d):%s\n", i, step, w8(i, D + 0x1E), out.c_str()), ++driver_lists;
            }
        if (any) ++steps_listed;
    }
};

struct AloneBeside : Beside {
    race::RecordedRace race;
    AloneBeside(Disc& disc, db::SpecDb& sdb, sim::ai::DemoRun run) : race(disc, sdb, std::move(run)) {}
    void compare(const std::vector<Image>& cars, int step) { Beside::compare(cars, step, race.session(), race.field()); }
    void report(const std::string& name) {
        std::printf("%s ours alone: first bit apart at step %d, 1 mm at %d, worst %.6f m (car %d); laps", name.c_str(), first_bits, first_apart, worst, worst_car);
        for (const s64 ms : race.laps()) std::printf(" %lld", (long long)ms);
        std::printf(": %s\n", race.exact() ? "EXACT" : "not as recorded");
    }
};

CipherResult run_floats_cipher(Disc& disc, bool print) {
    CipherResult r;
    db::SpecDb sdb = open_db(disc);
    Ee ee;
    boot(ee, disc, sdb);
    auto one = [&](const std::string& name, ByteSpan file) {
        if (file.size() < 0x50) return;
        const u32 head = get32(file.data()), n = get32(file.data() + 4), key = get32(file.data() + 0xC);
        if (head + n > file.size()) return;
        ++r.files;
        const u32 src = ee.alloc_bytes(file.subspan(head, n), 16), dst = ee.alloc(n + 16, 16);
        const bool ok = ee.call(pa(0x579E00), {Arg::ptr(dst), Arg::ptr(src), Arg::integer(s64(n)), Arg::integer(s64(s32(key)))}, 500'000'000).v0_s32() != 0;
        r.passed += ok ? 1 : 0;
        r.bytes += n;
        if (!ok && print && r.files - r.passed <= 5) std::printf("  %s: the key check fails\n", name.c_str());
        ee.free_all();
        boot(ee, disc, sdb);
    };
    const gt3r::Volume& vol = disc.volume();
    for (const std::string& n : vol.list_dir("replay/license")) {
        const gt3r::Volume::Entry* e = vol.find("replay/license/" + n);
        if (e && n.size() >= 9 && n.size() <= 10) one(n, vol.read(*e));
    }
    const size_t license = r.files, license_ok = r.passed;
    for (const std::string& n : theater_replays(disc)) {
        const gt3r::Volume::Entry* e = vol.find("replay/" + n + "/" + n);
        const auto payload = e ? unscramble_replay(vol.read(*e)) : std::nullopt;
        if (payload) one(n, *payload);
    }
    if (print)
        std::printf("cipher (0x579E00): %zu of %zu license files and %zu of %zu demo replays pass the key check\n", license_ok, license, r.passed - license_ok, r.files - license);
    return r;
}

int run_demo_beside(Disc& disc, const std::string& label) {
    FloatDemoOptions opt;
    std::vector<std::vector<Image>> kept;
    opt.on_step = [&](Ee& ee, OrigRace& o, int) { kept.push_back(images(ee, o)); };
    const DemoScore s = run_float_demo(disc, label, opt);
    if (!s.ran || !s.error.empty()) return std::printf("%s: %s\n", label.c_str(), s.error.c_str()), 1;
    Beside beside;
    db::SpecDb sdb = open_db(disc);
    race::DemonstrationOptions ro;
    size_t compared = 0;
    ro.on_step = [&](size_t step, const sim::Session& session) {
        if (step >= kept.size() || kept[step].empty() || kept[step].size() != session.cars().size()) return;
        beside.compare(kept[step], int(step), session, nullptr);
        ++compared;
    };
    const race::DemonstrationRun r = race::run_demonstration(disc, sdb, label, ro);
    if (!r.ran || !r.error.empty()) return std::printf("%s: %s\n", label.c_str(), r.error.c_str()), 1;
    if (!compared || compared != std::min(kept.size(), size_t(r.steps)))
        return std::printf("%s: incomplete comparison (%zu shared steps checked)\n", label.c_str(), compared), 1;
    std::printf("%-12s recorded %d ms, the program's %d, ours %d: first bit apart at step %d, 1 mm at %d, worst %.6f m (car %d)\n", label.c_str(), s.recorded_ms, s.ended_ms, r.ended_ms, beside.first_bits,
                beside.first_apart, beside.worst, beside.worst_car);
    return 0;
}

ReplayBeside run_replay_beside(Disc& disc, const std::string& name) {
    ReplayBeside r;
    const sim::Program program = sim::Program::load(disc);
    const auto d = theater_replay(disc, program, name, &r.program.error);
    if (!d) return r;
    db::SpecDb sdb = open_db(disc);
    sim::ai::DemoRun run;
    run.label = name, run.demo = *d;
    for (const replay::PadRecord& f : run.demo.streams[0].frames) run.pads.push_back({f.bytes});
    AloneBeside alone(disc, sdb, std::move(run));
    FloatDemoOptions opt;
    opt.extra = 60;
    opt.on_step = [&](Ee& ee, OrigRace& o, int step) {
        alone.race.step();
        alone.compare(images(ee, o), step);
    };
    r.program = run_recording(disc, *d, name, opt);
    r.first_bits = alone.first_bits, r.ours_exact = alone.race.exact();
    return r;
}

int run_floats_replays(Disc& disc, const std::vector<std::string>& args) {
    const sim::Program program = sim::Program::load(disc);
    std::vector<std::string> names = theater_replays(disc);
    if (!args.empty()) names = {args[0]};
    for (const std::string& n : names) {
        const std::optional<Bytes> found = replay_bytes(disc, n);
        if (!found) {
            if (!args.empty()) return std::fprintf(stderr, "No recording in %s\n", n.c_str()), 1;
            continue;
        }
        const Bytes& file = *found;
        std::string err;
        const auto d = theater_replay(disc, program, n, &err);
        if (!d) {
            std::printf("%-10s %zu bytes: %s\n", n.c_str(), file.size(), err.c_str());
            if (!args.empty()) return 1;
            continue;
        }
        std::printf("%-10s %zu bytes: %s, mode %u, time %d ms (%d), codes %llx %llx, %zu entries, %zu streams, frames", n.c_str(), file.size(),
                    d->race_class.c_str(), d->race_mode, d->time_ms, d->time2_ms, (unsigned long long)d->code_b0, (unsigned long long)d->code_b8, d->entries.size(),
                    d->streams.size());
        for (const replay::ControlStream& s : d->streams) std::printf(" %zu", s.frames.size());
        std::printf(" kinds");
        for (const replay::ControlStream& s : d->streams) std::printf(" %u", s.frames.empty() ? 0u : unsigned(s.frames.back().kind()));
        for (const replay::DemoEntry& en : d->entries)
            std::printf(" [%u grid %d kind %u aids %u%u%u%u]", unsigned(u32(u64(en.equipment.part(sim::Equipment::Car)))), en.grid_place, en.driver_kind, en.aids[0], en.aids[1],
                        en.aids[2], en.aids[3]);
        std::printf("\n");
        if (args.size() > 1 && (args[1] == "frames" || args[1] == "run") && d->streams.empty())
            return std::fprintf(stderr, "No control stream in %s\n", n.c_str()), 1;
        if (args.size() > 1 && args[1] == "frames") { // the first records that change
            const replay::PadRecord* last = nullptr;
            int shown = 0;
            for (size_t i = 0; i < d->streams[0].frames.size() && shown < 60; ++i) {
                const replay::PadRecord& r = d->streams[0].frames[i];
                if (last && *last == r) continue;
                std::printf("  %5zu throttle %4d brake %4d steer %5d shift %d\n", i, r.throttle(), r.brake(), r.steer(), r.shift());
                last = &r, ++shown;
            }
        }
        if (args.size() > 1 && args[1] == "run") {
            FloatDemoOptions opt;
            if (const char* e = std::getenv("GT4R_FLOATS_HOLD")) opt.hold = std::atoi(e);
            if (const char* e = std::getenv("GT4R_FLOATS_EXTRA")) opt.extra = std::atoi(e);
            opt.verbose = std::getenv("GT4R_FLOATS_VERBOSE") != nullptr;
            opt.ours = std::getenv("GT4R_FLOATS_OURS") != nullptr;
            // GT4R_FLOATS_ALONE=1: our own race of it beside the program's (2: ours alone, no program).
            std::unique_ptr<AloneBeside> alone;
            db::SpecDb sdb = open_db(disc);
            if (const char* e = std::getenv("GT4R_FLOATS_ALONE")) {
                sim::ai::DemoRun run;
                run.label = n, run.demo = *d;
                for (const replay::PadRecord& f : run.demo.streams[0].frames) run.pads.push_back({f.bytes});
                alone = std::make_unique<AloneBeside>(disc, sdb, std::move(run));
                opt.on_step = [&](Ee& ee, OrigRace& o, int step) {
                    alone->race.step();
                    alone->compare(images(ee, o), step);
                };
                // GT4R_FLOATS_TRACE=<file>: the program's run as GT4R_FLOATS_SAVE=<file> kept it, instead of running it.
                if (const char* trace = std::getenv("GT4R_FLOATS_TRACE")) {
                    std::ifstream f(trace, std::ios::binary);
                    u32 cars = 0;
                    f.read(reinterpret_cast<char*>(&cars), 4);
                    std::vector<Image> now(cars);
                    const int from = std::getenv("GT4R_FLOATS_STEPS") ? std::atoi(std::getenv("GT4R_FLOATS_STEPS")) : 1 << 30;
                    for (int step = 0; step < from && !alone->race.over(); ++step) {
                        for (Image& m : now) {
                            u32 sizes[2] = {};
                            f.read(reinterpret_cast<char*>(sizes), 8);
                            if (!f) break;
                            m.car.resize(sizes[0]);
                            f.read(reinterpret_cast<char*>(m.car.data()), sizes[0]);
                            if (sizes[1]) m.params.resize(sizes[1]), f.read(reinterpret_cast<char*>(m.params.data()), sizes[1]);
                        }
                        if (!f) break;
                        alone->race.step();
                        alone->compare(now, step);
                    }
                    alone->report(n);
                    continue;
                }
                if (std::atoi(e) == 2) {
                    for (size_t k = 0, n = alone->race.run().steps() + 60; k < n; ++k) alone->race.step();
                    std::printf("%s ours alone: laps", n.c_str());
                    for (const s64 ms : alone->race.laps()) std::printf(" %lld", (long long)ms);
                    std::printf(" total %lld (recorded %d, best %d): %s\n", (long long)alone->race.total_ms(), d->time_ms, d->time2_ms, alone->race.exact() ? "EXACT" : "not as recorded");
                    continue;
                }
            }
            // GT4R_FLOATS_SAVE=<file>: every car's record and parameter block of the program's run after each step.
            std::ofstream save;
            std::vector<Image> last;
            if (const char* to = std::getenv("GT4R_FLOATS_SAVE")) {
                save.open(to, std::ios::binary);
                const u32 cars = u32(d->entries.size());
                save.write(reinterpret_cast<const char*>(&cars), 4);
                last.resize(cars);
                auto before = opt.on_step;
                opt.on_step = [&, before](Ee& ee, OrigRace& o, int step) {
                    const std::vector<Image> now = images(ee, o);
                    for (size_t i = 0; i < now.size(); ++i) {
                        const u32 sizes[2] = {u32(now[i].car.size()), now[i].params == last[i].params ? 0u : u32(now[i].params.size())};
                        save.write(reinterpret_cast<const char*>(sizes), 8);
                        save.write(reinterpret_cast<const char*>(now[i].car.data()), sizes[0]);
                        if (sizes[1]) save.write(reinterpret_cast<const char*>(now[i].params.data()), sizes[1]);
                    }
                    last = now;
                    if (before) before(ee, o, step);
                };
            }
            const DemoScore s = run_recording(disc, *d, n, opt, true);
            if (alone) alone->report(n);
            if (!s.ran) return std::fprintf(stderr, "%s: %s\n", n.c_str(), s.error.c_str()), 1;
            if (s.ours_ran)
                std::printf("%s ours: first bit apart at step %d, 1 mm apart at %d, worst %.6f m\n", n.c_str(), s.ours_first_bits, s.ours_first_apart, s.ours_worst);
        }
    }
    return 0;
}

} // namespace gt4r::diff
