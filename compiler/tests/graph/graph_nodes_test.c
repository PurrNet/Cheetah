// A game written as a graph (graph_nodes.purrgraph), with the nodes a .purr file made a graph doesn't have: a
// statement whose value is kept, text and code nodes with inputs, a value wired to two inputs, an else-if chain,
// reroutes (knots on wires) and nodes nothing reaches.
#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(graph_nodes_run_as_written)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Results.summed == 0);

    purr_world_tick(&world);
    PURR_CHECK(world.Results.counted == 1); // Bump ran once...
    PURR_CHECK(world.Results.kept == 2);    // ...and its value was read twice
    PURR_CHECK(world.Results.text == 13);   // a * b + 1, a 3 and b 4
    PURR_CHECK(world.Results.code == 10);   // Twice(n), n 5
    PURR_CHECK(world.Results.summed == 5);
    PURR_CHECK(world.Results.fanned == 14);
    PURR_CHECK(world.Results.chain == 1);
    PURR_CHECK(world.Results.knotted == 64); // -(-3) + 7 * 7 + Twice(6), each through a knot

    purr_world_tick(&world);
    PURR_CHECK(world.Results.counted == 2);
    PURR_CHECK(world.Results.kept == 4);
    PURR_CHECK(world.Results.summed == 10);
    PURR_CHECK(world.Results.chain == 2);

    purr_world_tick(&world);
    PURR_CHECK(world.Results.chain == 3);
}
