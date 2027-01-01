#!/usr/bin/env python3
"""Check what a Lua HUD is told of a race, license tests and a mission, and its section times against every step of a run."""

import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import tempfile

INI = "[mod]\nname = Probe\nversion = 1\n\n[extension]\napi = 2\ntype = hud\n"
# A script has no output of its own, so each probe stops with its answer: the game logs it.
SESSION = """
function on_hud(f)
    if not f.started or f.elapsed < 1 then return end
    local s, t = f.session, f.session.targets or {}
    error("ANSWER " .. s.kind .. " " .. tostring(t.gold) .. " " .. tostring(t.silver) .. " " .. tostring(t.bronze) .. " "
          .. tostring(s.cones_total) .. " " .. tostring(s.sections) .. " " .. tostring(s.wrong_way) .. " " .. tostring(s.penalty_left))
end
"""
SECTIONS = """
local seen = ""
function on_hud(f)
    for _, e in ipairs(f.events) do
        if e.id == CAR and (e.type == "section" or e.type == "lap") then
            seen = seen .. " " .. e.lap .. ":" .. (e.section or 0) .. ":" .. math.floor(e.lap_time * 1000 + .5)
            if e.lap == 2 and e.section == 2 then error("ANSWER CAR" .. seen) end
        end
    end
end
"""
CARS = 6
SPLITS = (505.9, 1072.2) # Tsukuba's (tests/test_race_license.cpp, race_split_points_disc), to a tenth of a meter


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path, help="Gran Turismo 4 disc")
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    app, disc = args.build.absolute() / "gt4r", args.disc.resolve(strict=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("GT3R_", "GT4R_"))}
    env.update(SDL_AUDIODRIVER="dummy", GT4R_NET_LOOPBACK="1", GT4R_WINDOW="640x480", GT4R_AUTODRIVE="1")

    def run(probes, frames, screen, **extra):
        with tempfile.TemporaryDirectory() as tmp:
            data, config = Path(tmp), "[video]\nfullscreen = off\n"
            for i, probe in enumerate(probes):
                mod = data / f"mods/probe{i}"
                mod.mkdir(parents=True)
                (mod / "mod.ini").write_text(INI)
                (mod / "main.lua").write_text(probe)
                key = hashlib.sha256(f"hud2:00:{hashlib.sha256(probe.encode()).hexdigest()}".encode()).hexdigest()
                for d in ("SCES-51719", "SCUS-97328", "SCUS-97436-SPEC-II", "eu", "us"):
                    config += f"\n[overlay.{d}.probe{i}]\napproved = {key}\n"
            (data / "config.ini").write_text(config)
            keys = ["--keys", "wait700,cross,wait200,cross"] if screen == "quickrace" else []
            done = subprocess.run([app, disc, "--headless", "--fast", "--screen", screen, *keys, "--shot", data / "end.png", "--shot-frame", str(frames)],
                                  cwd=tmp, env=env | {"GT4R_DATA_DIR": tmp} | extra, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=600)
            log = done.stdout.decode(errors="replace") # (the log file stops at a size)
            answers = dict.fromkeys(re.findall(r"Overlay \w+ stopped: \S+ ANSWER ([^\r\n]*)", log))
            assert len(answers) == len(probes), log[-2000:]
            return list(answers), log

    # The times are the event rows' own (tests/test_race_license.cpp, overlay_targets_disc).
    for event, expected in (
        ("am_sunday_0001", "race nil nil nil nil 3 false 0"),
        ("license:l0s0001", "license 137.0 141.11 146.7 nil 4 false 0"),
        ("license:l0c0002", "license 28.51 29.919 nil 100 nil false 0"),
        ("mission:l0m0011", "mission nil nil nil nil nil false 0"),
    ):
        (answer,), _ = run([SESSION], 2400, "quickrace", GT4R_QUICKRACE=f"event={event},car=golf_gti_05,start")
        print(f"{event}: {answer}", flush=True)
        assert answer == expected, f"{event}: expected {expected}"

    # GT4R_RUN_LOG writes every car's distance each step. On the first lap, whose clock starts with the race, a section's
    # time is that of the step that crosses the split point; on the second, that step's time less the first lap's.
    answers, log = run([SECTIONS.replace("CAR", str(i + 1)) for i in range(CARS)], 11500, "race",
                       GT4R_RACE=f"course=tsukuba,car=golf_gti_05,cars={CARS},laps=3,ai=1", GT4R_RUN_LOG="1")
    steps = {}
    for step, car, d in re.findall(r"run step (\d+) car (\d+): d ([-\d.]+) at", log):
        steps.setdefault(int(car) + 1, []).append((int(step), float(d)))
    offsets, count = [], 0
    for answer in answers:
        car, *events = answer.split()
        events = [tuple(map(int, e.split(":"))) for e in events]
        assert [e[:2] for e in events] == [(1, 1), (1, 2), (1, 0), (2, 1), (2, 2)], answer
        crossed = [step for (_, d0), (step, d1) in zip(steps[int(car)], steps[int(car)][1:]) for s in SPLITS if d0 < s <= d1]
        lap = events[2][2]
        clock = [ms + (n - 1) * lap for n, section, ms in events if section]
        offsets += [step - ms * .06 for step, ms in zip(crossed, clock)]
        count += len(clock)
    # The same offset for all, but for a step where the split's rounding falls on the other side.
    middle = sorted(offsets)[len(offsets) // 2]
    off = [o for o in offsets if abs(o - middle) > .1]
    assert len(off) <= 2 and all(abs(o - middle) < 1.1 for o in off), offsets
    print(f"PASS  {count} section times of {len(answers)} cars, {count - len(off)} on the step that crosses the point")


if __name__ == "__main__":
    main()
