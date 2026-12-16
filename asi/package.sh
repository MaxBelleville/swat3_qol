#!/bin/sh
# package.sh <version> : builds and zips the loader + ASI plugin layout:
#   winmm.dll (Ultimate ASI Loader v10.1.2, renamed; see README.md)
#   plugins\SwatLastResortASI.asi, plugins\global.ini, swat3ragdoll.ini (game root)
# Extract into the SWAT 3 folder next to swat.exe (and the renderer ddraw.dll).
set -e
cd "$(dirname "$0")"
./build.sh
[ -f loader/winmm.dll ] || { echo "missing loader/winmm.dll - see asi/README.md (fetch + rename procedure)"; exit 1; }
V=$1; OUT=build/SwatLastResortASI-$V
rm -rf $OUT && mkdir -p $OUT/plugins
cp loader/winmm.dll loader/LICENSE.txt $OUT/
cp build/SwatLastResortASI.asi global.ini $OUT/plugins/
cp swat3ragdoll.ini $OUT/
(cd $OUT && rm -f ../SwatLastResortASI-$V.zip && zip -q -r ../SwatLastResortASI-$V.zip winmm.dll LICENSE.txt swat3ragdoll.ini plugins)
echo "build/SwatLastResortASI-$V.zip"
