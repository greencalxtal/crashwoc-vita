#!/usr/bin/env python3
"""Train the PGO profile on the Vita (CWOC_PGO=gen build, port/src/port_pgo.c).

Runs each scene of the recorded input with the profile-generating VPK (fixed
clock, --frames), downloads the counters it dumps (ux0:data/crashwoc/pgo.stream)
and adds them to the .gcda files with `arm-vita-eabi-gcov-tool merge-stream`.
The stream names the .gcda files itself (CWOC_PGO_DIR of the training build).
Then: CWOC_PGO=use scripts/build_vita.sh.

Usage: pgo_train.py OUT --install build-vita-pgogen/crashwoc.vpk
         [--only castle,jungle_mv,hub_mv,snow_m] [--frames 2400] [--keep]
  --keep  add to the .gcda files already there (default: start empty)
"""
import argparse
import os
import pathlib
import re
import shutil
import struct
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import bench_vita as b  # noqa: E402

STREAM = "ux0:data/crashwoc/pgo.stream"


TAG_SUMMARY, TAG_ARCS = 0xA1000000, 0x01A10000


def records(data):
    """(offset, tag, length) of the records of a .gcda (little-endian, after
    the 16-byte header: magic, version, stamp, checksum)"""
    off = 16
    while off + 8 <= len(data):
        tag, n = struct.unpack_from("<II", data, off)
        if n & 0x80000000:  # counters that are all zero: -length, no data
            yield off, tag, 0
            off += 8
            continue
        yield off, tag, n
        off += 8 + n


def fix_summary(pgodir, runs):
    """libgcov's freestanding dump (__gcov_info_to_gcda) writes the object
    summary with runs=0, sum_max=0, and without runs GCC has no profile summary
    at link time (lto1 crashed in get_hot_bb_threshold). Write what the normal
    libgcov exit would have: the runs, and the largest arc counter of the
    program (the base of the hot/cold thresholds)."""
    files = sorted(pgodir.glob("*.gcda"))
    top = 0
    for f in files:
        d = f.read_bytes()
        for off, tag, n in records(d):
            if tag == TAG_ARCS and n:
                top = max(top, max(struct.unpack_from("<%dQ" % (n // 8), d, off + 8)))
    for f in files:
        d = bytearray(f.read_bytes())
        for off, tag, n in records(d):
            if tag == TAG_SUMMARY and n == 8:
                struct.pack_into("<II", d, off + 8, runs, min(top, 0xFFFFFFFF))
        f.write_bytes(bytes(d))
    print("summary: runs %d, largest counter %d, %d files" % (runs, top, len(files)), flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out")
    ap.add_argument("--install", required=True)
    ap.add_argument("--only", default="castle,jungle_mv,hub_mv,snow_m")
    ap.add_argument("--frames", type=int, default=2400)
    ap.add_argument("--keep", action="store_true")
    a = ap.parse_args()
    out = pathlib.Path(a.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    tool = os.path.join(os.environ.get("VITASDK", os.path.expanduser("~/vitasdk")), "bin",
                        "arm-vita-eabi-gcov-tool")
    pgodir = None
    install = a.install
    for name in a.only.split(","):
        res = b.run_one(out, name, b.scenario_level(name), 1, a.frames, install, ["CWOC_FIXEDTIME=1"], steady=0)
        install = None
        log = (out / ("%s_1.log" % name)).read_text(errors="replace")
        m = re.search(r"pgo: (\d+) units, (\d+) bytes", log)
        if res.get("phase") != "completed" or not m:
            sys.exit("%s: no profile dump (phase %s)" % (name, res.get("phase")))
        st = out / ("%s.stream" % name)
        b.vau("fs", "download", STREAM, str(st), timeout=600)
        if st.stat().st_size != int(m.group(2)):
            sys.exit("%s: downloaded %d bytes, the log says %s" % (name, st.stat().st_size, m.group(2)))
        if pgodir is None:
            # the first .gcda name in the stream gives the profile dir: start it empty unless --keep
            data = st.read_bytes()
            pm = re.search(rb"(/[^\x00]+?)/[^/\x00]*\.gcda", data)
            pgodir = pathlib.Path(pm.group(1).decode()) if pm else None
            if pgodir and not a.keep and pgodir.exists():
                shutil.rmtree(pgodir)
            if pgodir:
                pgodir.mkdir(parents=True, exist_ok=True)  # merge-stream does not create it
            print("profile dir: %s" % pgodir, flush=True)
        r = subprocess.run([tool, "merge-stream", str(st)], capture_output=True, text=True)
        if r.returncode:
            sys.exit("merge-stream failed on %s: %s" % (st, r.stderr[-400:]))
        print("%s: %s units, %s bytes merged" % (name, m.group(1), m.group(2)), flush=True)
    if pgodir:
        fix_summary(pgodir, len(a.only.split(",")))  # (with --keep: only this training's runs)
    n = len(list(pgodir.rglob("*.gcda"))) if pgodir else 0
    print("%d .gcda files in %s" % (n, pgodir), flush=True)
    off = out / "env_off.txt"
    off.write_text("# Opciones de prueba del port (KEY=VALUE por linea). Vacio = juego normal.\n"
                   "# Lo reescribe scripts/bench_vita.py para las mediciones.\n")
    b.upload_env(off, out)


if __name__ == "__main__":
    main()
