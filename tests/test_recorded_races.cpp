// The Replay Theater's demo replays (replay/Rdemo<n>, docs/formats/replay.md), recorded on the console: our own race set up from each
// recording alone (race/recorded_race.*: the start, the drivers, the pit stops, the flow) ends on the recorded time and best lap.

#include "test_framework.h"

#include "floats.h"
#include "taps.h"

#include "gt4r/formats/db/specdb.h"
#include "gt4r/race/demonstration_run.h"
#include "gt4r/race/race_recording.h"
#include "gt4r/race/recorded_race.h"
#include "gt4r/race/replay_file.h"
#include "gt4r/save/codec.h"
#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/online_layout.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/record_image.h"

#include <array>
#include <cstdio>
#include <cstring>

using namespace gt4r;

TEST(recorded_races_end_on_their_recorded_times) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    gt3r::Volume* vol = &disc->volume();
    const sim::Program program = sim::Program::load(*disc);
    db::SpecDb sdb(
        [vol](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        },
        [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    int exact = 0, ran = 0;
    for (int n = 0; n <= 12; ++n) {
        const std::string name = "Rdemo" + std::to_string(n);
        const gt3r::Volume::Entry* e = vol->find("replay/" + name + "/" + name);
        if (!e) continue;
        std::string error;
        std::optional<sim::ai::DemoRun> run = sim::ai::DemoRun::load_replay(vol->read(*e), program, name, &error);
        CHECK(run.has_value());
        if (!run) continue;
        race::RecordedRace race(*disc, sdb, std::move(*run));
        for (size_t k = race.run().steps() + 60; k > 0; --k) race.step();
        ++ran;
        if (race.exact()) ++exact;
        else std::printf("  %s: %lld ms, recorded %d\n", name.c_str(), race.laps().empty() ? -1LL : (long long)race.laps().back(), race.run().recorded_ms());
    }
    std::printf("  %d of %d demo replays on their recorded times\n", exact, ran);
    CHECK(ran == 13);
    CHECK(exact == ran);
}

// Europe's recordings (its program steps 50 times a second): the Replay Theater's `Rdemo<n>p` and the license tests' `uk*`, each raced at
// its own step (sim/step_rate.h), end on their recorded times; a race set up after them steps at 60 again.
TEST(disc_europes_recordings_end_on_their_recorded_times) {
    Disc* disc = nullptr;
    for (const std::unique_ptr<Disc>& d : test::discs())
        if (d->info().game == Game::GT4 && d->info().serial == "SCES_517.19") disc = d.get();
    if (!disc) SKIP("needs Gran Turismo 4 (Europe), SCES-51719 (GT4R_DISC)");
    gt3r::Volume* vol = &disc->volume();
    const sim::Program program = sim::Program::load(*disc);
    db::SpecDb sdb(
        [vol](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        },
        [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    int exact = 0, ran = 0;
    for (int n = 0; n <= 10; ++n) {
        const std::string name = "Rdemo" + std::to_string(n) + "p";
        const gt3r::Volume::Entry* e = vol->find("replay/" + name + "/" + name);
        if (!e) continue;
        std::string error;
        std::optional<sim::ai::DemoRun> run = sim::ai::DemoRun::load_replay(vol->read(*e), program, name, &error);
        CHECK(run && run->rate.hz == 50);
        if (!run) continue;
        race::RecordedRace race(*disc, sdb, std::move(*run));
        CHECK(race.session().step_rate().hz == 50 && sim::StepRate::current().hz == 60);
        for (size_t k = race.run().steps() + 50; k > 0; --k) race.step();
        ++ran;
        if (race.exact()) ++exact;
        else std::printf("  %s: %lld ms, recorded %d\n", name.c_str(), race.laps().empty() ? -1LL : (long long)race.laps().back(), race.run().recorded_ms());
    }
    int tests = 0, tests_exact = 0;
    for (const char* label : {"ukl0b0001", "ukl0b0008", "ukl0b0016", "uklib0013", "uklib0015", "uklib0016"}) {
        const race::DemonstrationRun r = race::run_demonstration(*disc, sdb, label, {});
        CHECK(r.ran);
        ++tests, tests_exact += r.ended_ms == r.recorded_ms;
        if (r.ended_ms != r.recorded_ms) std::printf("  %s: %d ms, recorded %d\n", label, r.ended_ms, r.recorded_ms);
    }
    CHECK(sim::StepRate::current().hz == 60);
    std::printf("  %d of %d replays and %d of %d license recordings on their recorded times\n", exact, ran, tests_exact, tests);
    CHECK(ran == 11);
    CHECK(exact == ran);
    CHECK(tests_exact == tests);
}

// A race of ours kept as the program keeps one (race/race_recording.h): made from a disc recording's race, its file is the disc's,
// byte for byte (the header's every field, the entries, the stream, the cipher and its key), and its scrambled card file reads back.
TEST(a_race_kept_as_the_program_keeps_it) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const sim::Program program = sim::Program::load(*disc);
    int files = 0, equal = 0, read = 0, disc_bytes = 0;
    for (int n = 0; n <= 12; ++n) {
        const std::string name = "Rdemo" + std::to_string(n);
        const gt3r::Volume::Entry* e = disc->volume().find("replay/" + name + "/" + name);
        const std::optional<Bytes> plain = e ? save::unscramble(disc->volume().read(*e), 0, save::FileKind::Replay) : std::nullopt;
        std::optional<replay::Demonstration> d = plain ? replay::Demonstration::parse(*plain, program) : std::nullopt;
        if (!d || d->race_class != "RaceArcadeSingle") continue;
        ++files;
        sim::ai::DemoRun run;
        run.demo = *d;
        u32 w[3];
        std::memcpy(w, d->information.data(), sizeof w);
        race::RecordingSetup s;
        s.event = d->code_b0, s.course = d->code_b8, s.bspec = d->race_mode == 1;
        s.laps = int(w[0]), s.penalty = int(w[1]), s.tire_damage = int(w[2]);
        std::memcpy(s.driver.data(), d->information.data() + 0x20, s.driver.size());
        s.playlist.assign(d->header.begin() + 0x148, d->header.begin() + 0x958);
        s.time_ms = d->time_ms, s.best_ms = d->time2_ms;
        replay::Demonstration made = race::make_recording(s, run.entries(), d->streams[0].frames);
        made.streams[0].last = d->streams[0].last;
        const Bytes again = made.encode(program);
        if (again == d->encode(program)) ++equal; // (the disc's bytes but for a stream cut inside its last record: ai_disc_recordings_written_again)
        else std::printf("  %s: not the recording's bytes\n", name.c_str());
        disc_bytes += again.size() <= plain->size() && std::equal(again.begin(), again.end(), plain->begin());
        const std::optional<sim::ai::DemoRun> back = sim::ai::DemoRun::load_replay(race::recording_file(made, program, 12345u + u32(n)), program, name);
        if (back && back->demo.streams[0].frames == d->streams[0].frames && back->demo.entries.size() == d->entries.size()) ++read;
        // In the app's saved replay, beside its race's record.
        race::ReplayFile kept;
        kept.course = "tsukuba", kept.cars = {{"a", 1}};
        kept.other.emplace_back(race::ReplayFile::kRecording, again);
        const race::ReplayFile opened = race::ReplayFile::decode(kept.encode());
        CHECK(opened.recording() && *opened.recording() == again);
    }
    std::printf("  %d of %d arcade recordings made again, %d of them the disc's bytes, %d read back\n", equal, files, disc_bytes, read);
    CHECK(files == 12);
    CHECK(disc_bytes >= 9);
    CHECK(equal == files);
    CHECK(read == files);
}

// The online public test's program reads and writes ReplayData of version 5 only (docs/formats/replay.md "Version 5"): its own
// B-1 demonstration (replay/license/jpl0b0001, on the beta and Spec II) read and written again byte for byte, and a race of
// ours on that program kept as version 5 and read back.
TEST(version_5_replays_read_and_written) {
    Disc* disc = nullptr;
    for (const std::unique_ptr<Disc>& d : test::discs())
        if (test::online_test(*d)) disc = d.get();
    if (!disc) SKIP("needs the online public test's disc (GT4R_DISC)");
    const sim::Program program = sim::Program::load(*disc);
    CHECK(replay::replay_version(program) == 5);
    const gt3r::Volume::Entry* e = disc->volume().find("replay/license/jpl0b0001");
    CHECK(e != nullptr);
    if (!e) return;
    const Bytes file = disc->volume().read(*e);
    std::string err;
    const std::optional<replay::Demonstration> d = replay::Demonstration::parse(file, program, &err);
    if (!d) std::printf("  %s\n", err.c_str());
    CHECK(d.has_value());
    if (!d) return;
    CHECK(d->layout == 5 && d->version == 0x40010 && d->header.size() == 0x1A24 && d->race_class == "RaceLicense");
    CHECK(d->entries.size() == 1 && d->streams.size() == 1 && d->controls_flag == 1);
    const replay::DemoEntry& en = d->entries[0];
    CHECK(en.grid_place == 0 && en.x198 == 0x100 && en.pedal_style == 0 && en.driver_kind == 0);
    CHECK(en.aids[0] == 1 && en.aids[1] == 1 && en.aids[2] == 0 && en.aids[3] == 0);
    CHECK(en.condition[0x14] == 1);
    const Bytes again = d->encode(program);
    CHECK(again.size() <= file.size() && std::equal(again.begin(), again.end(), file.begin()));

    // A race of ours on that program: its file of version 5, the entry's equipment, aids and grid place as they were.
    sim::ai::DemoRun run;
    run.demo = *d;
    race::RecordingSetup s;
    s.race_class = "RaceLicense", s.layout = replay::replay_version(program);
    s.event = d->code_b0, s.course = d->code_b8, s.time_ms = d->time_ms, s.best_ms = d->time_ms;
    const replay::Demonstration made = race::make_recording(s, run.entries(), d->streams[0].frames);
    const Bytes card = race::recording_file(made, program, 12345u);
    const std::optional<sim::ai::DemoRun> back = sim::ai::DemoRun::load_replay(card, program, "jpl0b0001");
    CHECK(back.has_value());
    if (!back) return;
    const std::optional<Bytes> plain = save::unscramble(card, 0, save::FileKind::Replay);
    CHECK(plain && (*plain)[0xA] == 5);
    CHECK(back->demo.layout == 5 && back->demo.version == 0x40010 && back->demo.entries.size() == 1);
    CHECK(back->demo.streams[0].frames == d->streams[0].frames);
    const replay::DemoEntry& b = back->demo.entries[0];
    CHECK(std::equal(b.equipment.bytes.begin(), b.equipment.bytes.begin() + 0x169, en.equipment.bytes.begin()));
    CHECK(b.raw.size() == 0x218 && b.raw[0x169] == 0xFF); // (version 5's own part of the record: none, as reset)
    CHECK(b.grid_place == 0 && b.aids[0] == 1 && b.aids[1] == 1 && b.pedal_style == 0);
}

// A best lap's recorder header keeps the car's record (0x10A0 bytes at +0x54): what our record takes from it (sim::load_car_record)
// written back (sim::store_car_record) over the same bytes leaves them as they were; on the disc's free run (Rdemo9, a lap's recorder).
TEST(a_recorders_car_record_written_back) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const sim::Program program = sim::Program::load(*disc);
    const gt3r::Volume::Entry* e = disc->volume().find("replay/Rdemo9/Rdemo9");
    const std::optional<Bytes> plain = e ? save::unscramble(disc->volume().read(*e), 0, save::FileKind::Replay) : std::nullopt;
    const std::optional<replay::Demonstration> d = plain ? replay::Demonstration::parse(*plain, program) : std::nullopt;
    CHECK(d && d->streams.size() == 1);
    if (!d || d->streams.empty()) return;
    const std::optional<replay::RecorderState> st = replay::recorder_state(d->streams[0]);
    CHECK(st.has_value());
    if (!st) return;
    sim::Record r;
    sim::load_car_record(r, st->car);
    Bytes again(st->car.begin(), st->car.end());
    sim::store_car_record(r, again);
    Bytes blank(0x10A0, 0);
    sim::store_car_record(r, blank);
    size_t written = 0;
    for (u8 b : blank) written += b != 0;
    std::printf("  %zu of 0x10A0 bytes the record writes non-zero\n", written);
    CHECK(std::equal(again.begin(), again.end(), st->car.begin()));
    CHECK(written > 0x100);
    // The whole file again with that header: its recorder's header, its records.
    replay::Demonstration made = *d;
    made.streams[0].state.assign(d->streams[0].state.begin(), d->streams[0].state.end());
    std::copy(blank.begin(), blank.end(), made.streams[0].state.begin() + 0x54);
    const std::optional<replay::Demonstration> back = replay::Demonstration::parse(made.encode(program), program);
    CHECK(back && back->streams.size() == 1 && back->streams[0].frames == d->streams[0].frames && back->streams[0].state.size() == 0x14F4);
}

// A loaded best lap's ghost: the file's car alone (race::recorded_lap_car) with a driver of its own that takes the plan the file keeps,
// given the line's crossing as the race gives it, follows the recorded race in every bit; on the disc's
// free run (Rdemo9).
TEST(a_recorded_laps_copy_follows_it) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    gt3r::Volume* vol = &disc->volume();
    const sim::Program program = sim::Program::load(*disc);
    db::SpecDb sdb(
        [vol](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        },
        [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    const gt3r::Volume::Entry* e = vol->find("replay/Rdemo9/Rdemo9");
    std::optional<sim::ai::DemoRun> run = e ? sim::ai::DemoRun::load_replay(vol->read(*e), program, "Rdemo9") : std::nullopt;
    CHECK(run && run->demo.race_class == "RaceFreeRun");
    if (!run || run->demo.streams.empty()) return;
    const std::optional<replay::RecorderState> st = replay::recorder_state(run->demo.streams[0]);
    CHECK(st.has_value());
    if (!st) return;
    race::RecordedRace race(*disc, sdb, *run);
    const std::vector<size_t> one{0};
    const std::unique_ptr<sim::Session> car = race::recorded_lap_car(*disc, sdb, run->demo);
    const std::unique_ptr<sim::ai::Field> driver = sim::ai::Field::open(*disc, race.course(), *car, one);
    driver->set_shadow(0), driver->load_plan(0, st->car);
    int apart = -1, flags_apart = -1;
    for (int k = 0; k < 6000 && !race.over(); ++k) {
        if (flags_apart < 0 && race.session().given(0).pit_flags != race::recorded_lap_flags(size_t(k))) flags_apart = k;
        car->set_pit_flags(0, race::recorded_lap_flags(size_t(k)));
        const race::PadRecord f{run->demo.streams[0].frames[size_t(k)].bytes};
        race::CarInput in = sim::ai::pad_input(run->demo.streams[0].frames[size_t(k)]);
        in.pad = &f;
        driver->step(*car, {&in, 1}, -1, 0);
        race.step();
        const race::CarState &a = car->cars()[0], &b = race.session().cars()[0];
        if (apart < 0 && (a.position.x != b.position.x || a.position.y != b.position.y || a.position.z != b.position.z)) apart = k;
    }
    std::printf("  first apart at %d, the flags at %d\n", apart, flags_apart);
    CHECK(apart < 0);
    CHECK(flags_apart < 0);
}

namespace {

Disc* license_reference_disc() {
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) return d;
    return nullptr;
}

struct Motion {
    std::array<u32, 15> body;
    std::array<u8, 4> material, flags, wheel_flags;
    bool operator==(const Motion&) const = default;
};
Motion motion(const gt3r::sim::exact::Car& c) {
    Motion m{};
    m.body = {c.pos.x.bits, c.pos.y.bits, c.pos.z.bits, c.vel.x.bits, c.vel.y.bits, c.vel.z.bits,
              c.fwd.x.bits, c.fwd.y.bits, c.fwd.z.bits, c.up.x.bits, c.up.y.bits, c.up.z.bits,
              c.omega.bits, c.speed.bits, u32(c.gear)};
    for (size_t i = 0; i < 4; ++i) {
        m.material[i] = c.g[i].material;
        m.flags[i] = c.g[i].flags;
        m.wheel_flags[i] = c.w[i].surface_flags;
    }
    return m;
}

} // namespace

// US B-8 names the Japanese Roadster's rows, absent here. Run the test's
// Miata with its event parts. Have the disc program build its car independently.
TEST(license_demo_event_car) {
    Disc* disc = license_reference_disc();
    if (!disc) SKIP("needs the US Gran Turismo 4 disc (GT4R_DISC)");
    constexpr char label[] = "usl0b0008";
    std::vector<Motion> expected;
    diff::FloatDemoOptions original;
    original.on_step = [&](auto& ee, diff::OrigRace& race, int step) {
        CHECK(size_t(step) == expected.size() && race.cars == 1);
        if (race.cars != 1) return;
        sim::Record record{};
        diff::load(record, diff::read_image(ee, race.car(0)));
        expected.push_back(motion(record.car));
    };
    const auto judged = diff::run_float_demo(*disc, label, original);
    CHECK(judged.ran && judged.car == "miata_j_lim_91" && judged.recorded_ms == 0);
    CHECK(judged.ended_ms == 15253 && judged.ended_step == 1164 && expected.size() == 1165);
    auto db = sim::ai::open_specdb(*disc);
    size_t checked = 0;
    int first_difference = -1;
    race::DemonstrationOptions opt;
    opt.on_step = [&](size_t step, const sim::Session& session) {
        if (first_difference < 0 && (step != checked || step >= expected.size() || session.cars().size() != 1 ||
                                     motion(session.record(0)) != expected[step]))
            first_difference = int(step);
        ++checked;
    };
    const auto run = race::run_demonstration(*disc, db, label, opt);
    std::printf("  US B-8: %zu steps, the program's %d ms, ours %d ms, first difference %d\n", checked, judged.ended_ms, run.ended_ms, first_difference);
    CHECK(run.ran && run.own_car && !run.fail && run.ended_ms == judged.ended_ms);
    CHECK(checked == expected.size() && first_difference < 0);

    // Reading the same header as a separate replay must leave its own car intact.
    const auto source = sim::ai::DemoRun::load(*disc, sim::Program::load(*disc), label);
    CHECK(source.has_value());
    if (source) {
        const auto raw = diff::run_recording(*disc, source->demo, label);
        CHECK(!raw.ran && raw.error == "no car id 498");
    }
}

// IB-15's pace car crosses the line before the player. Both cars still see one another,
// but rule 6 suppresses following and contact even when their lap distances wrap.
TEST(license_pace_car_finish) {
    Disc* disc = license_reference_disc();
    if (!disc) SKIP("needs the US Gran Turismo 4 disc (GT4R_DISC)");
    constexpr char label[] = "uslib0015";
    using Sample = std::array<u32, 8>;
    const auto sample = [](const auto& car, const auto& near) -> Sample {
        return {car.pos.x.bits, car.pos.y.bits, car.pos.z.bits, car.vel.x.bits, car.vel.y.bits, car.vel.z.bits, near.contact.bits, near.threat};
    };
    std::vector<std::array<Sample, 2>> reference;
    diff::FloatDemoOptions original;
    original.on_step = [&](auto& ee, diff::OrigRace& race, int step) {
        CHECK(size_t(step) == reference.size() && race.cars == 2);
        if (race.cars != 2) return;
        auto& pair = reference.emplace_back();
        for (int i = 0; i < 2; ++i) {
            sim::Record record{};
            diff::load(record, diff::read_image(ee, race.car(i)));
            pair[size_t(i)] = sample(record.car, record.x.near);
        }
    };
    const auto judged = diff::run_float_demo(*disc, label, original);
    CHECK(judged.ran && judged.exact() && !reference.empty() && reference.size() == size_t(judged.ended_step + 1));
    auto db = sim::ai::open_specdb(*disc);
    race::DemonstrationOptions opt;
    size_t checked = 0;
    int first_difference = -1;
    opt.on_step = [&](size_t step, const sim::Session& session) {
        CHECK(step == checked && step < reference.size() && session.cars().size() == 2);
        if (step >= reference.size() || session.cars().size() != 2) return;
        for (size_t i = 0; i < 2; ++i)
            if (sample(session.record(i), session.gt4_record(i).near) != reference[step][i] && first_difference < 0) {
                std::printf("  IB-15 car %zu differs at step %zu\n", i, step);
                first_difference = int(step);
            }
        ++checked;
    };
    const auto run = race::run_demonstration(*disc, db, label, opt);
    CHECK(run.ran && run.exact() && !run.own_car && run.ended_ms == judged.ended_ms && checked == reference.size());
    CHECK(first_difference < 0);
}

// These regional inputs on the Online disc force failures as well as a timed finish. Compare how
// the run ends, even if both cars travel the same path. The program harness has no cone bodies.
TEST(license_online_judging) {
    test::each_online_test_disc([](Disc* disc) {
        auto db = sim::ai::open_specdb(*disc);
        struct Sample {
            Motion car;
            int crossings;
        };
        // IB-15 lands exactly on the line on the beta. A-1 goes off with a wheel unloaded. A-5 can
        // pass the pace car. B-3, IB-6 and C-4 cross pit markings on courses with and without pits
        // and in an open test area.
        for (const char* label : {"krlib0015", "krl0a0001", "krl0a0005", "eul0b0003", "eulib0006", "eul0c0004", "krl0c0004"}) {
            std::vector<Sample> expected;
            size_t cars = 0;
            diff::FloatDemoOptions original;
            original.extra = 60;
            original.on_step = [&](auto& ee, diff::OrigRace& race, int step) {
                if (step == 0) cars = size_t(race.cars);
                CHECK(cars != 0 && size_t(race.cars) == cars && expected.size() == size_t(step) * cars);
                for (int i = 0; i < race.cars; ++i) {
                    sim::Record record{};
                    diff::load(record, diff::read_image(ee, race.car(i)));
                    expected.push_back({motion(record.car), int(record.car.laps)});
                }
            };
            const auto judged = diff::run_float_demo(*disc, label, original);
            CHECK(judged.ran && judged.error.empty() && judged.ended_step >= 0 && cars > 0);
            CHECK(expected.size() == size_t(judged.ended_step + 1) * cars);
            size_t seen = 0;
            int first = -1;
            race::DemonstrationOptions opt;
            opt.cones = false;
            opt.extra = original.extra;
            opt.on_step = [&](size_t step, const sim::Session& session) {
                for (size_t i = 0; i < session.cars().size(); ++i, ++seen) {
                    const auto& car = session.record(i);
                    if (first < 0 && (session.cars().size() != cars || seen >= expected.size() || motion(car) != expected[seen].car ||
                                      int(car.laps) != expected[seen].crossings)) first = int(step);
                }
            };
            const auto run = race::run_demonstration(*disc, db, label, opt);
            CHECK(run.ran && run.error.empty());
            const int fail = judged.fail_kind < 0 ? 0 : judged.fail_kind;
            if (first >= 0 || seen != expected.size() || run.fail != fail || run.ended_ms != judged.ended_ms)
                std::printf("  %s first difference %d, steps %zu/%d, failure %d/%d, time %d/%d\n", label, first, run.steps,
                            judged.ended_step + 1, run.fail, fail, run.ended_ms, judged.ended_ms);
            CHECK(first < 0 && seen == expected.size());
            CHECK(run.steps == size_t(judged.ended_step + 1) && run.fail == fail && run.ended_ms == judged.ended_ms);
        }
    });
}

// A complete B-1 saved by the player, with the countdown still in its stream. The beta's demonstration
// stops outside Spec II's box. Use the controls of a timed Spec II run there. No card fixture is needed.
TEST(license_full_run_ghost) {
    int discs = 0;
    for (const auto& disc : test::discs()) {
        if (!test::online_test(*disc)) continue;
        ++discs;
        const sim::Program program = sim::Program::load(*disc);
        auto db = sim::ai::open_specdb(*disc);
        const auto source = sim::ai::DemoRun::load(*disc, program, "jpl0b0001");
        const db::Labels *events = db.labels("RACE"), *courses = db.labels("COURSE");
        const std::string event = "usl0b0001", course = "testcourse_100m";
        CHECK(source && source->demo.entries.size() == 1 && source->demo.streams.size() == 1 && events && courses);
        if (!source || source->demo.entries.size() != 1 || source->demo.streams.size() != 1 || !events || !courses) continue;
        const auto race_id = events->id(event), course_id = courses->id(course);
        CHECK(race_id && course_id);
        if (!race_id || !course_id) continue;
        race::RecordingSetup setup;
        setup.race_class = "RaceLicense";
        setup.event = u64(events->table_id) << 32 | *race_id;
        setup.course = u64(courses->table_id) << 32 | *course_id;
        setup.layout = replay::replay_version(program);
        setup.time_ms = setup.best_ms = source->recorded_ms();
        auto controls = source->demo.streams.front().frames;
        if (test::spec_ii(*disc)) {
            setup.time_ms = setup.best_ms = 10099;
            controls.assign(1200, {});
            for (size_t i = 0; i < controls.size(); ++i) {
                controls[i].bytes[0] = 7;
                controls[i].bytes[i < 968 ? 9 : 11] = 16; // full throttle then full brake
            }
        }
        const auto recording = race::make_recording(setup, source->entries(), controls);
        const Bytes card = race::recording_file(recording, program, 42);
        auto run = sim::ai::DemoRun::load_replay(card, program, event);
        CHECK(run && run->demo.layout == 5);
        if (!run) continue;
        // Run the saved inputs through the disc's own race step and license judge. Neither the
        // full run nor the solo ghost below takes any car state from this comparison.
        std::vector<Motion> reference;
        diff::FloatDemoOptions original;
        original.extra = 0;
        original.on_step = [&](auto& ee, diff::OrigRace& race, int step) {
            CHECK(size_t(step) == reference.size() && race.cars == 1);
            sim::Record record{};
            diff::load(record, diff::read_image(ee, race.car(0)));
            reference.push_back(motion(record.car));
        };
        const auto judged = diff::run_recording(*disc, run->demo, event, original);
        CHECK(judged.ran && judged.exact() && !reference.empty() && reference.size() == size_t(judged.ended_step + 1));
        std::vector<race::CarState> states;
        size_t moment = 0;
        race::DemonstrationOptions opt;
        opt.run = &*run;
        opt.on_moment = [&](size_t at, const Bytes&) { moment = at; };
        opt.on_step = [&](size_t step, const sim::Session& session) {
            CHECK(step == states.size() && step < reference.size() && motion(session.record(0)) == reference[step]);
            states.push_back(session.cars().front());
        };
        const auto whole = race::run_demonstration(*disc, db, event, opt);
        std::printf("  %s: B-1 %d ms, release %zu, %zu steps\n", disc->info().description.c_str(), whole.ended_ms, moment, states.size());
        CHECK(whole.exact() && !whole.own_car && moment == 479);
        CHECK(whole.ended_ms == judged.ended_ms && states.size() == reference.size());
        const auto& car = recording.entries[0].equipment;
        const auto ghost = race::recorded_license_lap(*disc, db, "l0b0001", course, car, run->demo);
        CHECK(ghost && ghost->seed && ghost->frames.size() == (test::spec_ii(*disc) ? 605 : 663) && ghost->ms == whole.ended_ms);
        if (ghost && ghost->seed) {
            CHECK(ghost->license_run == recording.encode(program));
            CHECK(ghost->frames.size() + moment + 1 == states.size());
            auto solo = ghost->seed->solo(0);
            CHECK(solo != nullptr);
            for (size_t k = 0; solo && k < ghost->frames.size() && moment + k + 1 < states.size(); ++k) {
                ghost->step(*solo, nullptr, k);
                const size_t step = moment + k + 1;
                CHECK(step < reference.size() && motion(solo->record(0)) == reference[step]);
                const auto& got = solo->cars().front();
                const auto& wanted = states[step];
                CHECK(std::memcmp(&got.position, &wanted.position, sizeof(got.position)) == 0);
                CHECK(std::memcmp(&got.velocity, &wanted.velocity, sizeof(got.velocity)) == 0);
                CHECK(std::memcmp(&got.forward, &wanted.forward, sizeof(got.forward)) == 0);
            }
            // B-1 ends with all four wheels in the box. A saved moment must carry those flags into
            // a fresh session, including the frame before the wheels next sample the road.
            auto restored = ghost->seed->solo(0);
            CHECK(restored != nullptr);
            if (solo && restored) {
                Bytes bytes(0x10A0);
                sim::store_car_record({solo->record(0), solo->gt4_record(0), solo->wheel_layout(0), true}, bytes);
                sim::Record moment_car{restored->record(0), restored->gt4_record(0), restored->wheel_layout(0), true};
                sim::load_car_record(moment_car, bytes);
                restored->load_moment(0, moment_car.car, moment_car.x);
                const auto& end = restored->record(0);
                for (size_t w = 0; w < 4; ++w) {
                    const auto& wheel = solo->cars()[0].wheels[w];
                    CHECK((wheel.surface & 4) != 0);
                    CHECK(end.g[w].flags == wheel.surface && end.w[w].surface_flags == wheel.surface);
                    CHECK(restored->cars()[0].wheels[w].surface == wheel.surface);
                    CHECK(restored->cars()[0].wheels[w].material == wheel.material);
                }
            }
        }
        auto& d = run->demo;
        CHECK(!race::recorded_license_lap(*disc, db, "l0b0002", course, car, d));
        CHECK(!race::recorded_license_lap(*disc, db, event, "tsukuba", car, d));
        CHECK(!race::recorded_license_lap(*disc, db, event, course, sim::Equipment{}, d));
        d.time_ms++;
        CHECK(!race::recorded_license_lap(*disc, db, event, course, car, d));
        d.time_ms--;
        d.streams.front().frames.resize(1000); // in the braking zone, unable to finish
        CHECK(!race::recorded_license_lap(*disc, db, event, course, car, d));
    }
    if (!discs) SKIP("needs an Online or Spec II disc (GT4R_DISC)");
}

// A license test's best lap replay: the disc's demonstrations cut at the moment a best lap's recorder starts at (the car's record there,
// the records after it) and played as saved end as the whole ones do, on the standing and the moving starts.
TEST(license_best_laps_end_as_they_were_driven) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    gt3r::Volume* vol = &disc->volume();
    const sim::Program program = sim::Program::load(*disc);
    db::SpecDb sdb(
        [vol](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        },
        [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    int same = 0, held = 0, ran = 0;
    for (const char* label : {"usl0b0001", "usl0b0002", "usl0b0003", "usl0b0004", "usl0b0006", "usl0b0007", "usl0b0008", "usl0b0016", "usl0a0001", "usl0a0008", "usl0a0016", "uslib0001", "uslia0001"}) {
        std::optional<sim::ai::DemoRun> run = sim::ai::DemoRun::load(*disc, program, label);
        if (!run || run->demo.streams.empty()) continue;
        Bytes record;
        size_t at = 0;
        race::DemonstrationOptions whole;
        whole.on_moment = [&](size_t step, const Bytes& r) { at = step, record = r; };
        const race::DemonstrationRun a = race::run_demonstration(*disc, sdb, label, whole);
        if (!a.ran || a.ended_ms < 0 || record.empty()) continue;
        sim::ai::DemoRun lap = *run;
        replay::ControlStream& s = lap.demo.streams[0];
        const std::ptrdiff_t cut = std::ptrdiff_t(std::min(at + 1, s.frames.size()));
        s.frames.erase(s.frames.begin(), s.frames.begin() + cut), lap.pads.erase(lap.pads.begin(), lap.pads.begin() + cut);
        s.state.assign(0x14F4, 0);
        std::copy(record.begin(), record.end(), s.state.begin() + 0x54);
        race::DemonstrationOptions saved;
        saved.run = &lap;
        const race::DemonstrationRun b = race::run_demonstration(*disc, sdb, label, saved);
        const bool rolling = record[0x104 + 0x467] == 1;
        std::printf("  %s: %d ms whole, %d ms from its moment (step %zu%s)\n", label, a.ended_ms, b.ended_ms, at, rolling ? ", held on its start" : "");
        ++ran, held += rolling, same += a.ended_ms == b.ended_ms;
    }
    std::printf("  %d of %d the same, %d of them held on their start\n", same, ran, held);
    CHECK(ran > 0);
    CHECK(same == ran);
}

// A body enciphered on PCSX2's arithmetic (what the original writes running on that emulator, replay.md "The cipher") is read
// once the console's does not give its key, and written again on it; a body that ends after its controls' count (the
// recorders' manager in none of its modes, 0x346DA0) reads as no stream.
TEST(replays_of_pcsx2_and_without_a_stream_read) {
    int discs = 0;
    for (const std::unique_ptr<Disc>& disc : test::discs()) {
        const sim::Program program = sim::Program::load(*disc);
        if (disc->info().game != Game::GT4 || !program.known()) continue;
        Bytes file;
        std::optional<replay::Demonstration> d;
        for (const std::string& n : disc->volume().list_dir("replay/license")) {
            if (const gt3r::Volume::Entry* e = disc->volume().find("replay/license/" + n)) d = replay::Demonstration::parse(file = disc->volume().read(*e), program);
            if (d && !d->streams.empty()) break;
        }
        CHECK(d && !d->streams.empty());
        if (!d || d->streams.empty()) continue;
        ++discs;
        CHECK(d->cipher_math == replay::CipherMath::Console);
        const u32 hdr = u32(file[0]), len = u32(file[4]) | u32(file[5]) << 8 | u32(file[6]) << 16;
        const std::optional<Bytes> plain = replay::decipher_body(ByteSpan(file).subspan(hdr, len), d->key, program);
        CHECK(plain.has_value());
        if (!plain) continue;
        u32 key = 0;
        const Bytes emulated = replay::encipher_body(*plain, key, program, replay::CipherMath::Emulator);
        CHECK(key == d->key && !std::equal(emulated.begin(), emulated.end(), file.begin() + hdr));
        Bytes other(file.begin(), file.begin() + hdr);
        other.insert(other.end(), emulated.begin(), emulated.end());
        replay::CipherMath used = replay::CipherMath::Console;
        const std::optional<Bytes> back = replay::decipher_body(emulated, key, program, &used);
        CHECK(back && *back == *plain && used == replay::CipherMath::Emulator);
        const std::optional<replay::Demonstration> e = replay::Demonstration::parse(other, program);
        CHECK(e && e->cipher_math == replay::CipherMath::Emulator && e->streams.size() == d->streams.size());
        if (e) CHECK(e->streams[0].frames == d->streams[0].frames && e->encode(program) == Bytes(other.begin(), other.begin() + std::ptrdiff_t(hdr + len)));

        replay::Demonstration none = *d;
        none.streams.clear();
        const std::optional<replay::Demonstration> n = replay::Demonstration::parse(none.encode(program), program);
        CHECK(n && n->streams.empty() && n->entries.size() == d->entries.size());
    }
    if (!discs) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}

// The online public test's best lap (Spec II's the same): its recorder's header of 0x4994 bytes, the moment before its car's
// record of 0x4540 bytes at +0x54 (read in v1.01's layout, sim/online_layout.h) and the contacts at +0x4594.
TEST(version_5_best_lap_recorder_read) {
    Disc* disc = nullptr;
    for (const std::unique_ptr<Disc>& d : test::discs())
        if (test::online_test(*d)) disc = d.get();
    if (!disc) SKIP("needs the online public test's disc (GT4R_DISC)");
    const sim::Program program = sim::Program::load(*disc);
    const gt3r::Volume::Entry* e = disc->volume().find("replay/license/jpl0b0001");
    std::optional<replay::Demonstration> d = e ? replay::Demonstration::parse(disc->volume().read(*e), program) : std::nullopt;
    CHECK(d && d->streams.size() == 1);
    if (!d || d->streams.size() != 1) return;
    Bytes h(0x4994, 0);
    h[2] = 7, h[3] = 1, h[4] = 123, h[0xC + 3] = 0x3F;
    for (u32 i = 0; i < sim::kOnlineTestCarSize; ++i) h[0x54 + i] = u8(i * 7 + 3);
    std::fill(h.begin() + 0x4594, h.end(), u8(0x5A));
    d->streams[0].state = h;
    const std::optional<replay::Demonstration> back = replay::Demonstration::parse(d->encode(program), program);
    CHECK(back && back->streams.size() == 1);
    if (!back || back->streams.size() != 1) return;
    CHECK(back->streams[0].state == h && back->streams[0].frames == d->streams[0].frames);
    const std::optional<replay::RecorderState> st = replay::recorder_state(back->streams[0]);
    CHECK(st && st->units == 7 && st->remainder == 1 && st->frame == 123 && st->share == 0x3F000000u);
    if (!st) return;
    CHECK(st->car.size() == 0x10A0 && st->body.size() == 0x400 && std::all_of(st->body.begin(), st->body.end(), [](u8 b) { return b == 0x5A; }));
    size_t placed = 0, wrong = 0;
    for (u32 o = 0; o < 0x10A0 && st->car.size() == 0x10A0; o += 4) {
        const u32 p = sim::online_test_car_place(o);
        const bool has = p || !o;
        placed += has;
        for (u32 k = 0; k < 4; ++k) wrong += st->car[o + k] != (has ? h[0x54 + p + k] : 0);
    }
    std::printf("  %zu of 0x10A0 / 4 words of the record placed\n", placed);
    CHECK(wrong == 0 && placed * 4 >= 0xF00);
}

TEST(disc_demonstration_encode_rejects_more_than_eight_entries) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs())
        if (!disc && d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const sim::Program program = sim::Program::load(*disc);
    // Parse any disc demonstration that exists, then add entries until there are nine.
    std::optional<replay::Demonstration> d;
    for (const char* n : {"usl0b0001", "usl0b0004"}) {
        if (const gt3r::Volume::Entry* e = disc->volume().find(replay::demonstration_path(n))) {
            std::string err;
            d = replay::Demonstration::parse(disc->volume().read(*e), program, &err);
        }
        if (d && !d->entries.empty()) break;
    }
    CHECK(d.has_value() && !d->entries.empty());
    if (!d || d->entries.empty()) return;
    while (d->entries.size() < 9) d->entries.push_back(d->entries.front());
    bool threw = false;
    try {
        (void)d->encode(program);
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);
}
