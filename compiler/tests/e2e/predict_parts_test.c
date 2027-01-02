// predict_parts.purr: what a player's machine predicts under Prediction.Owned where things say what they're part of, beside
// what comes out for each of them from the world alone
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static uint64_t next_random(uint64_t *s)
{
    *s ^= *s << 13;
    *s ^= *s >> 7;
    *s ^= *s << 17;
    return *s;
}

// Each entity's parent, by its slot
typedef struct parents { purr_entity *of; uint32_t count; } parents;

static parents parents_of(const purr_world *w)
{
    parents up = {NULL, purr_entity_slots_used(&w->entities)};
    up.of = calloc(up.count + 1u, sizeof *up.of);
#ifdef UNDER
    typedef struct entry { int64_t order; purr_entity key; purr_hierarchy_node value; } entry; // As the hierarchy's map has them
    const int32_t n = purr_list_read_count(&w->heap, w->purr_hierarchy.nodes.entries);
    for (int32_t i = 0; i < n; i++) {
        const entry *const en = purr_list_read(&w->heap, w->purr_hierarchy.nodes.entries, i, sizeof *en);
        if (!en || en->order <= 0) continue;
        const uint32_t slot = purr_entity_slot_index_key(&w->entities, en->key.birth, en->key.lineage);
        if (slot < up.count) up.of[slot] = en->value.parent;
    }
#endif
    return up;
}

// What it goes by after itself: what it's under, or else what the first of its components that names something says
static purr_entity over(const purr_world *w, const purr_entity e, const parents *up)
{
    const uint32_t slot = purr_entity_slot_index_key(&w->entities, e.birth, e.lineage);
    if (slot < up->count && !purr_entity_is_null(up->of[slot])) return up->of[slot];
    purr_entity of = {0};
    if (purr_has_Shape(w, e)) of = purr_get_Shape(w, e).of;
    if (purr_entity_is_null(of) && purr_has_Limb(w, e)) of = purr_get_Limb(w, e).holder;
    if (purr_entity_is_null(of) && purr_has_Tied(w, e)) of = purr_get_Tied(w, e).to;
    return of;
}

static bool owned(const purr_world *w, purr_entity e, const int player, const parents *up)
{
    for (int i = 0; i < 4096 && !purr_entity_is_null(e); i++, e = over(w, e, up)) {
        if (purr_has_Owner(w, e)) return purr_player_index(purr_get_Owner(w, e).player) == player;
    }
    return false;
}

// What the game's filter says, which is asked before whose it is: -1 where nothing it goes by has a Watched
static int watched(const purr_world *w, purr_entity e, const int player, const parents *up)
{
    (void)w; (void)e; (void)player; (void)up;
#ifdef FILTERED
    for (int i = 0; i < 4096 && !purr_entity_is_null(e); i++, e = over(w, e, up)) {
        if (purr_has_Watched(w, e)) return purr_player_index(purr_get_Watched(w, e).by) == player;
    }
#endif
    return -1;
}

static bool counts(const purr_world *w, const purr_entity e)
{
    return !purr_entity_is_null(e) && (purr_has_Body(w, e) || purr_has_Shape(w, e) || purr_has_Limb(w, e));
}

// How many are tagged otherwise than they should be as a run starts, and whose what's predicted is
static uint32_t wrong_tags(const purr_world *w, const int player, purr_player_set *whose)
{
    const parents up = parents_of(w);
    uint32_t wrong = 0u;
    for (uint32_t i = 0u; i < up.count; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!counts(w, e)) continue;
        const int says = watched(w, e, player, &up);
        const bool near = says < 0 ? owned(w, e, player, &up) : says == 1;
        wrong += purr_has_purr_far(w, e) == near;
        if (near && whose && purr_has_Owner(w, e)) purr_players_add(whose, (uint32_t)purr_player_index(purr_get_Owner(w, e).player));
    }
    free(up.of);
    return wrong;
}

static void start(purr_world *w)
{
    purr_world_init(w, 1.0f / 60.0f);
    purr_world_tick(w); // Setup
}

static void tick(purr_world *w, const Op op)
{
    w->Op = op;
    purr_world_tick(w);
}

static void tag(purr_world *w, const int player)
{
    purr_player_set near = {0}, whose = {0};
    PURR_REQUIRE(purr_game_api.predict_far(w, purr_player_from_index(player), &near));
    PURR_REQUIRE(wrong_tags(w, player, &whose) == 0u);
    PURR_REQUIRE(memcmp(&near, &whose, sizeof near) == 0);
}

static bool predicted(const purr_world *w, const purr_entity e)
{
    return purr_entity_alive(&w->entities, e) && !purr_has_purr_far(w, e);
}

PURR_TEST(a_part_is_predicted_with_what_it_is_part_of)
{
    static purr_world w;
    start(&w);
    const Made m = w.Made;
    tag(&w, 0);
    PURR_CHECK(predicted(&w, m.hero) && predicted(&w, m.heroShape) && predicted(&w, m.tied));
    PURR_CHECK(predicted(&w, m.limb) && predicted(&w, m.limbShape)); // Through the limb
    PURR_CHECK(!predicted(&w, m.given) && !predicted(&w, m.givenShape)); // Its own Owner first
    PURR_CHECK(!predicted(&w, m.other) && !predicted(&w, m.otherShape));
    PURR_CHECK(!predicted(&w, m.wall) && !predicted(&w, m.wallShape) && !predicted(&w, m.looseShape));
    tag(&w, 1);
    PURR_CHECK(!predicted(&w, m.hero) && !predicted(&w, m.heroShape) && !predicted(&w, m.tied) && !predicted(&w, m.limb) && !predicted(&w, m.limbShape));
    PURR_CHECK(predicted(&w, m.given) && predicted(&w, m.givenShape) && predicted(&w, m.other) && predicted(&w, m.otherShape));
#ifdef UNDER
    PURR_CHECK(!predicted(&w, m.under) && !predicted(&w, m.below) && predicted(&w, m.moved)); // What it's under first
    tag(&w, 0);
    PURR_CHECK(predicted(&w, m.under) && predicted(&w, m.below) && !predicted(&w, m.moved)); // Under what is part of something
#endif
    tag(&w, 5); // Who has nothing
    PURR_CHECK(!predicted(&w, m.hero) && !predicted(&w, m.heroShape) && !predicted(&w, m.otherShape));
    // Each part of the other: no one's, and it ends
    tick(&w, (Op){.kind = 3, .it = m.ring, .what = m.ringTo});
    tag(&w, 0);
    PURR_CHECK(!predicted(&w, m.ring) && !predicted(&w, m.ringTo));
    // One that names something that's gone is no one's either
    tick(&w, (Op){.kind = 1, .it = m.hero});
    tag(&w, 0);
    PURR_CHECK(!predicted(&w, m.heroShape) && !predicted(&w, m.limb) && !predicted(&w, m.limbShape) && predicted(&w, m.hero) == false);
    purr_world_free(&w);
}

PURR_TEST(a_predicted_tick_runs_the_parts_too)
{
    static purr_world w, was;
    start(&w);
    tag(&w, 0);
    purr_world_copy(&was, &w);
    tick(&w, (Op){0});
    for (uint32_t i = 0u; i < purr_entity_slots_used(&was.entities); i++) {
        const purr_entity e = purr_entity_in_slot(&was.entities, i);
        if (!counts(&was, e)) continue;
        const int ran = purr_has_Body(&w, e) ? purr_get_Body(&w, e).ran - purr_get_Body(&was, e).ran
            : purr_has_Shape(&w, e) ? purr_get_Shape(&w, e).ran - purr_get_Shape(&was, e).ran
            : purr_get_Limb(&w, e).ran - purr_get_Limb(&was, e).ran;
        PURR_REQUIRE(ran == (purr_has_purr_far(&was, e) ? 0 : 1));
    }
    purr_world_free(&was);
    purr_world_free(&w);
}

#ifndef FILTERED
// Runs a predicted tick of player 0's. Whether the tags were left as they are for the next one, in which case they're right
static bool keeps(purr_world *w, const Op op)
{
    static purr_world was;
    purr_world_copy(&was, w);
    tick(w, op);
    const bool kept = purr_game_api.predict_born(w, &was, purr_player_from_index(0), NULL);
    purr_world_free(&was);
    if (kept) PURR_CHECK(wrong_tags(w, 0, NULL) == 0u);
    else tag(w, 0);
    return kept;
}

PURR_TEST(what_is_part_of_something_else_is_looked_at_again)
{
    static purr_world w;
    start(&w);
    const Made m = w.Made;
    tag(&w, 0);
    PURR_CHECK(keeps(&w, (Op){0}));
    PURR_CHECK(keeps(&w, (Op){.kind = 3, .it = m.heroShape, .what = m.hero})); // The same as it was
    PURR_CHECK(!keeps(&w, (Op){.kind = 3, .it = m.heroShape, .what = m.wall}));
    PURR_CHECK(!predicted(&w, m.heroShape));
    PURR_CHECK(!keeps(&w, (Op){.kind = 3, .it = m.wallShape, .what = m.hero}));
    PURR_CHECK(predicted(&w, m.wallShape));
    PURR_CHECK(!keeps(&w, (Op){.kind = 3, .it = m.limb, .what = m.wall})); // ...and its own part with it
    PURR_CHECK(!predicted(&w, m.limb) && !predicted(&w, m.limbShape));
    PURR_CHECK(!keeps(&w, (Op){.kind = 3, .it = m.limb, .what = m.hero}));
    PURR_CHECK(predicted(&w, m.limb) && predicted(&w, m.limbShape));
    // A component that names it comes and goes
    PURR_CHECK(!keeps(&w, (Op){.kind = 4, .it = m.tied}));
    PURR_CHECK(!predicted(&w, m.tied));
    PURR_CHECK(!keeps(&w, (Op){.kind = 3, .it = m.tied, .what = m.hero}));
    PURR_CHECK(predicted(&w, m.tied));
    PURR_CHECK(!keeps(&w, (Op){.kind = 7, .it = m.wall, .what = m.hero}));
    PURR_CHECK(predicted(&w, m.wall));
    PURR_CHECK(keeps(&w, (Op){.kind = 7, .it = m.limb, .what = (purr_entity){0}})); // It has other columns, and is part of the same
    PURR_CHECK(predicted(&w, m.limb) && predicted(&w, m.limbShape));
    // What's new is tagged as it's made
    PURR_CHECK(keeps(&w, (Op){.kind = 5, .what = m.hero}));
    PURR_CHECK(predicted(&w, w.Made.born));
    PURR_CHECK(keeps(&w, (Op){.kind = 5, .what = m.other}));
    PURR_CHECK(!predicted(&w, w.Made.born));
    (void)keeps(&w, (Op){.kind = 6, .number = 0});
    PURR_CHECK(predicted(&w, w.Made.born));
    (void)keeps(&w, (Op){.kind = 6, .number = 1});
    PURR_CHECK(!predicted(&w, w.Made.born));
    // Gone, and its own part is no one's
    PURR_CHECK(!keeps(&w, (Op){.kind = 1, .it = m.limb}));
    PURR_CHECK(!predicted(&w, m.limbShape));
    purr_world_free(&w);
}

PURR_TEST(tags_that_are_kept_are_right_whatever_changes)
{
    static purr_world w, was;
    start(&w);
    uint64_t seed = 0x9E3779B97F4A7C15ull;
    const uint32_t first = 24u; // The ones with names
    uint32_t kept = 0u, again = 0u;
    for (int run = 0; run < 24; run++) {
        const int player = run % 5;
        tag(&w, player);
        for (int t = 0; t < 12; t++) {
            const uint32_t used = purr_entity_slots_used(&w.entities);
            Op op = {.kind = (int32_t)(next_random(&seed) % 12u), .number = (int32_t)(next_random(&seed) % 5u) - 1};
            op.it = purr_entity_in_slot(&w.entities, (uint32_t)(next_random(&seed) % (next_random(&seed) & 1u ? first : used)));
            op.what = purr_entity_in_slot(&w.entities, (uint32_t)(next_random(&seed) % (next_random(&seed) & 1u ? first : used)));
            if (next_random(&seed) % 8u == 0u) op.what = (purr_entity){0};
            if (op.kind == 1 && next_random(&seed) & 1u) op.kind = 0; // Some of them stay
            if (op.kind == 6 && op.number < 0) op.number = 0;
            if (op.kind == 8 && purr_entity_equal(op.it, op.what)) op.kind = 0;
            purr_world_copy(&was, &w);
            tick(&w, op);
            const bool stays = purr_game_api.predict_born(&w, &was, purr_player_from_index(player), NULL);
            purr_world_free(&was);
            if (stays) {
                kept++;
                PURR_REQUIRE(wrong_tags(&w, player, NULL) == 0u);
            } else {
                again++;
                tag(&w, player);
            }
        }
    }
    PURR_CHECK(kept > 50u && again > 50u);
    purr_world_free(&w);
}
#endif

static Shape part_of(const purr_world *w, const purr_entity shape, const purr_entity of)
{
    Shape s = purr_get_Shape(w, shape);
    s.of = of;
    return s;
}

// A confirmed tick that has something be part of what is predicted, where the predicted ticks left it out: they run again
PURR_TEST(a_confirmed_part_of_something_predicted_runs_again)
{
    static purr_world p, q;
    start(&q);
    const Made m = q.Made;
    purr_world_copy(&p, &q);
    purr_player_set near = {0};
    const purr_player_id me = purr_player_from_index(0);
    PURR_REQUIRE(purr_game_api.predict_far(&p, me, &near));
    tick(&p, (Op){0});
    tick(&q, (Op){0});
    PURR_CHECK(purr_game_api.near_same(&p, &q, &near, me));
    PURR_REQUIRE(purr_set_Shape(&q, m.otherShape, part_of(&q, m.otherShape, m.wall)));
    PURR_CHECK(purr_game_api.near_same(&p, &q, &near, me)); // Left out there and here
    PURR_REQUIRE(purr_set_Shape(&q, m.otherShape, part_of(&q, m.otherShape, m.hero)));
    PURR_CHECK(!purr_game_api.near_same(&p, &q, &near, me));
    PURR_REQUIRE(purr_set_Shape(&q, m.otherShape, part_of(&q, m.otherShape, m.limb)));
    PURR_CHECK(!purr_game_api.near_same(&p, &q, &near, me)); // ...also by what's in between
    PURR_REQUIRE(purr_set_Shape(&q, m.otherShape, part_of(&q, m.otherShape, m.other)));
    PURR_CHECK(purr_game_api.near_same(&p, &q, &near, me));
    PURR_REQUIRE(purr_set_Shape(&q, m.heroShape, part_of(&q, m.heroShape, m.wall)));
    PURR_CHECK(!purr_game_api.near_same(&p, &q, &near, me)); // What was predicted isn't any more
    purr_world_free(&p);
    purr_world_free(&q);
}

#ifdef FILTERED
// The filter is asked first, along the same way, and whose it is where that has nothing to say
PURR_TEST(a_filter_says_of_the_parts_what_it_says_of_the_whole)
{
    static purr_world q, w;
    start(&q);
    const Made m = q.Made;
    for (int k = 0; k < 16; k++) {
        if (k == 8) tick(&q, (Op){.kind = 9, .it = m.hero, .number = 2});
        const int player = k / 2 % 4;
        purr_world_copy(&w, &q); // A run starts from a world that isn't tagged
        if (k & 1) { // ...and mostly has the answers beside it
            purr_game_api.ask_filters(&q, NULL, purr_player_from_index(player), 0u, 0u);
            purr_game_api.share_filters(&w, &q);
            purr_game_api.share_filters(&q, NULL);
        }
        tag(&w, player);
        const bool its = player == (k < 8 ? 0 : 2), given = k < 8 ? player == 1 : its; // Also of one that has an Owner
        PURR_CHECK(predicted(&w, m.hero) == its && predicted(&w, m.heroShape) == its && predicted(&w, m.tied) == its);
        PURR_CHECK(predicted(&w, m.limb) == its && predicted(&w, m.limbShape) == its);
        PURR_CHECK(predicted(&w, m.under) == its && predicted(&w, m.below) == its);
        PURR_CHECK(predicted(&w, m.given) == given && predicted(&w, m.givenShape) == given);
        PURR_CHECK(predicted(&w, m.other) == (player == 1) && predicted(&w, m.moved) == (player == 1));
        purr_world_free(&w);
    }
    purr_world_free(&q);
}

// The answers are asked of a confirmed world once, and beside it. A run starts by those, and looks at its tags again by them
PURR_TEST(parts_go_by_the_answers_a_run_started_with)
{
    static purr_world q, w, was;
    start(&q);
    uint64_t seed = 0xD1B54A32D192ED03ull;
    for (int run = 0; run < 40; run++) {
        const int player = run % 5;
        const purr_player_id me = purr_player_from_index(player);
        const uint32_t used = purr_entity_slots_used(&q.entities);
        for (int k = 0; k < 6; k++) { // The server's
            Op op = {.kind = k % 2 ? 3 : 9, .number = (int32_t)(next_random(&seed) % 4u)};
            op.it = purr_entity_in_slot(&q.entities, (uint32_t)(next_random(&seed) % 24u));
            op.what = purr_entity_in_slot(&q.entities, (uint32_t)(next_random(&seed) % (k & 2 ? 24u : used)));
            tick(&q, op);
        }
        purr_world_copy(&w, &q);
        tag(&w, player); // Asked as it goes
        purr_world_free(&w);
        purr_game_api.ask_filters(&q, NULL, me, 0u, 0u);
        purr_world_copy(&w, &q);
        purr_game_api.share_filters(&w, &q);
        tag(&w, player); // By the answers beside it
        for (int t = 0; t < 8; t++) {
            Op op = {.kind = (int32_t)(next_random(&seed) % 10u), .number = (int32_t)(next_random(&seed) % 5u) - 1};
            if (op.kind == 6 || op.kind == 9) op.number = op.number < 0 ? player : op.number;
            op.it = purr_entity_in_slot(&w.entities, (uint32_t)(next_random(&seed) % (t & 1 ? 24u : used)));
            op.what = purr_entity_in_slot(&w.entities, (uint32_t)(next_random(&seed) % (t & 2 ? 24u : used)));
            if (op.kind == 8 && purr_entity_equal(op.it, op.what)) op.kind = 0;
            purr_world_copy(&was, &w);
            tick(&w, op);
            const bool stays = purr_game_api.predict_born(&w, &was, me, NULL); // What's new has its tags
            purr_world_free(&was);
            // What a filter had a say in as the run started stays. The rest goes by a filter's answer now, the tag of what
            // it's of, and by whose it is where there's none. What came into the run stays, unless it was the player's
            const parents had = parents_of(&q), up = parents_of(&w);
            uint8_t *const want = calloc(up.count, 1u);
            PURR_REQUIRE(want != NULL);
            for (uint32_t i = 0u; i < up.count; i++) {
                const purr_entity e = purr_entity_in_slot(&w.entities, i);
                if (!counts(&w, e)) continue;
                const bool is = predicted(&w, e);
                int says = -1;
                purr_entity at = e;
                for (int d = 0; d < 4096 && says < 0 && !purr_entity_is_null(at); d++, at = over(&w, at, &up)) {
                    if (!purr_has_Watched(&w, at)) continue;
                    says = at.birth + 1u >= w.purr_identity_clock ? purr_player_index(purr_get_Watched(&w, at).by) == player : predicted(&w, at);
                }
                if (purr_entity_alive(&q.entities, e)) {
                    if (watched(&q, e, player, &had) >= 0) says = is;
                    else if (says == 0 && is) says = -1;
                    if (says < 0 && is && !owned(&q, e, player, &had)) says = 1;
                }
                want[i] = says < 0 ? owned(&w, e, player, &up) : says == 1;
            }
            uint32_t wrong = 0u;
            for (int again = stays ? 0 : 1; again < 2; again++) { // Kept, they're right as they are
                if (again) PURR_REQUIRE(purr_game_api.predict_ahead(&w, &q, me, NULL));
                for (uint32_t i = 0u; i < up.count; i++) {
                    const purr_entity e = purr_entity_in_slot(&w.entities, i);
                    if (counts(&w, e)) wrong += predicted(&w, e) != want[i];
                }
            }
            free(had.of);
            free(up.of);
            free(want);
            PURR_REQUIRE(wrong == 0u);
        }
        purr_world_free(&w);
        purr_game_api.share_filters(&q, NULL);
    }
    purr_world_free(&q);
}

// What goes to another whole turns as an answer does: predicted ticks that left it out by the old one's run again
PURR_TEST(a_part_that_goes_to_another_turns_its_answer)
{
    static purr_world b, w, p;
    const purr_player_id me = purr_player_from_index(0);
    for (int to = 0; to < 3; to++) {
        start(&b);
        const Made m = b.Made;
        tick(&b, (Op){.kind = 9, .it = m.other, .number = 1}); // No for player 0, and so of its shape
        purr_game_api.ask_filters(&b, NULL, me, 0u, 0u);
        purr_world_copy(&p, &b);
        purr_game_api.share_filters(&p, &b);
        PURR_REQUIRE(purr_game_api.predict_far(&p, me, NULL));
        PURR_CHECK(!predicted(&p, m.otherShape));
        tick(&p, (Op){0});
        purr_world_copy(&w, &b);
        tick(&w, (Op){.kind = to ? 3 : 0, .it = m.otherShape, .what = to == 1 ? m.hero : m.wall});
        purr_game_api.ask_filters(&w, &b, me, 0u, 1u);
        PURR_CHECK(purr_game_api.filters_turned(&p, &w, me) == (to == 1));
        purr_game_api.share_filters(&b, NULL);
        purr_game_api.share_filters(&w, NULL);
        purr_world_free(&b);
        purr_world_free(&w);
        purr_world_free(&p);
    }
}
#endif
