#!/usr/bin/env python3
"""Test of port/src/port_extract.c on the PC: makes GameCube images out of
your own extracted game files (the layout of a real disc: header, file table,
data), extracts them with the port's code and compares every file.

  scripts/test_extract.py [files folder] [--work DIR] [--keep]

Cases: plain image, .ciso, a run cut short and continued, a damaged image, a
cut-off image, another game's disc, a compressed image, not an image, an
image of nothing. Needs ~2 GB in the work folder and gcc."""
import argparse, hashlib, os, shutil, struct, subprocess, sys, tempfile
from pathlib import Path

here = Path(__file__).resolve().parent.parent
BS = 2 << 20


def make_iso(files: Path, out: Path, game_id=b"GCBE7D"):
    """entries: directories before their contents, names in a string table"""
    ents, names, data = [], bytearray(), []

    def name(s):
        o = len(names)
        names.extend(s.encode() + b"\0")
        return o

    def walk(d, parent):
        for p in sorted(d.iterdir(), key=lambda x: x.name.lower()):
            i = len(ents) + 1
            if p.is_dir():
                ents.append([1, name(p.name), parent, 0])
                walk(p, i)
                ents[i - 1][3] = len(ents) + 1
            else:
                ents.append([0, name(p.name), 0, p.stat().st_size])
                data.append((i - 1, p))
    walk(files, 0)
    n = len(ents) + 1
    fst_off, fst_size = 0x40000, n * 12 + len(names)
    off = (fst_off + fst_size + 0x7FFF) & ~0x7FFF
    with open(out, "wb") as f:
        for i, p in data:
            ents[i][2] = off
            f.seek(off)
            with open(p, "rb") as s:
                shutil.copyfileobj(s, f, 1 << 20)
            off = (off + ents[i][3] + 0x1F) & ~0x1F
        f.truncate(off)
        fst = struct.pack(">III", 1 << 24, 0, n)
        for d, no, a, b in ents:
            fst += struct.pack(">III", d << 24 | no, a, b)
        f.seek(fst_off)
        f.write(fst + names)
        hdr = bytearray(0x440)
        hdr[0:6] = game_id
        struct.pack_into(">I", hdr, 0x1C, 0xC2339F3D)
        struct.pack_into(">II", hdr, 0x424, fst_off, fst_size)
        f.seek(0)
        f.write(hdr)


def make_ciso(iso: Path, out: Path):
    hdr = bytearray(0x8000)
    hdr[0:4] = b"CISO"
    struct.pack_into("<I", hdr, 4, BS)
    with open(iso, "rb") as s, open(out, "wb") as f:
        f.write(hdr)
        i = 0
        while True:
            b = s.read(BS)
            if not b:
                break
            if b.strip(b"\0"):
                hdr[8 + i] = 1
                f.write(b.ljust(BS, b"\0"))
            i += 1
        f.seek(0)
        f.write(hdr)


def same(a: Path, b: Path):
    fa = {str(p.relative_to(a)): p for p in a.rglob("*") if p.is_file()}
    fb = {str(p.relative_to(b)): p for p in b.rglob("*") if p.is_file()}
    h = lambda p: hashlib.sha256(p.read_bytes()).digest()
    return fa.keys() == fb.keys() and all(h(fa[k]) == h(fb[k]) for k in fa)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="?", type=Path, default=here / "gamefiles/crashwoc/files")
    ap.add_argument("--work", type=Path)
    ap.add_argument("--keep", action="store_true", help="keep the work folder (game.iso, game.ciso)")
    a = ap.parse_args()
    w = a.work or Path(tempfile.mkdtemp(prefix="cwoc-extract-"))
    w.mkdir(parents=True, exist_ok=True)
    exe, man = w / "ex", here / "extractor/manifest.csv"
    subprocess.run(["gcc", "-std=gnu99", "-fsigned-char", "-O2", "-Wall", "-Wextra", "-g", "-fsanitize=address,undefined",
                    "-DEX_TEST", f"-I{here}/port/include", f"{here}/port/src/port_extract.c", "-o", exe], check=True)
    iso, ciso = w / "game.iso", w / "game.ciso"
    make_iso(a.files, iso)
    make_ciso(iso, ciso)
    n = sum(1 for p in a.files.rglob("*") if p.is_file())
    failed = 0

    def run(img, root, *extra, manifest=man):
        return subprocess.run([exe, img, root, manifest, *map(str, extra)], capture_output=True, text=True).stdout.strip()

    def check(what, ok, got):
        nonlocal failed
        failed += not ok
        print("ok  " if ok else "FAIL", what, "|", got)

    out = w / "out"
    for img in (iso, ciso):
        shutil.rmtree(out, ignore_errors=True)
        r = run(img, out)
        check(img.suffix + ": all files", r.endswith("rc 0 bad 0 missing 0 kept 0") and same(a.files, out), r)
    r = run(iso, out)
    check("again: all kept, nothing needed or written", r.startswith("need 0 ") and " written 0 " in r and r.endswith(f"kept {n}"), r)

    shutil.rmtree(out)
    run(iso, out, 1000)
    first = sorted(p for p in out.rglob("*") if p.is_file())
    check("cut short: 1000 files", len(first) == 1000, len(first))
    b = first[500].read_bytes()
    first[500].write_bytes(bytes([b[0] ^ 1]) + b[1:])
    r = run(iso, out)
    check("continued: 999 kept, the changed one again", r.endswith("rc 0 bad 0 missing 0 kept 999") and same(a.files, out), r)

    bad = w / "bad.iso"
    shutil.copy(iso, bad)
    with open(bad, "r+b") as f:
        f.seek(iso.stat().st_size // 2)
        f.write(b"\xAA" * 64)
    shutil.rmtree(out)
    r = run(bad, out)
    check("damaged image", " rc 0 bad " in r and " bad 0 " not in r, r)
    os.truncate(bad, iso.stat().st_size - (64 << 20))
    r = run(bad, out)
    check("cut-off image", r.startswith("rc 6 "), r)
    for what, body, rc in (("another game", b"GXXE01" + bytes(0x16) + b"\xC2\x33\x9F\x3D" + bytes(0x500), 5),
                           ("RVZ", b"RVZ\1" + bytes(0x1000), 3), ("not an image", b"hello" * 999, 4),
                           ("empty", b"", 2), ("bad CISO", b"CISO\3" + bytes(0x9000), 6)):
        bad.write_bytes(body)
        r = run(bad, out)
        check(what, r.startswith(f"rc {rc} "), r)
    r = run(iso, out, manifest=w / "none.csv")
    check("no manifest", " rc 9 " in r, r)
    if not a.keep:
        shutil.rmtree(w)
    sys.exit(1 if failed else 0)


main()
