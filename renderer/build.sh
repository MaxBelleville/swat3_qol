#!/bin/sh
# Builds ddraw.dll (32-bit) with the toolchain from tools/setup-toolchain.sh.
set -e
cd "$(dirname "$0")"
W=/home/claude/deps/wcc; L=/home/claude/deps/sysroot32/lib; RT=/home/claude/deps/rt
[ -x $W ] || sh ../tools/setup-toolchain.sh
mkdir -p build
python3 tools/gen_stubs.py /home/claude/deps/sysroot32/include src/stubs.h >/dev/null
OBJS=""
for f in src/*.cpp; do
  o=build/$(basename $f .cpp).o
  $W -g -O2 -std=c++17 -Wall -Wno-unused-function -Wno-missing-braces -Wno-unused-private-field -Isrc -I../shared -c $f -o $o
  OBJS="$OBJS $o"
done
if [ -n "$SWAT_EXE" ]; then python3 ../tools/verify_hooks.py --exe "$SWAT_EXE" || exit 1; else echo "patch verifier skipped (set SWAT_EXE=<swat.exe path> to verify patch sites)"; fi
clang --target=i686-w64-windows-gnu -fuse-ld=lld -nostdlib -shared -o build/ddraw.dll $OBJS $RT/cxx.o $RT/rt.o \
  src/ddraw.def -L$L -lkernel32 -luser32 -lgdi32 -lmsvcrt -lole32 -Wl,--entry,_DllMainCRTStartup@12 -Wl,--kill-at 2>&1
echo "built build/ddraw.dll"
