#!/usr/bin/env bash
# Build the PC version (32-bit x86 Linux, desktop OpenGL) into build-pc/: a
# development build to check that a change keeps the game and the picture the
# same without a PS Vita (docs/DEVELOPING.md). Not for playing.
#
# Two ways, chosen automatically (CWOC_PC_CC=gcc|zig forces one):
#  - gcc: a 32-bit GCC (gcc-multilib) and the i386 SDL2 development package
#    (libsdl2-dev:i386); OpenGL headers from the system (mesa-common-dev).
#  - zig: no system packages. ZIG = the zig binary (default: zig in PATH);
#    SDL2_SRC = an SDL2 2.x source folder or .zip/.tar.gz (from libsdl.org).
#    SDL2 is built static into build-pc-deps/ with only its headless video
#    driver ("offscreen", EGL) and no sound output, and clang compiles the
#    game. Needs the i386 OpenGL/EGL runtime (libgl1:i386, libegl1:i386).
#
# Same needs as build_vita.sh otherwise: Python 3 with pyelftools, CMake,
# Ninja, decomp/ (scripts/setup_decomp.sh) and your own main.dol.
#
# Run it with scripts/pc_run.py (scenes of the benchmark, offscreen), or:
#   CWOC_DATA=<your files/ folder> build-pc/crashwoc
# (SDL_VIDEODRIVER=offscreen for no window; the zig build has only that one).
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
dol="$here/decomp/orig/GCBE7D/sys/main.dol"
bdir="${CWOC_PC_BUILD:-$here/build-pc}"
deps="$here/build-pc-deps"
[ -d "$here/decomp/src" ] || "$here/scripts/setup_decomp.sh"
[ -f "$dol" ] || { echo "missing $dol (your own GCBE7D main.dol)" >&2; exit 1; }
# split the DOL into assembly (decomp-toolkit, downloaded by configure.py)
( cd "$here/decomp" && python3 configure.py && ninja build/GCBE7D/config.json )

python="$(command -v python3)"
"$python" -c 'import elftools' 2>/dev/null || { echo "python3 needs pyelftools (pip install pyelftools)" >&2; exit 1; }

gcc_ok() {
  local t; t="$(mktemp -d)"
  printf '#include <SDL2/SDL.h>\n#include <GL/gl.h>\nint main(int c,char**v){(void)c;(void)v;return SDL_Init(0);}\n' > "$t/t.c"
  if gcc -m32 "$t/t.c" -o "$t/t" -lSDL2 -lGL 2>/dev/null; then rm -rf "$t"; return 0; fi
  rm -rf "$t"; return 1
}

mode="${CWOC_PC_CC:-}"
if [ -z "$mode" ]; then
  if gcc_ok; then mode=gcc; else mode=zig; fi
fi
args=(-DCWOC_DOL="$dol" -DCWOC_ASM_DIR="$here/decomp/build/GCBE7D/asm" -DPython3_EXECUTABLE="$python")

if [ "$mode" = zig ]; then
  zig="${ZIG:-$(command -v zig || true)}"
  [ -x "$zig" ] || { echo "no 32-bit gcc with SDL2: set ZIG to a zig binary (ziglang.org) or install gcc-multilib and libsdl2-dev:i386" >&2; exit 1; }
  gllib=""
  for d in /usr/lib/i386-linux-gnu /usr/lib32 /usr/lib/i386; do
    [ -e "$d/libGL.so.1" ] && { gllib="$d/libGL.so.1"; break; }
  done
  [ -n "$gllib" ] || { echo "no 32-bit libGL.so.1 (install libgl1:i386 and libegl1:i386)" >&2; exit 1; }
  mkdir -p "$deps/bin" "$deps/lib" "$deps/shim/GL"
  # zig as a 32-bit x86 Linux C compiler (-m32 is implied by the target)
  cat > "$deps/bin/zcc" <<EOF
#!/usr/bin/env bash
a=()
for x in "\$@"; do [ "\$x" = "-m32" ] || a+=("\$x"); done
exec "$zig" cc -target x86-linux-gnu.2.31 "\${a[@]}"
EOF
  printf '#!/usr/bin/env bash\nexec "%s" ar "$@"\n' "$zig" > "$deps/bin/zar"
  printf '#!/usr/bin/env bash\nexec "%s" ranlib "$@"\n' "$zig" > "$deps/bin/zranlib"
  chmod +x "$deps/bin/"*
  ln -sfn "$gllib" "$deps/lib/libGL.so"
  # GL/glext.h without the system headers: SDL's copy
  printf '#include <SDL2/SDL_opengl_glext.h>\n' > "$deps/shim/GL/glext.h"
  if [ ! -f "$deps/sdl2/lib/libSDL2.a" ]; then
    src="${SDL2_SRC:?set SDL2_SRC to an SDL2 2.x source folder or archive (libsdl.org)}"
    if [ -f "$src" ]; then
      rm -rf "$deps/sdl2-src" && mkdir -p "$deps/sdl2-src"
      case "$src" in
        *.zip) (cd "$deps/sdl2-src" && unzip -q "$src") ;;
        *) tar -xf "$src" -C "$deps/sdl2-src" ;;
      esac
      src="$(echo "$deps"/sdl2-src/*/)"
    fi
    # only the headless video driver (EGL) and no sound output: no X11,
    # Wayland, ALSA or PulseAudio headers needed. SDL_VIDEO_OPENGL: desktop
    # GL contexts (the configure check wants GLX for it)
    cmake -S "$src" -B "$deps/sdl2-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_C_COMPILER="$deps/bin/zcc" -DCMAKE_AR="$deps/bin/zar" -DCMAKE_RANLIB="$deps/bin/zranlib" \
      -DCMAKE_INSTALL_PREFIX="$deps/sdl2" -DCMAKE_C_FLAGS="-DSDL_VIDEO_OPENGL=1" \
      -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF -DSDL_X11=OFF -DSDL_WAYLAND=OFF -DSDL_KMSDRM=OFF \
      -DSDL_VULKAN=OFF -DSDL_OFFSCREEN=ON -DSDL_OPENGL=ON -DSDL_OPENGLES=ON -DSDL_ALSA=OFF -DSDL_PULSEAUDIO=OFF \
      -DSDL_PIPEWIRE=OFF -DSDL_JACK=OFF -DSDL_SNDIO=OFF -DSDL_OSS=OFF -DSDL_DUMMYAUDIO=ON -DSDL_DISKAUDIO=ON \
      -DSDL_HIDAPI=OFF -DSDL_LIBUDEV=OFF -DSDL_DBUS=OFF -DSDL_IBUS=OFF -DSDL_RPI=OFF -DSDL_DIRECTFB=OFF \
      -DSDL_LIBSAMPLERATE=OFF -DSDL_HAPTIC=OFF -DSDL_SENSOR=OFF >/dev/null
    ninja -C "$deps/sdl2-build" install >/dev/null
  fi
  # clang is stricter than GCC with the decompiled C: keep these warnings
  args+=(-DCMAKE_C_COMPILER="$deps/bin/zcc" -DCMAKE_AR="$deps/bin/zar" -DCMAKE_RANLIB="$deps/bin/zranlib"
    "-DCMAKE_C_FLAGS=-I$deps/sdl2/include -I$deps/shim -Wno-error=implicit-function-declaration -Wno-error=int-conversion -Wno-error=incompatible-function-pointer-types -Wno-error=implicit-int -Wno-unknown-warning-option"
    "-DCMAKE_EXE_LINKER_FLAGS=-L$deps/sdl2/lib -L$deps/lib" "-DCMAKE_C_STANDARD_LIBRARIES=-ldl -lpthread -lrt")
elif [ "$mode" != gcc ]; then
  echo "CWOC_PC_CC: gcc or zig" >&2; exit 1
fi
echo "PC build with $mode in $bdir"
cmake -S "$here/port" -B "$bdir" -G Ninja "${args[@]}"
ninja -C "$bdir"
echo "built $bdir/crashwoc"
