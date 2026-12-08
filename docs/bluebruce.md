# BlueBruce

Experimental Bruce fork focused on the BlueMatrix menu, readable fixed-size text and BLE Turkish Q. Based on [BruceDevices/firmware](https://github.com/BruceDevices/firmware); upstream copyright and [license](../LICENSE) remain unchanged. Use security features only on devices and networks you own or have permission to test.

## Changes

- M5StickS3 two-button carousel: double-click selection/back classification uses a **50 ms** interval. A single navigation click waits for classification instead of briefly showing the wrong neighbor on a double click. This interval is not a measured end-to-end display latency; button debounce and frame time also apply.
- Interruptible, coalesced PSRAM-backed carousel motion; the animated background continues while switching cards. Streaming fallback remains available without PSRAM or after allocation failure.
- Reused menu render workspace reduces repeated large allocations. Streaming GIF playback handles its end-of-loop trailer instead of appearing to stop after a loop. These are specific freeze/stutter mitigations, **not proof that every intermittent freeze is resolved**.
- Anti-aliased fixed-cell text retains legacy cursor advances, widths and heights. The bundled font is licensed in `assets/fonts/`. Native menu text and baked GIF labels are separate rendering paths.
- BlueMatrix GIF labels are smoothed without resizing their original text rectangles or changing non-text pixels. The 19 GIFs retain all 456 frames, canvas dimensions, delays, disposal methods and frame extents. Menu/background assets remain **240 × 105**; boot remains **240 × 135**. Other displays center the original assets; they are not stretched to fill a different panel.
- BlueMatrix becomes the default when no usable theme is selected. Valid saved custom themes are respected. Missing theme files fall back safely to built-in artwork.
- BLE-only **Turkish Q (BLE)** layout; no new Turkish virtual/on-screen keyboard arrangement.

## BLE Turkish Q

1. On the receiving computer/phone, choose **Turkish Q**, with **Caps Lock off**.
2. On BlueBruce, open **Bluetooth → Keyboard Layout → Turkish Q (BLE)**. The existing **Config → BadUSB/BLE → Keyboard Layout** route selects the same setting.
3. Open **Bluetooth → BLE Keyboard**, pair with your own receiving device, and send text. The layout also applies to BLE text payloads.

The firmware sends HID key positions, not a request to change the host's language. A US-layout host will produce the wrong characters. The UTF-8 text path supports Turkish letters, ASCII punctuation, AltGr and dead-key sequences. Raw function/navigation/modifier keys retain their existing semantics. Unsupported or malformed UTF-8 is rejected instead of being sent as accidental raw keys. USB HID and the on-device key grid are not converted to Turkish Q by this feature. Existing non-Turkish layouts retain their legacy byte path.

## Theme installation

Copy the runtime `BlueMatrix/` folder to the root of SD or LittleFS, so the descriptor is `/BlueMatrix/BlueMatrix.json`. Source-only `fonts/` and `ASSET-MANIFEST.json` need not be installed on the device. The runtime package has **23 files, 860,525 bytes**.

**CYD-2432S028 requires SD for this theme.** Its normal 4 MB partition table provides only 192 KiB LittleFS, which cannot hold the full theme. Do not flash an M5StickS3 filesystem image to a CYD or repartition silently. The original 16 MB T-Embed and CC1101 variant are different targets; see [ports and pinouts](bluebruce-ports.md).

A device-specific LittleFS backup may contain credentials, configuration and user scripts. Such backups and personalized filesystem images are **not public release assets**. Installing a generic filesystem image destroys the old filesystem; back it up first.

## Build

Clone submodules, then build the exact environment matching the hardware:

```sh
git clone --recurse-submodules https://github.com/Destan-rpiman/BlueBruce.git
cd BlueBruce
python -m pip install platformio requests esptool intelhex
python -m platformio run -e m5stack-sticks3
# Alternative exact targets:
python -m platformio run -e lilygo-t-embed
python -m platformio run -e lilygo-t-embed-cc1101
python -m platformio run -e CYD-2432S028
```

Linux builds also need `gcc-multilib` and `libc6-dev-i386` for the bundled JavaScript header generator. The project owns a revision-pinned DisplayDrivers anti-aliasing patch, applied by `tools/patch_displaydrivers_smooth_font.py`; an unknown/conflicting backend fails instead of silently overwriting it.

`firmware.bin` under `.pio/build/<environment>/` is an **application image**, not a complete image for address zero. Public part bundles contain firmware, bootloader and partition table separately. Use the matching device, MCU, flash size and partition layout. [Release validation](bluebruce-validation.md) distinguishes compilation/readback checks from physical tests. GitHub CI build artifacts are experimental, not hardware certification.

## Test limits

Automated tests cover the pure input/motion state machine, the actual BLE text method bodies with bounded report mocks, anti-aliased font metrics/reproducibility, GIF pixel/timing invariants and theme fallback source contracts. They do not establish physical click latency, real host BLE behavior, thermal/battery behavior or long-session stability. **All T-Embed and CYD ports are UNTESTED on hardware.** Other upstream board environments remain outside this fork's validated release scope.
