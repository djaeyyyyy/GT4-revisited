#!/usr/bin/env python3
"""Check Quick race starts and the rolling handover on a retail GT4 US disc."""

import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path)
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    app = args.build.absolute() / "gt4r"
    disc = args.disc.resolve(strict=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("GT3R_", "GT4R_"))}
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        env.update(GT4R_DATA_DIR=tmp, GT4R_WINDOW="800x450", GT4R_RUN_LOG="30", SDL_AUDIODRIVER="dummy")

        def check(setup, rolling, handover=False):
            env["GT4R_QUICKRACE"] = setup + ",start"
            frames = 850 if handover else 270
            run = subprocess.run([app, disc, "--screen", "quickrace", "--keys", "wait145,cross,wait850",
                                  "--fast", "--shot-frame", str(frames), "--shot", root / "end.png"],
                                 env=env, cwd=root, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180)
            speed = re.search(rb"run step 30 car 0: .*? at ([-.0-9]+) km/h", run.stdout)
            if (run.returncode or not speed or (float(speed[1]) > 1) != rolling or
                    (handover and b"the player's car takes the line" not in run.stdout)):
                raise RuntimeError(f"Unexpected start for {setup}\n" + run.stdout.decode(errors="replace"))

        check("event=arcade:tsukuba,car=ka_01,start_type=standing", False)
        check("event=arcade:tsukuba,car=ka_01,start_type=default", True)
        # The generic 400 m run-up can leave the automatic driver stuck at a hairpin before the line.
        check("event=arcade:grandcanyon,car=impreza_wrc_03,start_type=rolling", True, handover=True)
        check("page=custom,course=tsukuba,car=ka_01,grid=ka_01:1,start_type=standing,save=Grid", False)
        check("race=Grid", False)


if __name__ == "__main__":
    main()
