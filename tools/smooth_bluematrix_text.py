#!/usr/bin/env python3
"""Replace only BlueMatrix's fixed text labels with supersampled OFL font outlines.

Requires Python 3.10+ and Pillow 13.0.0. The immutable original theme is an
explicit input, never an output. Regeneration keeps every GIF's canvas, frame
count, delay, loop, disposal and original image-descriptor rectangle. No artwork
is resampled or requantized: all pre-existing non-text RGB values stay exact.

Example:
  python tools/smooth_bluematrix_text.py --source ../original/BlueMatrix \
      --output extras/BlueMatrix --report-dir /path/to/reports
"""
from __future__ import annotations

import argparse
import hashlib
import io
import json
import math
from pathlib import Path
import shutil
import struct

from PIL import Image, ImageChops, ImageDraw, ImageFont

FONT_NAME = "ChakraPetch-SemiBold.ttf"
FONT_SHA256 = "45264de3204ddbd5fb3e14a2402acd5c630d16650ae5fc221d2c52da46a6734b"
SCALE = 8
LEVELS = 15
LABELS = {
    "wifi": "WIFI", "ble": "BLUETOOTH", "ethernet": "ETHERNET",
    "rf": "SUB-GHZ", "rfid": "NFC / RFID", "ir": "INFRARED",
    "fm": "FM RADIO", "files": "FILES", "gps": "GPS",
    "nrf": "NRF 2.4G", "interpreter": "JAVASCRIPT", "lora": "LORA",
    "others": "TOOLS", "clock": "CLOCK", "connect": "CONNECT",
    "config": "SETTINGS", "wire": "WIRE",
}
SIDE_LABELS = {**LABELS, "ble": "BLE", "ir": "IR", "rfid": "RFID",
               "nrf": "NRF 2.4G", "interpreter": "JS"}


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def subblocks_end(data, pos):
    while data[pos]:
        pos += data[pos] + 1
    return pos + 1


def parse_gif(data):
    """Read GIF framing without making Pillow choose new delta rectangles."""
    assert data[:6] in (b"GIF87a", b"GIF89a")
    packed = data[10]
    end = 13 + (3 * 2 ** ((packed & 7) + 1) if packed & 128 else 0)
    header, pos, pending, frames = data[:end], end, [], []
    while data[pos] != 0x3B:
        if data[pos] == 0x21:
            stop = subblocks_end(data, pos + 2)
            pending.append(data[pos:stop])
            pos = stop
        else:
            assert data[pos] == 0x2C
            descriptor = data[pos:pos + 10]
            x, y, w, h, flag = struct.unpack("<HHHHB", descriptor[1:])
            pos += 10
            palette = b""
            if flag & 128:
                count = 3 * 2 ** ((flag & 7) + 1)
                palette, pos = data[pos:pos + count], pos + count
            stop = subblocks_end(data, pos + 1)
            frames.append({"extensions": pending, "extent": (x, y, x + w, y + h),
                           "descriptor": descriptor, "palette": palette,
                           "lzw": data[pos:stop]})
            pending, pos = [], stop
    assert not pending
    return header, frames


def metadata(path):
    im = Image.open(path)
    result = {"bytes": Path(path).stat().st_size, "sha256": digest(path),
              "size": list(im.size), "frames": im.n_frames,
              "loop": im.info.get("loop"), "durations": [], "disposals": [],
              "extents": [], "palette_entries": []}
    _, packets = parse_gif(Path(path).read_bytes())
    for i in range(im.n_frames):
        im.seek(i)
        result["durations"].append(im.info.get("duration"))
        result["disposals"].append(im.disposal_method)
        result["extents"].append(list(im.dispose_extent))
        p = packets[i]["palette"]
        result["palette_entries"].append(len(p) // 3 if p else 2 ** ((Path(path).read_bytes()[10] & 7) + 1))
    im.close()
    return result


def label_regions(name, image, order):
    if name == "carousel-background":
        return []
    if name == "boot":
        candidates = [("Bruce", (25, 31, 216, 52)),
                      ("M5StickS3", (25, 54, 216, 67)),
                      ("Ready For Hacking?", (25, 74, 216, 88))]
    else:
        neighbors = order["neighbors"][name]
        candidates = [(SIDE_LABELS[neighbors["left"]], (8, 70, 61, 80)),
                      (LABELS[name], (82, 72, 159, 89)),
                      (SIDE_LABELS[neighbors["right"]], (181, 70, 233, 80))]
        if name in ("nrf", "fm"):
            candidates.append(("2.4" if name == "nrf" else "FM", (129, 51, 145, 58)))
    regions = []
    for text, search in candidates:
        crop = image.crop(search)
        bb = crop.getbbox()
        assert bb is not None, (name, text)
        box = tuple(v + o for v, o in zip(bb, (search[0], search[1], search[0], search[1])))
        regions.append({"text": text, "box": box})
    return regions


def text_mask(text, size, font):
    """8x outline rasterization, fitted to the original *same* text bounds.

    Fit once at high resolution, never blur a source bitmap. A BOX reduction
    integrates outline coverage and cannot ring beyond the original bounds.
    """
    high_font = ImageFont.truetype(str(font), 192)
    bbox = high_font.getbbox(text)
    ink = Image.new("L", (bbox[2] - bbox[0], bbox[3] - bbox[1]))
    ImageDraw.Draw(ink).text((-bbox[0], -bbox[1]), text, font=high_font, fill=255)
    ink = ink.crop(ink.getbbox())
    high = ink.resize((size[0] * SCALE, size[1] * SCALE), Image.Resampling.LANCZOS)
    mask = high.resize(size, Image.Resampling.BOX)
    assert mask.getbbox() == (0, 0, *size), (text, size, mask.getbbox())
    return mask


def palette_frame(original, regions, masks):
    """Append text coverage ramps; retain every original artwork color exactly."""
    colors = sorted({color for count, color in original.getcolors(256)})
    assert len(colors) <= 64
    peaks = []
    for region in regions:
        peak = max((color for count, color in original.crop(region["box"]).getcolors(256)), key=sum)
        peaks.append(peak)
    ramps = [[tuple(round(channel * level / LEVELS) for channel in peak)
              for level in range(LEVELS + 1)] for peak in peaks]
    for ramp in ramps:
        for color in ramp:
            if color not in colors:
                colors.append(color)
    assert len(colors) < 256
    index = {color: i for i, color in enumerate(colors)}
    canvas = Image.new("P", original.size)
    # Keep an unused, valid transparent slot for original GCE transparency flags.
    # Frames contain the exact decoded composite, so no artwork becomes transparent.
    canvas.info["reserved_transparency"] = len(colors)
    palette_size = max(2, 2 ** math.ceil(math.log2(len(colors) + 1)))
    palette = [component for color in colors for component in color]
    canvas.putpalette(palette + [0] * (palette_size * 3 - len(palette)))
    canvas.putdata([index[color] for color in original.get_flattened_data()])
    for region, mask, ramp in zip(regions, masks, ramps):
        patch = Image.new("P", mask.size)
        patch.putpalette(canvas.getpalette())
        patch.putdata([index[ramp[round(coverage * LEVELS / 255)]] for coverage in mask.get_flattened_data()])
        canvas.paste(patch, region["box"][:2])
    return canvas


def encode_with_original_framing(source, output, frames):
    header, packets = parse_gif(source.read_bytes())
    chunks = []
    first_header = None
    previous_rgb = None
    for frame, packet in zip(frames, packets):
        extensions = []
        for ext in packet["extensions"]:
            if ext[:2] == b"!\xf9" and ext[3] & 1:
                remapped = bytearray(ext)
                remapped[6] = frame.info["reserved_transparency"]
                ext = bytes(remapped)
            extensions.append(ext)
        extent = packet["extent"]
        encoded = frame.crop(extent)
        current_rgb = frame.convert("RGB")
        transparent = any(ext[:2] == b"!\xf9" and ext[3] & 1 for ext in extensions)
        if transparent and previous_rgb is not None:
            # Recreate transparent deltas, without changing original rectangles.
            # Avoid repeatedly encoding the large, unchanged card/icon interiors.
            assert all(((ext[3] >> 2) & 7) == 1 for ext in extensions if ext[:2] == b"!\xf9")
            current_pixels = current_rgb.crop(extent).get_flattened_data()
            old_pixels = previous_rgb.crop(extent).get_flattened_data()
            slot = frame.info["reserved_transparency"]
            encoded.putdata([slot if a == b else p for p, a, b in
                             zip(encoded.get_flattened_data(), current_pixels, old_pixels)])
        previous_rgb = current_rgb
        single = io.BytesIO()
        encoded.save(single, format="GIF", optimize=False,
                     interlace=bool(packet["descriptor"][9] & 64))
        sh, sf = parse_gif(single.getvalue())
        global_palette = sh[13:]
        if first_header is None:
            # Preserve logical canvas/background/aspect, use first frame's palette.
            lsd = bytearray(header[6:13])
            lsd[4] = sh[10]
            lsd[5] = 0
            first_header = b"GIF89a" + bytes(lsd) + global_palette
        chunks.extend(extensions)
        desc = bytearray(packet["descriptor"])
        desc[9] = 128 | (sh[10] & 7)
        chunks.extend((bytes(desc), global_palette, sf[0]["lzw"]))
    output.write_bytes(first_header + b"".join(chunks) + b";")


def compare(source, output, regions):
    before, after = metadata(source), metadata(output)
    for key in ("size", "frames", "loop", "durations", "disposals", "extents"):
        assert before[key] == after[key], (source.name, key)
    a, b = Image.open(source), Image.open(output)
    allowed = Image.new("L", a.size)
    for region in regions:
        x0, y0, x1, y1 = region["box"]
        ImageDraw.Draw(allowed).rectangle((x0, y0, x1 - 1, y1 - 1), fill=255)
    outside = ImageChops.invert(allowed)
    changed = []
    for i in range(a.n_frames):
        a.seek(i); b.seek(i)
        diff = ImageChops.difference(a.convert("RGB"), b.convert("RGB"))
        outside_diff = Image.composite(diff, Image.new("RGB", a.size), outside)
        assert outside_diff.getbbox() is None, (source.name, i, "artwork changed")
        changed.append(sum(pixel != (0, 0, 0) for pixel in diff.get_flattened_data()))
    a.close()
    b.close()
    return {"before": before, "after": after, "text_regions": regions,
            "changed_pixels_each_frame": changed,
            "outside_text_pixels_identical_all_frames": True,
            "bytes_delta": after["bytes"] - before["bytes"]}


def comparison_sheet(source, output, report, folder):
    names = ["gif/wifi.gif", "gif/files.gif", "gif/ble.gif", "gif/config.gif", "boot.gif"]
    sheet = Image.new("RGB", (980, len(names) * 310), "#142129")
    draw = ImageDraw.Draw(sheet)
    for row, name in enumerate(names):
        for column, root in enumerate((source, output)):
            im = Image.open(root / name).convert("RGB")
            x, y = column * 490, row * 310
            draw.text((x + 5, y + 5), ("BEFORE  " if column == 0 else "AFTER  ") + name, fill="#d2f4ff")
            sheet.paste(im.resize((480, im.height * 2), Image.Resampling.NEAREST), (x + 5, y + 22))
    sheet.save(folder / "before-after.png")
    items = list(report)
    contact = Image.new("RGB", (756, ((len(items) + 2) // 3) * 158), "#142129")
    draw = ImageDraw.Draw(contact)
    for i, name in enumerate(items):
        x, y = i % 3 * 252, i // 3 * 158
        draw.text((x + 4, y + 2), name, fill="#d2f4ff")
        contact.paste(Image.open(output / name).convert("RGB"), (x + 4, y + 20))
    contact.save(folder / "after-contact.png")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--report-dir", type=Path, required=True)
    parser.add_argument("--font", type=Path)
    args = parser.parse_args()
    source, output, folder = args.source.resolve(), args.output.resolve(), args.report_dir.resolve()
    assert source != output and source not in output.parents and output not in source.parents
    assert not (output / "gif").exists(), "Output theme already exists; choose a fresh output directory"
    font = args.font or output / "fonts" / FONT_NAME
    assert font.is_file(), "Provide --font or bundled fonts/ChakraPetch-SemiBold.ttf"
    assert digest(font) == FONT_SHA256, "Use the exact bundled OFL font for reproducible output"
    assert (source / "BlueMatrix.json").is_file()
    originals = {p.relative_to(source).as_posix(): digest(p) for p in source.rglob("*") if p.is_file()}
    output.mkdir(parents=True, exist_ok=True)
    folder.mkdir(parents=True, exist_ok=True)
    shutil.copytree(source, output, dirs_exist_ok=True)
    order = json.loads((source / "menu-order.json").read_text())
    report = {}
    for path in sorted(source.rglob("*.gif")):
        relative = path.relative_to(source).as_posix()
        im = Image.open(path)
        regions = label_regions(path.stem, im.convert("RGB"), order)
        masks = [text_mask(r["text"], (r["box"][2] - r["box"][0], r["box"][3] - r["box"][1]), font) for r in regions]
        if regions:
            frames = []
            for i in range(im.n_frames):
                im.seek(i)
                frames.append(palette_frame(im.convert("RGB"), regions, masks))
            encode_with_original_framing(path, output / relative, frames)
        im.close()
        report[relative] = compare(path, output / relative, regions)
        print(relative, report[relative]["before"]["bytes"], "->", report[relative]["after"]["bytes"], "OK")
    assert originals == {p.relative_to(source).as_posix(): digest(p) for p in source.rglob("*") if p.is_file()}, "Source changed"
    (folder / "original-hashes.json").write_text(json.dumps(originals, indent=2) + "\n")
    (folder / "asset-report.json").write_text(json.dumps(report, indent=2) + "\n")
    comparison_sheet(source, output, report, folder)
    summary = {"assets": len(report), "frames_checked": sum(v["before"]["frames"] for v in report.values()),
               "source_gif_bytes": sum(v["before"]["bytes"] for v in report.values()),
               "output_gif_bytes": sum(v["after"]["bytes"] for v in report.values()),
               "font_sha256": digest(font), "outside_text_pixels_identical": True,
               "dimensions_timing_loop_disposal_and_frame_placement_identical": True}
    (folder / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()
