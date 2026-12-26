// Objects turned off and on through plain GameObject fields, as the C# front end lowers them
// (compiler/csharp/tests/identity-active-fields, whose expected Purr this game is): what is in a field, an array's or a
// list's item and what a helper is handed is the match's object, turned on every machine as a tick runs, and a command
// turns one too.
#include "game.h"
#include "purr_test.h"

enum { UP, DOWN, FIRST, SECOND, SPARE, HANDED, BLADES };

static purr_world world;

// Handles as the Setup's spawns are recorded: the six Blades
static purr_entity blade(int i) { return purr_entity_in_slot(&world.entities, (uint32_t)(1 + i)); }
static int off(int i) { return purr_has_UnityEngine_Inactive(&world, blade(i)); }

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

// Raised in the third tick, the blade for it is on and every other off; lowered in the sixth, the other way round
PURR_TEST(identity_active_fields_turn_the_matchs_objects)
{
    purr_world_init(&world, 1.0f / 30.0f);
    ticks(2);
    for (int i = 0; i < BLADES; i++) PURR_CHECK(!off(i));
    ticks(1);
    for (int i = 0; i < BLADES; i++) PURR_CHECK(off(i) == (i != UP));
    ticks(2);
    for (int i = 0; i < BLADES; i++) PURR_CHECK(purr_get_Blade(&world, blade(i)).swung == (i == UP ? 5 : 3)); // One that is off swings no more
    ticks(1);
    for (int i = 0; i < BLADES; i++) PURR_CHECK(off(i) == (i == UP));
    purr_world_free(&world);
}
