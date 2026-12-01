#!/usr/bin/env python3
"""Table per function of a CWOC_PCPROF run of the PC build (port/src/port_pcprof.c).

Usage: scripts/pc_prof.py LOG.pcprof [more .pcprof ...] [--bin build-pc/crashwoc] [--top 40]

Every sample is one interrupted instruction of the game thread; the table
gives each function's share of them (self time, no callers) and the PC
microseconds per frame that share is of the thread's CPU time. Several
files (runs of the same scene) add up.
The game's and the port's functions are named by `nm`; addresses outside
the executable (libGL, libc, the GL driver) are summed as "(shared libraries)".

Run the game with CWOC_RT=1: the PC then renders on its own thread and
records GX on the GX thread, as the Vita does, and the game thread does
only its own work. Example (jungle_mv from the moment Crash moves):

  scripts/pc_run.py OUT --only jungle_mv --frames 3000 --env CWOC_RT=1 \
      --env CWOC_PCPROF=20000 --env CWOC_PCPROF_FROM=900
  scripts/pc_prof.py OUT/base/jungle_mv.log.pcprof

A hint of where the work is, not a measurement of the Vita: the PC build is
x86 at -O1, the Vita build ARM with LTO.
"""
import argparse
import bisect
import collections
import pathlib
import subprocess

ROOT = pathlib.Path(__file__).resolve().parent.parent


def symbols(binary):
    out = subprocess.run(["nm", "-n", "--defined-only", str(binary)], capture_output=True, text=True).stdout
    addrs, names = [], []
    for line in out.splitlines():
        p = line.split()
        if len(p) == 3 and p[1] in "tTwW":
            addrs.append(int(p[0], 16))
            names.append(p[2])
    return addrs, names


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("prof", nargs="+")
    ap.add_argument("--bin", default=str(ROOT / "build-pc/crashwoc"))
    ap.add_argument("--top", type=int, default=40)
    a = ap.parse_args()
    addrs, names = symbols(a.bin)
    end = addrs[-1] + 0x10000 if addrs else 0
    per = collections.Counter()
    total = 0
    frames = cpu = 0.0
    for path in a.prof:
        for line in open(path):
            p = line.split()
            if line.startswith("#"):
                h = dict(zip(p[1::2], p[2::2]))
                frames += float(h.get("frames", 0))
                cpu += float(h.get("cpu_us", 0))
                continue
            if len(p) != 2:
                continue
            ad, n = int(p[0], 16), int(p[1])
            total += n
            i = bisect.bisect_right(addrs, ad) - 1
            per["(shared libraries)" if i < 0 or ad > end else names[i]] += n
    print("%d samples, %d frames, game thread CPU %.0f us/frame on the PC" % (total, frames, cpu / max(frames, 1)))
    for name, n in per.most_common(a.top):
        us = cpu / max(frames, 1) * n / max(total, 1)
        print("%6.2f%% %7d %7.1f us/frame  %s" % (100.0 * n / total, n, us, name))


if __name__ == "__main__":
    main()
