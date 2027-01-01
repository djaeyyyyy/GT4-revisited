#!/usr/bin/env python3
"""Check f.course_data in the game: the pit lane's distances against a car that stops, and what each kind of course has."""

import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import tempfile

# A script ends its run with an error, which the game logs once: "DONE ..." when all it saw was right.
SHAPE = """
local n, first = 0, nil
function on_hud(f)
    local c = f.course_data
    n = n + 1
    first = first or c
    assert(c == first, "another table")
    if n < 30 then return end
    if not c then error("DONE none") end
    local function whole(v) return v and math.floor(v + .5) or "-" end
    local s = ""
    for i, d in ipairs(c.sectors or {}) do s = s .. (i > 1 and "/" or "") .. whole(d) end
    error("DONE loop=" .. tostring(c.loop) .. " length=" .. whole(f.track_length) .. " sectors=" .. s
        .. " pit=" .. whole(c.pit and c.pit.entry) .. "/" .. whole(c.pit and c.pit.exit)
        .. " part=" .. whole(c.start) .. "/" .. whole(c.finish) .. " points=" .. (c.line and #c.line or 0))
end
"""

# The player's car stops with the computer driving it: where in_pits changes against the distances announced.
STOP = """
local before, was, entered
function on_hud(f)
    local own
    for _, e in ipairs(f.standings) do if e.player then own = e end end
    local c, here = f.course_data, f.progress * f.track_length
    if was ~= nil and own.in_pits ~= was then
        local function off(d) return math.floor(((here - d + f.track_length/2) % f.track_length - f.track_length/2)*10 + .5)/10 end
        if own.in_pits then entered = off(c.pit.entry)
        elseif entered then error("DONE entry " .. entered .. " exit " .. off(c.pit.exit)) end
    end
    was = own.in_pits
end
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path, help="Gran Turismo 4 retail disc")
    parser.add_argument("--build", type=Path, default=Path("build"))
    parser.add_argument("--mod", type=Path, help="a mod with a course to check too")
    parser.add_argument("--course", help="its label")
    args = parser.parse_args()
    app = args.build.absolute() / "gt4r"
    disc = args.disc.resolve(strict=True)
    base = {k: v for k, v in os.environ.items() if not k.startswith(("GT3R_", "GT4R_"))}
    base.update(SDL_AUDIODRIVER="dummy", GT4R_WINDOW="640x480")

    def run(script, race, frames=1200):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            mod = root / "mods" / "course_check"
            mod.mkdir(parents=True)
            (mod / "mod.ini").write_text("[mod]\nname = Course check\n\n[extension]\napi = 2\ntype = hud\nscript = main.lua\n")
            (mod / "main.lua").write_bytes(script.encode())
            if args.mod:
                (root / "mods" / args.mod.name).symlink_to(args.mod.resolve(strict=True))
            # The player's approval, as Settings > Mods writes it (engine overlay.cpp Host::reload).
            digest = hashlib.sha256(b"hud2:00:" + hashlib.sha256(script.encode()).hexdigest().encode()).hexdigest()
            config = "[video]\nfullscreen = off\n[online]\nserver =\n"
            for release in ("SCUS-97328", "SCES-51719", "SCPS-17001", "SCKA-30001", "SCCS-60002"):
                config += f"[overlay.{release}.course_check]\napproved = {digest}\n"
            (root / "config.ini").write_text(config)
            command = [app, disc, "--headless", "--fast", "--screen", "race", "--shot-frame", str(frames), "--shot", root / "end.png"]
            with open(root / "out.txt", "wb") as out:
                subprocess.run(command, cwd=root, env=dict(base, GT4R_DATA_DIR=str(root), GT4R_RACE=race), stdout=out, stderr=out, timeout=900)
            log = (root / "gt4r.log").read_text(errors="replace")
            match = re.search(r"Overlay course_check stopped: (.*)", log)
            assert match, "the script did not finish\n" + log[-2000:]
            done = re.search(r"DONE (.*)", match.group(1))
            assert done, match.group(1)
            return done.group(1).strip()

    def shape(course, more=""):
        got = run(SHAPE, f"course={course},cars=1,start=none,view=chase{more}")
        print(f"{course}: {got}")
        return dict(part.split("=") for part in got.split()) if got != "none" else {}

    normal, reverse = shape("grandvalley"), shape("r_grandvalley")
    assert normal["loop"] == reverse["loop"] == "true" and normal["pit"] != "-/-" and reverse["pit"] != "-/-"
    assert normal["sectors"] != reverse["sectors"] and normal["pit"] != reverse["pit"]
    assert shape("capri")["pit"] == "-/-" and shape("lasvegas")["loop"] == "false"
    assert shape("fisco_slalom")["pit"] == "-/-" # (its road keeps the circuit's stop line)
    if args.course:
        assert int(shape(args.course)["points"]) > 0

    for course in ("grandvalley", "r_grandvalley"):
        got = run(STOP, f"course={course},car=nsx_r_02,cars=1,start=none,laps=5,bspec=1,pit=1", 40000)
        print(f"{course}: {got}")
        # (in_pits: on the lane itself, some way before the car is taken over and a little past where it is given back.)
        _, entry, _, leave = got.split()
        assert -150 < float(entry) < 5 and -5 < float(leave) < 60


if __name__ == "__main__":
    main()
