# M5StickS3 BlueMatrix carousel

BlueMatrix menu GIFs already contain the selected card and its two neighbours.
Sliding an entire 240px screenshot therefore makes a one-item change look like
multiple cards were skipped. The opt-in compositor instead moves each card one
87px slot, smoothly interpolating between the side and centre card sizes.

The outgoing GIF, incoming GIF and screen-space Matrix backdrop continue decoding
during the 240ms transition. The destination decoder is retained, so its animation
does not restart when the transition ends. Allocation, format or decoding errors
fall back to normal menu rendering. Themes without `carousel_background` keep the
general-purpose full-screen transition.

## Build and regression checks

```sh
python -m platformio run -e m5stack-sticks3 -j 8
xtensa-esp32s3-elf-g++ -std=c++17 -Wall -Wextra -Werror \
  -fconstexpr-ops-limit=100000000 -fsyntax-only -I include tests/carousel_motion_test.cpp
```

The compiler evaluates the tests, including both full-frame endpoints, pixel
source bounds, colour byte order, monotonic easing and the exact one-slot step.

## Theme

Install `extras/BlueMatrix` at `/BlueMatrix` on the existing LittleFS filesystem.
Its JSON must include `carousel_background: "gif/carousel-background.gif"`.
This opt-in expects the BlueMatrix 240x105 layout: centre rectangle (77,3,87,90),
side rectangles (5,17,57,68) and (179,17,57,68). Menu GIFs and the backdrop use
24 frames at 50ms per frame. Keep `label: 0`, `gifDuration: -1`, and carousel
main-menu style. The backdrop can be regenerated with Pillow:

```sh
python tools/generate_bluematrix_backdrop.py extras/BlueMatrix \
  --font-source .pio/libdeps/m5stack-sticks3/M5GFX/src/lgfx/Fonts/glcdfont.h
```

Do not replace a device's filesystem with a theme-only image. Preserve its existing
files and configuration when adding the theme. Back up flash before flashing and
check the device partition table; the stock application is at 0x10000 and LittleFS
is at 0x4F0000 with size 0x300000. Do not flash device backups or personal
configuration to GitHub.

## Device acceptance

Exercise next, previous, repeated next/previous and wraparound. Each press must
move exactly one card. Matrix rain and icon effects must advance during motion.
Serial diagnostics report `step=87` and `rain_frames` greater than zero. Confirm
the destination GIF continues instead of restarting and return from a submenu
without a stale frame or reset. Serial diagnostics do not establish visual quality;
check the physical display too.
