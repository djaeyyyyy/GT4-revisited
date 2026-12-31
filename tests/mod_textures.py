#!/usr/bin/env python3
"""Check when Settings lists a disabled PCSX2 pack and refreshes its saved list."""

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
    app = args.build.absolute() / "gt4r"
    disc = args.disc.resolve(strict=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("GT3R_", "GT4R_"))}
    env.update(SDL_AUDIODRIVER="dummy", GT4R_NET_LOOPBACK="1", GT4R_WINDOW="960x540")

    with tempfile.TemporaryDirectory() as tmp:
        data = Path(tmp) / "data"
        env["GT4R_DATA_DIR"] = str(data)
        mod = data / "mods" / "check"
        mod.mkdir(parents=True)
        pack = Path(tmp) / "pack"
        pictures = pack / "replacements"
        pictures.mkdir(parents=True)
        (mod / "mod.ini").write_text(f"[mod]\npcsx2_folder = {pack}\n")
        (data / "config.ini").write_text("[mods]\ncheck = off\n")
        listing = mod / "pcsx2-pictures.txt"

        def settings(keys):
            run = subprocess.run([app, disc, "--screen", "settings", "--fast", "--keys", keys + ",wait90,quit",
                                  "--shot-frame", "99999", "--shot", data / "unused.png"],
                                 cwd=tmp, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
            if run.returncode:
                raise RuntimeError(run.stdout.decode(errors="replace")[-2000:])

        # Listing only needs the filenames. Opening Settings alone leaves the pack untouched.
        (pictures / "1a2b-00000014.png").touch()
        settings("wait10")
        assert not listing.exists(), "disabled pack listed at startup"
        settings("wait10,l1")
        assert listing.is_file() and "1a2b-00000014.png" in listing.read_text(), "Mods page missed the pack"

        # Enable the only mod. Its saved list is now stale and should update without a restart.
        (pictures / "3c4d-00000014.png").touch()
        settings("wait10,l1")
        assert "3c4d-00000014.png" not in listing.read_text(), "disabled pack refreshed before enable"
        # Down stops at the last row (our only mod), regardless of the controls above it.
        settings("wait10,l1,wait10," + "down," * 16 + "right")
        assert "check = on" in (data / "config.ini").read_text().splitlines(), "did not enable the pack"
        assert "3c4d-00000014.png" in listing.read_text(), "enabling the pack left its saved list stale"

    print("Passed disabled pack startup, Mods page and refresh on enable")


if __name__ == "__main__":
    main()
