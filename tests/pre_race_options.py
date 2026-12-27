#!/usr/bin/env python3
"""Check changes made in Options from an Arcade grid on a retail Gran Turismo 4 disc."""

import argparse
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
from typing import NamedTuple
import zlib


# Start a short run and choose Exit on the pause page to return to the same grid.
FIRST_RUN = "cross,wait115,start,wait90,down,wait25,down,wait25,cross,wait150"
# Wrap around from A-spec to Options and back, with or without the replay buttons.
OPTIONS = "left,left,cross,wait75"
DRIVE = "triangle,wait45,cross,wait110,right,right,cross,wait210"
# Open Screen, accept the prompt and choose the second camera slot on Views & replays.
VIEWS = ("right,right,cross,wait45,cross,wait35,"
         "r1,r1,r1,down,down,down,cross,wait20")
BACK = "triangle,triangle,wait20"
# In Quick Tune, turn both aids off and choose manual, then open Options.
TUNE = ("right,right,cross,wait85,down,down,cross,wait30,up,up,cross,wait32,down,cross,wait28,"
        "down,cross,wait33,down,down,down,down,cross,wait85,right,cross,wait75")
# Race > Transmission to AT, then Arcade > Race laps from 2 to 4 and Driving assists to TCS & ASM.
RULES = ("cross,wait45,cross,wait30,up,cross,wait30,up,cross,wait62,down,cross,wait55,"
         "cross,wait36,right,right,cross,wait38,down,down,cross,wait32,down,down,cross,wait32,"
         "up,up,up,cross,wait62")


class Run(NamedTuple):
    laps: int
    automatic: bool = True
    asm: bool = True
    tcs: bool = True


def replay_setup(path):
    def skip_string(data):
        return data[4 + int.from_bytes(data[:4], "little"):]

    # GT4RRPL2 (race/replay_file.cpp) puts the lap count after three length-prefixed strings.
    replay = path.read_bytes()
    if replay[:8] != b"GT4RRPL2":
        raise RuntimeError("Unexpected replay format")
    data = zlib.decompress(replay[16:])
    for _ in range(3):
        data = skip_string(data)
    laps = int.from_bytes(data[:4], "little")
    # Read the actual driver's setup from the embedded world record (app/world_record.cpp, put_setup
    # and put_entry). Skip the course, entry count, car label, paint and grid place, then the pedal style.
    world = zlib.decompress(data[data.index(b"GT4RWREC") + 20:])
    entries = skip_string(world)[4:]
    automatic, asm, tcs = struct.unpack_from("<?4x??", skip_string(entries), 8)
    return Run(laps, automatic, asm, tcs)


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
        env.update(GT4R_DATA_DIR=tmp, GT4R_WINDOW="800x450", GT4R_NET_LOOPBACK="1", SDL_AUDIODRIVER="dummy")
        (root / "config.ini").write_text("[custom_camera1]\nid = 1\nname = Camera 1\n")

        def check(view, change, expected_views, expected_run):
            # Save a replay far enough into the run that the short first run can't trigger it.
            env["GT4R_RACE"] = ("course=highspeedring,car=mr2_spyder_v_02,cars=2,opponents=trueno_gt_apex_83,"
                                f"race=sample_entry_6,menus=single_race,start=none,view={view},laps=7,save=150")
            keys = f"wait90,{change},{DRIVE}," + "select," * len(expected_views) + "wait5,quit"
            run = subprocess.run([app, disc, "--screen", "race", "--keys", keys, "--fast",
                                  "--shot-frame", "9999999", "--shot", root / "unused.png"],
                                 env=env, cwd=root, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300)
            views = [int(v) for v in re.findall(rb"Drive: the view now (-?\d+)", run.stdout)]
            saves = list(root.rglob("*.gt4rrep"))
            saved = [replay_setup(path) for path in saves]
            if run.returncode or views != expected_views or saved != [expected_run]:
                raise RuntimeError(f"Expected views {expected_views} and {expected_run}, got {views} and {saved}\n"
                                   + run.stdout[-2000:].decode(errors="replace"))
            saves[0].unlink()

        # Save Camera 2 in the editor. Camera 1 stays selected and Change View reaches Camera 2 immediately.
        check(1001, f"{FIRST_RUN},{OPTIONS},{VIEWS},right,start,wait20,{BACK}", [1002, 0, 1, 6, 1001], Run(7))
        # Changing the options back to automatic and both aids must override Quick Tune.
        check(1, f"{TUNE},{RULES}", [], Run(4))
        # Disabling the selected camera falls back to in-car (0) and preserves Quick Tune and the chosen seven laps.
        check(1002, f"{TUNE},{VIEWS},down,left,{BACK}", [1, 6, 1001, 0], Run(7, automatic=False, asm=False, tcs=False))

    print("Passed pre-race camera creation, selection, disabling, laps, transmission and assists")


if __name__ == "__main__":
    main()
