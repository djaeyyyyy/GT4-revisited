#!/usr/bin/env python3
"""Check that a race built again at once keeps its course and cars, on a retail Gran Turismo 4 disc."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile

# Free Qualify from the race's page (accelerating at once), Exit on its pause page, then the race itself.
QUALIFY = "wait200,right,wait40,right,wait40,cross,wait250,cross=1,wait200,release,wait2"
LEAVE = "start,wait110,down,wait50,down,wait50,cross,wait120,up,wait50,cross,wait300"
RACE = "left,wait30,left,wait30,cross,wait300"
# A race started and suspended from its pause page; Resume race on the home page, then Exit and Start.
SUSPEND = "wait200,cross,wait700,cross=1,wait150,release,wait2,start,wait120,down,wait48,cross,wait120,cross,wait650"
RESUME = f"wait150,down,wait32,cross,wait135,cross,wait650,{LEAVE},cross,wait300"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path)
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    app = args.build.absolute() / "gt4r"
    disc = args.disc.resolve(strict=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("GT3R_", "GT4R_"))}
    env.update(GT4R_WINDOW="800x450", GT4R_NET_LOOPBACK="1", SDL_AUDIODRIVER="dummy")

    def check(what, data, screen, race, keys, races):
        env["GT4R_DATA_DIR"] = data
        env.pop("GT4R_RACE", None)
        if race:
            env["GT4R_RACE"] = race + ",course=tsukuba,cars=6,car=r34_gtr_v2_nur_02"
        run = subprocess.run([app, disc, "--headless", "--screen", screen, "--keys", keys + ",wait5,quit", "--fast",
                              "--shot-frame", "9999999", "--shot", Path(data) / "unused.png"],
                             env=env, cwd=data, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300)
        log = run.stdout
        counts = [log.count(s) for s in (b"race load:", b" scenery models", b"CSM body caster built")]
        if run.returncode or counts != [races, 1, 6]:
            raise RuntimeError(f"{what}: expected {races} races on 1 course load and 6 car loads, got {counts}\n"
                               + log[-2000:].decode(errors="replace"))
        print(f"PASS  {what}: the course and the 6 cars loaded once", flush=True)

    with tempfile.TemporaryDirectory() as tmp:
        check("Free Qualify and the race after it", tmp, "race", "menus=championship,race=am_sunday_0001", f"{QUALIFY},{LEAVE},{RACE}", 3)
    with tempfile.TemporaryDirectory() as tmp:
        check("a race suspended", tmp, "race", "menus=single_race", SUSPEND, 1)
        check("the race resumed and started again", tmp, "hub", "", RESUME, 2)


if __name__ == "__main__":
    main()
