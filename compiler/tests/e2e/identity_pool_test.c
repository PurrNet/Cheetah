// Unity's objects in the simulation's collections, for a game written in C# (compiler/csharp/tests/identity-pool,
// whose lowered Purr this is, with its objects.tprefab for what Unity's bake writes of the prefabs and
// identity_pool_scene.purr for the scene that holds the pool). The corpus's ObjectPool keeps a Queue<GameObject> for
// each kind in a Dictionary<string, Queue<GameObject>> and a Dictionary<GameObject, string> from each object to its
// kind; the User takes orbs from it and gives them back, and keeps what it was given in a Stack and a HashSet.
//
// Worked out by hand from Unity's rules. The pool wakes with two orbs made under it and turned off, O1 then O2, in
// its queue in that order. Tick 2 takes O1 (on, at (2, 0, 0)), tick 3 gives it back (off, at the queue's end, after
// O2), tick 4 takes O2, tick 5 O1 again, tick 6 finds the queue empty and makes O3, and tick 7 gives back the last
// taken, O3, which the User's stack has on top.

#include "game.h"
#include "purr_test.h"

#include <math.h>
#include <string.h>

static purr_world world;

static bool user(User *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_User(&world, e)) continue;
        *out = purr_get_User(&world, e);
        return true;
    }
    return false;
}

// The orbs alive, in the order they were made
static int orbs(purr_entity out[8])
{
    int n = 0;
    for (uint32_t i = 0; i < world.entities.next_unused && n < 8; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_entity_alive(&world.entities, e) && purr_has_Orb(&world, e)) out[n++] = e;
    }
    return n;
}

static bool same(const purr_entity a, const purr_entity b)
{
    return memcmp(&a, &b, sizeof a) == 0;
}

static bool off(const purr_entity e)
{
    return purr_has_UnityEngine_InactiveSelf(&world, e);
}

PURR_TEST(identity_pool_takes_and_gives_back_in_the_queues_order)
{
    purr_world_init(&world, 1.0f / 30.0f);
    User u = {0};
    // The scene's pool and User are made as the first tick ends: the ticks until the User has run once count for nothing
    for (int i = 0; i < 4 && !(user(&u) && u.ticks == 1); i++) purr_world_tick(&world);
    PURR_REQUIRE(user(&u) && u.ticks == 1);
    purr_entity orb[8];
    PURR_REQUIRE(orbs(orb) == 2);
    const purr_entity o1 = orb[0], o2 = orb[1];
    PURR_CHECK(off(o1) && off(o2));
    PURR_CHECK(u.taken == 0 && u.different == 0);

    purr_world_tick(&world); // 2: takes O1
    PURR_REQUIRE(user(&u) && u.ticks == 2);
    PURR_CHECK(same(u.first, o1));
    PURR_CHECK(!off(o1) && off(o2));
    const purr_float3 at = purr_get_Transform(&world, o1).localPosition;
    PURR_CHECK(fabsf(at.x - 2) < 1e-5f && fabsf(at.y) < 1e-5f && fabsf(at.z) < 1e-5f);
    PURR_CHECK(u.taken == 1 && u.different == 1);

    purr_world_tick(&world); // 3: gives O1 back
    PURR_REQUIRE(user(&u) && u.ticks == 3);
    PURR_CHECK(same(u.last, o1) && off(o1));

    purr_world_tick(&world); // 4: takes O2, the queue's first
    PURR_REQUIRE(user(&u) && u.ticks == 4);
    PURR_CHECK(same(u.second, o2) && !off(o2));
    PURR_CHECK(u.taken == 2 && u.different == 2);

    purr_world_tick(&world); // 5: takes O1 again
    PURR_REQUIRE(user(&u) && u.ticks == 5);
    PURR_CHECK(same(u.third, o1) && !off(o1));
    PURR_CHECK(orbs(orb) == 2);

    purr_world_tick(&world); // 6: the queue is empty, so a third is made
    PURR_REQUIRE(user(&u) && u.ticks == 6);
    PURR_REQUIRE(orbs(orb) == 3);
    const purr_entity o3 = orb[2];
    PURR_CHECK(same(u.fourth, o3) && !off(o3));
    PURR_CHECK(u.taken == 4 && u.different == 3);

    purr_world_tick(&world); // 7: gives back the top of the User's stack, O3
    PURR_REQUIRE(user(&u) && u.ticks == 7);
    PURR_CHECK(same(u.last, o3) && off(o3));
    PURR_CHECK(!off(o1) && !off(o2));
    purr_world_free(&world);
}
