"""Focused BlueMatrix asset checks; no device, serial or firmware build required."""
import hashlib
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
THEME = ROOT / "extras" / "BlueMatrix"
spec = importlib.util.spec_from_file_location("smooth_bluematrix_text", ROOT / "tools" / "smooth_bluematrix_text.py")
assets = importlib.util.module_from_spec(spec)
spec.loader.exec_module(assets)


class BlueMatrixAssets(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest = json.loads((THEME / "ASSET-MANIFEST.json").read_text())

    def test_complete_original_theme_and_attribution(self):
        source = self.manifest["source_files"]
        self.assertEqual(len(source), 23)
        for name in source:
            self.assertTrue((THEME / name).is_file(), name)
        for name in ("BlueMatrix.json", "FONT-LICENSE.txt", "gif/carousel-background.gif"):
            self.assertEqual(assets.digest(THEME / name), source[name], name)
        self.assertEqual(len(list((THEME / "gif").glob("*.gif"))), 18)
        self.assertIn("Adafruit", (THEME / "FONT-LICENSE.txt").read_text())
        self.assertIn("SIL OPEN FONT LICENSE", (THEME / "fonts" / "OFL.txt").read_text())
        self.assertEqual(assets.digest(THEME / "fonts" / assets.FONT_NAME), assets.FONT_SHA256)

    def test_metadata_and_release_hashes_every_asset(self):
        for name, expected in self.manifest["gifs"].items():
            with self.subTest(asset=name):
                actual = assets.metadata(THEME / name)
                self.assertEqual(actual, expected["after"])
                for field in ("size", "frames", "durations", "disposals", "loop", "extents"):
                    self.assertEqual(actual[field], expected["before"][field], field)
                self.assertEqual(actual["frames"], 24)
                self.assertEqual(actual["durations"], [50] * 24)
                self.assertEqual(actual["loop"], 0)
                self.assertLessEqual(max(actual["palette_entries"]), 128)

    def test_all_456_frames_keep_non_text_rgb_pixels_and_text_boxes(self):
        checked = 0
        for name, expected in self.manifest["gifs"].items():
            im = Image.open(THEME / name)
            mask = Image.new("L", im.size)
            for region in expected["text_regions"]:
                x0, y0, x1, y1 = region["box"]
                ImageDraw.Draw(mask).rectangle((x0, y0, x1 - 1, y1 - 1), fill=255)
            for i in range(im.n_frames):
                with self.subTest(asset=name, frame=i):
                    im.seek(i)
                    rgb = im.convert("RGB")
                    non_text = Image.composite(Image.new("RGB", im.size), rgb, mask)
                    self.assertEqual(hashlib.sha256(non_text.tobytes()).hexdigest(),
                                     expected["outside_text_rgb_sha256_each_frame"][i])
                    for region in expected["text_regions"]:
                        x0, y0, x1, y1 = region["box"]
                        self.assertEqual(rgb.crop(region["box"]).getbbox(), (0, 0, x1 - x0, y1 - y0))
                    checked += 1
            im.close()
        self.assertEqual(checked, 456)

    def test_device_asset_size_budget(self):
        before = sum(item["before"]["bytes"] for item in self.manifest["gifs"].values())
        after = sum((THEME / name).stat().st_size for name in self.manifest["gifs"])
        self.assertEqual(after, 853772)
        self.assertLess(after / before, 1.13)

    def test_outline_rasterization_and_fixed_framing_are_deterministic(self):
        font = THEME / "fonts" / assets.FONT_NAME
        regions = [{"text": "WIFI", "box": (12, 10, 57, 25)}]
        mask = assets.text_mask("WIFI", (45, 15), font)
        self.assertEqual(mask.getbbox(), (0, 0, 45, 15))
        self.assertGreater(len(set(mask.get_flattened_data())), 16)
        first = Image.new("RGB", (80, 40), "black")
        ImageDraw.Draw(first).line((1, 1, 78, 1), fill=(0, 70, 140))
        second = first.copy()
        ImageDraw.Draw(second).line((1, 2, 78, 2), fill=(0, 70, 140))
        for im in (first, second):
            ImageDraw.Draw(im).rectangle((14, 12, 54, 23), fill=(210, 245, 255))
        tmp_root = Path(tempfile.gettempdir()) / "opencode"
        tmp_root.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="bluematrix-assets-", dir=tmp_root) as tmp:
            source, a, b = (Path(tmp) / name for name in ("original.gif", "a.gif", "b.gif"))
            first.save(source, save_all=True, append_images=[second], duration=[50, 50],
                       disposal=1, loop=0, optimize=True, interlace=False)
            src = Image.open(source)
            frames = []
            for i in range(src.n_frames):
                src.seek(i)
                frames.append(assets.palette_frame(src.convert("RGB"), regions, [mask]))
            src.close()
            assets.encode_with_original_framing(source, a, frames)
            assets.encode_with_original_framing(source, b, frames)
            self.assertEqual(a.read_bytes(), b.read_bytes())
            assets.compare(source, a, regions)


if __name__ == "__main__":
    unittest.main()
