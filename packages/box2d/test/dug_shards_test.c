#include "game.h"
#include "purr/shards.h"
#include "purr_test.h"

#include <stdio.h>
#include <string.h>

// box2d/test/dug_shards.purr on the engine's orchestrator, its regions split at x = 0: what the crates on the right hear of
// the copies of the left's walls as their pieces are made again and go.

static purr_shards *shards;
static double now;

typedef struct things {
    Thing of[4]; // By id, on the shard that owns it
    int shard[4];
    int part[4]; // ...and the ids of the colliders it touched last and parted from, -1 for none
    int left[4];
} things;

static int id_of(const purr_world *w, const purr_entity e)
{
    return purr_has_Thing(w, e) ? purr_get_Thing(w, e).id : -1;
}

static things look(void)
{
    things t;
    memset(&t, 0, sizeof t);
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *w = purr_shards_world(shards, i);
        if (!w) continue;
        for (uint32_t index = 0; index < w->entities.next_unused; index++) {
            if (!w->entities.page[index >> PURR_ENTITY_PAGE_SHIFT]) {
                index |= (1u << PURR_ENTITY_PAGE_SHIFT) - 1u;
                continue;
            }
            const purr_entity e = purr_entity_in_slot(&w->entities, index);
            if (purr_entity_is_null(e) || !purr_has_Thing(w, e) || purr_has_purr_ghost(w, e)) continue;
            const Thing thing = purr_get_Thing(w, e);
            t.of[thing.id] = thing;
            t.shard[thing.id] = (int)i;
            t.part[thing.id] = id_of(w, thing.part);
            t.left[thing.id] = id_of(w, thing.left);
        }
    }
    return t;
}

static things step_to(const double until)
{
    while (now < until) {
        now += 1.0 / 120.0;
        purr_shards_update(shards, now);
    }
    const things t = look();
    for (int id = 1; id < 4; id += 2) {
        printf("    at %.2f: crate %d on shard %d touched %d (%d), parted %d (%d)\n", now, id, t.shard[id], t.of[id].touched, t.part[id], t.of[id].parted, t.left[id]);
    }
    return t;
}

PURR_TEST(box2d_pieces_across_a_border)
{
    now = 0;
    const purr_shards_desc d = {.game = &purr_game_api, .tick_rate = 60, .world = {{-40.0, -10.0, -40.0}, {40.0, 10.0, 40.0}},
                                .split = {2, 1, 1}};
    shards = purr_shards_create(&d, now);
    PURR_REQUIRE(shards != NULL);
    things t = step_to(1.9);
    PURR_CHECK(t.shard[0] == 1 && t.shard[2] == 1 && t.shard[1] == 2 && t.shard[3] == 2);
    for (int id = 1; id < 4; id += 2) PURR_CHECK(t.of[id].touched == 1 && t.of[id].parted == 0 && t.part[id] == id - 1);
    // The other piece of each wall is another
    t = step_to(2.8);
    for (int id = 1; id < 4; id += 2) PURR_CHECK(t.of[id].touched == 1 && t.of[id].parted == 0);
    // The lower one goes: the first crate is against the upper still, and the second against nothing
    t = step_to(3.4);
    PURR_CHECK(t.of[1].touched == 1 && t.of[1].parted == 0);
    PURR_CHECK(t.of[3].touched == 1 && t.of[3].parted == 1 && t.left[3] == 2);
    // ...and then there's no wall
    t = step_to(4.0);
    PURR_CHECK(t.of[1].touched == 1 && t.of[1].parted == 1 && t.left[1] == 0);
    PURR_CHECK(t.of[3].touched == 1 && t.of[3].parted == 1);
    purr_shards_destroy(shards);
    shards = NULL;
}
