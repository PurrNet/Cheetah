// A pool that fills itself (compiler/csharp/tests/identity-active-pool, whose lowered Purr this is, with its
// objects.tprefab for what Unity's bake writes of the prefabs and identity_active_pool_scene.purr for the scene that
// holds the Armory). Every number below is Unity's, worked out by hand from the C#.
//
// The Gun's Start makes three Pellets, each turned off on the line after its Instantiate and set to speed 2, 3 and 4
// under `if (shot != null)`: Unity sends each its Awake and OnEnable as it is made, and its OnDisable as it is turned
// off, and holds its Start until it is first on. Each is off from the end of the tick the Gun started in, with its body
// out of the physics, and its speed is what the lines set (the turn among them doesn't stop them: they are what it is
// made with). A fourth, the spare, is kept in the lists and only then turned off, further from its Instantiate: its
// Start is held as theirs are, and its speed is the prefab's 1. At its fifth tick the Gun turns the first on: its
// OnEnable again, then its Start, its body back at the next step, and its Update from the next tick; the others stay as
// they were. At its eighth it turns every one off
// through its list of the objects, `for (int i = 0; i < pool.Count; i++) pool[i].SetActive(false);`. At its tenth it
// turns the second on, and at its eleventh it gives three back through `Return(GameObject obj)`, which asks
// `obj.activeSelf` and turns it off: every call hands an object the simulation keeps, so `obj` is that entity. Then
// through lambdas, each handed the objects of the list as a `foreach` is: at its twelfth it finds the first that is off
// and turns it on (`pool.Find(o => !o.activeSelf)`, what it finds an entity too), at its thirteenth it counts those on
// and, in tens, those off (`pool.Count(o => o.activeSelf) + 10 * pool.Where(o => !o.activeSelf).Count()`), pairs those
// on with their Shots (`pool.Zip(shots, (o, s) => o.activeSelf && s != null)`) and matches each object with those as it
// is (`pool.Join(pool, a => a.activeSelf, b => b.activeSelf, (a, b) => a)`), each lambda's object of `pool` an entity
// too, and at its fourteenth it turns every one off
// (`pool.ForEach(o => o.SetActive(false))`).

#include "game.h"
#include "purr_test.h"

// bridge.c
bool b3t_body_in(int64_t id);

static purr_world world;

// The Shots, in the order they were made
static int shots(purr_entity out[4])
{
    int n = 0;
    for (uint32_t i = 0; i < world.entities.next_unused && n < 4; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Shot(&world, e)) out[n++] = e;
    }
    return n;
}

static purr_entity shot_of_speed(const int speed)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_entity_alive(&world.entities, e) && purr_has_Shot(&world, e) && purr_get_Shot(&world, e).speed == speed) return e;
    }
    return (purr_entity){0};
}

static bool off(const purr_entity e)
{
    return purr_has_UnityEngine_InactiveSelf(&world, e) && purr_has_UnityEngine_Inactive(&world, e) && purr_has_Box3D_Off(&world, e)
        && !b3t_body_in(purr_get_Box3D_Body(&world, e).id);
}

static bool heard(const purr_entity e, const int awakes, const int enables, const int disables, const int starts)
{
    const Shot s = purr_get_Shot(&world, e);
    return s.awakes == awakes && s.enables == enables && s.disables == disables && s.starts == starts;
}

static Gun gun(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Gun(&world, e)) return purr_get_Gun(&world, e);
    }
    return (Gun){.ticks = -1};
}

static int gun_ticks(void)
{
    return gun().ticks;
}

PURR_TEST(identity_active_pool_made_off_with_its_sets_and_its_start_held)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_entity s[4];
    // The scene's Armory is made in the first tick, and its Gun starts as it is: the pool is there, off, once a tick
    // has passed with the Gun in it
    for (int t = 0; t < 10 && shots(s) < 4; t++) purr_world_tick(&world);
    PURR_REQUIRE(shots(s) == 4);
    purr_world_tick(&world);
    for (int i = 0; i < 4; i++) {
        PURR_CHECK(off(s[i]));
        PURR_CHECK(purr_get_Shot(&world, s[i]).speed == (i < 3 ? 2 + i : 1));
        PURR_CHECK(heard(s[i], 1, 1, 1, 0));
        PURR_CHECK(purr_has_UnityEngine_Unstarted(&world, s[i]) && !purr_has_UnityEngine_Unawoken(&world, s[i]));
    }
    // The Gun's fifth tick turns the first on: on from the end of it, its Start sent, its Update from the next
    while (gun_ticks() < 5) purr_world_tick(&world);
    PURR_CHECK(!purr_has_UnityEngine_Inactive(&world, s[0]) && !purr_has_Box3D_Off(&world, s[0]) && !purr_has_UnityEngine_Unstarted(&world, s[0]));
    PURR_CHECK(heard(s[0], 1, 2, 1, 1) && purr_get_Shot(&world, s[0]).updates == 0);
    for (int i = 1; i < 3; i++) PURR_CHECK(off(s[i]) && heard(s[i], 1, 1, 1, 0));
    // ...its body back in the physics at the next step
    while (gun_ticks() < 7) purr_world_tick(&world);
    PURR_CHECK(b3t_body_in(purr_get_Box3D_Body(&world, s[0]).id));
    PURR_CHECK(heard(s[0], 1, 2, 1, 1) && purr_get_Shot(&world, s[0]).updates == 2);
    for (int i = 1; i < 4; i++) PURR_CHECK(off(s[i]) && heard(s[i], 1, 1, 1, 0) && purr_get_Shot(&world, s[i]).updates == 0);
    // The eighth turns every one off through the list of objects (`for (...) pool[i].SetActive(false);`): the first
    // hears its OnDisable, off from the end of the tick, with its Update of that tick run; the two already off hear
    // nothing; its body is out at the next step
    purr_world_tick(&world);
    PURR_CHECK(purr_has_UnityEngine_Inactive(&world, s[0]) && purr_has_Box3D_Off(&world, s[0]));
    PURR_CHECK(heard(s[0], 1, 2, 2, 1) && purr_get_Shot(&world, s[0]).updates == 3);
    for (int i = 1; i < 3; i++) PURR_CHECK(off(s[i]) && heard(s[i], 1, 1, 1, 0));
    purr_world_tick(&world);
    PURR_CHECK(off(s[0]) && purr_get_Shot(&world, s[0]).updates == 3);
    // The tenth turns the second on: its OnEnable again and its Start
    while (gun_ticks() < 10) purr_world_tick(&world);
    PURR_CHECK(!purr_has_UnityEngine_Inactive(&world, s[1]) && heard(s[1], 1, 2, 1, 1) && gun().returned == 0);
    // The eleventh gives back the second (on: turned off, its OnDisable, counted), the third and the first, through its
    // Shot's `gameObject` (both off: `Return` returns at its first line)
    purr_world_tick(&world);
    PURR_CHECK(gun_ticks() == 11 && gun().returned == 1);
    PURR_CHECK(purr_has_UnityEngine_InactiveSelf(&world, s[1]) && purr_has_UnityEngine_Inactive(&world, s[1]) && purr_has_Box3D_Off(&world, s[1]));
    PURR_CHECK(heard(s[1], 1, 2, 2, 1) && purr_get_Shot(&world, s[1]).updates == 1);
    PURR_CHECK(off(s[2]) && heard(s[2], 1, 1, 1, 0));
    PURR_CHECK(off(s[0]) && heard(s[0], 1, 2, 2, 1));
    // ...its body out at the next step; the spare, never turned on, is off with its Start still held
    purr_world_tick(&world);
    PURR_CHECK(off(s[1]) && purr_get_Shot(&world, s[1]).updates == 1);
    PURR_CHECK(off(s[3]) && heard(s[3], 1, 1, 1, 0) && purr_has_UnityEngine_Unstarted(&world, s[3]) && purr_get_Shot(&world, s[3]).updates == 0);
    // That twelfth tick found the first that is off, the first, and turned it on: its OnEnable again, its Start run
    // already
    PURR_CHECK(gun_ticks() == 12 && !purr_has_UnityEngine_Inactive(&world, s[0]) && heard(s[0], 1, 3, 2, 1));
    // The thirteenth counts it, the one on, and the three off; pairs it, through Zip, with its Shot (the one on with a
    // Shot); and matches each object with those as it is, through Join on whether each is on (one on with itself, and
    // each of the three off with each of them: 1 + 9)
    purr_world_tick(&world);
    PURR_CHECK(gun_ticks() == 13 && gun().seenOn == 31);
    PURR_CHECK(gun().paired == 1 && gun().matched == 10);
    // The fourteenth turns every one off: it hears its OnDisable, the others, off already, nothing
    purr_world_tick(&world);
    PURR_CHECK(gun_ticks() == 14 && purr_has_UnityEngine_Inactive(&world, s[0]) && heard(s[0], 1, 3, 3, 1));
    PURR_CHECK(heard(s[1], 1, 2, 2, 1) && heard(s[2], 1, 1, 1, 0) && heard(s[3], 1, 1, 1, 0));
    // The fifteenth makes one from a prefab saved off and turns it on at once: it wakes, is enabled and starts, each once
    purr_world_tick(&world);
    const purr_entity sleeper = shot_of_speed(9);
    PURR_REQUIRE(purr_entity_alive(&world.entities, sleeper));
    PURR_CHECK(gun_ticks() == 15 && !purr_has_UnityEngine_Inactive(&world, sleeper) && heard(sleeper, 1, 1, 0, 1));
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(heard(sleeper, 1, 1, 0, 1) && purr_get_Shot(&world, sleeper).updates == 2);
    purr_world_free(&world);
}
