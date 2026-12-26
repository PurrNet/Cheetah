#include <math.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The Main scene is slot 0, and its Setup spawns these in order.
static purr_entity FIRST;  // Owned by player 0
static purr_entity SECOND; // Owned by player 1
static purr_entity SERVER; // No owner

PURR_TEST(devices_input_sends_what_systems_read)
{
    purr_devices d = {0};
    purr_button_set(&d.keyboard.space, true);
    purr_button_set(&d.keyboard.a, true); // Nothing reads it
    d.gamepad.leftStick = purr_f2(0.5f, -0.25f);
    d.gamepad.rightStick = purr_f2(1.0f, 1.0f); // Nothing reads it
    d.gamepad.connected = true;
    d.mouse.position = purr_f2(100.0f, 200.0f);

    const purr_input in = purr_input_sample(&d, NULL);
    PURR_CHECK(in.purr_dev.keyboard.space.pressed);
    PURR_CHECK(!in.purr_dev.keyboard.space.down); // The tick works it out
    PURR_CHECK(!in.purr_dev.keyboard.space.held); // The platform's own
    PURR_CHECK(in.purr_dev.gamepad.leftStick.x == 0.5f && in.purr_dev.gamepad.leftStick.y == -0.25f);
    PURR_CHECK(in.purr_dev.gamepad.connected);
    PURR_CHECK(!in.purr_dev.keyboard.a.pressed);
    PURR_CHECK(in.purr_dev.gamepad.rightStick.x == 0.0f);
    PURR_CHECK(in.purr_dev.mouse.position.x == 0.0f);

    // The input is the devices: no padding the compiler adds.
    PURR_CHECK(sizeof(purr_input) == sizeof(purr_devices));
}

PURR_TEST(devices_are_repaired)
{
    purr_devices d = {0};
    d.gamepad.leftStick = purr_f2(5.0f, NAN);
    d.gamepad.rightTrigger = -3.0f;
    purr_input in = purr_input_sample(&d, NULL);
    PURR_CHECK(in.purr_dev.gamepad.leftStick.x == 1.0f && in.purr_dev.gamepad.leftStick.y == 0.0f);
    PURR_CHECK(in.purr_dev.gamepad.rightTrigger == 0.0f);

    // From another machine: anything could be in it.
    in.purr_dev.keyboard.a.pressed = true;
    in.purr_dev.keyboard.space.held = true;
    in.purr_dev.mouse.position = purr_f2(3.0f, 4.0f);
    in.purr_dev.keyboard.text.count = 5;
    in.purr_dev.gamepad.leftStick = purr_f2(INFINITY, -2.0f);
    in.purr_dev.gamepad.rightTrigger = NAN;
    purr_world_init(&world, 1.0f);
    FIRST = purr_entity_in_slot(&world.entities, 1);
    SECOND = purr_entity_in_slot(&world.entities, 2);
    SERVER = purr_entity_in_slot(&world.entities, 3);
    purr_world_set_input(&world, purr_player_from_index(0), in);
    const purr_devices *got = &world.inputs[0].purr_dev;
    PURR_CHECK(got->gamepad.leftStick.x == 1.0f && got->gamepad.leftStick.y == -1.0f);
    PURR_CHECK(got->gamepad.rightTrigger == 0.0f);
    PURR_CHECK(!got->keyboard.a.pressed && !got->keyboard.space.held);
    PURR_CHECK(got->mouse.position.x == 0.0f && got->keyboard.text.count == 0);
}

PURR_TEST(devices_are_the_owners)
{
    purr_world_init(&world, 1.0f);
    FIRST = purr_entity_in_slot(&world.entities, 1);
    SECOND = purr_entity_in_slot(&world.entities, 2);
    SERVER = purr_entity_in_slot(&world.entities, 3);
    purr_devices first = {0};
    first.gamepad.leftStick = purr_f2(1.0f, 0.0f);
    first.gamepad.connected = true;
    purr_button_set(&first.keyboard.space, true);
    purr_world_set_input(&world, purr_player_from_index(0), purr_input_sample(&first, NULL));
    purr_devices server = {0};
    server.gamepad.rightTrigger = 0.5f;
    purr_world_set_server_input(&world, purr_input_sample(&server, NULL));
    purr_world_tick(&world);

    const Walker a = purr_get_Walker(&world, FIRST);
    const Walker b = purr_get_Walker(&world, SECOND);
    const Walker s = purr_get_Walker(&world, SERVER);
    PURR_REQUIRE(purr_has_Walker(&world, FIRST) && purr_has_Walker(&world, SECOND) && purr_has_Walker(&world, SERVER));
    PURR_CHECK(a.position.x == 1.0f && a.jumps == 1 && a.connected && a.throttle == 0.0f);
    PURR_CHECK(b.position.x == 0.0f && b.jumps == 0 && !b.connected);
    PURR_CHECK(s.throttle == 0.5f && s.jumps == 0);
}

PURR_TEST(devices_views_receive_this_machines_frame)
{
    purr_world_init(&world, 1.0f);
    FIRST = purr_entity_in_slot(&world.entities, 1);
    SECOND = purr_entity_in_slot(&world.entities, 2);
    SERVER = purr_entity_in_slot(&world.entities, 3);
    purr_world_tick(&world);
    // Every owner's networked input remains empty. The view sees the local
    // frame for all three entities, including the server's unowned one.
    purr_local local = {0};
    purr_local_init(&local);
    purr_views views = {0};
    purr_devices frame = {0};
    purr_button_set(&frame.keyboard.space, true);
    frame.pointer.position = purr_f2(23.0f, 41.0f);
    purr_views_begin(&views, &frame);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.entities == 3);
    PURR_CHECK(local.Seen.held);
    PURR_CHECK(local.Seen.pointer.x == 23.0f && local.Seen.pointer.y == 41.0f);
    PURR_CHECK(!local.Seen.finger);
    // A finger lands: the view knows the pointer is a finger, which is what a HUD shows touch controls by
    purr_touches_poll(&frame.touchscreen);
    purr_touch_event(&frame.touchscreen, PURR_TOUCH_BEGAN, 1, purr_f2(40.0f, 560.0f));
    purr_pointer_poll(&frame, false);
    for (int i = 0; i < 2; i++) {
        purr_views_begin(&views, &frame);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    }
    PURR_CHECK(local.Seen.finger && views.devices.pointer.press.pressed);
    // The mouse moves: it's the pointer again
    purr_touches_poll(&frame.touchscreen);
    purr_touch_event(&frame.touchscreen, PURR_TOUCH_ENDED, 1, purr_f2(40.0f, 560.0f));
    purr_pointer_poll(&frame, false);
    purr_touches_poll(&frame.touchscreen);
    purr_pointer_poll(&frame, true);
    purr_views_begin(&views, &frame);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(!local.Seen.finger);
    purr_local_free(&local);
}

PURR_TEST(devices_touches_send_what_systems_read)
{
    purr_devices d = {0};
    purr_touches_poll(&d.touchscreen);
    purr_touch_event(&d.touchscreen, PURR_TOUCH_BEGAN, 40, purr_f2(10.0f, 20.0f));
    purr_touch_event(&d.touchscreen, PURR_TOUCH_BEGAN, 41, purr_f2(50.0f, 50.0f));
    purr_touch_event(&d.touchscreen, PURR_TOUCH_MOVED, 40, purr_f2(13.0f, 24.0f));
    purr_touch_event(&d.touchscreen, PURR_TOUCH_MOVED, 41, purr_f2(60.0f, 50.0f));

    const purr_input in = purr_input_sample(&d, NULL);
    const purr_touchscreen *s = &in.purr_dev.touchscreen;
    PURR_CHECK(s->primaryTouch.press.pressed && s->touches.at[0].press.pressed && s->touches.at[1].press.pressed);
    PURR_CHECK(s->touches.at[0].delta.x == 3.0f && s->touches.at[0].delta.y == 4.0f);
    PURR_CHECK(s->touches.at[1].delta.x == 0.0f); // Only the first slot's movement is read
    PURR_CHECK(s->touches.at[0].position.x == 0.0f && s->touches.at[0].startPosition.x == 0.0f); // The window's
    PURR_CHECK(s->primaryTouch.position.x == 0.0f && s->touches.at[0].id == 0); // Not read
    PURR_CHECK(!s->touches.at[0].press.held && s->touches.at[0].source == 0); // The platform's own

    purr_world_init(&world, 1.0f);
    FIRST = purr_entity_in_slot(&world.entities, 1);
    SECOND = purr_entity_in_slot(&world.entities, 2);
    SERVER = purr_entity_in_slot(&world.entities, 3);
    purr_world_set_input(&world, purr_player_from_index(0), in);
    purr_world_tick(&world);
    const Walker a = purr_get_Walker(&world, FIRST);
    PURR_CHECK(a.taps == 1 && a.swipe.x == 3.0f && a.swipe.y == 4.0f && a.fingers == 2 && a.slots == PURR_TOUCHES);
    purr_world_tick(&world); // Repeated: the finger doesn't tap again
    PURR_CHECK(purr_get_Walker(&world, FIRST).taps == 1);
}

// A button went down against last tick's input, so an input that repeats,
// as a guess for a missing one does, doesn't press it again.
PURR_TEST(devices_buttons_go_down_once)
{
    purr_world_init(&world, 1.0f);
    FIRST = purr_entity_in_slot(&world.entities, 1);
    SECOND = purr_entity_in_slot(&world.entities, 2);
    SERVER = purr_entity_in_slot(&world.entities, 3);
    purr_devices d = {0};
    purr_button_set(&d.keyboard.space, true);
    purr_world_set_input(&world, purr_player_from_index(0), purr_input_sample(&d, NULL));
    purr_world_tick(&world);
    purr_world_tick(&world); // Not set again: it repeats
    PURR_CHECK(purr_get_Walker(&world, FIRST).jumps == 1);

    // As a host does: sample, then start the next window.
    purr_devices_consume(&d);
    purr_button_set(&d.keyboard.space, false);
    purr_devices_consume(&d);
    purr_world_set_input(&world, purr_player_from_index(0), purr_input_sample(&d, NULL));
    purr_devices_consume(&d);
    purr_world_tick(&world);
    purr_button_set(&d.keyboard.space, true);
    purr_world_set_input(&world, purr_player_from_index(0), purr_input_sample(&d, NULL));
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Walker(&world, FIRST).jumps == 2);
}
