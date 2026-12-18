#include "WirelessTagButton.h"

#include <cassert>
#include <cstdint>
#include <initializer_list>

void testButtonEvents()
{
    // Both edges must settle for 20 ms. A second instance stays independent.
    WirelessTagButton button, other;
    button.poll(true, 0);
    button.poll(false, 8);
    button.poll(true, 12);
    assert(!button.poll(true, 31).pressed);
    auto event = button.poll(true, 32);
    assert(event.pressed && event.justPressed && !event.justReleased);
    assert(!other.poll(false, 32).pressed);
    assert(!button.poll(true, 33).justPressed);
    button.poll(false, 40);
    button.poll(true, 45);
    button.poll(false, 50);
    assert(button.poll(false, 69).pressed);
    event = button.poll(false, 70);
    assert(!event.pressed && event.justReleased && !event.justPressed);
    assert(!button.poll(false, 71).justReleased);
    assert(button.poll(false, 349).clicks == 0);
    assert(other.poll(false, 350).clicks == 0);
    assert(button.poll(false, 350).clicks == 1);
    assert(button.poll(false, 351).clicks == 0);

    // The raw press time determines whether a click belongs to the group.
    for (uint32_t gap : {299u, 300u}) {
        WirelessTagButton sequence;
        sequence.poll(true, 0);
        sequence.poll(true, 20);
        sequence.poll(false, 50);
        sequence.poll(false, 70);
        const auto start = sequence.poll(true, 50 + gap);
        const auto settled = sequence.poll(true, 70 + gap);
        assert(start.clicks + settled.clicks == (gap == 300 ? 1 : 0));
        sequence.poll(false, 400);
        sequence.poll(false, 420);
        assert(sequence.poll(false, 700).clicks == (gap == 300 ? 1 : 2));
    }

    // A long press fires once, even when held, and never creates a click.
    WirelessTagButton held;
    held.poll(true, 100);
    held.poll(true, 120);
    assert(!held.poll(true, 1099).longPress);
    assert(held.poll(true, 1100).longPress);
    assert(!held.poll(true, 2100).longPress);
    held.poll(false, 2200);
    assert(held.poll(false, 2220).justReleased);
    assert(held.poll(false, 2500).clicks == 0);

    // Release debounce must not turn a 999 ms press into a long press.
    WirelessTagButton shortHold;
    shortHold.poll(true, 0);
    shortHold.poll(true, 20);
    shortHold.poll(false, 999);
    assert(!shortHold.poll(false, 1019).longPress);
    assert(shortHold.poll(false, 1299).clicks == 1);

    // Completing a hold flushes a preceding short click exactly once.
    WirelessTagButton mixed;
    mixed.poll(true, 0);
    mixed.poll(true, 20);
    mixed.poll(false, 40);
    mixed.poll(false, 60);
    mixed.poll(true, 100);
    mixed.poll(true, 120);
    event = mixed.poll(true, 1100);
    assert(event.longPress && event.clicks == 1 && event.pressed);
    mixed.poll(false, 1110);
    assert(mixed.poll(false, 1130).justReleased);
    assert(mixed.poll(false, 1410).clicks == 0);

    // A very long group saturates instead of wrapping to zero.
    WirelessTagButton burst;
    for (uint32_t t = 0; t < 25600; t += 100) {
        burst.poll(true, t);
        burst.poll(true, t + 20);
        burst.poll(false, t + 50);
        burst.poll(false, t + 70);
    }
    assert(burst.poll(false, 25850).clicks == 255);

    // millis() wraps ten milliseconds after the initial sample.
    WirelessTagButton wrapping;
    wrapping.poll(true, UINT32_MAX - 9);
    assert(!wrapping.poll(true, 9).pressed);
    assert(wrapping.poll(true, 10).justPressed);
    assert(!wrapping.poll(true, 989).longPress);
    assert(wrapping.poll(true, 990).longPress);

    WirelessTagButton pending;
    pending.poll(true, UINT32_MAX - 149);
    pending.poll(true, UINT32_MAX - 129);
    pending.poll(false, UINT32_MAX - 99);
    assert(pending.poll(false, UINT32_MAX - 79).clicks == 0);
    assert(pending.poll(false, 199).clicks == 0);
    assert(pending.poll(false, 200).clicks == 1);
}
