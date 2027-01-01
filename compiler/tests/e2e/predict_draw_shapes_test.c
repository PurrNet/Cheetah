#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static void run_op(purr_world *w, const Op op)
{
    w->Op = op;
    purr_world_tick(w);
}

static bool near_eq(const double a, const double b)
{
    return fabs(a - b) < 1e-4;
}

// Verifies chunk-level page sharing (all-far chunks), mixed-chunk lane copies,
// sparse presence merging, rich far_lookup components (string + List<int>),
// whole-component purr_draw_whole, hierarchy world positions, spawns/destroys,
// and reparenting in purr_draw_reads.
PURR_TEST(predict_draw_shapes_timelines)
{
    static purr_world w, q;
    static purr_local local;
    static purr_views views;

    purr_world_init(&q, 1.0f / 60.0f);
    purr_world_tick(&q); // EarlySpawned Setup
    purr_local_init(&local);

    const purr_player_id p0 = purr_player_from_index(0);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, p0, 0u, false, false, "");
    const Refs r = q.Refs;

    // 1. Predicted world `w` starts as a copy of confirmed `q` and is tagged.
    purr_world_copy(&w, &q);
    purr_player_set near = {0};
    purr_game_api.predict_far(&w, p0, &near);

    // Baseline frame when w and q have identical component pages:
    local.Seen = (Seen){0};
    purr_frame(&w, NULL, 1.0f, &q, NULL, 1.0f, &local, &views);
    const Seen base = local.Seen;
    PURR_REQUIRE(base.units == 2204);
    PURR_REQUIRE(base.parts == 277);
    PURR_REQUIRE(base.buffs == 2);
    PURR_REQUIRE(base.owned == 1);
    PURR_REQUIRE(base.unowned == 1);
    PURR_REQUIRE(base.sumStacks == 43);

    // 2. Advance confirmed `q`:
    //    - Move `farUnit` (x: 220 -> 320, +100): its child `farChild` (world pos) AND all peers
    //      looking up `farUnit` via world.Get<Transform> must see +100 from confirmed `q`!
    //    - Change sparse `Buff` on `sparseFar` (in all-far chunk 1): stacks 33 -> 99 (+66),
    //      and also remove/add sparse Buff on another far unit in chunk 1.
    //    - Mutate rich `Note` (string + List<int>) on `richFar`: label "far0" -> "far42" (+1 len),
    //      nums [7,11] -> [7,11,42] (+1 count, +42 sum = +44 total).
    //    - Keep `w` on its older far state (only move `nearUnit` x: 5 -> 15 on `w`, and change
    //      `sparseNear` Buff stacks 10 -> 25 on `w`).
    run_op(&q, (Op){.kind = 1, .a = r.farUnit, .x = 320.0f});
    run_op(&q, (Op){.kind = 2, .a = r.sparseFar, .val = 99});
    run_op(&q, (Op){.kind = 6, .a = r.richFar, .val = 42});

    w.purr_predicting = false;
    run_op(&w, (Op){.kind = 1, .a = r.nearUnit, .x = 15.0f});
    run_op(&w, (Op){.kind = 2, .a = r.sparseNear, .val = 25});
    purr_game_api.predict_far(&w, p0, &near);

    local.Seen = (Seen){0};
    purr_frame(&w, NULL, 1.0f, &q, NULL, 1.0f, &local, &views);
    const Seen after_move = local.Seen;

    // `farUnit` moved +100 in `q`; `farChild` inherits `farUnit`'s +100;
    // `nearUnit` moved +10 in `w` (RANGE: near, OWNED: far so stays at 5 -> 0 delta!).
#ifdef OWNED
    const double near_dx = 0.0;
    const int64_t near_dstack = 0;
#else
    const double near_dx = 20.0; // nearUnit (+10) + nearChild (+10) + LookBuffs nearUnit (+10) = +30 total below
    const int64_t near_dstack = 15;
#endif
    const double expected_pos_dx = 200.0 + (near_dx > 0.0 ? 30.0 : 0.0) + 5.0; // farUnit (+100) + farChild (+100) + near (+30 in RANGE) + hero0.steps (+2) + hero1.steps (+3)
    PURR_REQUIRE(after_move.units == base.units);
    PURR_REQUIRE(after_move.parts == base.parts);
    PURR_REQUIRE(after_move.buffs == base.buffs);
    PURR_REQUIRE(near_eq(after_move.sumPosX - base.sumPosX, expected_pos_dx));
    // 2202 units have peer == farUnit -> sumPeerX increases by 2202 * 100.0
    PURR_REQUIRE(near_eq(after_move.sumPeerX - base.sumPeerX, 2202.0 * 100.0));
    // sparseFar gained +66 stacks from confirmed q; sparseNear gained +15 from w in RANGE only
    PURR_REQUIRE(after_move.sumStacks == base.sumStacks + 66 + near_dstack);
    // Note on richFar gained +1 label length, +1 list count, +42 list element = +44;
    // heroes query reads hero0.steps (+2 from w) and hero1.steps (+3 from q) across all 2204 units.
    PURR_REQUIRE(after_move.sumRich == base.sumRich + 44 + 5 * 2204);

    // 3. Entity-page mismatch (spawns & destroys in both q and w):
    //    Spawn a new far unit in `q` (x=350) and destroy `relic` in `q` (entity pages now differ ->
    //    exercises purr_draw_members + !same_ent fallback path in purr_draw_far_component).
    run_op(&q, (Op){.kind = 5, .a = (purr_entity){0}, .b = r.farUnit, .x = 350.0f, .val = 777});
    run_op(&q, (Op){.kind = 4, .a = r.relic});
    // Also remove Buff from sparseFar in `q` -> buffs count drops by 1 and stacks drop by 99.
    run_op(&q, (Op){.kind = 2, .a = r.sparseFar, .val = -1});

    local.Seen = (Seen){0};
    purr_frame(&w, NULL, 1.0f, &q, NULL, 1.0f, &local, &views);
    const Seen after_spawn = local.Seen;
    // +1 spawned far unit (x=350), -1 destroyed relic (x=250) -> unit count unchanged, posX +100
    // buffs dropped from 2 -> 1 (sparseFar at x=200 removed in q), and hero1.steps +3 on q
    PURR_REQUIRE(after_spawn.units == base.units);
    PURR_REQUIRE(after_spawn.buffs == 1);
    PURR_REQUIRE(after_spawn.sumStacks == 10 + near_dstack);
    PURR_REQUIRE(near_eq(after_spawn.sumPosX - after_move.sumPosX, 100.0 - 200.0 + 3.0));
    PURR_REQUIRE(after_spawn.sumRich == after_move.sumRich + 3 * 2204);

    // 4. Reparenting a far unit onto hero0 on `w` (predicted pick-up) and re-tagging:
    //    After re-tagging, the newly parented child is near and reads `w`'s position.
    w.purr_predicting = false;
    run_op(&w, (Op){.kind = 3, .a = r.farChild, .b = r.hero0});
    purr_game_api.predict_far(&w, p0, &near);
    PURR_REQUIRE(!purr_has_purr_far(&w, r.farChild));

    local.Seen = (Seen){0};
    purr_frame(&w, NULL, 1.0f, &q, NULL, 1.0f, &local, &views);
    // farChild is now under hero0 (x=0, local x=1 -> world x=1) instead of farUnit (x=320, local x=1 -> world x=321): -320
    // (plus w ran 1 more op -> hero0.steps +1 in LookOwn)
    PURR_REQUIRE(near_eq(local.Seen.sumPosX - after_spawn.sumPosX, -320.0 + 1.0));

    purr_local_free(&local);
    purr_world_free(&w);
    purr_world_free(&q);
}
