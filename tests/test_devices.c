#include "purr/devices.h"
#include "purr/player.h"
#include "purr/views.h"
#include "purr_test.h"

PURR_TEST(devices_quick_tap_between_samples_is_not_lost)
{
    purr_devices d = {0};
    purr_button_set(&d.keyboard.space, true);  // frame 1: down
    purr_button_set(&d.keyboard.space, false); // frame 2: up again, before any sample
    PURR_CHECK(d.keyboard.space.pressed);
    PURR_CHECK(d.keyboard.space.down);
    PURR_CHECK(d.keyboard.space.up);

    purr_devices_consume(&d);
    PURR_CHECK(!d.keyboard.space.pressed);
    PURR_CHECK(!d.keyboard.space.down);
    PURR_CHECK(!d.keyboard.space.up);
}

// What reads a button may know it went down between two polls: a tap in one is held for a poll, and one let go and
// pressed again between two went up and down
PURR_TEST(devices_a_press_between_two_polls_is_not_lost)
{
    purr_devices d = {0};
    purr_views views = {0};
    purr_button *space = &d.keyboard.space;
    const purr_button *seen = &views.devices.keyboard.space;
    purr_button_poll(space, false, true); // Down and up since the last poll
    purr_views_begin(&views, &d);
    PURR_CHECK(space->pressed && space->down && !space->up && space->held);
    PURR_CHECK(seen->pressed && seen->down && !seen->up);
    purr_button_poll(space, false, false);
    purr_views_begin(&views, &d);
    PURR_CHECK(space->pressed && space->up && !space->held);
    PURR_CHECK(!seen->pressed && !seen->down && seen->up);

    // Held, then let go and pressed again between two polls: one press more, for a sample and for views
    purr_devices_consume(&d);
    purr_button_poll(space, true, true);
    purr_views_begin(&views, &d);
    purr_devices_consume(&d);
    purr_button_poll(space, true, false);
    purr_views_begin(&views, &d);
    PURR_CHECK(!space->down && !space->up && !seen->down && !seen->up && seen->pressed);
    purr_button_poll(space, true, true);
    purr_views_begin(&views, &d);
    PURR_CHECK(space->down && space->up && space->held && seen->down && seen->up && seen->pressed);

    // Taps in poll after poll are each one
    int taps = 0;
    for (int i = 0; i < 300; i++) {
        purr_devices_consume(&d);
        purr_button_poll(space, false, true);
        purr_views_begin(&views, &d);
        taps += space->down && seen->down;
    }
    PURR_CHECK(taps == 300);

    // The pointer follows the mouse's left button in it, and doesn't take another device's press for one
    purr_button_poll(&d.mouse.left, true, true);
    purr_pointer_poll(&d, true);
    purr_devices_consume(&d);
    purr_button_poll(&d.mouse.left, true, true);
    purr_pointer_poll(&d, true);
    purr_views_begin(&views, &d);
    PURR_CHECK(d.pointer.press.down && d.pointer.press.up && d.pointer.press.held && views.devices.pointer.press.down);
    purr_devices_consume(&d);
    purr_button_poll(&d.mouse.left, true, false);
    purr_pointer_poll(&d, true);
    PURR_CHECK(!d.pointer.press.down && !d.pointer.press.up && d.pointer.press.held);
}

// Ticks: an input has a bit of a button (purr_button_sent), and a tick hears a press where the last one's hadn't
static int ticks(purr_devices *d, const purr_button *b, bool *last, const int count)
{
    int heard = 0;
    for (int i = 0; i < count; i++) {
        const bool now = purr_button_sent(*b);
        heard += now && !*last;
        *last = now;
        purr_devices_consume(d);
    }
    return heard;
}

// A button pressed again before a tick had it up is up for one first, or its input would have one long press of two
PURR_TEST(devices_a_press_again_before_a_tick_had_it_up_is_heard)
{
    purr_devices d = {0};
    purr_button *space = &d.keyboard.space;
    bool last = false;
    purr_button_set(space, true);
    PURR_CHECK(ticks(&d, space, &last, 2) == 1 && last);
    int heard = 0;
    for (int i = 0; i < 100; i++) { // Held for all but a moment
        purr_button_set(space, false);
        purr_button_set(space, true);
        PURR_CHECK(space->pressed && space->down && space->up); // A sample of the game's own has all three, as ever
        heard += ticks(&d, space, &last, 2);
        PURR_CHECK(last && space->pressed && !space->down && !space->up);
    }
    PURR_CHECK(heard == 100);
    PURR_CHECK(ticks(&d, space, &last, 5) == 0 && last);
    purr_button_set(space, false);
    ticks(&d, space, &last, 2);
    PURR_CHECK(!last);

    // Taps, each ended before its tick: with one a tick, every other tick has one, as a bit a tick can't say more
    heard = 0;
    for (int i = 0; i < 100; i++) {
        purr_button_set(space, true);
        purr_button_set(space, false);
        heard += ticks(&d, space, &last, 1);
    }
    heard += ticks(&d, space, &last, 2);
    PURR_CHECK(heard >= 50 && !last && !space->pressed);

    // Where nothing samples, there is no tick to say it to
    purr_button_set(space, true);
    purr_button_set(space, false);
    purr_button_set(space, true);
    PURR_CHECK(space->pressed && ticks(&d, space, &last, 1) == 1);
}

PURR_TEST(devices_held_button_stays_pressed_but_goes_down_once)
{
    purr_devices d = {0};
    purr_button_set(&d.gamepad.buttonSouth, true);
    purr_devices_consume(&d);
    purr_button_set(&d.gamepad.buttonSouth, true);
    PURR_CHECK(d.gamepad.buttonSouth.pressed);
    PURR_CHECK(!d.gamepad.buttonSouth.down);
}

PURR_TEST(devices_consume_resets_mouse_motion)
{
    purr_devices d = {0};
    d.mouse.position = purr_f2(10, 20);
    d.mouse.delta = purr_f2(3, 4);
    d.mouse.scroll = purr_f2(0, 1);
    purr_devices_consume(&d);
    PURR_CHECK(d.mouse.position.x == 10.0f);
    PURR_CHECK(d.mouse.delta.x == 0.0f && d.mouse.scroll.y == 0.0f);
}

// One poll of the platform: its touch events, then the pointer.
typedef struct touch_step {
    purr_touch_phase phase;
    uint32_t source;
    float x, y;
} touch_step;

static void poll_touches(purr_devices *d, const touch_step *steps, const int count)
{
    purr_touches_poll(&d->touchscreen);
    for (int i = 0; i < count; i++) {
        purr_touch_event(&d->touchscreen, steps[i].phase, steps[i].source, purr_f2(steps[i].x, steps[i].y));
    }
    purr_pointer_poll(d, false);
}

PURR_TEST(devices_touch_moves_and_lifts)
{
    purr_devices d = {0};
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_BEGAN, 7, 10, 20}}, 1);
    const purr_touch *t = &d.touchscreen.touches.at[0];
    PURR_CHECK(t->press.pressed && t->press.down && t->press.held && !t->press.up);
    PURR_CHECK(t->id == 1 && t->position.x == 10.0f && t->startPosition.y == 20.0f);
    PURR_CHECK(d.touchscreen.primaryTouch.id == 1 && d.touchscreen.primaryTouch.press.down);
    PURR_CHECK(d.pointer.touch && d.pointer.press.down && d.pointer.position.x == 10.0f);

    purr_devices_consume(&d);
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_MOVED, 7, 15, 18}, {PURR_TOUCH_MOVED, 7, 16, 18}}, 2);
    PURR_CHECK(t->press.pressed && !t->press.down);
    PURR_CHECK(t->delta.x == 6.0f && t->delta.y == -2.0f && t->poll_delta.x == 6.0f);
    PURR_CHECK(t->startPosition.x == 10.0f && t->position.x == 16.0f);
    PURR_CHECK(d.touchscreen.primaryTouch.delta.x == 6.0f && d.pointer.delta.x == 6.0f);

    purr_devices_consume(&d);
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_ENDED, 7, 16, 18}}, 1);
    PURR_CHECK(t->press.pressed && t->press.up && !t->press.held && t->id == 1);
    PURR_CHECK(d.touchscreen.primaryTouch.press.up && d.pointer.press.up);

    // Once a sample saw it lift, its slot is free.
    purr_devices_consume(&d);
    PURR_CHECK(t->id == 0 && !t->press.pressed && d.touchscreen.primaryTouch.id == 0);
}

PURR_TEST(devices_touch_tap_between_polls_reads_as_held_for_one)
{
    purr_devices d = {0};
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_BEGAN, 3, 5, 5}, {PURR_TOUCH_ENDED, 3, 5, 5}}, 2);
    const purr_touch *t = &d.touchscreen.touches.at[0];
    PURR_CHECK(t->press.held && t->press.down && !t->press.up);
    PURR_CHECK(d.pointer.press.held);

    poll_touches(&d, NULL, 0);
    PURR_CHECK(!t->press.held && t->press.up && t->press.down);
    PURR_CHECK(!d.touchscreen.primaryTouch.press.held && d.touchscreen.primaryTouch.press.up);
    PURR_CHECK(!d.pointer.press.held && d.pointer.press.up);
}

PURR_TEST(devices_fingers_keep_their_slots)
{
    purr_devices d = {0};
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_BEGAN, 100, 1, 1}, {PURR_TOUCH_BEGAN, 200, 2, 2}}, 2);
    const purr_touches *s = &d.touchscreen.touches;
    PURR_CHECK(s->at[0].id == 1 && s->at[1].id == 2);
    PURR_CHECK(d.touchscreen.primaryTouch.id == 1);

    // The first lifts: the second keeps its slot, and isn't the primary touch.
    purr_devices_consume(&d);
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_ENDED, 100, 1, 1}, {PURR_TOUCH_MOVED, 200, 3, 2}}, 2);
    purr_devices_consume(&d);
    PURR_CHECK(s->at[0].id == 0 && s->at[1].id == 2 && s->at[1].position.x == 3.0f);
    PURR_CHECK(d.touchscreen.primaryTouch.id == 0);

    // A new finger takes the free slot, with a new id though the platform's number comes again, and it's the
    // primary touch, as none is.
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_BEGAN, 100, 9, 9}}, 1);
    PURR_CHECK(s->at[0].id == 3 && s->at[0].source == 100);
    PURR_CHECK(d.touchscreen.primaryTouch.id == 3 && d.touchscreen.primaryTouch.press.down);

    // Moves of a finger that isn't touching are left out.
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_MOVED, 555, 50, 50}, {PURR_TOUCH_ENDED, 556, 50, 50}}, 2);
    PURR_CHECK(s->at[2].id == 0);
}

PURR_TEST(devices_touches_past_the_last_slot_are_left_out)
{
    purr_devices d = {0};
    purr_touches_poll(&d.touchscreen);
    for (uint32_t i = 0; i < PURR_TOUCHES + 2; i++) {
        purr_touch_event(&d.touchscreen, PURR_TOUCH_BEGAN, i, purr_f2((float)i, 0.0f));
    }
    PURR_CHECK(d.touchscreen.touches.at[PURR_TOUCHES - 1].id == PURR_TOUCHES);
    PURR_CHECK(d.touchscreen.last_id == PURR_TOUCHES);
    PURR_CHECK(purr_touch_at(d.touchscreen.touches, PURR_TOUCHES).id == 0);
    PURR_CHECK(purr_touch_at(d.touchscreen.touches, -1).id == 0);
    PURR_CHECK(purr_touch_at(d.touchscreen.touches, 4).id == 5);
}

// A tap: a finger touches in one poll and lifts in the next.
static void tap(purr_devices *d, const uint32_t source, const float x, const float y)
{
    poll_touches(d, (touch_step[]){{PURR_TOUCH_BEGAN, source, x, y}}, 1);
    poll_touches(d, (touch_step[]){{PURR_TOUCH_ENDED, source, x, y}}, 1);
}

// A game with no input, and a program outside any match, sample nothing: a
// finger that lifted is never cleared from its slot. Fingers keep coming all
// the same, each in the slot of the one that lifted longest ago.
PURR_TEST(devices_fingers_keep_coming_where_nothing_samples)
{
    purr_devices d = {0};
    const purr_touches *s = &d.touchscreen.touches;
    for (int32_t i = 1; i <= 25; i++) {
        const purr_touch *t = &s->at[(i - 1) % PURR_TOUCHES]; // The slots in turn
        poll_touches(&d, (touch_step[]){{PURR_TOUCH_BEGAN, 7, (float)i, 5}}, 1);
        PURR_CHECK(t->id == i && t->press.held && t->press.down && !t->press.up && t->position.x == (float)i);
        PURR_CHECK(d.touchscreen.primaryTouch.id == i && d.touchscreen.primaryTouch.press.held);
        PURR_CHECK(d.pointer.touch && d.pointer.press.held && d.pointer.position.x == (float)i);
        poll_touches(&d, (touch_step[]){{PURR_TOUCH_ENDED, 7, (float)i, 5}}, 1);
        PURR_CHECK(t->id == i && !t->press.held && t->press.up && !d.pointer.press.held);
    }
    // The slots have the last ten, until a sample clears them
    for (int32_t i = 0; i < PURR_TOUCHES; i++) PURR_CHECK(s->at[i].id > 15 && s->at[i].press.pressed);
    purr_devices_consume(&d);
    for (int32_t i = 0; i < PURR_TOUCHES; i++) PURR_CHECK(s->at[i].id == 0 && s->at[i].rested == 0);
    PURR_CHECK(d.touchscreen.primaryTouch.id == 0);
}

PURR_TEST(devices_the_finger_that_lifted_longest_ago_gives_its_slot)
{
    purr_devices d = {0};
    const purr_touches *s = &d.touchscreen.touches;
    // One finger rests on the screen while nine others tap, and nothing samples: every slot is taken
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_BEGAN, 1, 0, 0}}, 1);
    for (uint32_t i = 2; i <= PURR_TOUCHES; i++) tap(&d, i, (float)i, 0);
    PURR_CHECK(s->at[0].id == 1 && s->at[0].press.held && s->at[9].id == 10 && !s->at[9].press.held);

    // It lifts as another touches, in one poll. The new finger takes the slot
    // of the tap that lifted longest ago, not of the finger that lifted just
    // now, whose lift is still there to read.
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_ENDED, 1, 0, 0}, {PURR_TOUCH_BEGAN, 11, 50, 0}}, 2);
    PURR_CHECK(s->at[0].id == 1 && !s->at[0].press.held && s->at[0].press.up);
    PURR_CHECK(s->at[1].id == 11 && s->at[1].press.held && s->at[1].press.down && s->at[1].position.x == 50.0f);
    PURR_CHECK(s->at[2].id == 3 && s->at[2].press.pressed); // The other taps are as they were
    // The primary touch lifted and touched again: an up and a down
    const purr_touch *primary = &d.touchscreen.primaryTouch;
    PURR_CHECK(primary->id == 11 && primary->press.held && primary->press.up && primary->press.down);

    // Fingers that lifted give their slots, and fingers that touch never do:
    // nine more fingers come down, and with ten on the screen, another is left out
    touch_step more[PURR_TOUCHES];
    for (uint32_t i = 0; i < PURR_TOUCHES; i++) more[i] = (touch_step){PURR_TOUCH_BEGAN, 20 + i, (float)i, 9};
    poll_touches(&d, more, PURR_TOUCHES);
    for (int32_t i = 0; i < PURR_TOUCHES; i++) PURR_CHECK(s->at[i].press.held && s->at[i].id >= 11);
    PURR_CHECK(s->at[1].id == 11 && d.touchscreen.last_id == 20 && primary->id == 11);
    for (int32_t i = 0; i < PURR_TOUCHES; i++) PURR_CHECK(s->at[i].source != 29); // The tenth of them
    // Its moves and its lift are nothing, as it never touched
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_MOVED, 29, 70, 70}, {PURR_TOUCH_ENDED, 29, 70, 70}}, 2);
    for (int32_t i = 0; i < PURR_TOUCHES; i++) PURR_CHECK(s->at[i].press.held && s->at[i].position.x != 70.0f);
}

// Finger after finger in one slot, each before a tick had the last one's lift: each is a press of the slot's, of the
// primary touch's and of the pointer's
PURR_TEST(devices_a_finger_before_a_tick_had_the_last_ones_lift_is_heard)
{
    purr_devices d = {0};
    const purr_touch *slot = &d.touchscreen.touches.at[0], *primary = &d.touchscreen.primaryTouch;
    const purr_button *const read[] = {&slot->press, &primary->press, &d.pointer.press};
    for (int k = 0; k < 3; k++) {
        d = (purr_devices){0};
        bool last = false;
        int heard = 0;
        for (int32_t i = 1; i <= 50; i++) {
            poll_touches(&d, (touch_step[]){{PURR_TOUCH_BEGAN, 7, (float)i, 5}}, 1);
            heard += ticks(&d, read[k], &last, 2);
            PURR_CHECK(last && slot->id == i && primary->id == i && slot->position.x == (float)i);
            poll_touches(&d, (touch_step[]){{PURR_TOUCH_ENDED, 7, (float)i, 5}}, 1);
            heard += ticks(&d, read[k], &last, 1);
        }
        PURR_CHECK(heard == 50);
        ticks(&d, read[k], &last, 2);
        PURR_CHECK(!last && slot->id == 0 && primary->id == 0);
    }

    // One that lifted again before the tick keeps its slot for it, and the next finger has another
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_BEGAN, 7, 1, 5}}, 1);
    purr_devices_consume(&d);
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_ENDED, 7, 1, 5}}, 1);
    purr_devices_consume(&d);
    tap(&d, 7, 2, 5);
    const int32_t id = slot->id;
    tap(&d, 7, 3, 5);
    PURR_CHECK(slot->id == id && slot->position.x == 2.0f && slot->press.pressed && !purr_button_sent(slot->press));
    PURR_CHECK(d.touchscreen.touches.at[1].id == id + 1 && purr_button_sent(d.touchscreen.touches.at[1].press));
    purr_devices_consume(&d);
    PURR_CHECK(slot->id == id && purr_button_sent(slot->press) && !slot->press.pressed && d.touchscreen.touches.at[1].id == 0);
    purr_devices_consume(&d);
    PURR_CHECK(slot->id == 0 && !slot->press.pressed);
}

// With a slot free, a tap no sample has seen keeps its own: the next sample reads it.
PURR_TEST(devices_tap_between_samples_keeps_its_slot_while_one_is_free)
{
    purr_devices d = {0};
    const purr_touches *s = &d.touchscreen.touches;
    tap(&d, 1, 5, 5);
    for (uint32_t i = 2; i <= PURR_TOUCHES; i++) poll_touches(&d, (touch_step[]){{PURR_TOUCH_BEGAN, i, (float)i, 0}}, 1);
    PURR_CHECK(s->at[0].id == 1 && s->at[0].press.pressed && s->at[0].press.down && s->at[0].press.up);
    for (int32_t i = 1; i < PURR_TOUCHES; i++) PURR_CHECK(s->at[i].id == i + 1 && s->at[i].press.held);
    purr_devices_consume(&d);
    PURR_CHECK(s->at[0].id == 0 && s->at[1].id == 2 && s->at[1].press.pressed && !s->at[1].press.down);
    // ...and now that slot is the next finger's
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_BEGAN, 40, 1, 1}}, 1);
    PURR_CHECK(s->at[0].id == 11 && s->at[0].press.down);
}

PURR_TEST(devices_pointer_follows_what_was_used_last)
{
    purr_devices d = {0};
    d.mouse.position = purr_f2(40, 50);
    purr_touches_poll(&d.touchscreen);
    purr_pointer_poll(&d, false);
    PURR_CHECK(!d.pointer.touch && d.pointer.position.x == 40.0f); // The mouse until a touch

    poll_touches(&d, (touch_step[]){{PURR_TOUCH_BEGAN, 1, 7, 8}}, 1);
    PURR_CHECK(d.pointer.touch && d.pointer.position.x == 7.0f && d.pointer.press.held);

    // The mouse moving while a finger is still down takes the pointer back.
    d.mouse.poll_delta = purr_f2(1, 0);
    d.mouse.position = purr_f2(41, 50);
    purr_touches_poll(&d.touchscreen);
    purr_pointer_poll(&d, true);
    PURR_CHECK(!d.pointer.touch && d.pointer.position.x == 41.0f && !d.pointer.press.held && d.pointer.press.up);
}

// A finger that lifted leaves the pointer where it lifted. Its slot empties
// once a sample saw it lift, and the pointer doesn't go to the corner with it.
PURR_TEST(devices_pointer_stays_where_a_finger_lifted)
{
    purr_devices d = {0};
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_BEGAN, 7, 10, 20}}, 1);
    purr_devices_consume(&d);
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_ENDED, 7, 30, 40}}, 1);
    PURR_CHECK(d.pointer.press.up && d.pointer.position.x == 30.0f && d.pointer.position.y == 40.0f);

    purr_devices_consume(&d); // The sample that saw it lift
    PURR_CHECK(d.touchscreen.primaryTouch.id == 0);
    for (int i = 0; i < 3; i++) {
        poll_touches(&d, NULL, 0);
        PURR_CHECK(d.pointer.touch && d.pointer.position.x == 30.0f && d.pointer.position.y == 40.0f);
        PURR_CHECK(d.pointer.poll_delta.x == 0.0f && d.pointer.delta.x == 0.0f && !d.pointer.press.held);
        purr_devices_consume(&d);
    }

    // The next finger takes it from there, and the mouse when it's used.
    poll_touches(&d, (touch_step[]){{PURR_TOUCH_BEGAN, 8, 50, 60}}, 1);
    PURR_CHECK(d.pointer.position.x == 50.0f && d.pointer.press.down);
    d.mouse.position = purr_f2(41, 50);
    purr_touches_poll(&d.touchscreen);
    purr_pointer_poll(&d, true);
    PURR_CHECK(!d.pointer.touch && d.pointer.position.x == 41.0f);
}

PURR_TEST(player_ids)
{
    const purr_player_id none = {0};
    PURR_CHECK(purr_player_is_null(none));
    PURR_CHECK(purr_player_index(none) == -1);
    PURR_CHECK(purr_player_index(purr_player_from_index(0)) == 0);
    PURR_CHECK(purr_player_index(purr_player_from_index(3)) == 3);
    PURR_CHECK(purr_player_index(purr_player_from_index((int32_t)PURR_PLAYERS_MOST)) == -1);
    PURR_CHECK(purr_player_is_null(purr_player_from_index(-1)));
    PURR_CHECK(purr_player_equal(purr_player_from_index(2), purr_player_from_index(2)));
}
