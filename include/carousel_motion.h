#ifndef BRUCE_CAROUSEL_MOTION_H
#define BRUCE_CAROUSEL_MOTION_H

#include <stdint.h>

namespace carousel_motion {
constexpr uint32_t durationMs = 240;
constexpr int firstMotionProgress = 16;

constexpr bool due(uint32_t now, uint32_t deadline) {
    return static_cast<int32_t>(now - deadline) >= 0;
}

// Input wins over an overdue frame. Never repay missed holds with a decode burst.
constexpr bool frameReady(uint32_t now, uint32_t deadline, bool inputPending) {
    return !inputPending && due(now, deadline);
}

constexpr int frameDelay(int delay) { return delay < 10 ? 10 : delay > 1000 ? 1000 : delay; }

constexpr uint32_t nextFrameAt(uint32_t frameStartedAt, int delay) {
    // Standalone GIFs may intentionally hold longer than the menu's 1s clamp.
    return frameStartedAt + static_cast<uint32_t>(delay < 10 ? 10 : delay);
}

constexpr bool cardLayout(int width, int height, bool hasBackground) {
    return width == 240 && height == 105 && hasBackground;
}

// Keep the theme's pixel dimensions on wider displays; never upscale GIF assets.
constexpr bool viewportFits(int panelWidth, int panelHeight, int width, int height) {
    return width > 0 && height > 0 && width <= panelWidth && height <= panelHeight - 27;
}
constexpr int viewportLeft(int panelWidth, int width) { return (panelWidth - width) / 2; }

constexpr int progress(uint32_t elapsed) {
    if (elapsed >= durationMs) return 1024;
    const uint32_t t = elapsed * 1024 / durationMs;
    return (t * t * (3072 - 2 * t)) / (1024 * 1024);
}

constexpr int offset(int width, uint32_t elapsed) {
    if (width <= 0) return 0;
    return (width * progress(elapsed) + 512) / 1024;
}

constexpr int lerp(int from, int to, int amount) {
    const int value = from * (1024 - amount) + to * amount;
    return (value + (value < 0 ? -512 : 512)) / 1024;
}

struct Rect {
    int x, y, width, height;
};

// Opt-in BlueMatrix layout: the adjacent slot is 87px away, not a screen away.
constexpr Rect card(int slot) {
    return slot == 0 ? Rect{77, 3, 87, 90} : Rect{92 + slot * 87, 17, 57, 68};
}

constexpr Rect move(Rect from, Rect to, int amount) {
    return {lerp(from.x, to.x, amount), lerp(from.y, to.y, amount),
            lerp(from.width, to.width, amount), lerp(from.height, to.height, amount)};
}

constexpr bool visible(int slot) { return slot >= -1 && slot <= 1; }

constexpr bool contains(Rect rect, int x, int y) {
    return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
}

// The caption below the cards belongs to the menu; rain elsewhere keeps its own clock.
constexpr bool settledCardPixel(int x, int y) {
    return y >= 93 || contains(card(-1), x, y) || contains(card(0), x, y) || contains(card(1), x, y);
}

constexpr int sourceIndex(Rect source, Rect destination, int x, int y, int stride) {
    return (source.y + (y - destination.y) * source.height / destination.height) * stride +
           source.x + (x - destination.x) * source.width / destination.width;
}

constexpr uint16_t swapBytes(uint16_t value) { return (value << 8) | (value >> 8); }

// GIF palettes contain byte-reversed RGB565; interpolate actual color channels.
constexpr uint16_t blend(uint16_t from, uint16_t to, int amount) {
    const uint16_t a = swapBytes(from), b = swapBytes(to);
    return swapBytes((lerp((a >> 11) & 31, (b >> 11) & 31, amount) << 11) |
                     (lerp((a >> 5) & 63, (b >> 5) & 63, amount) << 5) |
                     lerp(a & 31, b & 31, amount));
}

constexpr void renderCards(uint16_t *output, const uint16_t *outgoing, const uint16_t *incoming,
                           const uint16_t *background, int direction, int amount, bool continuousBackground = false) {
    constexpr int width = 240, height = 105;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const int i = y * width + x;
            const bool endpoint = amount <= 0 || amount >= 1024;
            if (continuousBackground && y < 93 && (!endpoint || !settledCardPixel(x, y))) {
                output[i] = background[i];
                continue;
            }
            output[i] = amount <= 0 ? outgoing[i] : amount >= 1024 ? incoming[i] :
                        y >= 3 && y <= 92 ? background[i] : blend(outgoing[i], incoming[i], amount);
        }
    }
    if (amount <= 0 || amount >= 1024) return;
    const int firstSlot = direction > 0 ? -1 : -2;
    for (int slot = firstSlot; slot < firstSlot + 4; ++slot) {
        const int destinationSlot = slot - direction;
        const Rect from = card(slot), to = card(destinationSlot);
        const Rect destination = move(from, to, amount);
        for (int y = destination.y; y < destination.y + destination.height && y < height; ++y) {
            for (int x = destination.x; x < destination.x + destination.width && x < width; ++x) {
                if (x < 0 || y < 0) continue;
                const uint16_t a = visible(slot) ? outgoing[sourceIndex(from, destination, x, y, width)] :
                                                   incoming[sourceIndex(to, destination, x, y, width)];
                const uint16_t b = visible(destinationSlot) ? incoming[sourceIndex(to, destination, x, y, width)] : a;
                output[y * width + x] = blend(a, b, amount);
            }
        }
    }
}

struct Sample {
    bool incoming;
    int x;
};

constexpr Sample sample(int x, int width, int offset, int direction) {
    if (direction > 0) {
        const int seam = width - offset;
        return x < seam ? Sample{false, x + offset} : Sample{true, x - seam};
    }
    return x < offset ? Sample{true, width - offset + x} : Sample{false, x - offset};
}
} // namespace carousel_motion

#endif
