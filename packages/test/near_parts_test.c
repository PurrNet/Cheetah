// A player's things in the ticks their machine predicts under Prediction.Owned, whose shape or wheels are entities of their
// own (near_parts.purr): they go as in the match, to the bit, from every few ticks of it, with what the other player does
// guessed right and wrong, and with nothing kept between ticks. The other's stay as confirmed.

#include <stdio.h>
#include <string.h>

#include "near_parts.h"
#include "purr_test.h"

#if NEAR_PARTS_3D
typedef Box3D_Body BODY;
#define HAS_PART purr_has_Box3D_Part
#define GET_PART purr_get_Box3D_Part
#define GET purr_get_Box3D_Body
#define KEEP b3t_keep
#define TEST(name) PURR_TEST(box3d_##name)
#else
typedef Box2D_Body BODY;
#define HAS_PART purr_has_Box2D_Part
#define GET_PART purr_get_Box2D_Part
#define GET purr_get_Box2D_Body
#define KEEP b2t_keep
#define TEST(name) PURR_TEST(box2d_##name)
#endif
void KEEP(bool on);

enum { TICKS = 260, AHEAD = 12, EVERY = 5 };

static purr_world went[TICKS + 1];
static Controls pressed[TICKS][2];

static bool mine(const purr_world *w, const purr_entity e)
{
    return purr_has_Owner(w, e) && purr_player_index(purr_get_Owner(w, e).player) == 0;
}

// How many things of `p`, predicted from `from`, aren't as they're to be: the player's as in `is`, the other's as in `from`
static int wrong(const purr_world *p, const purr_world *from, const purr_world *is, int *seen)
{
    int bad = 0;
    for (uint32_t i = 0; i < is->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&is->entities, i);
        if (HAS_PART(is, e)) {
            const bool its = mine(is, GET_PART(is, e).of);
            if (purr_entity_alive(&p->entities, e) ? purr_has_purr_far(p, e) == its : its) bad++;
        }
        if (!purr_has_Item(is, e)) continue;
        const bool its = mine(is, e);
        if (!its && !purr_entity_alive(&from->entities, e)) continue;
        seen[its]++;
        if (!purr_entity_alive(&p->entities, e)) {
            bad++;
            continue;
        }
        BODY now = GET(p, e);
        const BODY then = GET(its ? is : from, e);
        now.id = then.id; // Which body it is in C's world, which differs between worlds
        if (memcmp(&now, &then, sizeof now) == 0) continue;
        if (++bad == 1) {
            printf("    %s, tick %d: at %g %g, not %g %g\n", its ? "mine" : "the other's", is->Time.tick, (double)now.position.x,
                   (double)now.position.y, (double)then.position.x, (double)then.position.y);
        }
    }
    return bad;
}

static int runs(const bool right)
{
    static purr_world p, was;
    const purr_player_id me = purr_player_from_index(0);
    int bad = 0, seen[2] = {0};
    for (int t = 1; t + AHEAD <= TICKS && !bad; t += EVERY) {
        purr_player_set near = {0};
        purr_world_copy(&p, &went[t]);
        PURR_CHECK(purr_game_api.predict_far(&p, me, &near));
        for (int k = 0; k < AHEAD; k++) {
            p.inputs[0] = pressed[t + k][0];
            p.inputs[1] = right ? pressed[t + k][1] : (Controls){.make = k == 3};
            purr_world_copy(&was, &p);
            purr_world_tick(&p);
            if (!purr_game_api.predict_born(&p, &was, me, &near)) PURR_CHECK(purr_game_api.predict_far(&p, me, &near));
            bad += wrong(&p, &went[t], &went[t + k + 1], seen);
        }
    }
    PURR_CHECK(seen[0] > 1000 && seen[1] > 1000);
    purr_world_free(&was);
    purr_world_free(&p);
    return bad;
}

TEST(what_a_predicted_body_is_made_of_goes_with_it)
{
    KEEP(true);
    purr_world_init(&went[0], 1.0f / 60.0f);
    for (uint32_t i = 0; i < 2u; i++) purr_game_api.player_joined(&went[0], purr_player_from_index(i));
    for (int t = 0; t < TICKS; t++) {
        purr_world_copy(&went[t + 1], &went[t]);
        for (int i = 0; i < 2; i++) {
            pressed[t][i] = (Controls){.push = (t / (i ? 31 : 43)) % 3 - 1.0f, .make = t > 30 && t % (i ? 17 : 23) == 0};
            went[t + 1].inputs[i] = pressed[t][i];
        }
        purr_world_tick(&went[t + 1]);
        purr_world_hash(&went[t + 1]); // As a client does each confirmed tick: only what was hashed is kept between ticks
    }
    float most = 0.0f, least = 1e9f;
    for (uint32_t i = 0; i < went[TICKS].entities.next_unused; i++) { // All of them stand on the ground, on what they have for it
        const purr_entity e = purr_entity_in_slot(&went[TICKS].entities, i);
        if (!purr_has_Item(&went[TICKS], e) || !mine(&went[TICKS], e)) continue;
        const float y = GET(&went[TICKS], e).position.y;
        if (y > most) most = y;
        if (y < least) least = y;
    }
    PURR_CHECK(least > 0.3f && most <= 3.0f);
    for (int kept = 1; kept >= 0; kept--) {
        KEEP(kept);
        for (int right = 1; right >= 0; right--) PURR_CHECK(runs(right) == 0);
    }
    KEEP(true);
    for (int t = 0; t <= TICKS; t++) purr_world_free(&went[t]);
}
