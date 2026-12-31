#!/usr/bin/env python3
"""Compare starting-grid moves in one local lobby using pad actions, clicks and drags."""

import argparse
import configparser
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path)
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    app = args.build.resolve() / "gt4r"
    disc = args.disc.resolve(strict=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("GT3R_", "GT4R_"))}
    env.update(GT4R_NET_LOOPBACK="1", SDL_AUDIODRIVER="dummy", GT4R_WINDOW="960x540")

    # Six slots, first driver to fourth. The desktop and simulated phone use
    # different logical coordinates for the same 16:9 window.
    for touch, tab, first, fourth, near in (
        (False, "270:64", "64:128", "64:329", "64:316"),
        (True, "190:80", "72:127", "72:247", "72:237"),
    ):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            config = root / "config.ini"
            config.write_text("[online]\nserver =\nname = Host\n[online_cpu]\nopponents = 5\nplace = 1\n")
            # Visit both settings panels, the CPU page and a driver, then
            # enter the editor through the header with a click or tap.
            header = "425:78" if touch else "618:77"
            keys = [
                "wait45,up,cross,wait5,shot:pad_entry,triangle,left",
                "down,down,cross,right,triangle,right,cross,triangle,right,cross,triangle",
                "up,cross,triangle",
                f"click:{header},wait5,shot:tap_entry,right,down,shot:before",
                "cross,down,down,down,wait12,shot:pending,triangle,shot:cancel",
                "cross,down,down,down,cross,shot:pad",
                "left,left,left,shot:restored",
                f"click:{first},click:{fourth},shot:tap",
                f"drag:{fourth}:{first},shot:undo",
                f"mousedown:{first},move:{near},wait12,shot:near",
                f"move:{fourth},wait12,shot:held,mouseup:{fourth},shot:drag",
                f"drag:{fourth}:4:4,shot:outside",
                f"up,up,up,up,left,click:{tab},wait4,quit",
            ]
            result = subprocess.run([app, disc, "--host", "--headless", "--fast", "--keys", ",".join(keys),
                                     "--shot-frame", "99999", "--shot", root / "unused.png"],
                                    cwd=root, env=dict(env, GT4R_DATA_DIR=tmp, GT4R_TOUCH="1" if touch else "0"),
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
            if result.returncode:
                raise RuntimeError(result.stdout.decode(errors="replace")[-2000:])
            settings = configparser.ConfigParser(interpolation=None)
            settings.read(config)
            assert settings.getint("online", "laps") == 3
            assert settings.getint("online", "grid_order") == 1
            shots = {f.stem: f.read_bytes() for f in root.glob("*.png")}
            assert shots["pad_entry"] == shots["tap_entry"]
            assert len({shots["before"], shots["pending"], shots["pad"]}) == 3
            assert shots["before"] == shots["cancel"] == shots["restored"] == shots["undo"]
            # Both targets are in P4. The lifted row should follow the pointer within
            # that slot and match the pad preview once centered, before release.
            assert shots["held"] == shots["pending"]
            assert len({shots["near"], shots["held"], shots["drag"]}) == 3
            assert shots["pad"] == shots["tap"] == shots["drag"] == shots["outside"]
            print("Touch" if touch else "Desktop", "grid controls passed")


if __name__ == "__main__":
    main()
