// Exercises the non-heapy projection hash and input-mask paths with >256 players:
// heap scratch (>256 recipients, >8 audience words), duplicate/invalid/server recipients,
// raw float NaN folding and -0 vs +0 distinction, zero-byte tags, [Native] fields,
// component overrides, scene visibility, holes, and entity snaps.

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

extern const purr_game purr_game_api;

enum { PLAYERS = PURR_GAME_PLAYERS, SERVER = PLAYERS };

static float f32_bits(uint32_t bits)
{
    float v;
    memcpy(&v, &bits, sizeof v);
    return v;
}

static void check_player_projection(const purr_world *server, int p, uint64_t expected_hash)
{
    const purr_player_id player = purr_player_from_index(p);
    uint32_t size = 0;
    uint8_t *bytes = purr_game_api.client_state(server, player, &size);
    PURR_REQUIRE(bytes != NULL);
    purr_world client = {0};
    PURR_REQUIRE(purr_game_api.load_client_state(&client, bytes, size));
    const uint64_t h_single = purr_game_api.client_hash(&client, player);
    PURR_CHECK(h_single == expected_hash);
    PURR_CHECK(purr_game_api.client_hash(server, player) == expected_hash);
    // Duplicate and invalid recipients on both server and projected client worlds
    const purr_player_id probe[5] = {player, (purr_player_id){0}, player, purr_player_from_index(SERVER), (purr_player_id){999}};
    uint64_t sh[5] = {0}, ch[5] = {0};
    purr_game_api.client_hashes(server, probe, 5, sh, NULL);
    purr_game_api.client_hashes(&client, probe, 5, ch, NULL);
    PURR_CHECK(sh[0] == expected_hash && sh[2] == expected_hash);
    PURR_CHECK(ch[0] == expected_hash && ch[2] == expected_hash);
    purr_world_free(&client);
    free(bytes);
}

static void check_all_300(const purr_world *w)
{
    purr_player_id all[PLAYERS];
    uint64_t hashes[PLAYERS];
    for (int i = 0; i < PLAYERS; i++) all[i] = purr_player_from_index(i);
    // count == 0 must be a clean no-op
    purr_game_api.client_hashes(w, all, 0, hashes, NULL);
    // count == 300 (>256) exercises heap sums/rec_inputs and >8-word audiences
    purr_game_api.client_hashes(w, all, PLAYERS, hashes, NULL);
    const int sample[] = {0, 1, 63, 64, 150, 255, 256, 299};
    for (size_t k = 0; k < sizeof sample / sizeof sample[0]; k++) {
        check_player_projection(w, sample[k], hashes[sample[k]]);
    }
}

static void check_input_masks_agree(const purr_world *w)
{
    const purr_player_id recs[4] = {
        purr_player_from_index(0),
        purr_player_from_index(1),
        purr_player_from_index(150),
        purr_player_from_index(299),
    };
    uint8_t *masks = calloc(4u * (SERVER + 1u), 1);
    Controls none = {.weapon = 99};
    PURR_REQUIRE(masks != NULL);
    purr_game_api.client_input_masks(w, recs, 4, masks, &none);
    PURR_CHECK(none.weapon == 0 && !none.fire);
    for (int r = 0; r < 4; r++) {
        Controls all[SERVER + 1];
        for (int s = 0; s <= SERVER; s++) all[s] = (Controls){.weapon = 77, .fire = true};
        purr_game_api.filter_client_inputs(w, recs[r], all);
        for (int s = 0; s <= SERVER; s++) {
            Controls one = {.weapon = 77, .fire = true};
            purr_game_api.filter_client_input(w, recs[r], (uint32_t)s, &one);
            const bool a = masks[(size_t)r * (SERVER + 1u) + (size_t)s] != 0;
            const bool b = all[s].weapon == 77;
            const bool c = one.weapon == 77;
            PURR_CHECK(a == b && b == c);
        }
    }
    free(masks);
}

PURR_TEST(visibility_plain_hash_300_players_and_edge_cases)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    const int joiners[] = {0, 1, 63, 64, 150, 255, 256, 299};
    for (size_t k = 0; k < sizeof joiners / sizeof joiners[0]; k++) {
        purr_game_api.player_joined(&w, purr_player_from_index(joiners[k]));
    }
    purr_world_tick(&w);
    for (size_t k = 0; k < sizeof joiners / sizeof joiners[0]; k++) {
        Controls in = {.move = {(float)(k + 1), -(float)(k + 1)}, .weapon = (int)k, .fire = (k & 1u) != 0};
        purr_game_api.set_input(&w, purr_player_from_index(joiners[k]), &in);
    }
    purr_world_tick(&w);
    check_all_300(&w);
    check_input_masks_agree(&w);

    // Steps 1..5: overrides, hidden scene, hole+sparse removal, respawn+restore, non-uniform input mask
    for (int step = 1; step <= 5; step++) {
        w.Control.step = step;
        purr_world_tick(&w);
        check_all_300(&w);
        check_input_masks_agree(&w);
    }

    // [Native] field changes must not alter projection hash; public field changes must
    const purr_player_id p0 = purr_player_from_index(0);
    const uint64_t before_native = purr_game_api.client_hash(&w, p0);
    Note n = purr_get_Note(&w, w.Control.pub);
    n.scratch = 0x123456789abcdefLL;
    purr_set_Note(&w, w.Control.pub, n);
    PURR_CHECK(purr_game_api.client_hash(&w, p0) == before_native);
    n.active = !n.active;
    purr_set_Note(&w, w.Control.pub, n);
    PURR_CHECK(purr_game_api.client_hash(&w, p0) != before_native);

    // Raw float component: ARM quiet NaN (0x7fc00000) folds identically to x86 quiet NaN (0xffc00000),
    // while -0.0f != +0.0f and custom NaN payloads stay distinct
    Runner r = purr_get_Runner(&w, w.Control.pub);
    r.x = f32_bits(0x00000000u);
    purr_set_Runner(&w, w.Control.pub, r);
    const uint64_t h_pos0 = purr_game_api.client_hash(&w, p0);
    r.x = f32_bits(0x80000000u);
    purr_set_Runner(&w, w.Control.pub, r);
    const uint64_t h_neg0 = purr_game_api.client_hash(&w, p0);
    PURR_CHECK(h_pos0 != h_neg0);
    r.x = f32_bits(0x7fc00000u);
    purr_set_Runner(&w, w.Control.pub, r);
    const uint64_t h_nan_arm = purr_game_api.client_hash(&w, p0);
    r.x = f32_bits(0xffc00000u);
    purr_set_Runner(&w, w.Control.pub, r);
    const uint64_t h_nan_x86 = purr_game_api.client_hash(&w, p0);
    PURR_CHECK(h_nan_arm == h_nan_x86);
    check_player_projection(&w, 0, h_nan_x86);

    // Entity snaps transition correction_marks 0 -> 1 and must change projection hash
    const uint64_t before_snap = purr_game_api.client_hash(&w, p0);
    purr_entity_snap(&w.entities, w.Control.snapped);
    const uint64_t after_snap = purr_game_api.client_hash(&w, p0);
    PURR_CHECK(after_snap != before_snap);
    check_player_projection(&w, 0, after_snap);

    purr_world_free(&w);
}
