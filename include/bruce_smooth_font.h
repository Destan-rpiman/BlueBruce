#pragma once
#include "bruce_smooth_font_data.h"
#include <stddef.h>

namespace bruce_smooth {
constexpr unsigned cellWidth(unsigned size) { return 6 * size; }
constexpr unsigned cellHeight(unsigned size) { return 8 * size; }
constexpr int glyphIndex(uint32_t cp) {
    unsigned first = 0, last = glyphCount;
    while (first < last) {
        const unsigned mid = (first + last) / 2;
        if (codepoints[mid] < cp) first = mid + 1;
        else last = mid;
    }
    return first < glyphCount && codepoints[first] == cp ? static_cast<int>(first) : -1;
}
constexpr uint16_t blend565(uint16_t foreground, uint16_t background, uint8_t alpha) {
    const unsigned inverse = 15 - alpha;
    return static_cast<uint16_t>(
        (((((foreground >> 11) & 31) * alpha + ((background >> 11) & 31) * inverse + 7) / 15) << 11) |
        (((((foreground >> 5) & 63) * alpha + ((background >> 5) & 63) * inverse + 7) / 15) << 5) |
        (((foreground & 31) * alpha + (background & 31) * inverse + 7) / 15));
}
// One caller-owned 18x24 buffer. No heap, display readback or per-pixel SPI.
inline bool renderCell(uint32_t cp, unsigned size, uint16_t foreground, uint16_t background, uint16_t *pixels) {
    if (!size || size > 3) return false;
    int glyph = glyphIndex(cp);
    if (glyph < 0) glyph = glyphIndex('?');
    const unsigned entry = (size - 1) * glyphCount + static_cast<unsigned>(glyph);
    const unsigned expected = cellWidth(size) * cellHeight(size);
    unsigned out = 0;
    for (unsigned at = offsets[entry]; at < offsets[entry + 1]; ++at) {
        const uint8_t run = coverage[at];
        const uint16_t color = blend565(foreground, background, run & 15);
        for (unsigned n = (run >> 4) + 1; n && out < expected; --n) pixels[out++] = color;
    }
    return out == expected;
}
} // namespace bruce_smooth
