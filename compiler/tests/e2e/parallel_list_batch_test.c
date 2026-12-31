#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"

static _Thread_local int32_t begun;
static _Thread_local int32_t marks;
int32_t batch_begin(const int32_t i) { begun = i; return i; }
int32_t batch_call(const int32_t i, const int32_t j) { return begun == i ? j : -1000000; }
int32_t batch_mark(const int32_t value) { (void)value; return ++marks; }

static void work(void *self, void (*run)(void *, uint32_t), void *context)
{
    (void)self;
    run(context, 0);
}

static Item item_at(const purr_world *w, const int32_t i)
{
    return *(const Item *)purr_list_read(&w->heap, w->Field.items, i, sizeof(Item));
}

static void reference(Item *next, const Item *was, const int32_t count, const float dt)
{
    for (int32_t i = 0; i < count; i++) {
        Item item = was[i];
        purr_float3 pull = {0};
        float ordered = 0.0f;
        for (int32_t j = 0; j < count; j++) {
            const Item other = was[j];
            const purr_float3 d = purr_sub_f3(other.position, item.position);
            const float r2 = purr_dot_f3(d, d) + 0.01f;
            pull = purr_add_f3(pull, purr_mul_f3(d, purr_f3_splat(other.mass / (r2 * purr_sqrt_f(r2)))));
            ordered += other.mass;
        }
        item.velocity = purr_add_f3(item.velocity, purr_mul_f3(pull, purr_f3_splat(dt)));
        item.root = purr_sqrt_f(item.seed);
        item.ordered = ordered;
        // Adding zero still matters for signed zero; keep the source's order.
        item.position = purr_add_f3(item.position, purr_mul_f3((purr_float3){0}, purr_f3_splat(dt)));
        item.divergent = 0;
        for (int32_t j = 0; j < count; j++) { j += i % 2; item.divergent += j; }
        item.bounded = 0;
        for (int32_t j = 0; j < i % 5; j++) item.bounded += j;
        item.calls = i + count * (count - 1) / 2;
        item.defaults = count * (count + 1) / 2;
        item.aggregateDefaults = 2 * count * (count + 1);
        next[i] = item;
    }
}

PURR_TEST(parallel_list_batches_keep_exact_order_bounds_calls_and_snapshots)
{
    // Empty/short lists, four lanes, task tails and elements across heap pages.
    const int32_t counts[] = {0, 1, 2, 3, 4, 7, 17, 321, 322, 337};
    for (uint32_t c = 0; c < sizeof counts / sizeof counts[0]; c++) {
        const int32_t count = counts[c];
        purr_world one = {0}, many = {0}, snapshot = {0};
        purr_world_init(&one, 1.0f / 60.0f);
        one.Field.count = count;
        purr_world_tick(&one);
        // The first three make reassociation of the reduction change its bits.
        purr_text_use(&one.heap, NULL);
        const float ordered[] = {1e20f, -1e20f, 1.0f};
        for (int32_t i = 0; i < count && i < 3; i++) {
            ((Item *)purr_list_at_mut(one.Field.items, i, sizeof(Item)))->mass = ordered[i];
        }
        // Exact sqrt for signed zero, positive infinity and subnormals,
        // without NaNs in the world hashes or reduction oracle.
        const uint32_t seeds[] = {0x80000000u, 0x7f800000u, 1u};
        for (int32_t i = 3; i < count && i < 6; i++) {
            Item *item = purr_list_at_mut(one.Field.items, i, sizeof(Item));
            memcpy(&item->seed, &seeds[i - 3], sizeof item->seed);
        }
        one.Field.run = true;
        purr_world_copy(&many, &one);
        purr_world_copy(&snapshot, &one);
        const uint64_t before = purr_world_hash(&snapshot);
        Item *was = malloc((size_t)(count ? count : 1) * sizeof *was);
        Item *next = malloc((size_t)(count ? count : 1) * sizeof *next);
        PURR_REQUIRE(was && next);
        for (int32_t i = 0; i < count; i++) was[i] = item_at(&one, i);
        const purr_jobs jobs = {NULL, 2u, work, NULL, NULL, NULL, NULL, NULL, false, NULL, NULL, NULL};
        for (int tick = 0; tick < 3; tick++) {
            reference(next, was, count, one.Time.dt);
            purr_world_tick(&one);
            purr_world_tick_on(&many, &jobs);
            PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
            PURR_CHECK(purr_world_hash(&snapshot) == before);
            for (int32_t i = 0; i < count; i++) {
                const Item got = item_at(&one, i);
                PURR_CHECK(memcmp(&got, &next[i], sizeof got) == 0);
            }
            memcpy(was, next, (size_t)count * sizeof *was);
        }
        free(next);
        free(was);
        purr_world_free(&snapshot);
        purr_world_free(&many);
        purr_world_free(&one);
    }
}

PURR_TEST(parallel_list_sqrt_keeps_nan_classification)
{
    // NaN payloads are not portable, so
    // check classification for NaN-producing inputs, and exact bits for
    // every other field. Include both full batches and partial task tails.
    const int32_t counts[] = {9, 321, 337};
    const uint32_t seeds[] = {0xff800000u, 0x7fc12345u, 0xbf800000u};
    for (uint32_t c = 0; c < sizeof counts / sizeof counts[0]; c++) {
        const int32_t count = counts[c];
        purr_world one = {0}, many = {0};
        purr_world_init(&one, 1.0f / 60.0f);
        one.Field.count = count;
        purr_world_tick(&one);
        purr_text_use(&one.heap, NULL);
        // Put special values in vector lanes and at the scalar tail too.
        const int32_t indices[] = {3, 4, count - 1};
        for (int i = 0; i < 3; i++) {
            Item *item = purr_list_at_mut(one.Field.items, indices[i], sizeof(Item));
            memcpy(&item->seed, &seeds[i], sizeof item->seed);
        }
        one.Field.run = true;
        purr_world_copy(&many, &one);
        Item *was = malloc((size_t)count * sizeof *was), *next = malloc((size_t)count * sizeof *next);
        PURR_REQUIRE(was && next);
        for (int32_t i = 0; i < count; i++) was[i] = item_at(&one, i);
        reference(next, was, count, one.Time.dt);
        const purr_jobs jobs = {NULL, 2u, work, NULL, NULL, NULL, NULL, NULL, false, NULL, NULL, NULL};
        purr_world_tick(&one);
        purr_world_tick_on(&many, &jobs);
        for (int32_t i = 0; i < count; i++) {
            Item a = item_at(&one, i), b = item_at(&many, i), want = next[i];
            if (want.root != want.root) {
                PURR_CHECK(a.root != a.root && b.root != b.root);
                a.root = b.root = want.root = 0.0f;
            }
            PURR_CHECK(memcmp(&a, &want, sizeof a) == 0 && memcmp(&b, &want, sizeof b) == 0);
        }
        free(next);
        free(was);
        purr_world_free(&many);
        purr_world_free(&one);
    }
}
