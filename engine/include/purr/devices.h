#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/math.h"

// Input devices, as Purr's `Devices` sees them.
//
// purrc reads the member lists below (the X-macros), so Purr and C always
// agree on the names.
//
// The platform layer (purr/platform.h) updates the devices every frame with
// purr_button_set, the mouse fields, purr_touch_event and purr_pointer_poll. Once per tick, the host builds the local
// player's input from them (purr_input_sample in generated code) and then calls
// purr_devices_consume to start the next sample window. Views read them once
// per frame, through the frame's views (purr/views.h), which work out what
// changed since the last frame.

// A button between two samples, named as in Unity. `pressed` is true if the
// button was down at any point since the last sample, so a quick tap between
// two ticks is never lost.
typedef struct purr_button {
    bool pressed; // Down at any point since the last sample
    bool down;    // Went down since the last sample
    bool up;      // Went up since the last sample
    uint8_t held : 1;    // Down right now; platform state, not visible to Purr
    uint8_t sent : 1;    // ...what the last tick's input said of it (purr_button_sent)
    uint8_t again : 1;   // ...it was let go and pressed again since: the next tick's says up
    uint8_t late : 1;    // ...and the one after it down
    uint8_t presses : 4; // ...how often it went down so far, wrapping: views tell a press between two frames by it
} purr_button;

// Keys by physical position, named after the US layout: `w` is the key in the W
// position, whatever is printed on it. WASD works on AZERTY without remapping.
#define PURR_KEYBOARD_KEYS(X)                                                                     \
    X(a) X(b) X(c) X(d) X(e) X(f) X(g) X(h) X(i) X(j) X(k) X(l) X(m)                               \
    X(n) X(o) X(p) X(q) X(r) X(s) X(t) X(u) X(v) X(w) X(x) X(y) X(z)                               \
    X(digit0) X(digit1) X(digit2) X(digit3) X(digit4)                                              \
    X(digit5) X(digit6) X(digit7) X(digit8) X(digit9)                                              \
    X(space) X(enter) X(escape) X(tab) X(backspace)                                                \
    X(insert) X(delete) X(home) X(end) X(pageUp) X(pageDown)                                       \
    X(upArrow) X(downArrow) X(leftArrow) X(rightArrow)                                             \
    X(leftShift) X(rightShift) X(leftCtrl) X(rightCtrl) X(leftAlt) X(rightAlt) X(capsLock)         \
    X(f1) X(f2) X(f3) X(f4) X(f5) X(f6) X(f7) X(f8) X(f9) X(f10) X(f11) X(f12)                     \
    X(minus) X(equals) X(leftBracket) X(rightBracket) X(backslash)                                 \
    X(semicolon) X(quote) X(comma) X(period) X(slash) X(backquote)                                 \
    X(numpad0) X(numpad1) X(numpad2) X(numpad3) X(numpad4)                                         \
    X(numpad5) X(numpad6) X(numpad7) X(numpad8) X(numpad9)                                         \
    X(numpadEnter) X(numpadPlus) X(numpadMinus) X(numpadMultiply) X(numpadDivide) X(numpadPeriod)

#define PURR_MOUSE_BUTTONS(X) X(left) X(right) X(middle) X(back) X(forward)
#define PURR_MOUSE_AXES(X) X(position) X(delta) X(scroll)

#define PURR_DPAD_BUTTONS(X) X(up) X(down) X(left) X(right)

// Face buttons by position, as in Unity: buttonSouth is A on Xbox, Cross on
// PlayStation and B on Switch.
#define PURR_GAMEPAD_BUTTONS(X)                                                                   \
    X(buttonSouth) X(buttonEast) X(buttonWest) X(buttonNorth)                                      \
    X(leftShoulder) X(rightShoulder) X(leftStickButton) X(rightStickButton)                        \
    X(start) X(select)
#define PURR_GAMEPAD_STICKS(X) X(leftStick) X(rightStick)
#define PURR_GAMEPAD_TRIGGERS(X) X(leftTrigger) X(rightTrigger)

// A touch's and the pointer's values. Positions are in this machine's window,
// which the match can't read.
#define PURR_TOUCH_AXES(X) X(position) X(delta) X(startPosition)
#define PURR_POINTER_AXES(X) X(position) X(delta)

// Fingers a touchscreen follows at once, as Unity's.
#define PURR_TOUCHES 10

#define PURR_DEVICES_MEMBER_BUTTON(name) purr_button name;
#define PURR_DEVICES_MEMBER_FLOAT2(name) purr_float2 name;
#define PURR_DEVICES_MEMBER_FLOAT(name) float name;

#ifndef PURR_TEXT_MAX
#define PURR_TEXT_MAX 32u
#endif

// Characters typed since the last poll, as Unicode code points. Unlike keys,
// they follow the keyboard layout: what's printed on the key, with Shift and
// friends applied. A poll takes as many as fit, and the platform keeps the rest
// for the next, so a long paste comes over a few. Views read them as text
// (`Devices.keyboard.text`); the input never sees them.
typedef struct purr_typed {
    uint32_t count;
    uint32_t chars[PURR_TEXT_MAX];
} purr_typed;

typedef struct purr_keyboard {
    PURR_KEYBOARD_KEYS(PURR_DEVICES_MEMBER_BUTTON)
    purr_typed text; // This frame's, for views: never in a sample or the input
} purr_keyboard;

typedef struct purr_mouse {
    // Position in window pixels from the bottom left, y up, as in Unity. Delta
    // and scroll add up since the last sample; scroll y is positive away from
    // the user. While the cursor is locked, the position stays where it was
    // and the delta is the mouse's own movement, with no screen to stop at.
    PURR_MOUSE_AXES(PURR_DEVICES_MEMBER_FLOAT2)
    PURR_MOUSE_BUTTONS(PURR_DEVICES_MEMBER_BUTTON)
    purr_float2 poll_delta;  // Platform state: this poll's movement and scroll alone, for what views read
    purr_float2 poll_scroll;
    // ...and whether the window holds the cursor (Cursor.locked): hidden, and
    // kept from leaving. It's what the system says, not what the game asked
    // (Cursor.Lock): the cursor goes back to the player at Escape, and a
    // window that loses the focus doesn't hold it.
    bool locked;
    uint8_t purr_pad[3]; // Written out: no padding the compiler adds (see below)
} purr_mouse;

typedef struct purr_dpad {
    PURR_DPAD_BUTTONS(PURR_DEVICES_MEMBER_BUTTON)
} purr_dpad;

typedef struct purr_gamepad {
    PURR_GAMEPAD_STICKS(PURR_DEVICES_MEMBER_FLOAT2)   // -1 to 1 on each axis, y positive up
    PURR_GAMEPAD_TRIGGERS(PURR_DEVICES_MEMBER_FLOAT)  // 0 to 1
    PURR_GAMEPAD_BUTTONS(PURR_DEVICES_MEMBER_BUTTON)
    purr_dpad dpad;
    bool connected;
    uint8_t purr_pad[3]; // Written out: no padding the compiler adds (see below)
} purr_gamepad;

// One finger on a touchscreen, as Unity's TouchControl. `press` went down when
// it touched (Unity's Began) and up when it lifted (Ended). A finger that
// touches and lifts between two polls reads as held for one, so no tap is lost.
typedef struct purr_touch {
    purr_button press;
    int32_t id; // Unity's touchId: the same while the finger stays down, a new one for each touch; 0 for none
    // Window pixels from the bottom left, y up, like the mouse. Delta adds up
    // since the last sample.
    PURR_TOUCH_AXES(PURR_DEVICES_MEMBER_FLOAT2)
    purr_float2 poll_delta; // Platform state: this poll's movement alone, for what views read
    uint32_t source;        // ...the platform's own number for the finger
    uint8_t began;          // ...it touched this poll
    uint8_t lifted;         // ...it lifted this poll, after touching in it: it lifts at the next
    uint8_t rested;         // ...how many polls ago it lifted, up to 255, while no sample has cleared its slot
    uint8_t purr_pad[1];
} purr_touch;

// A touchscreen's fingers: a finger keeps its slot while it touches, and once
// it lifted, until a sample saw that (purr_devices_consume), so no tap is
// lost between two samples. Where nothing samples, or more fingers come
// between two samples than there are slots, a finger that touches takes the
// slot of the one that lifted longest ago.
typedef struct purr_touches {
    purr_touch at[PURR_TOUCHES];
} purr_touches;

typedef struct purr_touchscreen {
    purr_touch primaryTouch; // The finger that touched while no other was the primary one, until it lifts
    purr_touches touches;
    bool connected; // This machine has a touchscreen
    uint8_t used;   // Platform state: the primary touch touched, moved or lifted this poll
    uint8_t purr_pad[2];
    int32_t last_id; // ...the last touch's id
} purr_touchscreen;

// The mouse or the touchscreen, whichever was used last, as Unity's Pointer:
// `press` is the mouse's left button or the primary touch.
typedef struct purr_pointer {
    PURR_POINTER_AXES(PURR_DEVICES_MEMBER_FLOAT2)
    purr_button press;
    purr_float2 poll_delta; // Platform state: this poll's movement alone, for what views read
    bool touch;             // ...it's the touchscreen
    uint8_t followed;       // ...the `presses` of the button it follows, at the last poll
    uint8_t purr_pad[2];
} purr_pointer;

typedef struct purr_devices {
    purr_keyboard keyboard;
    purr_mouse mouse;
    purr_gamepad gamepad;
    purr_touchscreen touchscreen;
    purr_pointer pointer;
} purr_devices;

#undef PURR_DEVICES_MEMBER_BUTTON
#undef PURR_DEVICES_MEMBER_FLOAT2
#undef PURR_DEVICES_MEMBER_FLOAT

// What a player's devices send is part of the match's input, which snapshots
// and state hashes compare byte by byte, so the devices have no padding the
// compiler adds, and the same size on every platform.
_Static_assert(sizeof(purr_button) == 4, "a button is four bytes");
_Static_assert(sizeof(purr_gamepad) % 4 == 0 && sizeof(purr_devices) % 4 == 0, "devices have no padding the compiler adds");
_Static_assert(sizeof(purr_touch) == 48 && sizeof(purr_touchscreen) == 48 * (1 + PURR_TOUCHES) + 8
                   && sizeof(purr_pointer) == 32,
               "touches and the pointer have no padding the compiler adds");

// Platform layer: report a button's current state. Call every frame for every
// button; presses and releases latch until the next purr_devices_consume.
static inline void purr_button_set(purr_button *b, const bool down_now)
{
    if (down_now && !b->held) {
        b->down = true;
        if (b->sent) b->again = true;
        b->presses = (uint8_t)(b->presses + 1u) & 15u;
    }
    if (!down_now && b->held) b->up = true;
    if (down_now) b->pressed = true;
    b->held = down_now;
}

// ...where what reads it knows more than its state at the poll: `went_down` where it did since the last one, let go
// again or not. It reads as held for this poll then, so a tap between two isn't lost; and one that was held at the last
// was let go in between, so it went up and down.
static inline void purr_button_poll(purr_button *b, const bool down_now, const bool went_down)
{
    if (went_down && b->held) purr_button_set(b, false);
    purr_button_set(b, down_now || went_down);
}

// What a tick's input says of a button that match code reads, a bit: the tick works out `.down` and `.up` against the last
// one's (generated code, purr_keep_devices). So one pressed again before a tick had it up is up for a tick first: the tick
// would hear one long press of the two.
static inline bool purr_button_sent(const purr_button b)
{
    return (b.pressed || b.late) && !b.again;
}

typedef enum purr_touch_phase {
    PURR_TOUCH_BEGAN,
    PURR_TOUCH_MOVED,
    PURR_TOUCH_ENDED,
    PURR_TOUCH_CANCELED, // The system took the finger away (a gesture of its own, the window lost it): it lifts where it was
} purr_touch_phase;

// Platform layer, once per poll, before its touches: lifts the fingers that
// touched and lifted in the last poll, and starts this poll's movement.
void purr_touches_poll(purr_touchscreen *s);

// Platform layer: a finger touched, moved or lifted at `position` (window
// pixels from the bottom left, y up). `source` is the platform's own number for
// the finger while it touches, which it may give the next one. A finger that
// touches takes a slot that's free, or else the slot of the finger that lifted
// longest ago, whose lift the next sample then doesn't see. It's only left
// out while every slot's finger still touches.
void purr_touch_event(purr_touchscreen *s, purr_touch_phase phase, uint32_t source, purr_float2 position);

// Platform layer, once per poll, after the mouse and the touches: the pointer
// follows the touchscreen when the primary touch was used this poll, and the
// mouse when `mouse_used` (it moved or scrolled, or a button went down or up).
void purr_pointer_poll(purr_devices *d, bool mouse_used);

// After sampling input: buttons restart from their current state, mouse
// delta and scroll reset to zero, and lifted fingers leave their slots. A
// host also calls it at the end of a frame in which nothing could sample, as
// outside a match: or the first sample that comes reads everything pressed
// since the last one, however long ago.
void purr_devices_consume(purr_devices *d);

// touches[i] in generated code: an empty touch past the last.
static inline purr_touch purr_touch_at(const purr_touches touches, const int32_t i)
{
    return i >= 0 && i < PURR_TOUCHES ? touches.at[i] : (purr_touch){0};
}
