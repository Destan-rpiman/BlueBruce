"""Focused AA metrics, reproducibility, SPI-safety and pinned-patch regressions."""
import importlib.util
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]


def module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    result = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


FONT = module('font_generator', ROOT / 'tools/generate_smooth_font.py')
PATCH = module('font_patch', ROOT / 'tools/patch_displaydrivers_smooth_font.py')


class SmoothFontTest(unittest.TestCase):
    def test_generated_atlas_reproducible(self):
        self.assertEqual(FONT.generated(), FONT.OUTPUT.read_text(encoding='utf-8'))

    def test_591_cells_exact_size_and_aa(self):
        for size in FONT.SIZES:
            for cp in FONT.CODEPOINTS:
                raw = FONT.raster(cp, size)
                encoded = FONT.rle(raw)
                decoded = b''.join(bytes([b & 15]) * ((b >> 4) + 1) for b in encoded)
                self.assertEqual(raw, decoded)
                self.assertEqual(len(raw), 6 * size * 8 * size)
                self.assertTrue(all(0 <= x <= 15 for x in raw))
            self.assertTrue(any(0 < x < 15 for x in FONT.raster(ord('A'), size)))

    def test_turkish_i_variants_and_accents_distinct(self):
        for size in FONT.SIZES:
            variants = [FONT.raster(ord(cp), size) for cp in 'iİıI']
            self.assertEqual(len(set(variants)), 4)
            for cp in 'çğıöşüÇĞİÖŞÜ':
                self.assertIn(ord(cp), FONT.CODEPOINTS)
                self.assertNotEqual(FONT.raster(ord(cp), size), FONT.raster(ord('?'), size))

    def test_license_and_vendored_font_exist(self):
        self.assertGreater(FONT.FONT.stat().st_size, 10000)
        self.assertIn('Permission is hereby granted', (ROOT / 'assets/fonts/LICENSE_DEJAVU').read_text())

    def test_no_panel_readback_or_glyph_heap(self):
        text = (ROOT / 'tools/patches/displaydrivers-smooth-font.patch').read_text()
        additions = '\n'.join(line[1:] for line in text.splitlines() if line.startswith('+') and not line.startswith('+++'))
        for forbidden in ['readPixel(', 'readRect(', 'malloc(', 'new uint16', 'delay(']:
            self.assertNotIn(forbidden, additions)
        self.assertIn('uint16_t cell[18 * 24]', additions)
        self.assertIn('setSwapBytes(previousSwap)', additions)
        self.assertIn('reinterpret_cast<const lgfx::rgb565_t *>(cell)', additions)
        self.assertIn('using Print::print', additions)
        self.assertIn('return TFT_eSPI::write(c)', additions)

    def test_pinned_patch_pristine_repeat_and_conflict(self):
        base = Path(os.environ.get('LOCALAPPDATA', tempfile.gettempdir())) / 'Temp/opencode/m5-polish-release/keyboard'
        base.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='patch-test-', dir=base) as temp:
            temp = Path(temp)
            names = ['m5gfx_hal.cpp', 'm5gfx_hal.h', 'tftespi.cpp', 'tftespi.h']
            for name in names:
                path = temp / 'src/backends' / name
                path.parent.mkdir(parents=True, exist_ok=True)
                data = subprocess.run(['git', '-C', str(ROOT / 'lib/DisplayDrivers'), 'show', PATCH.PINNED_REVISION + ':src/backends/' + name], capture_output=True, check=True).stdout
                path.write_bytes(data)
            self.assertEqual(PATCH.apply_diff(temp, check_only=True), 'ready to apply')
            self.assertEqual(PATCH.apply_diff(temp), 'applied')
            first = {name: (temp / 'src/backends' / name).read_bytes() for name in names}
            self.assertEqual(PATCH.apply_diff(temp), 'already applied')
            self.assertEqual(first, {name: (temp / 'src/backends' / name).read_bytes() for name in names})
            path = temp / 'src/backends/m5gfx_hal.cpp'
            path.write_text('unrelated local edits; do not overwrite', encoding='utf-8')
            with self.assertRaises(RuntimeError):
                PATCH.apply_diff(temp)
            self.assertEqual(path.read_text(), 'unrelated local edits; do not overwrite')

    def test_scons_extra_script_without_file(self):
        source = (ROOT / 'tools/patch_displaydrivers_smooth_font.py').read_text(encoding='utf-8')
        project = ROOT / 'mock-project-with-spaces'
        scope = {'__name__': 'scons_extra_script'}
        imports = []
        commands = []

        def import_env(name):
            self.assertEqual(name, 'env')
            imports.append(name)
            scope['env'] = SimpleNamespace(subst=lambda value: str(project))

        def run_git(argv, **kwargs):
            argv = [str(value) for value in argv]
            commands.append(argv)
            self.assertEqual(argv[:3], ['git', '-C', str(project / 'lib/DisplayDrivers')])
            if argv[3:] == ['rev-parse', 'HEAD']:
                return subprocess.CompletedProcess(argv, 0, PATCH.PINNED_REVISION + '\n', '')
            self.assertIn('--check', argv, 'Mock must never apply a mutating patch')
            return subprocess.CompletedProcess(argv, 0 if '--reverse' in argv else 1, '', '')

        scope['Import'] = import_env
        with patch('subprocess.run', side_effect=run_git):
            exec(compile(source, 'scons-extra-script', 'exec'), scope)
        self.assertNotIn('__file__', scope)
        self.assertEqual(scope['ROOT'], project.resolve())
        self.assertEqual(scope['PATCH'], project / 'tools/patches/displaydrivers-smooth-font.patch')
        self.assertEqual(imports, ['env', 'env'])
        self.assertEqual(len(commands), 3)

    def test_virtual_keyboard_unchanged(self):
        text = (ROOT / 'src/core/mykeyboard.cpp').read_text(encoding='utf-8')
        self.assertNotIn('TR_Q', text)
        self.assertNotIn('turkish_keyset', text)


if __name__ == '__main__':
    unittest.main(verbosity=2)
