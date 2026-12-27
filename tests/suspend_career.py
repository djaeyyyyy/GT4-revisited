#!/usr/bin/env python3
"""Check a career through the app with disposable saves on US retail or Spec II 1.10."""

import argparse
import itertools
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


# Use the game's own pages. A Ford GT runs in B-spec, with the monitor switched to 3x partway through.
RETAIL = (
    "down,wait55,right,wait75,cross,wait300,cross,wait140,cross,wait320,cross,wait205,"
    "cross,wait690,right,wait54,cross,wait2250"
)
SPEC_II = (
    "select,wait75," + "up,wait25," * 3 + "cross,wait110," + "up,wait25," * 9 +
    "cross,wait300,cross,wait160,r1,wait280,cross,wait210,r1,wait80,cross,wait80,right,wait50,"
    "cross,wait60,down,wait45,cross,wait360,cross,wait620,right,wait75,cross,wait570,right,wait30,"
    "right,wait30,triangle,wait1700"
)
SUSPEND = "start,wait120,down,wait48,cross,wait120,cross,wait670"
RESUME = "wait150,down,wait32,cross,wait135,cross,wait650,cross,wait30"
MONITOR = "wait1260,r1,wait100,l1=1,wait8,right,wait22,right,wait22,release,wait150"
LEAVE = "cross,wait660,triangle,wait910,triangle,wait390,triangle,wait560"


def samples(logs):
    for log in logs:
        for car in re.finditer(rb"Drive: run step \d+ (car [^\r\n]+)", log):
            yield car[1]


def check_coffee_break(args, tmp, save, drive):
    # IB's Coffee Break, holding the accelerator. Pause with five scored cones
    # and the sixth already struck but due for judgment on the following step.
    start = (
        "wait480,start,wait700,down,wait100,cross,wait710,right,wait95,cross,wait590,"
        + "right,wait65," * 4 + "down,wait65," * 4 + "cross,wait620,cross=1"
    )
    pause = "start,wait100,release,wait20,down,wait48,down,wait48,cross,wait120,wait1,cross,wait670"
    resume = "wait150,down,wait32,cross,wait135,cross,wait650,wait1,cross=1"
    first, second = tmp / "control", tmp / "restarted"
    save("progress", first / "spec-ii" if args.spec_ii else first, "License", "5000000")
    shutil.copytree(first, second)
    print("Driving the IB Coffee Break and suspending during a cone contact", flush=True)
    control = drive(first, "game", start, "wait949")
    before = drive(second, "game", start, "wait761", pause)
    if not list(second.rglob("race.gt4suspend")):
        raise RuntimeError("Coffee Break did not suspend")
    after = drive(second, "hub", resume, "wait216")

    def counts(log):
        return [(int(n), int(step)) for n, step in re.findall(rb"Drive: cone count (\d+)/100 at step (\d+)", log)]

    expected, left, right = map(counts, (control, before, after))
    if ([n for n, _ in expected] != list(range(1, 13)) or len(left) != 5 or
            not right or right[0] != (6, 744) or left + right != expected):
        raise RuntimeError(f"Coffee Break scores differ {expected} vs {left} + {right}")
    # US retail also shows a demonstration while the Start page is up.
    count = compare_runs(control, [before, after])
    if count < 937 or sum(1 for _ in samples([after])) != 194:
        raise RuntimeError(f"Incomplete Coffee Break drive ({count} samples)")
    print(f"PASS  {count} car samples, five scored before suspend, sixth at step 744, all 12 counts matched")


def check_license(args, tmp, run, save, drive):
    start = "wait480,start,wait700,down,wait100,cross,wait300,cross,wait320,cross,wait650"
    pause = "start,wait100,release,wait20,down,wait48,down,wait48,cross,wait120,wait1,cross,wait670"
    resume = "wait150,down,wait32,cross,wait135,cross,wait650,wait1"
    finish = (
        "wait1,release,square=1,wait195,release,wait380,wait1,down,wait40,cross,wait340,wait1,"
        "right,wait55,right,wait55,right,wait55,wait1,cross,wait350,wait1,cross,wait130,wait1,cross,wait180,wait1,cross,wait330"
    )
    first, second = tmp / "control", tmp / "restarted"
    slot = second / "spec-ii"
    card = slot / "memorycard"
    save("progress", tmp / "start", "GT4R", "5000000")
    for home in (first, second):
        shutil.copytree(tmp / "start", home / "spec-ii")
    print("Driving B-1 and saving a best run", flush=True)
    control = drive(first, "game", start, "cross=1,wait985", finish)
    before = drive(second, "game", start, "cross=1,wait720,wait1", pause)
    if not list(second.rglob("race.gt4suspend")):
        raise RuntimeError("B-1 did not suspend")
    # Leave a different career selected at the library. Only the original save may receive the result.
    save("progress", tmp / "other", "Other", "12345678")
    other = slot / "games/0002"
    shutil.copytree(tmp / "other/memorycard", other)
    (slot / "games/current-BASCUS-97436").write_text("games/0002\n")
    after = drive(second, "hub", resume, "cross=1,wait292", finish)
    def files(folder):
        return {f.relative_to(folder): f.read_bytes() for f in folder.rglob("*") if f.is_file()}
    if files(other) != files(tmp / "other/memorycard"):
        raise RuntimeError("Resume changed the other career")
    count = compare_runs(control, [before, after])
    result = save("diff", tmp / "start/memorycard", card)
    for text in ("menu page: TopRoot | LicenseDetailRoot", "rank 2 time (ms): 359999999 | 10099", "rank 2 result: 15 | 9"):
        if text not in result:
            raise RuntimeError("Missing B-1 result or menu\n" + result[:1000])
    diff = save("diff", first / "spec-ii/memorycard", card)
    # Only the real date and the wall-clock-dependent pass code can vary between the two rankings.
    allowed = ("license unit 0 rank 2 date:", "license unit 0 rank 2 pass code differs")
    changes = [s for s in diff.splitlines() if s.startswith(allowed)]
    spans = re.findall(r"payload 0x([0-9A-F]+) \.\. 0x([0-9A-F]+) differs:", diff)
    if (f"{len(changes)} differences" not in diff.splitlines() or f"payload: {len(spans)} ranges differ" not in diff.splitlines()
            or not all(0x26C50 <= int(lo, 16) < int(hi, 16) <= 0x26C54 or 0x26C55 <= int(lo, 16) < int(hi, 16) <= 0x26C75
                       for lo, hi in spans)):
        raise RuntimeError("Unexpected saved data difference\n" + diff[:1300])
    print(f"PASS  {count} car samples, B-1 gold in 10.099, other career unchanged", flush=True)

    # Execute the supplied disc's own step to the finish. A shortened recording may still list in the menu.
    folders = list(card.glob("BASCUS-97436B*"))
    if len(folders) != 1:
        raise RuntimeError("Expected one best run")
    replay = folders[0] / folders[0].name
    log = run([args.build / "gt4r_diff", args.disc, "floats", "replays", replay, "run"])
    for text in (b"frames 1618", b"10099 ms (recorded 10099 ms)", b"first bit apart at step -1"):
        if text not in log:
            raise RuntimeError(log[-1400:].decode(errors="replace"))
    print("PASS  complete control stream and exact car comparison through the finish", flush=True)

    # Load that file in a fresh game. Stand still while the ghost drives, then repeat with a restart mid-test.
    load = ("right,wait70,right,wait70,cross,wait380,cross,wait300,left,wait70,left,wait70,cross,wait715")
    for folder in ("normal", "paused"):
        home = tmp / folder
        shutil.copytree(tmp / "start", home / "spec-ii")
        shutil.copytree(folders[0], home / "spec-ii/memorycard" / folders[0].name)
    normal = drive(tmp / "normal", "game", start, load, "wait500")
    paused = drive(tmp / "paused", "game", start, load, pause)
    shutil.copytree(tmp / "paused", tmp / "retry")
    continued = drive(tmp / "paused", "hub", resume, "cross,wait500")
    end = rb"Drive: the ghost's lap over at ([^\r\n]+)"
    expected, actual = re.search(end, normal), re.search(end, continued)
    if (not expected or not actual or actual[1] != expected[1] or b"ghost's lap of 10099 ms starts" not in paused
            or re.search(end, paused) or b"ghost's lap of" in continued):
        raise RuntimeError("A loaded ghost did not continue from the checkpoint")
    retry = drive(tmp / "retry", "hub", resume, "down,wait48,cross,wait1260")
    repeated = re.search(end, retry)
    if not repeated or repeated[1] != expected[1] or b"ghost's lap of 10099 ms starts" not in retry:
        raise RuntimeError("Retry lost the visit's ghost")
    print("PASS  loaded ghost finished in the same place after Continue and Retry")


def compare_runs(control, logs):
    for log in [control, *logs]:
        if not next(samples([log]), None):
            raise RuntimeError("No race steps in a run\n" + log[-1400:].decode(errors="replace"))
    count = 0
    for count, (before, after) in enumerate(itertools.zip_longest(samples([control]), samples(logs)), 1):
        if before != after:
            raise RuntimeError(f"Car sample {count} differs {before!r} vs {after!r}")
    return count


def check_championship(tmp, save, drive):
    # The US Tuning Car Grand Prix. Start both visits from the map, leave the series on
    # the card between races and take it up again at Fuji, with the same opponents.
    continuous, resumed = tmp / "continuous", tmp / "resumed"
    continuous.mkdir()
    save("progress", continuous, "Driver", "5000000", "cars=r34_gtr_v2_nur_02,ford_gt_05,panda_super_ie_90",
         "lists=", "completion=0", "driven=r34_gtr_v2_nur_02", "bspec=0", "bspec_courses=0")
    shutil.copytree(continuous, resumed)
    cards = [d / "memorycard" for d in (continuous, resumed)]
    hall = ("wait480,start,wait700,down,wait55,right,wait70,right,wait62,down,wait50,"
            "up,wait50,up,wait54,right,wait72,cross")
    starts = (
        "wait302,down,wait52,cross,wait177,cross,wait360,cross,wait205,cross,wait690,"
        "right,wait58,cross,wait710,right,wait45,right,wait50,wait930",
        "wait350,cross,wait680,right,wait58,cross,wait1500,right,wait45,right,wait50,wait300",
    )
    finish = "wait740,r1,wait100,l1=1,wait8,right,wait22,right,wait22,release,wait150,wait3150,wait3520,wait2120,wait1330"
    leave = "cross,wait680,triangle,wait160,cross,wait1000,wait640"
    field = None
    for race, start in enumerate(starts, 1):
        print(f"Running Tuning Car Grand Prix race {race} with and without a cold resume", flush=True)
        end = ",".join((finish, "wait1300" if race == 2 else "wait5", leave))
        control = drive(continuous, "game", hall, start, end)
        logs = [drive(resumed, "game", hall, start, SUSPEND), drive(resumed, "hub", RESUME, end)]
        count = compare_runs(control, logs)
        state = save("show", cards[0])
        entries = re.findall(r"^  entry (\d+) ([0-9A-F]{16} \S+ paint \d+) points (\d+)$", state, re.M)
        points = [int(e[2]) for e in entries]
        cars = [e[1] for e in entries]
        if (f"championship pr_tuning_0500, completed {race} of 5" not in state or
                not re.search(rf"credits {5000000 + 500 * race},.*game day {19 + race}\)", state) or
                len(entries) != 6 or any(not c.startswith("00000026") for c in cars[1:]) or
                (field is not None and field != cars) or sum(points) != 26 * race or points[0] != race):
            raise RuntimeError("Unexpected championship progress\n" + state[:950])
        field = cars
        diff = save("diff", *cards)
        if "payload: 0 ranges differ" not in diff.splitlines() or "0 differences" not in diff.splitlines():
            raise RuntimeError(diff[:2000])
        print(f"PASS  {count} car samples, standings {points}, equal decoded saves and payloads", flush=True)


def check(args, tmp):
    # Ignore inherited test switches, especially forced inputs and per-step resync.
    env = {k: v for k, v in os.environ.items() if not k.startswith(("GT4R_", "GT3R_"))}
    env.update(SDL_AUDIODRIVER="dummy", GT4R_NET_LOOPBACK="1", GT4R_WINDOW="960x540",
               GT4R_DATA_DIR=str(tmp), GT4R_RUN_LOG="1")

    def run(command, **options):
        r = subprocess.run(command, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=600, **options)
        if r.returncode:
            raise RuntimeError(r.stdout[-3000:].decode(errors="replace"))
        return r.stdout

    def save(*params):
        return run([args.build / "gt4tool", "save", args.disc, *params]).decode(errors="replace")

    def drive(data, screen, *parts):
        env["GT4R_DATA_DIR"] = str(data)
        return run([args.build / "gt4r", args.disc, "--screen", screen, "--keys", ",".join((*parts, "wait5", "quit")),
                    "--fast", "--shot-frame", "9999999", "--shot", tmp / "unused.png"])

    if args.championship:
        return check_championship(tmp, save, drive)
    if args.coffee_break:
        return check_coffee_break(args, tmp, save, drive)
    if args.license:
        # Set up our car independently of the disc program's initial simulation state.
        env["GT4R_FLOATS_OWN"] = env["GT4R_FLOATS_OURS"] = "1"
        return check_license(args, tmp, run, save, drive)

    continuous, resumed = tmp / "continuous", tmp / "resumed"
    folder = Path("spec-ii") if args.spec_ii else Path()
    first = continuous / folder
    first.mkdir(parents=True)
    if args.spec_ii:
        save("progress", first, "GT4R", "5000000")
        event, finish = SPEC_II, "wait2400,wait1810,wait2050,wait1000"
        credits, day = 5006000, 197
    else:
        save("progress", first, "RaceCheck", "3000000", "cars=ford_gt_05,panda_super_ie_90,rx8_03,impreza_wrx_sti_02,nsx_r_02",
             "lists=", "licenses=", "completion=0", "driven=ford_gt_05", "bspec=0", "bspec_courses=0")
        save("add-cars", first / "memorycard", "rx7_r_br_01@20:3@14:4@18:1@8:3@11:3@19:2@24:4", "ford_gt_05")
        event, finish = RETAIL, "wait880,wait870,wait1710,wait700"
        credits, day = 3000300, 6
    shutil.copytree(continuous, resumed)
    start = "wait480,start,wait700," + event
    end = ",".join((MONITOR, finish, LEAVE))
    print("Running uninterrupted", flush=True)
    control = drive(continuous, "game", start, end)
    print("Suspending and starting a fresh process", flush=True)
    logs = [drive(resumed, "game", start, SUSPEND)]
    if args.twice:
        logs.append(drive(resumed, "hub", RESUME, "wait780", SUSPEND))
    logs.append(drive(resumed, "hub", RESUME, end, "wait600" if args.twice else "wait5"))
    count = compare_runs(control, logs)
    cards = [first / "memorycard", resumed / folder / "memorycard"]
    for card in cards:
        state = save("show", card)
        if not re.search(rf"credits {credits},.*game day {day}\)", state):
            raise RuntimeError("Unexpected award or date\n" + state[:320])
        if not args.spec_ii and not re.search(r" +5 rx7_r_br_01 .*\(record\)", state):
            raise RuntimeError("Lost parked RX-7 tuning")
    diff = save("diff", *cards)
    if "payload: 0 ranges differ" not in diff.splitlines() or "0 differences" not in diff.splitlines():
        raise RuntimeError(diff[:2000])
    print(f"PASS  {count} car samples, {credits} credits, day {day}, equal decoded saves and payloads")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path)
    parser.add_argument("--build", type=Path, default=Path("build"))
    parser.add_argument("--spec-ii", action="store_true", help="use Spec II's event menu and double race length")
    parser.add_argument("--coffee-break", action="store_true", help="check the IB cone count on US retail or with --spec-ii")
    parser.add_argument("--license", action="store_true", help="drive Spec II B-1 and verify a full best run with gt4r_diff")
    parser.add_argument("--championship", action="store_true", help="run two US Tuning Car Grand Prix races and check the saved field")
    parser.add_argument("--twice", action="store_true", help="suspend again after the first resume")
    with tempfile.TemporaryDirectory(prefix="gt4r-career-") as tmpdir:
        args = parser.parse_args()
        if args.coffee_break and (args.license or args.championship or args.twice):
            parser.error("--coffee-break is a separate IB license test")
        if args.championship and (args.spec_ii or args.license or args.twice):
            parser.error("--championship is a separate two-race test for US retail")
        if args.license and args.twice:
            parser.error("--twice applies to Sunday Cup")
        check(args, Path(tmpdir))
