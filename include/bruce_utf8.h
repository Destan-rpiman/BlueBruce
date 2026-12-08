#pragma once
// Small, allocation-free UTF-8 primitives shared by the keyboard and text backend.
#include <stddef.h>
#include <stdint.h>

namespace bruce_utf8 {
constexpr bool continuation(uint8_t c) { return (c & 0xc0) == 0x80; }
struct Rune {
    uint32_t value;
    size_t bytes;
};
constexpr Rune decode(const char *s, size_t available) {
    if (!available) return {0, 0};
    const uint8_t a = static_cast<uint8_t>(s[0]);
    if (a < 0x80) return {a, 1};
    const size_t n = a >= 0xc2 && a <= 0xdf ? 2 : a >= 0xe0 && a <= 0xef ? 3 : a >= 0xf0 && a <= 0xf4 ? 4 : 0;
    if (!n || available < n) return {0xfffd, 1};
    uint32_t cp = a & (0x7f >> n);
    for (size_t i = 1; i < n; ++i) {
        const uint8_t b = static_cast<uint8_t>(s[i]);
        if (!continuation(b)) return {0xfffd, 1};
        cp = (cp << 6) | (b & 0x3f);
    }
    if ((n == 2 && cp < 0x80) || (n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000) ||
        cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return {0xfffd, 1};
    return {cp, n};
}
constexpr size_t count(const char *s, size_t bytes) {
    size_t result = 0;
    for (size_t at = 0; at < bytes; ++result) at += decode(s + at, bytes - at).bytes;
    return result;
}
constexpr size_t byteOffset(const char *s, size_t bytes, size_t characters) {
    size_t at = 0;
    while (at < bytes && characters--) at += decode(s + at, bytes - at).bytes;
    return at;
}
constexpr size_t previous(const char *s, size_t bytes) {
    size_t at = 0, last = 0;
    while (at < bytes) { last = at; at += decode(s + at, bytes - at).bytes; }
    return last;
}
inline size_t encode(uint32_t cp, char out[5]) {
    if (cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) cp = 0xfffd;
    size_t n;
    if (cp < 0x80) { out[0] = static_cast<char>(cp); n = 1; }
    else if (cp < 0x800) {
        out[0] = static_cast<char>(0xc0 | (cp >> 6)); out[1] = static_cast<char>(0x80 | (cp & 63)); n = 2;
    } else if (cp < 0x10000) {
        out[0] = static_cast<char>(0xe0 | (cp >> 12)); out[1] = static_cast<char>(0x80 | ((cp >> 6) & 63));
        out[2] = static_cast<char>(0x80 | (cp & 63)); n = 3;
    } else {
        out[0] = static_cast<char>(0xf0 | (cp >> 18)); out[1] = static_cast<char>(0x80 | ((cp >> 12) & 63));
        out[2] = static_cast<char>(0x80 | ((cp >> 6) & 63)); out[3] = static_cast<char>(0x80 | (cp & 63)); n = 4;
    }
    out[n] = 0;
    return n;
}
} // namespace bruce_utf8
