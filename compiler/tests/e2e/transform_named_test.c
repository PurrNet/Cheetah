// transform_named.purr, built as purrc makes it and with every offered Transform kept (PURR_TRANSFORM_NAMED_ALL,
// purrc --keep-transforms). Every place the game read is the same in both, and in the first the entities nothing
// reaches have no Transform.

#include <inttypes.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

#define EACH 40

static uint64_t mix(uint64_t h, const void *bytes, const size_t size)
{
    const uint8_t *b = bytes;
    for (size_t i = 0; i < size; i++) h = (h ^ b[i]) * UINT64_C(0x100000001b3);
    return h;
}

static uint64_t mix3(uint64_t h, const purr_float3 v)
{
    h = mix(h, &v.x, sizeof v.x);
    h = mix(h, &v.y, sizeof v.y);
    return mix(h, &v.z, sizeof v.z);
}

static bool near3(const purr_float3 v, const float x, const float y, const float z)
{
    const float e = 0.0001f;
    return v.x > x - e && v.x < x + e && v.y > y - e && v.y < y + e && v.z > z - e && v.z < z + e;
}

PURR_TEST(transform_named_reads_every_place_a_line_reaches)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 30.0f);
    uint64_t read = UINT64_C(0xcbf29ce484222325);
    uint32_t with = 0, entities = 0;
    for (int tick = 0; tick < 12; tick++) {
        purr_world_tick(&w);
        const purr_entity *all = purr_entities_ordered(&w.entities, &entities);
        with = 0;
        for (uint32_t i = 0; i < entities; i++) {
            const purr_entity e = all[i];
            with += purr_has_Transform(&w, e);
            if (purr_has_Spawner(&w, e)) read = mix3(read, purr_get_Spawner(&w, e).at);
            if (purr_has_Chaser(&w, e)) read = mix3(mix3(read, purr_get_Chaser(&w, e).at), purr_get_Chaser(&w, e).picked);
            if (purr_has_Patrol(&w, e)) {
                const Patrol p = purr_get_Patrol(&w, e);
                read = mix(mix3(read, p.at), &p.total, sizeof p.total);
                PURR_CHECK(p.total == 5.0f); // 1 + 4 + the guard's own 0: none of them left out
            }
            if (purr_has_Turret(&w, e)) {
                const Turret t = purr_get_Turret(&w, e);
                read = mix3(mix3(mix3(read, t.at), t.own), t.whole);
                PURR_CHECK(near3(t.at, 0, 6, 3) && near3(t.own, 0, 6, 0) && near3(t.whole, 0, 5, 0));
            }
            if (purr_has_Beacon(&w, e)) read = mix3(read, purr_get_Beacon(&w, e).at);
        }
        read = mix3(mix3(read, w.Seen.lamps), w.Seen.task);
        read = mix(read, &w.Seen.hp, sizeof w.Seen.hp);
        PURR_CHECK(near3(w.Seen.lamps, 0, 4.0f * EACH, 40.0f * EACH));
    }
    PURR_CHECK(near3(w.Seen.task, 6.0f * EACH, 1.0f * EACH, 0.5f * EACH)); // Each gate's lever, a task's reference
    PURR_CHECK(purr_list_count(w.Seen.made) == EACH);
    // The places read are the build's that keeps every Transform, bit for bit
    PURR_CHECK(read == UINT64_C(0x1538da8d5dee52ee));
    if (read != UINT64_C(0x1538da8d5dee52ee)) printf("    read %016" PRIx64 "\n", read);
    PURR_CHECK(entities == EACH * (6 + 6 + 4 + 5 + 2 + 3 + 3 + 1 + 2) + 1); // The eight prefabs', the crates' and the scene's
#ifdef PURR_TRANSFORM_NAMED_ALL
    PURR_CHECK(with == entities - 1u); // All but the scene's own
#else
    // In the order of the prefabs: the entities a line reaches, and those one of them is under
    PURR_CHECK(with == EACH * (4 + 4 + 3 + 3 + 1 + 2 + 2 + 0 + 1));
#endif
    purr_world_free(&w);
}
