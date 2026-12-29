// A behavior tree of a class others are under, as each front end lowers it (compiler/csharp/tests/behavior-trees-inherit,
// godot/tests/lower/behavior_trees_inherit.gd, web/tests/lower/behavior-trees-inherit): each step runs as the class of the
// entity has it, a step the tree names and a method a step calls. The test that includes this names the fields as its
// language has them: MARCHES, DID, RESTED, CALLED, PURRS.

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(Type)                                                                    \
    static Animal the_##Type(void)                                                    \
    {                                                                                 \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {                   \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);            \
            if (purr_has_##Type(&world, e)) return purr_get_Animal(&world, e);        \
        }                                                                             \
        return (Animal){0};                                                           \
    }
FIND(Dog)
FIND(Hen)
FIND(Kitten)

static purr_entity cat(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Cat(&world, e) && !purr_has_Kitten(&world, e)) return e;
    }
    return (purr_entity){0};
}

PURR_TEST(a_tree_runs_the_steps_of_the_class_the_entity_is)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 4 && the_Dog().MARCHES == 0; i++) purr_world_tick(&world);
    const Animal dog = the_Dog(), hen = the_Hen(), kitten = the_Kitten(), a_cat = purr_get_Animal(&world, cat());
    PURR_CHECK(dog.MARCHES == 1 && hen.MARCHES == 1);
    PURR_CHECK(a_cat.MARCHES == 2 && kitten.MARCHES == 2); // and once from the cat's own tree
    PURR_CHECK(dog.DID == 1 && hen.DID == 1);
    PURR_CHECK(a_cat.DID == 2 && kitten.DID == 2);
    PURR_CHECK(dog.RESTED == 1 && a_cat.RESTED == 1);
    PURR_CHECK(kitten.RESTED == 3);
    PURR_CHECK(hen.RESTED == 4);
    PURR_CHECK(dog.CALLED == 1 && a_cat.CALLED == 2 && kitten.CALLED == 2);
    PURR_CHECK(hen.CALLED == 0); // its rest failed, so the sequence stopped there
    PURR_CHECK(purr_get_Cat(&world, cat()).PURRS == 1);
    purr_world_free(&world);
}
