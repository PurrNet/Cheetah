#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static bool matrix_near(purr_float4x4 a, purr_float4x4 b)
{
    const purr_float4 ac[] = {a.c0, a.c1, a.c2, a.c3};
    const purr_float4 bc[] = {b.c0, b.c1, b.c2, b.c3};
    for (int i = 0; i < 4; i++) {
        if (purr_abs_f(ac[i].x - bc[i].x) > 0.001f || purr_abs_f(ac[i].y - bc[i].y) > 0.001f
            || purr_abs_f(ac[i].z - bc[i].z) > 0.001f || purr_abs_f(ac[i].w - bc[i].w) > 0.001f) return false;
    }
    return true;
}

typedef struct presentation_case {
    purr_world before, after;
    purr_local local;
    purr_views views;
} presentation_case;

static void presentation_start(presentation_case *c)
{
    memset(c, 0, sizeof *c);
    purr_world_init(&c->before, 0.1f);
    purr_world_copy(&c->after, &c->before);
    purr_local_init(&c->local);
}

static void presentation_end(presentation_case *c)
{
    purr_world_free(&c->before);
    purr_world_free(&c->after);
    purr_local_free(&c->local);
}

static void presentation_frame(presentation_case *c, const purr_world *previous, float alpha)
{
    purr_frame(&c->after, previous, alpha, &c->after, NULL, 1, &c->local, &c->views);
}

static void presentation_correct(presentation_case *c)
{
    const purr_view_correction correction = {.before = &c->before, .before_previous = NULL, .after = &c->after,
        .after_previous = NULL, .alpha = 1};
    purr_local_correct(&c->local, &correction);
}

static bool rotation_near(purr_quaternion a, purr_quaternion b)
{
    return purr_abs_f(purr_dot_q(purr_normalize_q(a), purr_normalize_q(b))) > 0.99999f;
}

static void change_presentation(presentation_case *c)
{
    Transform root = purr_get_Transform(&c->before, c->before.Control.a);
    root.localRotation = purr_euler_q(purr_f3(0, 0.8f, 0));
    PURR_REQUIRE(purr_set_Transform(&c->before, c->before.Control.a, root));
    root.localPosition.x = 4;
    root.localRotation = purr_identity_q();
    root.localScale = purr_f3(3, 3, 3);
    PURR_REQUIRE(purr_set_Transform(&c->after, c->after.Control.a, root));
    Transform child = purr_get_Transform(&c->after, c->after.Control.b);
    child.localPosition.x = 1;
    PURR_REQUIRE(purr_set_Transform(&c->after, c->after.Control.b, child));
}

PURR_TEST(transform_default_corrections_preserve_position_rotation_and_hashes)
{
    presentation_case c;
    presentation_start(&c);
    change_presentation(&c);
    const uint64_t before_hash = purr_world_hash(&c.before), after_hash = purr_world_hash(&c.after);
    const uint32_t bytes = purr_local_pack(&c.local, NULL, 0);
    void *a = malloc(bytes), *b = malloc(bytes);
    PURR_REQUIRE(a && b);
    PURR_REQUIRE(purr_local_pack(&c.local, a, bytes) == bytes);
    presentation_correct(&c);
    PURR_REQUIRE(purr_local_pack(&c.local, b, bytes) == bytes);
    PURR_CHECK(memcmp(a, b, bytes) == 0); // Errors are transient presentation state.
    free(a); free(b);
    presentation_frame(&c, NULL, 1);
    PURR_CHECK(c.local.Observed.root.x == 10 && c.local.Observed.child.x == 2);
    PURR_CHECK(rotation_near(c.local.Observed.rotation, purr_euler_q(purr_f3(0, 0.8f, 0))));
    PURR_CHECK(c.local.Observed.scale.x == 3 && c.local.Observed.confirmed.x == 4);
    // A binding's property uses its presented local value and stored ancestors;
    // World queries retain the existing stored-state contract.
    PURR_CHECK(c.local.Observed.property.x == 10 && c.local.Observed.stored.x == 7);
    PURR_CHECK(c.local.purr_corrections_Transform.rows.count == 2);
    purr_local_age_views(&c.local, 0.075f, 0.075f);
    presentation_frame(&c, NULL, 1);
    PURR_CHECK(purr_abs_f(c.local.Observed.root.x - 7) < 0.00002f);
    PURR_CHECK(purr_abs_f(c.local.Observed.child.x - 1.5f) < 0.00002f);
    PURR_CHECK(rotation_near(c.local.Observed.rotation, purr_euler_q(purr_f3(0, 0.4f, 0))));
    PURR_CHECK(purr_world_hash(&c.before) == before_hash && purr_world_hash(&c.after) == after_hash);
    presentation_end(&c);
}

PURR_TEST(transform_tick_interpolation_and_zero_error_keep_scale_and_short_rotation)
{
    presentation_case c;
    presentation_start(&c);
    Transform root = purr_get_Transform(&c.before, c.before.Control.a);
    const purr_quaternion from = purr_euler_q(purr_f3(0, 3.0f, 0));
    const purr_quaternion to = purr_euler_q(purr_f3(0, -3.0f, 0));
    root.localRotation = from;
    PURR_REQUIRE(purr_set_Transform(&c.before, c.before.Control.a, root));
    root.localPosition.x = 14;
    root.localRotation = to;
    root.localScale = purr_f3(3, 3, 3);
    PURR_REQUIRE(purr_set_Transform(&c.after, c.after.Control.a, root));
    const purr_view_correction correction = {.before = &c.after, .before_previous = &c.before, .after = &c.after,
        .after_previous = &c.before, .alpha = 0.5f};
    purr_local_correct(&c.local, &correction);
    presentation_frame(&c, &c.before, 0.5f);
    PURR_CHECK(c.local.purr_corrections_Transform.rows.count == 0);
    PURR_CHECK(c.local.Observed.root.x == 12 && c.local.Observed.scale.x == 2);
    PURR_CHECK(rotation_near(c.local.Observed.rotation, purr_nlerp_q(from, to, 0.5f)));
    PURR_CHECK(c.local.Observed.confirmed.x == 14);
    presentation_end(&c);
}

PURR_TEST(transform_corrections_snap_reparent_reset_and_leave_local_placement_current)
{
    presentation_case c;
    presentation_start(&c);
    change_presentation(&c);
    presentation_correct(&c);
    presentation_frame(&c, NULL, 1);
    presentation_frame(&c, NULL, 1);
    PURR_CHECK(c.local.Observed.localRoot.x == 20);
    PURR_CHECK(c.local.purr_corrections_Transform.rows.count == 2);
    c.after.Control.action = 9; // Keep world placement, with an intentional Snap.
    purr_world_tick(&c.after);
    presentation_frame(&c, NULL, 1);
    PURR_CHECK(c.local.Observed.child.x == 7 && c.local.Observed.stored.x == 7);
    PURR_CHECK(c.local.Observed.root.x == 10 && c.local.purr_corrections_Transform.rows.count == 1);
    const purr_view_correction reset = {.reset = true};
    purr_local_correct(&c.local, &reset);
    presentation_frame(&c, NULL, 1);
    PURR_CHECK(c.local.Observed.root.x == 4 && c.local.purr_corrections_Transform.rows.count == 0);
    presentation_end(&c);
}

PURR_TEST(transform_rotation_scale_and_singular_reparent)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    Transform root = purr_get_Transform(&w, w.Control.a);
    root.localRotation = purr_euler_q(purr_f3(0, 1.5707963267948966f, 0));
    root.localScale = purr_f3(2, 2, 2);
    purr_set_Transform(&w, w.Control.a, root);
    purr_world_tick(&w);
    const purr_float4x4 before = w.Control.matrix;
    const purr_float4x4 expected = purr_mul_f4x4(purr_trs_f4x4(root.localPosition, root.localRotation, root.localScale),
                                               purr_translate_f4x4(purr_f3(5, 0, 0)));
    PURR_CHECK(matrix_near(before, expected));
    w.Control.action = 2;
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(matrix_near(w.Control.matrix, before));
    PURR_CHECK(purr_entity_is_null(w.Control.parentB));
    w.Control.action = 6;
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(matrix_near(w.Control.matrix, before));
    PURR_CHECK(purr_entity_equal(w.Control.parentB, w.Control.a));
    w.Control.action = 2;
    purr_world_tick(&w);
    root.localScale = purr_f3(0, 0, 0);
    purr_set_Transform(&w, w.Control.a, root);
    w.Control.action = 6;
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(purr_entity_is_null(w.Control.parentB));
    PURR_CHECK(matrix_near(w.Control.matrix, before));
    purr_world_free(&w);
}

PURR_TEST(transform_deferred_parenting_and_dead_handles)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    w.Control.action = 7;
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(purr_entity_equal(w.Control.parent, w.Control.a));
    PURR_CHECK(w.Control.matrix.c3.x == 13.0f);
    w.Control.action = 8;
    purr_world_tick(&w);
    PURR_CHECK(!purr_entity_alive(&w.entities, w.Control.a));
    PURR_CHECK(!purr_entity_alive(&w.entities, w.Control.b));
    PURR_CHECK(!purr_entity_alive(&w.entities, w.Control.c));
    purr_world_free(&w);
}

PURR_TEST(transform_parenting_and_local_component_placement)
{
    purr_world w = {0};
    purr_local local = {0};
    purr_views views = {0};
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    PURR_CHECK(w.Control.matrix.c3.x == 15.0f);
    PURR_CHECK(purr_entity_equal(w.Control.parent, w.Control.b));
    PURR_CHECK(purr_get_Transform(&w, w.Control.b).localScale.x == 1.0f);
    PURR_CHECK(purr_get_Transform(&w, w.Control.b).localRotation.value.w == 1.0f);
    purr_local_init(&local);
    const uint64_t hash = purr_world_hash(&w);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.LocalControl.matrix.c3.x == 24.0f);
    PURR_CHECK(local.LocalControl.value == 16);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.LocalControl.value == 18);
    local.LocalControl.later = true;
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    local.LocalControl.detach = true;
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(purr_entity_is_null(local.LocalControl.parent));
    PURR_CHECK(local.LocalControl.matrix.c3.x == 24.0f);
    PURR_CHECK(purr_world_hash(&w) == hash);
    PURR_CHECK(purr_get_Marker(&w, w.Control.a).value == 7);
    purr_world_free(&w);
    purr_local_free(&local);
}

PURR_TEST(transform_cycle_rejection_and_reparenting)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    w.Control.action = 1;
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(w.Control.matrix.c3.x == 15.0f);
    w.Control.action = 2;
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(w.Control.matrix.c3.x == 15.0f);
    PURR_CHECK(purr_get_Transform(&w, w.Control.b).localPosition.x == 12.0f);
    w.Control.action = 3;
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(w.Control.matrix.c3.x == 25.0f);
    w.Control.action = 5;
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(w.Control.matrix.c3.x == 25.0f);
    w.Control.action = 4;
    purr_world_tick(&w);
    PURR_CHECK(!purr_entity_alive(&w.entities, w.Control.a));
    PURR_CHECK(!purr_entity_alive(&w.entities, w.Control.b));
    PURR_CHECK(!purr_entity_alive(&w.entities, w.Control.c));
    purr_world_free(&w);
}

PURR_TEST(transform_hierarchy_snapshots_and_packed_worlds)
{
    purr_world w = {0}, snapshot = {0}, decoded = {0};
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    const uint64_t hash = purr_world_hash(&w);
    purr_world_copy(&snapshot, &w);
    const uint32_t bytes = purr_world_pack(&w, NULL, 0);
    void *packed = malloc(bytes);
    PURR_REQUIRE(packed != NULL);
    PURR_CHECK(purr_world_pack(&w, packed, bytes) == bytes);
    PURR_REQUIRE(purr_world_unpack(&decoded, packed, bytes));
    free(packed);
    PURR_CHECK(purr_world_hash(&decoded) == hash);
    w.Control.action = 4;
    purr_world_tick(&w);
    PURR_CHECK(purr_world_hash(&snapshot) == hash);
    purr_world_tick(&snapshot);
    purr_world_tick(&decoded);
    PURR_CHECK(snapshot.Control.matrix.c3.x == 15.0f);
    PURR_CHECK(decoded.Control.matrix.c3.x == 15.0f);
    PURR_CHECK(purr_world_hash(&decoded) == purr_world_hash(&snapshot));
    purr_world_free(&w);
    purr_world_free(&snapshot);
    purr_world_free(&decoded);
}
