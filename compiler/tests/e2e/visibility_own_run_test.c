// Repairs made against what the player's machine worked out itself (purr_game.client_changes_sums, client_changes with
// those sums, client_changes_back), in the game of the repairs' test (visibility_repairs.purr). The server's ticks each
// make a change picked at random, and the player's machine predicts them: rightly, or as another change, or as none, so
// its own run has entities that came out otherwise, that the server has and it doesn't, and the other way. Whatever it
// had, it ends with the server's world, from no more than what the server would send a machine that said nothing. (How
// much less, in a game: visibility_traffic_test.c. Here most changes are to who may see a cell, which it can't foresee.)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "recipient_delta.h"
#include "purr_test.h"

#define PLAYERS 4u
#define ROUNDS 320u

static uint32_t seed = 0x51f491u;
static uint32_t roll(const uint32_t below)
{
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % below;
}

typedef struct change {
    int step, target, next;
} change;

static change picked(int *next)
{
    static const int STEPS[] = {1, 2, 3, 3, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 13, 14, 15, 16, 16, 17, 17, 18, 18,
                                20, 21, 22, 23, 24, 25, 27, 28, 29, 30, 0};
    change c = {STEPS[roll(sizeof STEPS / sizeof STEPS[0])], (int)roll(1299u), *next};
    if (roll(6u) == 0u) c.target = 10000 + (int)roll(200u);
    else if (roll(3u) == 0u && *next > 5000) c.target = 5000 + (int)roll((uint32_t)(*next - 5000));
    if (c.step == 17 || c.step == 18) *next += 1;
    if (c.step == 27) *next += 40;
    if (roll(40u) == 0u) c.step = roll(2u) ? 19 : 26; // Many at once: every sixteenth cell of the first gone, every cell's value
    return c;
}

static void ticked(purr_world *w, const change c)
{
    w->Control.step = c.step;
    w->Control.target = c.target;
    w->Control.next = c.next;
    purr_world_tick(w);
}

typedef struct repair {
    purr_writer plan, now, was;
    uint32_t changed;
    uint8_t apart[PURR_CLIENT_GROUPS_MOST / 8u];
} repair;

static bool made(repair *r, const purr_world *server, const purr_world *before, const purr_player_id player, const purr_client_sums *own)
{
    *r = (repair){.plan = {.grows = true}, .now = {.grows = true}, .was = {.grows = true}};
    return purr_game_api.client_changes(server, before, server, player, purr_game_api.client_rows(before), own, own ? r->apart : NULL, &r->plan, &r->now, &r->was, &r->changed, NULL);
}

// What it is on the wire: the plan, and what of `now` isn't in `was`
static uint32_t packed(const repair *r)
{
    uint32_t size = 0;
    uint8_t *bytes = purr_recipient_delta_pack(r->now.data, r->now.size, r->was.data, r->was.size, &size);
    free(bytes);
    return r->plan.size + size;
}

static void done(repair *r)
{
    free(r->plan.data);
    free(r->now.data);
    free(r->was.data);
}

// The player's world after the repair `r`, as a session takes it: false where it can't be, or isn't the server's
static bool taken(purr_world *to, const purr_world *confirmed, const purr_world *own, const purr_player_id player,
                  const repair *r, const uint32_t groups, const uint64_t hash)
{
    uint32_t was_size = 0;
    uint8_t *was = purr_game_api.client_changes_base(confirmed, player, r->plan.data, r->plan.size, &was_size, NULL);
    bool ok = was && was_size == r->was.size && !memcmp(was, r->was.data, was_size);
    if (ok) {
        purr_game_api.copy_world(to, groups ? own : confirmed);
        ok = (!groups || purr_game_api.client_changes_back(to, confirmed, player, r->apart, groups))
            && purr_game_api.apply_client_changes(to, r->plan.data, r->plan.size, r->now.data, r->now.size, was, was_size)
            && purr_game_api.client_hash(to, player) == hash;
    }
    free(was);
    return ok;
}

static purr_world server, before, confirmed, own, repaired;

PURR_TEST(visibility_own_run_ends_as_the_servers_world_whatever_it_predicted)
{
    purr_world_init(&server, 1.0f);
    for (int i = 0; i < 3; i++) ticked(&server, (change){0, 0, 5000});
    int next = 5000;
    uint64_t against = 0, whole = 0;
    uint32_t nothing = 0; // The most bytes of a repair where nothing came out otherwise
    uint32_t none = 0, all = 0, refused = 0, lies = 0;
    for (uint32_t p = 0; p < PLAYERS; p++) {
        const purr_player_id player = purr_player_from_index((int32_t)p);
        uint32_t size = 0;
        uint8_t *state = purr_game_api.client_state(&server, player, &size);
        PURR_REQUIRE(state && purr_game_api.load_client_state(&confirmed, state, size));
        free(state);
        for (uint32_t round = 0; round < ROUNDS / PLAYERS; round++) {
            purr_game_api.copy_world(&before, &server);
            purr_game_api.copy_world(&own, &confirmed);
            const uint32_t ticks = 1u + roll(8u), wrong = roll(4u); // Of each four of its predictions, how many are wrong
            for (uint32_t t = 0; t < ticks; t++) {
                const change c = picked(&next);
                change guessed = c;
                if (roll(4u) < wrong) guessed = roll(2u) ? (change){0, 0, c.next} : (change){(int)roll(19u), (int)roll(1299u), c.next};
                ticked(&server, c);
                ticked(&own, guessed);
                purr_game_api.client_hashes(&server, &player, 1u, &(uint64_t){0}, NULL); // As the server's tick checks it
            }
            const uint64_t hash = purr_game_api.client_hash(&server, player);
            purr_client_sums sums = {.count = PURR_CLIENT_GROUPS_MOST};
            PURR_REQUIRE(purr_game_api.client_changes_sums(&own, &confirmed, player, &sums));
            PURR_CHECK(sums.count && sums.count <= PURR_CLIENT_GROUPS_MOST && (sums.count & (sums.count - 1u)) == 0u);

            repair r, w; // Made against what it said, and as for a machine that said nothing
            PURR_REQUIRE(made(&r, &server, &before, player, &sums) && made(&w, &server, &before, player, NULL));
            uint32_t apart = 0;
            for (uint32_t i = 0; i < sums.count; i++) apart += r.apart[i >> 3] >> (i & 7u) & 1u;
            none += apart == 0u;
            all += apart == sums.count;
            const uint32_t said = packed(&r), silent = packed(&w);
            against += said;
            whole += silent;
            if (apart == 0u) nothing = said > nothing ? said : nothing;
            const bool ok = taken(&repaired, &confirmed, &own, player, &r, sums.count, hash);
            const bool ok_whole = taken(&repaired, &confirmed, NULL, player, &w, 0u, hash);
            if (!ok || !ok_whole) printf("    player %u, round %u, %u ticks, %u wrong of 4: %d %d\n", p, round, ticks, wrong, ok, ok_whole);
            PURR_CHECK(ok && ok_whole);

            // Two sums the same of a group that came out otherwise: what it says of that group is what the server finds
            purr_client_sums right = {.count = sums.count};
            PURR_REQUIRE(purr_game_api.client_changes_sums(&repaired, &confirmed, player, &right));
            if (apart && right.count == sums.count) {
                uint32_t skip = roll(apart), g = 0;
                for (; g < sums.count; g++) if ((r.apart[g >> 3] >> (g & 7u) & 1u) && skip-- == 0u) break;
                purr_client_sums lied = sums;
                lied.of[g] = right.of[g];
                repair l;
                PURR_REQUIRE(made(&l, &server, &before, player, &lied));
                PURR_CHECK(!(l.apart[g >> 3] >> (g & 7u) & 1u) && !taken(&repaired, &confirmed, &own, player, &l, sums.count, hash));
                done(&l);
                lies++;
            }
            // Bytes that aren't a repair: refused, or another world than the server's, and no harm done
            for (int i = 0; i < 6; i++) {
                repair bent = r;
                purr_writer *const w3[] = {&bent.plan, &bent.now};
                purr_writer *const of = w3[roll(2u)];
                uint8_t *const kept = of->data;
                of->data = malloc(of->size);
                PURR_REQUIRE(of->data);
                memcpy(of->data, kept, of->size);
                if (roll(3u) == 0u) of->size = roll(of->size);
                else of->data[roll(of->size)] ^= (uint8_t)(1u << roll(8u));
                // (`was` is what it has of what the plan names, so a bent plan's is another: not compared)
                uint32_t was_size = 0;
                uint8_t *was = purr_game_api.client_changes_base(&confirmed, player, bent.plan.data, bent.plan.size, &was_size, NULL);
                bool same = false;
                if (was) {
                    purr_game_api.copy_world(&repaired, &own);
                    same = purr_game_api.client_changes_back(&repaired, &confirmed, player, bent.apart, sums.count)
                        && purr_game_api.apply_client_changes(&repaired, bent.plan.data, bent.plan.size, bent.now.data, bent.now.size, was, was_size)
                        && purr_game_api.client_hash(&repaired, player) == hash;
                }
                refused += !same;
                free(was);
                free(of->data);
            }
            // It goes on from there, the waits and groups its own run made with it
            PURR_REQUIRE(taken(&repaired, &confirmed, &own, player, &r, sums.count, hash));
            purr_game_api.copy_world(&confirmed, &repaired);
            done(&r);
            done(&w);
        }
    }
    printf("    %u rounds: %.0f bytes a repair, %.0f to a machine that said nothing; %u with nothing otherwise, %u with everything; %u bent ones refused, %u alike by chance\n",
           ROUNDS, (double)against / ROUNDS, (double)whole / ROUNDS, none, all, refused, lies);
    PURR_CHECK(none > 100u && all > 20u && against < whole && nothing < 64u);
    PURR_CHECK(refused > ROUNDS * 5u && lies > 20u);
    purr_world_free(&server);
    purr_world_free(&before);
    purr_world_free(&confirmed);
    purr_world_free(&own);
    purr_world_free(&repaired);
}
