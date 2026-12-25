// ScriptableObjects as the build's data, run: compiler/csharp/tests/identity-assets lowered, with its rows.tprefab for
// what Unity's bake writes of the TurretBlueprint assets, its objects.tprefab for the prefabs and
// identity_assets_run_scene.purr for the scene that holds the Yard. Every number below is worked out by hand from the C#.
//
// The rows: Basic costs 100, upgrades for 20 and 40, refunds 50, has one tag, one stage of 2 shots, a range of 3.5,
// makes a Gun and upgrades to Missile; Missile costs 150, upgrades for 60, refunds the field's 25, has two tags, stages
// of 1 and 3 shots, a range of 8, makes a Cannon, is of the High tier and upgrades to nothing. The Builder has 400:
//   1  Basic is affordable (400 >= 100 + 20): 300 left, a Gun made, refunds 50, tags 1, shots 2, range 3, priced
//      CostAt(1) + Total = 140 + 160, named 5 ("Basic"), and Missile next
//   2  Missile is affordable (300 >= 150 + 60): 150 left, a Cannon made, refunds 75, tags 3, shots 6, range 11, priced
//      300 + Total + Total (CostAt(1) is past its one upgrade) = 720, named 12, and none next
//   3  none: nothing
// `high` is the shop's High blueprints, Missile alone. The Builder's deal names no blueprint, so takes nothing off.
// The blueprint's Place makes the turret through the Builder's Make, and its Cooled takes a tick's length off the
// Builder's cooldown, 1 at first, each tick it buys: the tick's clock passed to a method of the row (unity-rest 5a).
// Each Turret made at level 0 rises to 1 the tick after (Rise): the Gun's does, the Cannon's comes at 2 and stays.

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool builder(Builder *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Builder(&world, e)) continue;
        *out = purr_get_Builder(&world, e);
        return true;
    }
    return false;
}

static int turrets(TurretBlueprint blueprint, int *level)
{
    int count = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Turret(&world, e)) continue;
        const Turret t = purr_get_Turret(&world, e);
        if (t.blueprint != blueprint) continue;
        *level = t.level;
        count++;
    }
    return count;
}

PURR_TEST(identity_assets_run_buys_what_the_blueprint_says)
{
    static const struct { int money, built, refunds, tags, range, priced, named, shots; } at[] = {
        {300, 1, 50, 1, 3, 300, 5, 2},
        {150, 2, 75, 3, 11, 720, 12, 6},
        {150, 2, 75, 3, 11, 720, 12, 6},
        {150, 2, 75, 3, 11, 720, 12, 6},
    };
    const float dt = 1.0f / 30.0f;
    purr_world_init(&world, dt);
    Builder b = {0};
    // The scene's Yard is made in the first tick: the ticks until the Builder has run once count for nothing
    for (int i = 0; i < 4 && !(builder(&b) && b.ticks == 1); i++) purr_world_tick(&world);
    PURR_REQUIRE(builder(&b) && b.ticks == 1);
    for (int k = 1; k <= (int)(sizeof at / sizeof at[0]); k++) {
        if (k > 1) purr_world_tick(&world);
        PURR_REQUIRE(builder(&b) && b.ticks == k);
        PURR_CHECK(b.money == at[k - 1].money);
        PURR_CHECK(b.built == at[k - 1].built);
        PURR_CHECK(b.refunds == at[k - 1].refunds);
        PURR_CHECK(b.tags == at[k - 1].tags);
        PURR_CHECK(b.range == at[k - 1].range);
        PURR_CHECK(b.priced == at[k - 1].priced);
        PURR_CHECK(b.named == at[k - 1].named);
        PURR_CHECK(b.shots == at[k - 1].shots);
        PURR_CHECK(b.high == 1);
        PURR_CHECK(b.cooldown == (k == 1 ? 1.0f - dt : (1.0f - dt) - dt));
        // The blueprint it goes on to: Missile after Basic, then none
        PURR_CHECK(b.turretToBuild == (k == 1 ? TurretBlueprint_Missile : 0));
    }
    // What was made is there, each turret with the blueprint its prefab names
    int level = -1;
    PURR_CHECK(turrets(TurretBlueprint_Basic, &level) == 1 && level == 1);
    PURR_CHECK(turrets(TurretBlueprint_Missile, &level) == 1 && level == 2);
    purr_world_free(&world);
}
