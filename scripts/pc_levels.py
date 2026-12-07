#!/usr/bin/env python3
"""Smoke-test every level on the PC build: no crash and no bottomless fall.

Each level starts with CWOC_WARP, a fixed clock and the skip input for the
story scene, runs headless for --frames, and the script checks:

  - the game reaches --frames and does not print "crash: signal";
  - Crash's Y (the CWOC_DRAWHASH "dhs" lines) does not keep falling for
    --fall-run samples with a total drop over --fall-drop.

The second check catches regressions like the 2026-12 terrain scan stack
bound: on the Atlas-ball levels Crash left the floor and fell forever while
the process still exited normally.

Usage: scripts/pc_levels.py [--levels 0-37] [--frames 2000]
       [--bin build-pc/crashwoc] [--data DIR] [--jobs N]
       [--fall-drop 100] [--fall-run 5]
"""
import argparse
import concurrent.futures
import os
import pathlib
import re
import subprocess
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
SKIP_INPUT = "A@420-425,A@520-525,A@620-625"


def level_list(spec):
    out = []
    for part in spec.split(","):
        if "-" in part:
            a, b = part.split("-", 1)
            out.extend(range(int(a), int(b) + 1))
        elif part:
            out.append(int(part))
    return sorted(set(out))


def run_one(binary, data, level, frames, fall_drop, fall_run, timeout):
    with tempfile.TemporaryDirectory(prefix="cwoc-level-", dir="/tmp") as tmp:
        tmp = pathlib.Path(tmp)
        (tmp / "save").mkdir()
        log = tmp / "log.txt"
        env = dict(os.environ)
        env.update({
            "SDL_VIDEODRIVER": env.get("SDL_VIDEODRIVER", "offscreen"),
            "SDL_AUDIODRIVER": env.get("SDL_AUDIODRIVER", "dummy"),
            "CWOC_DATA": str(data),
            "CWOC_SAVE": str(tmp / "save"),
            "CWOC_LOG": str(log),
            "CWOC_FIXEDTIME": "1",
            "CWOC_SKIP_LOGOS": "1",
            "CWOC_INTRO": "0",
            "CWOC_WARP": "%d@200" % level,
            "CWOC_FRAMES": str(frames),
            "CWOC_RES3D": "0",
            "CWOC_DRAWHASH": "1",
            "CWOC_INPUT": SKIP_INPUT,
        })
        try:
            r = subprocess.run([str(binary)], cwd=tmp, env=env, stdout=subprocess.DEVNULL,
                               stderr=subprocess.DEVNULL, timeout=timeout)
            rc = r.returncode
        except subprocess.TimeoutExpired:
            return level, False, "timeout"
        text = log.read_text(errors="replace") if log.exists() else ""
        if rc != 0 or "reached --frames" not in text:
            return level, False, "exit %s" % rc
        if "crash: signal" in text:
            return level, False, "crash"
        if fall_drop <= 0:
            return level, True, ""
        ys = []
        for line in text.splitlines():
            if not line.startswith("dhs "):
                continue
            m = re.search(r"\(([-0-9.]+) ([-0-9.]+) ([-0-9.]+)\)", line)
            if m:
                ys.append((int(line.split()[1]), float(m.group(2))))
        ys = [y for frame, y in ys if frame >= 480]
        run = 1
        start = prev = None
        for y in ys:
            if prev is not None and y < prev:
                if run == 1:
                    start = prev
                run += 1
                if run >= fall_run and start - y > fall_drop:
                    return level, False, "fall %.0f -> %.0f" % (start, y)
            else:
                run = 1
                start = None
            prev = y
    return level, True, ""


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--levels", default="0-37", help="levels or ranges, e.g. 0-37 or 7,11,21")
    ap.add_argument("--frames", type=int, default=2000, help="frames per level (warp at 200)")
    ap.add_argument("--bin", default=str(ROOT / "build-pc/crashwoc"))
    ap.add_argument("--data", default=os.environ.get("CWOC_DATA", str(ROOT / "gamefiles/crashwoc/files")))
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    ap.add_argument("--fall-drop", type=float, default=100.0, help="flag a fall deeper than this (0: off)")
    ap.add_argument("--fall-run", type=int, default=5, help="consecutive dhs samples that must fall")
    ap.add_argument("--timeout", type=int, default=300)
    a = ap.parse_args()

    binary = pathlib.Path(a.bin).resolve()
    data = pathlib.Path(a.data).resolve()
    if not binary.exists():
        raise SystemExit("no %s: build it with scripts/build_pc.sh" % binary)
    if not data.is_dir() or not any(data.iterdir()):
        raise SystemExit("no game files in %s (--data or CWOC_DATA)" % data)

    levels = level_list(a.levels)
    print("%d levels, %d at a time" % (len(levels), a.jobs), flush=True)
    failed = []
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex:
        futs = [ex.submit(run_one, binary, data, n, a.frames, a.fall_drop, a.fall_run, a.timeout)
                for n in levels]
        for f in concurrent.futures.as_completed(futs):
            level, ok, why = f.result()
            print("%-4s level %-2d%s" % ("ok" if ok else "FAIL", level,
                                          "" if ok else "  " + why), flush=True)
            if not ok:
                failed.append(level)
    if failed:
        print("failed: " + ", ".join(str(n) for n in sorted(failed)))
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
