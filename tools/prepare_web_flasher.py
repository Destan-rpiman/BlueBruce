"""Publish only the three M5StickS3 build images used by the static web flasher."""
import argparse
import hashlib
import json
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[1]
PARTS = (
    ("bootloader.bin", 0x0000, 0x8000),
    ("partitions.bin", 0x8000, 0x9000),
    ("firmware.bin", 0x10000, 0x4F0000),
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / ".pio/build/m5stack-sticks3")
    args = parser.parse_args()
    images = []
    for name, offset, limit in PARTS:
        source = args.build_dir / name
        before = source.stat()
        data = source.read_bytes()
        after = source.stat()
        if before.st_mtime_ns != after.st_mtime_ns or before.st_size != after.st_size:
            raise SystemExit(f"{name} changed while being read; wait for the build to finish.")
        if not 0 < len(data) <= limit - offset:
            raise SystemExit(f"{name} is empty or exceeds its flash region.")
        if name != "partitions.bin" and (
            len(data) < 24 or data[0] != 0xE9 or struct.unpack_from("<H", data, 12)[0] != 9
        ):
            raise SystemExit(f"{name} is not an ESP32-S3 image.")
        if name == "partitions.bin":
            factory = [
                struct.unpack_from("<II", data, pos + 4)
                for pos in range(0, len(data) - 31, 32)
                if data[pos:pos + 4] == b"\xaa\x50\x00\x00"
            ]
            if factory != [(0x10000, 0x4E0000)]:
                raise SystemExit("Partition table does not match the M5StickS3 factory layout.")
        images.append((name, offset, data))

    output = ROOT / "web/firmware"
    output.mkdir(parents=True, exist_ok=True)
    manifest = {
        "name": "BlueBruce for M5StickS3",
        "board": "m5stack-sticks3",
        "chip": "ESP32-S3",
        "flashSize": 0x800000,
        "provenance": "Supplied prebuilt PlatformIO images; not rebuilt by the web deployment.",
        "parts": [],
    }
    for name, offset, data in images:
        (output / name).write_bytes(data)
        manifest["parts"].append({
            "name": name,
            "offset": offset,
            "size": len(data),
            "sha256": hashlib.sha256(data).hexdigest(),
        })
        print(f"{name}: {len(data):,} bytes at 0x{offset:05X}")
    (output / "manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )


if __name__ == "__main__":
    main()
