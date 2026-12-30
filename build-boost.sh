#!/bin/sh
set -eu
kit=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
src=$(realpath "${1:?Provide a recursive Flycast checkout}")
dest=${2:-"$PWD/Ridge60-Boost"}
[ "$(uname -m)" = aarch64 ] || { echo "Use an ARM64 Linux build host"; exit 1; }
test "$(git -C "$src" rev-parse HEAD)" = fca27f0acddac84e997ecf4bfb2e6e12a8df8ecc || { echo "Wrong Flycast revision. See README.md" >&2; exit 1; }
test -z "$(git -C "$src" status --porcelain)" || { echo "Use a clean Flycast checkout" >&2; exit 1; }
modules=$(git -C "$src" submodule status --recursive)
if printf '%s\n' "$modules" | grep -q '^[+U-]'; then
 echo "Initialize submodules at the pinned revisions. See README.md" >&2
 exit 1
fi
dest=$(realpath -m "$dest")
case "$dest/" in "$src/"*) echo "Use a destination outside Flycast"; exit 1;; esac
mkdir "$dest"
mkdir "$dest/bin" "$dest/src"
(cd "$src" && tar --exclude=.git -cf - .) | tar -xf - -C "$dest/src"
for f in rend/gles/gles.cpp rend/gles/gldraw.cpp rend/TexCache.cpp hw/pvr/pvr_mem.cpp rec-ARM64/rec_arm64.cpp hw/aica/sgc_if.cpp; do
 sed -i 's/\r$//' "$dest/src/core/$f"
done
patch -d "$dest/src" -p1 --batch --fuzz=0 < "$kit/boost.patch"
cmake -S "$dest/src" -B "$dest/build" -DCMAKE_BUILD_TYPE=Release -DLIBRETRO=ON -DUSE_GLES=ON -DUSE_VULKAN=OFF -DUSE_LUA=OFF -DUSE_DREAMLINK_DEVICES=OFF -DUSE_HOST_LIBZIP=OFF -DUSE_BREAKPAD=OFF -DUSE_OPENMP=OFF -DCMAKE_C_FLAGS=-mcpu=cortex-a53 -DCMAKE_CXX_FLAGS=-mcpu=cortex-a53
cmake --build "$dest/build" -j "${JOBS:-2}" --target flycast_libretro
cp "$dest/build/flycast_libretro.so" "$dest/boost.so"
g++ -std=c++17 -O3 -pthread -I/usr/include/drm -I/usr/include/libdrm "$kit/exact.cpp" -o "$dest/bin/ridge-boost" -lEGL -lGLESv2 -lgbm -ldl
cp "$kit/ridge-boost" "$dest/"
cd "$dest"
chmod +x ridge-boost
sha256sum bin/ridge-boost boost.so ridge-boost > boost.sha256
echo "Put your Ridgeline ELF at $dest/ridgeline.elf and run ./ridge-boost check"
