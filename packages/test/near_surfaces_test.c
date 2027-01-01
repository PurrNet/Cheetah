// Belts and ways to mix in a client's predicted ticks of what's near its player (near_surfaces.purr), against the match's own:
// from every few ticks of it, some predicted on, with what the other player does guessed right and wrong, and that player far
// and beside. Whatever is near comes out as in the match, to the bit, whatever is far stays as confirmed, in C's world too,
// and the match goes on from there as it did. Again with nothing kept between ticks, and with Box3D's state in one arena, in
// several, and in another every tick.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "near_surfaces.h"
#include "purr/resident.h"
#include "purr_test.h"

#if NEAR_SURFACES_3D
typedef Box3D_Body BODY;
#define GET purr_get_Box3D_Body
#define KEEP b3t_keep
#define MOTION b3t_body_motion
#define CHECK_ALL() b3t_check(true, true)
#define TEST(name) PURR_TEST(box3d_##name)
void b3t_check(bool on, bool whenever);
enum { ARENAS = 3, SAME_STAMPS = true };
#else
typedef Box2D_Body BODY;
#define GET purr_get_Box2D_Body
#define KEEP b2t_keep
#define MOTION b2t_body_motion
#define CHECK_ALL() b2t_check(true, true)
#define TEST(name) PURR_TEST(box2d_##name)
void b2t_check(bool on, bool whenever);
enum { ARENAS = 1, SAME_STAMPS = false }; // A predicted tick's says which of its worlds Box2D ran it in
#endif
void KEEP(bool on);
bool MOTION(int64_t body, float *out);

enum { TICKS = 340, AHEAD = 12, EVERY = 7 };

static purr_world went[TICKS + 1];
static Controls pressed[TICKS + 1][2];
static uint64_t ahead[TICKS + 1][AHEAD]; // What each predicted tick came to, with everything kept

static bool same_place(const BODY *b)
{
    float at[13];
    PURR_CHECK(MOTION(b->id, at));
#if NEAR_SURFACES_3D
    return at[0] == b->position.x && at[1] == b->position.y && at[2] == b->position.z;
#else
    return at[0] == b->position.x && at[1] == b->position.y;
#endif
}

// How many things of `p`, predicted from `from`, aren't as they're to be: near ones as in `is`, the far ones as in `from`
static int wrong(const purr_world *p, const purr_world *from, const purr_world *is, const int tick, const int by, int *nears, int *fars)
{
    int bad = 0;
    for (uint32_t i = 0; i < is->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&is->entities, i);
        if (!purr_has_Item(is, e)) continue;
        const int lane = purr_get_Item(is, e).lane;
        const bool far = purr_has_purr_far(p, e);
        const BODY now = GET(p, e), then = GET(far ? from : is, e);
        *(far ? fars : nears) += 1;
        if (memcmp(&now, &then, sizeof now) == 0 && (!far || same_place(&now))) continue;
        if (++bad <= 2) {
            float at[13] = {0};
            MOTION(now.id, at);
            printf("    lane %d, %s, %d ticks on from %d: at %g %g, not %g %g (and in C's world %g %g)\n", lane, far ? "far" : "near", by, tick,
                   (double)now.position.x, (double)now.position.y, (double)then.position.x, (double)then.position.y, (double)at[0], (double)at[1]);
        }
    }
    return bad;
}

static int runs(const bool beside, const bool right, const bool kept)
{
    static purr_world p, after;
    const purr_player_id me = purr_player_from_index(0);
    int bad = 0, nears = 0, fars = 0;
    for (int t = 20; t + AHEAD <= TICKS; t += EVERY) {
        purr_player_set near = {0};
        purr_world_copy(&p, &went[t]);
        PURR_CHECK(purr_game_api.predict_far(&p, me, &near));
        PURR_CHECK(purr_players_has(&near, 1) == (beside && !OWNED));
        for (int k = 0; k < AHEAD; k++) {
            p.inputs[0] = pressed[t + k][0];
            if (right) p.inputs[1] = pressed[t + k][1];
            purr_world_tick(&p);
            bad += wrong(&p, &went[t], &went[t + k + 1], t, k + 1, &nears, &fars);
            if (!SAME_STAMPS) continue;
            if (right && kept) ahead[t][k] = purr_world_hash(&p);
            else if (right && ahead[t][k] != purr_world_hash(&p)) {
                printf("    %d ticks on from %d came out otherwise with nothing kept\n", k + 1, t);
                bad++;
            }
        }
        purr_world_copy(&after, &went[t]); // The tick that is confirmed next
        for (int i = 0; i < 2; i++) after.inputs[i] = pressed[t][i];
        purr_world_tick(&after);
        if (purr_world_hash(&after) != purr_world_hash(&went[t + 1])) {
            printf("    tick %d came out otherwise after predicted ones\n", t + 1);
            bad++;
        }
        if (bad > 4) break;
    }
    PURR_CHECK(nears > 1000 && fars > 1000);
    purr_world_free(&p);
    purr_world_free(&after);
    return bad;
}

static void match(const bool beside)
{
    static purr_world beside_it;
    // Another arena every tick first: only then have two of them been filled as often, and would pass for one another
    for (int arenas = ARENAS - 1; arenas >= 0; arenas--) {
        int otherwise = 0;
        purr_resident_arenas_test(arenas == 0 ? 1 : 0, arenas == 2);
        CHECK_ALL();
        purr_world_init(&went[0], 1.0f / 60.0f);
        went[0].Told.beside = beside;
        for (int i = 0; i < 2; i++) purr_game_api.player_joined(&went[0], purr_player_from_index((uint32_t)i));
        for (int t = 0; t < TICKS; t++) {
            purr_world_copy(&went[t + 1], &went[t]);
            for (int i = 0; i < 2; i++) {
                pressed[t][i].push = (t / (i ? 11 : 17)) % 3 - 1.0f;
                went[t + 1].inputs[i] = pressed[t][i];
            }
            purr_world_tick(&went[t + 1]);
            purr_world_hash(&went[t + 1]); // As a client does each confirmed tick: only what was hashed is kept between ticks
            purr_world_copy(&beside_it, &went[t]); // ...and as another client of the same match in this process
            for (int i = 0; i < 2; i++) beside_it.inputs[i] = pressed[t][i];
            purr_world_tick(&beside_it);
            otherwise += purr_world_hash(&beside_it) != purr_world_hash(&went[t + 1]);
        }
        if (otherwise) printf("    %d ticks came out otherwise in a second match beside the first, arenas %d\n", otherwise, arenas);
        PURR_CHECK(otherwise == 0);
        for (int kept = 1; kept >= 0; kept--) {
            KEEP(kept);
            for (int right = 1; right >= 0; right--) {
                const int bad = runs(beside, right, kept);
                if (bad) printf("    %s, %s, %s, arenas %d\n", beside ? "beside" : "far", right ? "right" : "wrong", kept ? "kept" : "nothing kept", arenas);
                PURR_CHECK(bad == 0);
            }
        }
        KEEP(true);
        for (int t = 0; t <= TICKS; t++) purr_world_free(&went[t]);
    }
    purr_world_free(&beside_it);
    purr_resident_arenas_test(0, false);
}

#if OWNED
// What becomes the player's in a predicted tick moves on from the next one on, as fast as it went, from where it was confirmed
TEST(what_becomes_mine_as_it_moves_goes_on)
{
    enum { TAKEN = 60, BEFORE = 3 };
    static purr_world w, p;
    KEEP(true);
    purr_resident_arenas_test(0, false);
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 2; i++) purr_game_api.player_joined(&w, purr_player_from_index((uint32_t)i));
    while (w.Time.tick < TAKEN - BEFORE) purr_world_tick(&w);
    purr_world_hash(&w);
    const purr_entity e = w.Told.drifter;
    const float x = GET(&w, e).position.x;
    purr_world_copy(&p, &w);
    while (p.Time.tick < TAKEN + 10) {
        purr_player_set near = {0}; // Whose everything is, is looked at again before each tick (session.c)
        PURR_CHECK(purr_game_api.predict_far(&p, purr_player_from_index(0), &near));
        const bool mine = !purr_has_purr_far(&p, e);
        const float was = GET(&p, e).position.x;
        purr_world_tick(&p);
        const BODY now = GET(&p, e);
        const float gone = now.position.x - was;
        const bool right = now.velocity.x == 3 && (mine ? gone > 0.049f && gone < 0.051f : gone == 0);
        if (!right) printf("    tick %d, %s: %g on, at %g\n", p.Time.tick, mine ? "mine" : "far", (double)gone, (double)now.velocity.x);
        PURR_CHECK(right);
    }
    PURR_CHECK(GET(&p, e).position.x > x + 0.4f);
    purr_world_free(&p);
    purr_world_free(&w);
}
#endif

TEST(near_ticks_go_as_the_match_on_belts_and_ways_to_mix) { match(false); }
TEST(near_ticks_go_as_the_match_on_belts_with_another_player_beside) { match(true); }
