#!/usr/bin/env python3
"""Compare batched gt4tool queries with separate calls on a retail or Prologue disc."""

import argparse
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path)
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    tool = args.build / "gt4tool"

    def run(command, *values, status=0):
        result = subprocess.run([tool, command, args.disc, *values], capture_output=True)
        if result.returncode != status:
            raise RuntimeError(f"{command} {values}: expected exit {status}, got {result.returncode}: {result.stderr!r}")
        return result.stdout

    def compare(command, batch, singles, status=0):
        if run(command, *batch, status=status) != b"".join(singles):
            raise RuntimeError(f"{command} {batch}: batch output differs")

    folders = [s.strip().decode() for s in run("ls").splitlines() if s.endswith(b"/")]
    tables = [s.split()[0].decode() for s in run("db").splitlines() if b" rows x " in s]
    cars = [s.split()[0].decode() for s in run("cardb", "list").splitlines()[1:] if s.strip()]
    if min(map(len, (folders, tables, cars))) < 2:
        raise RuntimeError("expected two folders, tables and cars on the disc")

    dirs = [folders[1], folders[0], folders[1]]
    compare("ls", dirs, [run("ls", d) for d in dirs])
    first, second = tables[:2]
    compare("db", ["--batch", "2", second, first, second], [run("db", t, "2") for t in (second, first, second)])
    compare("db", ["--batch", "0", first], [b""])
    compare("db", ["--batch", "1", "_missing_", first], [run("db", first, "1")], status=1)
    for limit in ("-1", "1x", "", "1" * 50):
        run("db", "--batch", limit, first, status=2)
    run("db", "--batch", "1", status=2)

    first, second = cars[:2]
    for mode in ("specs", "curve", "parts", "events", "all"):
        single = [] if mode == "all" else [mode]
        a, b = (run("cardb", car, *single) for car in (first, second))
        compare("cardb", ["--batch", mode, second, first, second], [b, a, b])
    compare("cardb", ["--batch", "specs", "_missing_", first],
            [run("cardb", "_missing_", "specs", status=1), run("cardb", first, "specs")], status=1)
    run("cardb", "--batch", "unknown", first, status=2)
    run("cardb", "--batch", "specs", status=2)


if __name__ == "__main__":
    main()
