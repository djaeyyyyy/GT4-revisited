#!/usr/bin/env python3
"""Check that a GT4 license test replay can be watched again after finishing naturally."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile


# Start B-1 with no grid hold, drive past the 2 s minimum so Replay is offered, then Exit to the license page.
RUN_TEST = "wait90,cross,wait30,gas=1,wait210,release,start,wait30,down,wait10,down,wait10,down,wait10,cross,wait120"
# Watch Replay #1 to its natural end (returns to the license page with Replay still focused), then launch Replay #2 and #3.
REPLAY_THREE_TIMES = (
    "right,wait20,cross,wait120,shot:replay1,wait80,shot:replay1_track,"
    "wait320,shot:after_replay1,"
    "cross,wait120,shot:replay2,wait80,shot:replay2_track,"
    "wait320,shot:after_replay2,"
    "cross,wait120,shot:replay3,wait80,shot:replay3_track"
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path, help="Gran Turismo 4 disc (retail or Spec II)")
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    app = args.build.resolve() / "gt4r"
    disc = args.disc.resolve(strict=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("GT3R_", "GT4R_"))}
    env.update(
        SDL_AUDIODRIVER="dummy",
        GT4R_NET_LOOPBACK="1",
        GT4R_WINDOW="640x360",
        GT4R_RACE="course=testcourse_100m,car=demio_glx_99,race=l0b0001,menus=license,start=none",
    )

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root / "config.ini").write_text("[game]\nspec_ii_notice = agreed\n")
        run = subprocess.run(
            [app, disc, "--screen", "race", "--headless", "--fast",
             "--keys", f"{RUN_TEST},{REPLAY_THREE_TIMES},quit",
             "--shot-frame", "999999", "--shot", root / "unused.png"],
            cwd=root, env=dict(env, GT4R_DATA_DIR=tmp),
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180,
        )
        if run.returncode:
            raise RuntimeError(run.stdout.decode(errors="replace")[-2000:])
        shots = {f.stem: f.read_bytes() for f in root.glob("*.png")}

    assert shots["replay1"] != shots["after_replay1"], "Replay #1 did not leave the license page"
    assert shots["replay2"] == shots["replay1"], "Replay #2 did not restart after Replay #1 ended naturally"
    assert shots["replay3"] == shots["replay1"], "Replay #3 did not restart after Replay #2 ended naturally"
    for n in (1, 2, 3):
        assert shots[f"replay{n}_track"] != shots[f"replay{n}"], f"Replay #{n} did not advance past the title card"
    print("License replay restart passed (replayed 3 times after natural end)")


if __name__ == "__main__":
    main()
