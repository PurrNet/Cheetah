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

PURR_TEST(generics_infer_or_take_type_arguments)
{
    start();
    const Results *r = &world.Results;
    PURR_CHECK(r->bigInt == 7);
    PURR_CHECK(r->bigFloat == 2.0f); // Max<float>(2, 1.5): the int converts to the float written in <>
    PURR_CHECK(r->converted == 4.0f); // Convert<int, Holder>: U only from <>
    PURR_CHECK(r->bucketTotal == 3);  // K and V from Map<K, List<V>>
    PURR_CHECK(r->depth == 5);        // Recursion through its own instantiation
    PURR_CHECK(r->emptyIsNull);
    PURR_CHECK(r->first == 9);
}

PURR_TEST(generics_of_two_kinds_of_entity_are_two)
{
    start();
    const Results *r = &world.Results;
    PURR_CHECK(r->keptPile);
    PURR_CHECK(r->keptCard);
    PURR_CHECK(r->namedBoth);
}

PURR_TEST(generics_plain_function_wins_over_generic)
{
    start();
    const Results *r = &world.Results;
    PURR_CHECK(said(r->plainPick, "plain"));
    PURR_CHECK(said(r->genericPick, "generic"));
}

PURR_TEST(generics_has_writes_only_the_fields_a_type_has)
{
    start();
    const Results *r = &world.Results;
    PURR_CHECK(r->cornerCount == 2);
    PURR_CHECK(r->dotCount == 2);
    const Corner *c = purr_list_at(r->corners, 1, sizeof(Corner));
    PURR_CHECK(c->position.x == 2 && c->position.y == 4 && c->position.z == 6);
    PURR_CHECK(c->normal.y == 1);
    const Dot *d = purr_list_at(r->dots, 0, sizeof(Dot));
    PURR_CHECK(d->position.x == 4 && d->position.y == 5); // A float2 position takes x and y
    PURR_CHECK(d->tag == 7);                              // Its other field keeps its default
}
