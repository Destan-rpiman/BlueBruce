#include "bruce_smooth_font.h"
#include "bruce_utf8.h"

constexpr bool allCellsKeepGeometry() {
    for (unsigned size = 1; size <= 3; ++size) {
        for (unsigned glyph = 0; glyph < bruce_smooth::glyphCount; ++glyph) {
            const unsigned entry = (size - 1) * bruce_smooth::glyphCount + glyph;
            unsigned pixels = 0;
            for (unsigned at = bruce_smooth::offsets[entry]; at < bruce_smooth::offsets[entry + 1]; ++at)
                pixels += (bruce_smooth::coverage[at] >> 4) + 1;
            if (pixels != 6 * size * 8 * size) return false;
        }
    }
    return true;
}
constexpr bool accentsExist() {
    constexpr uint32_t required[] = {0xe7, 0x11f, 0x131, 0xf6, 0x15f, 0xfc, 0xc7, 0x11e, 0x130, 0xd6, 0x15e, 0xdc};
    for (auto cp : required) if (bruce_smooth::glyphIndex(cp) < 0) return false;
    return true;
}
constexpr char turkish[] = u8"çğıöşüÇĞİÖŞÜ";
static_assert(allCellsKeepGeometry(), "All 591 AA glyphs must retain exact fixed cells");
static_assert(accentsExist(), "Turkish letters must resolve to actual glyphs, not fallback boxes");
static_assert(bruce_smooth::cellWidth(2) == 12 && bruce_smooth::cellHeight(2) == 16);
static_assert(bruce_utf8::count(turkish, sizeof(turkish) - 1) == 12);
static_assert(bruce_utf8::byteOffset(turkish, sizeof(turkish) - 1, 6) == 12);
static_assert(bruce_utf8::previous(turkish, sizeof(turkish) - 1) == 22);
static_assert(bruce_utf8::count("ASCII !@#$%^&*()", 15) == 15);
static_assert(bruce_utf8::decode("\xc0\xaf", 2).value == 0xfffd);
static_assert(bruce_utf8::decode("\xed\xa0\x80", 3).value == 0xfffd);
static_assert(bruce_smooth::blend565(0xf800, 0x001f, 0) == 0x001f);
static_assert(bruce_smooth::blend565(0xf800, 0x001f, 15) == 0xf800);
static_assert(bruce_smooth::blend565(0xffff, 0, 8) != 0 && bruce_smooth::blend565(0xffff, 0, 8) != 0xffff);
static_assert(bruce_smooth::glyphIndex(0x10ffff) < 0);
