# BlueBruce validation record — 2026-12-08

This is an experimental source release. **T-Embed and CYD ports are UNTESTED on physical hardware.** Compile success, flash readback and real device acceptance are separate checks.

## Focused checks completed

| Scope | Evidence / command | Result |
| --- | --- | --- |
| Two-button state machine | `xtensa-esp32s3-elf-g++ -std=c++17 -fsyntax-only -Iinclude tests/carousel_input_test.cpp` | Exit 0; 29 compile-time assertions |
| Carousel motion/geometry | `xtensa-esp32s3-elf-g++ -std=c++17 -fsyntax-only -fconstexpr-ops-limit=1000000000 -Iinclude tests/carousel_motion_test.cpp` | Exit 0; 22 compile-time assertions |
| Menu integration source contracts | `python -B tests/test_menu_gif_latency.py` | Exit 0; 14 tests |
| BLE Turkish Q | `python -B tests/test_ble_turkish_q.py --compiler <ESP32-S3-g++> --artifacts <temporary-folder>` | Exit 0; pure helper plus four actual production methods with bounded HID report mocks |
| Smooth font | `python -B tests/test_smooth_font.py` | Exit 0; 8 tests, including SCons execution without `__file__` and pristine/repeat/conflict patch replay |
| Font atlas | `python -B tools/generate_smooth_font.py --check` | Exit 0; 591 anti-aliased fixed-size glyph cells |
| Font patch | `python -B tools/patch_displaydrivers_smooth_font.py --check` | Exit 0; exact pinned DisplayDrivers backend |
| Default theme | `python -B tests/test_default_theme.py` | Exit 0; 10 source-contract tests |
| GIF invariants | Four read-only `test_bluematrix_assets` cases, direct original-file comparison and in-memory deterministic encode | Exit 0; 19 GIFs / 456 frames; exact geometry/timing and non-text RGB |
| Release workflows | PyYAML parse plus matrix/guard/artifact assertions | Exit 0; exact four environments, no public personalized filesystem |

These are logic/file/source-contract checks, not physical BLE pairing, measured button latency or complete dynamic filesystem/theme execution.

## Firmware builds

The first local four-target attempt stopped before compilation because PlatformIO's SCons extra-script context omitted `__file__`. The hook now gets the project directory from the exported environment; a regression test reproduces that context. The failed attempt is retained in private local evidence, not presented as a successful build.

The corrected four-target build is running separately under the local evidence directory and the GitHub workflow is queued for this commit. Until both produce final evidence, do not treat local `.pio` files or an uncompleted CI run as verified release binaries.

## LittleFS preparation

A read-only, full-flash backup of the connected 8 MB M5StickS3 was verified before modification. The fresh desktop copy and prepared filesystem contain **52 files**, including **16 existing JavaScript files**. Only `/BlueMatrix` was replaced; all other files and both configuration files remain byte-identical. The 23 runtime theme files total **860,525 bytes**. The packed 3 MiB filesystem was mounted read-only and every file hash compared; **1,839,104 bytes** remain free.

The filesystem image and its per-device verification hashes remain private.

This is a **private personalized** image. It, raw flash backups, credentials, device identifiers and user scripts are never public release files. Preparation is not proof of a completed device upload.

## Remaining physical acceptance

- Real button timing/feel, double-click selection, rapid reversal and submenu re-entry.
- Visual text quality, animated rain continuity and low-memory fallback behavior.
- BLE pairing and actual Turkish Q output on a host configured for Turkish Q with Caps Lock off.
- Long-session freeze/stability, battery and thermal testing.
- Every T-Embed/CYD hardware test, including the documented microphone/reset uncertainties.

Very early reversed input can still snap to an animation endpoint; full continuous-velocity retargeting is not implemented. The allocation/handle/trailer changes address specific code risks, not a proven physical root cause for every freeze.
