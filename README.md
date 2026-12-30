# Ridge60 • H618 console preview

Development branch for 0.4.0. For the published benchmark use [v0.3.0](https://github.com/jerem-six/Ridge60/releases/tag/v0.3.0).

## Play with a USB controller

On ARM64 Linux with the build prerequisites below, pass either a verified native Ridge60 build directory or the pinned Flycast checkout to the installer. Use a new output directory. The installer reuses an existing verified core or builds the patched core from source. It leaves the original installation in place.

    ./install-console.sh /path/to/native-build "$HOME/Ridge60-console"
    cd "$HOME/Ridge60-console"
    ./ridge-console --check
    ./ridge-console

Use a local terminal with a free HDMI console. Over SSH allocate a terminal with `ssh -t`. The menu appears in that terminal and the game appears on HDMI. The installer links the verified Ridgeline ELF if present. Keep that source directory available. Put other trusted games in `games/`. The menu lists ELF, CHD, GDI, CDI and CUE files. Keep companion tracks together. Only Ridgeline has been tested. The renderer is game-specific and other titles may fail or display incorrectly.

Use the D-pad to select a game vertically and audio horizontally. A launches and B closes the menu. Arrow keys, Enter and Q work in the menu. Gameplay requires a Linux evdev controller with BTN_SOUTH. Start + Select exits. Disconnecting clears held inputs and allows about 30 seconds to reconnect while the game continues. Each session starts fresh and closes after 216,000 ticks at most. Persistent saves are not implemented.

HDMI is the default when available. For line out use `./ridge-console --audio Analog` with powered speakers. Connected BlueALSA A2DP playback devices appear when the menu starts. Pair and connect separately before launching. Set RIDGE_PCM to use another configured ALSA output. The installer does not change system audio defaults or install Bluetooth firmware.

### Validation scope

KICKPI K2B V2 on Debian 13 passed the installer reuse path, library discovery, synthetic gamepad navigation, reconnect and exit tests. The new runner completed a scripted three-truck HDMI drive at 100.0624% with 3,600 consecutive flips. This short test used a tight steering loop. Physical USB input, speaker playback, Bluetooth streaming, additional games, the fresh console build path and the Zero 2W remain unverified. Run `python3 -B test-console.py` on Linux for the fixture tests. The optional test-pad.cpp emits virtual controller events and is for an isolated test console only.

## KICKPI K2B V2 trail test

Version 0.3.0 extends [v0.2.0-experimental](https://github.com/jerem-six/Ridge60/releases/tag/v0.2.0-experimental). Includes the measured runner source, the native build wrapper and the trail launcher. No game or binary included.

## 30-minute cross-build benchmark

On an H618 K2B V2 running Linux 6.18.64-current-sunxi64 and Mesa 25.0.7, Ridgeline with three CPU trucks averaged **100.0005% guest speed** over 108,000 ticks in 1,801.63 seconds. Native 640×480 HDMI delivered 107,980 flips, with 20 duplicate callbacks and 116 single-refresh gaps. Peak sensor reading was 70.2 °C. The slowest approximate minute was 99.82%. Analog ALSA stereo at 44.1 kHz recorded zero xruns and 1,649 inserted silent frames (37 ms). Audible output remains unconfirmed.

The driver reads game-specific positions through libretro, falls back to camera estimates and sends ordinary controller inputs. It traversed Sand Flats Road, Rim Road, Summit Trail and Bighorn Canyon. It spent much of the run retrying the lower climb, including reversing and recovery. Route endpoints are driver proximity checks. Position estimates can jump, so do not infer actual mileage or a verified game completion. Performance can vary. See [BASE.md](BASE.md) for rendering compromises and the original Zero 2W tests.

## Native validation on Kicktrap

The KICKPI K2B V2 built the core and both runners from this kit on Debian 13 ARM64 with GCC 14, CMake 3.31.6 and three parallel jobs. The native smoke test used the packaged trail launcher with a temporary 3,600-tick limit. Its final 30-minute scoring command was replaced with a log summary. The unmodified scorer independently reproduced all 30 saved CSV rows byte for byte on this board. The full 108,000-tick recording above came from a cross-build. The native binary has not completed a fresh 30-minute validation.

For Debian 13, start with the following packages and follow the pinned checkout steps in [BASE.md](BASE.md). The validation board already had some build tools. We staged the Debian curl development headers separately and linked the installed libcurl.so.4 to avoid upgrading system libraries. A standard development install supplies both.

    sudo apt-get install build-essential git patch cmake pkg-config python3 zlib1g-dev libcurl4-openssl-dev libdrm-dev libegl-dev libgles-dev libgbm-dev

The runner uses libretro to read Ridgeline-specific coordinates and drives the truck with emulated controller input. The fallback entries in the log indicate a switch to camera-based position estimates when the vehicle transform is unavailable. Backtracking, hard turns and recoveries vary between runs. No controller is needed for the automated test.

[Native smoke test](evidence/native60/trailrun2.log) on Sand Flats Road and Rim Road with three CPU trucks measured 100.0625% guest speed at native 640×480, 3,600 flips in 3,600 refresh periods, no duplicate callbacks and 70.046 °C peak. The timed analog audio counters recorded zero underruns, errors, inserted silence or stretching. This checks the ALSA path. Speaker output was not confirmed. The previous 1920×1080 mode was restored.

## Check the evidence on any machine with Python 3

    sha256sum -c SOURCE.sha256
    python3 score-trail30.py evidence

The scorer regenerates evidence/minutes.csv from the run log, runner intervals and DRM flip sequence. The local output path was removed from the log. Minute intervals are rounded down to microseconds and include queue effects. Use the high-resolution final wall clock for the full average.

## Run on the K2B

Follow the ARM64 prerequisites and pinned recursive Flycast checkout in BASE.md. From this directory use the commands below instead of the base build command. Use a new output directory. Supply the exact Ridgeline ELF identified in BASE.md. The launcher checks its hash before reading game-specific data.

    ./build-trail.sh ../flycast-ridge60 ../trail-run
    cd ../trail-run
    cp /path/to/your/ridgeline.elf ./ridgeline.elf
    ./trail30

Use a free HDMI console, Panfrost, the ALSA Codec device and readable thermal sensors. Provide cooling. The runner stops at 83 °C during gameplay. Start with low amplifier volume. Run logs and captures go into a fresh trail-* directory. No changes to system audio defaults are needed.
