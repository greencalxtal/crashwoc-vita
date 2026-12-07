#!/usr/bin/env python3
"""Test of the update helpers (port/src/port_update_logic.c) on the PC:
version numbers, the GitHub release feed and SHA256SUMS. Needs gcc.

  scripts/test_update.py
"""
import subprocess
import sys
import tempfile
from pathlib import Path

here = Path(__file__).resolve().parent.parent
logic = here / "port" / "src" / "port_update_logic.c"
include = here / "port" / "include"

TEST = r"""
#include <stdio.h>
#include <string.h>
#include "port_update_logic.h"

static int failures;

#define CHECK(cond) do { \
    if (!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } \
} while (0)

static const char *feed =
    "<entry><link rel=\"alternate\" href=\"https://github.com/x/y/releases/tag/v0.2.0-beta\"/></entry>\n"
    "<entry><link rel=\"alternate\" href=\"https://github.com/x/y/releases/tag/v0.10.0\"/></entry>\n"
    "<entry><link rel=\"alternate\" href=\"https://github.com/x/y/releases/tag/v0.9.1\"/></entry>\n";

static const char *json =
    "[{\"tag_name\":\"v0.3.0-beta\"},{\"tag_name\":\"v0.4.0-beta\"}]";

static const char *sums =
    "8dd4d01949bdc2717b9c3bc3358ce20ce8cc4b246f4137d937e9dae32a30cc93  crashwoc.vpk\r\n"
    "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef *other.vpk\n";

int main(void) {
    int v[3];
    char tag[128], hex[65];

    CHECK(port_version_parse("v0.3.1-beta", v) && v[0] == 0 && v[1] == 3 && v[2] == 1);
    CHECK(port_version_parse("BETA-0.1", v) && v[0] == 0 && v[1] == 1 && v[2] == 0);
    CHECK(port_version_parse("01.00", v) && v[0] == 1 && v[1] == 0 && v[2] == 0);
    CHECK(!port_version_parse("2026", v));
    CHECK(!port_version_parse("no version here", v));

    {
        int a[3] = {0, 3, 10}, b[3] = {0, 3, 9};
        CHECK(port_version_compare(a, b) > 0);
        CHECK(port_version_compare(b, a) < 0);
        CHECK(port_version_compare(a, a) == 0);
    }

    CHECK(port_feed_latest_tag(feed, strlen(feed), tag, sizeof tag));
    CHECK(strcmp(tag, "v0.10.0") == 0);
    CHECK(port_feed_latest_tag(json, strlen(json), tag, sizeof tag));
    CHECK(strcmp(tag, "v0.4.0-beta") == 0);
    CHECK(!port_feed_latest_tag("<feed></feed>", 13, tag, sizeof tag));

    CHECK(port_sha256sums_lookup(sums, strlen(sums), "crashwoc.vpk", hex));
    CHECK(strcmp(hex, "8dd4d01949bdc2717b9c3bc3358ce20ce8cc4b246f4137d937e9dae32a30cc93") == 0);
    CHECK(port_sha256sums_lookup(sums, strlen(sums), "other.vpk", hex));
    CHECK(strcmp(hex, "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef") == 0);
    CHECK(!port_sha256sums_lookup(sums, strlen(sums), "missing.vpk", hex));
    CHECK(!port_sha256sums_lookup("", 0, "crashwoc.vpk", hex));

    if (failures) printf("%d failures\n", failures);
    return failures != 0;
}
"""


def main() -> int:
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "test_update_logic.c"
        exe = Path(tmp) / "test_update_logic"
        src.write_text(TEST)
        build = subprocess.run(
            ["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", f"-I{include}", str(src), str(logic), "-o", str(exe)],
            text=True,
        )
        if build.returncode != 0:
            return build.returncode
        run = subprocess.run([str(exe)])
        if run.returncode == 0:
            print("update helpers: ok")
        return run.returncode


if __name__ == "__main__":
    sys.exit(main())
