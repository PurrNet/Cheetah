// The log of a per-entity system's writes through its World is run by share,
// a chunk of an archetype's rows one thread's (world_put_off_shares.purr): the
// world's hash, its packed bytes and what its handlers logged are one
// thread's, tick by tick, beside a snapshot and after a rollback too, and the
// rows' in order, whichever logs' runs are shared out and whichever order the
// shares are taken in (put_off_test.h). Which systems' are, and which stay in
// order on one thread, is the game's to say.

#include "put_off_test.h"

enum { PLAIN = 3072, TAGGED = 1280, HUBS = 8, GUNS = 6000 };

static bool same_list(const purr_world *a, const purr_list la, const purr_world *b, const purr_list lb, const uint32_t size)
{
    if (purr_list_count(la) != purr_list_count(lb)) return false;
    for (int32_t i = 0; i < purr_list_count(la); i++) {
        const void *x = purr_list_read(&a->heap, la, i, size);
        const void *y = purr_list_read(&b->heap, lb, i, size);
        if (!x || !y || memcmp(x, y, size) != 0) return false;
    }
    return true;
}

// The singleton the rows gather into with its list, and the handlers' log
static bool same(const purr_world *a, const purr_world *b)
{
    return memcmp(&a->Tally, &b->Tally, sizeof a->Tally) == 0 && same_list(a, a->Tally.ids, b, b->Tally.ids, sizeof(int32_t))
        && same_list(a, a->Log.seen, b, b->Log.seen, sizeof(int32_t));
}

static purr_entity slot(const purr_world *w, const int32_t i)
{
    const purr_entity *e = purr_list_read(&w->heap, w->Board.slots, i, sizeof(purr_entity));
    return e ? *e : (purr_entity){0};
}

static uint64_t left_of(const purr_world *w, uint64_t h, const purr_entity e)
{
    const bool alive = purr_entity_alive(&w->entities, e);
    const bool has_health = alive && purr_has_Health(w, e), has_armor = alive && purr_has_Armor(w, e);
    h = PUT_OFF_MIX(h, has_health);
    h = PUT_OFF_MIX(h, has_armor);
    if (has_health) {
        const Health health = purr_get_Health(w, e);
        h = PUT_OFF_MIX(h, health.value);
        h = PUT_OFF_MIX(h, health.hits);
    }
    if (has_armor) {
        const Armor armor = purr_get_Armor(w, e);
        h = PUT_OFF_MIX(h, armor.value);
        h = PUT_OFF_MIX(h, armor.dents);
    }
    return h;
}

// Every target's Health and Armor, the hubs' with what was walked of their links, and the singleton
static uint64_t left(const purr_world *w)
{
    uint64_t h = PUT_OFF_SEED;
    for (int32_t i = 0; i < PLAIN + TAGGED; i++) h = left_of(w, h, slot(w, i));
    for (int k = 0; k < HUBS; k++) {
        const purr_entity hub = w->Board.hubs.at[k];
        h = left_of(w, h, hub);
        if (!purr_entity_alive(&w->entities, hub)) continue;
        const Link link = purr_get_Link(w, hub);
        h = PUT_OFF_MIX(h, link.walked);
    }
    h = PUT_OFF_MIX(h, w->Tally.shots);
    h = PUT_OFF_MIX(h, w->Tally.heat);
    for (int32_t i = 0; i < purr_list_count(w->Tally.ids); i++) {
        const int32_t *id = purr_list_read(&w->heap, w->Tally.ids, i, sizeof(int32_t));
        if (id) h = PUT_OFF_MIX(h, *id);
    }
    return h;
}

// Targets in four chunks of one archetype and a chunk each of thirteen more, edited by rows far apart; some gone,
// and a hub; a singleton gathered into; events. (That every share there is has entries, and that two places can be
// one share's, is the engine's test's, jobs_a_gathering_systems_logs_run_is_shared_out_by_share: this game had 128
// archetypes of tagged targets for it once, and their C took twenty minutes to compile.)
static void did(const purr_world *w)
{
    PURR_CHECK(purr_list_count(w->Board.slots) == PLAIN + TAGGED);
    int gone = 0, hit = 0, plated = 0;
    bool chunks[PLAIN + TAGGED] = {false};
    int stored = 0; // The (archetype, chunk of its rows) pairs the targets are in
    for (int32_t i = 0; i < PLAIN + TAGGED; i++) {
        const purr_entity e = slot(w, i);
        if (!purr_entity_alive(&w->entities, e)) {
            gone++;
            continue;
        }
        const purr_location at = purr_entity_location(&w->entities, e);
        const uint32_t key = (at.archetype * 8u + (at.row >> 10)) % (PLAIN + TAGGED);
        if (i < PLAIN) PURR_CHECK((at.row >> 10) == (uint32_t)i >> 10); // The plain ones are where they were made: pairs share a chunk
        stored += !chunks[key];
        chunks[key] = true;
        const Health health = purr_get_Health(w, e);
        hit += health.hits != 0 && health.value != 1000;
        plated += purr_has_Armor(w, e) && purr_get_Armor(w, e).dents != 0;
    }
    // (The plain targets' three chunks and a fourth of their archetype, where the tagged ones with no tag are;
    // eleven archetypes of tagged ones with Armor and two without. The two of slots that end in 1 of 8 are empty)
    PURR_CHECK(gone == TAGGED / 8 && stored == 4 + 11 + 2);
    PURR_CHECK(hit > 4000 && plated > 3000);
    for (int k = 0; k < HUBS; k++) {
        const purr_entity hub = w->Board.hubs.at[k];
        if (k == 1) {
            PURR_CHECK(!purr_entity_alive(&w->entities, hub)); // Its slot is 5001
            continue;
        }
        PURR_CHECK(purr_entity_alive(&w->entities, hub));
        const Armor armor = purr_get_Armor(w, hub);
        PURR_CHECK(purr_get_Health(w, hub).value != 1000 && (armor.value != k || armor.dents != 0) && purr_get_Link(w, hub).walked != 0);
    }
    PURR_CHECK(purr_get_Health(w, w->Board.hot).hits != 0);
    // The powers are 0 to 4 over and over; ids 7, 218, ... 5915; one gun in fifty each tick
    PURR_CHECK(w->Tally.shots == GUNS * 2 * PUT_OFF_TICKS && w->Tally.heat != 0.0f && purr_list_count(w->Tally.ids) == 29 * PUT_OFF_TICKS);
    PURR_CHECK(purr_list_count(w->Log.seen) == GUNS / 50 * PUT_OFF_TICKS);
}

// Many, Few, One, Hot, Pair, Cross, Plate, Count and Strike ask, then Guard, Lean, Reach, Probe and Lends (Chase,
// Shout and Trail have no log that can be shared out):
// - One's targets are one chunk's and every entry of Cross's second Edit is of two chunks: in order, whatever an
//   entry counts for; so is every entry of Reach and of Lends' Borrow, which reads an entity of one chunk and
//   writes one of another;
// - Hot's hot target has 31 entries of 32, which are one thread's work whoever takes them: as the game ships
//   it's by what purrc reckons the other 187 whether they're worth another's (either, here);
// - the others' 6000 entries and more are in several shares, about evenly: worth it as it ships.
static const put_off_game game = {.word = "putoffshares", .same = same, .left = left, .did = did, .always = "SSKSSKSSSSSKSK",
                                  .ships = "SSK?SKSSSSSKSK"};

PURR_TEST(world_writes_put_off_and_run_by_share_are_one_threads)
{
    const uint32_t logged = put_off_fakes(&game);
#ifndef PURR_PUT_OFF_IN_ORDER
    // Each of the 6000 guns logs an entry in eleven of the seventeen systems each tick, two in Cross, in Plate, in
    // Trail and in Lends, three in Shout, and four or five in Count (one whose targets are all gone isn't logged)
    PURR_CHECK(logged >= (uint32_t)PUT_OFF_TICKS_ON_THREADS * GUNS * 25u);
    // Thirteen ticks on each of four pools as it ships and of three with every log shared that can be: fourteen
    // systems ask on each
    PURR_CHECK(put_off_ships[0] + put_off_ships[1] == 4u * PUT_OFF_TICKS_ON_THREADS * 14u);
    PURR_CHECK(put_off_always[0] == 3u * PUT_OFF_TICKS_ON_THREADS * 10u && put_off_always[1] == 3u * PUT_OFF_TICKS_ON_THREADS * 4u);
#else
    (void)logged;
#endif
}

#ifdef PURR_PUT_OFF_THREADS
PURR_TEST(world_writes_put_off_and_run_by_share_on_the_pool_are_one_threads)
{
    put_off_pool(&game);
}
#endif
