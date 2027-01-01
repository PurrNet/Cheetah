#include "game.h"
#include "purr/shards.h"
#include "purr_test.h"

#include <stdio.h>
#include <stdlib.h>

#define TREES_IN_SHARDS
#include "world_trees.h"

// e2e/shards_trees.purr: the servers of a world of four shards. After each tick, every tree of every shard has to hold,
// and nothing may be two shards' own. Once it's calm, what a shard has copies of has to be as the shard that owns it has it.

enum { CALM = 480, PLAYERS = 4 };

static purr_shards *shards;
static uint64_t playing;
static uint32_t alive, copies, handed;

static void say(const char *what, const uint32_t shard, const purr_entity e)
{
    fprintf(stderr, "seed %llu, shard %u: %llu/%llu %s\n", (unsigned long long)playing, shard, (unsigned long long)e.birth, (unsigned long long)e.lineage, what);
}

static bool owned(const purr_world *w, const purr_entity e)
{
    return w && purr_entity_alive(&w->entities, e) && !purr_has_purr_ghost(w, e);
}

static bool trees_hold(void)
{
    const uint32_t count = purr_shards_count(shards);
    for (uint32_t i = 0; i < count; i++) {
        const purr_world *const w = purr_shards_world(shards, i);
        if (!w) continue;
        purr_entity who = {0};
        const char *const wrong = trees_wrong(w, &who);
        if (wrong) {
            say(wrong, i, who);
            return false;
        }
        for (uint32_t k = 0; k < purr_entity_slots_used(&w->entities); k++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, k);
            if (!owned(w, e)) continue;
            alive++;
            for (uint32_t j = i + 1u; j < count; j++) {
                if (!owned(purr_shards_world(shards, j), e)) continue;
                say("is another shard's own too", i, e);
                return false;
            }
        }
    }
    return true;
}

typedef struct near { // What one shard has for another
    uint32_t from, to, count;
    bool same;
} near;

static void each_near(void *context, const purr_entity root, const uint8_t *data, const uint32_t size)
{
    near *const n = context;
    const purr_world *const home = purr_shards_world(shards, n->from), *const w = purr_shards_world(shards, n->to);
    purr_reader r = {data, size, 0, false};
    for (uint32_t left = purr_read_u32(&r); left-- && n->same;) { // The tree: each one's size, then its handle first
        purr_reader one = {NULL, purr_read_u32(&r), 0, false};
        one.data = purr_read_bytes(&r, one.size);
        PURR_CHECK(one.data != NULL);
        purr_entity e;
        e.birth = purr_read_u64(&one);
        e.lineage = purr_read_u64(&one);
        n->count++;
        if (!purr_entity_alive(&w->entities, e) || purr_game_api.shards->pull(NULL, w, home, e, n->from) != 0) {
            say("isn't copied as it is", n->to, e);
            n->same = false;
        }
    }
    (void)root;
}

// What a shard's tree of an entity is there, against the same in another shard's world
static bool same_links(const purr_world *a, const purr_world *b)
{
    uint32_t n, m;
    tree_node *const x = tree_nodes(a, &n), *const y = tree_nodes(b, &m);
    bool same = true;
    for (uint32_t i = 0; i < n && same; i++) {
        const purr_entity e = purr_entity_in_slot(&a->entities, i);
        if (!purr_entity_alive(&a->entities, e) || !purr_has_purr_ghost(a, e) || !owned(b, e)) continue;
        const purr_hierarchy_node *const u = &x[i].links, *const v = &y[tree_slot(b, e, m)].links;
        same = purr_entity_equal(u->parent, v->parent) && purr_entity_equal(u->first, v->first)
            && purr_entity_equal(u->next, v->next) && purr_entity_equal(u->previous, v->previous);
    }
    free(x);
    free(y);
    return same;
}

static bool copies_are_right(void)
{
    const purr_shard_game *const api = purr_game_api.shards;
    const uint32_t count = purr_shards_count(shards);
    for (uint32_t to = 1; to < count; to++) {
        const purr_world *const w = purr_shards_world(shards, to);
        purr_shard_box box;
        if (!w || !purr_shards_region(shards, to, &box)) continue;
        for (uint32_t k = 0; k < 3u; k++) {
            box.lo[k] -= api->range;
            box.hi[k] += api->range;
        }
        uint32_t has = 0;
        for (uint32_t k = 0; k < purr_entity_slots_used(&w->entities); k++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, k);
            has += purr_entity_alive(&w->entities, e) && purr_has_purr_ghost(w, e);
        }
        near n = {.to = to, .same = true};
        for (n.from = 0; n.from < count; n.from++) {
            const purr_world *const home = purr_shards_world(shards, n.from);
            if (n.from == to || !home) continue;
            api->border(home, &box, each_near, &n);
            if (!same_links(w, home)) {
                fprintf(stderr, "seed %llu: shard %u has trees of %u's otherwise\n", (unsigned long long)playing, to, n.from);
                n.same = false;
            }
        }
        if (!n.same) return false;
        if (has != n.count) {
            fprintf(stderr, "seed %llu: shard %u has %u copies, and %u are for it\n", (unsigned long long)playing, to, has, n.count);
            return false;
        }
        copies += has;
    }
    return true;
}

static void play(const uint64_t seed, const uint32_t ticks)
{
    playing = seed;
    double now = 0.0;
    shards = purr_shards_create(&(purr_shards_desc){.game = &purr_game_api, .tick_rate = 60, .world = {{-40, -40, 0}, {40, 40, 0}},
                                                    .split = {2, 2, 1}, .seed = (uint32_t)seed}, now);
    PURR_REQUIRE(shards != NULL);
    for (uint32_t tick = 0; tick < ticks; tick++) {
        now += 1.0 / 60.0;
        if (tick >= 20u && tick < 20u + PLAYERS) purr_shards_player(shards, purr_player_from_index((int32_t)tick - 20), true);
        purr_shards_update(shards, now);
        PURR_REQUIRE(trees_hold());
        if (tick % CALM == CALM - 10u) PURR_REQUIRE(copies_are_right());
    }
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *const w = purr_shards_world(shards, i);
        if (w) handed += (uint32_t)w->purr_shard_state.moves;
    }
    purr_shards_destroy(shards);
}

PURR_TEST(shards_keep_each_tree_whole)
{
    alive = copies = handed = 0;
    const char *const from = getenv("PURR_SHARDS_TREES_FROM"), *const many = getenv("PURR_SHARDS_TREES_SEEDS");
    const uint64_t first = from ? strtoull(from, NULL, 10) : 1u, seeds = many ? strtoull(many, NULL, 10) : 4u;
    for (uint64_t seed = first; seed < first + seeds; seed++) play(seed, 2u * CALM);
    PURR_CHECK(alive && copies && handed > 100u * (uint32_t)seeds);
}
