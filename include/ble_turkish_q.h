#ifndef BRUCE_BLE_TURKISH_Q_H
#define BRUCE_BLE_TURKISH_Q_H

#include <stddef.h>
#include <stdint.h>

// BLE only: the receiving host must select Turkish Q, with Caps Lock off.
// Physical ISO positions and dead-key + space sequences:
// https://learn.microsoft.com/en-us/globalization/keyboards/kbdtuq.html
// Keep usage and modifiers separate: the legacy packed layout cannot represent
// every Turkish Q key correctly. Do not reuse this table for USB/CH9329.
namespace ble_turkish_q {
constexpr uint8_t leftShift = 0x02;
constexpr uint8_t rightAlt = 0x40;

struct Stroke {
    uint8_t usage;
    uint8_t modifiers;
};
struct Sequence {
    Stroke strokes[2];
    uint8_t count;
};
constexpr Sequence key(uint8_t usage, uint8_t modifiers = 0) {
    return {{{usage, modifiers}, {0, 0}}, 1};
}
constexpr Sequence dead(uint8_t usage, uint8_t modifiers) {
    return {{{usage, modifiers}, {0x2c, 0}}, 2};
}

constexpr Sequence lookup(uint32_t codepoint) {
    if (codepoint >= 'a' && codepoint <= 'z') {
        return key(codepoint == 'i' ? 0x34 : static_cast<uint8_t>(0x04 + codepoint - 'a'));
    }
    if (codepoint >= 'A' && codepoint <= 'Z') {
        return key(static_cast<uint8_t>(0x04 + codepoint - 'A'), leftShift);
    }
    if (codepoint >= '1' && codepoint <= '9') {
        return key(static_cast<uint8_t>(0x1e + codepoint - '1'));
    }
    switch (codepoint) {
        case '\b': return key(0x2a);
        case '\t': return key(0x2b);
        case '\n': return key(0x28);
        case ' ': return key(0x2c);
        case '!': return key(0x1e, leftShift);
        case '"': return key(0x35);
        case '#': return key(0x20, rightAlt);
        case '$': return key(0x21, rightAlt);
        case '%': return key(0x22, leftShift);
        case '&': return key(0x23, leftShift);
        case '\'': return key(0x1f, leftShift);
        case '(': return key(0x25, leftShift);
        case ')': return key(0x26, leftShift);
        case '*': return key(0x2d);
        case '+': return key(0x21, leftShift);
        case ',': return key(0x31);
        case '-': return key(0x2e);
        case '.': return key(0x38);
        case '/': return key(0x24, leftShift);
        case '0': return key(0x27);
        case ':': return key(0x38, leftShift);
        case ';': return key(0x31, leftShift);
        case '<': return key(0x64);
        case '=': return key(0x27, leftShift);
        case '>': return key(0x64, leftShift);
        case '?': return key(0x2d, leftShift);
        case '@': return key(0x14, rightAlt);
        case '[': return key(0x25, rightAlt);
        case '\\': return key(0x2d, rightAlt);
        case ']': return key(0x26, rightAlt);
        case '^': return dead(0x20, leftShift);
        case '_': return key(0x2e, leftShift);
        case '`': return dead(0x31, rightAlt);
        case '{': return key(0x24, rightAlt);
        case '|': return key(0x2e, rightAlt);
        case '}': return key(0x27, rightAlt);
        case '~': return dead(0x30, rightAlt);
        case 0x00e7: return key(0x37);            // ç
        case 0x00c7: return key(0x37, leftShift); // Ç
        case 0x011f: return key(0x2f);            // ğ
        case 0x011e: return key(0x2f, leftShift); // Ğ
        case 0x0131: return key(0x0c);            // ı (I is handled above)
        case 0x0130: return key(0x34, leftShift); // İ (i is handled above)
        case 0x00f6: return key(0x36);            // ö
        case 0x00d6: return key(0x36, leftShift); // Ö
        case 0x015f: return key(0x33);            // ş
        case 0x015e: return key(0x33, leftShift); // Ş
        case 0x00fc: return key(0x30);            // ü
        case 0x00dc: return key(0x30, leftShift); // Ü
        default: return {{{0, 0}, {0, 0}}, 0};
    }
}

struct Decoded {
    uint32_t codepoint;
    size_t bytes; // Zero on invalid/incomplete UTF-8. Never carries state across calls.
};
constexpr Decoded decode(const uint8_t *data, size_t size) {
    if (data == nullptr || size == 0) return {0, 0};
    const uint8_t first = data[0];
    if (first < 0x80) return {first, 1};
    size_t count = 0;
    uint32_t value = 0;
    uint32_t minimum = 0;
    if (first >= 0xc2 && first <= 0xdf) {
        count = 2;
        value = first & 0x1f;
        minimum = 0x80;
    } else if (first >= 0xe0 && first <= 0xef) {
        count = 3;
        value = first & 0x0f;
        minimum = 0x800;
    } else if (first >= 0xf0 && first <= 0xf4) {
        count = 4;
        value = first & 0x07;
        minimum = 0x10000;
    } else {
        return {0, 0};
    }
    if (size < count) return {0, 0};
    for (size_t i = 1; i < count; ++i) {
        if ((data[i] & 0xc0) != 0x80) return {0, 0};
        value = (value << 6) | (data[i] & 0x3f);
    }
    if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) return {0, 0};
    return {value, count};
}

// Report is a six-key HID report. These pure templates also run against mock
// reports in constexpr tests, without Arduino, NimBLE or an actual BLE peer.
template <typename Report> constexpr bool add(Report &report, Stroke stroke) {
    if (stroke.usage == 0) return false;
    size_t empty = 6;
    for (size_t i = 0; i < 6; ++i) {
        if (report.keys[i] == stroke.usage) {
            report.modifiers |= stroke.modifiers;
            return true;
        }
        if (report.keys[i] == 0 && empty == 6) empty = i;
    }
    if (empty == 6) return false; // Do not change modifiers on rollover failure.
    report.keys[empty] = stroke.usage;
    report.modifiers |= stroke.modifiers;
    return true;
}

template <typename Report, typename Sender>
constexpr bool tap(uint32_t codepoint, const Report &held, Sender send) {
    const Sequence sequence = lookup(codepoint);
    if (sequence.count == 0) return false;
    // Preflight the whole sequence: never leave the host in a dead-key state
    // because a later stroke had no free slot.
    for (uint8_t i = 0; i < sequence.count; ++i) {
        Report check = held;
        if (!add(check, sequence.strokes[i])) return false;
    }
    for (uint8_t i = 0; i < sequence.count; ++i) {
        const Stroke stroke = sequence.strokes[i];
        Report down = held;
        bool alreadyHeld = false;
        for (size_t j = 0; j < 6; ++j) {
            if (down.keys[j] == stroke.usage) {
                down.keys[j] = 0;
                alreadyHeld = true;
            }
        }
        if (alreadyHeld) send(down); // A real new keydown even for a held key.
        add(down, stroke);
        send(down);
        send(held); // Includes neutral keyup when no keys/modifiers were held.
    }
    return true;
}

struct WriteResult {
    size_t consumed;
    bool ok;
};
template <typename Report, typename Sender>
constexpr WriteResult writeText(const uint8_t *data, size_t size, const Report &held, Sender send) {
    size_t consumed = 0;
    if (data == nullptr && size != 0) return {0, false};
    while (consumed < size) {
        const Decoded next = decode(data + consumed, size - consumed);
        if (next.bytes == 0) return {consumed, false};
        // Preserve CRLF behavior, but report actual UTF-8 bytes consumed.
        if (next.codepoint != '\r' && !tap(next.codepoint, held, send)) return {consumed, false};
        consumed += next.bytes;
    }
    return {consumed, true};
}
} // namespace ble_turkish_q
#endif
