// Unity's tags and its searches of the scene, for a game written in C# (compiler/csharp/tests/identity-tags, whose
// lowered Purr this is). A tag is a component an entity has (one for each tag the code names), `tag = "..."` takes
// every other off and gives the one, and a search (`FindGameObjectsWithTag`, `FindObjectOfType<T>()`) is a query,
// the first of one the first in the order the simulation keeps its entities. Every number below is worked out by
// hand from the C#, with the one thing that differs from Unity: a tag given is the object's from the end of the tick
// (as a component added is), where Unity's next line sees it already.
//
// The scene: three units made with 3, 1 and 0 health at (3, 0, 0), (0, 4, 0) and (0, 0, 5), a hero, a seeker at the
// origin and an "odd" one. A tick's methods run in this order: Hero.Update, Odd.Update, Seeker.Update, Game.Count,
// Unit.Update (the order of their files), so the seeker and the count read each unit as the tick before left it.
//
// A unit calls itself "Enemy" as it is made (`Awake`), which every `Start` and the first `Update` see. It loses a
// health a tick while it is no "Dead" one, and with none left calls itself "Dead", which it is from the tick after:
//
//   health after tick   1  2  3  4  5 ...
//   made with 3         2  1  0  0  0        "Enemy" through tick 4 (asked 4 times), "Dead" from tick 5
//   made with 1         0  0  0  0  0        "Enemy" through tick 2 (asked twice), "Dead" from tick 3
//   made with none      0  0  0  0  0        "Enemy" in tick 1 (asked once), "Dead" from tick 2
//
// In tick 5 the seeker calls the hero "Untagged", and in tick 7 it calls the unit its search found first "Player":
// from tick 8 that unit is no "Dead" one, and its count of dead ticks stops.

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The scene is made in the first tick, and everything in it has run once by the end of it
static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_tick(&world);
}

#define FIND(type) \
    static uint32_t all_##type(purr_entity *found, const uint32_t room) \
    { \
        uint32_t count = 0; \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) { \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (!purr_has_##type(&world, e)) continue; \
            if (count < room) found[count] = e; \
            count++; \
        } \
        return count; \
    }

FIND(Unit)
FIND(Hero)
FIND(Seeker)
FIND(Odd)

// The tags the game's code names, in the order of their names. "Boss" is asked about and given by no code, so no
// entity here ever has it (in Unity the build gives it to the objects under the tag); the others are given by code,
// and kept in their entities' rows ([Sparse]), which nothing below can tell from a component that moves its entity.
enum { TAG_2ND, TAG_BOSS, TAG_DEAD, TAG_ENEMY, TAG_PLAYER, TAG_PLAYER_1, TAG_UNTAGGED, TAG_HIDDEN, TAG_EVENT, TAGS };

// Which tags an entity has, a bit for each: an object has one tag, so one bit at most
static uint32_t tags_of(const purr_entity e)
{
    uint32_t tags = 0;
    if (purr_has_UnityEngine_Tags__0032nd(&world, e)) tags |= 1u << TAG_2ND;
    if (purr_has_UnityEngine_Tags_Boss(&world, e)) tags |= 1u << TAG_BOSS;
    if (purr_has_UnityEngine_Tags_Dead(&world, e)) tags |= 1u << TAG_DEAD;
    if (purr_has_UnityEngine_Tags_Enemy(&world, e)) tags |= 1u << TAG_ENEMY;
    if (purr_has_UnityEngine_Tags_Player(&world, e)) tags |= 1u << TAG_PLAYER;
    if (purr_has_UnityEngine_Tags_Player_00201(&world, e)) tags |= 1u << TAG_PLAYER_1;
    if (purr_has_UnityEngine_Tags_Untagged(&world, e)) tags |= 1u << TAG_UNTAGGED;
    if (purr_has_UnityEngine_Tags___hidden__(&world, e)) tags |= 1u << TAG_HIDDEN;
    if (purr_has_UnityEngine_Tags__0065vent(&world, e)) tags |= 1u << TAG_EVENT;
    return tags;
}

// The three units by what they were made with: the one at (3, 0, 0) with 3 health, at (0, 4, 0) with 1, at (0, 0, 5)
// with none
static bool units(purr_entity by_health[3])
{
    purr_entity found[3] = {0};
    if (all_Unit(found, 3) != 3) return false;
    bool seen[3] = {false, false, false};
    for (int i = 0; i < 3; i++) {
        const purr_float3 at = purr_get_Transform(&world, found[i]).localPosition;
        const int which = at.x == 3.0f ? 0 : at.y == 4.0f ? 1 : at.z == 5.0f ? 2 : -1;
        if (which < 0 || seen[which]) return false;
        seen[which] = true;
        by_health[which] = found[i];
    }
    return true;
}

// The ticks a unit has been asked for "Dead" and was: none while it is an "Enemy" (through tick `last`), then one a
// tick, and no more once another tag is its own (the one the seeker calls "Player" in tick 7, which it is from 8)
static int32_t dead_for(const int tick, const int last, const bool renamed)
{
    const int until = renamed && tick > 7 ? 7 : tick;
    return until > last ? until - last : 0;
}

// What everything holds after each of nine ticks
PURR_TEST(identity_tags_run_every_tick_by_hand)
{
    start();
    purr_entity unit[3] = {0}, hero = {0}, seeker = {0}, odd = {0};
    PURR_CHECK(units(unit));
    PURR_CHECK(all_Hero(&hero, 1) == 1 && all_Seeker(&seeker, 1) == 1 && all_Odd(&odd, 1) == 1);

    // `Start`, which ran once every `Awake` had: the tags given there are found by it. The searches for one object
    // give the first in the simulation's order, the same one whichever way it is asked
    const Seeker began = purr_get_Seeker(&world, seeker);
    PURR_CHECK(purr_entity_equal(began.hero, hero) && purr_entity_equal(began.heroAt, hero) && purr_entity_equal(began.any, hero));
    PURR_CHECK(purr_entity_equal(began.first, began.firstBy));
    int first = -1;
    for (int i = 0; i < 3; i++) if (purr_entity_equal(began.first, unit[i])) first = i;
    PURR_CHECK(first >= 0);
    // Nothing fills the Inspector's field here: it is no object
    PURR_CHECK(purr_entity_is_null(began.marker));

    // The last tick each unit is an "Enemy" in: the one in which it has no health as its `Update` starts
    static const int last_enemy[3] = {4, 2, 1};
    static const int32_t health_made[3] = {3, 1, 0};
    for (int tick = 1; tick <= 9; tick++) {
        if (tick > 1) purr_world_tick(&world);
        int enemies = 0, dead = 0; // As this tick's methods found them: what the tick before left
        int32_t health_before = 0;
        float farthest = 0.0f;
        static const float distance[3] = {3.0f, 4.0f, 5.0f};
        for (int i = 0; i < 3; i++) {
            const Unit u = purr_get_Unit(&world, unit[i]);
            const bool renamed = i == first;
            PURR_CHECK(u.health == (health_made[i] > tick ? health_made[i] - tick : 0));
            PURR_CHECK(u.asked == (tick < last_enemy[i] ? tick : last_enemy[i]));
            PURR_CHECK(u.deadFor == dead_for(tick, last_enemy[i], renamed));
            // Its one tag, after this tick: "Enemy", then "Dead", and "Player" for the one renamed in tick 7
            const uint32_t want = renamed && tick >= 7 ? 1u << TAG_PLAYER : tick >= last_enemy[i] ? 1u << TAG_DEAD : 1u << TAG_ENEMY;
            PURR_CHECK(tags_of(unit[i]) == want);
            const bool was_enemy = tick <= last_enemy[i], was_player = renamed && tick > 7;
            if (was_enemy) {
                enemies++;
                if (distance[i] > farthest) farthest = distance[i];
            } else if (!was_player) {
                dead++;
            }
            health_before += health_made[i] > tick - 1 ? health_made[i] - (tick - 1) : 0;
        }

        // The seeker's searches, each tick: the enemies that are no dead ones and the farthest of them, the dead as
        // a list, every unit's health, how many units, the heroes (the hero's id, 7, and one for each "Player")
        const Seeker s = purr_get_Seeker(&world, seeker);
        PURR_CHECK(s.ticks == tick);
        PURR_CHECK(s.alive == enemies);
        PURR_CHECK(s.far == farthest);
        PURR_CHECK(s.dead == dead);
        PURR_CHECK(s.health == health_before);
        PURR_CHECK(s.units == 3);
        // The hero is a "Player" through tick 5 (100 more while its tag says so, asked of its Transform and of its
        // GameObject); in ticks 6 and 7 nothing is; from 8 the renamed unit is
        PURR_CHECK(s.heroes == (tick <= 5 ? 108 : tick <= 7 ? 7 : 8));
        PURR_CHECK(s.firsts == (tick > 7 ? tick - 7 : 0));
        // No object has no tag: neither test of `marker` is ever true (Unity throws there)
        PURR_CHECK(s.marked == 0);
        // The first of the list of them all is the one the search for one gave, every tick
        PURR_CHECK(s.same == tick);

        // A static method's searches, once a tick
        PURR_CHECK(world.Totals.units == 3);
        PURR_CHECK(world.Totals.enemies == enemies);
        PURR_CHECK(world.Totals.firstHealth == (health_made[first] > tick - 1 ? health_made[first] - (tick - 1) : 0));

        // The hero: "Player" until the seeker calls it "Untagged" in tick 5. Its coroutine asks for an "Enemy" as
        // each tick ends, once the tick's changes are made, and the last enemy calls itself "Dead" in tick 4
        const Hero h = purr_get_Hero(&world, hero);
        PURR_CHECK(h.age == tick);
        PURR_CHECK(h.clearAt == (tick >= 4 ? 4 : 0));
        PURR_CHECK(tags_of(hero) == (tick >= 5 ? 1u << TAG_UNTAGGED : 1u << TAG_PLAYER));

        // The odd one gives itself a tag a tick and asks for each: one it was given the tick before is its own, and
        // the one before that is gone. Made by code, it had none at all in tick 1, not Unity's "Untagged"
        const Odd o = purr_get_Odd(&world, odd);
        static const int32_t seen[9] = {0, 1, 11, 111, 1111, 11111, 21111, 31111, 41111};
        static const int given[9] = {TAG_PLAYER_1, TAG_2ND, TAG_HIDDEN, TAG_EVENT, TAG_UNTAGGED, TAG_UNTAGGED, TAG_UNTAGGED,
                                     TAG_UNTAGGED, TAG_UNTAGGED};
        PURR_CHECK(o.step == tick);
        PURR_CHECK(o.seen == seen[tick - 1]);
        PURR_CHECK(tags_of(odd) == 1u << given[tick - 1]);
        // Its `Start` waits a tick and counts the units (3) and a "Player" (10), waits another and counts the dead
        // as tick 3 ends (two)
        PURR_CHECK(o.late == (tick >= 3 ? 213 : tick == 2 ? 13 : 0));
        // The seeker has no tag: nothing gave it one
        PURR_CHECK(tags_of(seeker) == 0);
    }
    purr_world_free(&world);
}
