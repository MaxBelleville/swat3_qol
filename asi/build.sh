#!/bin/sh
# Builds SwatLastResortASI.asi (32-bit) with the toolchain from
# tools/setup-toolchain.sh. Sources: src/*.cpp plus the renderer's
# common.cpp compiled with the ASI log identity (plugins\SwatLastResortASI.log).
set -e
cd "$(dirname "$0")"
W=/home/claude/deps/wcc; L=/home/claude/deps/sysroot32/lib; RT=/home/claude/deps/rt
[ -x $W ] || sh ../tools/setup-toolchain.sh
mkdir -p build
python3 ../tools/gen_trace_symbols.py
llvm-windres -O coff --target=pe-i386 asi.rc -o build/asi_res.o
OBJS=""
for f in src/*.cpp; do
  o=build/$(basename $f .cpp).o
  EXTRA=""; case $f in src/rag.cpp|src/enhanced_shoot.cpp) EXTRA="-fno-builtin";; esac   # keep ceil()/sin()/cos() double (msvcrt has no ceilf/sincos)
  $W -g -O2 -std=c++17 -Wall -Wno-unused-function -Wno-missing-braces -Wno-unused-private-field $EXTRA -Isrc -I../renderer/src -I../shared -c $f -o $o
  OBJS="$OBJS $o"
done
$W -g -O2 -std=c++17 -Wall -Wno-unused-function -Wno-missing-braces -Wno-unused-private-field \
  -DQOL_LOG_NAME='"SwatLastResortASI"' -DQOL_LOG_SUBDIR='"plugins\\"' -DQOL_LOG_TITLE='"SwatLastResortASI"' \
  -I../renderer/src -I../shared -c ../renderer/src/common.cpp -o build/common.o
if [ -n "$SWAT_EXE" ]; then python3 ../tools/verify_hooks.py --exe "$SWAT_EXE" || exit 1; else echo "patch verifier skipped (set SWAT_EXE=<swat.exe path> to verify patch sites)"; fi
clang --target=i686-w64-windows-gnu -fuse-ld=lld -nostdlib -shared -o build/SwatLastResortASI.asi \
  $OBJS build/common.o build/asi_res.o $RT/cxx.o $RT/rt.o \
  src/SwatLastResortASI.def -L$L -lkernel32 -luser32 -lgdi32 -lmsvcrt -lole32 -lwinmm \
  -Wl,--entry,_DllMainCRTStartup@12 -Wl,--kill-at 2>&1
echo "built build/SwatLastResortASI.asi"
llvm-objdump -p build/SwatLastResortASI.asi | grep InitializeASI
