"""Protect published binaries and validate the tag's package set before finalizing."""

import json
import os
from pathlib import Path
import subprocess
import sys

from release_gate import api, package_jobs

MAC = "gt4r-macos-arm64.zip"
OTHERS = {"gt4r-windows-x64.zip", "gt4r-windows-x64-vr.zip", "gt4r-linux-x86_64.tar.gz",
          "gt4r-linux-x86_64.AppImage", "gt4r-linux-arm64-vr.AppImage", "gt4r-android.apk",
          "gt4r-quest.apk"}


def check_tag(repo, tag):
    if api(repo, f"commits/refs/tags/{tag}")["sha"] != os.environ["GITHUB_SHA"]:
        raise SystemExit(f"Tag {tag} moved since this run started.")


def validate(files, mac_ready):
    expected = OTHERS | ({MAC} if mac_ready else set())
    if files != expected:
        raise SystemExit(f"Unexpected release files: {sorted(files ^ expected)}")
    if not mac_ready:
        print("::warning::Mac package pending GitHub capacity. Re-run the Mac package job on this tag.")


def check_published(assets, manifest):
    # Match the already shipped files against their original checksums before
    # adding anything. Only the absent Mac ZIP may be uploaded after publication.
    digests = {a["name"]: a["digest"] for a in assets if a["name"].startswith("gt4r-")}
    if digests.keys() != OTHERS:
        raise SystemExit("Expected all non-Mac files and no existing Mac ZIP.")
    expected = "".join(f"{digests[n].removeprefix('sha256:')}  {n}\n" for n in sorted(OTHERS))
    if manifest != expected:
        raise SystemExit("Published release files differ from SHA256SUMS.")


def upload(repo, tag, filename):
    info = json.loads(subprocess.check_output([
        "gh", "release", "view", tag, "--repo", repo, "--json", "isDraft,assets,isImmutable"
    ]))
    options = ["--clobber"]
    if not info["isDraft"]:
        if (filename != MAC or info["isImmutable"] or os.environ["GITHUB_EVENT_NAME"] != "push"
                or os.environ["GITHUB_REF"] != f"refs/tags/{tag}" or int(os.environ["GITHUB_RUN_ATTEMPT"]) < 2):
            raise SystemExit("Only a missing Mac package can be added on a published tag retry.")
        check_tag(repo, tag)
        manifest = subprocess.check_output([
            "gh", "release", "download", tag, "--repo", repo, "--pattern", "SHA256SUMS", "--output", "-"
        ], text=True)
        check_published(info["assets"], manifest)
        options = []
    subprocess.run(["gh", "release", "upload", tag, filename, "--repo", repo, *options], check=True)


if __name__ == "__main__":
    repo = os.environ["GITHUB_REPOSITORY"]
    if sys.argv[1] == "upload":
        upload(repo, os.environ["RELEASE_TAG"], sys.argv[2])
    elif sys.argv[1] == "validate":
        check_tag(repo, os.environ["TAG"])
        jobs = api(repo, f"actions/runs/{os.environ['GITHUB_RUN_ID']}/jobs?per_page=100")["jobs"]
        validate({p.name for p in Path("assets").glob("gt4r-*") if p.is_file() and p.stat().st_size},
                 package_jobs(repo, jobs))
    else:
        raise SystemExit("Expected upload or validate")
