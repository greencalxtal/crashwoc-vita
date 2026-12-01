#!/usr/bin/env python3
"""Run the benchmark scenes on the PC build to check that a change keeps the
game and the picture the same (no PS Vita needed).

Every scene of scripts/bench_vita.py (castle, jungle_mv, hub_mv, ...) runs
with the same recorded input and a fixed clock (CWOC_FIXEDTIME=1), once per
variant, headless (SDL offscreen driver: no window), each in a fresh save
folder. The PC does not measure the Vita's speed; it shows whether a variant
changes what the game draws and where Crash ends up:

  --hash        CWOC_DRAWHASH=2: per frame a hash of every GX call the game
                made (arguments, vertices), every 30 frames Crash's position
                and the random seeds; compared with scripts/drawhash_cmp.py
  --shot N      a screenshot of frame N (PPM), compared with scripts/ppm_diff.py

Usage: scripts/pc_run.py OUT [--bin build-pc/crashwoc] [--data DIR]
       [--only castle,jungle_mv,hub_mv] [--frames 2400] [--hash] [--shot 2400]
       [--env KEY=VALUE ...] [--variant NAME:KEY=VALUE,KEY=VALUE ...] [--jobs N]

Writes OUT/<variant>/<scene>.log (and <scene>_<frame>.ppm); with two or more
variants, compares each one with the first and exits 1 if any differs (2 if
a run failed: those scenes are not compared). The first variant is the
reference; give it no env (`--variant base:`).
"""
import argparse
import concurrent.futures
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
import bench_vita  # noqa: E402  (scene table and env lines)


def scene_env(name, frames, extra):
    """The env lines bench_vita.py writes to env.txt for this scene, as a dict
    (the Vita-only ones are harmless here)."""
    env = {}
    for line in bench_vita.env_text(name, bench_vita.scenario_level(name), frames, extra).splitlines():
        if line and not line.startswith("#") and "=" in line:
            k, v = line.split("=", 1)
            env[k] = v
    return env


def run_one(binary, data, outdir, scene, frames, extra, shot, timeout):
    outdir.mkdir(parents=True, exist_ok=True)
    log = outdir / (scene + ".log")
    env = dict(os.environ)
    env.update(scene_env(scene, frames, extra))
    with tempfile.TemporaryDirectory(prefix="cwoc-pc-") as tmp:
        tmp = pathlib.Path(tmp)
        env.update({
            "SDL_VIDEODRIVER": env.get("SDL_VIDEODRIVER", "offscreen"),
            "SDL_AUDIODRIVER": env.get("SDL_AUDIODRIVER", "dummy"),
            "CWOC_DATA": str(data), "CWOC_SAVE": str(tmp / "save"), "CWOC_LOG": str(log),
            "CWOC_WINSIZE": env.get("CWOC_WINSIZE", "960x544"),
            # native 3D resolution: the dynamic one follows the PC's timing
            "CWOC_RES3D": env.get("CWOC_RES3D", "0"),
        })
        if shot:
            env.update({"CWOC_SHOT_DIR": str(tmp / "shots"), "CWOC_SHOT_EVERY": str(shot),
                        "CWOC_SHOT_FROM": str(shot)})
            (tmp / "shots").mkdir()
        (tmp / "save").mkdir()
        t0 = time.time()
        try:
            r = subprocess.run([str(binary)], cwd=tmp, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               timeout=timeout)
            rc, tail = r.returncode, r.stdout.decode(errors="replace")[-600:]
        except subprocess.TimeoutExpired:
            rc, tail = "timeout", ""
        secs = time.time() - t0
        if shot:
            src = tmp / "shots" / ("frame_%05d.ppm" % shot)
            if src.exists():
                shutil.copy(src, outdir / ("%s_%d.ppm" % (scene, shot)))
    text = log.read_text(errors="replace") if log.exists() else ""
    ok = rc == 0 and "reached --frames" in text
    return scene, outdir.name, ok, rc, secs, tail


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out")
    ap.add_argument("--bin", default=str(ROOT / "build-pc/crashwoc"))
    ap.add_argument("--data", default=os.environ.get("CWOC_DATA", str(ROOT / "gamefiles/crashwoc/files")))
    ap.add_argument("--only", default="castle,jungle_mv,hub_mv")
    ap.add_argument("--frames", type=int, default=2400)
    ap.add_argument("--hash", action="store_true", help="CWOC_DRAWHASH=2")
    ap.add_argument("--shot", type=int, default=0, help="screenshot of this frame")
    ap.add_argument("--env", action="append", default=[], help="KEY=VALUE for every variant")
    ap.add_argument("--variant", action="append", default=[], help="NAME:KEY=VALUE,KEY=VALUE (repeatable)")
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    ap.add_argument("--timeout", type=int, default=1800)
    a = ap.parse_args()

    binary = pathlib.Path(a.bin).resolve()
    data = pathlib.Path(a.data).resolve()
    if not binary.exists():
        raise SystemExit("no %s: build it with scripts/build_pc.sh" % binary)
    if not (data / "crashwoc.elf").exists() and not any(data.glob("*")):
        raise SystemExit("no game files in %s (--data or CWOC_DATA)" % data)
    out = pathlib.Path(a.out)
    common = ["CWOC_FIXEDTIME=1"] + (["CWOC_DRAWHASH=2"] if a.hash else []) + a.env
    variants = []
    for v in a.variant or ["base:"]:
        name, _, kv = v.partition(":")
        variants.append((name, common + [x for x in kv.split(",") if x]))
    scenes = [s for s in a.only.split(",") if s]
    jobs = [(scene, name, env) for scene in scenes for name, env in variants]
    print("%d runs (%d scenes x %d variants), %d at a time" % (len(jobs), len(scenes), len(variants), a.jobs),
          flush=True)
    failed = set()
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex:
        frames = max(a.frames, a.shot + 1)  # the game exits after frame frames-1
        futs = [ex.submit(run_one, binary, data, out / name, scene, frames, env, a.shot, a.timeout)
                for scene, name, env in jobs]
        for f in concurrent.futures.as_completed(futs):
            scene, name, ok, rc, secs, tail = f.result()
            print("%-10s %-12s %s (%.0f s)" % (name, scene, "ok" if ok else "FAILED rc=%s" % rc, secs), flush=True)
            if not ok:
                failed.add((scene, name))
                sys.stdout.write(tail + "\n")
    # runs that failed are reported and left out of the comparison
    rc = 2 if failed else 0
    if failed:
        print("failed (not compared): %s" % ", ".join("%s/%s" % (n, s) for s, n in sorted(failed)), flush=True)
    ref = variants[0][0]
    for name, _ in variants[1:]:
        for scene in [s for s in scenes if (s, ref) not in failed and (s, name) not in failed]:
            print("== %s vs %s: %s" % (name, ref, scene), flush=True)
            if a.hash:
                r = subprocess.run([sys.executable, str(HERE / "drawhash_cmp.py"), str(out / ref / (scene + ".log")),
                                    str(out / name / (scene + ".log"))])
                rc |= r.returncode
            if a.shot:
                pa, pb = (out / v / ("%s_%d.ppm" % (scene, a.shot)) for v in (ref, name))
                r = subprocess.run([sys.executable, str(HERE / "ppm_diff.py"), str(pa), str(pb)],
                                   capture_output=True, text=True)
                sys.stdout.write(r.stdout + r.stderr)
                if r.returncode or not r.stdout.startswith("0 of "):
                    rc |= 1
    return rc


if __name__ == "__main__":
    sys.exit(main())
