#!/usr/bin/env bash
# Build crashwoc.vpk. Needs: VitaSDK (VITASDK set), Python 3 + pyelftools,
# ninja, cmake, and your own GCBE7D main.dol at decomp/orig/GCBE7D/sys/main.dol
# (copy sys/main.dol from your disc image, or use the PC extractor kept in the
# archive/extractor branch).
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
: "${VITASDK:?set VITASDK to your VitaSDK install}"
export PATH="$VITASDK/bin:$PATH"
dol="$here/decomp/orig/GCBE7D/sys/main.dol"
[ -d "$here/decomp/src" ] || "$here/scripts/setup_decomp.sh"
[ -f "$dol" ] || { echo "missing $dol (your own GCBE7D main.dol)" >&2; exit 1; }
# split the DOL into assembly (decomp-toolkit, downloaded by configure.py)
( cd "$here/decomp" && python3 configure.py && ninja build/GCBE7D/config.json )
extra=()
# LiveArea art: the repository's livearea/ folder by default
livearea="${CWOC_LIVEAREA_DIR:-$here/livearea}"
[ -d "$livearea" ] && extra+=("-DCWOC_LIVEAREA_DIR=$livearea")
# shader seed packed into the VPK when there is one (scripts/shader_seed.py)
seed="${CWOC_SHADER_SEED:-$here/shader-seed}"
if [ -d "$seed" ]; then extra+=("-DCWOC_SHADER_SEED=$seed"); else extra+=("-DCWOC_SHADER_SEED="); fi
# vitaGL with the shader disk cache (scripts/build_vitagl.sh); CWOC_SDK_VITAGL=1
# links the VitaSDK package instead
if [ -n "${CWOC_SDK_VITAGL:-}" ]; then
  extra+=("-DPORT_VITAGL_DIR=")
else
  "$here/scripts/build_vitagl.sh"
  extra+=("-DPORT_VITAGL_DIR=$here/build-vitagl")
fi
# CWOC_GPUPROF=1: measurement build with the GPU profiler capture
# (port/src/port_gpuprof.c) in build-vita-gpuprof; GPUPROF_PREFIX: the install
# prefix of the psp2-cex-gpues4-prof client libraries
bdir="$here/build-vita"
if [ -n "${CWOC_GPUPROF:-}" ]; then
  bdir="$here/build-vita-gpuprof"
  extra+=("-DCWOC_GPUPROF=ON" "-DCMAKE_PREFIX_PATH=${GPUPROF_PREFIX:-$HOME/vita-dev/gpuprof-prefix}")
fi
# CWOC_PPCPROF=1: measurement build sampling the translated (ppc2c) functions
# (port/src/port_ppcprof.c) in build-vita-ppcprof
if [ -n "${CWOC_PPCPROF:-}" ]; then
  bdir="$here/build-vita-ppcprof"
  extra+=("-DCWOC_PPCPROF=ON")
fi
# CWOC_FNPROF=1: measurement build counting function entries
# (port/src/port_fnprof.c) in build-vita-fnprof
if [ -n "${CWOC_FNPROF:-}" ]; then
  bdir="$here/build-vita-fnprof"
  extra+=("-DCWOC_FNPROF=ON")
fi
# CWOC_HOTORDER=<linker script from scripts/hot_order.py>: hot functions first
# in .text ("" turns it off in an existing build dir)
if [ -n "${CWOC_HOTORDER+x}" ]; then
  extra+=("-DCWOC_HOTORDER=${CWOC_HOTORDER}")
fi
# CWOC_PGO=gen: profile-generating build in build-vita-pgogen; CWOC_PGO=use:
# build with the profile; CWOC_PGO_DIR: the .gcda dir (default pgo-data/,
# scripts/pgo_train.py); CWOC_PGO="" turns it off in an existing build dir
pgodir="${CWOC_PGO_DIR:-$here/pgo-data}"
if [ "${CWOC_PGO:-}" = "gen" ]; then
  bdir="$here/build-vita-pgogen"
  extra+=("-DCWOC_PGO=gen" "-DCWOC_PGO_DIR=$pgodir")
elif [ -n "${CWOC_PGO+x}" ]; then
  extra+=("-DCWOC_PGO=${CWOC_PGO}" "-DCWOC_PGO_DIR=$pgodir")
fi
# link-time optimisation (port/CMakeLists.txt) by default; CWOC_LTO=0: the
# plain -O2 build, in <dir>-nolto
if [ "${CWOC_LTO:-1}" = "0" ]; then
  bdir="$bdir-nolto"
  extra+=("-DCWOC_LTO=OFF")
else
  extra+=("-DCWOC_LTO=ON")
fi
cmake -S "$here/port" -B "$bdir" -G Ninja -DPORT_VITA=ON \
  -DCWOC_DOL="$dol" -DCWOC_ASM_DIR="$here/decomp/build/GCBE7D/asm" "${extra[@]}"
ninja -C "$bdir"
echo "VPK: $bdir/crashwoc.vpk"
