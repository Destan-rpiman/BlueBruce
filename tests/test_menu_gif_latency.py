"""Focused source regressions for the menu's blocking GIF paths; no hardware access."""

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


class MenuGifLatencyTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        source = without_comments((ROOT / "src/core/display.cpp").read_text(encoding="utf-8"))
        cls.show = definition(source, "bool showGif(")
        cls.slide = definition(source, "bool slideThemeGif(")
        cls.cards = definition(source, "static bool slideThemeCards(")
        cls.capture = definition(source, "static bool captureThemeFrame(")
        cls.backdrop = definition(source, "static bool prepareThemeBackdrop(")
        cls.menu = definition(source, "int loopOptions(")
        cls.buttons = without_comments((ROOT / "src/hal/inputs/buttons.cpp").read_text(encoding="utf-8"))
        cls.main = without_comments((ROOT / "src/main.cpp").read_text(encoding="utf-8"))

    def test_no_synchronous_frame_wait_in_show_or_capture(self):
        calls = re.findall(r"(?:gif\.)playFrame\(([^)]*)\)", self.show + self.capture)
        self.assertEqual(len(calls), 4)  # capture and streaming each have one bounded trailer retry
        for arguments in calls:
            self.assertRegex(arguments, r"^\s*(?:x|left|0)\s*,\s*(?:y|top)\s*,\s*false\s*,\s*&\w+\s*$")
        self.assertNotRegex(self.capture, r"\b(?:for|while)\s*\(")

    def test_input_precedes_idle_decode_and_hold_wait(self):
        loop = self.show[self.show.index("    do {") :]
        poll = loop.index("check(AnyKeyPress, resetButtonStatus)")
        stop = loop.index("if (inputPending) break;")
        due = loop.index("carousel_motion::frameReady(")
        decode = loop.index("captureThemeFrame(")
        self.assertLess(poll, stop)
        self.assertLess(stop, due)
        self.assertLess(due, decode)
        wait = definition(loop, "if (!carousel_motion::frameReady(")
        self.assertIn("vTaskDelay(1);", wait)
        self.assertIn("continue;", wait)
        self.assertNotIn("playFrame(", wait)
        self.assertIn("if (playDurationMs == 0 && result == 0) break;", loop)

    def test_input_can_stop_between_menu_and_rain_work(self):
        loop = self.show[self.show.index("    do {") :]
        menu_decode = loop.index("captureThemeFrame(")
        rain_decode = loop.index("advanceThemeBackdrop(")
        compose = loop.index("carousel_motion::renderCards(")
        poll = "if (frameDisplayed && (forceMenuOption >= 0 || hal_buttons_carousel_pending() || check(AnyKeyPress, resetButtonStatus))) break;"
        self.assertIn(poll, loop[menu_decode:rain_decode])
        self.assertIn(poll, loop[rain_decode:compose])

    def test_resume_skips_storage_and_cold_backdrop_prep_when_input_waits(self):
        self.assertIn("if (!resume && !fs->exists(filename)) return false;", self.show)
        early_exit = definition(self.show, "if (resume && (forceMenuOption >= 0 || hal_buttons_carousel_pending() || check(AnyKeyPress, resetButtonStatus)))")
        self.assertIn("themeMenuDecoder = std::move(decoder);", early_exit)
        self.assertIn("return true;", early_exit)
        self.assertLess(self.show.index("if (resume && (forceMenuOption >= 0 || hal_buttons_carousel_pending()"), self.show.index("prepareThemeBackdrop("))

    def test_cold_deadline_and_normal_holds_use_start_time(self):
        self.assertIn("themeMenuNextFrameAt = millis();", self.show)
        self.assertNotIn("themeMenuNextFrameAt = 0;", self.show)
        self.assertIn("themeMenuNextFrameAt = carousel_motion::nextFrameAt(now, themeMenuFrameDelay);", self.show)
        self.assertIn("nextFrameAt = carousel_motion::nextFrameAt(now, frameDelay);", self.show)
        self.assertIn("bool frameDisplayed = resume;", self.show)
        self.assertIn("frameDisplayed = true;", self.show)

    def test_no_whole_file_scan_or_phase_replay_before_motion(self):
        for slide in (self.slide, self.cards):
            self.assertNotRegex(slide, r"\bgetInfo\s*\(")
            self.assertNotIn("preparedFrameNumber", slide)
            self.assertNotIn("advanceOutgoing", slide)
            self.assertNotRegex(slide, r"\b(?:phase|attempt)\b")
            preparation = slide[: slide.index("const uint32_t start =")]
            self.assertEqual(preparation.count("captureThemeFrame("), 1)
            self.assertNotRegex(preparation, r"\b(?:for|while)\s*\(")
            self.assertIn("!firstFrame && !interrupted && carousel_motion::due(now, themeMenuNextFrameAt)", slide)
            self.assertIn("!firstFrame && !interrupted && carousel_motion::due(now, incomingNextAt)", slide)

    def test_cards_keep_persistent_live_rain_and_one_neighbor_path(self):
        card_branch = definition(self.slide, "if (carousel_motion::cardLayout(")
        self.assertIn("prepareThemeBackdrop(fs, themeSlideFrame.width, themeSlideFrame.height)", card_branch)
        self.assertIn("return slideThemeCards(fs, next, direction, requestedAt);", card_branch)
        self.assertNotIn("themeBackdropDecoder.reset", self.slide + self.cards)
        self.assertIn("!firstFrame && !interrupted && !advanceThemeBackdrop(now)", self.cards)
        self.assertIn("direction, amount, true)", self.cards)
        self.assertIn("carousel_motion::firstMotionProgress", self.cards)
        self.assertIn("step=87", self.cards)
        self.assertLess(self.backdrop.index("return true;"), self.backdrop.index("themeBackdropDecoder.reset();"))

    def test_stream_loop_trailer_retry_is_bounded(self):
        retry = definition(self.show, "if (result >= 0 && gif.getLastError() == GIF_EMPTY_FRAME && playDurationMs != 0)")
        self.assertIn("gif.reset();", retry)
        self.assertEqual(retry.count("gif.playFrame(x, y, false, &frameDelay)"), 1)
        self.assertNotRegex(retry, r"\b(?:for|while)\s*\(")
        self.assertIn("if (result >= 0 && gif.getLastError() == GIF_EMPTY_FRAME) result = -1;", retry)
        self.assertIn("} while (result >= 0);", self.show)
        self.assertIn("if (playDurationMs == 0 && result == 0) break;", self.show)

    def test_fixed_slide_workspace_and_allocation_failure_fallback(self):
        for slide in (self.slide, self.cards):
            self.assertIn("Gif *incomingGif = themeIncomingDecoder.get();", slide)
            self.assertIn("ThemeFrame &incoming = themeIncomingFrame;", slide)
            self.assertIn("std::swap(themeSlideFrame.pixels, incoming.pixels);", slide)
            self.assertIn("themeMenuDecoder.swap(themeIncomingDecoder);", slide)
            self.assertNotRegex(slide, r"\bnew\b|\.allocate\s*\(|\.clear\s*\(")
        # No PSRAM => no RGB565 workspace. Failure leaves the local streaming
        # decoder alive and drops all partially allocated menu workspace.
        self.assertIn("bool cacheFrame = menuRequest && psramFound() &&", self.show)
        cold = definition(self.show, "if (cacheFrame && !resume)")
        self.assertIn("themeIncomingFrame.allocate(", cold)
        self.assertIn("cacheFrame = cacheFrame && themeIncomingDecoder && themeIncomingDecoder->gif;", cold)
        self.assertIn("else releaseThemeSlideFrame();", cold)
        self.assertIn("if (!decoder) return false;", self.show)
        source = without_comments((ROOT / "src/core/display.cpp").read_text(encoding="utf-8"))
        allocation = definition(source, "bool allocate(int w, int h)")
        reuse = allocation.index("if (pixels && width == w && height == h)")
        self.assertLess(reuse, allocation.index("clear();"))
        release = definition(source, "void releaseThemeSlideFrame()")
        for statement in ("themeIncomingDecoder.reset();", "themeIncomingFrame.clear();"):
            self.assertIn(statement, release)
        opener = definition(source, "bool Gif::openGIF(FS *fs")
        self.assertNotRegex(opener, r"\bnew\b")
        self.assertIn("close();", opener)
        close = definition(source, "void Gif::close()")
        self.assertLess(close.index("gif->close();"), close.index("gif->begin(BIG_ENDIAN_PIXELS);"))
        wrapper = definition(source, "void *Gif::openFile(")
        self.assertNotRegex(wrapper, r"\bnew\b")
        self.assertIn("if (!file) return nullptr;", wrapper)

    def test_ble_keyboard_layout_reuses_existing_settings_menu(self):
        source = without_comments((ROOT / "src/core/menu_items/BleMenu.cpp").read_text(encoding="utf-8"))
        self.assertIn('#include "core/settings.h"', source)
        body = definition(source, "void BleMenu::optionsMenu()")
        layout = 'options.push_back({"Keyboard Layout", setBadUSBBLEKeyboardLayoutMenu});'
        self.assertEqual(body.count(layout), 1)
        keyboard = body.index('options.push_back({"BLE Keyboard"')
        route = body.index(layout)
        self.assertLess(keyboard, route)
        guarded_start = body.rfind("#if !defined(LITE_VERSION)", 0, keyboard)
        guarded_end = body.index("#endif", keyboard)
        self.assertGreaterEqual(guarded_start, 0)
        self.assertLess(route, guarded_end)
        self.assertNotRegex(body[keyboard:route], r"#(?:else|endif)")
        self.assertNotIn("keyboardLayout =", body)

    def test_legacy_gestures_stay_outside_the_classified_scope(self):
        board = (ROOT / "boards/m5stack-sticks3/interface.cpp").read_text(encoding="utf-8")
        self.assertEqual(self.buttons.count(".short_press_time = carousel_input::doubleMs,"), 2)
        for event in ("attachSingleClickEventCb", "attachDoubleClickEventCb", "attachLongPressStartEventCb"):
            self.assertEqual(self.buttons.count(event), 2)
        self.assertIn("hal_buttons_init_2(DeviceButtons{SEL_BTN, DW_BTN}, 600);", board)
        self.assertEqual(self.buttons.count("if (!hal2BlockLegacy)"), 6)
        scoped = definition(self.buttons, "if (hal2FastPolling)")
        self.assertIn("hal2Carousel.poll(now, next, previous);", scoped)
        self.assertIn("hal2Carousel.blocksLegacy()", scoped)
        self.assertNotIn("hal2PendingNext;", scoped)
        self.assertIn("hal_buttons_carousel_sampling() || !AnyKeyPress || millis() - timer > 75", self.main)

    def test_eager_scope_is_main_carousel_only_and_ends_before_operation(self):
        self.assertIn("menuType == MENU_TYPE_MAIN && bruceConfig.mainMenuStyle == MAIN_MENU_CAROUSEL && options.size() <= 32", self.menu)
        self.assertIn("hal_buttons_carousel_begin(options.size(), index, enabled)", self.menu)
        self.assertIn("const auto event = hal_buttons_carousel_take();", self.menu)
        self.assertIn("eagerSelection >= 0", self.menu)
        self.assertIn("uint16_t chosen = eagerSelection >= 0 ? eagerSelection : index;", self.menu)
        self.assertLess(self.menu.index("if (instantCarousel) hal_buttons_carousel_end();"), self.menu.index("options[chosen].operation();"))
        self.assertEqual(self.menu.count("if (instantCarousel) hal_buttons_carousel_end();"), 2)
        self.assertIn("findNextEnabled(from, event.direction) == index ? event.direction : 0;", self.menu)

    def test_visible_motion_precedes_incoming_storage_and_decode(self):
        eager = definition(self.cards, "if (eager)")
        self.assertIn("carousel_motion::renderCards(", eager)
        self.assertIn("themeSlideFrame.pixels, themeSlideFrame.pixels", eager)
        self.assertIn("carousel_motion::firstMotionProgress, true)", eager)
        self.assertIn("tft.pushImage(", eager)
        self.assertLess(self.cards.index("tft.pushImage("), self.cards.index("incomingGif->openGIF("))
        self.assertLess(self.cards.index("tft.pushImage("), self.cards.index("captureThemeFrame("))
        self.assertIn("if (firstFrame && !eager) firstMotionMs", self.cards)

    def test_new_intent_interrupts_slide_instead_of_waiting_240ms(self):
        for slide in (self.cards, self.slide):
            self.assertIn("bool interrupted = hal_buttons_carousel_pending();", slide)
            self.assertIn("if (interrupted || elapsed >= carousel_motion::durationMs) break;", slide)
        self.assertIn("const int amount = interrupted ? 1024 :", self.cards)
        self.assertIn("const int offset = interrupted ? width :", self.slide)
        self.assertIn("if (instantCarousel && hal_buttons_carousel_pending())", self.menu)
        self.assertLess(self.menu.index("if (instantCarousel && hal_buttons_carousel_pending())"), self.menu.index("renderedByLambda = options[index].hover("))


if __name__ == "__main__":
    unittest.main(verbosity=2)
