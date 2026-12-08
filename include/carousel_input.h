#ifndef BRUCE_CAROUSEL_INPUT_H
#define BRUCE_CAROUSEL_INPUT_H

#include <stdint.h>

// Pure state used by the two-button HAL. GPIO sampling, locking and drawing stay outside.
namespace carousel_input {
constexpr uint32_t debounceMs = 10;
constexpr uint32_t doubleMs = 50;
constexpr uint32_t holdMs = 600;
constexpr uint32_t handoffMs = doubleMs + 2 * debounceMs;

enum class Action : uint8_t { None, Navigate, Select, Back };
struct Event {
    Action action = Action::None;
    int index = 0;
    int direction = 0;
};

struct Debounced {
    bool raw = false, down = false;
    uint32_t changedAt = 0;
    constexpr void reset(bool level, uint32_t now) { raw = down = level; changedAt = now; }
    constexpr bool update(bool level, uint32_t now) {
        if (level != raw) { raw = level; changedAt = now; }
        if (down == raw || now - changedAt < debounceMs) return false;
        down = raw;
        return true;
    }
};

class Buttons {
public:
    constexpr bool begin(int count, int index, uint32_t enabled, uint32_t now, bool next, bool previous) {
        if (count < 1 || count > 32 || index < 0 || index >= count || !(enabled & (uint32_t{1} << index)))
            return false;
        count_ = count;
        enabled_ = enabled;
        index_ = origin_ = index;
        active_ = blocked_ = true;
        armed_ = !next && !previous;
        chord_ = latched_ = waiting_ = false;
        owner_ = 0;
        pending_ = {};
        next_.reset(next, now);
        previous_.reset(previous, now);
        quietAt_ = now;
        return true;
    }

    constexpr void end(uint32_t now, bool next, bool previous) {
        if (!active_) return;
        active_ = armed_ = false;
        blocked_ = true;
        pending_ = {};
        next_.reset(next, now);
        previous_.reset(previous, now);
        quietAt_ = now;
    }

    constexpr bool active() const { return active_; }
    constexpr bool blocksLegacy() const { return blocked_; }
    constexpr bool pending() const { return pending_.action != Action::None; }
    constexpr int selected() const { return index_; }

    constexpr Event take() { const Event event = pending_; pending_ = {}; return event; }

    // Remote/keyboard navigation is authoritative, but must not overwrite a newer GPIO intent.
    constexpr void sync(int index) {
        if (!active_ || pending() || index == index_ || index < 0 || index >= count_ ||
            !(enabled_ & (uint32_t{1} << index))) return;
        index_ = origin_ = index;
        owner_ = 0;
        waiting_ = false;
        armed_ = !next_.down && !previous_.down;
    }

    constexpr void suppressUntilRelease(uint32_t now, bool next, bool previous, int index) {
        begin(count_, index, enabled_, now, next, previous);
        armed_ = false;
    }

    constexpr void poll(uint32_t now, bool next, bool previous) {
        const bool nextEdge = next_.update(next, now);
        const bool previousEdge = previous_.update(previous, now);
        if (!active_) {
            // The legacy driver's single/double callback arrives after release. Quarantine
            // the old gesture through that window rather than leaking it into a submenu.
            if (next || previous || next_.down || previous_.down) quietAt_ = now;
            else if (now - quietAt_ >= handoffMs) blocked_ = false;
            return;
        }
        if (!armed_) {
            if (!next && !previous && !next_.down && !previous_.down) armed_ = true;
            return;
        }
        if (latched_) {
            if (!next_.down && !previous_.down) latched_ = false;
            return;
        }
        if (pending_.action == Action::Select || pending_.action == Action::Back) return;
        // Overlap cancels only the unclassified gesture. No neighboring item has
        // been previewed; both buttons must be released before rearming.
        if (next_.down && previous_.down) {
            owner_ = 0;
            waiting_ = false;
            chord_ = true;
            return;
        }
        if (chord_) {
            if (!next_.down && !previous_.down) chord_ = false;
            return;
        }
        if (waiting_ && now - releasedAt_ > doubleMs) commitStep();

        if (owner_ != 0 && !waiting_ && ((owner_ > 0 && nextEdge && !next_.down) ||
                                                       (owner_ < 0 && previousEdge && !previous_.down))) {
            // A single and a double share their first DOWN. Keep the current item
            // still until the 50ms release-to-DOWN window resolves, not jump/undo.
            waiting_ = true;
            releasedAt_ = now;
        }
        const int down = nextEdge && next_.down ? 1 : previousEdge && previous_.down ? -1 : 0;
        if (down != 0) {
            if (waiting_ && owner_ == down && now - releasedAt_ <= doubleMs) {
                activate(down); // second DOWN selects/backs without any navigation
                return;
            }
            // An opposite button cannot complete a double. Commit that single
            // immediately, then classify the new gesture without animation waits.
            if (waiting_) commitStep();
            origin_ = index_;
            owner_ = down;
            waiting_ = false;
            pressedAt_ = now;
        }
        if (owner_ != 0 && !waiting_ && now - pressedAt_ >= holdMs &&
            (owner_ > 0 ? next_.down : previous_.down)) activate(owner_);
    }

private:
    Debounced next_, previous_;
    bool active_ = false, armed_ = false, blocked_ = false;
    bool chord_ = false, latched_ = false, waiting_ = false;
    int count_ = 0, index_ = 0, origin_ = 0, owner_ = 0;
    uint32_t enabled_ = 0, pressedAt_ = 0, releasedAt_ = 0, quietAt_ = 0;
    Event pending_;

    constexpr int neighbor(int index, int direction) const {
        for (int i = 0; i < count_; ++i) {
            index = (index + direction + count_) % count_;
            if (enabled_ & (uint32_t{1} << index)) return index;
        }
        return index_;
    }
    constexpr void publish(Action action, int direction) {
        // A target mailbox coalesces stale navigation; a slow frame cannot queue
        // 240ms animations. Every classified single contributes to the target.
        pending_ = {action, index_, direction};
    }
    constexpr void commitStep() {
        const int direction = owner_;
        index_ = neighbor(index_, direction);
        origin_ = index_;
        owner_ = 0;
        waiting_ = false;
        publish(Action::Navigate, direction);
    }
    constexpr void activate(int direction) {
        index_ = origin_;
        publish(direction > 0 ? Action::Select : Action::Back, 0);
        owner_ = 0;
        waiting_ = false;
        latched_ = true;
    }
};
} // namespace carousel_input

#endif
