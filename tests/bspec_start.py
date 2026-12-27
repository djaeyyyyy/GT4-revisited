#!/usr/bin/env python3
"""Check B-spec's opening camera on a standing grid, a rolling start and a race with no countdown."""

import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path, help="Gran Turismo 4 retail disc")
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    app = args.build.absolute() / "gt4r"
    disc = args.disc.resolve(strict=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("GT3R_", "GT4R_"))}
    env.update(SDL_AUDIODRIVER="dummy", GT4R_NET_LOOPBACK="1", GT4R_WINDOW="640x480")

    with tempfile.TemporaryDirectory() as tmp:
        data = Path(tmp)
        env["GT4R_DATA_DIR"] = tmp

        def opening(mode, course="new_fisco_gt", start="course"):
            env["GT4R_RACE"] = f"course={course},car=gt_one_race_exxon_99,cars=6,start={start},{mode}"
            # --shot fixes the step per frame. RaceWorld logs the car and eye on the sixth frame of the view.
            run = subprocess.run([app, disc, "--screen", "race", "--fast", "--shot-frame", "60", "--shot", data / "start.png"],
                                 cwd=tmp, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
            if run.returncode:
                raise RuntimeError(run.stdout.decode(errors="replace")[-2000:])
            log = (data / "gt4r.log").read_text(errors="replace")
            match = re.search(r"Drive: the car at \(([^)]+)\) heading .*?, eye \(([^)]+)\)", log)
            assert match, log[-2000:]
            return match.groups()

        # At Fuji the player starts in sixth. A-spec opens over pole, B-spec and replay over the player's car.
        driver_car, driver_eye = opening("bspec=0")
        bspec_car, bspec_eye = opening("bspec=1")
        replay_car, replay_eye = opening("bspec=1,replay=120")
        assert driver_car == bspec_car == replay_car, (driver_car, bspec_car, replay_car)
        assert bspec_eye == replay_eye, f"B-spec should open like replay ({bspec_eye=}, {replay_eye=})"
        assert bspec_eye != driver_eye, f"A-spec should open over the grid ({driver_eye=})"

        # Without a grid hold, B-spec goes straight to the course's TV camera.
        for course, start in (("tsukuba", "course"), ("new_fisco_gt", "none")):
            tv = opening("drive=auto,view=tv", course, start)
            bspec = opening("bspec=1", course, start)
            assert bspec == tv, f"{course=} {start=} {bspec=} {tv=}"

    print("B-spec start cameras passed on Fuji and Tsukuba")


if __name__ == "__main__":
    main()
