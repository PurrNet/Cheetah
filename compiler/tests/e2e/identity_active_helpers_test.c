// Objects turned off and on through methods of the game's own, as the C# front end lowers them
// (compiler/csharp/tests/identity-active-helpers, whose expected Purr this game is): an extension method, `?.`, a method
// of the script's own and of another's each turn the match's object, as a `SetActive` written in the tick does.
#include "game.h"
#include "purr_test.h"

enum { EXTENDED, ASKED, GIVEN, OWN, ITSELF, NAMED, LAMPS };

static purr_world world;

// Handles as the Setup's spawns are recorded: the six Lamps
static purr_entity lamp(int i) { return purr_entity_in_slot(&world.entities, (uint32_t)(1 + i)); }
static int off(int i) { return purr_has_UnityEngine_Inactive(&world, lamp(i)); }

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

// The Switch turns every lamp off in its third tick and on in its sixth: off from the end of one to the end of the
// other, with the three ticks between not counted
PURR_TEST(identity_active_helpers_turn_the_matchs_objects)
{
    purr_world_init(&world, 1.0f / 30.0f);
    ticks(2);
    for (int i = 0; i < LAMPS; i++) PURR_CHECK(!off(i) && purr_get_Lamp(&world, lamp(i)).lit == 2);
    ticks(1);
    for (int i = 0; i < LAMPS; i++) PURR_CHECK(off(i));
    ticks(2);
    for (int i = 0; i < LAMPS; i++) PURR_CHECK(off(i) && purr_get_Lamp(&world, lamp(i)).lit == 3);
    ticks(1);
    for (int i = 0; i < LAMPS; i++) PURR_CHECK(!off(i) && purr_get_Lamp(&world, lamp(i)).lit == 3);
    ticks(1);
    for (int i = 0; i < LAMPS; i++) PURR_CHECK(purr_get_Lamp(&world, lamp(i)).lit == 4);
    purr_world_free(&world);
}

// An extension method of two objects turns the one it is called on and the one it is given, and no other
PURR_TEST(identity_active_helpers_an_extension_turns_what_it_is_called_on_and_given)
{
    purr_world_init(&world, 1.0f / 30.0f);
    ticks(9);
    for (int i = 0; i < LAMPS; i++) PURR_CHECK(off(i) == (i == EXTENDED || i == ASKED));
    purr_world_free(&world);
}
