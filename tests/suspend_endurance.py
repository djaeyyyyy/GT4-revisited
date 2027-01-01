#!/usr/bin/env python3
"""Resume Tsukuba 9 Hours in a new process on a US retail GT4 disc."""

import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from race_keeps_models import SUSPEND


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path)
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    app = args.build.absolute() / "gt4r"
    disc = args.disc.resolve(strict=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("GT3R_", "GT4R_"))}
    env.update(GT4R_WINDOW="800x450", GT4R_NET_LOOPBACK="1", SDL_AUDIODRIVER="dummy", GT4R_SOUND_LOG="1")

    def drive(screen, keys):
        return subprocess.run([app, disc, "--headless", "--screen", screen, "--keys", keys + ",wait5,quit",
                               "--fast", "--shot-frame", "9999999", "--shot", Path(tmp) / "unused.png"],
                              env=env, cwd=tmp, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              check=True, timeout=300, text=True).stdout

    with tempfile.TemporaryDirectory() as tmp:
        env["GT4R_DATA_DIR"] = tmp
        env["GT4R_RACE"] = "menus=single_race,race=en_tsukuba9h_0001,course=tsukuba,cars=6,car=r34_gtr_v2_nur_02"
        drive("race", SUSPEND)
        del env["GT4R_RACE"]
        log = drive("hub", "wait150,down,wait32,cross,wait135,cross,wait650,cross,wait180")
        clock = re.search(r"Suspend: resumed at [1-9]\d* ms, limit 32400000 ms", log)
        if not clock:
            raise RuntimeError("Missing elapsed time or nine-hour limit\n" + log[-2000:])
        sound = [line.split("Sound: stream ")[1] for line in log[clock.end():].splitlines() if "Sound: stream " in line]
        if (len(sound) < 3 or not sound[0].startswith("bgm/us/race_") or "not played" in sound[0]
                or sound[1:3] != ["paused", "on"]):
            raise RuntimeError(f"Expected race music to pause and continue, got {sound}")
        print("PASS ", clock.group(), sound[0])


if __name__ == "__main__":
    main()
