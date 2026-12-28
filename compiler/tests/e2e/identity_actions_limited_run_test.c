// How far an Input System action's value goes: identity-actions-callbacks'
// lowered Purr with the limits a Unity project's build writes for sticks and keys. A client that says more than its
// bindings can is held to them on every machine, as its input goes into the world, and an honest one's is untouched.
//
//   action2 move active    action3 move performed   action4 its value   action6 fire performed   action7 its value

#include <float.h>
#include <math.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static purr_float2 dir(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Jumper(&world, e) && purr_has_Owner(&world, e) && purr_player_index(purr_get_Owner(&world, e).player) == 0) return purr_get_Jumper(&world, e).dir;
    }
    return purr_f2(NAN, NAN);
}

static purr_float2 moved;

// What a changed client sends reaches the world past its Sample
static purr_float2 sends(const float x, const float y)
{
    static const purr_devices none;
    static purr_local local;
    purr_local_init(&local);
    purr_input in = purr_input_sample(&none, &local);
    purr_local_free(&local);
    in.action2 = true;
    in.action3 = true;
    in.action4 = purr_f2(x, y);
    in.action4Moved = moved;
    purr_world_set_input(&world, purr_player_from_index(0), in);
    purr_world_tick(&world);
    return dir();
}

static bool is(const purr_float2 value, const float x, const float y)
{
    return value.x == x && value.y == y;
}

PURR_TEST(identity_actions_limited_run_a_changed_client_goes_no_further_than_its_bindings)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_world_player_joined(&world, purr_player_from_index(0));
    purr_world_tick(&world);
    PURR_CHECK(is(sends(0.5f, -0.25f), 0.5f, -0.25f));
    PURR_CHECK(is(sends(1.0f, 1.0f), 1.0f, 1.0f)); // Two keys of a digital composite: each part is held, not the length
    PURR_CHECK(is(sends(1000.0f, 0.0f), 1.0f, 0.0f));
    PURR_CHECK(is(sends(-FLT_MAX, FLT_MAX), -1.0f, 1.0f));
    PURR_CHECK(is(sends(INFINITY, NAN), 0.0f, 0.0f)); // No number is none at all
    moved = purr_f2(1000.0f, -1000.0f); // What a mouse moved is held with the value, not on top of it
    PURR_CHECK(is(sends(1.0f, 0.25f), 1.0f, -0.75f));
    PURR_CHECK(is(sends(1.0f, -1.0f), 1.0f, -1.0f));
    purr_world_free(&world);
}
