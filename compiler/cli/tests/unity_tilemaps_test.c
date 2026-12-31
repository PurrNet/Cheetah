// Unity's Tilemaps as the match's (unity_tilemaps.inc), for simulated code that uses one: what the bake writes of each map, each
// Grid and each tile the editor exported, and of the colliders of a map, of a composite that merges two and a box, and of one on a
// body that moves; the fields that name them; what it says of each that isn't as it's now, and in a player's build; the ones it
// lists for the editor to export; and none of it where no code uses one.

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L // fileno, dup, utime's time_t
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys.h"
#include "purr_test.h"
#include "unity_assets.h"

#ifdef _WIN32
#include <io.h>
#include <sys/utime.h>
#define test_dup _dup
#define test_dup2 _dup2
#define test_fileno _fileno
#define test_close _close
#define test_utime _utime
#define test_utimbuf _utimbuf
#else
#include <unistd.h>
#include <utime.h>
#define test_dup dup
#define test_dup2 dup2
#define test_fileno fileno
#define test_close close
#define test_utime utime
#define test_utimbuf utimbuf
#endif

#define SCRATCH PURR_UNITY_SCRATCH "_tilemaps"
#define EXPORTS SCRATCH "/Library/Purr/meshes/"
#define LEVEL "71150000000000000000000000000001"
#define SHIP "71150000000000000000000000000002"   // Ship.prefab
#define DIRT "71150000000000000000000000000003"   // Dirt.asset, a Tile
#define ORE "71150000000000000000000000000004"    // Ore.asset, an OreTile of the game's
#define GRASS "71150000000000000000000000000005"  // Grass.asset, a Rule Tile
#define UNSEEN "71150000000000000000000000000006" // Not exported
#define DIGGER "7115000000000000000000000000cafe" // Digger.cs, a simulated class
#define ORETILE "7115000000000000000000000000beef" // OreTile.cs

// A GameObject `id` (its documents id00, id01...) under `father` (0 for none)
#define NODE(id, name, at, father, children) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  m_Layer: 0\n  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: " at "\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n  m_Father: {fileID: " #father "}\n"
#define ZERO "{x: 0, y: 0, z: 0}"
#define OF(id, n, class_id, type) "--- !u!" #class_id " &" #id "0" #n "\n" type ":\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n"
#define GRID(id, n) OF(id, n, 156049354, "Grid") "  m_CellSize: {x: 1, y: 1, z: 0}\n"
#define MAP(id, n) OF(id, n, 1839735485, "Tilemap") "  m_Tiles: {}\n"
#define MAP_COLLIDER(id, n, operation, offset) \
    OF(id, n, 19719996, "TilemapCollider2D") "  m_Density: 1\n  m_CompositeOperation: " operation "\n  m_Offset: " offset "\n"
#define COMPOSITE(id, n, geometry, radius) \
    OF(id, n, 66, "CompositeCollider2D") "  m_Density: 1\n  m_Offset: {x: 0, y: 0}\n  m_GeometryType: " geometry "\n  m_EdgeRadius: " radius "\n"
#define STILL(id, n) "--- !u!50 &" #id "0" #n "\nRigidbody2D:\n  m_GameObject: {fileID: " #id "00}\n  m_BodyType: 2\n  m_Simulated: 1\n"
#define BODY(id, n, mass) \
    "--- !u!114 &" #id "0" #n "\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_2D_GUID ", type: 3}\n  m_BodyType: 0\n  m_Simulated: 1\n  m_Mass: " mass "\n"
#define BOX(id, n, operation) \
    OF(id, n, 61, "BoxCollider2D") "  m_Density: 1\n  m_CompositeOperation: " operation "\n  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n"
#define DIGS(id, n, fields) \
    "--- !u!114 &" #id "0" #n "\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: " DIGGER ", type: 3}\n" fields
#define TILE(guid) "{fileID: 11400000, guid: " guid ", type: 2}"

// A Grid with a map of its own under it, one with a collider of each tile's, and who digs in it
static const char *const level[] = {
    NODE(10, "Grid", "{x: 1, y: 2, z: 0}", 0, "\n  - {fileID: 1101}") GRID(10, 2),
    NODE(11, "Ground", ZERO, 1001, " []") MAP(11, 2) MAP_COLLIDER(11, 3, "0", "{x: 0.5, y: 0}"),
    NODE(12, "Digger", ZERO, 0, " []") DIGS(12, 2, "  map: {fileID: 1102}\n  fill: " TILE(DIRT) "\n  ore: " TILE(ORE) "\n"),
    NULL,
};

// The facts the lowering writes of a game that uses Tilemaps: a class with a map, any tile and one of its own class, and that class
#define FACTS(asked, requires) \
    "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Digger\", \"class\": \"Digger\", \"file\": \"Assets/Digger.cs\", " \
    "\"line\": 1, \"fields\": [{\"name\": \"map\", \"key\": \"map\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}, " \
    "{\"name\": \"fill\", \"key\": \"fill\", \"kind\": \"state\", \"serialized\": true, \"shape\": 1}, " \
    "{\"name\": \"ore\", \"key\": \"ore\", \"kind\": \"state\", \"serialized\": true, \"shape\": 2}], " \
    "\"requires\": [" requires "], \"methods\": [], \"commands\": []}], " \
    "\"data\": [{\"name\": \"OreTile\", \"class\": \"OreTile\", \"tile\": true, \"file\": \"Assets/OreTile.cs\", \"line\": 1, " \
    "\"fields\": [{\"name\": \"hardness\", \"key\": \"hardness\", \"shape\": 3}, {\"name\": \"leaves\", \"key\": \"leaves\", \"shape\": 1}]}], " \
    "\"shapes\": [{\"form\": \"entity\", \"type\": \"Entity\", \"of\": \"Tilemap\"}, " \
    "{\"form\": \"data\", \"type\": \"Tiles.Tile\", \"cs\": \"UnityEngine.Tilemaps.TileBase\"}, " \
    "{\"form\": \"data\", \"type\": \"Tiles.Tile\", \"cs\": \"OreTile\"}, {\"form\": \"number\", \"type\": \"int\"}]" asked "}\n"
#define ASKED ", \"tilemaps\": true"

static bool has(const char *text, const char *part)
{
    if (text && strstr(text, part)) return true;
    printf("    no '%s' in:\n%s\n", part, text ? text : "(missing)");
    return false;
}

static bool lacks(const char *text, const char *part)
{
    if (!text || !strstr(text, part)) return true;
    printf("    '%s' in:\n%s\n", part, text);
    return false;
}

static int times(const char *text, const char *part)
{
    int n = 0;
    for (const char *at = text; at && (at = strstr(at, part)) != NULL; at += strlen(part)) n++;
    return n;
}

static const char *text_of(const unity_sources *s, const char *path)
{
    for (int i = 0; i < s->count; i++) {
        if (strcmp(s->items[i].path, path) == 0) return s->items[i].text;
    }
    return NULL;
}

static void write_asset(const char *name, const char *guid, const char *body)
{
    char path[512], meta[512];
    snprintf(path, sizeof path, SCRATCH "/Assets/%s", name);
    sys_write_text(path, body);
    snprintf(path, sizeof path, SCRATCH "/Assets/%s.meta", name);
    snprintf(meta, sizeof meta, "fileFormatVersion: 2\nguid: %s\n", guid);
    sys_write_text(path, meta);
}

static void write_objects(const char *name, const char *guid, const char *const *parts)
{
    static const char head[] = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
    size_t size = sizeof head;
    for (int i = 0; parts[i]; i++) size += strlen(parts[i]);
    char *whole = malloc(size);
    if (!whole) abort();
    strcpy(whole, head);
    for (int i = 0; parts[i]; i++) strcat(whole, parts[i]);
    write_asset(name, guid, whole);
    free(whole);
}

#define SQUARE SQUARE_AT("")
#define SQUARE_AT(aside) \
    "layout 1 0 0 1 0 0 0 0 0 0\noutline 4 0 0 1 0 1 1 0 1\n" aside "lattice 1\nanchor 0.5 0.5\nmiddle 0.5 0.5 0\ndepth 1\n" \
    "axes 0 1 2\nsize 1 1 0\ngap 0 0 0\n"
#define SQUARES \
    "layout = Tiles.Layout.L_"

// A map's export, as the editor writes one: its cells are squares a meter wide, `tiles` and `kinds` as they're said there, and in the
// chunk at 0 the first of the kinds from (0, 0) on, `count` of them along x
static void write_map(const char *guid, const int id, const char *tiles, const char *kinds, const char *bounds, const int count)
{
    static char text[8192];
    int n = snprintf(text, sizeof text, "PURRTILES 2\n" SQUARE "bounds %s\n%s%s", bounds, tiles, kinds);
    if (count) n += snprintf(text + n, sizeof text - (size_t)n, "chunk 0 0 0");
    for (int i = 0; count && i < 256; i++) n += snprintf(text + n, sizeof text - (size_t)n, " %d", i < count ? i % times(kinds, "kind ") + 1 : 0);
    if (count) snprintf(text + n, sizeof text - (size_t)n, "\n");
    char path[512];
    snprintf(path, sizeof path, EXPORTS "%s_%d.tiles", guid, id);
    sys_write_text(path, text);
}

static void make_project(const char *facts, const char *const *scene, const char *const *prefab)
{
    sys_remove_tree(SCRATCH);
    sys_mkdirs(SCRATCH "/Assets");
    sys_mkdirs(SCRATCH "/ProjectSettings");
    sys_mkdirs(EXPORTS);
    sys_mkdirs(SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(SCRATCH "/ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.3.27f1\n");
    sys_write_text(SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    write_asset("Digger.cs", DIGGER, "public class Digger : SimulatedIdentity { }\n");
    write_asset("OreTile.cs", ORETILE, "public class OreTile : Tile { }\n");
    write_asset("Dirt.asset", DIRT, "%YAML 1.1\n");
    write_asset("Grass.asset", GRASS, "%YAML 1.1\n");
    write_asset("Unseen.asset", UNSEEN, "%YAML 1.1\n");
    write_asset("Ore.asset", ORE, "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!114 &11400000\nMonoBehaviour:\n"
                                  "  m_Script: {fileID: 11500000, guid: " ORETILE ", type: 3}\n  m_Name: Ore\n  hardness: 3\n  leaves: " TILE(DIRT) "\n");
    sys_write_text(EXPORTS DIRT "_11400000.tile", "PURRTILE 1\nname Dirt\nclass UnityEngine.Tilemaps.Tile\ncollider 2\nflags 1\ndrawn 1\n");
    // Its sprite's shape is a triangle about the middle of its cell, turned a quarter
    sys_write_text(EXPORTS ORE "_11400000.tile", "PURRTILE 1\nname Ore\nclass OreTile\nclass UnityEngine.Tilemaps.Tile\ncollider 1\nturn 0 1 -1 0 0 0.25 0\n"
                                                 "color 1 0.5 0 1\nflags 1\nring 3 -0.5 -0.5 0.5 -0.5 0.5 0.5\npiece 3 -0.5 -0.5 0.5 -0.5 0.5 0.5\n");
    write_objects("Level.unity", LEVEL, scene);
    if (prefab) write_objects("Ship.prefab", SHIP, prefab);
}

static bool bake_saying(unity_sources *s, char *said, const size_t capacity)
{
    said[0] = '\0';
    FILE *capture = tmpfile();
    if (!capture) return false;
    fflush(stderr);
    const int saved = test_dup(test_fileno(stderr));
    test_dup2(test_fileno(capture), test_fileno(stderr));
    static const unity_package packages[] = {{PURR_BOX2D_PACKAGE, "Box2D"}};
    const bool read = unity_assets_read(SCRATCH "/Assets", packages, 1, s);
    fflush(stderr);
    test_dup2(saved, test_fileno(stderr));
    test_close(saved);
    rewind(capture);
    size_t n = 0;
    for (int c; (c = fgetc(capture)) != EOF;) {
        if (c != '\r' && n + 1 < capacity) said[n++] = (char)c;
    }
    said[n] = '\0';
    fclose(capture);
    return read;
}

static bool baked(unity_sources *s, char *said, const size_t capacity)
{
    if (bake_saying(s, said, capacity)) return true;
    printf("    it said:\n%s\n", said);
    return false;
}

#define DIRT_TILE "tile " DIRT " 11400000\n"
#define ORE_TILE "tile " ORE " 11400000\n"

// A map and its Grid are the match's of their entities, each where it is in the scene, with a row for where its cells are and one for
// what's in them; its tiles are rows of theirs, which the map of assets lists; its collider is the pieces the package makes of it; and
// the fields that name the map and tiles do so
PURR_TEST(unity_tilemaps_carried)
{
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    // Where no code uses one, a map is none of the match's, and its collider is as the editor exported it
    make_project(FACTS("", ""), level, NULL);
    PURR_CHECK(!bake_saying(&s, said, sizeof said) || lacks(text_of(&s, "Assets/Level.unity"), "Tiles.Tilemap"));
    unity_sources_free(&s);

    make_project(FACTS(ASKED, ""), level, NULL);
    write_map(LEVEL, 1002, "", "", "0 0 0 0 0 1", 0);
    write_map(LEVEL, 1102, DIRT_TILE ORE_TILE,
              "kind 0 0\nkind 1 0\nkind 1 12\nturn 1 0 0 1 0 0 0\ncolor 0 0 1 1\nkind 0 2\ncollider 0\n", "-1 0 0 9 1 1", 4);
    PURR_REQUIRE(baked(&s, said, sizeof said));
    PURR_CHECK(!said[0] || lacks(said, "a"));
    const char *text = text_of(&s, "Assets/Level.unity"), *rows = text_of(&s, UNITY_TILES_PATH);
    PURR_CHECK(has(text, "        Tiles.CellGrid { " SQUARES));
    PURR_CHECK(has(text, "            Tiles.Tilemap { " SQUARES) && has(text, ", baked = Tiles.Cells.C_") && has(text, ", least = int3(-1, 0, 0), most = int3(9, 1, 1) };\n"));
    PURR_CHECK(has(text, "            Box2D.Body { type = Box2D.BodyType.Static };\n"));
    PURR_CHECK(has(text, "            Box2D.Pieces { friction = 0.4 };\n            Tiles.TileColliders { all = [Tiles.TileSource { move = float2(0.5, 0) }] };\n"));
    PURR_CHECK(has(text, "Digger { map = Grid.Ground, fill = Tiles.Tile.Dirt_") && has(text, ", ore = Tiles.Tile.Ore_"));
    PURR_CHECK(has(text, "Transform { localPosition = float3(1, 2, 0)")); // Where the Grid is, which scenery alone needs none of
    // One row for the two that are alike
    PURR_CHECK(times(rows, "data Tiles.Layout L_") == 1 && has(rows, " { outline = [float2(0, 0), float2(1, 0), float2(1, 1), float2(0, 1)], lattice = true, "
        "anchor = float2(0.5, 0.5), middle = float3(0.5, 0.5, 0), depth = 1 }\n"));
    PURR_CHECK(has(rows, " { name = \"Dirt\", classes = [\"UnityEngine.Tilemaps.Tile\"], collider = Tiles.TileCollider.Cell, flags = 1, drawn = true }\n"));
    PURR_CHECK(has(rows, " { name = \"Ore\", classes = [\"OreTile\", \"UnityEngine.Tilemaps.Tile\"], collider = Tiles.TileCollider.Shape, shape = Tiles.Shape.S_"));
    PURR_CHECK(has(rows, ", turn = float4(0, 1, -1, 0), move = float3(0, 0.25, 0), color = Color(1, 0.5, 0, 1), flags = 1 }\n"));
    PURR_CHECK(has(rows, " { points = [float2(-0.5, -0.5), float2(0.5, -0.5), float2(0.5, 0.5), float2(-0.5, -0.5), float2(0.5, -0.5), float2(0.5, 0.5)], "
                         "rings = [Tiles.Ring { from = 0, count = 3 }], pieces = [Tiles.Ring { from = 3, count = 3 }] }\n"));
    PURR_CHECK(has(rows, " { chunks = [int3(0, 0, 0)], kinds = [Tiles.CellKind { tile = Tiles.Tile.Dirt_"));
    PURR_CHECK(has(rows, ", own = 12, turn = float4(1, 0, 0, 1), move = float3(0, 0, 0), color = Color(0, 0, 1, 1) }, Tiles.CellKind { tile = Tiles.Tile.Dirt_"));
    PURR_CHECK(has(rows, ", own = 2, collider = Tiles.TileCollider.None }], cells = [1, 2, 3, 4, 0, 0,"));
    // The data type's row of the game's own tile says which that is, and the map of assets has the tiles after it
    PURR_CHECK(has(text_of(&s, UNITY_DATA_PATH), "data OreTile Ore { name = \"Ore\", hardness = 3, leaves = Tiles.Tile.Dirt_")
               && has(text_of(&s, UNITY_DATA_PATH), ", tileItIs = Tiles.Tile.Ore_"));
    PURR_CHECK(has(s.map, "]},\n    {\"type\": \"Tiles.Tile\", \"class\": \"UnityEngine.Tilemaps.TileBase\", \"rows\": [{\"guid\": \"" DIRT "\", \"file\": 11400000, \"name\": \"Dirt_"));
    PURR_CHECK(has(s.map, "{\"guid\": \"" ORE "\", \"file\": 11400000, \"name\": \"Ore_"));
    // ...and what the map's cells have, by which the editor's Tilemap is put as the match's is
    PURR_CHECK(has(s.map, "}]}\n], \"tilemaps\": [\n    {\"kinds\": [{\"tile\": \"Dirt_"));
    // What the editor is to export, the colliders' own shapes not in it
    PURR_CHECK(has(s.meshes, LEVEL " 1002 tiles\n") && has(s.meshes, LEVEL " 1102 tiles\n") && has(s.meshes, DIRT " 11400000 tile\n") && has(s.meshes, ORE " 11400000 tile\n"));
    PURR_CHECK(lacks(s.meshes, "shapes2d"));
    unity_sources_free(&s);
}

// A composite of the match's maps is their pieces joined, with what else it merges as the editor exported that; and where its body
// moves, that body has a Weight, since its tiles come and go
PURR_TEST(unity_tilemaps_merged)
{
    static const char *const merged[] = {
        NODE(20, "Level", ZERO, 0, "\n  - {fileID: 2101}\n  - {fileID: 2201}\n  - {fileID: 2301}") STILL(20, 2) COMPOSITE(20, 3, "0", "0.05"),
        NODE(21, "Near", "{x: 3, y: 0, z: 0}", 2001, " []") MAP(21, 2) MAP_COLLIDER(21, 3, "1", ZERO),
        NODE(22, "Far", "{x: 0, y: 4, z: 0}", 2001, " []") MAP(22, 2) MAP_COLLIDER(22, 3, "1", "{x: 0, y: 1}"),
        NODE(23, "Block", "{x: 0, y: -2, z: 0}", 2001, " []") BOX(23, 2, "1"),
        NULL,
    };
    static const char *const ship[] = {
        NODE(1, "Ship", ZERO, 0, " []") MAP(1, 2) MAP_COLLIDER(1, 3, "1", ZERO) COMPOSITE(1, 4, "1", "0") BODY(1, 5, "6") STILL(1, 6),
        NULL,
    };
    make_project(FACTS(ASKED, ""), merged, ship);
    write_map(LEVEL, 2102, DIRT_TILE, "kind 0 0\n", "0 0 0 3 1 1", 3);
    write_map(LEVEL, 2202, DIRT_TILE, "kind 0 0\n", "0 0 0 2 1 1", 2);
    write_map(SHIP, 102, DIRT_TILE, "kind 0 0\n", "0 0 0 3 1 1", 3);
    sys_write_text(EXPORTS LEVEL "_2003.rest2d", "PURRSHAPES2D 1\ne 0.05 5 -0.5 -2.5 0.5 -2.5 0.5 -1.5 -0.5 -1.5 -0.5 -2.5\n");
    unity_sources s;
    static char said[32768];
    PURR_REQUIRE(baked(&s, said, sizeof said));
    PURR_CHECK(!said[0] || lacks(said, "a"));
    const char *text = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(has(text, "        Box2D.Pieces { groups = [Box2D.PieceGroup { points = [float2(-0.5, -2.5), float2(0.5, -2.5), float2(0.5, -2.5), float2(0.5, -1.5), "));
    PURR_CHECK(has(text, "all = [Box2D.Piece { kind = Box2D.PieceKind.Capsule, end = 2, radius = 0.05 }, Box2D.Piece { kind = Box2D.PieceKind.Capsule, end = 4, radius = 0.05 }, "));
    PURR_CHECK(has(text, "        Tiles.TileColliders { all = [Tiles.TileSource { map = Level.Near, move = float2(3, 0) }, "
                         "Tiles.TileSource { map = Level.Far, move = float2(0, 4) }], join = Tiles.TileJoin.Outline, radius = 0.05 };\n"));
    PURR_CHECK(times(text, "Box2D.Body {") == 1 && times(text, "Box2D.Pieces") == 1 && lacks(text, "Box2D.Box"));
    PURR_CHECK(has(s.meshes, LEVEL " 2003 rest2d\n") && lacks(s.meshes, "shapes2d"));
    // Three square meters of tiles that weigh 6 kg: 2 for each, and 3 by 1 about its middle
    const char *body = text_of(&s, "Assets/Ship.prefab");
    PURR_CHECK(has(body, "    Box2D.Weight { mass = 6, inertiaPerKilogram = 0.833333333 };\n"));
    PURR_CHECK(has(body, "    Box2D.Pieces { density = 2, friction = 0.4 };\n    Tiles.TileColliders { all = [Tiles.TileSource { }], join = Tiles.TileJoin.Solid };\n"));
    PURR_CHECK(lacks(s.meshes, SHIP " 104"));
    unity_sources_free(&s);

    // Unity 2022.3's, whose whole cells are about the Tile Anchor, here a quarter lower than their places: one of a tile that's drawn is
    // turned about that, a quarter, and one of a tile with no sprite isn't. Each weighs as much, about the middle of both
    sys_write_text(EXPORTS UNSEEN "_11400000.tile", "PURRTILE 1\nname Unseen\nclass UnityEngine.Tilemaps.Tile\ncollider 2\nflags 1\ndrawn 0\n");
    static char low[2048];
    int n = snprintf(low, sizeof low, "PURRTILES 2\n" SQUARE_AT("aside 0 -0.25\n") "bounds 0 0 0 2 1 1\n" DIRT_TILE "tile " UNSEEN " 11400000\n"
                     "kind 0 4\nturn 0 1 -1 0 0 0 0\nkind 1 4\nturn 0 3 -3 0 1 0 0\nchunk 0 0 0 1 2");
    for (int i = 2; i < 256; i++) n += snprintf(low + n, sizeof low - (size_t)n, " 0");
    snprintf(low + n, sizeof low - (size_t)n, "\n");
    sys_write_text(EXPORTS SHIP "_102.tiles", low);
    PURR_REQUIRE(baked(&s, said, sizeof said));
    PURR_CHECK(!said[0] || lacks(said, "a"));
    PURR_CHECK(has(text_of(&s, "Assets/Ship.prefab"), "    Box2D.Weight { mass = 6, inertiaPerKilogram = 0.322916667 };\n"));
    PURR_CHECK(has(text_of(&s, UNITY_TILES_PATH), "float2(0, 1)], aside = float2(0, -0.25), lattice = true, "));
    unity_sources_free(&s);
}

// Where code may move a map's object on its body, or set a collider's offset, what's beside the pieces is where each map and what
// else they merge is on its own object, by which the package's Purr for Unity works them out again
PURR_TEST(unity_tilemaps_moved)
{
    static const char *const scene[] = {
        NODE(10, "Ship", "{x: 5, y: 0, z: 0}", 0, "\n  - {fileID: 1101}\n  - {fileID: 1201}") STILL(10, 2) COMPOSITE(10, 3, "1", "0") BODY(10, 4, "6"),
        NODE(11, "Hull", "{x: 0, y: 2, z: 0}", 1001, " []") MAP(11, 2) MAP_COLLIDER(11, 3, "1", "{x: 0.25, y: 0}"),
        NODE(12, "Block", "{x: 0, y: -2, z: 0}", 1001, " []") BOX(12, 2, "1"),
        NULL,
    };
    make_project(FACTS(ASKED ", \"movesTransforms\": true, \"movesFound\": true, \"shapesEveryCollider2D\": true", ""), scene, NULL);
    write_map(LEVEL, 1102, DIRT_TILE, "kind 0 0\n", "0 0 0 3 1 1", 3);
    sys_write_text(EXPORTS LEVEL "_1003.rest2d", "PURRSHAPES2D 1\np 0 4 -0.5 -2.5 0.5 -2.5 0.5 -1.5 -0.5 -1.5\n");
    unity_sources s;
    static char said[32768];
    PURR_REQUIRE(baked(&s, said, sizeof said));
    const char *text = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(has(text, "all = [Tiles.TileSource { map = Ship.Hull, move = float2(0, 2) }], join = Tiles.TileJoin.Solid, follows = true };\n"));
    PURR_CHECK(has(text, "Box2D.TilesAt { rest = [float2(-0.5, -2.5), float2(0.5, -2.5), float2(0.5, -1.5), float2(-0.5, -1.5)] };\n"));
    PURR_CHECK(has(text, "Box2D.OffsetAt;\n"));
    unity_sources_free(&s);
}

// A Rule Tile's looks, and which it has by what's around it
PURR_TEST(unity_tilemaps_rule_tiles)
{
    static const char *const scene[] = {NODE(10, "Map", ZERO, 0, " []") GRID(10, 2) MAP(10, 3), NULL};
    make_project(FACTS(ASKED, ""), scene, NULL);
    write_map(LEVEL, 1002, "", "", "0 0 0 0 0 1", 0);
    write_map(LEVEL, 1003, "tile " GRASS " 11400000\n", "kind 0 1\nring 3 0 0 1 0 0 1\npiece 3 0 0 1 0 0 1\n", "0 0 0 1 1 1", 1);
    static char tile[4096];
    int n = snprintf(tile, sizeof tile, "PURRTILE 1\nname Grass\nclass UnityEngine.RuleTile\ncollider 2\nlook\ncollider 1\npiece 4 0 0 1 0 1 1 0 1\nlook\nturn -1 0 0 1 0 0 0\naround");
    for (int i = 0; i < 256; i++) n += snprintf(tile + n, sizeof tile - (size_t)n, " %d", i & 1);
    snprintf(tile + n, sizeof tile - (size_t)n, "\n");
    sys_write_text(EXPORTS GRASS "_11400000.tile", tile);
    unity_sources s;
    static char said[32768];
    PURR_REQUIRE(baked(&s, said, sizeof said));
    PURR_CHECK(!said[0] || lacks(said, "a"));
    const char *rows = text_of(&s, UNITY_TILES_PATH);
    PURR_CHECK(has(rows, "collider = Tiles.TileCollider.Cell, looks = [Tiles.Look { collider = Tiles.TileCollider.Shape, shape = Tiles.Shape.S_"));
    PURR_CHECK(has(rows, " }, Tiles.Look { turn = float4(-1, 0, 0, 1) }], around = [0, 1, 0, 1,"));
    PURR_CHECK(has(rows, "own = 1, shape = Tiles.Shape.S_"));
    unity_sources_free(&s);
}

// What isn't exported, what purr can't read and what changed since is said, each with what to do: a map is there without its tiles,
// and a tile collides with nothing. In a player's build each is an error
PURR_TEST(unity_tilemaps_left_out)
{
    static const char *const scene[] = {
        NODE(10, "Unseen", ZERO, 0, " []") MAP(10, 2), NODE(11, "Broken", ZERO, 0, " []") MAP(11, 2), NODE(12, "Aged", ZERO, 0, " []") MAP(12, 2), NULL};
    make_project(FACTS(ASKED, ""), scene, NULL);
    sys_write_text(EXPORTS LEVEL "_1102.tiles", "PURRTILES 2\n" SQUARE "chunk 0 0 0 1\n");
    write_map(LEVEL, 1202, DIRT_TILE "tile " UNSEEN " 11400000\n", "kind 0 0\nkind 1 0\n", "0 0 0 2 1 1", 2);
    const int64_t saved = sys_mtime(SCRATCH "/Assets/Level.unity");
    struct test_utimbuf before = {(time_t)(saved - 3600), (time_t)(saved - 3600)};
    test_utime(EXPORTS LEVEL "_1202.tiles", &before);
    test_utime(EXPORTS DIRT "_11400000.tile", &before);
    unity_sources s;
    static char said[32768];
    PURR_REQUIRE(baked(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Unseen (\"Unseen\") has a Tilemap that the editor hasn't exported yet, so the match has it without tiles "
                         "in this build. The editor will export it and rebuild. If you use purr alone, build in the editor first\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Broken (\"Broken\") has a Tilemap that purr can't read as the editor exported it, so the match has it"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Aged (\"Aged\") has a Tilemap that was exported before its scene or prefab last changed, so the match "
                         "has the old one. Build in the editor to update it\n"));
    PURR_CHECK(has(said, "Assets/Unseen.asset: warning: the match has this tile, which the editor hasn't exported yet, so it collides with nothing in this build. "
                         "The editor will export it and rebuild. If you use purr alone, build in the editor first\n"));
    PURR_CHECK(has(said, "Assets/Dirt.asset: warning: this tile changed since the editor exported it, so the match has the old one. Build in the editor to update it\n"));
    PURR_CHECK(times(said, "warning") == 5 && lacks(said, "error"));
    PURR_CHECK(times(text_of(&s, "Assets/Level.unity"), "Tiles.Tilemap;\n") == 2 && has(text_of(&s, UNITY_TILES_PATH), " { name = \"Unseen\" }\n"));
    PURR_CHECK(has(s.meshes, UNSEEN " 11400000 tile\n") && has(s.meshes, LEVEL " 1002 tiles\n") && has(s.meshes, LEVEL " 1102 tiles\n"));
    unity_sources_free(&s);

    unity_assets_set_meshes(true);
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Level.unity: error: Unseen (\"Unseen\") has a Tilemap that the editor hasn't exported. Build the game in the editor, then build "
                         "the player again (on a build server, first run the editor with -executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch)\n"));
    PURR_CHECK(has(said, "Assets/Unseen.asset: error: the match has this tile, which the editor hasn't exported. Build the game in the editor,"));
    unity_assets_set_meshes(false);
    unity_sources_free(&s);
}

// A class whose code reaches its own object's Tilemap needs one there, a field of a class of tile a tile of it, and a composite of the
// match's tiles merges them whatever its operation says
PURR_TEST(unity_tilemaps_said)
{
    static const char *const scene[] = {
        NODE(10, "Bare", ZERO, 0, " []") DIGS(10, 2, "  ore: " TILE(DIRT) "\n"),
        NODE(11, "Has", ZERO, 0, " []") MAP(11, 2) DIGS(11, 3, "  ore: {fileID: 0}\n") MAP_COLLIDER(11, 4, "3", ZERO) COMPOSITE(11, 5, "1", "0") STILL(11, 6),
        NULL,
    };
    make_project(FACTS(ASKED, "\"Tiles.Tilemap\""), scene, NULL);
    write_map(LEVEL, 1102, "", "", "0 0 0 0 0 1", 0);
    unity_sources s;
    static char said[32768];
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Level.unity: error: Bare (\"Bare\") has Digger, which needs a Tilemap on the same object. Add a Tilemap to it\n"));
    PURR_CHECK(has(said, "'s Digger.ore is set to Dirt, which is a UnityEngine.Tilemaps.Tile. Set it to a OreTile asset\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Has (\"Has\") has a TilemapCollider2D whose Composite Operation is Difference, but the match merges a "
                         "Tilemap's tiles as Merge does. Set it to Merge\n"));
    PURR_CHECK((times(said, "error") == 2 && times(said, "warning") == 1) || lacks(said, "a"));
    unity_sources_free(&s);
}
