# BlueBruce ports and pinouts

> **UNTESTED:** `lilygo-t-embed`, `lilygo-t-embed-cc1101` and `CYD-2432S028` have not been run on physical hardware for this release. A successful compile is not a hardware test. Pin assignments reuse upstream board definitions and were checked against the sources below; unresolved hardware differences are retained and called out rather than guessed.

Only these exact environments are in the BlueBruce release matrix:

| Environment | MCU | Flash / PSRAM | Display | Status |
| --- | --- | --- | --- | --- |
| `m5stack-sticks3` | ESP32-S3 | 8 MB / 8 MB OPI | ST7789P3, 135×240 | Connected development device; see validation record, not full functional certification |
| `lilygo-t-embed` | ESP32-S3 | 16 MB / 8 MB OPI | ST7789, 170×320 | **UNTESTED** |
| `lilygo-t-embed-cc1101` | ESP32-S3 | 16 MB / 8 MB OPI | ST7789, 170×320 | **UNTESTED** |
| `CYD-2432S028` | ESP32 | 4 MB / none | ILI9341, 240×320; XPT2046 resistive touch | **UNTESTED** |

Do not substitute CYD-2USB, capacitive W328C, ST7796 3.5-inch or launcher builds. Those are different upstream environments, outside this release's checked scope. `LAUNCHER_CYD-*` enables `LITE_VERSION`, which removes BLE Keyboard; use the normal exact target above for BLE Turkish Q.

## Display GPIOs

`—` means no connected MISO/reset control, not a spare recommended pin.

| Environment | SCK | MOSI | MISO | CS | DC | RST | Backlight |
| --- | --- | --- | --- | --- | --- | --- | --- |
| StickS3 | 40 | 39 | — | 41 | 45 | 21 | 38 |
| Original T-Embed | 12 | 11 | — | 10 | 13 | 9 | 15 |
| T-Embed CC1101 | 11 | 9 | 10 | 41 | 16 | 40* | 21 |
| CYD-2432S028 | 14 | 13 | 12 | 15 | 2 | tied to EN (`TFT_RST=-1`) | 21 |

*CC1101 LCD reset is unresolved in the manufacturer's own documentation: schematic IO40, factory software `-1`; IO40 is also speaker LRCLK. BlueBruce preserves upstream `TFT_RST=40`, **not a verified fix**. Confirm the exact board revision before changing it.

## Input, SD and onboard radio

| Environment | Input | SD SCK / MOSI / MISO / CS |
| --- | --- | --- |
| StickS3 | KEY1=11, KEY2=12 | **External module only:** 5 / 6 / 4 / 7; no onboard slot |
| Original T-Embed | Encoder A=2, B=1, press=0 | 40 / 41 / 38 / 39 |
| T-Embed CC1101 | Encoder A=4, B=5, press=0, back=6 | 11 / 9 / 10 / 13 |
| CYD-2432S028 | XPT2046 CLK=25, MOSI=32, MISO=39, CS=33, IRQ=36; BOOT=0 | 18 / 23 / 19 / 5 |

The **CC1101 variant only** has an onboard CC1101: SPI SCK=11/MOSI=9/MISO=10, CS=12, GDO0=3/GDO2=38, SW1=47/SW0=48. The original T-Embed has no onboard CC1101. SPI sharing and chip-select discipline remain important; do not wire an external module based on a different variant's table.

Original T-Embed microphone support is **unverified/inconsistent**: inherited firmware config uses PDM CLK=21/DATA=14, whereas the factory ES7210 path uses BCLK=47/LRCK=21/DIN=14/MCLK=48. No working microphone claim is made. No blind pin rewrite is included.

## Memory and animation limits

- CYD normal `custom_4Mb_full.csv` gives LittleFS **196,608 bytes**. BlueMatrix runtime is **860,525 bytes**, so install `/BlueMatrix/` on SD. A missing theme uses built-in icons. The partition layout is not enlarged at the expense of firmware space or existing data.
- CYD has no PSRAM. It uses the centered streaming GIF fallback, **not** the full PSRAM carousel slide. A bounded GIF-loop reset addresses the streaming end-of-loop stall.
- The **50 ms double-click interval** belongs to the M5 two-button path. T-Embed's rotary encoder and CYD's touch input retain their native handling; this is not a universal 50 ms input-latency claim.
- Original asset dimensions are preserved across panels. Full-screen stretching, newly designed CYD artwork and physical touch calibration verification are not claimed.

## Source locations

- `boards/m5stack-sticks3/{m5stack-sticks3.ini,interface.cpp}`
- `boards/lilygo-t-embed-cc1101/{lilygo-t-embed.ini,lilygo-t-embed-cc1101.ini,interface.cpp}`
- `boards/CYD-2432S028/{CYD-2432S028.ini,interface.cpp}`
- `lib/CYD-touch/CYD28_TouchscreenR.h`

## Hardware references (checked 2026-12-08)

- M5Stack: [StickS3 specifications and PinMap](https://docs.m5stack.com/en/core/StickS3#pinmap).
- LILYGO: [original T-Embed specifications](https://wiki.lilygo.cc/products/t-embed-series/t-embed/#specifications), [original factory pin configuration](https://github.com/Xinyuan-LilyGO/T-Embed/blob/main/examples/factory/pin_config.h#L21-L54).
- LILYGO CC1101: [factory pin definitions](https://github.com/Xinyuan-LilyGO/T-Embed-CC1101/blob/master/examples/utilities.h#L7-L93), [V1.0 schematic](https://github.com/Xinyuan-LilyGO/T-Embed-CC1101/blob/master/hardware/T-Embed-CC1101%20V1.0%2024-07-29.pdf), [manufacturer's LCD reset uncertainty note](https://github.com/Xinyuan-LilyGO/T-Embed-CC1101/blob/master/docs/pinmap_cn.md#L107).
- Guition/Sunton: [ESP32-2432S028R product](https://www.guition.com/esp32-display-module/2-8-inch-esp32-display-module), [model/memory list](https://www.guition.com/model-selection).
- [Archived original CYD vendor schematics](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display/tree/main/OriginalDocumentation/5-Schematic) are community-hosted copies, **not** a manufacturer-operated repository.
