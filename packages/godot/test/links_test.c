#include <math.h>
#include <string.h>

#include "links.h"
#include "purr_test.h"

// What code reads and sets of a NavigationLink3D (links.purr), and the way over it

static purr_world w;

static void start(void)
{
    memset(&w, 0, sizeof w);
    purr_world_init(&w, 1.0f / 50.0f);
    for (int t = 0; t < 4; t++) purr_world_tick(&w);
}

static void order(Orders what, float x, float y, float z)
{
    w.Setup.order = what;
    w.Setup.at = (purr_float3){x, y, z};
    for (int t = 0; t < 3; t++) purr_world_tick(&w);
}

static bool at(purr_float3 p, float x, float y, float z) { return fabsf(p.x - x) < 0.001f && fabsf(p.y - y) < 0.001f && fabsf(p.z - z) < 0.001f; }
static bool crossed(void) { return w.Log.status == Navigation_PathStatus_Complete && purr_list_count(w.Log.corners) == 4; }
static bool on_layer(int layer) { return *(const bool *)purr_list_at(w.Log.layers, layer - 1, sizeof(bool)); }

// Its ends go with its node, and code reads them in the world and sets them there
PURR_TEST(link_ends_in_the_world)
{
    start();
    PURR_CHECK(at(w.Log.start, -2.5f, 0, 0) && at(w.Log.end, 2.5f, 1, 0) && crossed());
    order(Orders_Start, -2.25f, 0, 1);
    PURR_CHECK(at(w.Log.start, -2.25f, 0, 1) && at(w.Log.link.start, -0.5f, -0.5f, -1.625f) && at(w.Log.end, 2.5f, 1, 0) && crossed());
    order(Orders_End, 0, 4, 0); // over no ground
    PURR_CHECK(at(w.Log.end, 0, 4, 0) && at(w.Log.start, -2.25f, 0, 1) && !crossed());
    order(Orders_End, 3, 1, -1);
    PURR_CHECK(at(w.Log.end, 3, 1, -1) && crossed());
    purr_world_free(&w);
}

// A layer by its number, the last one too, and who walks it
PURR_TEST(link_by_its_layers)
{
    start();
    w.Setup.layer = 32;
    order(Orders_Layer, 0, 0, 0);
    PURR_CHECK(on_layer(1) && on_layer(32) && !on_layer(2) && w.Log.link.mask == (int32_t)0x80000001 && crossed());
    w.Setup.layer = 1;
    order(Orders_NoLayer, 0, 0, 0);
    PURR_CHECK(!on_layer(1) && on_layer(32) && !crossed());
    w.Setup.layer = 32;
    order(Orders_NoLayer, 0, 0, 0); // it has none, so nobody takes it
    PURR_CHECK(w.Log.link.mask == 0 && !crossed());
    w.Setup.layer = 1;
    order(Orders_Layer, 0, 0, 0);
    PURR_CHECK(crossed());
    purr_world_free(&w);
}

// One that's gone leads nowhere, and a corner where none begins has no ends
PURR_TEST(link_that_is_gone)
{
    start();
    order(Orders_Lose, 0, 0, 0);
    PURR_CHECK(!crossed());
    order(Orders_Corner, 0, 0, 0);
    PURR_CHECK(at(w.Log.entry, 0, 0, 0));
    purr_world_free(&w);
}
