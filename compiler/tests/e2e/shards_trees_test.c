#include "game.h"
#include "purr/shards.h"
#include "purr_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TREES_IN_SHARDS
#include "world_trees.h"

// e2e/shards_trees.purr: the servers of a world of four shards. After each tick, every tree of every shard has to hold,
// and nothing may be two shards' own. Once it's calm, what a shard has copies of has to be as the shard that owns it has it.
// Then the same trees read by views, and as a client has them that predicts two shards, and where a player is who rides one

enum { CALM = 480, PLAYERS = 4 };

static purr_shards *shards;
static uint64_t playing;
static uint32_t alive, copies, handed, pulled, seen, rode;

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

// What a view reads of the trees of every shard in one frame, each on the heap of the world it's in
static bool views_are_right(void)
{
    static purr_local local;
    static purr_views views;
    purr_view_worlds more[8];
    uint32_t n = 0, boxes = 0, on = 0, under = 0;
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *const w = purr_shards_world(shards, i);
        if (!w) continue;
        if (i && n < 8u) more[n++] = (purr_view_worlds){.current = w, .previous = w, .alpha = 1, .verified = w, .verified_previous = w, .verified_alpha = 1};
        uint32_t slots;
        tree_node *const nodes = tree_nodes(w, &slots);
        for (uint32_t k = 0; k < slots; k++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, k);
            if (!owned(w, e)) continue;
            const uint32_t up = tree_slot(w, nodes[k].links.parent, slots);
            under += up < slots && purr_has_Box(w, purr_entity_in_slot(&w->entities, up));
            if (!purr_has_Box(w, e)) continue;
            boxes++;
            on += up < slots;
        }
        free(nodes);
    }
    const purr_world *const root = purr_shards_world(shards, 0);
    purr_local_init(&local);
    purr_frame_shards(more, n);
    purr_frame(root, root, 1, root, root, 1, &local, &views);
    const Seen s = local.Seen;
    purr_local_free(&local);
    seen += on;
    const bool each = (uint32_t)s.boxes == boxes && (uint32_t)s.on == on && (uint32_t)s.found == on && (uint32_t)s.under == under;
    if (each && (uint32_t)s.queried == boxes && (uint32_t)s.queriedOn == on && (uint32_t)s.queriedUnder == under) return true;
    fprintf(stderr, "seed %llu: a view for each sees %d boxes, %d on something, %d of them found there and %d things on boxes, one with a query "
                    "%d, %d and %d, and there are %u, %u and %u\n",
            (unsigned long long)playing, s.boxes, s.on, s.found, s.under, s.queried, s.queriedOn, s.queriedUnder, boxes, on, under);
    return false;
}

#ifdef TREES_PACKET
extern const purr_embed_game purr_game_embed;

// The same as an engine draws it, from a frame's packet: under what the shard that owns it has it under
static bool packets_are_right(void)
{
    static purr_local local;
    static purr_packet packet;
    purr_view_worlds more[8];
    uint32_t n = 0;
    for (uint32_t i = 1; i < purr_shards_count(shards); i++) {
        const purr_world *const w = purr_shards_world(shards, i);
        if (w && n < 8u) more[n++] = (purr_view_worlds){.current = w, .previous = w, .alpha = 1, .verified = w, .verified_previous = w, .verified_alpha = 1};
    }
    const purr_world *const root = purr_shards_world(shards, 0);
    purr_local_init(&local);
    purr_frame_shards(more, n);
    purr_game_embed.view(root, root, 1, &local, 0, &packet);
    purr_local_free(&local);
    uint32_t rows = 0;
    while (!purr_entity_is_null(purr_packet_entity(packet.bytes, packet.size, rows, NULL))) rows++;
    bool right = true;
    for (uint32_t i = 0; i < purr_shards_count(shards) && right; i++) {
        const purr_world *const w = purr_shards_world(shards, i);
        if (!w) continue;
        uint32_t slots;
        tree_node *const nodes = tree_nodes(w, &slots);
        for (uint32_t k = 0; k < rows && right; k++) {
            const purr_entity e = purr_packet_entity(packet.bytes, packet.size, k, NULL);
            if (!owned(w, e)) continue;
            uint32_t up = 0;
            memcpy(&up, packet.bytes + PURR_PACKET_HEADER + (size_t)k * PURR_PACKET_ENTITY + 24u, 4u);
            const purr_entity drawn = up < rows ? purr_packet_entity(packet.bytes, packet.size, up, NULL) : (purr_entity){0};
            const purr_entity parent = nodes[tree_slot(w, e, slots)].links.parent;
            seen += !purr_entity_is_null(parent);
            right = purr_entity_equal(drawn, parent);
            if (!right) say("isn't drawn under what it is under", i, e);
        }
        free(nodes);
    }
    return right;
}
#endif

typedef struct held { // What a world has of another shard's
    purr_entity e[4096];
    uint32_t count, from;
} held;

static void each_held(void *context, const purr_entity e, const int32_t source)
{
    held *const h = context;
    if ((uint32_t)source == h->from && h->count < 4096u) h->e[h->count++] = e;
}

// What a client predicting two shards has of one in the other's world (session_arriving.h): taken from the first one's, while
// things are put under others there. What it is under comes with it, and the trees hold
static bool pulls_are_right(void)
{
    const purr_shard_game *const api = purr_game_api.shards;
    const uint32_t count = purr_shards_count(shards);
    static held h;
    for (uint32_t to = 1; to < count; to++) {
        const purr_world *const w = purr_shards_world(shards, to);
        if (!w) continue;
        purr_player_id player = {0};
        for (uint32_t k = 0; k < purr_entity_slots_used(&w->entities); k++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, k);
            if (purr_entity_alive(&w->entities, e) && purr_has_Hero(w, e)) player = purr_get_Owner(w, e).player;
        }
        if (api->pull_border && !player.id) continue; // Nothing is near a player who has nothing there
        for (h.from = 0; h.from < count; h.from++) {
            const purr_world *const home = purr_shards_world(shards, h.from);
            if (h.from == to || !home) continue;
            pulled += !same_links(w, home);
            purr_world copy = {0};
            purr_world_copy(&copy, w);
            h.count = 0;
            if (api->pull_border) api->pull_border(&copy, home, h.from, player, NULL);
            else {
                api->held(w, each_held, &h);
                for (uint32_t i = 0; i < h.count; i++) api->pull(&copy, &copy, home, h.e[i], h.from);
            }
            purr_entity who = {0};
            const char *wrong = trees_wrong(&copy, &who);
            if (!wrong && !same_links(&copy, home)) wrong = "or another is under another than where it's from";
            purr_world_free(&copy);
            if (!wrong) continue;
            fprintf(stderr, "pulled from shard %u, ", h.from);
            say(wrong, to, who);
            return false;
        }
    }
    return true;
}

#ifdef TREES_PACKET
static purr_world earlier[8]; // Each shard's as it was when last looked at

// What is far from a client's player stands still as it was confirmed, for some ticks. A tree at home that something of it was
// put into since is then left as it is here too
static bool far_stays_far(void)
{
    const purr_shard_game *const api = purr_game_api.shards;
    const uint32_t count = purr_shards_count(shards);
    bool right = true;
    for (uint32_t to = 1; to < count && right; to++) {
        const purr_world *const w = purr_shards_world(shards, to);
        if (!w || to >= 8u) continue;
        purr_world here = {0}, after = {0};
        const bool kept = earlier[to].Time.tick && earlier[to].Time.tick < w->Time.tick;
        purr_world_copy(&here, kept ? &earlier[to] : w);
        purr_world_copy(&earlier[to], w);
        purr_player_id player = {0};
        for (uint32_t k = 0; k < purr_entity_slots_used(&here.entities); k++) {
            const purr_entity e = purr_entity_in_slot(&here.entities, k);
            if (purr_entity_alive(&here.entities, e) && purr_has_Hero(&here, e)) player = purr_get_Owner(&here, e).player;
        }
        for (uint32_t k = 0; k < purr_entity_slots_used(&here.entities); k += 2u) { // Half of the carts go out of reach
            const purr_entity e = purr_entity_in_slot(&here.entities, k);
            if (!purr_entity_alive(&here.entities, e) || !purr_has_Cart(&here, e)) continue;
            Cart cart = purr_get_Cart(&here, e);
            cart.at.x = 1000.0f;
            purr_set_Cart(&here, e, cart);
        }
        purr_player_set near = {0};
        if (player.id) purr_game_api.predict_far(&here, player, &near);
        for (uint32_t from = 0; from < count && right && player.id; from++) {
            const purr_world *const home = purr_shards_world(shards, from);
            if (from == to || !home) continue;
            purr_world_copy(&after, &here);
            api->pull_border(&after, home, from, player, NULL);
            uint32_t n, m, h;
            tree_node *const was = tree_nodes(&here, &n), *const is = tree_nodes(&after, &m), *const there = tree_nodes(home, &h);
            for (uint32_t k = 0; k < n && right; k++) {
                const purr_entity e = purr_entity_in_slot(&here.entities, k);
                if (!purr_entity_alive(&here.entities, e) || !purr_has_purr_far(&here, e)) continue;
                const purr_entity up = was[k].links.parent;
                right = purr_entity_alive(&after.entities, e) && purr_has_purr_far(&after, e)
                    && purr_entity_equal(is[tree_slot(&after, e, m)].links.parent, up);
                if (!right) say("was far, and came near or under another", to, e);
                pulled += owned(home, e) && !purr_entity_equal(there[tree_slot(home, e, h)].links.parent, up);
            }
            free(was);
            free(is);
            free(there);
        }
        purr_world_free(&after);
        purr_world_free(&here);
    }
    return right;
}
#endif

// A player is where their hero is, also one who rides a cart: what their home and the shards they follow go by
static bool players_are_where_they_are(void)
{
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *const w = purr_shards_world(shards, i);
        if (!w) continue;
        purr_shard_presence has[PLAYERS];
        const uint32_t count = purr_game_api.shards->presence(w, has, PLAYERS);
        uint32_t slots;
        tree_node *const nodes = tree_nodes(w, &slots);
        bool right = true;
        for (uint32_t k = 0; k < slots && right; k++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, k);
            if (!owned(w, e) || !purr_has_Hero(w, e)) continue;
            uint32_t top = k, p = 0;
            while (!purr_entity_is_null(nodes[top].links.parent)) top = tree_slot(w, nodes[top].links.parent, slots);
            const purr_entity on = purr_entity_in_slot(&w->entities, top);
            const purr_float2 at = top == k ? purr_get_Hero(w, e).at : purr_get_Cart(w, on).at;
            while (p < count && has[p].player.id != purr_get_Owner(w, e).player.id) p++;
            rode += top != k;
            right = p < count && has[p].count == 1u && has[p].box.lo[0] == at.x && has[p].box.hi[0] == at.x
                && has[p].box.lo[1] == at.y && has[p].box.hi[1] == at.y;
            if (!right) say("is a hero, and its player isn't where it is", i, e);
        }
        free(nodes);
        if (!right) return false;
    }
    return true;
}

// `calm`: what has to be right once it's calm; `busy`: what has to be right at any time, looked at now and then
static void play(const uint64_t seed, const uint32_t ticks, bool (*calm)(void), bool (*busy)(void))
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
        if (calm && tick % CALM == CALM - 10u) PURR_REQUIRE(calm());
        if (busy && tick % 7u == 3u) PURR_REQUIRE(busy());
    }
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *const w = purr_shards_world(shards, i);
        if (w) handed += (uint32_t)w->purr_shard_state.moves;
    }
    purr_shards_destroy(shards);
}

static uint32_t play_all(bool (*calm)(void), bool (*busy)(void))
{
    alive = copies = handed = pulled = seen = rode = 0;
    const char *const from = getenv("PURR_SHARDS_TREES_FROM"), *const many = getenv("PURR_SHARDS_TREES_SEEDS");
    const uint64_t first = from ? strtoull(from, NULL, 10) : 1u, seeds = many ? strtoull(many, NULL, 10) : 4u;
    for (uint64_t seed = first; seed < first + seeds; seed++) play(seed, 2u * CALM, calm, busy);
    return (uint32_t)seeds;
}

PURR_TEST(shards_keep_each_tree_whole)
{
    const uint32_t seeds = play_all(copies_are_right, NULL);
    PURR_CHECK(alive && copies && handed > 100u * seeds);
}

PURR_TEST(shards_views_read_each_tree_where_it_is)
{
    play_all(views_are_right, NULL); // Calm: what's on its way from one shard to another is drawn from a copy
    PURR_CHECK(seen > 20u);
}

#ifdef TREES_PACKET
PURR_TEST(shards_far_things_are_pulled_with_no_tree)
{
    play_all(NULL, far_stays_far);
    for (uint32_t i = 0; i < 8u; i++) purr_world_free(&earlier[i]);
    memset(earlier, 0, sizeof earlier);
    PURR_CHECK(pulled > 100u);
}

PURR_TEST(shards_draw_each_thing_under_what_it_is_under)
{
    play_all(NULL, packets_are_right);
    PURR_CHECK(seen > 1000u);
}
#endif

PURR_TEST(shards_trees_are_pulled_as_they_are)
{
    play_all(NULL, pulls_are_right);
    PURR_CHECK(pulled > 10u);
}

PURR_TEST(shards_know_where_a_player_is_who_rides)
{
    play_all(NULL, players_are_where_they_are);
    PURR_CHECK(rode > 100u);
}
