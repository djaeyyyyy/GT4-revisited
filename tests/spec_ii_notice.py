#!/usr/bin/env python3
"""Exercise the first-use notice with three discs and disposable app data."""

import argparse
import configparser
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("spec", type=Path, help="Spec II 1.10")
    parser.add_argument("beta", type=Path, help="US online public test")
    parser.add_argument("retail", type=Path, help="US retail")
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    app = args.build.absolute() / "gt4r"
    spec, beta, retail = (p.resolve(strict=True) for p in (args.spec, args.beta, args.retail))
    env = {k: v for k, v in os.environ.items() if not k.startswith(("GT3R_", "GT4R_"))}
    env.update(GT4R_DISC_NOTICE="1", SDL_AUDIODRIVER="dummy", GT4R_NET_LOOPBACK="1", GT4R_WINDOW="960x540")

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        data = root / "data"
        data.mkdir()
        config = data / "config.ini"
        env.update(GT4R_DATA_DIR=str(data), TMPDIR=tmp)

        def run(disc, keys, expected, last=None, *, touch=False):
            with tempfile.TemporaryDirectory(dir=root) as shots:
                p = subprocess.run([app, disc, "--keys", keys + ",wait15,shot:end,wait3,quit",
                                    "--fast", "--shot-frame", "9999999", "--shot", Path(shots) / "unused.png"],
                                   env=dict(env, GT4R_TOUCH="1" if touch else "0"), cwd=root,
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
                if p.returncode:
                    raise RuntimeError(p.stdout.decode(errors="replace")[-2000:])
                settings = configparser.ConfigParser(interpolation=None)
                settings.read(config)
                assert Path(settings.get("game", "disc")).resolve() == (last or disc), keys
                assert settings.get("game", "spec_ii_notice", fallback=None) == expected, keys
                return {f.stem: f.read_bytes() for f in Path(shots).glob("*.png")}

        # A press carried over from selecting the disc must not accept before the first render.
        # Closing the game, backing out, Start and clicks outside the button do not acknowledge.
        first = run(spec, "cross,wait15,shot:first,circle,start,triangle,click:8:8", None)
        notice = first["first"]
        assert notice == first["end"]
        agreed = run(spec, "wait15,shot:before,cross", "agreed")
        assert agreed["before"] == notice
        assert agreed["end"] != notice
        assert run(spec, "wait15", "agreed")["end"] != notice

        # The older informational page stored "seen" without asking the player to agree.
        # Scripted clicks use the active menu's coordinates. At 16:9 the desktop
        # canvas is 928 x 522 and the simulated phone's is 640 x 360.
        for touch, button in ((False, "769:470"), (True, "544:325")):
            config.write_text("[game]\nstart = hub\nspec_ii_notice = seen\n")
            shown = run(spec, "wait15,shot:before,click:90:230", "seen", touch=touch)
            assert shown["before"] == shown["end"]  # Clicking the body must not agree.
            if not touch:
                assert shown["end"] == notice
            clicked = run(spec, f"wait15,shot:before,click:{button}", "agreed", touch=touch)
            assert clicked["before"] == shown["end"]
            assert clicked["end"] != clicked["before"]

        # The online public test and the mod share a serial. Only one gets the notice.
        config.write_text("[game]\nstart = hub\n")
        for disc in (retail, beta):
            assert run(disc, "wait15,cross", None)["end"] != notice
        switch = run(retail, f"wait15,drop:{spec},wait20,shot:mod,cross,wait20,shot:hub,"
                     f"drop:{beta},wait20,shot:beta,drop:{retail},wait20,shot:retail,drop:{spec}", "agreed", spec)
        assert switch["mod"] == notice
        for screen in ("hub", "beta", "retail", "end"):
            assert switch[screen] != notice, screen
        assert run(spec, "wait15", "agreed")["end"] != notice

    print("Passed first use, desktop and touch agreement, restart, prior notice, retail, beta and disc changes")


if __name__ == "__main__":
    main()
