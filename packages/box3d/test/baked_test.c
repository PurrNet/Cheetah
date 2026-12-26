#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "baked.h"
#include "purr/debug.h"
#include "purr/pack.h"
#include "purr_test.h"

void b3t_check(bool enabled, bool whenever);
void b3t_forget(void);
void b3t_geometry_most(int32_t bytes);

// The pack, as C (purr_add_game's --pack-c for HOST programs)
extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

// What the package records of a shape it made (shapes.inc's shape_record), and what its source starts with for a
// mesh: the fields from its scale to its cache, its lists' counts, its body's type, and how it keeps its baked bytes;
// for a hull: the fields from its scale to its sensor, its lists' counts, and how it keeps its baked bytes.
typedef struct record { purr_entity owner; int64_t body, shape; purr_list source; int32_t kind; uint8_t padding[4]; } record;
_Static_assert(sizeof(record) == 48, "the package's record changed");
// For a height field: the fields from its columns to its cache, its lists' counts, its body's type, and how it keeps
// its baked bytes.
enum { MESH_SOURCE_HEAD = 64 + 8 + 4 + 8 + 32, HULL_SOURCE_HEAD = 94 + 8 + 8 + 32, ISLANDS_BYTES = 168,
       TERRAIN_SOURCE_HEAD = 40 + 8 + 4 + 8 + 32 };

// What the package says as Debug.Log is, of a hull it cut down: once a program, in whichever test steps first
static int hull_said;
static char hull_line[512];
static void heard(const int kind, const char *text, const char *file, const int line)
{
    (void)kind;
    (void)file;
    (void)line;
    if (!strstr(text, "a HullCollider of")) return;
    hull_said++;
    snprintf(hull_line, sizeof hull_line, "%s", text);
}

static bool near(const float a, const float b) { return fabsf(a - b) < 0.0001f; }
static purr_entity tagged(purr_world *w, bool (*has)(const purr_world *, purr_entity))
{
    for (uint32_t i = 1; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (has(w, e)) return e;
    }
    return (purr_entity){0};
}
static const record *record_of(const purr_world *w, const purr_entity e, const int32_t kind)
{
    for (int32_t i = 0; i < purr_list_count(w->Box3D_Physics.colliders); i++) {
        const record *r = purr_list_at(w->Box3D_Physics.colliders, i, sizeof *r);
        if (r && r->body && (r->kind & 7) == kind && purr_entity_equal(r->owner, e)) return r;
    }
    return NULL;
}
static const record *mesh_record(const purr_world *w, const purr_entity e) { return record_of(w, e, 3); }
static const Observed_local *probe(purr_world *w, purr_local *local)
{
    const uint64_t before = purr_world_hash(w);
    purr_views views = {0};
    purr_frame(w, NULL, 1, NULL, NULL, 1, local, &views);
    PURR_CHECK(purr_world_hash(w) == before);
    return &local->Observed_local;
}
static void meshes_answer(purr_world *w, purr_local *local)
{
    const Observed_local *o = probe(w, local);
    PURR_CHECK(o->floor && near(o->fraction, 0.5f) && !o->gap);
    PURR_CHECK(o->turned && !o->turnedGap && o->own);
    // The terrain: 1.25 m up 2.5 m along its ramp, its heights kept in 16 bits between 0 and 1 (within 4 m / 65535),
    // so the ray from 10 m down to -10 meets it 0.4375 along; none through its hole; and stretched twice by its
    // scale, 1.25 m up 5 m along
    printf("  the terrain met at %.6f, stretched at %.6f\n", (double)o->hillFraction, (double)o->stretchedFraction);
    PURR_CHECK(o->hill && fabsf(o->hillFraction - 0.4375f) < 0.0001f && !o->hillHole);
    PURR_CHECK(o->stretched && fabsf(o->stretchedFraction - 0.4375f) < 0.0001f);
    // Unity's terrain is Unity's ground, square by square, and numbers' is Godot's and Unreal's
    printf("  the ridges looked at in %d places: %.6f m off at most, and %.6f as numbers, %.6f of a file\n", (int)o->ridges,
           (double)o->ridgesOff, (double)o->plainOff, (double)o->theirsOff);
    PURR_CHECK(o->ridges == 80 && o->ridgesOff < 0.00002f && o->plainOff < 0.0001f && o->theirsOff == o->plainOff);
}
// The crate at rest, half its 0.5 up, its body unturned and its hull turned 45 degrees: the ray along x at z = 0 meets
// the side its 0.5 across makes, sqrt(0.5) before its middle less how far its middle is from z = 0 (that side runs at
// 45 degrees). Unturned, it would meet it at 0.5.
static void crate_answers(purr_world *w, purr_local *local)
{
    const Box3D_Body b = purr_get_Box3D_Body(w, tagged(w, purr_has_Crate));
    PURR_CHECK(b.position.y >= 0.24f && b.position.y <= 0.26f && fabsf(b.rotation.value.w) > 0.9999f);
    const Observed_local *o = probe(w, local);
    const float side = b.position.x - sqrtf(0.5f) - b.position.z;
    printf("  crate at %g %g %g, its side at %g of %g\n", (double)b.position.x, (double)b.position.y, (double)b.position.z,
           (double)(190 + 20 * o->crateFraction), (double)side);
    PURR_CHECK(o->crate && fabsf(190 + 20 * o->crateFraction - side) < 0.002f);
}

PURR_TEST(box3d_baked_meshes_collide_turn_and_keep_their_id)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_debug_log_to(heard);
    b3t_check(true, true);
    purr_world w = {0}, decoded = {0};
    purr_local local = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    // The floor, the turned one, the world's own, the two spheres, the crate's floor, the crate, the ball's hull and the
    // five terrains; none of the five meshes, two hulls and three height fields that can't be
    PURR_CHECK(w.Box3D_Physics.shapes == 13);
    meshes_answer(&w, &local);
    // The ball of 60 points keeps fewer corners, and that's said once, though it's made again below
    printf("  said: %s\n", hull_line);
    PURR_CHECK(hull_said == 1 && strstr(hull_line, "purr: Box3D: the hull of a HullCollider of 60 points is over the "
                                                   "limit of 128 corners, faces or edges, so it keeps only "));
    // The asset's mesh is kept by its ID, and the world's own list by its bytes
    const record *floor = mesh_record(&w, tagged(&w, purr_has_Floor)), *own = mesh_record(&w, tagged(&w, purr_has_Own));
    PURR_REQUIRE(floor && own);
    PURR_CHECK(purr_list_count(floor->source) == MESH_SOURCE_HEAD);
    PURR_CHECK(purr_list_count(own->source) == MESH_SOURCE_HEAD + ISLANDS_BYTES);
    const record *crate = record_of(&w, tagged(&w, purr_has_Crate), 4);
    PURR_CHECK(crate && purr_list_count(crate->source) == HULL_SOURCE_HEAD);
    const record *hill = record_of(&w, tagged(&w, purr_has_Hill), 5);
    PURR_CHECK(hill && purr_list_count(hill->source) == TERRAIN_SOURCE_HEAD);
    // A machine that joins has the world's bytes and the asset's ID, and the same shapes from them
    const uint32_t size = purr_world_pack(&w, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_CHECK(purr_world_pack(&w, bytes, size) == size);
    b3t_forget();
    PURR_CHECK(purr_world_unpack(&decoded, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&decoded) == purr_world_hash(&w));
    meshes_answer(&decoded, &local);
    uint64_t sequence = 0;
    for (int i = 0; i < 110; i++) {
        purr_world_tick(&w);
        purr_world_tick(&decoded);
        const uint64_t hash = purr_world_hash(&w);
        PURR_CHECK(purr_world_hash(&decoded) == hash);
        sequence = purr_hash_more(sequence, &hash, sizeof hash);
    }
    for (uint32_t i = 1; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (!purr_has_Falling(&w, e)) continue;
        const Box3D_Body b = purr_get_Box3D_Body(&w, e);
        printf("  falling body gap=%d, y=%g\n", purr_get_Falling(&w, e).gap, (double)b.position.y);
        PURR_CHECK(purr_get_Falling(&w, e).gap ? b.position.y < -10 : b.position.y >= 0.24f && b.position.y <= 0.27f);
    }
    crate_answers(&w, &local);
    crate_answers(&decoded, &local);
    printf("  baked simulation sequence: %016llx\n", (unsigned long long)sequence);
    PURR_CHECK(sequence == UINT64_C(0x441e52eb92783f30));
    purr_world_free(&decoded); purr_world_free(&w); purr_local_free(&local);
}

PURR_TEST(box3d_baked_mesh_past_the_room_has_no_shape)
{
    // Room for no mesh: every one is refused, on stderr once, and the program goes on
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_debug_log_to(heard);
    b3t_geometry_most(64);
    purr_world w = {0};
    purr_local local = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    PURR_CHECK(w.Box3D_Physics.shapes == 5); // The spheres, the crate's floor, the crate and the ball, which take no room
    PURR_CHECK(!probe(&w, &local)->floor);
    purr_world_free(&w); purr_local_free(&local);
    b3t_geometry_most(0);
}
