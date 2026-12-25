#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/math.h"
#include "purr/pack.h"
#include "purr/sha256.h"
#include "purr_test.h"

// The pack, as C (purr_add_game's --pack-c for HOST programs).
extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world world;
static purr_local local;
static purr_views views;

// What the view read of each mesh since the frame began, by the number it says (Show in asset_meshes.purr). The
// lists are C's for the call only, so each is copied here, with where its vertices were.
enum {
    VIEWED_QUAD,
    VIEWED_AGAIN,
    VIEWED_LISTS,
    VIEWED_PAIR,
    VIEWED_BOX,
    VIEWED_LISTED,
    VIEWED_NAMED,
    VIEWED_PICKED,
    VIEWED_MISSING,
    VIEWED_INSIDE,
    VIEWED_ONE,
    VIEWED_MESHES
};

typedef struct {
    uint32_t calls;
    int32_t vertex_count, index_count;
    const Corner *at;
    Corner vertices[8];
    int32_t indices[12];
} viewed_mesh;

static viewed_mesh viewed[VIEWED_MESHES];
static struct {
    uint32_t calls;
    int32_t vertex_count, index_count;
    Vertex3 vertices[8];
    int32_t indices[12];
} viewed_plain;                           // The quad as the built-in vertex
static DefaultCorner viewed_defaults[64]; // Every vertex of the meshes whose defaults read other assets
static uint32_t viewed_default_meshes, viewed_default_vertices;

static void viewed_reset(void)
{
    memset(viewed, 0, sizeof viewed);
    memset(&viewed_plain, 0, sizeof viewed_plain);
    viewed_default_meshes = viewed_default_vertices = 0;
}

void SawCorners(const int32_t which, const Corner *vertices, const int32_t vertex_count, const int32_t *indices,
                const int32_t index_count)
{
    if (which < 0 || which >= VIEWED_MESHES) return;
    viewed_mesh *m = &viewed[which];
    m->calls++;
    m->vertex_count = vertex_count;
    m->index_count = index_count;
    m->at = vertices;
    if (vertex_count > 0 && vertex_count <= 8) memcpy(m->vertices, vertices, (size_t)vertex_count * sizeof *vertices);
    if (index_count > 0 && index_count <= 12) memcpy(m->indices, indices, (size_t)index_count * sizeof *indices);
}

void SawPlain(const Vertex3 *vertices, const int32_t vertex_count, const int32_t *indices, const int32_t index_count)
{
    viewed_plain.calls++;
    viewed_plain.vertex_count = vertex_count;
    viewed_plain.index_count = index_count;
    if (vertex_count > 0 && vertex_count <= 8) memcpy(viewed_plain.vertices, vertices, (size_t)vertex_count * sizeof *vertices);
    if (index_count > 0 && index_count <= 12) memcpy(viewed_plain.indices, indices, (size_t)index_count * sizeof *indices);
}

void SawDefaults(const DefaultCorner *vertices, const int32_t vertex_count)
{
    viewed_default_meshes++;
    for (int32_t k = 0; k < vertex_count; k++) {
        if (viewed_default_vertices < 64) viewed_defaults[viewed_default_vertices] = vertices[k];
        viewed_default_vertices++;
    }
}

static void start(void)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_local_init(&local);
    purr_text_use(&world.heap, &local.heap); // For the lists the checks read
}

static void finish(void)
{
    purr_local_free(&local);
    purr_world_free(&world);
    purr_pack_unload();
}

static void frame(void)
{
    viewed_reset();
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    purr_text_use(&world.heap, &local.heap);
}

static bool near(const float a, const float b)
{
    return fabsf(a - b) < 1e-5f;
}

static bool at(const purr_float3 v, const float x, const float y, const float z)
{
    return near(v.x, x) && near(v.y, y) && near(v.z, z);
}

static bool colored(const purr_color c, const float r, const float g, const float b, const float a)
{
    return near(c.r, r) && near(c.g, g) && near(c.b, b) && near(c.a, a);
}

static const Corner *corner(const purr_list list, const int32_t i)
{
    return purr_list_at(list, i, sizeof(Corner));
}

// Whether a list of ints is exactly these.
static bool faces(const purr_list list, const int32_t *expected, const int32_t count)
{
    if (purr_list_count(list) != count) return false;
    for (int32_t i = 0; i < count; i++) {
        const int32_t *index = purr_list_at(list, i, sizeof(int32_t));
        if (!index || *index != expected[i]) return false;
    }
    return true;
}

// A color a file has as light, as Purr has one: the reader's arithmetic, which is the engine's.
static float display(const float linear)
{
    return linear <= 0.0031308f ? linear * 12.92f : 1.055f * purr_pow_f(linear, 1.0f / 2.4f) - 0.055f;
}

static bool defaults_are(const char *name, const uint32_t kind, const uint32_t meshes, const uint32_t vertices,
                         const int32_t text_length)
{
    const purr_pack_entry *e = purr_pack_find(name, kind);
    if (!e) return false;
    uint32_t total = 0, k = 0;
    for (;; k++) {
        uint32_t count;
        const DefaultCorner *v = purr_pack_mesh_open(e, k, (uint32_t)sizeof(DefaultCorner), &count);
        if (!v) break;
        total += count;
        for (uint32_t i = 0; i < count; i++) {
            if (v[i].textLength != text_length || v[i].byteCount != 300 || v[i].listCount != 2 || v[i].mapCount != 2
                || v[i].meshVertices != 4 || v[i].glow != (float)text_length) return false;
        }
    }
    return k == meshes && total == vertices;
}

static void check_defaults(const int32_t text_length)
{
    PURR_CHECK(defaults_are("defaultOne", PURR_PACK_MESH, 1, 4, text_length));
    PURR_CHECK(defaults_are("defaultMany", PURR_PACK_MESH_LIST, 2, 10, text_length));
    PURR_CHECK(defaults_are("defaultNamed", PURR_PACK_MESHES, 4, 18, text_length));
}

// Replace only the text dependency: mesh source/layout/version bytes stay as
// they were in the file, so defaults must refresh by what they read.
static uint8_t *pack_with_rules(const char *changed)
{
    uint8_t *other = malloc(purr_game_pack_size);
    if (!other) return NULL;
    memcpy(other, purr_game_pack, purr_game_pack_size);
    const purr_pack_header *h = (const purr_pack_header *)(const void *)other;
    purr_pack_entry *entries = (purr_pack_entry *)(void *)(other + sizeof *h);
    uint8_t name[32];
    purr_sha256_of("laterRules", strlen("laterRules"), name);
    purr_pack_entry *rules = NULL;
    for (uint32_t i = 0; i < h->entries; i++) {
        if (entries[i].kind == PURR_PACK_TEXT && memcmp(entries[i].name, name, sizeof name) == 0) rules = &entries[i];
    }
    const size_t size = strlen(changed);
    if (!rules || size > rules->size) {
        free(other);
        return NULL;
    }
    purr_block *block = (purr_block *)(void *)(other + h->region_at + rules->offset);
    block->a = block->b = (uint32_t)size;
    memcpy(block + 1, changed, size + 1u);
    rules->size = rules->extra = (uint32_t)size;
    return other;
}

// Mesh defaults can read later assets: every global must name the current
// pack first. Replacing its text catches defaults reading the previous load,
// even if another test already initialized those globals.
PURR_TEST(mesh_assets_defaults_read_forward_assets_of_the_current_pack)
{
    uint8_t *other = pack_with_rules("updated");
    PURR_REQUIRE(other);
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    check_defaults(26); // The UTF-8 text has 27 bytes and 26 characters
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    check_defaults(26);
    PURR_REQUIRE(purr_assets_load(other, purr_game_pack_size));
    check_defaults(7);
    PURR_REQUIRE(purr_assets_load(other, purr_game_pack_size));
    check_defaults(7);
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    check_defaults(26);
    free(other);
    purr_pack_unload();
}

// What the view read of the meshes whose defaults read other assets, this frame.
static void check_viewed_defaults(const int32_t text_length)
{
    PURR_CHECK(viewed_default_meshes == 7); // One mesh, two list items and four map entries
    PURR_REQUIRE(viewed_default_vertices == 32);
    for (uint32_t k = 0; k < viewed_default_vertices; k++) {
        const DefaultCorner *v = &viewed_defaults[k];
        PURR_CHECK(v->textLength == text_length);
        PURR_CHECK(v->glow == (float)text_length);
        PURR_CHECK(v->byteCount == 300 && v->listCount == 2 && v->mapCount == 2 && v->meshVertices == 4);
    }
}

// A view reads them as the pack loaded last has them: its own text's length in every vertex, through the single
// mesh, the list and the map, and the first pack's again after it.
PURR_TEST(mesh_assets_refresh_read_defaults_when_another_asset_changes)
{
    uint8_t *other = pack_with_rules("updated");
    uint8_t *same_length = pack_with_rules("another");
    PURR_REQUIRE(other && same_length);
    start();
    local.Art.showDefaults = true;
    frame();
    check_viewed_defaults(26);
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    frame();
    check_viewed_defaults(26);
    PURR_REQUIRE(purr_assets_load(other, purr_game_pack_size));
    check_defaults(7);
    frame();
    check_viewed_defaults(7);
    PURR_REQUIRE(purr_assets_load(other, purr_game_pack_size));
    frame();
    check_viewed_defaults(7);
    // Different dependency bytes with the same computed defaults
    PURR_REQUIRE(purr_assets_load(same_length, purr_game_pack_size));
    frame();
    check_viewed_defaults(7);
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    frame();
    check_viewed_defaults(26);
    free(other);
    free(same_length);
    finish();
}

// A .glb with everything a vertex has: each field by its name, with x turned
// around and its triangles wound the other way, as Purr has both; and the
// fields no file fills, as the struct says they start.
PURR_TEST(mesh_assets_fill_a_vertex_struct_by_its_fields_names)
{
    start();
    const Seen *seen = &world.Seen;
    PURR_REQUIRE(purr_list_count(seen->quad) == 4);
    static const float places[4][3] = {{-10, 20, 30}, {-11, 20, 30}, {-11, 21, 30}, {-10, 21, 30}};
    static const float uvs[4][2] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    static const float colors[4][4] = {{1, 0, 0, 1}, {0, 1, 0, 1}, {0, 0, 1, 1}, {1, 1, 1, 128.0f / 255.0f}};
    for (int32_t i = 0; i < 4; i++) {
        const Corner *c = corner(seen->quad, i);
        PURR_CHECK(at(c->position, places[i][0], places[i][1], places[i][2]));
        PURR_CHECK(at(c->normal, 0, 0, 1));
        PURR_CHECK(near(c->uv.x, uvs[i][0]) && near(c->uv.y, uvs[i][1]));
        PURR_CHECK(colored(c->color, colors[i][0], colors[i][1], colors[i][2], colors[i][3]));
        PURR_CHECK(near(c->tangent.x, -1) && near(c->tangent.y, 0) && near(c->tangent.z, 0) && near(c->tangent.w, -1));
        PURR_CHECK(c->glow == 0.5f && c->kind == 7 && c->spare == 0.0f);
    }
    static const int32_t wound[6] = {0, 2, 1, 0, 3, 2};
    PURR_CHECK(faces(seen->quadFaces, wound, 6));
    PURR_CHECK(at(seen->second, -11, 20, 30)); // Read where the pack has it
    // The same file as the built-in vertex, and as positions alone
    PURR_REQUIRE(purr_list_count(seen->plain) == 4 && purr_list_count(seen->points) == 4);
    for (int32_t i = 0; i < 4; i++) {
        const Vertex3 *v = purr_list_at(seen->plain, i, sizeof(Vertex3));
        const Point *p = purr_list_at(seen->points, i, sizeof(Point));
        PURR_CHECK(at(v->position, places[i][0], places[i][1], places[i][2]) && near(v->uv.x, uvs[i][0]) && near(v->uv.y, uvs[i][1]));
        PURR_CHECK(colored(v->color, colors[i][0], colors[i][1], colors[i][2], colors[i][3]));
        PURR_CHECK(at(p->position, places[i][0], places[i][1], places[i][2]));
    }
    // A copy is the code's own: one more in it, and the mesh as it was
    PURR_CHECK(seen->mine == 54);
    finish();
}

// Two primitives under a node in a node, each with a material's color: one
// mesh. Positions and normals as bytes; and a primitive with no normals and
// no indices, whose triangle gets vertices of its own and the way it faces.
PURR_TEST(mesh_assets_merge_a_files_parts_where_its_nodes_place_them)
{
    start();
    const Seen *seen = &world.Seen;
    PURR_REQUIRE(purr_list_count(seen->pair) == 6);
    static const float places[6][3] = {{-2, 0, 0}, {-6, 0, 0}, {-2, 4, 0}, {-2, 0, 2}, {-2, 2, 2}, {-4, 0, 2}};
    const float gray = display(0.5f);
    for (int32_t i = 0; i < 6; i++) {
        const Corner *c = corner(seen->pair, i);
        PURR_CHECK(at(c->position, places[i][0], places[i][1], places[i][2]));
        PURR_CHECK(at(c->normal, 0, 0, 1)); // The file's for the first three, and the triangle's own for the rest
        PURR_CHECK(i < 3 ? colored(c->color, 1, 0, 0, 1) : colored(c->color, gray, gray, gray, 0.5f));
        PURR_CHECK(c->uv.x == 0.0f && c->uv.y == 0.0f && c->tangent.w == 1.0f && c->glow == 0.5f && c->kind == 7);
        PURR_CHECK(near(c->tangent.x, 1) && near(c->tangent.y, 0) && near(c->tangent.z, 0));
    }
    PURR_CHECK(gray > 0.73f && gray < 0.74f);
    static const int32_t wound[6] = {0, 2, 1, 3, 4, 5};
    PURR_CHECK(faces(seen->pairFaces, wound, 6));
    finish();
}

// A .gltf whose buffer is a file beside it: vertices with a stride, a strip,
// sparse index replacements, and a node that mirrors, whose triangles keep
// the file's order. And one with its buffer inside it: sparse positions and
// indices starting from zeros, a fan, and a node that turns.
PURR_TEST(mesh_assets_read_gltf_with_its_buffers_beside_it_and_inside_it)
{
    start();
    const Seen *seen = &world.Seen;
    PURR_REQUIRE(purr_list_count(seen->strip) == 4 && purr_list_count(seen->inside) == 4);
    static const float strip[4][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}};
    static const float inside[4][3] = {{0, 0, 0}, {0, 1, 0}, {1, 1, 0}, {1, 0, 0}};
    static const float uvs[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const float gray = display(0.5f);
    for (int32_t i = 0; i < 4; i++) {
        const Corner *s = corner(seen->strip, i), *n = corner(seen->inside, i);
        PURR_CHECK(at(s->position, strip[i][0], strip[i][1], strip[i][2]) && at(s->normal, 0, 0, 1));
        PURR_CHECK(colored(s->color, 1, 1, 1, 1)); // No color and no material: white
        PURR_CHECK(at(n->position, inside[i][0], inside[i][1], inside[i][2]) && at(n->normal, 0, 0, 1));
        PURR_CHECK(near(n->uv.x, uvs[i][0]) && near(n->uv.y, uvs[i][1]) && colored(n->color, gray, gray, gray, 1));
    }
    static const int32_t strip_faces[6] = {0, 1, 2, 1, 3, 2};
    static const int32_t fan_faces[6] = {0, 2, 1, 0, 3, 2};
    PURR_CHECK(faces(seen->stripFaces, strip_faces, 6));
    PURR_CHECK(faces(seen->insideFaces, fan_faces, 6));
    finish();
}

// An OBJ: a face of four corners as two triangles that share vertices, a uv
// counted from the top, colors after positions, and a face with no normal.
PURR_TEST(mesh_assets_read_obj)
{
    start();
    const Seen *seen = &world.Seen;
    PURR_REQUIRE(purr_list_count(seen->box) == 7);
    static const float places[7][3] = {{0, 0, 0}, {-1, 1, 0}, {-1, 0, 0}, {0, 1, 0}, {0, 0, 0}, {0, 0, 2}, {-1, 0, 0}};
    static const float uvs[7][2] = {{0, 1}, {1, 0}, {1, 1}, {0, 0}, {0, 0}, {0, 0}, {0, 0}};
    static const float colors[7][3] = {{1, 0, 0}, {0, 0, 1}, {0, 1, 0}, {1, 1, 1}, {1, 0, 0}, {1, 1, 1}, {0, 1, 0}};
    for (int32_t i = 0; i < 7; i++) {
        const Corner *c = corner(seen->box, i);
        PURR_CHECK(at(c->position, places[i][0], places[i][1], places[i][2]));
        PURR_CHECK(i < 4 ? at(c->normal, 0, 0, 1) : at(c->normal, 0, -1, 0));
        PURR_CHECK(near(c->uv.x, uvs[i][0]) && near(c->uv.y, uvs[i][1]));
        PURR_CHECK(colored(c->color, colors[i][0], colors[i][1], colors[i][2], 1));
    }
    static const int32_t wound[9] = {0, 1, 2, 0, 3, 1, 4, 5, 6};
    PURR_CHECK(faces(seen->boxFaces, wound, 9));
    finish();
}

PURR_TEST(mesh_assets_float4_tangents_do_not_change_same_source_position_layouts)
{
    start();
    const purr_list plain[2] = {world.Seen.seamPlainFirst, world.Seen.seamPlainSecond};
    const purr_list plain_faces[2] = {world.Seen.seamPlainFirstFaces, world.Seen.seamPlainSecondFaces};
    const purr_list mapped[2] = {world.Seen.seamMappedFirst, world.Seen.seamMappedSecond};
    const purr_list mapped_faces[2] = {world.Seen.seamMappedFirstFaces, world.Seen.seamMappedSecondFaces};
    static const float places[4][3] = {{0, 0, 0}, {-1, 1, 0}, {-1, 0, 0}, {0, 1, 0}};
    static const int32_t original[6] = {0, 1, 2, 0, 3, 1};
    for (uint32_t order = 0; order < 2u; order++) {
        PURR_REQUIRE(purr_list_count(plain[order]) == 4 && purr_list_count(mapped[order]) == 6);
        PURR_CHECK(faces(plain_faces[order], original, 6));
        for (int32_t i = 0; i < 4; i++) {
            const Point *p = purr_list_at(plain[order], i, sizeof(Point));
            PURR_REQUIRE(p);
            PURR_CHECK(memcmp(&p->position, places[i], sizeof places[i]) == 0);
        }
        for (int32_t i = 0; i < 6; i++) {
            const int32_t *index = purr_list_at(mapped_faces[order], i, sizeof(int32_t));
            PURR_REQUIRE(index);
            const Corner *c = corner(mapped[order], *index);
            PURR_REQUIRE(c);
            PURR_CHECK(memcmp(&c->position, places[original[i]], sizeof places[0]) == 0);
            PURR_CHECK(at(c->normal, 0, 0, 1) && near(c->tangent.x, i < 3 ? -1 : 1));
            PURR_CHECK(c->tangent.y == 0 && c->tangent.z == 0 && c->tangent.w == (i < 3 ? 1 : -1));
            PURR_CHECK(c->glow == 0.5f && c->kind == 7 && c->spare == 0.0f);
        }
    }
    finish();
}

// A glob's meshes as a list, in order of their paths, and as a map by them;
// one file where the type holds many; a Mesh in a local, passed to a function
// and given back by one.
PURR_TEST(mesh_assets_are_lists_and_maps_of_a_globs_files)
{
    start();
    const Seen *seen = &world.Seen;
    PURR_CHECK(seen->all == 2 && seen->allCorners == 10);
    PURR_CHECK(seen->named == 4 && seen->namedCorners == 18);
    PURR_CHECK(seen->defaultCorners == 32);
    const purr_str keys = purr_text_view(seen->keys);
    const char *expected = "assets/meshes/inline.gltf;assets/meshes/pair.glb;assets/meshes/quad.glb;assets/meshes/strip.gltf;";
    PURR_CHECK(keys.bytes == (int32_t)strlen(expected) && memcmp(keys.ptr, expected, strlen(expected)) == 0);
    PURR_CHECK(seen->picked == 64); // Pick(1) is all[0], the pair; all[1] is the quad
    PURR_CHECK(seen->missing == 0 && seen->has);
    PURR_CHECK(seen->one == 109);
    finish();
}

// Whether what the view read of a mesh, once this frame, is what the match read of it: the same vertices, bit for
// bit, and the same triangles.
static bool viewed_is(const int which, const purr_list vertices, const purr_list indices)
{
    const viewed_mesh *m = &viewed[which];
    const int32_t count = purr_list_count(vertices);
    if (m->calls != 1 || m->vertex_count != count || count > 8 || m->index_count > 12) return false;
    for (int32_t i = 0; i < count; i++) {
        if (memcmp(&m->vertices[i], corner(vertices, i), sizeof(Corner)) != 0) return false;
    }
    return faces(indices, m->indices, m->index_count);
}

// Read by a view: a Mesh is its two lists, the pack's own. Two names of one file and one vertex are one mesh, which
// the pack has once; a list's element, a map's and what a function gives back are the meshes they name; and a pack
// loaded again with the same file in it reads the same.
PURR_TEST(mesh_assets_are_read_by_views_as_their_two_lists)
{
    start();
    const Seen *match = &world.Seen;
    for (int load = 0; load < 2; load++) {
        if (load) PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
        frame();
        // What the view read is the pack's vertices, as the match read them
        PURR_CHECK(viewed_is(VIEWED_QUAD, match->quad, match->quadFaces));
        PURR_CHECK(viewed[VIEWED_QUAD].indices[0] == 0 && viewed[VIEWED_QUAD].indices[1] == 2 && viewed[VIEWED_QUAD].indices[2] == 1);
        PURR_CHECK(viewed_is(VIEWED_PAIR, match->pair, match->pairFaces));
        PURR_CHECK(viewed_is(VIEWED_BOX, match->box, match->boxFaces));
        PURR_CHECK(viewed_is(VIEWED_NAMED, match->strip, match->stripFaces)); // The strip, by its key in the glob's map
        PURR_CHECK(viewed_is(VIEWED_INSIDE, match->inside, match->insideFaces));
        // One mesh however it's named: the quad's every time, by another name of the same file, by its two lists,
        // as the glob's list's second and as what Pick(0) gives back
        const Corner *quad = viewed[VIEWED_QUAD].at;
        PURR_CHECK(viewed_is(VIEWED_AGAIN, match->quad, match->quadFaces) && viewed[VIEWED_AGAIN].at == quad);
        PURR_CHECK(viewed_is(VIEWED_LISTS, match->quad, match->quadFaces) && viewed[VIEWED_LISTS].at == quad);
        PURR_CHECK(viewed_is(VIEWED_LISTED, match->quad, match->quadFaces) && viewed[VIEWED_LISTED].at == quad);
        PURR_CHECK(viewed_is(VIEWED_PICKED, match->quad, match->quadFaces) && viewed[VIEWED_PICKED].at == quad);
        // The box, by its name and as the list of one file
        PURR_CHECK(viewed_is(VIEWED_ONE, match->box, match->boxFaces) && viewed[VIEWED_ONE].at == viewed[VIEWED_BOX].at);
        // The key the map hasn't got: an empty mesh
        PURR_CHECK(viewed[VIEWED_MISSING].calls == 1 && viewed[VIEWED_MISSING].vertex_count == 0 && viewed[VIEWED_MISSING].index_count == 0);
        // The quad's file as the built-in vertex
        PURR_REQUIRE(viewed_plain.calls == 1 && viewed_plain.vertex_count == 4 && viewed_plain.index_count == 6);
        for (int32_t i = 0; i < 4; i++) {
            PURR_CHECK(memcmp(&viewed_plain.vertices[i], purr_list_at(match->plain, i, sizeof(Vertex3)), sizeof(Vertex3)) == 0);
        }
        PURR_CHECK(faces(match->quadFaces, viewed_plain.indices, 6));
    }
    finish();
}

// A pack another build made: a mesh it hasn't got, or has laid out as another
// vertex, reads as an empty one, in the match and in a view.
PURR_TEST(mesh_assets_missing_from_the_pack_read_as_empty)
{
    purr_pack_builder b = {0};
    // The quad's name, with vertices of another layout: 12 bytes each, where the game's Corner is 76
    static const float old_vertices[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
    static const uint32_t old_indices[3] = {0, 1, 2};
    uint8_t content[32] = {7};
    uint64_t blocks[2];
    purr_pack_mesh(&b, content, old_vertices, 12u, 3u, old_indices, 3u, blocks);
    purr_pack_name(&b, "quad", PURR_PACK_MESH, blocks[0], blocks[1], 0x12345678u);
    size_t size;
    uint8_t *other = purr_pack_end(&b, &size);
    PURR_REQUIRE(purr_assets_load(other, size));
    free(other);
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_local_init(&local);
    purr_text_use(&world.heap, &local.heap);
    const Seen *seen = &world.Seen;
    PURR_CHECK(purr_list_count(seen->quad) == 0 && purr_list_count(seen->quadFaces) == 0 && purr_list_count(seen->box) == 0);
    PURR_CHECK(seen->all == 0 && seen->named == 0 && seen->one == 0 && seen->picked == 0 && !seen->has);
    PURR_CHECK(seen->defaultCorners == 0);
    PURR_CHECK(seen->mine == 10); // The copy is the one vertex the code added
    frame();
    for (int i = 0; i < VIEWED_MESHES; i++) {
        // Each read once, with nothing in it; the list of one file has no element to read
        PURR_CHECK(viewed[i].calls == (i == VIEWED_ONE ? 0u : 1u) && viewed[i].vertex_count == 0 && viewed[i].index_count == 0);
    }
    PURR_CHECK(viewed_plain.calls == 1 && viewed_plain.vertex_count == 0 && viewed_plain.index_count == 0);
    finish();
}
