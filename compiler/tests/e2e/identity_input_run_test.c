// Unity's `Input` and the Input System's devices in simulated code, for a game written in C#
// (compiler/csharp/tests/identity-input, whose lowered Purr this is). A read of `Input` is a read of the simulation's
// devices: those of the player who owns the object, and the host's for an object nobody owns. Every number below is
// worked out by hand from the C#.
//
// The scene makes a Player, a Pad and a Keys that nobody owns, and each player who joins gets a Player and a Pad of
// their own. `Player.Update` and `Pad.Update` run for the owned ones alone (`[With<Owner>]`);
// `Player.FixedUpdate` and `Keys.Update` run for every one.

#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity PLAYER[2], PAD[2];        // Each player's own
static purr_entity HOSTS_PLAYER, HOSTS_KEYS; // Nobody's

static const purr_devices NONE;

static void find(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        const bool owned = purr_has_Owner(&world, e);
        const uint32_t owner = owned ? (uint32_t)purr_player_index(purr_get_Owner(&world, e).player) : 0u;
        if (purr_has_Player(&world, e)) {
            if (!owned) HOSTS_PLAYER = e;
            else if (owner < 2u) PLAYER[owner] = e;
        }
        if (purr_has_Pad(&world, e) && owned && owner < 2u) PAD[owner] = e;
        if (purr_has_Keys(&world, e)) HOSTS_KEYS = e;
    }
}

// The scene is made in the first tick, and each player's own in the tick after they join
static void start(void)
{
    memset(PLAYER, 0, sizeof PLAYER);
    memset(PAD, 0, sizeof PAD);
    HOSTS_PLAYER = HOSTS_KEYS = (purr_entity){0};
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_tick(&world);
    purr_world_player_joined(&world, purr_player_from_index(0));
    purr_world_player_joined(&world, purr_player_from_index(1));
    purr_world_tick(&world);
    find();
}

// A tick in which each player's devices and the host's are as given: what is held in them is what the tick is sent
// as held, and the tick works out what went down and up from the tick before
static void tick(const purr_devices *first, const purr_devices *second, const purr_devices *host)
{
    purr_world_set_input(&world, purr_player_from_index(0), purr_input_sample(first ? first : &NONE, NULL));
    purr_world_set_input(&world, purr_player_from_index(1), purr_input_sample(second ? second : &NONE, NULL));
    purr_world_set_server_input(&world, purr_input_sample(host ? host : &NONE, NULL));
    purr_world_tick(&world);
}

static void hold(purr_button *b)
{
    purr_button_set(b, true);
}

static bool near(const float value, const float wanted)
{
    return value > wanted - 0.001f && value < wanted + 0.001f;
}

// A method of an object a player owns reads that player's devices, and one of an object nobody owns the host's
PURR_TEST(identity_input_run_devices_are_the_owners_and_the_hosts_for_what_nobody_owns)
{
    start();
    PURR_REQUIRE(purr_has_Player(&world, PLAYER[0]) && purr_has_Player(&world, PLAYER[1]));
    PURR_REQUIRE(purr_has_Player(&world, HOSTS_PLAYER) && purr_has_Keys(&world, HOSTS_KEYS));
    PURR_REQUIRE(purr_has_Pad(&world, PAD[0]) && purr_has_Pad(&world, PAD[1]));
    purr_devices first = {0}, second = {0}, host = {0};
    hold(&first.keyboard.d);
    hold(&second.keyboard.a);
    hold(&second.keyboard.h);
    hold(&host.keyboard.h);
    hold(&host.keyboard.d);
    hold(&host.mouse.forward);
    tick(&first, &second, &host);
    const Player a = purr_get_Player(&world, PLAYER[0]);
    const Player b = purr_get_Player(&world, PLAYER[1]);
    const Player h = purr_get_Player(&world, HOSTS_PLAYER);
    PURR_CHECK(a.move.x == 1.0f && a.hosted == 0);  // D, and no H
    PURR_CHECK(b.move.x == -1.0f && b.hosted == 1); // A, and H
    // `Update` asks for an owner, so it never ran for the host's; `FixedUpdate` did, with the host's H
    PURR_CHECK(h.move.x == 0.0f && h.hosted == 1);
    // `Keys.Update` counts what is held, of the host's: two letters by their KeyCodes, and the mouse's fifth button
    // by its KeyCode (`KeyCode.Mouse4`) and by Unity's name for it ("mouse 4")
    const Keys k = purr_get_Keys(&world, HOSTS_KEYS);
    PURR_CHECK(k.letters == 2 && k.digits == 0 && k.buttons == 1 && k.named == 1);
    purr_world_free(&world);
}

// "Horizontal" and "Vertical" are Unity's: -1, 0 or 1 by the keys (A and D, S and W, the arrows), or the left
// stick's own number where it is past Unity's dead zone (0.19) and further out than the keys. `GetAxis` is read as
// `GetAxisRaw` (the hint), and a button read as an axis is 0 or 1
PURR_TEST(identity_input_run_unitys_axes_by_the_keys_and_the_stick)
{
    start();
    purr_devices first = {0}, second = {0};
    first.gamepad.leftStick = purr_f2(0.5f, -0.1f); // The y is inside the dead zone
    first.gamepad.connected = true;
    hold(&first.mouse.middle); // "Fire3"
    hold(&second.keyboard.rightArrow);
    hold(&second.keyboard.w);
    hold(&second.keyboard.s);                          // Both ways at once: nothing from the keys
    second.gamepad.leftStick = purr_f2(-0.75f, 0.25f); // Less far out than the key's 1, and all that says up or down
    tick(&first, &second, NULL);
    const Player a = purr_get_Player(&world, PLAYER[0]);
    const Player b = purr_get_Player(&world, PLAYER[1]);
    PURR_CHECK(a.move.x == 0.5f && a.move.y == 0.0f && a.eased == 0.5f && a.fire == 1.0f);
    PURR_CHECK(b.move.x == 1.0f && b.move.y == 0.25f && b.eased == 1.0f && b.fire == 0.0f);
    // Everything let go: the axis is 0 the tick after, with no easing
    tick(NULL, NULL, NULL);
    PURR_CHECK(purr_get_Player(&world, PLAYER[1]).move.x == 0.0f && purr_get_Player(&world, PLAYER[1]).eased == 0.0f);
    PURR_CHECK(purr_get_Player(&world, PLAYER[0]).move.x == 0.0f && purr_get_Player(&world, PLAYER[0]).fire == 0.0f);
    purr_world_free(&world);
}

// `GetButtonDown`, `GetKeyDown` and `GetMouseButtonDown` are true in the one tick the press reaches, `...Up` in the
// one the release does, and the plain forms while it is held. "Jump" is Space or the pad's north button; "Fire1"
// is left Ctrl, the left mouse button or the pad's south; "Fire2" left Alt, the right mouse button or the pad's east.
// `taps` counts the same edges of the mouse's first three buttons by a number worked out: one for each that went
// down, a hundred for each that went up
PURR_TEST(identity_input_run_a_press_is_counted_once)
{
    start();
    purr_devices first = {0}, second = {0};
    hold(&first.keyboard.space);
    hold(&second.mouse.left);
    hold(&second.mouse.right);
    tick(&first, &second, NULL);
    // Space went down: one for the button "Jump", a hundred for the key by its name
    PURR_CHECK(purr_get_Player(&world, PLAYER[0]).jumps == 101);
    Player b = purr_get_Player(&world, PLAYER[1]);
    PURR_CHECK(b.shots == 1 && b.aiming && b.clicks == 1 && b.held == 2 && b.taps == 2);
    // Held: nothing more for the presses, one more shot for "Fire1" held
    tick(&first, &second, NULL);
    PURR_CHECK(purr_get_Player(&world, PLAYER[0]).jumps == 101);
    b = purr_get_Player(&world, PLAYER[1]);
    PURR_CHECK(b.shots == 2 && b.aiming && b.clicks == 1 && b.held == 2 && b.taps == 2);
    // Space is up (ten thousand) as the pad's north button goes down ("Jump" again, by its other binding); the
    // right mouse button is up ("Fire2" let go: a hundred) and the middle one down
    purr_devices first3 = {0}, second3 = {0};
    hold(&first3.gamepad.buttonNorth);
    hold(&second3.mouse.left);
    hold(&second3.mouse.middle);
    tick(&first3, &second3, NULL);
    PURR_CHECK(purr_get_Player(&world, PLAYER[0]).jumps == 10102);
    b = purr_get_Player(&world, PLAYER[1]);
    PURR_CHECK(b.shots == 103 && !b.aiming && b.clicks == 1 && b.held == 2 && b.taps == 103);
    // The middle button is up: a hundred clicks. The pad's south button goes down, the north still held: a million
    // for the south by its KeyCode, nothing for "Jump", and "Fire1" held by its third binding
    purr_devices first4 = {0};
    hold(&first4.gamepad.buttonNorth);
    hold(&first4.gamepad.buttonSouth);
    tick(&first4, NULL, NULL);
    PURR_CHECK(purr_get_Player(&world, PLAYER[0]).jumps == 1010102);
    PURR_CHECK(purr_get_Player(&world, PLAYER[0]).shots == 1);
    b = purr_get_Player(&world, PLAYER[1]);
    PURR_CHECK(b.shots == 103 && b.clicks == 101 && b.held == 0 && b.taps == 303);
    purr_world_free(&world);
}

// A tap between two ticks is not lost. The key goes down and up before the host samples its devices, which then
// start their next sample (purr_devices_consume): the tick is sent the key as held, and the tick after as not
PURR_TEST(identity_input_run_a_tap_between_two_ticks_is_seen)
{
    start();
    purr_devices first = {0};
    purr_button_set(&first.keyboard.space, true);
    purr_button_set(&first.keyboard.space, false);
    tick(&first, NULL, NULL);
    purr_devices_consume(&first);
    PURR_CHECK(purr_get_Player(&world, PLAYER[0]).jumps == 101);
    tick(&first, NULL, NULL);
    PURR_CHECK(purr_get_Player(&world, PLAYER[0]).jumps == 10101); // And up, the tick after
    purr_world_free(&world);
}

// A frame holding Space through a sample, then one sample with the key released. The release window started held, so its
// tick still sees Space. Pressed again after it, the key goes up for a tick first, so each press is one. With a clear
// sample between taps, each is seen in its own tick. Keep the guest steering throughout.
PURR_TEST(identity_input_run_each_repeated_press_is_one)
{
    start();
    purr_devices guest = {0};
    for (int i = 0; i < 6; i++) {
        purr_button_set(&guest.keyboard.a, true);
        purr_button_set(&guest.keyboard.space, true);
        tick(NULL, &guest, NULL);
        purr_devices_consume(&guest);
        purr_button_set(&guest.keyboard.space, false);
        tick(NULL, &guest, NULL);
        purr_devices_consume(&guest);
        const Player player = purr_get_Player(&world, PLAYER[1]);
        PURR_CHECK(player.jumps == i * 10101 + 101 && player.move.x == -1.0f);
        PURR_CHECK(purr_get_Player(&world, PLAYER[0]).move.x == 0.0f);
    }
    for (int i = 6; i <= 11; i++) {
        tick(NULL, &guest, NULL);
        purr_devices_consume(&guest);
        PURR_CHECK(purr_get_Player(&world, PLAYER[1]).jumps == i * 10101);
        purr_button_set(&guest.keyboard.space, true);
        purr_button_set(&guest.keyboard.space, false);
        tick(NULL, &guest, NULL);
        purr_devices_consume(&guest);
        PURR_CHECK(purr_get_Player(&world, PLAYER[1]).jumps == i * 10101 + 101);
    }
    purr_button_set(&guest.keyboard.a, false);
    tick(NULL, &guest, NULL);
    purr_devices_consume(&guest);
    tick(NULL, &guest, NULL);
    PURR_CHECK(purr_get_Player(&world, PLAYER[1]).move.x == 0.0f);
    purr_world_free(&world);
}

// A key worked out from a number (`KeyCode.Alpha1 + i`, `KeyCode.F1 + i`, `(KeyCode)((int)KeyCode.A + i)`,
// `KeyCode.Keypad0 + i`), in a method `Update` calls, which is handed the devices by it
PURR_TEST(identity_input_run_a_key_worked_out_from_a_number)
{
    start();
    purr_devices first = {0}, second = {0};
    hold(&first.keyboard.digit3);
    hold(&first.keyboard.f5);
    hold(&first.keyboard.numpad7);
    hold(&first.keyboard.q);
    hold(&first.keyboard.z);
    hold(&second.keyboard.digit0); // No key of `KeyCode.Alpha1 + i` for i from 0 to 8
    tick(&first, &second, NULL);
    Player a = purr_get_Player(&world, PLAYER[0]);
    PURR_CHECK(a.slot == 2 && a.function == 5 && a.keypad == 7 && a.letters == 0);
    PURR_CHECK(purr_get_Player(&world, PLAYER[1]).slot == -1);
    // The letters are counted as they go up
    tick(NULL, NULL, NULL);
    a = purr_get_Player(&world, PLAYER[0]);
    PURR_CHECK(a.slot == 2 && a.function == 5 && a.keypad == 7 && a.letters == 2);
    purr_world_free(&world);
}

// What the mouse moved and its wheel turned, with Unity's default sensitivity for "Mouse X", "Mouse Y" and
// "Mouse ScrollWheel" (0.1), and `Input.mouseScrollDelta` as it is
PURR_TEST(identity_input_run_the_mouse_moves_and_scrolls)
{
    start();
    purr_devices first = {0};
    first.mouse.delta = purr_f2(30.0f, -20.0f);
    first.mouse.scroll = purr_f2(0.0f, 2.0f);
    tick(&first, NULL, NULL);
    Player a = purr_get_Player(&world, PLAYER[0]);
    PURR_CHECK(near(a.look.x, 3.0f) && near(a.look.y, -2.0f));
    PURR_CHECK(near(a.zoom, 0.2f + 200.0f));
    // Nothing moved since
    tick(NULL, NULL, NULL);
    a = purr_get_Player(&world, PLAYER[0]);
    PURR_CHECK(a.look.x == 0.0f && a.look.y == 0.0f && near(a.zoom, 200.2f));
    purr_world_free(&world);
}

// A method that handles an event of its object's is handed the owner's devices too: Enter sends the object `Hit`,
// and its handler adds the hit's amount while B is held
PURR_TEST(identity_input_run_an_event_handler_reads_the_owners_devices)
{
    start();
    purr_devices first = {0}, second = {0};
    hold(&first.keyboard.enter);
    hold(&first.keyboard.b);
    hold(&second.keyboard.enter); // No B: its handler adds nothing
    tick(&first, &second, NULL);
    tick(&first, &second, NULL);
    PURR_CHECK(purr_get_Player(&world, PLAYER[0]).hits == 2); // Enter went down once
    PURR_CHECK(purr_get_Player(&world, PLAYER[1]).hits == 0);
    purr_world_free(&world);
}

// The Input System's devices: `Keyboard.current`, `Mouse.current`, `Pointer.current`, and `Gamepad.current`, which
// may be missing and says so
PURR_TEST(identity_input_run_the_input_systems_devices)
{
    start();
    purr_devices first = {0}, second = {0};
    hold(&first.keyboard.space); // wasPressedThisFrame: 1
    hold(&first.keyboard.enter); // keys[Key.Enter].isPressed: 100
    hold(&first.keyboard.w);     // A control named by a local: 1000000
    hold(&first.mouse.left);
    hold(&first.pointer.press);
    first.mouse.delta = purr_f2(2.0f, 3.0f);
    first.mouse.scroll = purr_f2(0.0f, 1.0f);
    first.gamepad.connected = true;
    first.gamepad.leftStick = purr_f2(0.25f, 0.5f);
    first.gamepad.rightStick = purr_f2(-0.5f, 1.0f);
    first.gamepad.rightTrigger = 0.75f;
    first.gamepad.leftTrigger = 0.5f; // Pressed from 0.5
    hold(&first.gamepad.buttonNorth);
    hold(&first.gamepad.buttonSouth);
    hold(&first.gamepad.dpad.right);
    hold(&first.gamepad.dpad.down);
    hold(&first.gamepad.start);
    second.gamepad.leftStick = purr_f2(1.0f, 1.0f); // No gamepad is connected: nothing of it is read
    second.gamepad.leftTrigger = 0.75f;
    tick(&first, &second, NULL);
    Pad a = purr_get_Pad(&world, PAD[0]);
    const Pad b = purr_get_Pad(&world, PAD[1]);
    PURR_CHECK(a.jumps == 1000101 && a.firing && a.presses == 1 + 100 + 10000);
    PURR_CHECK(a.look.x == 2.0f + 200.0f && a.look.y == 3.0f + 100.0f);
    PURR_CHECK(a.there && a.move.x == 1.25f && a.move.y == -0.5f && a.turn == -0.5f);
    PURR_CHECK(a.gas == 0.75f + 10.0f && a.braking);
    PURR_CHECK(!b.there && b.move.x == 0.0f && !b.braking && b.jumps == 0 && b.presses == 0);
    // Left Shift held, the pad's south button still: nothing new
    purr_devices first2 = {0};
    first2.gamepad.connected = true;
    hold(&first2.keyboard.leftShift);
    hold(&first2.gamepad.buttonSouth);
    tick(&first2, &second, NULL);
    a = purr_get_Pad(&world, PAD[0]);
    PURR_CHECK(a.jumps == 1000101 && !a.firing && a.presses == 10101);
    // Both let go: ten thousand for the key's `wasReleasedThisFrame`, a hundred for `aButton`'s, which is the south
    purr_devices first3 = {0};
    first3.gamepad.connected = true;
    tick(&first3, &second, NULL);
    a = purr_get_Pad(&world, PAD[0]);
    PURR_CHECK(a.jumps == 1010101 && a.presses == 10201);
    purr_world_free(&world);
}

// A static [View, Native] method, the simulation's local code, reads this machine's own devices, this frame's, for every
// object it shows, whoever owns it, and there alone is where the mouse is on the screen. A class's own [View] is plain
// C# Unity's runner calls on its object, which reads Unity's own `Input`: the runner's call of
// one each frame is unity/Identities/Assets/Tests/Play/ViewsTests.cs (AViewRunsEveryFrameFromTheMatchsState)
PURR_TEST(identity_input_run_a_view_reads_this_machines_frame)
{
    start();
    purr_local local = {0};
    purr_local_init(&local);
    purr_views views = {0};
    purr_devices frame = {0};
    hold(&frame.keyboard.tab);
    frame.mouse.position = purr_f2(320.0f, 200.0f);
    purr_views_begin(&views, &frame);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    const purr_entity shown[3] = {PLAYER[0], PLAYER[1], HOSTS_PLAYER};
    for (int i = 0; i < 3; i++) {
        const Player_local seen = purr_get_Player_local(&local, shown[i]);
        PURR_CHECK(seen.cursor.x == 320.0f && seen.cursor.y == 200.0f && seen.cursor.z == 0.0f && seen.listed);
    }
    const Pad_local pad = purr_get_Pad_local(&local, PAD[1]);
    PURR_CHECK(pad.cursor.x == 320.0f && pad.cursor.y == 200.0f);
    // The simulation was handed none of it
    PURR_CHECK(purr_get_Player(&world, PLAYER[0]).jumps == 0);
    purr_local_free(&local);
    purr_world_free(&world);
}

// The game's input is what its code reads of the devices and nothing else: where the mouse and the pointer are on
// the screen, which the views alone read, is not in it, nor a finger. A stick, the mouse's movement and its wheel
// are each sent whole, both numbers, where code reads one. This game reads every key Unity's KeyCode names
// (Keys.cs), which is the most a game can: 97 keys, 13 bytes. All of it (118 buttons and ten numbers: both sticks,
// both triggers, the mouse's movement and wheel) is 58 bytes at its largest and 16 where no number changed since
// the tick before, which is how a tick's input is sent: a bit for each button, and a bit for each number that is
// what it was
PURR_TEST(identity_input_run_the_input_sends_what_the_code_reads)
{
    purr_devices d = {0};
    d.mouse.position = purr_f2(320.0f, 200.0f);
    d.pointer.position = purr_f2(320.0f, 200.0f);
    purr_touches_poll(&d.touchscreen);
    purr_touch_event(&d.touchscreen, PURR_TOUCH_BEGAN, 1, purr_f2(40.0f, 560.0f));
    d.gamepad.rightStick = purr_f2(0.5f, 0.75f); // `rightStick.x` is read, and the stick is sent
    d.gamepad.leftStick = purr_f2(0.25f, 0.5f);
    hold(&d.keyboard.space);
    const purr_input in = purr_input_sample(&d, NULL);
    PURR_CHECK(in.purr_dev.mouse.position.x == 0.0f && in.purr_dev.mouse.position.y == 0.0f);
    PURR_CHECK(in.purr_dev.pointer.position.x == 0.0f);
    PURR_CHECK(!in.purr_dev.touchscreen.primaryTouch.press.pressed && in.purr_dev.touchscreen.primaryTouch.position.x == 0.0f);
    PURR_CHECK(in.purr_dev.gamepad.rightStick.x == 0.5f && in.purr_dev.gamepad.rightStick.y == 0.75f);
    PURR_CHECK(in.purr_dev.gamepad.leftStick.x == 0.25f && in.purr_dev.gamepad.leftStick.y == 0.5f);
    PURR_CHECK(in.purr_dev.keyboard.space.pressed);
    PURR_CHECK(purr_game_api.max_input_bytes == 58u);
    uint8_t bytes[64];
    purr_input out;
    const uint32_t whole = purr_game_api.write_input(&in, bytes, sizeof bytes);
    PURR_CHECK(whole > 0u && whole <= purr_game_api.max_input_bytes);
    PURR_REQUIRE(purr_game_api.read_input(bytes, whole, &out));
    PURR_CHECK(memcmp(&in, &out, sizeof out) == 0);
    const uint32_t still = purr_game_api.write_input_delta(&in, &in, bytes, sizeof bytes);
    PURR_CHECK(still == 16u); // 118 + 10 bits
    PURR_REQUIRE(purr_game_api.read_input_delta(bytes, still, &in, &out));
    PURR_CHECK(memcmp(&in, &out, sizeof out) == 0);
}
