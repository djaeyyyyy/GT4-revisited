#!/usr/bin/env python3
"""Check B-spec Display, car selection and the Race Monitor with a GT4 retail disc."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path, help="Gran Turismo 4 retail disc")
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    app = args.build.resolve() / "gt4r"
    disc = args.disc.resolve(strict=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("GT3R_", "GT4R_"))}
    env.update(SDL_AUDIODRIVER="dummy", GT4R_NET_LOOPBACK="1", GT4R_WINDOW="640x480")

    def capture(settings, keys):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            race = f"course=new_fisco_gt,car=gt_one_race_exxon_99,bspec=1,{settings}"
            run = subprocess.run([app, disc, "--screen", "race", "--headless", "--fast", "--keys", keys + ",quit",
                                  "--shot-frame", "999999", "--shot", root / "unused.png"],
                                 cwd=root, env=dict(env, GT4R_DATA_DIR=tmp, GT4R_RACE=race),
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
            if run.returncode:
                raise RuntimeError(run.stdout.decode(errors="replace")[-2000:])
            return {f.stem: f.read_bytes() for f in root.glob("*.png")}

    # Compare the same simulation frames with the HUD disabled. Switching cars must not
    # bring back the name strip, and R2 inside the monitor must not change the live setting.
    keys = ("wait55,shot:on,r2,wait5,shot:off,up,wait5,shot:other,down,wait5,shot:back,"
            "r1,wait8,shot:monitor,r2,wait3,r1,wait5,shot:closed,r2,wait8,shot:restored")
    toggled = capture("cars=6,start=none", keys)
    clean = capture("cars=6,start=none,hud=0", keys)
    # Square is unused in B-spec and takes the same number of frames as an R2 press.
    visible = capture("cars=6,start=none", keys.replace("r2", "square"))
    for frame in ("off", "other", "back", "closed", "monitor"):
        assert toggled[frame] == clean[frame], frame
    for frame in ("on", "restored"):
        assert toggled[frame] == visible[frame], frame
        assert toggled[frame] != clean[frame], frame

    # During the standing start the grid stays still. Down from 32nd wraps to first,
    # Up returns to the same car and Cross swaps the map for the timing columns.
    shots = capture("cars=32,start=8", "wait35,r1,wait5,shot:last,down,wait2,shot:first,"
                    "up,wait2,shot:wrapped,cross,wait2,shot:timing,cross,wait2,shot:again")
    assert shots["last"] == shots["wrapped"] == shots["again"]
    assert len({shots["first"], shots["last"], shots["timing"]}) == 3
    print("B-spec Display, car selection and Race Monitor passed")


if __name__ == "__main__":
    main()
