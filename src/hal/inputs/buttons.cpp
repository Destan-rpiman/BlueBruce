#include "buttons.h"

#include "core/display.h"
#include "core/powerSave.h"
#include "globals.h"

#if defined(BUTTONS_IDF_COMPONENT)
#include <Button.h>

static Button *hal2Btn1 = nullptr;
static Button *hal2Btn2 = nullptr;
static volatile bool hal2PendingNext = false;
static volatile bool hal2PendingSel = false;
static volatile bool hal2PendingPrev = false;
static volatile bool hal2PendingEsc = false;

static DeviceButtons hal2Pins;
static bool hal2Configured = false;
static carousel_input::Buttons hal2Carousel;
static volatile bool hal2BlockLegacy = false;
static volatile bool hal2FastPolling = false;
static volatile bool hal2CarouselActive = false;

static void hal2OnBtn1Click(void *, void *) { if (!hal2BlockLegacy) hal2PendingNext = true; }
static void hal2OnBtn1Long(void *, void *) { if (!hal2BlockLegacy) hal2PendingSel = true; }
static void hal2OnBtn1Double(void *, void *) { if (!hal2BlockLegacy) hal2PendingSel = true; }
static void hal2OnBtn2Click(void *, void *) { if (!hal2BlockLegacy) hal2PendingPrev = true; }
static void hal2OnBtn2Long(void *, void *) { if (!hal2BlockLegacy) hal2PendingEsc = true; }
static void hal2OnBtn2Double(void *, void *) { if (!hal2BlockLegacy) hal2PendingEsc = true; }

static void hal2ClearPending() {
    hal2PendingNext = hal2PendingPrev = hal2PendingSel = hal2PendingEsc = false;
}
#endif

static void configurePin(int8_t pin, bool pullup) {
    if (pin < 0) return;
    if (pullup) pinMode(pin, INPUT_PULLUP);
    else pinMode(pin, INPUT);
}

static bool pressed(int8_t pin, bool activeHigh = false) {
    if (pin < 0) return false;
    return activeHigh ? digitalRead(pin) == HIGH : digitalRead(pin) == LOW;
}

bool hal_buttons_carousel_begin(int count, int index, uint32_t enabled) {
#if defined(BUTTONS_IDF_COMPONENT) && defined(HAS_2_BUTTONS)
    if (!hal2Configured) return false;
    inputLock();
    const bool active = hal2Carousel.begin(count, index, enabled, millis(),
        pressed(hal2Pins.btn1, hal2Pins.activeHigh), pressed(hal2Pins.btn2, hal2Pins.activeHigh));
    if (active) {
        hal2BlockLegacy = hal2FastPolling = hal2CarouselActive = true;
        hal2ClearPending();
        NextPress = PrevPress = SelPress = EscPress = AnyKeyPress = false;
    }
    inputUnlock();
    return active;
#else
    (void)count; (void)index; (void)enabled;
    return false;
#endif
}

void hal_buttons_carousel_end() {
#if defined(BUTTONS_IDF_COMPONENT)
    inputLock();
    if (hal2Carousel.active()) {
        hal2Carousel.end(millis(), pressed(hal2Pins.btn1, hal2Pins.activeHigh), pressed(hal2Pins.btn2, hal2Pins.activeHigh));
        hal2CarouselActive = false;
        hal2ClearPending();
        NextPress = PrevPress = SelPress = EscPress = AnyKeyPress = false;
    }
    inputUnlock();
#endif
}

bool hal_buttons_carousel_active() {
#if defined(BUTTONS_IDF_COMPONENT)
    return hal2CarouselActive;
#else
    return false;
#endif
}

bool hal_buttons_carousel_sampling() {
#if defined(BUTTONS_IDF_COMPONENT)
    return hal2FastPolling;
#else
    return false;
#endif
}

bool hal_buttons_carousel_pending() {
#if defined(BUTTONS_IDF_COMPONENT)
    inputLock();
    const bool pending = hal2Carousel.active() && hal2Carousel.pending();
    inputUnlock();
    return pending;
#else
    return false;
#endif
}

carousel_input::Event hal_buttons_carousel_take() {
    carousel_input::Event event;
#if defined(BUTTONS_IDF_COMPONENT)
    inputLock();
    if (hal2Carousel.active()) event = hal2Carousel.take();
    if (event.action != carousel_input::Action::None && !SerialCmdPress) AnyKeyPress = false;
    inputUnlock();
#endif
    return event;
}

void hal_buttons_carousel_sync(int index) {
#if defined(BUTTONS_IDF_COMPONENT)
    inputLock();
    hal2Carousel.sync(index);
    inputUnlock();
#else
    (void)index;
#endif
}

void hal_buttons_init(const DeviceButtons &cfg, uint8_t count) {
    configurePin(cfg.btn1, cfg.pullup);
    if (count >= 3) {
        configurePin(cfg.btn2, cfg.pullup);
        configurePin(cfg.btn3, cfg.pullup);
    }
    if (count >= 5) {
        configurePin(cfg.btn4, cfg.pullup);
        configurePin(cfg.btn5, cfg.pullup);
    }
    if (count >= 6) configurePin(cfg.btn6, cfg.pullup);
}

void hal_buttons_init_2(const DeviceButtons &cfg, uint16_t long_press_ms) {
#if defined(BUTTONS_IDF_COMPONENT)
    hal2Pins = cfg;
    hal2Configured = true;
    button_config_t btn1Cfg = {
        .type = BUTTON_TYPE_GPIO,
        .long_press_time = long_press_ms,
        .short_press_time = carousel_input::doubleMs,
        .gpio_button_config = {.gpio_num = cfg.btn1, .active_level = 0},
    };
    button_config_t btn2Cfg = {
        .type = BUTTON_TYPE_GPIO,
        .long_press_time = long_press_ms,
        .short_press_time = carousel_input::doubleMs,
        .gpio_button_config = {.gpio_num = cfg.btn2, .active_level = 0},
    };
    hal2Btn1 = new Button(btn1Cfg);
    hal2Btn1->attachSingleClickEventCb(&hal2OnBtn1Click, nullptr);
    hal2Btn1->attachDoubleClickEventCb(&hal2OnBtn1Double, nullptr);
    hal2Btn1->attachLongPressStartEventCb(&hal2OnBtn1Long, nullptr);

    hal2Btn2 = new Button(btn2Cfg);
    hal2Btn2->attachSingleClickEventCb(&hal2OnBtn2Click, nullptr);
    hal2Btn2->attachDoubleClickEventCb(&hal2OnBtn2Double, nullptr);
    hal2Btn2->attachLongPressStartEventCb(&hal2OnBtn2Long, nullptr);
#else
    (void)cfg;
    (void)long_press_ms;
#endif
}

void hal_buttons_poll_2() {
#if defined(BUTTONS_IDF_COMPONENT)
    if (hal2FastPolling) {
        const bool next = pressed(hal2Pins.btn1, hal2Pins.activeHigh);
        const bool previous = pressed(hal2Pins.btn2, hal2Pins.activeHigh);
        const uint32_t now = millis();
        const int before = hal2Carousel.selected();
        hal2Carousel.poll(now, next, previous);
        hal2BlockLegacy = hal2Carousel.blocksLegacy();
        hal2FastPolling = hal2Carousel.active() || hal2BlockLegacy;
        if (hal2Carousel.active()) {
            if (hal2Carousel.pending()) {
                if (wakeUpScreen()) hal2Carousel.suppressUntilRelease(now, next, previous, before);
                else AnyKeyPress = true;
            }
            return;
        }
        if (hal2BlockLegacy) { hal2ClearPending(); return; }
    }
    // Submenus retain the pinned driver's single/double/hold classification.
    if (!hal2PendingNext && !hal2PendingPrev && !hal2PendingSel && !hal2PendingEsc) return;
    if (!wakeUpScreen()) AnyKeyPress = true;
    else { hal2ClearPending(); return; }
    NextPress = hal2PendingNext;
    PrevPress = hal2PendingPrev;
    SelPress = hal2PendingSel;
    EscPress = hal2PendingEsc;
    hal2ClearPending();
#endif
}

void hal_buttons_poll_1(const DeviceButtons &cfg) {
    static unsigned long tm = 0;
    constexpr unsigned long kInputDebounceMs = 75;
    if (millis() - tm < kInputDebounceMs && !LongPress) return;

    checkPowerSaveTime();

    static bool buttonWasDown = false;
    static unsigned long buttonDownAt = 0;
    static uint8_t drawn = 2;
    constexpr unsigned long kSelectPressMs = 550;
    constexpr unsigned long kBackPressMs = 1200;
    constexpr unsigned long kDoublePressIntervalMs = 300;

    static unsigned long lastButtonReleaseTime = 0;
    static int clickCount = 0;
    static bool pendingNextPress = false;
    static unsigned long pendingTime = 0;

    if (pendingNextPress && millis() - pendingTime > kDoublePressIntervalMs) {
        NextPress = true;
        pendingNextPress = false;
    }

    bool buttonDown = pressed(cfg.btn1, cfg.activeHigh);

    if (buttonDown && !buttonWasDown) {
        buttonWasDown = true;
        buttonDownAt = millis();
        tm = millis();
        AnyKeyPress = true;
        LongPress = false;
        if (wakeUpScreen()) return;
    }

    if (buttonDown) {
        AnyKeyPress = true;
        if (millis() - buttonDownAt >= kSelectPressMs) {
            LongPress = true;
            if (drawn > 1) {
                tft.fillRect(tftWidth - 3, 0, 3, tftHeight, TFT_GREENYELLOW);
                tft.fillRect(0, tftHeight - 3, tftWidth, 3, TFT_GREENYELLOW);
                drawn = 1;
            }
        }
        if (millis() - buttonDownAt >= kBackPressMs && drawn > 0) {
            tft.fillRect(tftWidth - 3, 0, 3, tftHeight, TFT_RED);
            tft.fillRect(0, tftHeight - 3, tftWidth, 3, TFT_RED);
            drawn = 0;
        }
        return;
    }

    if (buttonWasDown) {
        buttonWasDown = false;
        unsigned long heldMs = millis() - buttonDownAt;
        tft.fillRect(tftWidth - 3, 0, 3, tftHeight, bruceConfig.bgColor);
        tft.fillRect(0, tftHeight - 3, tftWidth, 3, bruceConfig.bgColor);
        drawn = 2;

        if (millis() - lastButtonReleaseTime > kDoublePressIntervalMs) { clickCount = 0; }

        if (heldMs >= kBackPressMs) {
            EscPress = true;
            pendingNextPress = false;
        } else if (heldMs >= kSelectPressMs) {
            SelPress = true;
            pendingNextPress = false;
        } else {
            clickCount++;
            lastButtonReleaseTime = millis();

            if (clickCount >= 2) {
                PrevPress = true;
                clickCount = 0;
                pendingNextPress = false;
                AnyKeyPress = true;
                LongPress = false;
                return;
            } else {
                pendingNextPress = true;
                pendingTime = millis();
            }
        }
        AnyKeyPress = true;
        LongPress = false;
    }
}

void hal_buttons_poll_3(const DeviceButtons &cfg) {
    static unsigned long tm = 0;
    if (millis() - tm < 200 && !LongPress) return;

    bool prev = pressed(cfg.btn1, cfg.activeHigh);
    bool next = pressed(cfg.btn2, cfg.activeHigh);
    bool sel = pressed(cfg.btn3, cfg.activeHigh);

    bool anyPressed = prev || next || sel;
    if (anyPressed) tm = millis();
    if (anyPressed && wakeUpScreen()) return;

    AnyKeyPress = anyPressed;
    EscPress = prev && next;
    if (EscPress) return;
    PrevPress = prev;
    NextPress = next;
    SelPress = sel;
}

void hal_buttons_poll_5(const DeviceButtons &cfg) {
    static unsigned long tm = 0;
    if (millis() - tm < 200 && !LongPress) return;

    bool prev = pressed(cfg.btn1, cfg.activeHigh);
    bool next = pressed(cfg.btn2, cfg.activeHigh);
    bool up = pressed(cfg.btn3, cfg.activeHigh);
    bool down = pressed(cfg.btn4, cfg.activeHigh);
    bool sel = pressed(cfg.btn5, cfg.activeHigh);

    if (!(prev || next || up || down || sel)) return;
    tm = millis();
    if (!wakeUpScreen()) AnyKeyPress = true;
    else return;

    if (prev && next) {
        EscPress = true;
        return;
    }
    if (prev) PrevPress = true;
    if (next) NextPress = true;
    if (up) {
        UpPress = true;
        PrevPagePress = true;
    }
    if (down) {
        DownPress = true;
        NextPagePress = true;
    }
    if (sel) SelPress = true;
}

void hal_buttons_poll_6(const DeviceButtons &cfg, bool esc_on_combo_too) {
    static unsigned long tm = 0;
    if (millis() - tm < 200 && !LongPress) return;

    bool prev = pressed(cfg.btn1, cfg.activeHigh);
    bool next = pressed(cfg.btn2, cfg.activeHigh);
    bool up = pressed(cfg.btn3, cfg.activeHigh);
    bool down = pressed(cfg.btn4, cfg.activeHigh);
    bool sel = pressed(cfg.btn5, cfg.activeHigh);
    bool esc = pressed(cfg.btn6, cfg.activeHigh);

    if (!(prev || next || up || down || sel || esc)) return;
    tm = millis();
    if (!wakeUpScreen()) AnyKeyPress = true;
    else return;

    if (esc || (esc_on_combo_too && prev && next)) {
        EscPress = true;
        return;
    }
    if (prev) PrevPress = true;
    if (next) NextPress = true;
    if (up) {
        UpPress = true;
        PrevPagePress = true;
    }
    if (down) {
        DownPress = true;
        NextPagePress = true;
    }
    if (sel) SelPress = true;
}
