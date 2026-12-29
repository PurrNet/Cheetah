#include "game.h"
#include "purr_test.h"

static purr_world world;

// Namespace blocks: several namespaces in one file, one opened twice, blocks
// inside blocks and inside a file's own namespace, each declaration named in C
// by the namespace it's in.
PURR_TEST(namespace_blocks_put_declarations_in_their_namespace)
{
    purr_world_init(&world, 1.0f);
    const purr_entity e = purr_entity_in_slot(&world.entities, 1);
    PURR_REQUIRE(purr_has_Combat_Health(&world, e) && purr_has_Game_Items_Bag(&world, e));
    PURR_CHECK(purr_get_Combat_Health(&world, e).hp == 10);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.global == 107);            // The global Double
    PURR_CHECK(world.Seen.combat == 14);             // Combat's, in its second block
    PURR_CHECK(world.Seen.rules == 23);              // Rules.Raise through Combat's Double: 10 * 2 + 3, under the limit
    PURR_CHECK(world.Seen.stance == Combat_Stance_High);
    PURR_CHECK(world.Seen.order == 123);             // [After] by a block's plain name, and by a qualified one from outside
    PURR_CHECK(world.Seen.bag == 4 * 10 + 3);        // Game.Items from two files; Game.Scale from around it; CRIT by `using`
    PURR_CHECK(world.Seen.tool == 23 + 5);           // Tools.Sharpen by `using`, and Game.Tools.Deep.Edge
    PURR_CHECK(world.Seen.read == 25 + 30);          // Combat.Rules.Limit { ... }.Cap(40), and { }.most
    PURR_CHECK(world.Seen.hits == 3);                // A handler in the block of its event
    PURR_CHECK(purr_get_Combat_Health(&world, e).hp == 23);
}
