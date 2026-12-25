#include <string.h>

#include "local_fields_same.h"

// Local fields of the match's components and singletons: this machine's,
// outside the match. One machine here, with its worlds made by hand: the one
// its views show, and the last one the server confirmed where a test has one.
// local_fields_net_test.c has machines on a network.

static purr_world world;
static purr_world verified;
static purr_world base;
static purr_local local;
static purr_local other;
static purr_views views;

static purr_entity BOX4, BOX3, BOX5;

// The meshes a frame's views hand over to be shown: how many, their corners that are as Bake made them, and how far
// along x their boxes are, together.
static uint32_t meshes;
static int32_t mesh_corners;
static float mesh_reach;

void ShowMesh(const Vertex3 *corners, const int32_t corner_count, const int32_t *faces, const int32_t face_count, const purr_float3 at)
{
    meshes++;
    for (int32_t i = 0; i < corner_count && i < face_count; i++) mesh_corners += corners[i].position.x == (float)i && faces[i] == i;
    mesh_reach += at.x;
}

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    BOX4 = purr_entity_in_slot(&world.entities, 1); // With a Label
    BOX3 = purr_entity_in_slot(&world.entities, 2); // With a Glow
    BOX5 = purr_entity_in_slot(&world.entities, 3); // With both
    purr_local_init(&local);
}

static purr_entity box_with_sides(const purr_world *w, const int32_t sides)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Box(w, e) && purr_get_Box(w, e).sides == sides) return e;
    }
    return (purr_entity){0};
}

static void frame_on(purr_local *l, const purr_world *w, const purr_world *confirmed)
{
    meshes = 0;
    mesh_corners = 0;
    mesh_reach = 0.0f;
    purr_frame(w, NULL, 1.0f, confirmed, NULL, 1.0f, l, &views);
    purr_text_use(NULL, &l->heap);
}

static void frame(void)
{
    frame_on(&local, &world, NULL);
}

static bool text_is(const purr_local *l, const purr_text text, const char *want)
{
    const purr_str s = purr_text_read(&l->heap, text);
    return s.bytes == (int32_t)strlen(want) && memcmp(s.ptr, want, strlen(want)) == 0;
}

PURR_TEST(local_fields_bake_once_and_show)
{
    start();
    PURR_CHECK(!purr_has_Box_local(&local, BOX4));
    PURR_CHECK(purr_get_Box_local(&local, BOX4).age == 0.5f);
    const Box_local defaults = purr_get_Box_local(&local, BOX4);
    PURR_CHECK(defaults.pieces.at[0].x == 1.0f && defaults.pieces.at[1].z == 6.0f);
    PURR_CHECK(local.Arena_local.tiles.at[1].at[0] == 3);
    frame();
    const Box_local four = purr_get_Box_local(&local, BOX4);
    const Box_local three = purr_get_Box_local(&local, BOX3);
    PURR_CHECK(purr_has_Box_local(&local, BOX4) && purr_has_Box_local(&local, BOX3) && purr_has_Box_local(&local, BOX5));
    PURR_CHECK(four.bakes == 1 && purr_list_count(four.verts) == 4 && purr_list_count(four.faces) == 4);
    PURR_CHECK(three.bakes == 1 && purr_list_count(three.verts) == 3);
    PURR_CHECK(four.age == 1.5f);
    PURR_CHECK(four.pieces.at[0].x == 5.0f && four.pieces.at[0].y == 2.0f);
    PURR_CHECK(four.pieces.at[1].x == 4.0f && four.pieces.at[1].y == 1.5f && four.pieces.at[1].z == 1.0f);
    PURR_CHECK(three.pieces.at[0].x == 4.0f);
    PURR_CHECK(local.Arena_local.tiles.at[1].at[0] == 4 && local.Arena_local.tiles.at[0].at[1] == 2);
    PURR_CHECK(local.Stats.corners == 12);
    // Each box showed its own mesh, from its local fields: 4, 3 and 5 corners, at x = 1, 2 and 3
    PURR_CHECK(meshes == 3 && mesh_corners == 12 && mesh_reach == 6.0f);

    frame();
    frame();
    PURR_CHECK(purr_get_Box_local(&local, BOX4).bakes == 1);
    PURR_CHECK(purr_get_Box_local(&local, BOX4).age == 3.5f);
    PURR_CHECK(purr_get_Box_local(&local, BOX4).pieces.at[0].x == 13.0f);
    PURR_CHECK(local.Stats.corners == 36);
    PURR_CHECK(local.purr_fields_Box.rows.count == 3);
}

// The match's struct has no local fields, and frames that write them leave the
// world as it was.
PURR_TEST(local_fields_are_outside_the_match)
{
    PURR_CHECK(sizeof(Box) == sizeof(purr_float3) + sizeof(int32_t));
    PURR_CHECK(sizeof(Label) == sizeof(int32_t) && sizeof(Arena) == sizeof(float));
    start();
    purr_world_tick(&world);
    const uint64_t hash = purr_world_hash(&world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *before = malloc(size);
    uint8_t *after = malloc(size);
    purr_world_pack(&world, before, size);
    local.Stats.pulsing = true;
    for (int i = 0; i < 3; i++) frame();
    PURR_CHECK(purr_world_pack(&world, NULL, 0) == size);
    purr_world_pack(&world, after, size);
    PURR_CHECK(memcmp(before, after, size) == 0 && purr_world_hash(&world) == hash);
    free(before);
    free(after);
}

static void frames_between(const purr_world *w)
{
    local.Stats.pulsing = true;
    for (int i = 0; i < 2; i++) frame_on(&local, w, NULL);
}

// The same world as the game without local fields: its hash, bytes, what a joining player downloads and a delta.
PURR_TEST(local_fields_match_is_the_same)
{
    purr_local_init(&local);
    same_match_check(&world, &base, frames_between);
    PURR_CHECK(local.purr_fields_Box.rows.count == 3 && local.Stats.forgotten == 1);
}

// Entities nothing was written for take no memory, and read as the defaults.
PURR_TEST(local_fields_take_memory_once_written)
{
    start();
    frame();
    PURR_CHECK(!purr_has_Glow_local(&local, BOX3) && !purr_has_Glow_local(&local, BOX5));
    PURR_CHECK(local.purr_fields_Glow.rows.count == 0);
    PURR_CHECK(local.Stats.fresh == 202);

    // A view that writes some of them: those have a row from then on
    local.Stats.pulsing = true;
    frame();
    PURR_CHECK(purr_has_Glow_local(&local, BOX3) && !purr_has_Glow_local(&local, BOX5));
    PURR_CHECK(purr_get_Glow_local(&local, BOX3).pulse == 0.25f && purr_get_Glow_local(&local, BOX3).lit == 1);
    PURR_CHECK(purr_get_Glow_local(&local, BOX5).pulse == 0.0f);
    frame();
    PURR_CHECK(purr_get_Glow_local(&local, BOX3).pulse == 0.5f);
    PURR_CHECK(local.purr_fields_Glow.rows.count == 1);
    PURR_CHECK(local.Stats.fresh == 405);
}

// Defaults the heap holds: an entity's own once a view that writes them runs
// for it.
PURR_TEST(local_fields_defaults_can_be_text_and_lists)
{
    start();
    frame();
    Label_local one = purr_get_Label_local(&local, BOX4);
    PURR_CHECK(purr_has_Label_local(&local, BOX4) && purr_has_Label_local(&local, BOX5));
    PURR_CHECK(text_is(&local, one.text, "new") && purr_list_count(one.marks) == 2);
    PURR_CHECK(one.text.at != purr_get_Label_local(&local, BOX5).text.at);
    local.Stats.pulsing = true;
    frame();
    one = purr_get_Label_local(&local, BOX4);
    const Label_local two = purr_get_Label_local(&local, BOX5);
    PURR_CHECK(text_is(&local, one.text, "label 1") && text_is(&local, two.text, "label 2"));
    PURR_CHECK(purr_list_count(one.marks) == 3 && purr_list_count(two.marks) == 3);
    // A local field holds a LocalEntity: the spark each spawned
    PURR_CHECK(purr_local_entity_count(&local) == 2);
    PURR_CHECK(purr_get_purr_local_component_Spark(&local, one.spark).of == 1 && purr_get_purr_local_component_Spark(&local, two.spark).of == 2);
}

PURR_TEST(local_fields_of_a_singleton)
{
    start();
    frame();
    frame();
    PURR_CHECK(local.Arena_local.painted == 2);
    const purr_color *cell = purr_grid_read(&local.heap, local.Arena_local.floor, 1, 2, 0, &purr_shape_Grid2_Color);
    PURR_REQUIRE(cell != NULL);
    PURR_CHECK(cell->r == 8.0f && cell->a == 1.0f);
    PURR_CHECK(world.Arena.size == 8.0f);
    // Loops that run at once, a sort and a map, on local fields
    const purr_list heights = local.Arena_local.heights;
    PURR_REQUIRE(purr_list_count(heights) == 4);
    PURR_CHECK(*(const float *)purr_list_at(heights, 0, sizeof(float)) == 3.0f);
    PURR_CHECK(*(const float *)purr_list_at(heights, 3, sizeof(float)) == 6.0f);
    PURR_CHECK(purr_map_count(local.Arena_local.tally) == 2);
    cell = purr_grid_read(&local.heap, local.Arena_local.floor, 3, 2, 0, &purr_shape_Grid2_Color);
    PURR_REQUIRE(cell != NULL);
    PURR_CHECK(cell->g == 2.0f && cell->a == 1.0f);

    // The match goes: they're their defaults again, after their handler ran
    frame_on(&local, NULL, NULL);
    PURR_CHECK(local.Stats.arenas == 2);
    PURR_CHECK(local.Arena_local.painted == 0);
    PURR_CHECK(!purr_grid_read(&local.heap, local.Arena_local.floor, 1, 2, 0, &purr_shape_Grid2_Color));
    PURR_CHECK(local.purr_fields_Box.rows.count == 0 && local.Stats.forgotten == 3);
    frame_on(&local, NULL, NULL);
    PURR_CHECK(local.Stats.arenas == 2);
    frame();
    PURR_CHECK(local.Arena_local.painted == 1);
}

// An entity's local fields go with it, after local handlers of Forgotten ran
// with them, and an entity that takes its slot starts from the defaults.
PURR_TEST(local_fields_go_with_the_entity)
{
    start();
    frame();
    world.Rules.drop = 3;
    purr_world_tick(&world);
    world.Rules.drop = 0;
    PURR_REQUIRE(!purr_has_Box(&world, BOX3));
    frame();
    PURR_CHECK(!purr_has_Box_local(&local, BOX3) && purr_has_Box_local(&local, BOX4));
    PURR_CHECK(local.Stats.forgotten == 1 && local.Stats.lastBakes == 103);
    PURR_CHECK(purr_entity_equal(local.Stats.last, BOX3));

    world.Rules.spawn = 6;
    purr_world_tick(&world);
    const purr_entity next = box_with_sides(&world, 6);
    PURR_REQUIRE(purr_has_Box(&world, next));
    frame();
    const Box_local six = purr_get_Box_local(&local, next);
    PURR_CHECK(six.bakes == 1 && purr_list_count(six.verts) == 6 && six.age == 1.5f);
    PURR_CHECK(local.Stats.forgotten == 1);
}

// Losing the component is losing its local fields; the entity's others stay.
PURR_TEST(local_fields_go_with_the_component)
{
    start();
    local.Stats.pulsing = true;
    frame();
    PURR_REQUIRE(purr_has_Glow_local(&local, BOX3));
    world.Rules.shed = true;
    purr_world_tick(&world);
    PURR_REQUIRE(!purr_has_Glow(&world, BOX3) && purr_has_Box(&world, BOX3));
    frame();
    PURR_CHECK(!purr_has_Glow_local(&local, BOX3));
    PURR_CHECK(purr_has_Box_local(&local, BOX3) && purr_get_Box_local(&local, BOX3).bakes == 1);
}

// They go when the entity is in neither the world views show nor the last one
// the server confirmed: a destroy the client predicted wrong takes nothing,
// and a spawn it predicted that never happened leaves nothing.
PURR_TEST(local_fields_outlast_a_wrong_prediction)
{
    start();
    frame();
    purr_world_copy(&verified, &world);

    // The client predicts the box destroyed; the server hasn't said
    world.Rules.drop = 3;
    purr_world_tick(&world);
    world.Rules.drop = 0;
    PURR_REQUIRE(!purr_has_Box(&world, BOX3) && purr_has_Box(&verified, BOX3));
    frame_on(&local, &world, &verified);
    PURR_CHECK(purr_has_Box_local(&local, BOX3) && local.Stats.forgotten == 0);
    const float age = purr_get_Box_local(&local, BOX3).age;

    // The server says it wasn't: the box is back, with what was kept for it
    purr_world_tick(&verified);
    purr_world_copy(&world, &verified);
    frame_on(&local, &world, &verified);
    PURR_CHECK(purr_get_Box_local(&local, BOX3).bakes == 1);
    PURR_CHECK(purr_get_Box_local(&local, BOX3).age == age + 1.0f);

    // A destroy the server confirms: gone once it's in neither
    world.Rules.drop = 3;
    purr_world_tick(&world);
    frame_on(&local, &world, &verified);
    PURR_CHECK(purr_has_Box_local(&local, BOX3));
    verified.Rules.drop = 3;
    purr_world_tick(&verified);
    frame_on(&local, &world, &verified);
    PURR_CHECK(!purr_has_Box_local(&local, BOX3) && local.Stats.forgotten == 1);
    world.Rules.drop = verified.Rules.drop = 0;

    // A spawn the client predicted, which the server never had
    world.Rules.spawn = 7;
    purr_world_tick(&world);
    const purr_entity predicted = box_with_sides(&world, 7);
    PURR_REQUIRE(purr_has_Box(&world, predicted) && !purr_has_Box(&verified, predicted));
    frame_on(&local, &world, &verified);
    PURR_CHECK(purr_has_Box_local(&local, predicted) && purr_list_count(purr_get_Box_local(&local, predicted).verts) == 7);
    purr_world_tick(&verified);
    purr_world_copy(&world, &verified);
    frame_on(&local, &world, &verified);
    PURR_CHECK(!purr_has_Box_local(&local, predicted) && local.Stats.forgotten == 2);
    PURR_CHECK(local.Stats.lastBakes == 107);
    purr_world_free(&verified);
}

// Correcting the initializer at the same causal spawn preserves identity and
// local fields. The same spawn site on another tick produces another entity.
PURR_TEST(local_fields_follow_causal_identity_across_initializer_corrections)
{
    start();
    frame();
    purr_world_copy(&verified, &world);

    // The client predicts a box of 7 sides
    world.Rules.spawn = 7;
    purr_world_tick(&world);
    const purr_entity handle = box_with_sides(&world, 7);
    PURR_REQUIRE(purr_get_Box(&world, handle).sides == 7);
    frame_on(&local, &world, &verified);
    frame_on(&local, &world, &verified);
    PURR_CHECK(purr_list_count(purr_get_Box_local(&local, handle).verts) == 7 && purr_get_Box_local(&local, handle).age == 2.5f);

    // The server had nine sides at the same causal spawn.
    verified.Rules.spawn = 9;
    purr_world_tick(&verified);
    purr_world_copy(&world, &verified);
    PURR_REQUIRE(purr_get_Box(&world, handle).sides == 9);
    frame_on(&local, &world, &verified);
    const Box_local nine = purr_get_Box_local(&local, handle);
    PURR_CHECK(local.Stats.forgotten == 0);
    PURR_CHECK(nine.bakes == 1 && purr_list_count(nine.verts) == 7 && nine.age == 3.5f);
    PURR_CHECK(purr_get_Box_local(&local, BOX4).bakes == 1 && purr_get_Box_local(&local, BOX4).age == 4.5f);

    // A spawn the server has as the client predicted it is the same entity
    world.Rules.spawn = 6;
    purr_world_tick(&world);
    const purr_entity next = box_with_sides(&world, 6);
    PURR_REQUIRE(purr_get_Box(&world, next).sides == 6);
    frame_on(&local, &world, &verified);
    verified.Rules.spawn = 6;
    purr_world_tick(&verified);
    purr_world_copy(&world, &verified);
    PURR_CHECK(purr_entity_equal(box_with_sides(&world, 6), next));
    frame_on(&local, &world, &verified);
    PURR_CHECK(purr_get_Box_local(&local, next).bakes == 1 && purr_get_Box_local(&local, next).age == 2.5f);
    PURR_CHECK(local.Stats.forgotten == 0);

    // The same values a tick later are another spawn
    purr_world_copy(&base, &world);
    world.Rules.spawn = 8;
    purr_world_tick(&world);
    const purr_entity eight = box_with_sides(&world, 8);
    purr_world_tick(&base);
    base.Rules.spawn = 8;
    purr_world_tick(&base);
    const purr_entity later = box_with_sides(&base, 8);
    PURR_REQUIRE(!purr_entity_is_null(later));
    PURR_CHECK(!purr_entity_is_null(eight) && !purr_entity_equal(eight, later));

    // In a world that came as bytes they're the same entities, and what's kept stays
    const uint32_t size = purr_world_pack(&verified, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_world_pack(&verified, bytes, size);
    PURR_REQUIRE(purr_world_unpack(&base, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&base) == purr_world_hash(&verified));
    purr_world_tick(&base);
    frame_on(&local, &base, &base);
    PURR_CHECK(local.Stats.forgotten == 0 && local.purr_fields_Box.rows.count == 5);
    PURR_CHECK(purr_get_Box_local(&local, next).bakes == 1 && purr_get_Box_local(&local, handle).bakes == 1);
    purr_world_free(&verified);
}

// Every machine has them, whenever it learned of the entity, each from the
// defaults: nothing of one machine's reaches another.
PURR_TEST(local_fields_start_at_their_defaults_on_every_machine)
{
    start();
    for (int i = 0; i < 4; i++) frame();
    purr_local_init(&other); // A machine that joined later, with the same world
    PURR_CHECK(!purr_has_Box_local(&other, BOX4));
    frame_on(&other, &world, NULL);
    PURR_CHECK(purr_get_Box_local(&other, BOX4).bakes == 1 && purr_get_Box_local(&other, BOX4).age == 1.5f);
    PURR_CHECK(purr_get_Box_local(&local, BOX4).age == 4.5f);
    PURR_CHECK(other.Arena_local.painted == 1 && local.Arena_local.painted == 4);
    PURR_CHECK(purr_get_Box_local(&other, BOX4).pieces.at[0].x == 5.0f);
    PURR_CHECK(purr_get_Box_local(&local, BOX4).pieces.at[0].x == 17.0f);
    PURR_CHECK(other.Arena_local.tiles.at[1].at[0] == 4 && local.Arena_local.tiles.at[1].at[0] == 7);
    purr_local_free(&other);
}

// A match that's over takes what was kept for it, whatever the next frame sees:
// another match's entities have the same handles.
PURR_TEST(local_fields_go_when_the_match_is_over)
{
    start();
    for (int i = 0; i < 3; i++) frame();
    purr_local_disconnected(&local, PURR_DISCONNECT_LEFT, NULL);
    purr_world_init(&world, 1.0f / 60.0f); // The next match, by the frame after
    frame();
    PURR_CHECK(local.Stats.forgotten == 3 && local.Stats.arenas == 3);
    PURR_CHECK(purr_get_Box_local(&local, BOX4).bakes == 1 && purr_get_Box_local(&local, BOX4).age == 1.5f);
    PURR_CHECK(local.Arena_local.painted == 1);
    PURR_CHECK(purr_get_Box_local(&local, BOX4).pieces.at[0].x == 5.0f);
    PURR_CHECK(local.Arena_local.tiles.at[1].at[0] == 4);
}

// The local state as bytes, as hot reloading carries it where a new build is
// a new program: local fields go with it.
PURR_TEST(local_fields_are_in_the_local_states_bytes)
{
    start();
    local.Stats.pulsing = true;
    for (int i = 0; i < 2; i++) frame();
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_local_pack(&local, bytes, size);
    PURR_REQUIRE(purr_local_unpack(&other, bytes, size));
    free(bytes);
    purr_text_use(NULL, &other.heap);
    const Box_local five = purr_get_Box_local(&other, BOX5);
    PURR_CHECK(five.bakes == 1 && five.age == 2.5f && purr_list_count(five.verts) == 5);
    PURR_CHECK(purr_has_Glow_local(&other, BOX3) && !purr_has_Glow_local(&other, BOX5));
    PURR_CHECK(text_is(&other, purr_get_Label_local(&other, BOX4).text, "label 1"));
    PURR_CHECK(other.Arena_local.painted == 2);
    PURR_CHECK(five.pieces.at[0].x == 11.0f && five.pieces.at[1].y == 2.5f);
    PURR_CHECK(other.Arena_local.tiles.at[1].at[0] == 5);
    // And it goes on from there
    frame_on(&other, &world, NULL);
    PURR_CHECK(purr_get_Box_local(&other, BOX5).bakes == 1 && purr_get_Box_local(&other, BOX5).age == 3.5f);
    PURR_CHECK(purr_get_Box_local(&other, BOX5).pieces.at[0].x == 16.0f);
    PURR_CHECK(other.Arena_local.tiles.at[1].at[0] == 6);
    purr_local_free(&other);
}

// C reads and sets them through the local state.
PURR_TEST(local_fields_from_c)
{
    start();
    Glow_local glow = purr_get_Glow_local(&local, BOX5);
    glow.pulse = 9.0f;
    purr_set_Glow_local(&local, BOX5, glow);
    PURR_CHECK(purr_has_Glow_local(&local, BOX5) && purr_get_Glow_local(&local, BOX5).pulse == 9.0f);
    frame();
    PURR_CHECK(purr_get_Glow_local(&local, BOX5).pulse == 9.0f);
    PURR_CHECK(local.Stats.fresh == 201);

    // Set for an entity the match hasn't got: gone by the frame after a tick
    purr_set_Glow_local(&local, (purr_entity){40, 1}, glow);
    purr_world_tick(&world);
    frame();
    PURR_CHECK(!purr_has_Glow_local(&local, (purr_entity){40, 1}) && purr_has_Glow_local(&local, BOX5));
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&base);
}
