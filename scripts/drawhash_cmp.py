#!/usr/bin/env python3
"""Compare the CWOC_DRAWHASH lines of two runs (port/src/gx_rec.inc).

A run logs "dh <frame> <hash> <calls>" per presented frame (the GX calls the
game made, their arguments and vertex data) and every 30 frames
"dhs <frame> <x> <y> <z> <qseed> <fseed> (...)" (Crash's position as float
bits and the random seeds). Two runs with CWOC_FIXEDTIME=1 and the same
recorded input must give the same lines when a change keeps the game state.

Usage: drawhash_cmp.py A B   (two logs, or two directories: every *.log
present in both, e.g. the variant folders of a bench_vita.py run:

  scripts/bench_vita.py OUT --install VPK --reps 1 --only castle,jungle_mv \\
      --steady 0 --frames 2400 --env CWOC_FIXEDTIME=1 --env CWOC_DRAWHASH=1 \\
      --variant a: --variant b:CWOC_X=1
  scripts/drawhash_cmp.py OUT/a OUT/b

Prints, per pair, the frames compared, the first frame whose draw hash
differs, how many differ, and the first state line that differs. Exit code
1 when any pair differs (or has no drawhash lines).
"""
import pathlib
import re
import sys

DH = re.compile(r"^dh (\d+) ([0-9a-f]{16}) (\d+)$")
DHS = re.compile(r"^dhs (\d+) (\S+) (\S+) (\S+) (\S+) (\S+)(.*)$")
DHO = re.compile(r"^dho (\d+)(.*)$")


def op_names():
    """RECOP_* numbers -> names (port/src/gx_rec_gen.h); 63 = GXBegin vertex data"""
    gen = pathlib.Path(__file__).resolve().parent.parent / "port/src/gx_rec_gen.h"
    names = {63: "BLOCK vertex data", 62: "DRAW_INDEXED vertices"}
    try:
        text = gen.read_text()
        body = text[text.index("RECOP_PAD = 0"):text.index("RECOP_N")]
        for i, n in enumerate(re.findall(r"RECOP_(\w+)", body)):
            names[i] = n
    except (OSError, ValueError):
        pass
    return names


def parse(path):
    draws, state, ops = {}, {}, {}
    for line in pathlib.Path(path).read_text(errors="replace").splitlines():
        m = DH.match(line)
        if m:
            draws[int(m.group(1))] = (m.group(2), int(m.group(3)))
            continue
        m = DHS.match(line)
        if m:
            state[int(m.group(1))] = (m.groups()[1:6], m.group(7).strip())
            continue
        m = DHO.match(line)
        if m:
            # (a line mixed with another thread's log line: keep the well-formed fields)
            ops[int(m.group(1))] = {int(x[0]): (x[1], int(x[2])) for x in (t.split(":") for t in m.group(2).split())
                                    if len(x) == 3 and x[0].isdigit() and x[2].isdigit()}
    return draws, state, ops


def compare(a, b, label):
    da, sa, oa = parse(a)
    db, sb, ob = parse(b)
    if not da or not db:
        print("%s: no drawhash lines (%d / %d): CWOC_DRAWHASH=1 missing?" % (label, len(da), len(db)))
        return False
    frames = sorted(set(da) & set(db))
    diff = [f for f in frames if da[f] != db[f]]
    sframes = sorted(set(sa) & set(sb))
    sdiff = [f for f in sframes if sa[f][0] != sb[f][0]]
    ok = not diff and not sdiff
    print("%s: %s  frames %d..%d (%d common, %d/%d in A/B), draw hashes differ in %d, state in %d of %d" % (
        label, "IDENTICAL" if ok else "DIFFERENT", frames[0] if frames else -1, frames[-1] if frames else -1,
        len(frames), len(da), len(db), len(diff), len(sdiff), len(sframes)))
    if diff:
        f = diff[0]
        print("  first draw difference at frame %d: A %s (%d calls)  B %s (%d calls)" % (f, da[f][0], da[f][1],
                                                                                       db[f][0], db[f][1]))
        same_n = sum(1 for g in diff if da[g][1] == db[g][1])
        print("  %d of the %d differing frames have the same call count" % (same_n, len(diff)))
        if oa and ob:  # CWOC_DRAWHASH=2: which ops differ
            names, count = op_names(), {}
            for g in diff:
                if g in oa and g in ob:
                    for op in set(oa[g]) | set(ob[g]):
                        if oa[g].get(op) != ob[g].get(op):
                            count[op] = count.get(op, 0) + 1
            first = [op for op in sorted(set(oa.get(f, {})) | set(ob.get(f, {})))
                     if oa.get(f, {}).get(op) != ob.get(f, {}).get(op)]
            print("  ops differing at frame %d: %s" % (f, ", ".join(names.get(o, str(o)) for o in first)))
            print("  frames per differing op: %s" % ", ".join("%s %d" % (names.get(o, str(o)), n) for o, n in
                                                            sorted(count.items(), key=lambda x: -x[1])))
    if sdiff:
        f = sdiff[0]
        print("  first state difference at frame %d:\n    A %s %s\n    B %s %s" % (
            f, " ".join(sa[f][0]), sa[f][1], " ".join(sb[f][0]), sb[f][1]))
    return ok


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    a, b = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    if a.is_dir() and b.is_dir():
        names = sorted({p.name for p in a.glob("*.log")} & {p.name for p in b.glob("*.log")})
        if not names:
            print("no common *.log in %s and %s" % (a, b))
            return 1
        ok = all([compare(a / n, b / n, n) for n in names])
    else:
        ok = compare(a, b, "%s vs %s" % (a.name, b.name))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
