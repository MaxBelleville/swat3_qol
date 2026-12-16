#!/bin/sh
# Builds the phase-0 spike probe SWAT3Spike.asi (32-bit, llvm-mingw toolchain
# from tools/setup-toolchain.sh). Model for the real asi/build.sh.
set -e
cd "$(dirname "$0")"
W=/home/claude/deps/wcc; L=/home/claude/deps/sysroot32/lib; RT=/home/claude/deps/rt
[ -x $W ] || sh ../../tools/setup-toolchain.sh
mkdir -p build
$W -O2 -std=c++17 -Wall -I../../renderer/src -c plugin.cpp -o build/plugin.o
RESOBJ=""
OUT=SWAT3Spike.asi
if [ "$1" != "noearly" ]; then
  llvm-windres -O coff --target=pe-i386 spike.rc -o build/spike_res.o
  RESOBJ=build/spike_res.o
else
  OUT=SWAT3SpikeNoEarly.asi   # control build: same code, no UAL_EARLY resource
fi
clang --target=i686-w64-windows-gnu -fuse-ld=lld -nostdlib -shared -o build/$OUT \
  build/plugin.o $RESOBJ $RT/cxx.o $RT/rt.o \
  spike.def -L$L -lkernel32 -luser32 -lmsvcrt -Wl,--entry,_DllMainCRTStartup@12 -Wl,--kill-at 2>&1
echo "built build/$OUT"
llvm-objdump -p build/$OUT | grep -A3 -i "export table" | head -20
python3 -c "
import subprocess,sys
out = subprocess.check_output(['llvm-objdump','-p','build/$OUT'], text=True)
print([l.strip() for l in out.splitlines() if 'InitializeASI' in l or 'UAL_EARLY' in l])
"
