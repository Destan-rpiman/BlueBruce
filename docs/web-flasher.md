# BlueBruce web flasher

Open **https://Destan-rpiman.github.io/BlueBruce/** in desktop Chrome or Edge,
connect an **M5StickS3** with a USB data cable, click **Flash**, and choose its
serial port. The installer connects, writes all three bundled files, verifies
each write, and attempts to restart the device. No local file selection is needed.

This installer is only for M5StickS3 with **ESP32-S3 and 8 MB flash**.
Chip detection cannot distinguish M5StickS3 from another board using the same chip.
Do not use it for M5StickC, StickC Plus, or StickC Plus2.

| Image | Flash offset |
| --- | --- |
| bootloader.bin | 0x0000 |
| partitions.bin | 0x8000 |
| firmware.bin | 0x10000 |

Offsets match `build.py` and the factory application in `custom_8Mb.csv`.
The installer keeps the supplied bootloader's flash parameters.

Flashing replaces the current bootloader, partition table, and application.
Back up important device data first. The installer does not perform a full-chip
erase or write NVS/LittleFS images; existing data may be incompatible with the
new firmware. Keep USB connected until flashing completes.

## Connection help

- Use desktop Chrome or Edge over HTTPS. Firefox, Safari, and most mobile
  browsers do not provide the required Web Serial API.
- Close PlatformIO serial monitors, M5Burner, and other apps using the port.
- If automatic connection fails, put M5StickS3 in download mode: hold the
  power button until the green LED blinks, then release it and retry. See the
  [M5Stack StickS3 documentation](https://docs.m5stack.com/en/core/StickS3).
- If the device stays in download mode after success, unplug and reconnect USB.
- A failed or unplugged session can be retried with Flash.

## Firmware artifacts

The initial images come from the supplied local `m5stack-sticks3` PlatformIO
build. The web deployment does not rebuild firmware and does not establish a
reproducible source revision for those prebuilt images. Hardware flashing must
still be verified on a physical M5StickS3.

Only `bootloader.bin`, `partitions.bin`, and `firmware.bin` are published.
Personalized filesystem images, backups, credentials, and user scripts are not
copied. `web/firmware/manifest.json` records exact sizes, offsets, and SHA-256
hashes. All three downloads must pass validation before flashing is enabled.
The installer rejects non-S3 chips, incompatible flash sizes, and invalid images.
Read-back MD5 verification is enabled for every flashed image.

To publish a new build, run from the repository root:

```sh
python tools/prepare_web_flasher.py --build-dir .pio/build/m5stack-sticks3
node --test tests/web_flasher.test.mjs
```

Commit the three images and updated manifest together. Push to `main` to deploy.
The Pages workflow validates the installer and bundled binaries before publishing.

## Local preview

```sh
python -m http.server 8000 --directory web --bind 127.0.0.1
```

Open `http://localhost:8000/`. Web Serial requires HTTPS or localhost; opening
`index.html` directly from disk does not work.

The installer serves its pinned esptool-js bundle locally. It needs no npm build,
CDN, or backend. See `web/vendor/NOTICE.md` for library attribution.
