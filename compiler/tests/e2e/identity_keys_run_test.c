// A key set in the Inspector, for a game written in C# (compiler/csharp/tests/identity-keys, whose lowered Purr this
// is). A `KeyCode` field of a simulated class read as a key is the keys it is given by name: the one it is declared
// with, and those the code gives it (in a Unity project, those the Inspector gives its objects too). Its read is a
// function with a `switch` over those keys, so the input sends them and no other. Every number below is worked out
// by hand from the C#.
//
// Each player who joins gets a Door they own: the first player's is made with `useKey = KeyCode.G`, the second's with
// `KeyCode.E`, the key the field is declared with. A Lever nobody owns reads the first door's key from the host's
// devices.

#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity DOOR[2], LEVER;

static const purr_devices NONE;

enum { KEY_E = 101, KEY_F = 102, KEY_G = 103, KEY_BACKSPACE = 8, KEY_MOUSE1 = 324 };

static void find(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Door(&world, e) && purr_has_Owner(&world, e)) {
            const uint32_t owner = (uint32_t)purr_player_index(purr_get_Owner(&world, e).player);
            if (owner < 2u) DOOR[owner] = e;
        }
        if (purr_has_Lever(&world, e)) LEVER = e;
    }
}

// Both players join in the first tick, and their doors and the lever are made in it
static void start(void)
{
    memset(DOOR, 0, sizeof DOOR);
    LEVER = (purr_entity){0};
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_player_joined(&world, purr_player_from_index(0));
    purr_world_player_joined(&world, purr_player_from_index(1));
    purr_world_tick(&world);
    find();
}

// A tick in which each player's devices and the host's are as given
static void tick(const purr_devices *first, const purr_devices *second, const purr_devices *host)
{
    purr_world_set_input(&world, purr_player_from_index(0), purr_input_sample(first ? first : &NONE, NULL));
    purr_world_set_input(&world, purr_player_from_index(1), purr_input_sample(second ? second : &NONE, NULL));
    purr_world_set_server_input(&world, purr_input_sample(host ? host : &NONE, NULL));
    purr_world_tick(&world);
}

static Door door(const int i)
{
    return purr_get_Door(&world, DOOR[i]);
}

// A door opens with its own key, the one it was made with, and with no other; one the code gives it by name is its
// key from then on, and the one it had is no longer
PURR_TEST(identity_keys_run_a_door_opens_with_the_keys_its_field_is_given)
{
    start();
    PURR_REQUIRE(purr_has_Door(&world, DOOR[0]) && purr_has_Door(&world, DOOR[1]) && purr_has_Lever(&world, LEVER));
    PURR_CHECK(door(0).useKey == KEY_G && door(1).useKey == KEY_E);
    PURR_CHECK(door(0).holdKey == KEY_MOUSE1 && door(0).dropKey == 0);

    purr_devices first = {0}, second = {0};
    purr_button_set(&first.keyboard.e, true); // Not the first door's key
    purr_button_set(&second.keyboard.e, true);
    tick(&first, &second, NULL);
    PURR_CHECK(door(0).opened == 0 && door(1).opened == 1);

    first = NONE;
    purr_button_set(&first.keyboard.g, true); // The first door's, as it goes down; E still held is no new press
    tick(&first, &second, NULL);
    PURR_CHECK(door(0).opened == 1 && door(1).opened == 1);

    tick(NULL, NULL, NULL);
    // The second time it opens, the code gives it F, in the same tick and after the line that counts F
    tick(&first, NULL, NULL);
    PURR_CHECK(door(0).opened == 2 && door(0).useKey == KEY_F && door(0).usesF == 0);
    tick(NULL, NULL, NULL);
    PURR_CHECK(door(0).usesF == 1);
    tick(&first, NULL, NULL); // G again: no longer its key
    PURR_CHECK(door(0).opened == 2 && door(0).usesF == 2);

    first = NONE;
    purr_button_set(&first.keyboard.f, true);
    tick(&first, NULL, NULL); // F opens it, and the third time gives the drop its key
    PURR_CHECK(door(0).opened == 3 && door(0).dropKey == KEY_BACKSPACE && door(0).usesF == 3);

    // The drop's key, as it goes up
    first = NONE;
    purr_button_set(&first.keyboard.backspace, true);
    tick(&first, NULL, NULL);
    PURR_CHECK(door(0).dropped == 0);
    tick(NULL, NULL, NULL);
    PURR_CHECK(door(0).dropped == 1 && door(0).usesF == 5);
    PURR_CHECK(door(1).opened == 1 && door(1).dropped == 0 && door(1).useKey == KEY_E);
    purr_world_free(&world);
}

// The key held, a key given under a `?:` of two by name, and another object's key read from the host's devices
PURR_TEST(identity_keys_run_held_keys_and_another_objects_key)
{
    start();
    purr_devices first = {0}, host = {0};
    purr_button_set(&first.mouse.right, true);
    purr_button_set(&host.keyboard.g, true); // The first door's key, read by the lever nobody owns
    tick(&first, NULL, &host);
    PURR_CHECK(door(0).held == 1 && purr_get_Lever(&world, LEVER).pulled == 1);

    host = NONE;
    purr_button_set(&host.keyboard.e, true); // Not the first door's key
    tick(&first, NULL, &host);
    PURR_CHECK(door(0).held == 2 && purr_get_Lever(&world, LEVER).pulled == 1);

    // Held a third tick: the door isn't locked, so its key is E from then on
    tick(&first, NULL, NULL);
    PURR_CHECK(door(0).held == 3 && door(0).useKey == KEY_E && door(1).held == 0);
    tick(NULL, NULL, &host);
    PURR_CHECK(purr_get_Lever(&world, LEVER).pulled == 2);
    purr_world_free(&world);
}

// The input is the keys the fields can be and nothing else: E, F, G and the pad's Start for `useKey` (declared, given
// by code by name, given where a door is made, given under a `?:`), the mouse's right button for `holdKey`, Backspace
// for `dropKey`. Six buttons, a bit each
PURR_TEST(identity_keys_run_the_input_sends_the_keys_the_fields_can_be)
{
    purr_devices d = {0};
    purr_button_set(&d.keyboard.e, true);
    purr_button_set(&d.keyboard.f, true);
    purr_button_set(&d.keyboard.g, true);
    purr_button_set(&d.keyboard.h, true);
    purr_button_set(&d.keyboard.backspace, true);
    purr_button_set(&d.mouse.right, true);
    purr_button_set(&d.mouse.left, true);
    purr_button_set(&d.gamepad.start, true);
    purr_button_set(&d.gamepad.select, true);
    const purr_input in = purr_input_sample(&d, NULL);
    PURR_CHECK(in.purr_dev.keyboard.e.pressed && in.purr_dev.keyboard.f.pressed && in.purr_dev.keyboard.g.pressed);
    PURR_CHECK(in.purr_dev.keyboard.backspace.pressed && in.purr_dev.mouse.right.pressed && in.purr_dev.gamepad.start.pressed);
    PURR_CHECK(!in.purr_dev.keyboard.h.pressed && !in.purr_dev.mouse.left.pressed && !in.purr_dev.gamepad.select.pressed);
    PURR_CHECK(purr_game_api.max_input_bytes == 1u);
    uint8_t bytes[8];
    const uint32_t whole = purr_game_api.write_input(&in, bytes, sizeof bytes);
    purr_input out;
    PURR_REQUIRE(whole > 0u && purr_game_api.read_input(bytes, whole, &out));
    PURR_CHECK(memcmp(&in, &out, sizeof out) == 0);
}
