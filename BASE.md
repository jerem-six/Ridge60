# Ridge60

An experimental Flycast patch and Linux launcher for the Allwinner H618 and Mali-G31. The first workload is **Ridgeline**, a Dreamcast homebrew driving game. The goal is to measure what the hardware can deliver at native 640×480 over HDMI with stereo audio.

## What ran on the Orange Pi Zero 2W

4 GB board, two passive heatsinks, Panfrost on Mesa 25.0.7, direct DRM/KMS output at 60 Hz and ALSA stereo at 44.1 kHz. Each row covers 3,600 emulated ticks, roughly one minute of scripted driving.

| Drive | Guest speed | HDMI flips | Duplicate callbacks | Missed refreshes | Peak |
|---|---:|---:|---:|---:|---:|
| [Solo](results/solo.txt) | 100.12% | 3,598 | 2 | 0 | 79.7 °C |
| [Three CPU trucks](results/rivals.txt) | 100.06% | 3,600 | 0 | 0 | 80.6 °C |
| [Three CPU trucks, repeat](results/rivals-repeat.txt) | 99.98% | 3,599 | 1 | 4 | 80.8 °C |
| [Three CPU trucks, deeper queue](results/rivals-buffered.txt) | 100.04% | 3,600 | 0 | 1 | 80.6 °C |

**The repeat missed four refreshes.** We reached full speed in short runs. Longer sessions, other tracks, other games, KICKPI K2B V2, physical controllers and sound at the speakers still need independent testing. These results don't establish a speedup over stock Flycast.

### How to read the numbers

The input script selects the race, varies throttle and holds a tight turn. The runner excludes 480 warm-up ticks and 660 setup ticks. It waits for queued video to finish before stopping the clock. Guest speed is ticks divided by elapsed seconds and the game's 59.9453 Hz target. Values just over 100% are possible on a 60 Hz screen. Missed refreshes count extra display periods between flips. A duplicate guest callback produces no new flip.

All four measured drives recorded zero ALSA underruns, errors, inserted silence or stretching. Setup and manual play use adaptive audio. Some queued setup samples carry over into the timed drive. The linked files contain selected runner output. The builds used for these measurements were cross-compiled.

## Build on ARM64 Linux

Use a clean recursive [Flycast](https://github.com/flyinghead/flycast) checkout at the revision below. Install its libretro build dependencies plus Git, GNU patch, CMake, a C++17 compiler, EGL, GLES, GBM and libdrm development headers and the ALSA runtime. On Debian the graphics development packages include `libegl-dev libgles-dev libgbm-dev libdrm-dev`. Allow space for a second source tree. See [the K2B validation notes](README.md) for native build dependencies and the separate short test.

Run from this repository with two unused sibling paths.

```sh
sha256sum -c SOURCE.sha256
git clone https://github.com/flyinghead/flycast.git ../flycast-ridge60
git -C ../flycast-ridge60 checkout --detach fca27f0acddac84e997ecf4bfb2e6e12a8df8ecc
git -C ../flycast-ridge60 submodule update --init --recursive
./build-boost.sh ../flycast-ridge60 ../ridge60-run
cd ../ridge60-run
```

Supply your own trusted Ridgeline executable as `ridgeline.elf` in the run directory. The tested ELF has SHA-256 `941c3e43ce3c3e9e2bd4187850a446017a078e63783642375bbb7cb5267f8f26`. This source release includes no game, BIOS, emulator binary or board image.

## Run

Use an active HDMI console with no desktop compositor holding DRM master. Run as a regular user with permission to access the display, GPU, audio and, for manual play, the gamepad. Start with low monitor volume. Keep the board cooled. An earlier experiment exceeded 86 °C. The runner checks for 83 °C during gameplay. This depends on readable thermal sensors.

```sh
./ridge-boost check
./ridge-boost solo
./ridge-boost rivals
```

The check verifies file hashes and looks for Panfrost, the display mode and an HDMI PCM. A drive opens the devices. If detection fails, inspect `aplay -l` and set `RIDGE_PCM` to your HDMI PCM. Each drive creates a new `boost-*` directory with flip sequences, timing data and raw captures. Normal exit restores the previous display mode. For experimental evdev play use `./ridge-boost pad` and press Start + Select to exit.

## What changed

- **Rendering** moves fog work to vertices, batches compatible alpha-tested draws and reduces distant geometry. Per-strip sorting, edges, fog and terrain can differ from stock.
- **Emulation** shortens ARM64 memory access sequences, uses NEON vector math and specializes common AICA mixer paths. Floating-point rounding can affect gameplay. The launcher assigns the emulation thread to CPU 3 and other workers to CPUs 0–2.
- **Presentation** separates HDMI flips from rendering. The default has eight buffers and a two-fence GPU limit. For the optional experiment, apply `patch -p1 < buffered.patch` in a separate copy of this kit after verifying its checksum, build into a fresh directory and run `RING=12 ./ridge-boost rivals`. Four more buffers can add up to 67 ms of latency. The larger audio FIFO also changes queueing.

Use a separate installation for other games. The build patches a copy and leaves the upstream checkout intact. No boot, voltage or clock changes are required by the scripts.

## Reproducing a result

Include board and memory size, cooling, kernel, Mesa version, HDMI mode, game hash, run mode and the final PCM, HDMI, temperature and tick counters in a GitHub issue. Include repeats and slow runs. Review logs for private paths before sharing.

Ridge60 is an independent experiment built on Flycast and the libretro API. See [LICENSE](LICENSE) for the GNU GPL v2 text and [libretro.h](libretro.h) for the header's separate permission notice. Upstream authors retain their copyrights.
