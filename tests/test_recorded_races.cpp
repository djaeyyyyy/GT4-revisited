// The Replay Theater's demo replays (replay/Rdemo<n>, docs/formats/replay.md), recorded on the console: our own race set up from each
// recording alone (race/recorded_race.*: the start, the drivers, the pit stops, the flow) ends on the recorded time and best lap.

#include "test_framework.h"

#include "gt4r/formats/db/specdb.h"
#include "gt4r/race/demonstration_run.h"
#include "gt4r/race/race_recording.h"
#include "gt4r/race/recorded_race.h"
#include "gt4r/race/replay_file.h"
#include "gt4r/save/codec.h"
#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/record_image.h"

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
