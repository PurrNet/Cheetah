// An object turned off and on with its 3D physics, as the C# front end lowers it (compiler/csharp/tests/
// identity-active-physics, whose expected Purr this game is): the crate's body leaves the physics as it goes off, and
// neither it, the floor nor the trigger plate it sits in hears an exit (the plate's handler of Parted, in Unity's
// words, as the others' Unity messages), as Unity's 3D physics sends none; back, each hears the enter again. The
// keeper's `FindObjectsOfType<Rigidbody>()` leaves the crate out while it is off, as Unity's search leaves an object
// that is off out (the floor's body is static, which has no Rigidbody in Unity), and the search's `true` keeps it.
#include "game.h"
#include "purr_test.h"

// bridge.c
bool b3t_body_in(int64_t id);

static purr_world world;

// Handles as the Setup's spawns are recorded: the floor, the crate, the keeper, the plate
static purr_entity FLOOR, CRATE, KEEPER, PLATE;

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

PURR_TEST(identity_active_physics_no_exit_as_it_goes_off_and_the_enter_again)
{
    purr_world_init(&world, 1.0f / 60.0f);
    FLOOR = purr_entity_in_slot(&world.entities, 1);
    CRATE = purr_entity_in_slot(&world.entities, 2);
    KEEPER = purr_entity_in_slot(&world.entities, 3);
    PLATE = purr_entity_in_slot(&world.entities, 4);
    ticks(3);
    PURR_CHECK(purr_get_Crate(&world, CRATE).enters == 1 && purr_get_Floor(&world, FLOOR).enters == 1);
    PURR_CHECK(purr_get_Plate(&world, PLATE).enters == 1);
    PURR_CHECK(purr_get_Keeper(&world, KEEPER).found == 1 && purr_get_Keeper(&world, KEEPER).foundOff == 1);
    PURR_CHECK(purr_has_UnityEngine_Inactive(&world, CRATE) && purr_has_Box3D_Off(&world, CRATE));
    ticks(2); // Its body out in the fourth, where Box3D says the two parted
    PURR_CHECK(!b3t_body_in(purr_get_Box3D_Body(&world, CRATE).id));
    PURR_CHECK(purr_get_Crate(&world, CRATE).exits == 0 && purr_get_Floor(&world, FLOOR).exits == 0);
    PURR_CHECK(purr_get_Plate(&world, PLATE).exits == 0);
    PURR_CHECK(purr_get_Keeper(&world, KEEPER).found == 0 && purr_get_Keeper(&world, KEEPER).foundOff == 1);
    ticks(1); // The keeper turns it on in the sixth
    PURR_CHECK(!purr_has_UnityEngine_Inactive(&world, CRATE) && !purr_has_Box3D_Off(&world, CRATE));
    ticks(3);
    const Crate crate = purr_get_Crate(&world, CRATE);
    PURR_CHECK(b3t_body_in(purr_get_Box3D_Body(&world, CRATE).id));
    PURR_CHECK(crate.enters == 2 && purr_get_Floor(&world, FLOOR).enters == 2);
    PURR_CHECK(crate.exits == 0 && purr_get_Floor(&world, FLOOR).exits == 0 && crate.leaves == 0);
    PURR_CHECK(purr_get_Plate(&world, PLATE).enters == 2 && purr_get_Plate(&world, PLATE).exits == 0);
    PURR_CHECK(crate.ticks == 6); // Its Update not run in ticks 4 to 6
    PURR_CHECK(purr_get_Keeper(&world, KEEPER).found == 1 && purr_get_Keeper(&world, KEEPER).foundOff == 1);
    purr_world_free(&world);
}
