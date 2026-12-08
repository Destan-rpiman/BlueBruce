"""Focused default-theme source contracts; no firmware build or device access."""

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def without_comments(source):
    return re.sub(r"/\*.*?\*/|//[^\n]*", "", source, flags=re.S)


def definition(source, signature):
    start = source.index(signature)
    first = source.index("{", start)
    depth = 1
    for end in range(first + 1, len(source)):
        depth += (source[end] == "{") - (source[end] == "}")
        if depth == 0:
            return source[first + 1 : end]
    raise AssertionError(f"Unclosed definition: {signature}")


class DefaultThemeTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = without_comments((ROOT / "src/core/theme.cpp").read_text(encoding="utf-8"))
        cls.header = without_comments((ROOT / "src/core/theme.h").read_text(encoding="utf-8"))
        cls.main = without_comments((ROOT / "src/main.cpp").read_text(encoding="utf-8"))
        cls.default = definition(cls.source, "bool BruceTheme::loadDefaultTheme()")
        cls.open = definition(cls.source, "bool BruceTheme::openThemeFile(")
        cls.remove = definition(cls.source, "void BruceTheme::removeTheme(")
        cls.start_condition = (
            "if (bruceConfig.themePath.isEmpty() || (bruceConfig.theme.fs == 2 && !sdcardMounted) ||"
        )
        cls.start = definition(cls.main, cls.start_condition)

    def test_public_helper_and_exact_blue_matrix_path(self):
        self.assertIn("bool loadDefaultTheme();", self.header)
        self.assertIn('const char *defaultThemePath = "/BlueMatrix/BlueMatrix.json";', self.default)
        self.assertNotIn("M5BlueMatrix", self.default)

    def test_mounted_sd_has_priority_and_applies_theme_colors(self):
        sd = "if (sdcardMounted && openThemeFile(&SD, defaultThemePath, true)) return true;"
        flash = "if (openThemeFile(&LittleFS, defaultThemePath, true)) return true;"
        self.assertIn(sd, self.default)
        self.assertIn(flash, self.default)
        self.assertLess(self.default.index(sd), self.default.index(flash))

    def test_missing_or_invalid_defaults_clear_path_and_storage_metadata(self):
        fallback = self.default[self.default.index("removeTheme();") :]
        self.assertRegex(fallback, r'removeTheme\(\);\s*themePath = "";\s*return false;')
        self.assertIn("themeInfo t;", self.remove)
        self.assertIn("theme = t;", self.remove)
        self.assertIn("uint8_t fs = 0;", self.header)
        self.assertGreater(self.default.index("removeTheme();"), self.default.index("openThemeFile(&LittleFS"))

    def test_loading_does_not_save_remount_format_or_change_partitions(self):
        for forbidden in ("saveFile(", "setUiColor(", "setupSdCard(", "setupLittleFS(", ".begin(", ".format(", "partition"):
            self.assertNotIn(forbidden, self.default)
        self.assertNotIn("saveFile(", self.open)
        self.assertNotIn("saveFile(", self.start)
        self.assertNotIn("SD.available", self.default)

    def test_only_empty_or_missing_saved_file_uses_default_at_startup(self):
        self.assertIn("!bruceConfig.themeFS()->exists(bruceConfig.themePath)", self.main)
        self.assertRegex(self.start, r"^\s*bruceConfig\.loadDefaultTheme\(\);\s*$")
        position = self.main.index(self.start_condition)
        startup = self.main[position : self.main.index("if (!bruceConfig.instantBoot)", position)]
        custom = definition(startup, "else")
        self.assertRegex(
            custom,
            r"^\s*bruceConfig\.openThemeFile\(bruceConfig\.themeFS\(\), bruceConfig\.themePath, false\);\s*$",
        )
        self.assertEqual(startup.count("loadDefaultTheme();"), 1)
        self.assertNotIn("themePath =", startup)
        self.assertNotIn("saveFile(", startup)

    def test_null_fs_and_empty_path_cannot_claim_success(self):
        self.assertIn("if (fs == nullptr || filepath.isEmpty()) return false;", self.open)
        self.assertIn("if (!fs->exists(filepath)) return false;", self.open)

    def test_bad_json_and_non_object_roots_are_rejected_before_theme_reset(self):
        self.assertIn("JsonObject _th = jsonDoc.as<JsonObject>();", self.open)
        invalid = definition(self.open, "if (error || _th.isNull())")
        self.assertIn("removeTheme();", invalid)
        self.assertIn('themePath = "";', invalid)
        self.assertIn("return false;", invalid)
        self.assertLess(self.open.index("if (error || _th.isNull())"), self.open.index("theme = themeInfo{};"))

    def test_parse_file_is_closed_before_error_display_and_asset_opens(self):
        parse = self.open.index("deserializeJson(jsonDoc, file)")
        close = self.open.index("file.close();")
        self.assertLess(parse, close)
        self.assertLess(close, self.open.index("if (error || _th.isNull())"))
        self.assertLess(close, self.open.index("preparePngBin("))
        self.assertEqual(self.open.count("file.close();"), 1)
        failed_open = definition(self.open, "if (!file)")
        self.assertIn("removeTheme();", failed_open)
        self.assertIn('themePath = "";', failed_open)
        self.assertIn("return false;", failed_open)

    def test_every_optional_flag_resets_before_binding_entry_references(self):
        reset = self.open.index("theme = themeInfo{};")
        self.assertLess(reset, self.open.index("ThemeEntry entries[]"))
        self.assertLess(reset, self.open.index('themePath = filepath;'))
        for key in ("wifi", "boot_img", "boot_sound", "carousel_background"):
            self.assertIn(f'"{key}"', self.open)
        self.assertIn("bool border = true;", self.header)
        self.assertIn("bool label = true;", self.header)
        self.assertIn("int gifDuration = 0;", self.header)

    def test_custom_palette_behavior_and_actual_storage_are_preserved(self):
        colors = definition(self.open, "if (overwriteConfigSettings)")
        self.assertIn("_setUiColor(_priColor, &_secColor, &_bgColor);", colors)
        for key in ("priColor", "secColor", "bgColor"):
            self.assertIn(f'_th["{key}"]', colors)
        self.assertIn("if (fs == &LittleFS) theme.fs = 1;", self.open)
        self.assertIn("else if (fs == &SD) theme.fs = 2;", self.open)


if __name__ == "__main__":
    unittest.main(verbosity=2)
