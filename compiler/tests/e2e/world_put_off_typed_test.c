// Where the schedule's typed references meet the log's run by share (world_put_off_typed.purr).
// One question decides where a
// read of a component a system writes through its World is made and whether its entity is its entry's target:
// whether a read of it, anywhere in what the system reaches, can be of an entity an entry writes it of. Here are
// systems where it can't (a post's Health read beside a foe's written: every entry is its foe's share's), where
// it can (a foe's read beside a foe's written; an ally's, which is a Foe's for three ticks), and a function, whose
// plan is every caller's. The world's hash, its packed bytes and what the entries left are one thread's, tick by
// tick, beside a snapshot and after a rollback too, and the rows' in order, whichever logs' runs are shared out
// and whichever order the shares are taken in (put_off_test.h), while other systems write the Health of what no
// reference names. And the hashes are the ones the compiler gave before the schedule went by the references,
// when each of these calls was any entity's (world_put_off_typed_pinned).

#include "put_off_test.h"

enum { FOES = 3072, POSTS = 2048, ALLIES = 4096, GUNS = 6000 };

static purr_entity listed(const purr_world *w, const purr_list list, const int32_t i)
{
    const purr_entity *e = purr_list_read(&w->heap, list, i, sizeof(purr_entity));
    return e ? *e : (purr_entity){0};
}

static uint64_t left_of(const purr_world *w, uint64_t h, const purr_entity e)
{
    const bool alive = purr_entity_alive(&w->entities, e);
    const bool foe = alive && purr_has_Foe(w, e);
    h = PUT_OFF_MIX(h, alive);
    h = PUT_OFF_MIX(h, foe);
    if (foe) {
        const int32_t rank = purr_get_Foe(w, e).rank;
        h = PUT_OFF_MIX(h, rank);
    }
    if (alive) {
        const Health health = purr_get_Health(w, e);
        h = PUT_OFF_MIX(h, health.value);
        h = PUT_OFF_MIX(h, health.hits);
    }
    return h;
}

// Every foe's, post's and ally's Health, whether it's there and a Foe, and its rank
static uint64_t left(const purr_world *w)
{
    uint64_t h = PUT_OFF_SEED;
    for (int32_t i = 0; i < FOES; i++) h = left_of(w, h, listed(w, w->Board.foes, i));
    for (int32_t i = 0; i < POSTS; i++) h = left_of(w, h, listed(w, w->Board.posts, i));
    for (int32_t i = 0; i < ALLIES; i++) h = left_of(w, h, listed(w, w->Board.allies, i));
    return h;
}

// Foes in three chunks where they were made, pairs side by side; allies that became Foes, some of them gone and
// some no Foe again; every foe written, and every ally that was one
static void did(const purr_world *w)
{
    PURR_CHECK(purr_list_count(w->Board.foes) == FOES && purr_list_count(w->Board.posts) == POSTS
        && purr_list_count(w->Board.allies) == ALLIES);
    int written = 0, ranked = 0;
    for (int32_t i = 0; i < FOES; i++) {
        const purr_entity e = listed(w, w->Board.foes, i);
        PURR_CHECK(purr_entity_alive(&w->entities, e) && purr_has_Foe(w, e));
        const purr_location at = purr_entity_location(&w->entities, e);
        PURR_CHECK((at.row >> 10) == (uint32_t)i >> 10); // `near` is in `target`'s chunk, `far` in another
        written += purr_get_Health(w, e).hits != 0 && purr_get_Health(w, e).value != 1000;
        ranked += purr_get_Foe(w, e).rank != i;
    }
    PURR_CHECK(written > FOES * 9 / 10 && ranked > FOES * 9 / 10);
    for (int32_t i = 0; i < POSTS; i++) {
        const purr_entity e = listed(w, w->Board.posts, i);
        PURR_CHECK(purr_entity_alive(&w->entities, e) && !purr_has_Foe(w, e));
    }
    int gone = 0, foes = 0, back = 0, never = 0;
    for (int32_t i = 0; i < ALLIES; i++) {
        const purr_entity e = listed(w, w->Board.allies, i);
        if (!purr_entity_alive(&w->entities, e)) {
            PURR_CHECK(i % 32 == 5);
            gone++;
            continue;
        }
        PURR_CHECK(purr_has_Ally(w, e));
        if (purr_has_Foe(w, e)) foes++;
        else if (i % 4 != 0) back++;
        else never++;
        PURR_CHECK(purr_get_Health(w, e).hits != 0); // Drill's while it's no Foe, the guns' while it is one
    }
    PURR_CHECK(gone == ALLIES / 32 && back == ALLIES / 8 && never == ALLIES / 4 && foes == ALLIES * 3 / 4 - gone - back);
}

// Apart, Close, Same, Turned, Lends and Trail ask, in that order:
// - Apart reads a post's Health, which no entry writes: its entries are each its foe's share's, whatever the
//   post's is. (With the post's entity a target, as it was while this went by what the system writes of any
//   entity, every entry would be of two shares and every tick's log in order.)
// - Close reads the foe stored next to the one it writes: one chunk, that share's.
// - Same reads one a chunk and a half away, Turned an ally a chunk and a half from the one it writes, and Lends'
//   Tip a post beside a foe: entries of two shares, so each tick's log is in order.
// - Trail reads a post it finds in the Foe it edits: no target, and a log that's shared out. (As it was, a read
//   of what the system writes of any entity, of an entity the row doesn't know, kept the log one thread's and
//   the system never asked.)
static const put_off_game game = {.word = "putofftyped", .left = left, .did = did, .always = "SSKKKS", .ships = "SSKKKS"};

PURR_TEST(typed_reads_beside_writes_run_by_share_are_one_threads)
{
    const uint32_t logged = put_off_fakes(&game);
#ifndef PURR_PUT_OFF_IN_ORDER
    // Each of the 6000 guns logs an entry in each of five systems each tick and two in Trail (one whose targets
    // are all gone isn't logged: Turned's, of an ally that went, 128 of them named by fewer than 400 guns)
    PURR_CHECK(logged >= (uint32_t)PUT_OFF_TICKS_ON_THREADS * (GUNS * 7u - 400u));
    // Thirteen ticks on each of four pools as it ships and of three with every log shared that can be
    PURR_CHECK(put_off_ships[0] == 4u * PUT_OFF_TICKS_ON_THREADS * 3u && put_off_ships[1] == 4u * PUT_OFF_TICKS_ON_THREADS * 3u);
    PURR_CHECK(put_off_always[0] == 3u * PUT_OFF_TICKS_ON_THREADS * 3u && put_off_always[1] == 3u * PUT_OFF_TICKS_ON_THREADS * 3u);
#else
    (void)logged;
#endif
}

// The world's hash after each tick, as the compiler before the schedule went by references gave it (purrc of
// 2bdf912, this game's text, one thread): on one thread and on a pool of eight
PURR_TEST(world_put_off_typed_pinned)
{
    static const uint64_t pinned[PUT_OFF_TICKS] = {
        0x21c14b6beb4e7ca8ull, 0x77ba161b4bcd6c68ull, 0x1ba1d964fe1167afull, 0x0ab634a8811ddfd3ull,
        0x8b0e415596ef580aull, 0xa3805edbaeff45aeull, 0x7ceaf044831e8a0bull, 0xdeb9e078a3456fa2ull,
    };
    static purr_world one, many;
    const purr_jobs fake8 = {.threads = 8u, .run = put_off_second_first};
    purr_world_init(&one, 1.0f);
    purr_world_init(&many, 1.0f);
    for (int i = 0; i < PUT_OFF_TICKS; i++) {
        purr_world_tick(&one);
        purr_world_tick_on(&many, &fake8);
        if (purr_world_hash(&one) != pinned[i]) printf("    tick %d: 0x%016llxull\n", i, (unsigned long long)purr_world_hash(&one));
        PURR_CHECK(purr_world_hash(&one) == pinned[i]);
        PURR_CHECK(purr_world_hash(&many) == pinned[i]);
    }
    purr_world_free(&many);
    purr_world_free(&one);
}

// An ally is written through the guns' references only while it's a Foe: one that never is keeps what Drill
// alone leaves it, on threads as on one
PURR_TEST(typed_writes_reach_an_ally_only_while_it_is_a_foe)
{
    static purr_world w;
    const purr_jobs fake8 = {.threads = 8u, .run = put_off_second_first};
    purr_world_init(&w, 1.0f);
    int32_t never = 0, turned = 0;
    for (int i = 0; i < PUT_OFF_TICKS; i++) {
        // Drill's alone: hits * 3 + n % 5 + 1, of ally 4 (never a Foe) and, until it's one, of ally 6
        never = (never * 3 + 4 % 5 + 1) % 9973;
        purr_world_tick_on(&w, &fake8);
        PURR_CHECK(purr_get_Health(&w, listed(&w, w.Board.allies, 4)).hits == never);
        const purr_entity six = listed(&w, w.Board.allies, 6);
        if (!purr_has_Foe(&w, six)) {
            turned = (turned * 3 + 6 % 5 + 1) % 9973;
            PURR_CHECK(purr_get_Health(&w, six).hits == turned);
        }
    }
    const purr_entity six = listed(&w, w.Board.allies, 6);
    PURR_CHECK(purr_has_Foe(&w, six) && purr_get_Health(&w, six).hits != turned); // The guns' since
    purr_world_free(&w);
}

#ifdef PURR_PUT_OFF_THREADS
PURR_TEST(typed_reads_beside_writes_on_the_pool_are_one_threads)
{
    put_off_pool(&game);
}
#endif
