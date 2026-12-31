#include <math.h>
#include <stdint.h>

#include "bodies_sized.h"
#include "purr/pack.h"
#include "purr_test.h"

// Root motion moves an object by how large it is in the world, where one above it is scaled (bodies_sized.purr)

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world w;

static purr_entity of(int which)
{
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_has_Case(&w, e) && purr_get_Case(&w, e).which == which) return e;
    }
    return (purr_entity){0};
}

static float speed(int which)
{
    const purr_float3 v = purr_get_Box3D_Body(&w, of(which)).velocity;
    return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
}

static float flat_speed(int which)
{
    const purr_float2 v = purr_get_Box2D_Body(&w, of(which)).velocity;
    return sqrtf(v.x * v.x + v.y * v.y);
}

static purr_float3 place(int which) { return purr_get_Transform(&w, of(which)).localPosition; }

static int near(float a, float b) { return fabsf(a - b) < 0.01f; }

PURR_TEST(root_motion_is_by_the_size_in_the_world)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 16.0f);
    for (int i = 0; i < 8; i++) purr_world_tick(&w);
    PURR_CHECK(near(speed(0), 1.5f)); // A meter a second, by half of three
    PURR_CHECK(near(flat_speed(1), 1.5f));
    PURR_CHECK(near(speed(2), 0.5f)); // Nothing above it
    PURR_CHECK(near(place(3).x * 3, 0.25f) && near(place(3).y, 0) && near(place(3).z, 0));
    for (int i = 0; i < 8; i++) purr_world_tick(&w);
    PURR_CHECK(near(speed(0), 2)); // ...and by half of four once what is above has grown
    PURR_CHECK(near(flat_speed(1), 2));
    PURR_CHECK(near(speed(2), 0.5f));
    PURR_CHECK(near(place(3).x * 3, 0.5f) && near(place(3).z, 0));
}
