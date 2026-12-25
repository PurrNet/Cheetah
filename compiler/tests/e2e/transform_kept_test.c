// An entity keeps the Transform its prefab offers only where code can reach it (transform_kept.purr, and its
// prefabs in transform_kept.tprefab, which say what reaches each). This file is built with the game twice: as
// purrc makes it, and with every offered Transform kept (PURR_TRANSFORM_KEPT_ALL, purrc --keep-transforms).
// Each build checks which entities have a Transform, and that its world on threads is one thread's; and each
// prints, tick by tick, every other component of every entity, the singletons and the Transforms the rule keeps,
// as `transformkept` lines, which purrc_transform_kept_same compares: they are the same bits in both.

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_TRANSFORM_KEPT_THREADS
#include "purr/platform.h"
#ifndef PURR_TRANSFORM_KEPT_ALL
#include "purr/migrate.h"

extern const purr_layout purr_game_layout; // The build as purrc makes it describes its layout (LAYOUT)
#endif
#endif

#define TICKS 24
#define EACH 96 // Of every prefab, as Setup makes them

// The world's hash once TICKS ticks have run, on every platform: with every offered Transform kept, and with those
// nothing reaches gone
#ifdef PURR_TRANSFORM_KEPT_ALL
#define HASH UINT64_C(0x8469220f7deeecfb)
#else
#define HASH UINT64_C(0x54d50dad0dc31180)
#endif

static uint64_t mix(uint64_t h, const void *bytes, const size_t size)
{
    const uint8_t *b = bytes;
    for (size_t i = 0; i < size; i++) h = (h ^ b[i]) * UINT64_C(0x100000001b3);
    return h;
}

#define MIX(h, value) ((h) = mix((h), &(value), sizeof(value)))

static uint64_t mix_entity(uint64_t h, const purr_entity e)
{
    MIX(h, e.birth);
    MIX(h, e.lineage);
    return h;
}

static uint64_t mix_float3(uint64_t h, const purr_float3 v)
{
    MIX(h, v.x);
    MIX(h, v.y);
    MIX(h, v.z);
    return h;
}

static uint64_t mix_transform(uint64_t h, const purr_world *w, const purr_entity e)
{
    const Transform t = purr_get_Transform(w, e);
    h = mix_float3(h, t.localPosition);
    MIX(h, t.localRotation.value.x);
    MIX(h, t.localRotation.value.y);
    MIX(h, t.localRotation.value.z);
    MIX(h, t.localRotation.value.w);
    return mix_float3(h, t.localScale);
}

static purr_entity listed(const purr_world *w, const purr_list list, const int32_t i)
{
    const purr_entity *e = purr_list_read(&w->heap, list, i, sizeof(purr_entity));
    return e ? *e : (purr_entity){0};
}

// Every entity there is, in the order of their identities: each one's identity, which components it has but for
// Transform, and every field of them. An entity's identity and its order are no component's, so this is the same
// in a build whose archetypes are others.
static uint64_t rest(const purr_world *w, uint32_t *entities)
{
    uint64_t h = UINT64_C(0xcbf29ce484222325);
    const purr_entity *all = purr_entities_ordered(&w->entities, entities);
    for (uint32_t i = 0; i < *entities; i++) {
        const purr_entity e = all[i];
        h = mix_entity(h, e);
        uint32_t has = 0;
        if (purr_has_Health(w, e)) {
            const Health v = purr_get_Health(w, e);
            has |= 1u;
            MIX(h, v.id);
            MIX(h, v.hp);
        }
        if (purr_has_Mover(w, e)) {
            const Mover v = purr_get_Mover(w, e);
            has |= 2u;
            h = mix_float3(mix_float3(h, v.velocity), v.at);
            MIX(h, v.work);
        }
        if (purr_has_Dice(w, e)) {
            const Dice v = purr_get_Dice(w, e);
            has |= 4u;
            MIX(h, v.random.state);
            MIX(h, v.roll);
            MIX(h, v.rolls);
        }
        if (purr_has_Linked(w, e)) {
            const Linked v = purr_get_Linked(w, e);
            has |= 8u;
            h = mix_entity(mix_entity(h, v.other), v.above);
            MIX(h, v.seen);
        }
        if (purr_has_Stunned(w, e)) {
            const Stunned v = purr_get_Stunned(w, e);
            has |= 16u;
            MIX(h, v.left);
        }
        if (purr_has_Laying(w, e)) {
            const Laying v = purr_get_Laying(w, e);
            has |= 32u;
            MIX(h, v.id);
            MIX(h, v.laid);
        }
        if (purr_has_Shell(w, e)) {
            const Shell v = purr_get_Shell(w, e);
            has |= 64u;
            MIX(h, v.age);
        }
        if (purr_has_Watched(w, e)) {
            const Watched v = purr_get_Watched(w, e);
            const uint8_t reached = v.has ? 1u : 0u;
            has |= 128u;
            h = mix_float3(h, v.at);
            MIX(h, reached);
        }
        if (purr_has_Aimed(w, e)) has |= 256u;
        if (purr_has_Parts(w, e)) {
            const Parts v = purr_get_Parts(w, e);
            has |= 512u;
            h = mix_entity(mix_entity(mix_entity(h, v.first), v.second), v.third);
        }
        if (purr_has_Main(w, e)) has |= 1024u;
        if (purr_has_Adrift(w, e)) {
            const Adrift v = purr_get_Adrift(w, e);
            has |= 2048u;
            h = mix_float3(h, v.at); // Its position, which is its localPosition: nothing is above it
        }
        MIX(h, has);
    }
    return h;
}

// The singletons: the ledger's counts and its list, and how many the roster holds
static uint64_t singletons(const purr_world *w)
{
    uint64_t h = UINT64_C(0xcbf29ce484222325);
    purr_text_use((purr_heaps *)&w->heap, NULL); // A list's count is read through the heaps in use: this world's
    const Ledger *l = &w->Ledger;
    MIX(h, l->order);
    MIX(h, l->aimed);
    MIX(h, l->linked);
    MIX(h, l->laid);
    MIX(h, l->broken);
    MIX(h, l->hatched);
    MIX(h, l->stunned);
    const int32_t rolls = purr_list_count(l->rolls);
    MIX(h, rolls);
    for (int32_t i = 0; i < rolls; i++) {
        const int32_t *roll = purr_list_read(&w->heap, l->rolls, i, sizeof *roll);
        if (roll) MIX(h, *roll);
    }
    const purr_list lists[] = {w->Roster.rocks, w->Roster.walkers, w->Roster.carts, w->Roster.towers, w->Roster.targets,
                               w->Roster.nests, w->Roster.docks, w->Roster.buoys, w->Roster.signposts, w->Roster.spare,
                               w->Roster.plain, w->Roster.placed, w->Roster.given};
    for (size_t k = 0; k < sizeof lists / sizeof lists[0]; k++) {
        const int32_t count = purr_list_count(lists[k]);
        MIX(h, count);
        for (int32_t i = 0; i < count; i++) h = mix_entity(h, listed(w, lists[k], i));
    }
    return h;
}

// One entity of those the rule says something of. `reached` is whether code can reach its Transform: it has one
// then, in both builds, and its bits go into `kept`; one nothing reaches has none, unless every one is kept.
// `own` is one no prefab offered: the entity's as it was spawned, in both builds.
typedef struct census {
    uint64_t kept;
    int reached, unreached, own;
} census;

static void count(census *c, const purr_world *w, const purr_entity e, const bool reached)
{
    if (!purr_entity_alive(&w->entities, e)) return;
    if (reached) {
        c->reached++;
        PURR_CHECK(purr_has_Transform(w, e));
        if (purr_has_Transform(w, e)) c->kept = mix_transform(mix_entity(c->kept, e), w, e);
        return;
    }
    c->unreached++;
#ifdef PURR_TRANSFORM_KEPT_ALL
    PURR_CHECK(purr_has_Transform(w, e));
#else
    PURR_CHECK(!purr_has_Transform(w, e));
#endif
}

// A prefab's roots and what's below each (Parts), by whether code reaches the root's, the first's, the second's
// and the third's
static void count_list(census *c, const purr_world *w, const purr_list list, const bool root, const bool first, const bool second,
                       const bool third)
{
    for (int32_t i = 0; i < purr_list_count(list); i++) {
        const purr_entity e = listed(w, list, i);
        if (!purr_entity_alive(&w->entities, e)) continue; // What was under it went with it
        const Parts parts = purr_get_Parts(w, e);
        count(c, w, e, root);
        if (!purr_entity_is_null(parts.first)) count(c, w, parts.first, first);
        if (!purr_entity_is_null(parts.second)) count(c, w, parts.second, second);
        if (!purr_entity_is_null(parts.third)) count(c, w, parts.third, third);
    }
}

// Which entities have a Transform, as transform_kept.tprefab says of each, and the bits of those that code reaches
static census counted(const purr_world *w)
{
    census c = {.kept = UINT64_C(0xcbf29ce484222325)};
    purr_text_use((purr_heaps *)&w->heap, NULL); // As singletons does
    const Roster *r = &w->Roster;
    count_list(&c, w, r->rocks, false, false, false, false);
    count_list(&c, w, r->walkers, true, false, false, false);    // Move takes the root's
    count_list(&c, w, r->carts, true, true, true, false);        // ...and the wheel's, under the axle, under the cart
    count_list(&c, w, r->towers, true, false, false, false);     // A World call on the tower
    count_list(&c, w, r->targets, true, false, false, false);    // A query
    count_list(&c, w, r->nests, false, false, false, false);
    count_list(&c, w, r->docks, true, false, false, false);      // A buoy is put under it, by the name its Spawn was given
    count_list(&c, w, r->buoys, true, false, false, false);
    count_list(&c, w, r->signposts, true, true, false, false);   // The sign's is its own, and goes by its post's
    count_list(&c, w, r->spare, false, false, false, false);     // The same prefab as the docks: another Spawn
    // The eggs: the ones a Spawn gave a Transform, and the rest, with a yolk under each
    uint32_t entities;
    const purr_entity *all = purr_entities_ordered(&w->entities, &entities);
    for (uint32_t i = 0; i < entities; i++) {
        if (!purr_has_Shell(w, all[i])) continue;
        bool given = false;
        for (int32_t k = 0; k < purr_list_count(r->given) && !given; k++) given = purr_entity_equal(listed(w, r->given, k), all[i]);
        count(&c, w, all[i], given);
        count(&c, w, purr_get_Parts(w, all[i]).first, false);
    }
    // No prefab's: none where it was spawned with none, its own where it was spawned with one
    for (int32_t i = 0; i < purr_list_count(r->plain); i++) {
        const purr_entity e = listed(w, r->plain, i);
        if (purr_entity_alive(&w->entities, e)) PURR_CHECK(!purr_has_Transform(w, e));
    }
    for (int32_t i = 0; i < purr_list_count(r->placed); i++) {
        const purr_entity e = listed(w, r->placed, i);
        if (!purr_entity_alive(&w->entities, e)) continue;
        c.own++;
        PURR_CHECK(purr_has_Transform(w, e));
        if (purr_has_Transform(w, e)) c.kept = mix_transform(mix_entity(c.kept, e), w, e);
    }
    return c;
}

// The world as bytes: its length, in memory the caller frees.
static uint8_t *packed(const purr_world *w, uint32_t *size)
{
    *size = purr_world_pack(w, NULL, 0);
    uint8_t *bytes = malloc(*size);
    if (bytes && purr_world_pack(w, bytes, *size) != *size) *size = 0;
    return bytes;
}

static bool same_bytes(const purr_world *a, const purr_world *b)
{
    uint32_t na, nb;
    uint8_t *x = packed(a, &na), *y = packed(b, &nb);
    const bool same = x && y && na && na == nb && memcmp(x, y, na) == 0;
    free(x);
    free(y);
    return same;
}

// What the two builds must agree on, tick by tick, and what each must find of its own entities
PURR_TEST(transform_kept_prints_everything_but_the_transforms_nothing_reaches)
{
    static purr_world world;
    purr_world_init(&world, 1.0f / 30.0f);
    int most_unreached = 0, most_reached = 0;
    for (int t = 0; t < TICKS; t++) {
        purr_world_tick(&world);
        uint32_t entities = 0;
        const uint64_t others = rest(&world, &entities);
        const census c = counted(&world);
        printf("transformkept %d entities %u rest %016" PRIx64 " singletons %016" PRIx64 " kept %016" PRIx64 " reached %d unreached %d own %d\n",
               t, entities, others, singletons(&world), c.kept, c.reached, c.unreached, c.own);
        if (c.unreached > most_unreached) most_unreached = c.unreached;
        if (c.reached > most_reached) most_reached = c.reached;
        if (t == 0) {
            // As Setup made them: of each prefab's entities, the ones code reaches and the ones it doesn't
            PURR_CHECK(purr_list_count(world.Roster.rocks) == EACH && purr_list_count(world.Roster.spare) == EACH);
            PURR_CHECK(c.reached == EACH * (1 + 3 + 1 + 1 + 1 + 1 + 2));
            PURR_CHECK(c.unreached == EACH * (2 + 1 + 1 + 1 + 1 + 2 + 1 + 1 + 1 + 2) + (EACH / 3) * 2); // ...and the first eggs, a yolk in each
            PURR_CHECK(c.own == EACH);
        }
    }
    // The match did what makes the order of its entities matter: eggs laid and hatched, things worn out and
    // destroyed with what was under them, components added and taken away
    const Ledger *l = &world.Ledger;
    PURR_CHECK(l->laid > EACH * 6 && l->hatched > EACH * 3 && l->broken > EACH && l->stunned > EACH && l->order != 0 && l->linked != 0);
    PURR_CHECK(purr_list_count(world.Roster.given) >= EACH);
    PURR_CHECK(most_reached >= EACH * 10 && most_unreached > EACH * 13);
    PURR_CHECK(purr_world_hash(&world) == HASH);
    if (purr_world_hash(&world) != HASH) printf("    hash %016" PRIx64 "\n", purr_world_hash(&world));
    purr_world_free(&world);
}

// A pool that's one thread saying it has eight: a round runs its work as thread 1 first, which takes every task
// there is, and then as the caller's.
static uint32_t rounds;

static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    work(context, 1);
    work(context, 0);
}

PURR_TEST(transform_kept_on_threads_is_one_threads)
{
    static purr_world one, eight, kept;
    purr_world_init(&one, 1.0f / 30.0f);
    purr_world_init(&eight, 1.0f / 30.0f);
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    rounds = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_copy(&kept, &eight); // Its pages are shared every tick, as a session's are
        purr_world_tick(&one);
        purr_world_tick_on(&eight, &fake);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&eight));
        PURR_CHECK(same_bytes(&one, &eight));
    }
    PURR_CHECK(rounds >= (uint32_t)TICKS); // Every tick was worth threads
    if (rounds < (uint32_t)TICKS) printf("    %u rounds\n", rounds);
    PURR_CHECK(purr_world_hash(&eight) == HASH);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&kept);
    purr_world_free(&eight);
    purr_world_free(&one);
}

// A world's bytes, and a delta from a snapshot of it, give the same world back, with the entities that have no
// Transform as they were; a snapshot rolled back to and run again is the world that went on
PURR_TEST(transform_kept_pack_and_delta_give_the_world_back)
{
    static purr_world world, snapshot, back, later, again;
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 9; i++) purr_world_tick(&world);
    const uint64_t hash = purr_world_hash(&world);
    uint32_t size;
    uint8_t *bytes = packed(&world, &size);
    PURR_REQUIRE(bytes != NULL && size);
    PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&back) == hash && same_bytes(&world, &back));
    uint32_t entities = 0, unpacked = 0;
    PURR_CHECK(rest(&world, &entities) == rest(&back, &unpacked) && entities == unpacked);
    PURR_CHECK(counted(&world).kept == counted(&back).kept);

    purr_world_copy(&snapshot, &world);
    for (int i = 0; i < 6; i++) purr_world_tick(&world);
    uint32_t delta_size = 0;
    uint8_t *delta = purr_world_pack_delta(&world, &snapshot, NULL, 0, &delta_size);
    PURR_REQUIRE(delta != NULL);
    PURR_REQUIRE(purr_world_unpack_delta(&later, &back, delta, delta_size)); // From the unpacked copy of the same base
    free(delta);
    PURR_CHECK(purr_world_hash(&later) == purr_world_hash(&world) && same_bytes(&world, &later));

    purr_world_copy(&again, &snapshot);
    for (int i = 0; i < 6; i++) purr_world_tick(&again);
    PURR_CHECK(purr_world_hash(&again) == purr_world_hash(&world) && same_bytes(&again, &world));
    for (int i = 0; i < 9; i++) {
        purr_world_tick(&world);
        purr_world_tick(&later);
    }
    PURR_CHECK(purr_world_hash(&later) == purr_world_hash(&world) && purr_world_hash(&world) == HASH); // TICKS ticks in all
    purr_world_free(&again);
    purr_world_free(&later);
    purr_world_free(&back);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}

#ifdef PURR_TRANSFORM_KEPT_THREADS
// On the platform's threads
PURR_TEST(transform_kept_on_the_pool_is_one_threads)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static purr_world one, many, kept;
    for (int attempt = 0; attempt < 3; attempt++) {
        purr_world_init(&one, 1.0f / 30.0f);
        purr_world_init(&many, 1.0f / 30.0f);
        for (int i = 0; i < TICKS; i++) {
            purr_world_copy(&kept, &many); // Its pages are shared every tick, as a session's are
            purr_world_tick(&one);
            purr_world_tick_on(&many, pool);
            PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
            PURR_CHECK(same_bytes(&one, &many));
        }
        PURR_CHECK(purr_world_hash(&many) == HASH);
        uint32_t entities = 0, pooled = 0;
        PURR_CHECK(rest(&one, &entities) == rest(&many, &pooled) && entities == pooled);
        purr_world_free(&kept);
        purr_world_free(&many);
        purr_world_free(&one);
    }
}
#endif

#if defined(PURR_TRANSFORM_KEPT_THREADS) && !defined(PURR_TRANSFORM_KEPT_ALL)
// A reload. The build's layout says of each entity a prefab
// offers a Transform whether it makes it with one and without: each once, in the order of the names. A world is
// carried over to a build that says the same, and to none whose code reaches other ones.
PURR_TEST(transform_kept_a_world_carries_to_a_build_that_keeps_the_same)
{
    static const purr_layout_offered expected[] = {
        {"Buoy", true, false},  {"Buoy.Bell", false, true},    {"Cart", true, false},           {"Cart.Axle", true, false},
        {"Cart.Axle.Wheel", true, false}, {"Cart.Tarp", false, true}, {"Dock", true, true},     {"Dock.Post", false, true},
        {"Egg", true, true},    {"Egg.Yolk", false, true},     {"Nest", false, true},           {"Nest.Twig", false, true},
        {"Rock", false, true},  {"Rock.Chip", false, true},    {"Signpost", true, false},       {"Signpost.Stone", false, true},
        {"Target", true, false}, {"Target.Ring", false, true}, {"Tower", true, false},          {"Tower.Flag", false, true},
        {"Walker", true, false}, {"Walker.Hat", false, true},
    };
    enum { COUNT = sizeof expected / sizeof *expected };
    const purr_layout *l = &purr_game_layout;
    PURR_REQUIRE(l->offered_count == COUNT);
    int rock = -1, walker = -1;
    for (int i = 0; i < COUNT; i++) {
        PURR_CHECK(strcmp(l->offered[i].name, expected[i].name) == 0);
        PURR_CHECK(l->offered[i].kept == expected[i].kept && l->offered[i].dropped == expected[i].dropped);
        if (strcmp(expected[i].name, "Rock") == 0) rock = i;
        if (strcmp(expected[i].name, "Walker") == 0) walker = i;
    }
    PURR_REQUIRE(rock >= 0 && walker >= 0);

    static purr_world world, back;
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 9; i++) purr_world_tick(&world);
    uint32_t size;
    uint8_t *bytes = packed(&world, &size);
    PURR_REQUIRE(bytes != NULL && size);
    void *carried = NULL;
    uint32_t carried_size = 0;
    purr_migration m;
    PURR_REQUIRE(purr_migrate_world(l, &l->match, bytes, size, l, &l->match, &carried, &carried_size, &m));
    PURR_REQUIRE(purr_world_unpack(&back, carried, carried_size));
    free(carried);
    uint32_t entities = 0, taken = 0;
    // Every entity, every other component of each, the singletons and the Transforms that are kept: as they were, and
    // as they go on. (Its bytes and its hash are another matter: a carry by name closes the holes destroyed entities
    // left in the tables.)
    PURR_CHECK(m.entities_dropped == 0 && m.tasks_dropped == 0);
    for (int i = 0; i < 7; i++) {
        PURR_CHECK(rest(&world, &entities) == rest(&back, &taken) && entities == taken);
        PURR_CHECK(singletons(&world) == singletons(&back));
        PURR_CHECK(counted(&world).kept == counted(&back).kept);
        purr_world_tick(&world);
        purr_world_tick(&back);
    }

    // The next build's code reaches the rocks' Transforms, which this world's rocks were made without
    purr_layout_offered other[COUNT];
    purr_layout next = *l;
    next.offered = other;
    memcpy(other, expected, sizeof expected);
    other[rock] = (purr_layout_offered){"Rock", true, false};
    PURR_CHECK(!purr_migrate_world(l, &l->match, bytes, size, &next, &next.match, &carried, &carried_size, &m));
    PURR_CHECK(carried == NULL && strstr(m.failed, "uses the Transform of Rock, but the old build's entities don't have one") != NULL);
    // ...or one more Spawn gives a rock a Transform of its own: this world's rocks are as the other Spawn makes them
    other[rock] = (purr_layout_offered){"Rock", true, true};
    PURR_CHECK(purr_migrate_world(l, &l->match, bytes, size, &next, &next.match, &carried, &carried_size, &m));
    free(carried);
    // ...or it no longer reaches the walkers', which this world's walkers have
    memcpy(other, expected, sizeof expected);
    other[walker] = (purr_layout_offered){"Walker", false, true};
    PURR_CHECK(!purr_migrate_world(l, &l->match, bytes, size, &next, &next.match, &carried, &carried_size, &m));
    PURR_CHECK(carried == NULL && strstr(m.failed, "doesn't use the Transform of Walker, but the old build's entities have one") != NULL);
    free(bytes);
    purr_world_free(&back);
    purr_world_free(&world);
}
#endif
