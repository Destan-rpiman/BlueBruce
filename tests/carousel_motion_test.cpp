#include "carousel_motion.h"
#include <initializer_list>

using namespace carousel_motion;

constexpr bool easingTest() {
    int previous = 0;
    for (uint32_t ms = 0; ms <= durationMs + 20; ++ms) {
        const int current = progress(ms);
        if (current < previous || current > 1024) return false;
        if (offset(240, ms) < 0 || offset(240, ms) > 240) return false;
        previous = current;
    }
    return progress(0) == 0 && progress(durationMs) == 1024 &&
           progress(UINT32_MAX) == 1024 && offset(0, 12) == 0 && offset(-1, 12) == 0;
}

constexpr bool geometryTest() {
    for (int direction : {-1, 1}) {
        const int first = direction > 0 ? -1 : -2;
        for (int slot = first; slot < first + 4; ++slot) {
            const Rect from = card(slot), to = card(slot - direction);
            if (from.x + from.width / 2 - to.x - to.width / 2 != direction * 87) return false;
            for (int amount = 0; amount <= 1024; amount += 32) {
                const Rect moved = move(from, to, amount);
                if (moved.width <= 0 || moved.height <= 0) return false;
                for (int row : {0, moved.height - 1}) {
                    for (int column : {0, moved.width - 1}) {
                        for (int sourceSlot : {slot, slot - direction}) {
                            if (!visible(sourceSlot)) continue;
                            const int index = sourceIndex(card(sourceSlot), moved, moved.x + column,
                                                          moved.y + row, 240);
                            if (index < 0 || index >= 240 * 105) return false;
                        }
                    }
                }
            }
        }
    }
    return move(card(-2), card(-1), 0).x == card(-2).x &&
           move(card(-2), card(-1), 1024).x == card(-1).x;
}

constexpr bool liveFrameTest(int direction) {
    uint16_t before[240 * 105]{}, after[240 * 105]{}, backdrop[240 * 105]{}, output[240 * 105]{};
    for (int i = 0; i < 240 * 105; ++i) {
        before[i] = after[i] = 0xFFFF;
        backdrop[i] = 0x1234;
    }
    renderCards(output, before, after, backdrop, direction, 512);
    // These points are safely inside the moving selected/adjacent cards in both directions.
    const int left = 40 * 240 + 77, right = 40 * 240 + 164, rain = 10 * 240;
    if (output[left] != 0xFFFF || output[right] != 0xFFFF || output[rain] != 0x1234) return false;
    for (int i = 0; i < 240 * 105; ++i) {
        before[i] = after[i] = 0x1F00;
        backdrop[i] = 0xE007;
    }
    // The same slide position must use newly advanced FX and background, not snapshots.
    renderCards(output, before, after, backdrop, direction, 512);
    return output[left] == 0x1F00 && output[right] == 0x1F00 && output[rain] == 0xE007;
}

constexpr bool clockTest() {
    return !due(49, 50) && due(50, 50) && due(51, 50) &&
           !due(UINT32_MAX - 5, 4) && due(4, 4) && due(5, UINT32_MAX - 5);
}

constexpr bool inputPriorityTest() {
    for (uint32_t now : std::initializer_list<uint32_t>{0, 49, 50, 51, 1000, UINT32_MAX}) {
        if (frameReady(now, 50, true)) return false;
    }
    return !frameReady(49, 50, false) && frameReady(50, 50, false) &&
           frameReady(51, 50, false) && !frameReady(UINT32_MAX - 5, 4, false) &&
           frameReady(4, 4, false) && !frameReady(4, 4, true);
}

constexpr bool frameHoldTest() {
    const uint32_t start = UINT32_MAX - 24;
    const uint32_t deadline = nextFrameAt(start, 50);
    for (uint32_t elapsed = 0; elapsed < 50; ++elapsed) {
        if (frameReady(start + elapsed, deadline, false)) return false;
    }
    // Input can interrupt a long hold; standalone GIF timing must not be shortened to 1s.
    return deadline == 25 && frameReady(start + 50, deadline, false) &&
           !frameReady(start + 50, deadline, true) && nextFrameAt(10, 5000) == 5010 &&
           nextFrameAt(10, 0) == 20 && nextFrameAt(10, -1) == 20 &&
           frameDelay(-1) == 10 && frameDelay(50) == 50 && frameDelay(5000) == 1000;
}

constexpr bool noCatchUpTest() {
    // Even after thousands of missed holds, schedule from the actual frame start,
    // not the old deadline. There is never a phase-sized burst of decode work.
    for (uint32_t now : std::initializer_list<uint32_t>{50, 50000, UINT32_MAX - 20}) {
        const uint32_t next = nextFrameAt(now, 50);
        if (frameReady(now, next, false) || !frameReady(now + 50, next, false)) return false;
        if (frameReady(now + 50, next, true)) return false;
    }
    return true;
}

constexpr bool endpointTest(int direction) {
    uint16_t before[240 * 105]{}, after[240 * 105]{}, backdrop[240 * 105]{}, output[240 * 105]{};
    for (int i = 0; i < 240 * 105; ++i) {
        before[i] = static_cast<uint16_t>(i);
        after[i] = static_cast<uint16_t>(i + 123);
        backdrop[i] = 42;
    }
    renderCards(output, before, after, backdrop, direction, 0);
    for (int i = 0; i < 240 * 105; ++i) if (output[i] != before[i]) return false;
    renderCards(output, before, after, backdrop, direction, 1024);
    for (int i = 0; i < 240 * 105; ++i) if (output[i] != after[i]) return false;
    renderCards(output, before, after, backdrop, direction, 512);
    // Top margin must not slide horizontally; the Matrix layer stays in screen coordinates.
    return output[0] == blend(before[0], after[0], 512) && output[3 * 240] == 42;
}

constexpr bool continuousBackgroundTest(int direction) {
    uint16_t before[240 * 105]{}, after[240 * 105]{}, backdrop[240 * 105]{}, output[240 * 105]{};
    for (int i = 0; i < 240 * 105; ++i) {
        before[i] = 0x1234;
        after[i] = 0xABCD;
        backdrop[i] = 0xE007;
    }
    for (int amount : {0, 512, 1024}) {
        renderCards(output, before, after, backdrop, direction, amount, true);
        // Rain is never replaced by a newly opened menu's frame-zero background.
        for (int y : {0, 2, 92}) if (output[y * 240] != 0xE007) return false;
        const uint16_t caption = amount <= 0 ? before[100 * 240] : amount >= 1024 ? after[100 * 240] :
                                 blend(before[100 * 240], after[100 * 240], amount);
        if (output[100 * 240] != caption) return false;
        if (amount == 0 || amount == 1024) {
            if (output[10 * 240] != 0xE007 || output[50 * 240] != 0xE007) return false;
            const uint16_t selected = amount == 0 ? 0x1234 : 0xABCD;
            if (output[40 * 240 + 120] != selected || output[40 * 240 + 30] != selected ||
                output[40 * 240 + 200] != selected) return false;
        }
    }
    return true;
}

constexpr bool firstMotionTest() {
    for (int direction : {-1, 1}) {
        const Rect start = card(0), first = move(start, card(-direction), firstMotionProgress);
        if ((start.x - first.x) * direction < 1) return false;
        if (first.width <= 0 || first.height <= 0) return false;
    }
    return true;
}

static_assert(viewportFits(240, 135, 240, 105) && viewportLeft(240, 240) == 0, "M5StickS3 keeps native theme geometry");
static_assert(viewportFits(320, 170, 240, 105) && viewportLeft(320, 240) == 40, "T-Embed centers without resizing");
static_assert(viewportFits(320, 240, 240, 105) && viewportLeft(320, 240) == 40, "CYD centers without resizing");
static_assert(viewportFits(480, 320, 240, 105) && viewportLeft(480, 240) == 120, "Wider panels keep the same 240px viewport");
static_assert(!viewportFits(135, 240, 240, 105) && !viewportFits(240, 100, 240, 105), "Undersized viewports never capture out of bounds");
static_assert(easingTest(), "easing must be bounded, monotonic and finish exactly");
static_assert(geometryTest(), "both directions must move exactly one adjacent card");
static_assert(cardLayout(240, 105, true), "opt-in card layout must work without a board macro");
static_assert(!cardLayout(240, 105, false) && !cardLayout(320, 105, true) && !cardLayout(240, 135, true),
              "unrelated themes must retain screen transitions");
static_assert(clockTest(), "animation deadlines must survive the millis rollover");
static_assert(inputPriorityTest(), "pending input must beat even an overdue GIF decode");
static_assert(frameHoldTest(), "GIF holds must remain interruptible without shortening their timing");
static_assert(noCatchUpTest(), "a long idle must not create a pre-motion decode backlog");
static_assert(endpointTest(-1), "previous must retain exact old/new endpoint frames");
static_assert(endpointTest(1), "next must retain exact old/new endpoint frames");
static_assert(liveFrameTest(-1), "previous must retain advancing screen-space rain and moving icon FX");
static_assert(liveFrameTest(1), "next must retain advancing screen-space rain and moving icon FX");
static_assert(continuousBackgroundTest(-1), "previous must retain rain through the cold incoming phase and idle handoff");
static_assert(continuousBackgroundTest(1), "next must retain rain through the cold incoming phase and idle handoff");
static_assert(firstMotionTest(), "the first fast-path render must move at least one pixel in the requested direction");
static_assert(blend(0x1234, 0xABCD, 0) == 0x1234, "blend initial color");
static_assert(blend(0x1234, 0xABCD, 1024) == 0xABCD, "blend final color");
