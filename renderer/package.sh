#!/bin/sh
# package.sh <version> : builds and zips ddraw.dll + swat3d11.ini + README.txt
set -e
cd "$(dirname "$0")"
./build.sh
V=$1; OUT=build/SWAT3-D3D11-$V
rm -rf $OUT && mkdir -p $OUT
cp build/ddraw.dll dist/swat3d11.ini $OUT/
cp dist/README.txt $OUT/SWAT3-Renderer-README.txt   # NOT "README.txt": that would clobber the game's own ReadMe.txt on extract (case-insensitive NTFS)
(cd $OUT && rm -f ../SWAT3-D3D11-$V.zip && zip -q ../SWAT3-D3D11-$V.zip *)
echo "build/SWAT3-D3D11-$V.zip"
# Optional transcoded movies (MPEG-4): swatavifix.res is a plain zip with a .res name;
# copy it next to swat.exe and the proxy in movieproxy.cpp extracts what it needs.
# Produced by tools/transcode_movies.py.
if [ -d dist/movies ]; then
    (cd dist/movies && rm -f ../../build/swatavifix.res && zip -q ../../build/swatavifix.res *.avi)
    echo "build/swatavifix.res"
fi
