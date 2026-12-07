// Japan's disc (SCPS-17001 v1.05) races on its own program's rules (docs/specs/physics.md "Japan's rules"): license
// demonstrations recorded on the console, played by our own race, end on their recorded times. Each file is one a rule of
// Japan's own changes: the TCS's follower below 100 km/h (A-3), the contacts and the closing's side check (the pace car's
// tests A-10, B-5), the steep ground normals and the rest (A-9, A-13, IA-1, S-3).

#include "test_framework.h"

#include "gt4r/formats/db/specdb.h"
#include "gt4r/race/demonstration_run.h"
#include "gt4r/race/recorded_race.h"
#include "gt4r/sim/program.h"

#include <cstdio>
#include <utility>
#include <vector>

using namespace gt4r;

// The discs whose programs have Japan's rules: Japan's and the Traditional Chinese (SCAJ-30007 v1.01, another build of it).
static std::vector<Disc*> japan_rules_discs() {
    std::vector<Disc*> out;
    for (const std::unique_ptr<Disc>& d : test::discs())
        if (d->info().serial == "SCPS_170.01" || d->info().serial == "SCAJ_300.07") out.push_back(d.get());
    return out;
}

static void demonstrations_on_japan_rules(Disc* disc) {
    CHECK(sim::Program::load(*disc).release() == sim::Release::Japan);
    gt3r::Volume* vol = &disc->volume();
    db::SpecDb sdb(
        [vol](const std::string& p) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(p);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        },
        [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    for (const char* label : {"jpl0a0003", "jpl0a0009", "jpl0a0013", "jpl0a0010", "jpl0b0005", "jplia0001", "jpl0s0003"}) {
        const race::DemonstrationRun r = race::run_demonstration(*disc, sdb, label);
        std::printf("  %s: recorded %d ms, ours %d ms (failed %d) %s\n", label, r.recorded_ms, r.ended_ms, r.fail, r.error.c_str());
        CHECK(r.ran && r.fail == 0 && r.exact());
    }
}

// Japan's Replay Theater races (replay/Rdemo<n>) played by our own race end on their recorded times, the 8 of 15 timed ones
// Japan's program in the interpreter ends on them: races whose drivers' lines, arc speeds, spread and decisions are Japan's.
// Japan's files keep a laps word of 0 or 4: the time is the laps crossed within the recording (Rdemo3's last lap is crossed
// in the step another car's is).
static void replay_theater_races(Disc* disc) {
    gt3r::Volume* vol = &disc->volume();
    const sim::Program program = sim::Program::load(*disc);
    db::SpecDb sdb(
        [vol](const std::string& p) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(p);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        },
        [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    for (const char* name : {"Rdemo0", "Rdemo3", "Rdemo7", "Rdemo8", "Rdemo9", "Rdemo10", "Rdemo11", "Rdemo15"}) {
        const gt3r::Volume::Entry* e = vol->find(std::string("replay/") + name + "/" + name);
        CHECK(e != nullptr);
        if (!e) continue;
        std::string error;
        std::optional<sim::ai::DemoRun> run = sim::ai::DemoRun::load_replay(vol->read(*e), program, name, &error);
        CHECK(run.has_value());
        if (!run) continue;
        race::RecordedRace race(*disc, sdb, std::move(*run));
        for (size_t k = race.run().steps() + 60; k > 0; --k) race.step();
        std::printf("  %s: %lld ms (recorded %d) %s\n", name, race.laps().empty() ? -1LL : (long long)race.laps().front(), race.run().recorded_ms(), race.exact() ? "exact" : "");
        CHECK(race.exact());
    }
    // Races whose cars run as Japan's program runs them in the interpreter, bit for bit, to a lap the program ends on too
    // (neither on the file's time ❓): two B-spec races (the spreads' switches set after the set-up, the B-spec commands, the
    // skill after the set-up's plans) and the Dualnote's (layout 7: its motors' store full at the start).
    const std::pair<const char*, s64> program_laps[] = {{"Rdemo5", 90234}, {"Rdemo12", 93838}, {"Rdemo16", 110360}};
    for (const auto& [name, ms] : program_laps) {
        const gt3r::Volume::Entry* e = vol->find(std::string("replay/") + name + "/" + name);
        CHECK(e != nullptr);
        if (!e) continue;
        std::string error;
        std::optional<sim::ai::DemoRun> run = sim::ai::DemoRun::load_replay(vol->read(*e), program, name, &error);
        CHECK(run.has_value());
        if (!run) continue;
        race::RecordedRace race(*disc, sdb, std::move(*run));
        for (size_t k = race.run().steps() + 60; k > 0; --k) race.step();
        std::printf("  %s: %lld ms (the program's %lld)\n", name, race.laps().empty() ? -1LL : (long long)race.laps().front(), (long long)ms);
        CHECK(!race.laps().empty() && race.laps().front() == ms);
    }
}

TEST(japan_demonstrations_on_japan_rules_disc) {
    const std::vector<Disc*> discs = japan_rules_discs();
    if (discs.empty()) SKIP("needs Gran Turismo 4 (Japan), SCPS-17001, or (Traditional Chinese), SCAJ-30007 (GT4R_DISC)");
    for (Disc* d : discs) demonstrations_on_japan_rules(d);
}

TEST(japan_replay_theater_races_disc) {
    const std::vector<Disc*> discs = japan_rules_discs();
    if (discs.empty()) SKIP("needs Gran Turismo 4 (Japan), SCPS-17001, or (Traditional Chinese), SCAJ-30007 (GT4R_DISC)");
    for (Disc* d : discs) replay_theater_races(d);
}
