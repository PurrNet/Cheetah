// Unity's Tilemap changed by a game written in C# (compiler/csharp/tests/identity-tilemap, whose lowered Purr this is), run with
// the Tiles and Box2D packages at 50 ticks a second.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(type)                                                         \
    static purr_entity find_##type(void)                                   \
    {                                                                      \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {        \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (purr_has_##type(&world, e)) return e;                      \
        }                                                                  \
        return (purr_entity){0};                                           \
    }
FIND(Digger)
FIND(Miner)
FIND(Box2D_Box)

static void ticks(const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(&world);
}

static Digger digger(void) { return purr_get_Digger(&world, find_Digger()); }

// Has the digger do one of the things it does, and says what it is then
static Digger ask(const int what)
{
    const purr_entity e = find_Digger();
    Digger d = purr_get_Digger(&world, e);
    d.asks = what;
    purr_set_Digger(&world, e, d);
    ticks(1);
    return digger();
}

// What a cell has
static Seen look(const int x, const int y)
{
    world.Seen.where = (purr_int3){x, y, 0};
    ticks(1);
    return world.Seen;
}

static bool says(const purr_text text, const char *what)
{
    const purr_str s = purr_text_read(&world.heap, text);
    return (size_t)s.bytes == strlen(what) && memcmp(s.ptr, what, (size_t)s.bytes) == 0;
}

static float crate(void) { return purr_get_Box2D_Body(&world, find_Box2D_Box()).position.y; }

static bool same3(const purr_int3 a, const int x, const int y, const int z) { return a.x == x && a.y == y && a.z == z; }

// The gold under a crate is dug: what it says beside being a tile is read, its cell has the tile it leaves, and once that's dug
// too the crate falls in the hole, onto rubble that has no collider and through it
PURR_TEST(identity_tilemap_run_digs)
{
    purr_world_init(&world, 1.0f / 50.0f);
    ticks(60);
    PURR_CHECK(says(look(2, 2).tile, "Gold") && says(look(1, 2).tile, "Dirt") && says(look(2, 3).tile, "") && world.Seen.tiles == 15);
    PURR_CHECK(fabsf(crate() - 3.4f) < 0.02f);
    Digger d = ask(1);
    // 12 for what it's worth and how hard it is, 100 as it's gold, 200 as it's a Tile, 2000 for its name
    printf("    score %d, crate at %.3f\n", d.score, (double)crate());
    PURR_CHECK(d.dug == 1 && d.score == 12 + 100 + 200 + 2000);
    PURR_CHECK(says(look(2, 2).tile, "Dirt") && says(look(2, 3).tile, "Rubble") && says(world.Seen.found, "Gold "));
    ticks(30);
    PURR_CHECK(fabsf(crate() - 3.4f) < 0.02f);
    d = ask(1);
    PURR_CHECK(d.dug == 2 && d.score == 2312 + 200 + 400 && says(look(2, 2).tile, "") && says(world.Seen.found, "Gold Dirt "));
    ticks(60);
    printf("    crate at %.3f\n", (double)crate());
    PURR_CHECK(fabsf(crate() - 2.4f) < 0.02f);
    d = ask(1); // Nothing's there any more
    PURR_CHECK(d.dug == 2);
    purr_world_free(&world);
}

// Every cell gone over, gold made floor, and a box whose sides are moved as Unity's are
PURR_TEST(identity_tilemap_run_areas)
{
    purr_world_init(&world, 1.0f / 50.0f);
    ticks(1);
    const Digger d = ask(2);
    PURR_CHECK(d.score == 15 && says(look(2, 2).tile, "Floor") && says(look(2, 1).tile, "Dirt"));
    // (0,0,0)-(2,2,1), to x 5, from (-1,-1,-1), one to the right, and one higher
    PURR_CHECK(same3(d.last.position, 0, -1, -1) && same3(d.last.size, 6, 4, 2));
    purr_world_free(&world);
}

// A cell's own color, matrix, flags and collider, and what a tile that locks its color keeps
PURR_TEST(identity_tilemap_run_looks)
{
    purr_world_init(&world, 1.0f / 50.0f);
    ticks(1);
    PURR_CHECK(ask(3).score == 1);
    Seen s = look(2, 2);
    PURR_CHECK(says(s.tile, "Wall") && s.flags == 0 && s.collider == 0);
    PURR_CHECK(fabsf(s.color.r - 0.5f) < 1e-6f && s.color.g == 0 && s.color.b == 0 && s.color.a == 1 && s.matrix.c0.x == -1 && s.matrix.c1.y == 1);
    s = look(3, 2); // ...as its tile has it again, once refreshed
    PURR_CHECK(says(s.tile, "Wall") && s.flags == 1 && s.collider == 2 && s.color.g == 1 && s.matrix.c0.x == 1);
    purr_world_free(&world);
}

// Where cells are
PURR_TEST(identity_tilemap_run_places)
{
    purr_world_init(&world, 1.0f / 50.0f);
    ticks(1);
    const Digger d = ask(4);
    PURR_CHECK(d.middle.x == 2.5f && d.middle.y == 2.5f && d.corner.x == 3 && d.corner.y == 3);
    purr_world_free(&world);
}

// A block copied, a box filled and flooded, tiles swapped, and all of it cleared
PURR_TEST(identity_tilemap_run_fills)
{
    purr_world_init(&world, 1.0f / 50.0f);
    ticks(1);
    const Digger d = ask(5);
    // Dirt, gold, the wall, whose box is filled only as far as the map went, and the last rubble: what was flooded is dirt by then
    PURR_CHECK(d.score == 4);
    const Seen s = look(0, 0);
    PURR_CHECK(says(s.tile, "Dirt") && s.tiles == 1 && same3(s.least, 0, 0, 0) && same3(s.most, 1, 1, 1));
    purr_world_free(&world);
}

// One made with a map of its own: found by a search and a lookup, handed to a method, asked with every pattern, and to have a
// tile taken from it by the other
PURR_TEST(identity_tilemap_run_others)
{
    purr_world_init(&world, 1.0f / 50.0f);
    ticks(1);
    ask(6);
    ticks(1);
    const Miner m = purr_get_Miner(&world, find_Miner());
    printf("    kind %d, count %d, found %d\n", m.kind, m.count, m.found);
    PURR_CHECK(m.kind == 31); // Gold, which is soft, and a wall
    PURR_CHECK(m.count == 10 + 100 + 2 + 1000); // What gold is worth, no ore beside it, and how hard it is
    PURR_CHECK(m.found == 1 + 10 * (4 + 0 + 1) + 1000 && m.spare == Tiles_Tile_Gold);
    PURR_CHECK(says(look(0, 0).tile, "") && says(look(1, 0).tile, "Dirt")); // The other's
    PURR_CHECK(world.Seen.tiles == 14);
    purr_world_free(&world);
}
