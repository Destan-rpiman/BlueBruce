BLUE MATRIX / M5StickS3

Full source theme: 17 animated menu GIFs, one carousel background and boot.gif.
Menu GIFs and background: 240x105. Boot: 240x135.
Every GIF: 24 frames, 50 ms per frame, infinite loop.

SMOOTH TEXT, SAME PIXEL LAYOUT
Labels use Chakra Petch SemiBold outlines, rasterized at 8x resolution with
16 coverage levels. Each original text bounding rectangle is unchanged.
Card labels, side-preview labels, boot text and FM/2.4 captions are included.
Icons, card outlines, rain and all pixels outside text rectangles are identical
to the original in every frame. No artwork blur or whole-image resampling.
GIF frame rectangles, disposal, delays and loop settings are also preserved.
The original animated background is copied byte-for-byte.

The complete GIF set is 853772 bytes (original 763715; +11.8%). Palettes stay at
128 colors or fewer for text GIFs. Decoded canvas sizes do not increase.
Transparent delta frames avoid re-encoding static card interiors.

INSTALL
Copy BlueMatrix.json, boot.gif and the gif/ directory into /BlueMatrix/ on the
device filesystem. Select /BlueMatrix/BlueMatrix.json as the theme.
fonts/ and ASSET-MANIFEST.json are source/verification files, not device assets.
Side previews follow menu-order.json; enabled-menu changes may require new art.
Firmware defaults, input timing and board support are configured separately.

REPRODUCE
Use Python 3.10+ with Pillow 13.0.0. Keep an untouched copy of the original
23-file theme outside this directory. Its SHA-256 values are recorded in
ASSET-MANIFEST.json. From the repository root:

python tools/smooth_bluematrix_text.py --source /path/to/original/BlueMatrix --output /path/to/fresh/BlueMatrix --font extras/BlueMatrix/fonts/ChakraPetch-SemiBold.ttf --report-dir /path/to/reports

Choose a fresh output directory; the tool never overwrites the original.
The command regenerates the GIFs, verifies every frame and emits before/after
metadata, original hashes and visual comparison sheets. To check this release:

python -m unittest discover -s tests -p test_bluematrix_assets.py -v

LICENSES
FONT-LICENSE.txt retains the original Adafruit/Bruce GLCD font attribution.
The new, unmodified Chakra Petch font is under the SIL Open Font License 1.1;
see fonts/OFL.txt and fonts/SOURCE.json for the exact source and file hash.
No private device configuration is included.
