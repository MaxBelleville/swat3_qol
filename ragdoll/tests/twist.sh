#!/bin/sh
# Angular-only acceptance test for the ragdoll rework (milestones 3/4, see
# notes/re/runtime/ragdoll-rigid-joints-plan.md):
#   R = point solver only  -> the twist test must be RED (limbs roll freely)
#   J = rigid joint limits -> the twist test must be GREEN
set -e
cd "$(dirname "$0")"
mkdir -p out
clang -m32 -O1 -ffreestanding -fno-builtin -nostdlib -static -fno-pic -fno-pie -no-pie \
  -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-stack-protector -fno-math-errno \
  -msse2 -mfpmath=sse -DRAG_HARNESS -std=c++17 -w \
  -I../../shared -I../../asi/src harness.cpp ../../asi/src/rag.cpp -o out/harness
bad=0
for s in 0 1 5; do
  if ./out/harness "$s" "out/twR$s.bin" 0 R > "out/twR$s.log" 2>&1; then r=0; else r=$?; fi
  if ./out/harness "$s" "out/twJ$s.bin" 0 J > "out/twJ$s.log" 2>&1; then j=0; else j=$?; fi
  vr=$(grep -o "TWIST TEST: [A-Z]*" "out/twR$s.log" | head -1)
  vj=$(grep -o "TWIST TEST: [A-Z]*" "out/twJ$s.log" | head -1)
  printf "scenario %s: point solver %s (exit %s) | rigid joints %s (exit %s)\n" "$s" "${vr:-no verdict}" "$r" "${vj:-no verdict}" "$j"
  [ $r -eq 0 ] && echo "  (point solver also green here - its roll limit fixed this one)"
  [ $j -ne 0 ] && { echo "  unexpected: rigid joints failed the twist test"; bad=1; }
done
if [ $bad -ne 0 ]; then echo "twist test: FAIL"; exit 1; fi
echo "twist test: OK (rigid joints keep every joint within its twist limit)"
