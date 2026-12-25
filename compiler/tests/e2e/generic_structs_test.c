#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool said(const purr_text t, const char *want)
{
    const purr_str s = purr_text_read(&world.heap, t);
    return (size_t)s.bytes == strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

static void start(void)
{
    purr_world_free(&world);
    world = (purr_world){0};
    purr_world_init(&world, 0.1f);
    purr_world_tick(&world);
}

PURR_TEST(generic_structs_are_a_struct_for_each_set_of_types)
{
    start();
    const Results *r = &world.Results;
    PURR_CHECK(r->swappedFirst == 2);   // Pair<int>.Swapped
    PURR_CHECK(r->setSecond == 1.5f);   // Pair<float>.Set, a mut method
    PURR_CHECK(r->taggedValue == 1);    // Tag<U>: the struct's T and the method's own U
    PURR_CHECK(said(r->taggedTag, "one"));
    // Two instantiations are two C structs, each the size of what it holds
    PURR_CHECK(sizeof(Pair_int) == 2 * sizeof(int32_t));
    PURR_CHECK(sizeof(Pair_float) == 2 * sizeof(float));
}

PURR_TEST(generic_structs_hold_lists_and_maps_of_their_types)
{
    start();
    const Results *r = &world.Results;
    PURR_CHECK(r->stackCount == 3);
    PURR_CHECK(r->popped == 6);
    PURR_CHECK(r->poppedAgain == 5);
    PURR_CHECK(r->emptyPop);
    PURR_CHECK(r->counterSize == 2); // "a" put twice
    PURR_CHECK(r->nodes == 4);       // Node<int> holds a List<Node<int>>
    PURR_CHECK(r->edges == 2);       // Edge<int>'s code reads Graph<int>'s fields, made one inside the other
    PURR_CHECK(r->spot == 7);        // Geo.Spot<int> { at = 7 }
}

PURR_TEST(generic_structs_give_their_type_arguments_to_calls)
{
    start();
    const Results *r = &world.Results;
    PURR_CHECK(r->largerInt == 8);    // T from a Pair<T> argument
    PURR_CHECK(r->largerMoney == 9);  // A comparable struct, by its operator <
    PURR_CHECK(r->scaledFloat == 2.5f); // A plain struct's generic method
    PURR_CHECK(r->scaledVector.x == 2 && r->scaledVector.y == 4 && r->scaledVector.z == 6);
}

PURR_TEST(generic_structs_a_generic_is_a_funcs_value)
{
    start();
    static purr_local local;
    static purr_views views;
    purr_local_init(&local);
    purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Picks.picked == 9);          // Biggest as a Func<int, int, int>: Biggest<int>
    PURR_CHECK(local.Picks.pickedFloat == 0.25f); // ...and as a Func<float, float, float>, another
    purr_local_free(&local);
}

PURR_TEST(generic_structs_say_their_written_name_as_text)
{
    start();
    PURR_CHECK(said(world.Results.shown, "Pair<int> { first = 1, second = 2 }"));
}

PURR_TEST(generic_structs_are_components_fields)
{
    start();
    const Results *r = &world.Results;
    PURR_CHECK(r->inventorySlots == 2);
    PURR_CHECK(r->inventoryWeight == 2.5f);
    const purr_entity bag = purr_entity_in_slot(&world.entities, 1); // The Main scene is slot 0, the one spawned 1
    PURR_REQUIRE(purr_has_Inventory(&world, bag));
    const Inventory inventory = purr_get_Inventory(&world, bag);
    PURR_CHECK(inventory.weights.first == 2.5f && inventory.weights.second == 1.0f); // A Pair<float> field
}
