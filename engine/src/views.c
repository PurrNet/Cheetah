#include "purr/views.h"

#include <string.h>

// A button as views see it: down or up since last frame, and both where it was let go and pressed again between the two.
static purr_button frame_button(const purr_button now, const purr_button last)
{
    const bool again = now.held && last.held && now.presses != last.presses;
    return (purr_button){.pressed = now.held, .down = (now.held && !last.held) || again, .up = (!now.held && last.held) || again,
                         .held = now.held};
}

// A touch as views see it. A finger that lifted shows its last frame with its
// id, and one that came in its slot since shows as new.
static void frame_touch(purr_touch *d, const purr_touch *now, const purr_touch *last)
{
    const bool same = now->id == last->id;
    const purr_button before = same ? last->press : (purr_button){0};
    if (now->id == 0 && last->press.held) { // It lifted, and a sample cleared its slot
        *d = *last;
        d->press = frame_button((purr_button){0}, last->press);
        d->delta = purr_f2(0.0f, 0.0f);
        return;
    }
    *d = *now;
    d->press = frame_button(now->press, before);
    d->delta = now->poll_delta;
}

void purr_views_begin(purr_views *v, const purr_devices *now)
{
    purr_devices *d = &v->devices;
    const purr_devices *last = &v->last;
    memset(d, 0, sizeof *d);
    // Most keys are up, and were
#define FRAME_KEY(name)                                      \
    if (now->keyboard.name.held || last->keyboard.name.held) \
        d->keyboard.name = frame_button(now->keyboard.name, last->keyboard.name);
#define FRAME_MOUSE(name) d->mouse.name = frame_button(now->mouse.name, last->mouse.name);
#define FRAME_PAD(name) d->gamepad.name = frame_button(now->gamepad.name, last->gamepad.name);
#define FRAME_DPAD(name) d->gamepad.dpad.name = frame_button(now->gamepad.dpad.name, last->gamepad.dpad.name);
    PURR_KEYBOARD_KEYS(FRAME_KEY)
    PURR_MOUSE_BUTTONS(FRAME_MOUSE)
    PURR_GAMEPAD_BUTTONS(FRAME_PAD)
    PURR_DPAD_BUTTONS(FRAME_DPAD)
#undef FRAME_KEY
#undef FRAME_MOUSE
#undef FRAME_PAD
#undef FRAME_DPAD
    d->keyboard.text = now->keyboard.text;
    d->mouse.position = now->mouse.position;
    d->mouse.delta = now->mouse.poll_delta;
    d->mouse.scroll = now->mouse.poll_scroll;
    d->mouse.locked = now->mouse.locked;
    d->gamepad.connected = now->gamepad.connected;
    d->gamepad.leftStick = now->gamepad.leftStick;
    d->gamepad.rightStick = now->gamepad.rightStick;
    d->gamepad.leftTrigger = now->gamepad.leftTrigger;
    d->gamepad.rightTrigger = now->gamepad.rightTrigger;
    d->touchscreen.connected = now->touchscreen.connected;
    frame_touch(&d->touchscreen.primaryTouch, &now->touchscreen.primaryTouch, &last->touchscreen.primaryTouch);
    for (int i = 0; i < PURR_TOUCHES; i++) {
        frame_touch(&d->touchscreen.touches.at[i], &now->touchscreen.touches.at[i], &last->touchscreen.touches.at[i]);
    }
    d->pointer.position = now->pointer.position;
    d->pointer.delta = now->pointer.poll_delta;
    d->pointer.press = frame_button(now->pointer.press, last->pointer.press);
    d->pointer.touch = now->pointer.touch;
    v->last = *now;
}
