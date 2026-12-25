// The project's own Input Manager, for a game written in C# (compiler/csharp/tests/identity-axes, whose lowered Purr
// this is, with the folder's ProjectSettings/InputManager.asset). A name the C# reads (`Input.GetAxisRaw("Strafe")`,
// `Input.GetButtonDown("Sprint")`) is read from every entry the project's file gives it, by its buttons, its axis, its
// dead zone, its sensitivity and whether it is inverted, as Unity reads them together; in a Unity project the build
// writes the same functions from the project's file. Every number below is worked out by hand from the file.
//
// Each player who joins gets a Racer they own, which reads that player's devices every tick:
//   steer    "Horizontal": the project's keys, L up and J down, and no stick (the project took the default's away)
//   strafe   "Strafe": E up and Q down, or the right stick's X past 0.25, twice as far: whichever is further from 0
//   throttle "Throttle": the triggers' axis (the left one up, the right one down) past 0.1, inverted
//   pitch    "Pitch": the right stick's Y past 0.19, down as Unity's joystick axes are
//   dpad     "Dpad X": the d-pad, right up and left down
//   look     "Mouse X": the mouse's movement across, at half
//   brake    "Brake": X, inverted
//   sprints  "Sprint" going down (left Shift, or the left stick pressed in), and sprinting held
//   jumps    "Jump" going up (Space, or the pad's north button)
//   shots    "Fire1" held (left Ctrl, the mouse's left button, or the pad's south button)

#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity RACER[2];

static const purr_devices NONE;

static void find(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Racer(&world, e) && purr_has_Owner(&world, e)) {
            const uint32_t owner = (uint32_t)purr_player_index(purr_get_Owner(&world, e).player);
            if (owner < 2u) RACER[owner] = e;
        }
    }
}

// Both players join in the first tick, and their racers are made in it
static void start(void)
{
    memset(RACER, 0, sizeof RACER);
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_player_joined(&world, purr_player_from_index(0));
    purr_world_player_joined(&world, purr_player_from_index(1));
    purr_world_tick(&world);
    find();
}

// A tick in which each player's devices are as given
static void tick(const purr_devices *first, const purr_devices *second)
{
    purr_world_set_input(&world, purr_player_from_index(0), purr_input_sample(first ? first : &NONE, NULL));
    purr_world_set_input(&world, purr_player_from_index(1), purr_input_sample(second ? second : &NONE, NULL));
    purr_world_set_server_input(&world, purr_input_sample(&NONE, NULL));
    purr_world_tick(&world);
}

static void hold(purr_button *b)
{
    purr_button_set(b, true);
}

static Racer racer(const int i)
{
    return purr_get_Racer(&world, RACER[i]);
}

// Each name as the project's file says, both players at once, each from their own devices
PURR_TEST(identity_axes_run_each_name_is_the_projects)
{
    start();
    PURR_REQUIRE(purr_has_Racer(&world, RACER[0]) && purr_has_Racer(&world, RACER[1]));
    purr_devices first = {0}, second = {0};
    hold(&first.keyboard.l);
    hold(&first.keyboard.e);
    hold(&first.keyboard.x);
    hold(&first.keyboard.leftShift);
    hold(&first.keyboard.space);
    hold(&first.mouse.left);
    first.mouse.delta = purr_f2(4.0f, 6.0f);
    first.gamepad.connected = true;
    first.gamepad.rightStick = purr_f2(0.75f, -0.5f); // Strafe's 1.5 is further than E's 1; Pitch is 0.5
    first.gamepad.leftTrigger = 0.25f;
    first.gamepad.rightTrigger = 0.75f; // The axis is -0.5, inverted
    hold(&first.gamepad.dpad.right);
    hold(&second.keyboard.j);
    hold(&second.keyboard.q);
    hold(&second.keyboard.a); // Unity's default key for Horizontal, which the project changed
    second.gamepad.connected = true;
    second.gamepad.rightStick = purr_f2(0.2f, 0.125f); // Inside both dead zones: Q's -1 stands
    second.gamepad.leftStick = purr_f2(1.0f, 1.0f);    // Unity's default stick for Horizontal, which the project took away
    hold(&second.gamepad.dpad.left);
    tick(&first, &second);
    Racer a = racer(0);
    const Racer b = racer(1);
    PURR_CHECK(a.steer == 1.0f && a.strafe == 1.5f && a.throttle == 0.5f && a.pitch == 0.5f);
    PURR_CHECK(a.dpad == 1.0f && a.look == 2.0f && a.brake == -1.0f);
    PURR_CHECK(a.sprints == 1 && a.sprinting == 1 && a.jumps == 0 && a.shots == 1);
    PURR_CHECK(b.steer == -1.0f && b.strafe == -1.0f && b.throttle == 0.0f && b.pitch == 0.0f);
    PURR_CHECK(b.dpad == -1.0f && b.look == 0.0f && b.brake == 0.0f);
    PURR_CHECK(b.sprints == 0 && b.sprinting == 0 && b.jumps == 0 && b.shots == 0);

    // Space let go: a jump. The pad's left stick pressed in as Shift is let go: the name goes down again, by the
    // project's second button for it. The pad's south button is Fire1's second entry
    purr_devices first2 = {0};
    first2.gamepad.connected = true;
    hold(&first2.gamepad.leftStickButton);
    hold(&first2.gamepad.buttonNorth);
    hold(&first2.gamepad.buttonSouth);
    tick(&first2, NULL);
    a = racer(0);
    PURR_CHECK(a.sprints == 2 && a.sprinting == 2 && a.jumps == 1 && a.shots == 2);
    PURR_CHECK(a.steer == 0.0f && a.strafe == 0.0f && a.throttle == 0.0f && a.look == 0.0f && a.brake == 0.0f);

    // The pad's north button let go: Jump's second entry goes up
    tick(NULL, NULL);
    a = racer(0);
    PURR_CHECK(a.sprints == 2 && a.sprinting == 2 && a.jumps == 2 && a.shots == 2);
    purr_world_free(&world);
}

// A dead zone is the axis's own, the value Unity's raw read gives past it; an axis inverted is turned over
PURR_TEST(identity_axes_run_dead_zones_and_inverted_axes)
{
    start();
    purr_devices first = {0};
    first.gamepad.connected = true;
    first.gamepad.rightStick = purr_f2(0.25f, -1.0f); // At Strafe's dead zone, not past it; Pitch is 1
    first.gamepad.leftTrigger = 0.75f;                // The triggers' axis is 0.75, inverted
    tick(&first, NULL);
    Racer a = racer(0);
    PURR_CHECK(a.strafe == 0.0f && a.pitch == 1.0f && a.throttle == -0.75f);

    first.gamepad.rightStick = purr_f2(-0.5f, 0.0f); // Past it: twice as far
    first.gamepad.leftTrigger = 0.5f;
    first.gamepad.rightTrigger = 0.5f; // Both triggers: the axis is 0
    hold(&first.keyboard.e);           // E's 1 and the stick's -1 are as far: the first entry's stands
    tick(&first, NULL);
    a = racer(0);
    PURR_CHECK(a.strafe == 1.0f && a.pitch == 0.0f && a.throttle == 0.0f);

    first.gamepad.leftTrigger = 0.0f;
    first.gamepad.rightTrigger = 0.0625f; // Inside the triggers' dead zone
    first.gamepad.rightStick = purr_f2(-0.75f, 0.0f);
    tick(&first, NULL);
    a = racer(0);
    PURR_CHECK(a.strafe == -1.5f && a.throttle == 0.0f);
    purr_world_free(&world);
}

// A field that holds a name is read as the name it holds: Fire1 and Strafe, the names it is declared with, then, after
// two shots, Jump and Horizontal, which the code gives it
PURR_TEST(identity_axes_run_a_field_is_read_as_the_name_it_holds)
{
    start();
    purr_devices d = {0};
    hold(&d.keyboard.leftCtrl);
    hold(&d.keyboard.e);
    tick(&d, NULL);
    Racer a = racer(0);
    PURR_CHECK(a.fired == 1 && a.moved == 1.0f);
    tick(NULL, NULL);
    d = NONE;
    hold(&d.mouse.left); // The second shot: the fields are given Jump and Horizontal, after they are read
    tick(&d, NULL);
    a = racer(0);
    PURR_CHECK(a.fired == 2 && a.moved == 0.0f);
    d = NONE;
    hold(&d.keyboard.leftCtrl); // Fire1 is no longer the field's
    tick(&d, NULL);
    PURR_CHECK(racer(0).fired == 2);
    d = NONE;
    hold(&d.keyboard.space);
    hold(&d.keyboard.l);
    hold(&d.keyboard.q); // Strafe's, no longer the field's
    tick(&d, NULL);
    a = racer(0);
    PURR_CHECK(a.fired == 3 && a.moved == 1.0f && a.strafe == -1.0f);
    PURR_CHECK(racer(1).fired == 0);
    purr_world_free(&world);
}

// The input is the buttons and the numbers the project's entries name and nothing else: J, L, Q, E, X, left Shift,
// left Ctrl and Space, the mouse's left button, the d-pad's left and right, the left stick pressed in, the pad's north
// and south buttons (14 buttons, a bit each), and the right stick, both triggers and the mouse's movement (six
// numbers), 28 bytes at their largest. Unity's default keys and stick for Horizontal and Vertical, which the project
// changed, are not in it.
PURR_TEST(identity_axes_run_the_input_sends_what_the_project_names)
{
    purr_devices d = {0};
    d.gamepad.connected = true;
    hold(&d.keyboard.j);
    hold(&d.keyboard.leftCtrl);
    hold(&d.keyboard.a);
    hold(&d.keyboard.w);
    hold(&d.keyboard.leftArrow);
    hold(&d.mouse.left);
    hold(&d.mouse.right);
    hold(&d.gamepad.leftStickButton);
    hold(&d.gamepad.buttonEast);
    d.gamepad.rightStick = purr_f2(0.5f, 0.75f);
    d.gamepad.leftStick = purr_f2(0.25f, 0.5f);
    d.gamepad.rightTrigger = 0.25f;
    d.mouse.delta = purr_f2(1.0f, 2.0f);
    d.mouse.scroll = purr_f2(0.0f, 1.0f);
    const purr_input in = purr_input_sample(&d, NULL);
    PURR_CHECK(in.purr_dev.keyboard.j.pressed && in.purr_dev.keyboard.leftCtrl.pressed && in.purr_dev.mouse.left.pressed);
    PURR_CHECK(in.purr_dev.gamepad.leftStickButton.pressed);
    PURR_CHECK(!in.purr_dev.keyboard.a.pressed && !in.purr_dev.keyboard.w.pressed && !in.purr_dev.keyboard.leftArrow.pressed);
    PURR_CHECK(!in.purr_dev.mouse.right.pressed && !in.purr_dev.gamepad.buttonEast.pressed);
    PURR_CHECK(in.purr_dev.gamepad.rightStick.x == 0.5f && in.purr_dev.gamepad.rightStick.y == 0.75f);
    PURR_CHECK(in.purr_dev.gamepad.rightTrigger == 0.25f && in.purr_dev.mouse.delta.x == 1.0f);
    PURR_CHECK(in.purr_dev.gamepad.leftStick.x == 0.0f && in.purr_dev.mouse.scroll.y == 0.0f);
    PURR_CHECK(purr_game_api.max_input_bytes == 28u);
    uint8_t bytes[64];
    purr_input out;
    const uint32_t whole = purr_game_api.write_input(&in, bytes, sizeof bytes);
    PURR_CHECK(whole > 0u && whole <= purr_game_api.max_input_bytes);
    PURR_REQUIRE(purr_game_api.read_input(bytes, whole, &out));
    PURR_CHECK(memcmp(&in, &out, sizeof out) == 0);
}
