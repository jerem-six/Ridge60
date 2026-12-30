#!/bin/sh
set -eu
kit=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
src=$(realpath -e "${1:?Pass a native Ridge60 build or a pinned Flycast checkout}")
dest=$(realpath -m "${2:-$HOME/Ridge60-console}")
[ "$(uname -m)" = aarch64 ] || { echo "Requires ARM64 Linux"; exit 1; }
[ ! -e "$dest" ] || { echo "Choose a new destination. Existing files left intact."; exit 1; }
command -v python3 >/dev/null
python3 -c 'import curses'
if [ -f "$src/boost.sha256" ]; then
 (cd "$src"; sha256sum -c boost.sha256)
 mkdir "$dest"
 mkdir "$dest/bin"
 cp "$src/boost.so" "$dest/"
 cp "$kit/ridge-boost" "$dest/"
 g++ -std=c++17 -O3 -pthread -I/usr/include/drm -I/usr/include/libdrm "$kit/exact.cpp" -o "$dest/bin/ridge-boost" -lEGL -lGLESv2 -lgbm -ldl
else
 "$kit/build-boost.sh" "$src" "$dest"
fi
mkdir "$dest/games"
cp "$kit/ridge-console" "$dest/"
cd "$dest"
chmod +x ridge-console ridge-boost
sha256sum bin/ridge-boost boost.so ridge-boost ridge-console > boost.sha256
if [ -f "$src/ridgeline.elf" ] && [ "$(sha256sum "$src/ridgeline.elf" | cut -d' ' -f1)" = 941c3e43ce3c3e9e2bd4187850a446017a078e63783642375bbb7cb5267f8f26 ]; then
 ln -s "$src/ridgeline.elf" ridgeline.elf
fi
./ridge-console --check
echo "Add trusted games under $dest/games and run $dest/ridge-console"
