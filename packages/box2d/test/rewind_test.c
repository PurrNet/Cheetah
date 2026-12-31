#include <math.h>
#include <stdio.h>
#include "purr/time.h"
#include <stdlib.h>
#include <string.h>
#include "rewind.h"
#include "purr_test.h"

int64_t rewind_clock(void) { return (int64_t)purr_time_now_ns(); }

void b2t_forget(void); // bridge.c

static purr_entity tagged(purr_world *w, bool (*has)(const purr_world *, purr_entity))
{
    for (uint32_t i = 1; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (has(w, e)) return e;
    }
    return (purr_entity){0};
}
static bool near(const float a, const float b) { return fabsf(a - b) < 0.0001f; }
static bool same(const purr_entity a, const purr_entity b) { return purr_entity_equal(a, b); }
static const Observed_local *probe(purr_world *w, purr_local *local, const ViewTime time)
{
    w->Request.time = time;
    const uint64_t before = purr_world_hash(w);
    purr_views views = {0};
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, local, &views);
    PURR_CHECK(purr_world_hash(w) == before);
    return &local->Observed_local;
}
PURR_TEST(box2d_rewind_is_readonly_and_keeps_current_walls)
{
    purr_world w = {0}, saved = {0}, unpacked = {0};
    purr_local local = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    const purr_entity target = tagged(&w, purr_has_Target), wall = tagged(&w, purr_has_Wall);
    w.Request.sensor = tagged(&w, purr_has_Sensor);
    for (int i = 0; i < 10; i++) purr_world_tick(&w);
    const Box2D_Body ignored = purr_get_Box2D_Body(&w, target);
    w.Request.ignore = ignored.id;
    const ViewTime time = {.tick = 2, .alpha = 0.5f, .valid = true};
    const Observed_local *o = probe(&w, &local, time);
    PURR_CHECK(o->prepared && o->ray && !o->ignored && same(o->hit, target));
    PURR_CHECK(near(o->fraction, (4.05f - 0.5f - 3.0f) / 3.0f));
    PURR_CHECK(o->wall && same(o->wallHit, wall) && near(o->wallFraction, 1.875f / 6.0f));
    PURR_CHECK(o->roundRay && o->roundInsideRay == true);
    PURR_CHECK(o->partRay && same(o->partHit, tagged(&w, purr_has_Cap)));
    PURR_CHECK(o->boxCast && o->roundCast && o->boxOverlap && o->roundOverlap && o->inside && o->insideCount == 1);
    // Rewind the player while the wall moves in the current world.
    Box2D_Body body = purr_get_Box2D_Body(&w, wall);
    body.position.x = 2.5f;
    purr_set_Box2D_Body(&w, wall, body);
    purr_world_tick(&w);
    o = probe(&w, &local, time);
    PURR_CHECK(o->wall && near(o->wallFraction, 2.375f / 6.0f));
    purr_world_copy(&saved, &w);
    const uint32_t size = purr_world_pack(&w, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_world_pack(&w, bytes, size);
    PURR_CHECK(purr_world_unpack(&unpacked, bytes, size));
    free(bytes);
    o = probe(&unpacked, &local, time);
    PURR_CHECK(o->prepared && near(o->fraction, (4.05f - 0.5f - 3.0f) / 3.0f));
    // Invalid, unavailable, future, stale and malformed times never fall back.
    const ViewTime rejected[] = {{0}, {.tick=0, .alpha=1, .valid=true}, {.tick=50, .alpha=1, .valid=true},
        {.tick=2, .alpha=-0.1f, .valid=true}, {.tick=2, .alpha=NAN, .valid=true}};
    for (size_t i=0; i<sizeof rejected / sizeof rejected[0]; i++) {
        o=probe(&w, &local, rejected[i]); PURR_CHECK(!o->prepared && !o->ray && !o->wall && !o->inside);
    }
    for (int i=0; i<20; i++) purr_world_tick(&w);
    o=probe(&w, &local, time); PURR_CHECK(!o->prepared && !o->ray);
    purr_world_copy(&w, &saved);
    o=probe(&w, &local, time); PURR_CHECK(o->prepared && o->ray);
    purr_world_free(&unpacked); purr_world_free(&saved); purr_world_free(&w); purr_local_free(&local);
}

// A program that has the match and stepped nothing of it yet: its first question is a view's, of a time gone by
PURR_TEST(box2d_rewind_is_asked_before_any_tick)
{
    purr_world w = {0};
    purr_local local = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    w.Request.sensor = tagged(&w, purr_has_Sensor);
    for (int i = 0; i < 10; i++) purr_world_tick(&w);
    const ViewTime time = {.tick = 2, .alpha = 0.5f, .valid = true};
    const Observed_local said = *probe(&w, &local, time);
    PURR_CHECK(said.prepared && said.ray && said.wall);
    for (int again = 0; again < 2; again++) {
        if (again) purr_local_init(&local);
        b2t_forget();
        const Observed_local *o = probe(&w, &local, time);
        PURR_CHECK(o->prepared && o->ray && same(o->hit, said.hit) && near(o->fraction, said.fraction));
        PURR_CHECK(o->wall && same(o->wallHit, said.wallHit) && near(o->wallFraction, said.wallFraction));
        PURR_CHECK(o->inside == said.inside && o->insideCount == said.insideCount);
    }
    purr_world_free(&w); purr_local_free(&local);
}

PURR_TEST(box2d_rewind_respects_snaps_opt_out_and_despawns)
{
    purr_world w = {0};
    purr_local local = {0};
    purr_world_init(&w, 1.0f/60.0f);
    const purr_entity target = tagged(&w, purr_has_Target);
    w.Request.sensor = tagged(&w, purr_has_Sensor);
    for (int i=0; i<4; i++) purr_world_tick(&w);
    const ViewTime old = {.tick=2, .alpha=0.5f, .valid=true};
    w.Request.jump = true;
    purr_world_tick(&w);
    w.Request.jump = false;
    const Observed_local *o = probe(&w, &local, (ViewTime){.tick=5, .alpha=0.5f, .valid=true});
    PURR_CHECK(o->prepared && o->ray && near(o->fraction, (5.0f+2.0f/60.0f-0.5f-3.0f)/3.0f));
    w.Request.optOut = true;
    purr_world_tick(&w);
    o = probe(&w, &local, old);
    PURR_CHECK(o->prepared && o->ray && near(o->fraction, (5.0f+4.0f/60.0f-0.5f-3.0f)/3.0f));
    // Restore opt-in through the component, then remove it. Historical handles remain intact.
    w.Request.optOut = false;
    Box2D_Body body = purr_get_Box2D_Body(&w, target);
    body.rewind = true; purr_set_Box2D_Body(&w, target, body);
    purr_world_tick(&w);
    w.Request.remove = true;
    purr_world_tick(&w);
    o = probe(&w, &local, (ViewTime){.tick = w.Time.tick, .alpha = 1, .valid = true});
    PURR_CHECK(o->prepared && !o->ray && o->savedHit);
    purr_world_tick(&w);
    o = probe(&w, &local, old);
    PURR_CHECK(!purr_has_Target(&w, target) && o->prepared && o->ray && same(o->hit, target));
    purr_world_free(&w); purr_local_free(&local);
}

PURR_TEST(box2d_rewind_batches_reuse_the_spatial_index)
{
    purr_world w = {0};
    purr_local local = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    w.Request.populate = true;
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    w.Request.bench = 1000;
    const Observed_local *o = probe(&w, &local, (ViewTime){.tick = 3, .alpha = 0.5f, .valid = true});
    PURR_CHECK(o->prepared && o->historicalHits == 1000 && o->currentHits == 1000);
    printf("  1024 colliders, 1000 queries: prepare %.3f ms, historical %.3f ms, current %.3f ms\n",
        (double)o->prepareNs / 1e6, (double)o->historicalNs / 1e6, (double)o->currentNs / 1e6);
    purr_world_free(&w); purr_local_free(&local);
}

Box2D_Collider b2t_blend_collider(const Box2D_Collider *before, const Box2D_Collider *current, float alpha);
PURR_TEST(box2d_rewind_rotation_uses_the_view_short_arc)
{
    Box2D_Collider before = {.count = 1, .angle = 0.3f}, now = {.count = 1, .angle = 0.5f};
    Box2D_Collider between = b2t_blend_collider(&before, &now, 0.25f);
    PURR_CHECK(between.angle == before.angle + (now.angle - before.angle) * 0.25f);
    before.angle = PURR_PI_F - 0.1f;
    now.angle = -PURR_PI_F + 0.1f;
    between = b2t_blend_collider(&before, &now, 0.5f);
    PURR_CHECK(near(between.angle, PURR_PI_F));
}
