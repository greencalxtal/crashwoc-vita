#!/usr/bin/env bash
# Fetch the decompilation at the commit this port is built from: the
# vita-port branch of greencalxtal/crashwoc-decomp-gc, a fork of the
# community decompilation (denzi-gh/crashwoc-decomp-gc) whose commits carry
# the port's changes (all under #ifdef PORT, so the GameCube matching build is
# unaffected). Result: ./decomp
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
url="${DECOMP_URL:-https://github.com/greencalxtal/crashwoc-decomp-gc.git}"
rev="$(cat "$here/patches/DECOMP_COMMIT")"
dst="$here/decomp"
if [ ! -d "$dst/.git" ]; then
  git -c core.autocrlf=false clone "$url" "$dst"
fi
cd "$dst"
if ! git cat-file -e "$rev^{commit}" 2>/dev/null; then
  git fetch -q "$url" vita-port
fi
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
  echo "decomp at $dst has local changes: leaving it as it is" >&2
  exit 0
fi
git -c core.autocrlf=false checkout -q "$rev"
echo "decomp ready at $dst (commit $rev)"
