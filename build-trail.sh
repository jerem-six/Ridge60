#!/bin/sh
set -eu
kit=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
dest=$(realpath -m "${2:?Use ./build-trail.sh FLYCAST NEW_OUTPUT}")
"$kit/build-boost.sh" "$1" "$dest"
g++ -std=c++17 -O3 -pthread -I/usr/include/drm -I/usr/include/libdrm "$kit/trail2.cpp" -o "$dest/bin/trail2" -lEGL -lGLESv2 -lgbm -ldl
cp "$kit/trail30" "$kit/score-trail30.py" "$dest/"
cd "$dest"
chmod +x trail30
sha256sum bin/trail2 trail30 score-trail30.py > trail.sha256
