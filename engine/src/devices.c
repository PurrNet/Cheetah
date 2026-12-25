#include "purr/devices.h"

#include <stdint.h>

static void consume_button(purr_button *b)
{
    if (!b->pressed && !b->sent && !b->late) return; // Most: up, and were in the last sample too
    b->sent = purr_button_sent(*b);
    b->late = b->again;
    b->pressed = b->held;
    b->down = false;
    b->up = false;
    b->again = false;
}

// An empty slot, whose next finger's press is told from the last one's as a button's is
static purr_touch no_touch(const purr_touch *last)
{
    return (purr_touch){.press = {.sent = last->press.sent}};
}

// A lifted finger leaves its slot once a sample saw it lift, and once a tick's input had its press.
static void consume_touch(purr_touch *t)
{
    consume_button(&t->press);
    t->delta = purr_f2(0.0f, 0.0f);
    if (!t->press.held && !t->press.late) *t = no_touch(t);
}

void purr_devices_consume(purr_devices *d)
{
#define CONSUME_KEY(name) consume_button(&d->keyboard.name);
#define CONSUME_MOUSE(name) consume_button(&d->mouse.name);
#define CONSUME_GAMEPAD(name) consume_button(&d->gamepad.name);
#define CONSUME_DPAD(name) consume_button(&d->gamepad.dpad.name);
    PURR_KEYBOARD_KEYS(CONSUME_KEY)
    PURR_MOUSE_BUTTONS(CONSUME_MOUSE)
    PURR_GAMEPAD_BUTTONS(CONSUME_GAMEPAD)
    PURR_DPAD_BUTTONS(CONSUME_DPAD)
#undef CONSUME_KEY
#undef CONSUME_MOUSE
#undef CONSUME_GAMEPAD
#undef CONSUME_DPAD

    d->mouse.delta = purr_f2(0.0f, 0.0f);
    d->mouse.scroll = purr_f2(0.0f, 0.0f);

    consume_touch(&d->touchscreen.primaryTouch);
    for (int i = 0; i < PURR_TOUCHES; i++) consume_touch(&d->touchscreen.touches.at[i]);
    consume_button(&d->pointer.press);
    d->pointer.delta = purr_f2(0.0f, 0.0f);
}

// ---------------------------------------------------------------------------
// Touches

// The primary touch is a copy of its finger's slot, with a press of its own:
// one finger lifting and the next touching in one sample is an up and a down.
static void follow(purr_touchscreen *s, const purr_touch *slot)
{
    if (slot->id == 0 || s->primaryTouch.id != slot->id) return;
    const purr_button press = s->primaryTouch.press;
    s->primaryTouch = *slot;
    s->primaryTouch.press = press;
    purr_button_set(&s->primaryTouch.press, slot->press.held);
    s->used = 1;
}

void purr_touches_poll(purr_touchscreen *s)
{
    s->used = 0;
    purr_touch *primary = &s->primaryTouch;
    primary->poll_delta = purr_f2(0.0f, 0.0f);
    primary->began = primary->lifted = 0;
    for (int i = 0; i < PURR_TOUCHES; i++) {
        purr_touch *t = &s->touches.at[i];
        t->poll_delta = purr_f2(0.0f, 0.0f);
        t->began = 0;
        // A finger that lifted a poll ago or more, in a slot no sample cleared
        if (t->id != 0 && !t->press.held && t->rested < UINT8_MAX) t->rested++;
        if (t->lifted) {
            t->lifted = 0;
            purr_button_set(&t->press, false);
            follow(s, t);
        }
    }
}

// The slot of the finger the platform calls `source`, while it touches.
static purr_touch *finger(purr_touchscreen *s, const uint32_t source)
{
    for (int i = 0; i < PURR_TOUCHES; i++) {
        purr_touch *t = &s->touches.at[i];
        if (t->press.held && !t->lifted && t->source == source) return t;
    }
    return NULL;
}

// A slot for a finger that touches: one no finger has, and no sample has yet
// to see lift. Without one, it's the slot of the finger that lifted longest
// ago (the older touch of two that lifted as long ago), whose lift the next
// sample then never sees: that's where nothing samples, as in a game with no
// input or outside a match, and where more fingers came between two samples
// than there are slots. NULL only while every slot's finger still touches.
static purr_touch *free_slot(purr_touchscreen *s)
{
    purr_touch *rested = NULL;
    for (int i = 0; i < PURR_TOUCHES; i++) {
        purr_touch *t = &s->touches.at[i];
        if (t->press.held) continue;
        if (!t->press.pressed && !t->press.late) return t;
        if (!rested || t->rested > rested->rested || (t->rested == rested->rested && t->id < rested->id)) rested = t;
    }
    return rested;
}

static void move_to(purr_touch *t, const purr_float2 position)
{
    const purr_float2 by = purr_f2(position.x - t->position.x, position.y - t->position.y);
    t->delta = purr_f2(t->delta.x + by.x, t->delta.y + by.y);
    t->poll_delta = purr_f2(t->poll_delta.x + by.x, t->poll_delta.y + by.y);
    t->position = position;
}

void purr_touch_event(purr_touchscreen *s, const purr_touch_phase phase, const uint32_t source, const purr_float2 position)
{
    purr_touch *t = finger(s, source);
    if (phase == PURR_TOUCH_BEGAN && !t) {
        t = free_slot(s);
        if (!t) return;
        *t = no_touch(t);
        t->source = source;
        s->last_id = s->last_id == INT32_MAX ? 1 : s->last_id + 1;
        t->id = s->last_id;
        t->position = t->startPosition = position;
        t->began = 1;
        purr_button_set(&t->press, true);
        if (!s->primaryTouch.press.held) { // It's the primary touch from now on
            const purr_button press = s->primaryTouch.press;
            s->primaryTouch = *t;
            s->primaryTouch.press = press;
            purr_button_set(&s->primaryTouch.press, true);
            s->used = 1;
        }
        return;
    }
    if (!t) return;
    if (phase != PURR_TOUCH_CANCELED) move_to(t, position);
    // A finger that touched this poll lifts at the next, so it reads as held
    // for one: a tap between two frames isn't lost.
    if (phase == PURR_TOUCH_ENDED || phase == PURR_TOUCH_CANCELED) {
        if (t->began) t->lifted = 1;
        else purr_button_set(&t->press, false);
    }
    follow(s, t);
}

// ---------------------------------------------------------------------------
// The pointer

void purr_pointer_poll(purr_devices *d, const bool mouse_used)
{
    purr_pointer *p = &d->pointer;
    const purr_touch *primary = &d->touchscreen.primaryTouch;
    const bool touched = p->touch;
    if (d->touchscreen.used) p->touch = true;
    else if (mouse_used) p->touch = false;
    // A finger that lifted leaves the pointer where it lifted: the primary
    // touch is empty once a sample saw the lift, and that's no place.
    const bool lifted = p->touch && primary->id == 0;
    const purr_float2 position = lifted ? p->position : p->touch ? primary->position : d->mouse.position;
    const purr_float2 moved = p->touch ? primary->poll_delta : d->mouse.poll_delta;
    p->position = position;
    p->poll_delta = moved;
    p->delta = purr_f2(p->delta.x + moved.x, p->delta.y + moved.y);
    // Let go and pressed again within the poll, it is that too: another press of what the pointer already was
    const purr_button *press = p->touch ? &primary->press : &d->mouse.left;
    purr_button_poll(&p->press, press->held, press->held && touched == p->touch && press->presses != p->followed);
    p->followed = press->presses;
}
