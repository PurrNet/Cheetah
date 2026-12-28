// The Input System's callbacks subscribed in simulated C# (compiler/csharp/tests/identity-actions-callbacks, whose
// lowered Purr this is): the subscription is the match's state, and a handler runs in the tick its action performed,
// was started or was canceled in, for the input of the object's owner. Unity works each action out on the player's
// machine every frame and keeps it in the local singleton `UnityActions` (what the generator writes,
// identity-actions-callbacks.screen.expected); here the test is Unity, and sets the singleton as the sampler would.
//
//   action0 jump performed      action1 move canceled   action2 move active    action3 move performed   action4 its value
//   action5 fire started        action6 fire performed  action7 its value
//   action8 aim canceled        action9 aim active      action10 aim started
//   action11 jump.IsPressed()   action12 shoot performed (Owned)

#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity JUMPER[2], OWNED[2]; // Each player's own

static const purr_devices NONE;

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_world_player_joined(&world, purr_player_from_index(0));
    purr_world_player_joined(&world, purr_player_from_index(1));
    purr_world_tick(&world);
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Owner(&world, e)) continue;
        const uint32_t owner = (uint32_t)purr_player_index(purr_get_Owner(&world, e).player);
        if (owner < 2u && purr_has_Jumper(&world, e)) JUMPER[owner] = e;
        if (owner < 2u && purr_has_Owned(&world, e)) OWNED[owner] = e;
    }
}

// A tick in which the first player's machine said `said` of its actions, and the second's nothing
static void tick(const UnityActions said)
{
    static purr_local local;
    purr_local_init(&local);
    const purr_input nothing = purr_input_sample(&NONE, &local);
    local.UnityActions = said;
    const purr_input in = purr_input_sample(&NONE, &local);
    purr_local_free(&local);
    purr_world_set_input(&world, purr_player_from_index(0), in);
    purr_world_set_input(&world, purr_player_from_index(1), nothing);
    purr_world_set_server_input(&world, nothing);
    purr_world_tick(&world);
}

static Jumper jumper(const int player)
{
    return purr_get_Jumper(&world, JUMPER[player]);
}

static bool is(const purr_float2 value, const float x, const float y)
{
    return value.x == x && value.y == y;
}

PURR_TEST(identity_actions_run_a_callback_runs_for_its_owners_input_until_it_is_taken_off)
{
    start();
    PURR_REQUIRE(purr_has_Jumper(&world, JUMPER[0]) && purr_has_Jumper(&world, JUMPER[1]));
    tick((UnityActions){0});
    PURR_CHECK(jumper(0).jumps == 0);
    tick((UnityActions){.action0 = 1});
    PURR_CHECK(jumper(0).jumps == 1 && jumper(1).jumps == 0);
    // Performed twice since the last tick is heard once, as `WasPerformedThisFrame` says it once
    tick((UnityActions){.action0 = 2});
    PURR_CHECK(jumper(0).jumps == 2);
    // The third takes itself off (`jump.performed -= OnJump`)
    for (int i = 0; i < 4; i++) tick((UnityActions){.action0 = 1});
    PURR_CHECK(jumper(0).jumps == 3 && jumper(1).jumps == 0);
    // Heard only for objects a player owns, and taken off by the object as it runs out
    for (int i = 0; i < 12; i++) tick((UnityActions){.action12 = 1});
    PURR_CHECK(purr_get_Owned(&world, OWNED[0]).bullets == 0 && purr_get_Owned(&world, OWNED[1]).bullets == 10);
    purr_world_free(&world);
}

// A tick that nobody's input reached has what is held, and nothing that happened or moved a second time
PURR_TEST(identity_actions_run_a_callback_is_not_run_again_by_a_tick_with_no_new_input)
{
    start();
    tick((UnityActions){.action0 = 1, .action6 = 1, .action7 = 0.5f, .action7Moved = 0.25f, .action11 = true});
    PURR_CHECK(jumper(0).jumps == 1 && jumper(0).shots == 1);
    const float charged = jumper(0).charge;
    PURR_CHECK(charged > 0.75f && charged < 0.8f); // Its value and what it moved, and a tick's charge
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_CHECK(jumper(0).jumps == 1 && jumper(0).shots == 1);
    PURR_CHECK(jumper(0).charge > charged); // `jump.IsPressed()` is held on
    purr_world_free(&world);
}

PURR_TEST(identity_actions_run_a_callback_is_handed_its_value_and_what_came_last_is_heard_last)
{
    start();
    tick((UnityActions){.action2 = true, .action3 = 1, .action4 = {0.5f, 1.0f}});
    PURR_CHECK(is(jumper(0).dir, 0.5f, 1.0f) && is(jumper(1).dir, 0.0f, 0.0f));
    // Held: nothing is heard, and it goes on
    tick((UnityActions){.action2 = true, .action4 = {0.5f, 1.0f}});
    PURR_CHECK(is(jumper(0).dir, 0.5f, 1.0f));
    // Let go and pushed again within a tick: canceled first
    tick((UnityActions){.action1 = 1, .action2 = true, .action3 = 1, .action4 = {-1.0f, 0.0f}});
    PURR_CHECK(is(jumper(0).dir, -1.0f, 0.0f));
    // Pushed and let go within a tick: canceled last
    tick((UnityActions){.action1 = 1, .action3 = 1, .action4 = {1.0f, 0.0f}});
    PURR_CHECK(is(jumper(0).dir, 0.0f, 0.0f));
    // Lambdas: one with no use of what it is handed, one that reads its value
    tick((UnityActions){.action5 = 1, .action6 = 1, .action7 = 0.75f});
    PURR_CHECK(jumper(0).starts == 1 && jumper(0).shots == 1 && jumper(0).charge == 0.75f);
    tick((UnityActions){.action9 = true, .action10 = 1});
    PURR_CHECK(jumper(0).aiming);
    tick((UnityActions){.action8 = 1});
    PURR_CHECK(!jumper(0).aiming);
    purr_world_free(&world);
}
