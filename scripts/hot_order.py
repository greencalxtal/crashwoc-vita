#!/usr/bin/env python3
"""Linker script with the functions that run during play first in .text.

Input: logs of a CWOC_FNPROF=1 build (port/src/port_fnprof.c: "fnp-base <addr>"
then "fnp <addr> <count>", function entries from frame CWOC_FNPROF_FROM on)
and that build's ELF. Each log weighs the same; the functions are ordered by
their summed share of entries, most entered first.

Output: the default Vita linker script (arm-vita-eabi-ld --verbose) with one
"*(.text.<name> .text.<name>.*)" line per function at the start of .text, for
CWOC_HOTORDER=<it> scripts/build_vita.sh (-ffunction-sections, -Wl,-T). The
whole default script, not a fragment: -T replaces the default one, and the
Vita layout (64 KB segments, __sce_headroom) must stay. Names are the
symbol's base name (LTO and clone suffixes such as .lto_priv.0, .part.0,
.isra.0 dropped), so the list also fits a build without the instrumentation.

Usage: hot_order.py OUT.ld ELF LOG [LOG ...] [--list OUT.txt]
"""
import argparse
import bisect
import os
import re
import subprocess
import sys
from collections import Counter

SDK = os.environ.get("VITASDK", os.path.expanduser("~/vitasdk"))
NM = os.path.join(SDK, "bin", "arm-vita-eabi-nm")
LD = os.path.join(SDK, "bin", "arm-vita-eabi-ld")


def symbols(elf):
    out = subprocess.run([NM, "-n", "-S", "--defined-only", elf], capture_output=True, text=True,
                         check=True).stdout
    addrs, names, sizes = [], [], []
    for line in out.splitlines():
        p = line.split()
        if len(p) == 4 and p[2] in "tTwW":
            addrs.append(int(p[0], 16) & ~1)
            sizes.append(int(p[1], 16))
            names.append(p[3])
    return addrs, names, sizes


def read_log(path, addrs, names, sizes, dump_addr):
    base, counts = None, Counter()
    for line in open(path, errors="replace"):
        m = re.search(r"fnp-base ([0-9a-f]{8})", line)
        if m:
            base = int(m.group(1), 16) & ~1
            continue
        m = re.search(r"fnp ([0-9a-f]{8}) (\d+)", line)
        if m and base is not None:
            pc = (int(m.group(1), 16) & ~1) - base + dump_addr
            i = bisect.bisect_right(addrs, pc) - 1
            if i >= 0 and pc < addrs[i] + max(sizes[i], 2):
                counts[names[i]] += int(m.group(2))
    return counts


def base_name(name):
    return name.split(".")[0]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out")
    ap.add_argument("elf")
    ap.add_argument("logs", nargs="+")
    ap.add_argument("--list", help="also write the ordered names with their weight")
    a = ap.parse_args()
    addrs, names, sizes = symbols(a.elf)
    dump_addr = addrs[names.index("port_fnprof_dump")]
    size_of = {}
    for n, s in zip(names, sizes):
        size_of[base_name(n)] = size_of.get(base_name(n), 0) + s
    total = Counter()
    for log in a.logs:
        c = read_log(log, addrs, names, sizes, dump_addr)
        t = sum(c.values()) or 1
        for n, v in c.items():
            total[base_name(n)] += v / t
        print("%s: %d functions, %d entries" % (log, len(c), sum(c.values())), file=sys.stderr)
    total.pop("port_fnprof_dump", None)
    order = [n for n, _ in total.most_common() if n and "veneer" not in n]
    if not order:
        sys.exit("no fnp lines: a CWOC_FNPROF=1 build's logs?")
    hot = sum(size_of.get(n, 0) for n in order)
    print("%d functions, %d KB of code" % (len(order), hot // 1024), file=sys.stderr)

    script = subprocess.run([LD, "--verbose"], capture_output=True, text=True, check=True).stdout
    script = script.split("==================================================")[1]
    anchor = re.search(r"\n  \.text\s+:\n  \{\n", script)
    if not anchor:
        sys.exit("no .text section in the default linker script")
    lines = "".join("    *(.text.%s .text.%s.*)\n" % (n, n) for n in order)
    head = "/* scripts/hot_order.py: the default Vita linker script, with %d functions\n" \
           "   that ran during play first in .text (most entered first) */\n" % len(order)
    with open(a.out, "w") as f:
        f.write(head + script[:anchor.end()] + lines + script[anchor.end():])
    if a.list:
        with open(a.list, "w") as f:
            for n in order:
                f.write("%s %.6f %d\n" % (n, total[n], size_of.get(n, 0)))
    print("%s: written" % a.out, file=sys.stderr)


if __name__ == "__main__":
    main()
