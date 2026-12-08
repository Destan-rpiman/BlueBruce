#include "ble_turkish_q.h"

using namespace ble_turkish_q;

struct Report {
    uint8_t modifiers = 0;
    uint8_t reserved = 0;
    uint8_t keys[6] = {};
};
struct Capture {
    Report reports[32] = {};
    size_t count = 0;
    constexpr void send(Report report) { reports[count++] = report; }
};
constexpr bool same(const Report &a, const Report &b) {
    if (a.modifiers != b.modifiers || a.reserved != b.reserved) return false;
    for (size_t i = 0; i < 6; ++i) if (a.keys[i] != b.keys[i]) return false;
    return true;
}
constexpr bool mapped(uint32_t cp, uint8_t usage, uint8_t modifiers) {
    const auto seq = lookup(cp);
    return seq.count == 1 && seq.strokes[0].usage == usage && seq.strokes[0].modifiers == modifiers;
}
constexpr bool letters() {
    constexpr uint32_t cps[] = {0x00e7, 0x00c7, 0x011f, 0x011e, 0x0131, 'I', 'i', 0x0130,
                                0x00f6, 0x00d6, 0x015f, 0x015e, 0x00fc, 0x00dc};
    constexpr uint8_t usages[] = {0x37, 0x37, 0x2f, 0x2f, 0x0c, 0x0c, 0x34, 0x34,
                                 0x36, 0x36, 0x33, 0x33, 0x30, 0x30};
    for (size_t i = 0; i < 14; ++i) {
        if (!mapped(cps[i], usages[i], i % 2 ? 0x02 : 0)) return false;
        Report held{};
        Capture out{};
        if (!tap(cps[i], held, [&](Report r) { out.send(r); })) return false;
        if (out.count != 2 || out.reports[0].keys[0] != usages[i] ||
            out.reports[0].modifiers != (i % 2 ? 0x02 : 0) || !same(out.reports[1], held)) return false;
    }
    return mapped('q', 0x14, 0) && mapped('Q', 0x14, 2) &&
           mapped('y', 0x1c, 0) && mapped('Y', 0x1c, 2);
}
static_assert(letters(), "All 14 Turkish letters plus qQyY have correct reports");

constexpr bool asciiCoverage() {
    for (uint32_t cp = 0x20; cp < 0x7f; ++cp) {
        const auto seq = lookup(cp);
        if (seq.count == 0 || seq.count > 2) return false;
        for (uint8_t i = 0; i < seq.count; ++i) {
            if (seq.strokes[i].usage == 0 || seq.strokes[i].usage > 0x64 ||
                (seq.strokes[i].modifiers & ~0x42) != 0) return false;
        }
    }
    return lookup(0).count == 0 && lookup(0x7f).count == 0 && lookup(0x1f600).count == 0;
}
static_assert(asciiCoverage(), "Printable ASCII supported; unsupported Unicode/control keys rejected");

constexpr bool symbols() {
    constexpr char cps[] = "!\"#$%&'()*+,-./:;<=>?@[\\]_{|}";
    constexpr Stroke expected[] = {
        {0x1e, 2}, {0x35, 0}, {0x20, 0x40}, {0x21, 0x40}, {0x22, 2}, {0x23, 2},
        {0x1f, 2}, {0x25, 2}, {0x26, 2}, {0x2d, 0}, {0x21, 2}, {0x31, 0}, {0x2e, 0},
        {0x38, 0}, {0x24, 2}, {0x38, 2}, {0x31, 2}, {0x64, 0}, {0x27, 2}, {0x64, 2},
        {0x2d, 2}, {0x14, 0x40}, {0x25, 0x40}, {0x2d, 0x40}, {0x26, 0x40},
        {0x2e, 2}, {0x24, 0x40}, {0x2e, 0x40}, {0x27, 0x40}
    };
    static_assert(sizeof(cps) - 1 == sizeof(expected) / sizeof(expected[0]), "symbol fixture size");
    for (size_t i = 0; i < sizeof(cps) - 1; ++i) {
        if (!mapped(cps[i], expected[i].usage, expected[i].modifiers)) return false;
        Report held{};
        Capture out{};
        if (!tap(cps[i], held, [&](Report r) { out.send(r); }) || out.count != 2 ||
            out.reports[0].keys[0] != expected[i].usage ||
            out.reports[0].modifiers != expected[i].modifiers || !same(out.reports[1], held)) return false;
    }
    return true;
}
static_assert(symbols(), "Exact Turkish Q symbol reports, including RightAlt 0x40 + Q 0x14 for @");

constexpr bool deadKeys() {
    constexpr char cps[] = "^`~";
    constexpr Stroke expected[] = {{0x20, 2}, {0x31, 0x40}, {0x30, 0x40}};
    for (size_t i = 0; i < 3; ++i) {
        Report held{};
        Capture out{};
        if (!tap(cps[i], held, [&](Report r) { out.send(r); }) || out.count != 4) return false;
        if (out.reports[0].keys[0] != expected[i].usage || out.reports[0].modifiers != expected[i].modifiers ||
            !same(out.reports[1], held) || out.reports[2].keys[0] != 0x2c ||
            out.reports[2].modifiers != 0 || !same(out.reports[3], held)) return false;
    }
    return true;
}
static_assert(deadKeys(), "Verified dead-key then unmodified space, each with keyup");

constexpr bool preserveHeld() {
    Report held{0x05, 0x7a, {0x16, 0x09, 0, 0, 0, 0}}; // Ctrl+Alt, S+F already down.
    const Report before = held;
    Capture out{};
    if (!tap('@', held, [&](Report r) { out.send(r); }) || out.count != 2) return false;
    if (out.reports[0].modifiers != 0x45 || out.reports[0].keys[0] != 0x16 ||
        out.reports[0].keys[1] != 0x09 || out.reports[0].keys[2] != 0x14 ||
        !same(out.reports[1], before) || !same(held, before)) return false;
    Capture again{};
    if (!tap('s', held, [&](Report r) { again.send(r); }) || again.count != 3) return false;
    return again.reports[0].keys[0] == 0 && again.reports[0].keys[1] == 0x09 &&
           again.reports[1].keys[0] == 0x16 && same(again.reports[2], before) && same(held, before);
}
static_assert(preserveHeld(), "Prior keys/modifiers/reserved restored; held key gets genuine keydown");

constexpr bool capacity() {
    Report full{0x01, 0, {0x04, 0x05, 0x06, 0x07, 0x08, 0x20}};
    const Report before = full;
    Capture out{};
    if (tap('@', full, [&](Report r) { out.send(r); }) || out.count != 0) return false;
    // First dead stroke fits, but space does not: reject before emitting anything.
    if (tap('^', full, [&](Report r) { out.send(r); }) || out.count != 0) return false;
    if (add(full, {0x14, 0x40}) || !same(full, before)) return false;
    if (!tap('a', full, [&](Report r) { out.send(r); }) || out.count != 3) return false;
    Report five{0, 0, {0x04, 0x05, 0x06, 0x07, 0x08, 0}};
    Capture last{};
    return tap('@', five, [&](Report r) { last.send(r); }) && last.count == 2 &&
           last.reports[0].keys[5] == 0x14 && same(last.reports[1], five);
}
static_assert(capacity(), "Six-key report capacity, atomic rejection and final free slot");

constexpr bool textAndBytes() {
    constexpr uint8_t data[] = {'i', 'I', 0xc4, 0xb1, 0xc4, 0xb0, 'q', 'Q', 'y', 'Y', '\r', '\n', '@'};
    constexpr Stroke expected[] = {{0x34, 0}, {0x0c, 2}, {0x0c, 0}, {0x34, 2},
                                    {0x14, 0}, {0x14, 2}, {0x1c, 0}, {0x1c, 2}, {0x28, 0}, {0x14, 0x40}};
    Report held{};
    Capture out{};
    const auto result = writeText(data, sizeof(data), held, [&](Report r) { out.send(r); });
    if (!result.ok || result.consumed != sizeof(data) || out.count != 20) return false;
    for (size_t i = 0; i < 10; ++i) {
        if (out.reports[2 * i].keys[0] != expected[i].usage ||
            out.reports[2 * i].modifiers != expected[i].modifiers || !same(out.reports[2 * i + 1], held)) return false;
    }
    return true;
}
static_assert(textAndBytes(), "UTF-8 iIıİqQyY, CRLF and byte count use actual injected reports");

constexpr bool allUtf8Letters() {
    constexpr uint8_t data[] = {0xc3, 0xa7, 0xc3, 0x87, 0xc4, 0x9f, 0xc4, 0x9e, 0xc4, 0xb1, 'I', 'i',
                                0xc4, 0xb0, 0xc3, 0xb6, 0xc3, 0x96, 0xc5, 0x9f, 0xc5, 0x9e, 0xc3, 0xbc, 0xc3, 0x9c};
    Report held{};
    Capture out{};
    const auto result = writeText(data, sizeof(data), held, [&](Report r) { out.send(r); });
    return result.ok && result.consumed == sizeof(data) && out.count == 28 && same(out.reports[27], held);
}
static_assert(allUtf8Letters(), "All Turkish letters decode as text, not F2/F3/modifier keys");

template <size_t N> constexpr bool rejected(const uint8_t (&data)[N]) {
    Report held{0x01, 0, {0x16, 0, 0, 0, 0, 0}};
    const Report before = held;
    Capture out{};
    uint8_t stable[N] = {};
    for (size_t i = 0; i < N; ++i) stable[i] = data[i];
    const auto result = writeText(stable, N, held, [&](Report r) { out.send(r); });
    return !result.ok && result.consumed == 0 && out.count == 0 && same(held, before);
}
static_assert(rejected<1>({0xc3}), "Incomplete C3 cannot leak KEY_F2");
static_assert(rejected<1>({0xa7}), "Standalone continuation cannot leak raw key");
static_assert(rejected<2>({0xc3, 'q'}), "Malformed continuation cannot leak raw key");
static_assert(rejected<2>({0xc0, 0xaf}), "Overlong UTF-8 rejected");
static_assert(rejected<3>({0xe0, 0x80, 0x80}), "Overlong 3-byte UTF-8 rejected");
static_assert(rejected<3>({0xed, 0xa0, 0x80}), "Surrogate UTF-8 rejected");
static_assert(rejected<4>({0xf4, 0x90, 0x80, 0x80}), "Above Unicode maximum rejected");
static_assert(rejected<4>({0xf0, 0x9f, 0x98, 0x80}), "Unsupported emoji emits no raw key");
static_assert(rejected<2>({0xc3, 0xa9}), "Unsupported valid Unicode emits no raw key");
static_assert(rejected<1>({0x00}), "Embedded NUL is unsupported, not a raw key");
static_assert(rejected<1>({0x1b}), "Unsupported ESC is not a raw shortcut");

constexpr bool partialAndStateless() {
    constexpr uint8_t data[] = {0xc3, 0xa7, 'q', 0xc3};
    Report held{};
    Capture out{};
    const auto result = writeText(data, sizeof(data), held, [&](Report r) { out.send(r); });
    if (result.ok || result.consumed != 3 || out.count != 4) return false;
    constexpr uint8_t tail[] = {0xa7};
    const auto next = writeText(tail, sizeof(tail), held, [&](Report r) { out.send(r); });
    if (next.ok || next.consumed != 0 || out.count != 4) return false;
    constexpr uint8_t good[] = {'y'};
    const auto fresh = writeText(good, sizeof(good), held, [&](Report r) { out.send(r); });
    return fresh.ok && fresh.consumed == 1 && out.count == 6 && out.reports[4].keys[0] == 0x1c &&
           writeText(nullptr, 0, held, [&](Report r) { out.send(r); }).ok &&
           !writeText(nullptr, 1, held, [&](Report r) { out.send(r); }).ok;
}
static_assert(partialAndStateless(), "Return successful prefix bytes; never retain incomplete UTF-8 across calls");
