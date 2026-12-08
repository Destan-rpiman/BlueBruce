# Bruce Mono AA

Fixed-cell UI glyphs derived from the included **DejaVu Sans Mono** TTF.
The complete upstream copyright and permission notices are in `LICENSE_DEJAVU`.
The generated/modified atlas is named Bruce Mono AA, not Bitstream Vera.

Regenerate from the repository root (no downloads or system font lookup):

```text
python -m pip install Pillow==13.0.0
python -B tools/generate_smooth_font.py
python -B tools/generate_smooth_font.py --check
```

The generated header records the source TTF SHA-256. It includes 197 glyphs:
printable ASCII, Latin-1 and Turkish ĞğİıŞş. A 4-bit coverage RLE atlas contains
independently rasterized sizes 1, 2 and 3. Advance and total cell height remain
**6×8, 12×16 and 18×24** pixels. Every glyph uses a common baseline; individual
letters are not stretched separately.

## Renderer contract

The project-owned `tools/patch_displaydrivers_smooth_font.py` patches the pinned
public DisplayDrivers submodule at build time. It never changes its gitlink or
pushes to another repository. Applying again is a no-op; unexpected revisions
or conflicting edits fail rather than being overwritten.

- M5GFX and TFT_eSPI: normal opaque UI text at sizes 1–3 uses AA cells.
- Set a known background with `setTextColor(foreground, background)`.
- TFT_eSPI custom fonts, sizes above 3, and transparent single-argument color
  calls keep their native rendering. Sprites also keep their native fonts.
- There is no panel RAM readback: each opaque glyph is blended in one bounded
  864-byte stack buffer and submitted in one image transfer. TFT image byte-swap
  state is restored after each transfer.
- Existing non-font geometry is unchanged. UTF-8 width counts characters, not
  encoded bytes. Unsupported characters use `?`, not an empty glyph.

Physical appearance, SPI timing, and non-M5 target hardware remain untested
until device verification. This is not a claim that transparent GIF overlays,
all sprite text, or every backend are universally antialiased.
