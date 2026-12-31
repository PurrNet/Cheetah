#include <math.h>
#include <stdio.h>
#include <string.h>

#include "purr_test.h"
#include "tile_layers.h"

// What simulated code does to a TileMapLayer and asks of it, by Godot's rules (packages/godot/tiles.purr), and what stands on it

static purr_world w;

static void start(void)
{
    purr_world_free(&w);
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
}

static void ticks(int count) { for (int t = 0; t < count; t++) purr_world_tick(&w); }

static void order(Orders what, int x, int y)
{
    w.Told.order = what;
    w.Told.cell = (purr_int2){x, y};
    ticks(1);
}

static void set(int x, int y, int source, int across, int down, int alternative)
{
    w.Told.source = source, w.Told.atlas = (purr_int2){across, down}, w.Told.alternative = alternative;
    order(Orders_Set, x, y);
}

static bool is(int source, int across, int down, int alternative)
{
    const bool its = w.Told.itsSource == source && w.Told.itsAtlas.x == across && w.Told.itsAtlas.y == down && w.Told.itsAlternative == alternative;
    if (!its) printf("    it's %d, (%d, %d), %d\n", w.Told.itsSource, w.Told.itsAtlas.x, w.Told.itsAtlas.y, w.Told.itsAlternative);
    return its;
}

static bool at(purr_int2 cell, int x, int y) { return cell.x == x && cell.y == y; }
static bool near2(purr_float2 v, float x, float y) { return fabsf(v.x - x) < 0.001f && fabsf(v.y - y) < 0.001f; }
static float height(void) { return purr_get_Box2D_Body(&w, w.There.box).position.y; }
static bool stands(float y)
{
    const float its = height();
    if (fabsf(its - y) > 0.5f) printf("    it's at %g, not %g\n", (double)its, (double)y);
    return fabsf(its - y) <= 0.5f;
}

PURR_TEST(tile_layer_cells)
{
    start();
    order(Orders_Ask, -10, 5);
    PURR_CHECK(is(0, 0, 0, 0) && purr_list_count(w.Told.used) == 40);
    PURR_CHECK(at(w.Told.rect.position, -10, 5) && at(w.Told.rect.size, 20, 2));
    set(0, 0, 0, 1, 0, 0);
    PURR_CHECK(is(0, 1, 0, 0) && w.Told.tile == (int)Tiles_Tile_Ramp && purr_list_count(w.Told.used) == 41 && purr_list_count(w.Told.of) == 1);
    PURR_CHECK(at(w.Told.rect.position, -10, 0) && at(w.Told.rect.size, 20, 7));
    // Another alternative of the same tile, and one turned over
    set(0, 0, 0, 0, 0, 1);
    PURR_CHECK(is(0, 0, 0, 1) && w.Told.tile == (int)Tiles_Tile_Other && !w.Told.flipped);
    set(0, 0, 0, 1, 0, 4096 | 16384);
    PURR_CHECK(is(0, 1, 0, 4096 | 16384) && w.Told.flipped && w.Told.transposed && purr_list_count(w.Told.of) == 1);
    // A scene is a tile with no TileData
    set(0, 0, 2, 0, 0, 3);
    PURR_CHECK(is(2, 0, 0, 3) && w.Told.tile == 0);
    // One the TileSet hasn't got empties the cell, and so does any id of -1
    set(0, 0, 0, 7, 7, 0);
    PURR_CHECK(is(-1, -1, -1, -1) && w.Told.tile == 0 && purr_list_count(w.Told.used) == 40);
    set(1, 5, -1, 0, 0, 0);
    PURR_CHECK(is(-1, -1, -1, -1) && purr_list_count(w.Told.used) == 39);
    order(Orders_Erase, -10, 5);
    order(Orders_Erase, -10, 6);
    order(Orders_Erase, -10, 6);
    PURR_CHECK(purr_list_count(w.Told.used) == 37 && at(w.Told.rect.position, -9, 5) && at(w.Told.rect.size, 19, 2));
    order(Orders_Clear, 0, 0);
    PURR_CHECK(purr_list_count(w.Told.used) == 0 && at(w.Told.rect.position, 0, 0) && at(w.Told.rect.size, 0, 0));
    set(-40, 70, 0, 0, 0, 0);
    PURR_CHECK(purr_list_count(w.Told.used) == 1 && at(w.Told.rect.position, -40, 70) && at(w.Told.rect.size, 1, 1));
}

PURR_TEST(tile_layer_places)
{
    start();
    w.Told.place = (purr_float2){-17, 33};
    w.Told.neighbor = 7;
    order(Orders_Ask, -2, 3);
    PURR_CHECK(near2(w.Told.local, -24, 56) && at(w.Told.map, -2, 2) && at(w.Told.beside, -3, 4) && purr_list_count(w.Told.around) == 4);
    // Out of a node that's scaled to two and turned a quarter, and back
    PURR_CHECK(near2(w.Told.away, 100 - 66, 50 - 34) && near2(w.Told.back, -17, 33));
    // Rows of hexagons, every other one half a cell over
    w.Told.hexes = true;
    static const int places[][2] = {{0, 0}, {1, 0}, {0, 1}, {-1, -1}, {3, -3}, {-5, 4}};
    for (int i = 0; i < 6; i++) {
        const int x = places[i][0], y = places[i][1];
        w.Told.place = (purr_float2){(float)x * 16 + (y & 1 ? 8.0f : 0.0f) + 3, (float)y * 12 - 3};
        order(Orders_Ask, x, y);
        PURR_CHECK(near2(w.Told.local, (float)x * 16 + (y & 1 ? 8.0f : 0.0f), (float)y * 12) && at(w.Told.map, x, y) && purr_list_count(w.Told.around) == 6);
        w.Told.neighbor = 2; // The bottom right side
        order(Orders_Ask, x, y);
        PURR_CHECK(at(w.Told.beside, x + (y & 1), y + 1));
        w.Told.neighbor = 4; // The bottom one, which they haven't got
        order(Orders_Ask, x, y);
        PURR_CHECK(at(w.Told.beside, x, y));
    }
}

static bool is_at(float x, float y, float angle)
{
    const bool its = near2(w.Told.itsPlace, x, y) && fabsf(w.Told.itsAngle - angle) < 0.001f;
    if (!its) printf("    it's at (%g, %g), turned %g\n", (double)w.Told.itsPlace.x, (double)w.Told.itsPlace.y, (double)w.Told.itsAngle);
    return its;
}

static bool is_under(float x, float y, float angle)
{
    const bool its = near2(w.Told.itsPosition, x, y) && fabsf(w.Told.itsRotation - angle) < 0.001f;
    if (!its) printf("    it's at (%g, %g) under its parent, turned %g\n", (double)w.Told.itsPosition.x, (double)w.Told.itsPosition.y, (double)w.Told.itsRotation);
    return its;
}

static void move(Orders what, float x, float y)
{
    w.Told.place = (purr_float2){x, y};
    order(what, 0, 0);
}

// The place and the turn of a layer, in the world and under its parent, which is at (100, 50) and turned a quarter
PURR_TEST(tile_layer_is_moved)
{
    const float quarter = 1.5707964f;
    start();
    w.Told.hexes = true;
    order(Orders_Ask, 3, 4);
    PURR_CHECK(is_at(100, 50, quarter) && is_under(0, 0, 0) && near2(w.Told.out, 100, 58) && near2(w.Told.in, 8, 0));
    PURR_CHECK(at(w.Told.none, -1, -1) && at(w.Told.some, 3, 4));
    move(Orders_Position, 10, 20);
    PURR_CHECK(is_at(80, 60, quarter) && is_under(10, 20, 0));
    move(Orders_Place, 100, 90);
    PURR_CHECK(is_at(100, 90, quarter) && is_under(40, 0, 0));
    move(Orders_Rotation, -2 * quarter + 1, 0);
    PURR_CHECK(is_at(100, 90, 1 - quarter) && is_under(40, 0, 1 - 2 * quarter) && near2(w.Told.out, 100 + 8 * cosf(1 - quarter), 90 + 8 * sinf(1 - quarter)) && near2(w.Told.in, 8, 0));
    move(Orders_Angle, 0, 0);
    PURR_CHECK(is_at(100, 90, 0) && is_under(40, 0, -quarter) && near2(w.Told.out, 108, 90));
    // One that collides is a body
    w.Told.hexes = false;
    move(Orders_Place, 30, 40);
    PURR_CHECK(is_at(30, 40, 0) && is_under(30, 40, 0) && near2(w.Told.out, 46, 40) && near2(w.Told.in, 8, 0));
    move(Orders_Angle, quarter, 0);
    PURR_CHECK(is_at(30, 40, quarter) && is_under(30, 40, quarter) && near2(w.Told.out, 30, 56) && near2(w.Told.in, 8, 0));
    move(Orders_Position, 0, 0);
    move(Orders_Rotation, 0, 0);
    PURR_CHECK(is_at(0, 0, 0));
}

// A crate 20 high on the ground, whose cells are 32: dug away under it, a ledge it goes up through and stands on, a slope, and a
// layer that's off
PURR_TEST(tile_layer_is_stood_on)
{
    start();
    ticks(60);
    PURR_CHECK(stands(150));
    order(Orders_Erase, 0, 5);
    order(Orders_Erase, -1, 5);
    ticks(60);
    PURR_CHECK(stands(182));
    // Its top is at 128
    set(0, 4, 0, 0, 1, 0);
    set(-1, 4, 0, 0, 1, 0);
    Box2D_Body body = purr_get_Box2D_Body(&w, w.There.box);
    body.velocity.y = -500;
    purr_set_Box2D_Body(&w, w.There.box, body);
    ticks(90);
    PURR_CHECK(stands(118));
    // Turned over to be solid from above still, it's 32 - 8 lower
    set(0, 4, 0, 0, 1, 8192);
    set(-1, 4, 0, 0, 1, 8192);
    ticks(60);
    PURR_CHECK(stands(118 + 24));
    w.Told.on = false;
    order(Orders_Collide, 0, 0);
    ticks(30);
    PURR_CHECK(height() > 250);
    w.Told.on = true;
    order(Orders_Collide, 0, 0);
    body.position = (purr_float2){0, 100}, body.velocity = (purr_float2){0, 0};
    purr_set_Box2D_Body(&w, w.There.box, body);
    ticks(60);
    PURR_CHECK(stands(118 + 24));
    w.Told.on = false;
    order(Orders_On, 0, 0);
    ticks(30);
    PURR_CHECK(height() > 200);
}
