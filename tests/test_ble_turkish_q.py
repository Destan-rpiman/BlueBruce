"""Focused compile-time BLE HID injection tests; no hardware/full firmware build.

python tests/test_ble_turkish_q.py --compiler <c++ compiler> --artifacts <temp-dir>

Extracts the four ACTUAL BleKeyboard.cpp method bodies and actual layout tables.
Only adds constexpr and initializes their legacy loop variable for C++17 constant
expression eligibility. Arduino error/report sinks are replaced by bounded mocks.
This tests executable behavior, not merely source strings; NimBLE transport is
intentionally not mocked or claimed tested.
"""
import argparse
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
LIB = ROOT / 'lib' / 'Bad_Usb_Lib'


def method(source, signature):
    start = source.index(signature)
    brace = source.index('{', start)
    depth = 1
    end = brace + 1
    while depth:
        if source[end] == '{':
            depth += 1
        elif source[end] == '}':
            depth -= 1
        end += 1
    body = source[start:end]
    # Initializing this loop variable changes no behavior: every use is preceded
    # by its original for-loop assignment. C++17 constexpr forbids uninitialized locals.
    return 'constexpr ' + body.replace('uint8_t i;', 'uint8_t i = 0;')


def layout(name):
    source = (LIB / f'{name}.cpp').read_text(encoding='utf-8')
    match = re.search(r'extern const uint8_t\s+' + re.escape(name) + r'\[128\]\s+PROGMEM\s*=\s*\{.*?\};', source, re.S)
    if not match:
        raise ValueError(f'Cannot extract actual layout {name}')
    return match.group(0).replace('extern const', 'constexpr').replace('PROGMEM', '')


def mock_source():
    source = (LIB / 'BleKeyboard.cpp').read_text(encoding='utf-8')
    methods = '\n'.join(method(source, sig) for sig in (
        'size_t BleKeyboard::press(uint8_t k)',
        'size_t BleKeyboard::release(uint8_t k)',
        'size_t BleKeyboard::write(uint8_t c)',
        'size_t BleKeyboard::write(const uint8_t *buffer, size_t size)',
    ))
    keys = (LIB / 'keys.h').read_text(encoding='utf-8')
    constants = '\n'.join(line for line in keys.splitlines() if line.startswith('#define KEY_'))
    return r'''
#include "ble_turkish_q.h"
#define SHIFT 0x80
#define ALT_GR 0x40
#define ISO_REPLACEMENT 0x32
#define ISO_KEY 0x64
constexpr uint8_t pgm_read_byte(const uint8_t *p) { return *p; }
struct KeyReport { uint8_t modifiers; uint8_t reserved; uint8_t keys[6]; };
''' + constants + '\n' + '\n'.join(layout(name) for name in (
        'KeyboardLayout_en_US', 'KeyboardLayout_tr_TR', 'KeyboardLayout_fr_FR'
    )) + r'''
class BleKeyboard {
public:
    const uint8_t *_asciimap = KeyboardLayout_en_US;
    KeyReport _keyReport{};
    KeyReport sent[128]{};
    size_t count = 0;
    bool error = false;
    constexpr void setWriteError() { error = true; }
    constexpr void sendReport(KeyReport *report) { sent[count++] = *report; }
    constexpr size_t press(uint8_t k);
    constexpr size_t release(uint8_t k);
    constexpr size_t write(uint8_t c);
    constexpr size_t write(const uint8_t *buffer, size_t size);
};
''' + methods + r'''
constexpr bool same(const KeyReport &a, const KeyReport &b) {
    if (a.modifiers != b.modifiers || a.reserved != b.reserved) return false;
    for (size_t i = 0; i < 6; ++i) if (a.keys[i] != b.keys[i]) return false;
    return true;
}
constexpr bool defaultAndOtherLayouts() {
    BleKeyboard kb;
    constexpr uint8_t text[] = {'i', 'I', 'q', 'Q', 'y', 'Y', '\r', '\n'};
    constexpr uint8_t usage[] = {0x0c, 0x0c, 0x14, 0x14, 0x1c, 0x1c, 0x28};
    constexpr uint8_t mods[] = {0, 2, 0, 2, 0, 2, 0};
    if (kb.write(text, sizeof(text)) != 7 || kb.error || kb.count != 14) return false;
    const KeyReport neutral{};
    for (size_t i = 0; i < 7; ++i) {
        if (kb.sent[2 * i].keys[0] != usage[i] || kb.sent[2 * i].modifiers != mods[i] ||
            !same(kb.sent[2 * i + 1], neutral)) return false;
    }
    BleKeyboard fr;
    fr._asciimap = KeyboardLayout_fr_FR;
    return fr.write(static_cast<uint8_t>('a')) == 1 && fr.sent[0].keys[0] == 0x14 &&
           fr.sent[0].modifiers == 0 && fr.count == 2 && !fr.error;
}
static_assert(defaultAndOtherLayouts(), "Default US / French remain on legacy byte path");
constexpr bool rawKeys(bool turkish) {
    BleKeyboard kb;
    if (turkish) kb._asciimap = KeyboardLayout_tr_TR;
    if (kb.press(KEY_LEFT_CTRL) != 1 || kb._keyReport.modifiers != 1) return false;
    if (kb.write(KEY_F2) != 1 || kb.count != 3 || kb.sent[1].keys[0] != 0x3b ||
        kb.sent[1].modifiers != 1 || kb.sent[2].modifiers != 1 || kb.sent[2].keys[0] != 0) return false;
    if (kb.release(KEY_LEFT_CTRL) != 1 || kb._keyReport.modifiers != 0) return false;
    if (kb.press(KEY_LEFT_ARROW) != 1 || kb._keyReport.keys[0] != 0x50) return false;
    return kb.release(KEY_LEFT_ARROW) == 1 && kb._keyReport.keys[0] == 0 && !kb.error;
}
static_assert(rawKeys(false), "US explicit F2/arrow/modifier press/release unchanged");
static_assert(rawKeys(true), "Turkish explicit F2/arrow/modifier press/release unchanged");
constexpr bool turkishAsciiAndHold() {
    BleKeyboard kb;
    kb._asciimap = KeyboardLayout_tr_TR;
    if (kb.press('@') != 1 || kb._keyReport.keys[0] != 0x14 || kb._keyReport.modifiers != 0x40) return false;
    if (kb.release('@') != 1 || kb._keyReport.keys[0] != 0 || kb._keyReport.modifiers != 0) return false;
    if (kb.press(KEY_LEFT_CTRL) != 1 || kb.press('s') != 1) return false;
    const auto held = kb._keyReport;
    const size_t previous = kb.count;
    constexpr uint8_t text[] = {0xc3, 0xa7, '@', '^'};
    if (kb.write(text, sizeof(text)) != sizeof(text) || kb.error || kb.count != previous + 8) return false;
    for (size_t i = previous + 1; i < kb.count; i += 2) if (!same(kb.sent[i], held)) return false;
    return same(kb._keyReport, held) && kb.write(static_cast<uint8_t>('y')) == 1 && same(kb._keyReport, held);
}
static_assert(turkishAsciiAndHold(), "Turkish press/release AltGr and buffer tap preserve held combo");
constexpr bool malformedAndErrors() {
    BleKeyboard kb;
    kb._asciimap = KeyboardLayout_tr_TR;
    constexpr uint8_t partial[] = {'q', 0xc3};
    if (kb.write(partial, sizeof(partial)) != 1 || !kb.error || kb.count != 2 || kb.sent[0].keys[0] != 0x14) return false;
    kb.error = false;
    constexpr uint8_t tail[] = {0xa7};
    if (kb.write(tail, sizeof(tail)) != 0 || !kb.error || kb.count != 2) return false;
    kb.error = false;
    constexpr uint8_t emoji[] = {0xf0, 0x9f, 0x98, 0x80};
    if (kb.write(emoji, sizeof(emoji)) != 0 || !kb.error || kb.count != 2) return false;
    kb.error = false;
    constexpr uint8_t good[] = {0xc3, 0xa7};
    if (kb.write(good, sizeof(good)) != 2 || kb.error || kb.count != 4 || kb.sent[2].keys[0] != 0x37) return false;
    return kb.write(KEY_F2) == 1 && kb.sent[4].keys[0] == 0x3b && kb.count == 6;
}
static_assert(malformedAndErrors(), "Actual text overload sets write error, byte counts, no raw leakage, stateless recovery");
constexpr bool rolloverAndDeadPress() {
    BleKeyboard kb;
    kb._asciimap = KeyboardLayout_tr_TR;
    kb._keyReport = {0x01, 0, {4, 5, 6, 7, 8, 9}};
    const auto held = kb._keyReport;
    if (kb.press('@') != 0 || !kb.error || kb.count != 0 || !same(kb._keyReport, held)) return false;
    kb.error = false;
    constexpr uint8_t text[] = {'@'};
    if (kb.write(text, 1) != 0 || !kb.error || kb.count != 0 || !same(kb._keyReport, held)) return false;
    BleKeyboard dead;
    dead._asciimap = KeyboardLayout_tr_TR;
    return dead.press('^') == 0 && dead.error && dead.count == 0;
}
static_assert(rolloverAndDeadPress(), "Actual report capacity errors do not change state; multi-stroke press fails explicitly");
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', required=True)
    parser.add_argument('--artifacts', required=True, type=Path)
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=True)
    mock = args.artifacts / 'ble_actual_methods_mock.cpp'
    mock.write_text(mock_source(), encoding='utf-8')
    flags = ['-std=c++17', '-Wall', '-Wextra', '-Werror', '-fconstexpr-ops-limit=100000000',
             '-fsyntax-only', '-I', str(ROOT / 'include')]
    failed = False
    for name, path in [('pure-helper', ROOT / 'tests' / 'ble_turkish_q_test.cpp'), ('actual-methods-mock', mock)]:
        command = [args.compiler, *flags, str(path)]
        result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, encoding='utf-8', errors='replace')
        log = 'COMMAND: ' + subprocess.list2cmdline(command) + '\n' + result.stdout + result.stderr + f'\nEXIT: {result.returncode}\n'
        (args.artifacts / f'{name}.log').write_text(log, encoding='utf-8')
        print(f'{name}: {"PASS" if result.returncode == 0 else "FAIL"}')
        if result.returncode:
            print(result.stdout + result.stderr)
            failed = True
    raise SystemExit(1 if failed else 0)


if __name__ == '__main__':
    main()
