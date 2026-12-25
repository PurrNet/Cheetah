#include <math.h>
#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "queries.h"
#include "purr_test.h"
#ifdef QUERY_ALL_JOBS
#include "purr/platform.h"
#endif

#ifdef QUERY_ALL_3D
typedef Box3D_Body QueryBody;
typedef Box3D_RayHit QueryHit;
#define QUERY_KINDS 4
#define forget_queries b3t_forget
#else
typedef Box2D_Body QueryBody;
typedef Box2D_RayHit QueryHit;
#define QUERY_KINDS 3
#define forget_queries b2t_forget
#endif
extern void forget_queries(void);

static bool same_entity(const purr_entity a, const purr_entity b)
{
    return purr_entity_equal(a, b);
}

static purr_entity marked(const purr_world *w, const int kind)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Marker(w, e) && purr_get_Marker(w, e).kind == kind) return e;
    }
    return (purr_entity){0};
}

static QueryBody body_of(const purr_world *w, const purr_entity e)
{
#ifdef QUERY_ALL_3D
    return purr_get_Box3D_Body(w, e);
#else
    return purr_get_Box2D_Body(w, e);
#endif
}

static void current_time(purr_world *w, purr_local *local)
{
    local->Controls.time = (ViewTime){.tick = w->Time.tick, .alpha = 1.0f, .valid = true};
}

static void start(purr_world *w, purr_local *local)
{
    purr_world_init(w, 1.0f / 60.0f);
    purr_local_init(local);
    for (int i = 0; i < 6; i++) purr_world_tick(w);
    PURR_CHECK(w->Captured.done && purr_list_count(w->Captured.hits) == 7);
    current_time(w, local);
}

static const Observed *probe(purr_world *w, purr_local *local, const int which)
{
    local->Controls.which = which;
    const uint64_t hash = purr_world_hash(w);
    purr_views views = {0};
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, local, &views);
    PURR_CHECK(purr_world_hash(w) == hash);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_text_use(NULL, &local->heap);
    return &local->Observed;
}

static const QueryHit *hit_at(const purr_list hits, const int i)
{
    return purr_list_at(hits, i, sizeof(QueryHit));
}

static void ordered(const purr_list hits)
{
    float before = -1.0f;
    for (int i = 0; i < purr_list_count(hits); i++) {
        const QueryHit *hit = hit_at(hits, i);
        PURR_CHECK(isfinite(hit->fraction) && hit->fraction >= before && hit->fraction <= 1.0f);
        PURR_CHECK(isfinite(hit->point.x) && isfinite(hit->normal.x));
        before = hit->fraction;
    }
}

static void equivalent(const purr_list a, const purr_list b)
{
    PURR_REQUIRE(purr_list_count(a) == purr_list_count(b));
    for (int i = 0; i < purr_list_count(a); i++) {
        const QueryHit *x = hit_at(a, i), *y = hit_at(b, i);
        PURR_CHECK(same_entity(x->entity, y->entity) && same_entity(x->part, y->part));
        PURR_CHECK(fabsf(x->fraction - y->fraction) < 0.0001f);
        // An initial overlap has no unique surface contact. Existing casts
        // promise fraction zero and no normal, not a particular point.
        if (x->fraction > 0.0f) PURR_CHECK(fabsf(x->point.x - y->point.x) < 0.0001f);
    }
}

static int hits_on(const purr_list hits, const purr_entity e)
{
    int count = 0;
    for (int i = 0; i < purr_list_count(hits); i++) count += same_entity(hit_at(hits, i)->entity, e);
    return count;
}

static uint64_t digest_hits(uint64_t hash, const purr_list hits)
{
    for (int i = 0; i < purr_list_count(hits); i++) {
        const uint8_t *bytes = (const uint8_t *)hit_at(hits, i);
        for (size_t j = 0; j < sizeof(QueryHit); j++) hash = (hash ^ bytes[j]) * UINT64_C(1099511628211);
    }
    return hash;
}

PURR_TEST(all_queries_sort_filter_and_preserve_individual_colliders)
{
    purr_world w = {0};
    purr_local local = {0};
    start(&w, &local);
    const purr_entity compound = marked(&w, 60), part = marked(&w, 61), near = marked(&w, 20);
    local.Controls.ignore = body_of(&w, compound).id;
    uint64_t hash = UINT64_C(14695981039346656037);
    for (int which = 0; which < QUERY_KINDS; which++) {
        const Observed *o = probe(&w, &local, which);
        printf("    query %d: live %d, historical %d, sensors %d, ignored %d\n", which,
               purr_list_count(o->live), purr_list_count(o->historical), purr_list_count(o->sensors), purr_list_count(o->ignored));
        PURR_REQUIRE(o->prepared && o->liveAny && o->historicalAny);
        PURR_REQUIRE(purr_list_count(o->live) == 7 && purr_list_count(o->sensors) == 8);
        PURR_CHECK(purr_list_count(o->ignored) == 4 && purr_list_count(o->ignoredSensors) == 5);
        ordered(o->live); ordered(o->sensors); ordered(o->ignored);
        equivalent(o->live, o->historical);
        equivalent(o->sensors, o->historicalSensors);
        equivalent(o->ignored, o->historicalIgnored);
        PURR_CHECK(hits_on(o->live, compound) == 3 && hits_on(o->ignored, compound) == 0);
        PURR_CHECK(same_entity(hit_at(o->live, 0)->entity, near));
        // Two at one distance, in their entities' order: which of the two that is goes by their spawn sites' keys
        PURR_CHECK(same_entity(hit_at(o->live, 1)->entity, marked(&w, 41)));
        PURR_CHECK(same_entity(hit_at(o->live, 2)->entity, marked(&w, 40)));
        PURR_CHECK(hit_at(o->live, 1)->fraction == hit_at(o->live, 2)->fraction);
        bool saw_part = false;
        for (int i = 0; i < purr_list_count(o->live); i++) saw_part |= same_entity(hit_at(o->live, i)->part, part);
        PURR_CHECK(saw_part && o->closestAny && o->closest.fraction == hit_at(o->live, 0)->fraction);
        PURR_CHECK(same_entity(o->filtered.entity, compound)); // Filtering by the game's ordinary component.
        hash = digest_hits(hash, o->live);
        hash = digest_hits(hash, o->sensors);
        hash = digest_hits(hash, o->ignored);
    }
    printf("    all-hit output bits: %016llx\n", (unsigned long long)hash);
#ifdef QUERY_ALL_3D
    PURR_CHECK(hash == UINT64_C(0xe26e24cc5d0e68d3));
#else
    PURR_CHECK(hash == UINT64_C(0x43359490fa371fdf));
#endif
    local.Controls.ignore = body_of(&w, near).id;
    const Observed *o = probe(&w, &local, 0);
    PURR_CHECK(hits_on(o->ignored, near) == 0 && o->ignoredClosestAny);
    PURR_CHECK(same_entity(o->ignoredClosest.entity, hit_at(o->ignored, 0)->entity));
    purr_local_free(&local); purr_world_free(&w);
}

// A shape's mask is what meets it, which a query of a category asks of it; one of every category asks nothing of it, and
// finds a shape whose mask is empty (an Area of Godot's with no Collision Mask)
PURR_TEST(all_queries_of_every_category_find_a_shape_with_no_mask)
{
    purr_world w = {0};
    purr_local local = {0};
    start(&w, &local);
    w.Request.unmasked = true;
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    current_time(&w, &local);
    const Observed *o = probe(&w, &local, 0);
    printf("    of every category %d of 7, of its own or without its layer %d\n", o->everyCategory, o->ownCategory);
    PURR_CHECK(o->prepared && o->everyCategory == 7 && o->ownCategory == 0);
    purr_local_free(&local);
    purr_world_free(&w);
}

PURR_TEST(all_queries_grow_and_replace_results_without_changing_the_world)
{
    purr_world w = {0}, snapshot = {0}, restored = {0};
    purr_local local = {0};
    start(&w, &local);
    local.Controls.y = 5; local.Controls.to = 80;
    for (int which = 0; which < QUERY_KINDS; which++) {
        const Observed *o = probe(&w, &local, which);
        PURR_REQUIRE(purr_list_count(o->live) == 70);
        equivalent(o->live, o->historical); ordered(o->live);
        for (int i = 0; i < 70; i++) PURR_CHECK(same_entity(hit_at(o->live, i)->entity, marked(&w, 100 + i)));
    }
    purr_world_copy(&snapshot, &w);
    const uint32_t size = purr_world_pack(&w, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL && purr_world_pack(&w, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&restored, bytes, size));
    free(bytes);
    forget_queries();
    PURR_CHECK(purr_list_count(probe(&restored, &local, 0)->live) == 70);
    for (int i = 0; i < 3; i++) {
        purr_world_tick(&w); purr_world_tick(&snapshot); purr_world_tick(&restored);
        PURR_CHECK(purr_world_hash(&w) == purr_world_hash(&snapshot));
        PURR_CHECK(purr_world_hash(&w) == purr_world_hash(&restored));
    }
    local.Controls.y = 50;
    const Observed *o = probe(&w, &local, 0);
    PURR_CHECK(!o->liveAny && purr_list_count(o->live) == 0); // A previously nonempty destination is cleared.
    local.Controls.y = 5; local.Controls.time.valid = false;
    o = probe(&w, &local, 0);
    PURR_CHECK(!o->prepared && !o->historicalAny && purr_list_count(o->historical) == 0);
    current_time(&w, &local);
    const float invalid[] = {NAN, INFINITY, -INFINITY, -FLT_MAX};
    for (size_t invalid_index = 0; invalid_index < sizeof invalid / sizeof invalid[0]; invalid_index++) {
        local.Controls.from = invalid[invalid_index];
        local.Controls.to = FLT_MAX;
        for (int which = 0; which < QUERY_KINDS; which++) {
            o = probe(&w, &local, which);
            PURR_CHECK(!o->liveAny && !o->historicalAny && purr_list_count(o->live) == 0 && purr_list_count(o->historical) == 0);
        }
    }
    purr_local_free(&local); purr_world_free(&restored); purr_world_free(&snapshot); purr_world_free(&w);
}

PURR_TEST(all_queries_before_the_first_step_return_empty_lists)
{
    purr_world w = {0}; purr_local local = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    purr_local_init(&local);
    for (int which = 0; which < QUERY_KINDS; which++) {
        const Observed *o = probe(&w, &local, which);
        PURR_CHECK(!o->liveAny && !o->historicalAny && purr_list_count(o->live) == 0 && purr_list_count(o->historical) == 0);
    }
    purr_local_free(&local); purr_world_free(&w);
}

PURR_TEST(all_queries_rewind_movement_and_retain_detached_geometry)
{
    purr_world w = {0}; purr_local local = {0};
    start(&w, &local);
    const purr_entity moving = marked(&w, 20), part = marked(&w, 61);
    local.Controls.time = (ViewTime){.tick = 2, .alpha = 0.5f, .valid = true};
    const Observed *o = probe(&w, &local, 0);
    PURR_REQUIRE(o->prepared && purr_list_count(o->historical) == 7);
    PURR_CHECK(same_entity(hit_at(o->historical, 0)->entity, moving));
    PURR_CHECK(hit_at(o->historical, 0)->point.x < hit_at(o->live, 0)->point.x);
    local.Controls.keep = true;
    w.Request.drop = 61;
    purr_world_tick(&w); // Destroyed parts are absent before the native world removes their shapes.
    o = probe(&w, &local, 0);
    PURR_CHECK(purr_list_count(o->live) == 6 && purr_list_count(o->historical) == 7 && purr_list_count(o->savedHits) == 7);
    for (int i = 0; i < purr_list_count(o->live); i++) PURR_CHECK(!same_entity(hit_at(o->live, i)->part, part));
    w.Request.drop = 60;
    purr_world_tick(&w);
    o = probe(&w, &local, 0);
    PURR_CHECK(purr_list_count(o->live) == 4 && purr_list_count(o->historical) == 7 && purr_list_count(o->savedHits) == 7);
    purr_local_free(&local); purr_world_free(&w);
}

PURR_TEST(all_queries_ignore_body_generations_and_preserve_saved_results)
{
    purr_world w = {0}; purr_local local = {0}, restored_local = {0};
    start(&w, &local);
    const purr_entity old = marked(&w, 60);
    const int64_t old_body = body_of(&w, old).id;
    const Observed *o = probe(&w, &local, 0);
    PURR_REQUIRE(purr_list_count(o->live) == 7);
    local.Controls.keep = true;
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL && purr_local_pack(&local, bytes, size) == size);
    PURR_REQUIRE(purr_local_unpack(&restored_local, bytes, size));
    free(bytes);
    w.Request.drop = 60;
    purr_world_tick(&w);
    w.Request.drop = 0;
    w.Request.spawn = true;
    purr_world_tick(&w);
    purr_world_tick(&w);
    current_time(&w, &restored_local);
    restored_local.Controls.ignore = old_body;
    o = probe(&w, &restored_local, 0);
    const purr_entity fresh = marked(&w, 62);
    const int64_t fresh_body = body_of(&w, fresh).id;
    PURR_REQUIRE(fresh_body != 0 && fresh_body != old_body);
    PURR_CHECK((uint32_t)fresh_body == (uint32_t)old_body); // Same slot, a new generation.
    PURR_CHECK(!purr_entity_alive(&w.entities, old));
    PURR_CHECK(purr_list_count(o->live) == 5 && purr_list_count(o->ignored) == 5);
    PURR_CHECK(hits_on(o->ignored, fresh) == 1);
    PURR_CHECK(purr_list_count(o->savedHits) == 7 && hits_on(o->savedHits, old) == 3);
    restored_local.Controls.ignore = fresh_body;
    o = probe(&w, &restored_local, 0);
    PURR_CHECK(purr_list_count(o->ignored) == 4 && hits_on(o->ignored, fresh) == 0);
    purr_local_free(&restored_local); purr_local_free(&local); purr_world_free(&w);
}

PURR_TEST(all_shape_queries_keep_initial_overlap_and_can_ignore_it)
{
    purr_world w = {0}; purr_local local = {0};
    start(&w, &local);
    local.Controls.from = body_of(&w, marked(&w, 20)).position.x;
    local.Controls.ignore = body_of(&w, marked(&w, 20)).id;
    for (int which = 1; which < QUERY_KINDS; which++) {
        const Observed *o = probe(&w, &local, which);
        PURR_REQUIRE(purr_list_count(o->live) > 0 && purr_list_count(o->ignored) > 0);
        PURR_CHECK(hit_at(o->live, 0)->fraction == 0.0f && hit_at(o->live, 0)->normal.x == 0.0f);
        PURR_CHECK(hit_at(o->ignored, 0)->fraction > 0.0f);
        equivalent(o->live, o->historical);
    }
    purr_local_free(&local); purr_world_free(&w);
}

#ifdef QUERY_ALL_3D
PURR_TEST(all_mesh_queries_keep_one_hit_for_the_whole_mesh)
{
    purr_world w = {0}; purr_local local = {0};
    start(&w, &local);
    local.Controls.y = 10;
    for (int which = 0; which < QUERY_KINDS; which++) {
        const Observed *o = probe(&w, &local, which);
        PURR_REQUIRE(purr_list_count(o->live) == 1 && purr_list_count(o->historical) == 1);
        PURR_CHECK(same_entity(hit_at(o->live, 0)->entity, marked(&w, 90)));
        PURR_CHECK(hit_at(o->live, 0)->point.x < 4.0f);
        equivalent(o->live, o->historical);
    }
    purr_local_free(&local); purr_world_free(&w);
}
#endif

#ifdef QUERY_ALL_JOBS
PURR_TEST(all_queries_match_when_system_rows_run_on_workers)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) return;
    purr_world serial = {0}, parallel = {0};
    purr_world_init(&serial, 1.0f / 60.0f);
    purr_world_copy(&parallel, &serial);
    for (int tick = 0; tick < 6; tick++) {
        purr_world_tick(&serial);
        forget_queries();
        purr_world_tick_on(&parallel, jobs);
        PURR_REQUIRE(purr_world_hash(&serial) == purr_world_hash(&parallel));
    }
    PURR_CHECK(purr_get_Checked(&parallel, marked(&parallel, 20)).count == 70);
    purr_world_free(&parallel); purr_world_free(&serial);
}
#endif
