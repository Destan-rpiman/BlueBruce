#include "carousel_input.h"

using carousel_input::Action;
using carousel_input::Buttons;
using carousel_input::Event;

constexpr bool event(Buttons &buttons, Action action, int index, int direction = 0) {
    const Event result = buttons.take();
    return result.action == action && result.index == index && result.direction == direction && !buttons.pending();
}
constexpr bool none(Buttons &buttons) { return !buttons.pending() && buttons.take().action == Action::None; }
constexpr void down(Buttons &buttons, uint32_t now, int direction) {
    buttons.poll(now, direction > 0, direction < 0);
    buttons.poll(now + carousel_input::debounceMs, direction > 0, direction < 0);
}
constexpr void up(Buttons &buttons, uint32_t now) {
    buttons.poll(now, false, false);
    buttons.poll(now + carousel_input::debounceMs, false, false);
}
constexpr bool single(Buttons &buttons, uint32_t now, int direction) {
    down(buttons, now, direction);
    if (!none(buttons)) return false;
    up(buttons, now + 20);
    if (!none(buttons)) return false;
    buttons.poll(now + 30 + carousel_input::doubleMs, false, false);
    if (!none(buttons)) return false; // exactly 50ms still belongs to a possible double
    buttons.poll(now + 31 + carousel_input::doubleMs, false, false);
    return true;
}

constexpr bool noPreview(int direction) {
    Buttons buttons;
    if (!buttons.begin(8, 3, 0xFF, 0, false, false)) return false;
    buttons.poll(100, direction > 0, direction < 0);
    if (!none(buttons)) return false;
    buttons.poll(109, direction > 0, direction < 0);
    if (!none(buttons)) return false;
    buttons.poll(110, direction > 0, direction < 0);
    if (!none(buttons) || buttons.selected() != 3) return false;
    up(buttons, 160);
    for (uint32_t now = 171; now <= 220; ++now) {
        buttons.poll(now, false, false);
        if (!none(buttons) || buttons.selected() != 3) return false;
    }
    buttons.poll(221, false, false);
    if (!event(buttons, Action::Navigate, 3 + direction, direction)) return false;
    buttons.poll(1000, false, false);
    return none(buttons) && buttons.selected() == 3 + direction;
}

constexpr bool heldButton(int direction) {
    Buttons buttons;
    buttons.begin(8, 3, 0xFF, 0, false, false);
    down(buttons, 100, direction);
    if (!none(buttons)) return false;
    for (uint32_t now = 120; now < 710; now += 10) {
        buttons.poll(now, direction > 0, direction < 0);
        if (!none(buttons) || buttons.selected() != 3) return false;
    }
    buttons.poll(710, direction > 0, direction < 0);
    if (!event(buttons, direction > 0 ? Action::Select : Action::Back, 3)) return false;
    for (uint32_t now = 720; now <= 2000; now += 10) {
        buttons.poll(now, direction > 0, direction < 0);
        if (!none(buttons)) return false;
    }
    up(buttons, 2010);
    return none(buttons) && buttons.selected() == 3;
}

constexpr bool doubleWithoutNavigation(int direction, uint32_t interval) {
    Buttons buttons;
    buttons.begin(8, 3, 0xFF, 0, false, false);
    down(buttons, 100, direction);
    if (!none(buttons) || buttons.selected() != 3) return false;
    up(buttons, 150); // stable release at 160
    if (!none(buttons) || buttons.selected() != 3) return false;
    down(buttons, 160 + interval - carousel_input::debounceMs, direction);
    if (!event(buttons, direction > 0 ? Action::Select : Action::Back, 3)) return false;
    buttons.poll(2000, direction > 0, direction < 0);
    if (!none(buttons)) return false;
    up(buttons, 2010);
    buttons.poll(3000, false, false);
    return none(buttons) && buttons.selected() == 3;
}

constexpr bool singleThenSingle(int direction) {
    Buttons buttons;
    buttons.begin(8, 3, 0xFF, 0, false, false);
    down(buttons, 100, direction);
    if (!none(buttons)) return false;
    up(buttons, 150); // stable at 160
    down(buttons, 201, direction); // stable at 211: 51ms, just outside double window
    if (!event(buttons, Action::Navigate, 3 + direction, direction)) return false;
    up(buttons, 240);
    if (!none(buttons)) return false;
    buttons.poll(301, false, false);
    return event(buttons, Action::Navigate, 3 + 2 * direction, direction);
}

constexpr bool bounceTest() {
    Buttons buttons;
    buttons.begin(8, 3, 0xFF, 0, false, false);
    for (uint32_t now = 100; now < 140; ++now) {
        buttons.poll(now, (now & 1) != 0, false);
        if (!none(buttons)) return false;
    }
    buttons.poll(140, true, false);
    buttons.poll(150, true, false);
    if (!none(buttons)) return false;
    buttons.poll(160, false, false); // brief release noise is not a click
    buttons.poll(165, true, false);
    buttons.poll(180, true, false);
    if (!none(buttons)) return false;
    buttons.poll(750, true, false);
    return event(buttons, Action::Select, 3);
}

constexpr bool reversalTest(int first) {
    Buttons buttons;
    buttons.begin(8, 3, 0xFF, 0, false, false);
    down(buttons, 100, first);
    if (!none(buttons)) return false;
    up(buttons, 120);
    down(buttons, 131, -first); // an opposite DOWN resolves the first single immediately
    if (!event(buttons, Action::Navigate, 3 + first, first)) return false;
    up(buttons, 160);
    buttons.poll(221, false, false);
    return event(buttons, Action::Navigate, 3, -first);
}

constexpr bool coalescedTapsTest() {
    Buttons buttons;
    buttons.begin(8, 0, 0xFF, 0, false, false);
    // Do not consume while the display is busy. Only classified singles count;
    // the mailbox retains their cumulative target, not a backlog of animations.
    down(buttons, 10, 1);
    up(buttons, 30);
    down(buttons, 161, 1);
    up(buttons, 181);
    down(buttons, 312, 1);
    up(buttons, 332);
    buttons.poll(393, false, false);
    if (!event(buttons, Action::Navigate, 3, 1)) return false;
    if (!single(buttons, 410, -1)) return false;
    return event(buttons, Action::Navigate, 2, -1);
}

constexpr bool simultaneousTest(bool staggered) {
    Buttons buttons;
    buttons.begin(8, 3, 0xFF, 0, false, false);
    if (staggered) {
        down(buttons, 100, 1);
        if (!none(buttons)) return false;
        buttons.poll(120, true, true);
        buttons.poll(130, true, true);
    } else {
        buttons.poll(100, true, true);
        buttons.poll(110, true, true);
    }
    if (!none(buttons) || buttons.selected() != 3) return false;
    buttons.poll(1000, true, true);
    buttons.poll(1010, false, true);
    buttons.poll(1020, false, true);
    buttons.poll(2000, false, true);
    if (!none(buttons)) return false;
    up(buttons, 2010);
    if (!single(buttons, 2030, -1)) return false;
    return event(buttons, Action::Navigate, 2, -1);
}

constexpr bool enterWhileHeld(int direction) {
    Buttons buttons;
    buttons.begin(8, 3, 0xFF, 0, direction > 0, direction < 0);
    buttons.poll(1000, direction > 0, direction < 0);
    if (!none(buttons)) return false;
    up(buttons, 1010);
    if (!single(buttons, 1030, direction)) return false;
    return event(buttons, Action::Navigate, 3 + direction, direction);
}

constexpr bool leaveWhileHeld() {
    Buttons buttons;
    buttons.begin(8, 3, 0xFF, 0, false, false);
    down(buttons, 100, 1);
    buttons.end(120, true, false);
    if (buttons.active() || !buttons.blocksLegacy() || !none(buttons)) return false;
    buttons.poll(1000, true, false);
    if (!buttons.blocksLegacy() || !none(buttons)) return false;
    up(buttons, 1010);
    buttons.poll(1010 + carousel_input::handoffMs - 1, false, false);
    if (!buttons.blocksLegacy()) return false;
    buttons.poll(1010 + carousel_input::handoffMs, false, false);
    if (buttons.blocksLegacy() || !none(buttons)) return false;
    down(buttons, 1200, 1);
    return none(buttons) && !buttons.active();
}

constexpr bool enterExitHeld() {
    Buttons buttons;
    buttons.begin(8, 3, 0xFF, 0, false, false);
    down(buttons, 100, 1);
    buttons.end(120, true, false);
    buttons.begin(8, 3, 0xFF, 200, true, false);
    buttons.poll(1000, true, false);
    if (!none(buttons)) return false;
    up(buttons, 1010);
    if (!single(buttons, 1030, 1)) return false;
    return event(buttons, Action::Navigate, 4, 1);
}

constexpr bool rolloverTest(bool activateByDouble) {
    Buttons buttons;
    const uint32_t start = UINT32_MAX - 30;
    buttons.begin(8, 3, 0xFF, start - 20, false, false);
    down(buttons, start, 1);
    if (!none(buttons)) return false;
    if (activateByDouble) {
        up(buttons, start + 20);
        down(buttons, start + 60, 1);
    } else {
        buttons.poll(start + 609, true, false);
        if (!none(buttons)) return false;
        buttons.poll(start + 610, true, false);
    }
    return event(buttons, Action::Select, 3);
}

constexpr bool handoffAndSingleRolloverTest() {
    Buttons buttons;
    const uint32_t start = UINT32_MAX - 30;
    buttons.begin(8, 3, 0xFF, start - 20, false, false);
    if (!single(buttons, start, 1) || !event(buttons, Action::Navigate, 4, 1)) return false;
    buttons.end(start + 100, false, false);
    buttons.poll(start + 100 + carousel_input::handoffMs - 1, false, false);
    if (!buttons.blocksLegacy()) return false;
    buttons.poll(start + 100 + carousel_input::handoffMs, false, false);
    return !buttons.blocksLegacy();
}

constexpr bool disabledAndWrapTest() {
    Buttons buttons;
    buttons.begin(8, 7, 0xA9, 0, false, false); // enabled 0,3,5,7
    if (!single(buttons, 10, 1) || !event(buttons, Action::Navigate, 0, 1)) return false;
    if (!single(buttons, 110, -1) || !event(buttons, Action::Navigate, 7, -1)) return false;
    if (!single(buttons, 210, -1)) return false;
    return event(buttons, Action::Navigate, 5, -1);
}

constexpr bool singleEnabledTest() {
    Buttons buttons;
    buttons.begin(8, 3, 8, 0, false, false);
    if (!single(buttons, 10, 1) || !event(buttons, Action::Navigate, 3, 1)) return false;
    down(buttons, 110, 1);
    buttons.poll(720, true, false);
    return event(buttons, Action::Select, 3);
}

constexpr bool syncTest() {
    Buttons buttons;
    buttons.begin(8, 3, 0xFF, 0, false, false);
    if (!single(buttons, 10, 1)) return false;
    buttons.sync(2); // pending GPIO target wins
    if (!event(buttons, Action::Navigate, 4, 1)) return false;
    down(buttons, 110, 1);
    buttons.sync(2); // external navigation cancels the unclassified hold
    if (buttons.selected() != 2) return false;
    buttons.poll(1000, true, false);
    if (!none(buttons)) return false;
    up(buttons, 1010);
    down(buttons, 1030, 1);
    buttons.poll(1640, true, false);
    return event(buttons, Action::Select, 2);
}

constexpr bool wakeSuppressionTest() {
    Buttons buttons;
    buttons.begin(8, 3, 0xFF, 0, false, false);
    if (!single(buttons, 100, 1)) return false;
    buttons.suppressUntilRelease(181, false, false, 3);
    buttons.poll(1000, false, false);
    if (!none(buttons) || buttons.selected() != 3) return false;
    if (!single(buttons, 1030, 1)) return false;
    return event(buttons, Action::Navigate, 4, 1);
}

constexpr bool actionCannotBeOverwrittenTest() {
    Buttons buttons;
    buttons.begin(8, 3, 0xFF, 0, false, false);
    down(buttons, 10, 1);
    up(buttons, 30);
    down(buttons, 50, 1);
    up(buttons, 70);
    down(buttons, 201, -1);
    return event(buttons, Action::Select, 3);
}

constexpr bool invalidBeginTest() {
    Buttons buttons;
    return !buttons.begin(0, 0, 0, 0, false, false) && !buttons.begin(33, 0, UINT32_MAX, 0, false, false) &&
           !buttons.begin(8, -1, 0xFF, 0, false, false) && !buttons.begin(8, 8, 0xFF, 0, false, false) &&
           !buttons.begin(8, 3, 1, 0, false, false) && !buttons.active() && !buttons.blocksLegacy();
}

static_assert(noPreview(1), "Next must wait for 50ms classification, without a wrong-item DOWN preview");
static_assert(noPreview(-1), "Previous must wait for classification without a preview jump");
static_assert(heldButton(1), "Next hold selects the unchanged current item once");
static_assert(heldButton(-1), "Previous hold goes Back once without navigating");
static_assert(carousel_input::doubleMs == 50, "The requested release-to-second-DOWN window is 50ms");
static_assert(doubleWithoutNavigation(1, 40), "Next double selects current item without navigation");
static_assert(doubleWithoutNavigation(-1, 40), "Previous double goes Back without navigation");
static_assert(doubleWithoutNavigation(1, 50), "The 50ms double boundary is inclusive");
static_assert(singleThenSingle(1), "51ms-separated Next clicks classify as two singles");
static_assert(singleThenSingle(-1), "51ms-separated Previous clicks classify as two singles");
static_assert(bounceTest(), "Sub-debounce noise must not navigate or create a double");
static_assert(reversalTest(1), "Opposite DOWN resolves pending Next without animation waits");
static_assert(reversalTest(-1), "Opposite DOWN resolves pending Previous without animation waits");
static_assert(coalescedTapsTest(), "A busy display retains the latest cumulative classified target");
static_assert(simultaneousTest(false), "Simultaneous buttons must not navigate/select");
static_assert(simultaneousTest(true), "Overlapping buttons cancel the unclassified gesture");
static_assert(enterWhileHeld(1), "Entering while Next is held must ignore that complete gesture");
static_assert(enterWhileHeld(-1), "Entering while Previous is held must ignore that complete gesture");
static_assert(leaveWhileHeld(), "Leaving while held quarantines delayed legacy callbacks");
static_assert(enterExitHeld(), "Reentering while held must not inject stale navigation");
static_assert(rolloverTest(false), "Hold classification survives millis rollover");
static_assert(rolloverTest(true), "Double classification survives millis rollover");
static_assert(handoffAndSingleRolloverTest(), "Single and handoff deadlines survive millis rollover");
static_assert(disabledAndWrapTest(), "Singles skip disabled options and wrap one neighbor");
static_assert(singleEnabledTest(), "One enabled option remains selectable");
static_assert(syncTest(), "External navigation cannot overwrite a queued GPIO event or preserve a stale hold");
static_assert(wakeSuppressionTest(), "Wake-only gesture must not leak navigation/select");
static_assert(actionCannotBeOverwrittenTest(), "Select/Back wins over coalesced navigation");
static_assert(invalidBeginTest(), "Invalid bounds must not arm input");
