#!/usr/bin/env python3
"""Check that Lua HUD mods get the player's own car and no other: B-spec's Select Car and an online race."""

import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import tempfile

# A script ends its run with an error, which the game logs once: "DONE ..." when all it saw was right.
COMMON = """
local function car_text(c)
    local s = "mass=" .. math.floor(c.mass*10 + .5) .. " limit=" .. c.rev_limit .. " ratios="
    for _, r in ipairs(c.ratios) do s = s .. math.floor(r*1000 + .5) .. "/" end
    return s
end
local function own(f)
    assert(f.car and f.tcs and f.asm and f.clutch_closed ~= nil and f.lateral_g, "the player's car is missing")
end
local function none(f)
    assert(not f.car and f.tcs == nil and f.asm == nil and f.clutch_closed == nil and f.lateral_g == nil
        and f.boost == nil and f.nitrous == nil and f.suggested_gear == nil, "another car's data")
end
"""

SOLO = COMMON + """
local n = 0
function on_hud(f)
    own(f)
    n = n + 1
    if n == 30 then error("DONE " .. car_text(f.car)) end
end
"""

BSPEC = COMMON + """
local step, n, first = 1, 0, nil
function on_hud(f)
    assert(f.mode == "watch", f.mode)
    local mine = f.focus == 1
    if mine then own(f) else none(f) end
    if mine ~= (step ~= 2) then step, n = step + 1, 0 end
    n = n + 1
    if step == 1 then first = first or car_text(f.car) end
    if step == 3 and n == 20 then
        assert(car_text(f.car) == first, "not the player's car again")
        error("DONE " .. first)
    end
end
"""

ONLINE = COMMON + """
local n = 0
function on_hud(f)
    assert(f.online and f.mode == "drive")
    own(f)
    assert(f.opponents_available == FULL, "policy")
    assert(#f.opponents == (FULL and 1 or 0) and #f.standings == (FULL and 2 or 1), "opponents")
    for _, list in ipairs({f.opponents, f.standings}) do
        for _, o in ipairs(list) do
            assert(o.car == nil and o.mass == nil and o.ratios == nil and o.torque == nil and o.tcs == nil, "an opponent's car")
        end
    end
    n = n + 1
    if n == 120 then error("DONE " .. car_text(f.car)) end
end
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path, help="Gran Turismo 4 retail disc")
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    app = args.build.absolute() / "gt4r"
    disc = args.disc.resolve(strict=True)
    base = {k: v for k, v in os.environ.items() if not k.startswith(("GT3R_", "GT4R_"))}
    base.update(SDL_AUDIODRIVER="dummy", GT4R_NET_LOOPBACK="1", GT4R_WINDOW="640x480")

    def start(root, script, screen, env, policy="off", keys=None, frames=1200):
        mod = root / "mods" / "car_check"
        mod.mkdir(parents=True)
        (mod / "mod.ini").write_text("[mod]\nname = Car check\n\n[extension]\napi = 2\ntype = hud\nscript = main.lua\n")
        (mod / "main.lua").write_bytes(script.encode())
        # The player's approval, as Settings > Mods writes it (engine overlay.cpp Host::reload).
        digest = hashlib.sha256(b"hud2:00:" + hashlib.sha256(script.encode()).hexdigest().encode()).hexdigest()
        config = f"[video]\nfullscreen = off\n[online]\nserver =\nhud_overlays = {policy}\n"
        for release in ("SCUS-97328", "SCES-51719", "SCPS-17001", "SCKA-30001", "SCCS-60002"):
            config += f"[overlay.{release}.car_check]\napproved = {digest}\n"
        (root / "config.ini").write_text(config)
        command = [app, disc, "--headless", "--screen", screen, "--shot-frame", str(frames), "--shot", root / "end.png"]
        if screen == "race":
            command.append("--fast") # (an online race keeps real time)
        if keys:
            command += ["--keys", keys]
        out = open(root / "out.txt", "wb")
        return subprocess.Popen(command, cwd=root, env=dict(base, GT4R_DATA_DIR=str(root), **env), stdout=out, stderr=out)

    def result(root):
        log = (root / "gt4r.log").read_text(errors="replace")
        match = re.search(r"Overlay car_check stopped: (.*)", log)
        assert match, "the script did not finish\n" + log[-2000:]
        done = re.search(r"DONE (.*)", match.group(1))
        assert done, match.group(1)
        return done.group(1).strip()

    def alone(script, race, **more):
        with tempfile.TemporaryDirectory() as tmp:
            run = start(Path(tmp), script, "race", {"GT4R_RACE": race}, **more)
            try:
                run.wait(timeout=240)
            finally:
                run.kill()
            return result(Path(tmp))

    cars = ("nsx_r_02", "cappuccino_95")
    solo = {car: alone(SOLO, f"course=tsukuba,car={car},cars=1,start=none,view=chase") for car in cars}
    assert solo[cars[0]] != solo[cars[1]], solo

    # With two cars, Down selects the other one and then the player's again.
    race = f"course=tsukuba,car={cars[0]},cars=2,start=none,laps=5,bspec=1"
    assert alone(BSPEC, race, keys="wait200,down,wait120,down,wait200") == solo[cars[0]]
    print("B-spec's Select Car passed")

    for port, (policy, full) in enumerate((("player", "false"), ("full", "true")), 47310):
        with tempfile.TemporaryDirectory() as tmp:
            roots = [Path(tmp) / name for name in ("host", "guest")]
            script = f"local FULL = {full}\n" + ONLINE
            runs = []
            try:
                for root, car, side in zip(roots, cars, ("host", "join=127.0.0.1")):
                    root.mkdir()
                    spec = f"{side},name={root.name},players=2,course=tsukuba,laps=2,port={port},car={car}"
                    runs.append(start(root, script, "online", {"GT4R_ONLINE": spec}, policy=policy, frames=2400))
                for run in runs:
                    run.wait(timeout=300)
            finally:
                for run in runs:
                    run.kill()
            for root, car in zip(roots, cars):
                got = result(root)
                assert got == solo[car], f"{policy} {root.name}: {got} instead of {solo[car]}"
        print(f"Online with {policy} passed")


if __name__ == "__main__":
    main()
