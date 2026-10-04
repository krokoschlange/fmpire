#!/bin/sh
# Builds tools/bench/bench against the DSP library of a release build:
#
#   cmake -B build-release -S . -DCMAKE_BUILD_TYPE=Release \
#         -DCMAKE_CXX_FLAGS_RELEASE="-O3 -ffast-math -g -fno-omit-frame-pointer -DNDEBUG"
#   cmake --build build-release --target fmpire-dsp -j8
#   tools/bench/build.sh [build-dir]
#
# Usage of the result (results go to stderr, stdout carries the plugin's debug prints):
#   bench <minimal|supersaw|fm|sink|all> <notes> [seconds] [block]
#   PROF=out.txt bench supersaw 8 6; python3 tools/bench/analyze.py tools/bench/bench out.txt
#     (perf may not be allowed; PROF samples the PC and the frame pointer chain itself)
#   DUMP=out.raw  writes the rendered audio (float32, per block left then right)
#   DET=1 setarch -R bench ...   deterministic render (no random phases or noise), to compare builds
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD=${1:-$ROOT/build-release}
cd "$ROOT/tools/bench"
FLAGS="-O3 -ffast-math -g -fno-omit-frame-pointer -DNDEBUG -std=gnu++23 -DDISTRHO_PLUGIN_TARGET_STATIC -DDGL_USE_FILE_BROWSER -DHAVE_DGL -DHAVE_CAIRO -DDGL_CAIRO"
INC="-I$ROOT/DPF/distrho -I$ROOT/DPF/distrho/src -I$ROOT/src -I$ROOT/src/common -I$ROOT/src/dsp -I$ROOT/src/ui -I$ROOT/src/ui/widgets"
OBJ=${TMPDIR:-/tmp}/fmpire-bench
mkdir -p "$OBJ"
c++ $FLAGS $INC -c "$ROOT/DPF/distrho/DistrhoPluginMain.cpp" -o "$OBJ/dpf.o"
c++ $FLAGS $INC -c bench.cpp -o "$OBJ/bench.o"
# static and non-PIE so the profiler's addresses resolve (also for libm)
c++ -g -static -no-pie "$OBJ/bench.o" "$OBJ/dpf.o" "$BUILD/libfmpire-dsp.a" -o bench -lpthread -ldl -lm
