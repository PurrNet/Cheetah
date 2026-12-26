#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "complete.h"
#include "purr_test.h"
// Box3D's own header, warned for nothing, as the bridge has it
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#include "../box3d/src/box3d/box3d.h"
#pragma clang diagnostic pop

void b3t_check(bool on, bool whenever);
void b3t_forget(void);

_Static_assert(sizeof(Box3D_Physics) == 480 && sizeof(Box3D_Collider) == 208 &&
    sizeof(Box3D_HullGeometry) == 3592 && sizeof(Box3D_ShapeRecord) == 48 && sizeof(Box3D_Part) == 72,
    "live collider, history and native bookkeeping ABIs must agree");

static const Observed_local *probe(purr_world *w, purr_local *local)
{
    const uint64_t hash = purr_world_hash(w);
    purr_views views = {0};
    purr_frame(w,NULL,1,NULL,NULL,1,local,&views);
    PURR_CHECK(purr_world_hash(w) == hash);
    return &local->Observed_local;
}
static void start(purr_world *w)
{
    b3t_check(true,true);
    purr_world_init(w,1.0f/60.0f);
    for (int i=0;i<4;i++) purr_world_tick(w);
    w->Request.time = (ViewTime){.tick=2,.alpha=1,.valid=true};
}
PURR_TEST(box3d_hulls_height_fields_filters_and_body_controls)
{
    purr_world w = {0}; purr_local local = {0}; start(&w);
    const Observed_local *o=probe(&w,&local);
    PURR_CHECK(o->hull && !o->hullGap && o->hullCast && o->hullOverlap);
    PURR_CHECK(o->terrain && !o->terrainGap && o->prism && o->masked && !o->rejected);
    PURR_CHECK(o->prepared && o->historicalHull && o->historicalTerrain && o->all && !o->box);
    PURR_CHECK(o->inside && o->historicalInside && o->mesh);
    PURR_CHECK(fabsf(o->currentFraction-o->historicalFraction)<0.0001f);
    const Box3D_Body body=purr_get_Box3D_Body(&w,w.Objects.controlled);
    PURR_CHECK(fabsf(body.position.y-3)<0.0001f && body.position.x>30 && body.velocity.x>0.9f);
    PURR_CHECK(purr_get_Box3D_BodySettings(&w,w.Objects.controlled).force.x==0);
    purr_world_free(&w); purr_local_free(&local);
}

PURR_TEST(box3d_live_lists_filters_parts_and_component_removal)
{
    purr_world w={0}, saved={0}; purr_local local={0}; start(&w);
    purr_world_copy(&saved,&w);
    Box3D_MeshCollider mesh=purr_get_Box3D_MeshCollider(&w,w.Objects.mesh);
    for(int i=0;i<4;i++) ((purr_float3 *)purr_list_at_mut(mesh.vertices,i,sizeof(purr_float3)))->y=1;
    Box3D_HeightFieldCollider terrain=purr_get_Box3D_HeightFieldCollider(&w,w.Objects.terrain);
    *(uint8_t *)purr_list_at_mut(terrain.holes,0,1)=0;
    Box3D_Part part=purr_get_Box3D_Part(&w,w.Objects.part);
    const int64_t old_shape=part.box;
    part.of=w.Objects.terrain;
    purr_set_Box3D_Part(&w,w.Objects.part,part);
    purr_world_tick(&w);
    const Observed_local *o=probe(&w,&local);
    PURR_CHECK(o->terrainGap && o->mesh && fabsf(o->meshFraction-0.5f)<0.0001f);
    PURR_CHECK(purr_get_Box3D_Part(&w,w.Objects.part).box!=old_shape);
    w.Request.removeSphere=w.Objects.sphere; w.Request.removeCapsule=w.Objects.capsule;
    w.Request.removeMesh=w.Objects.mesh; w.Request.removeHull=w.Objects.hull;
    w.Request.removeHeight=w.Objects.terrain; w.Request.removePart=w.Objects.part;
    w.Request.removeSettings=w.Objects.controlled; w.Request.removeFilter=w.Objects.filtered;
    purr_world_tick(&w); purr_world_tick(&w);
    o=probe(&w,&local);
    PURR_CHECK(!o->hull && !o->terrain && !o->terrainGap && !o->mesh && !o->masked);
    PURR_CHECK(o->historicalHull && o->historicalTerrain);
    for(int i=0;i<30;i++) purr_world_tick(&w);
    PURR_CHECK(purr_get_Box3D_Body(&w,w.Objects.controlled).position.y<2.5f);
    purr_world_copy(&w,&saved);
    o=probe(&w,&local); PURR_CHECK(o->hull && o->terrain && !o->terrainGap && o->masked);
    PURR_CHECK(fabsf(o->meshFraction-0.75f)<0.0001f);
    purr_world_free(&saved); purr_world_free(&w); purr_local_free(&local);
}

PURR_TEST(box3d_body_remove_and_readd_does_not_leave_an_orphan_native_body)
{
    purr_world w={0}; start(&w);
    const int count=purr_map_count(w.Box3D_Physics.owners);
    const int64_t old=purr_get_Box3D_Body(&w,w.Objects.controlled).id;
    const uint32_t slot=purr_entity_slot_index(&w.entities,w.Objects.controlled);
    const purr_entity_slot before=*purr_entity_slot_of(&w.entities,slot);
    w.Request.replaceBody=w.Objects.controlled;
    purr_world_tick(&w); // Deferred remove/add returns to the same archetype/row.
    PURR_CHECK(purr_get_Box3D_Body(&w,w.Objects.controlled).id==0);
    PURR_CHECK(memcmp(&before,purr_entity_slot_of(&w.entities,slot),sizeof before)==0);
    purr_world_tick(&w);
    const int64_t fresh=purr_get_Box3D_Body(&w,w.Objects.controlled).id;
    PURR_CHECK(fresh!=0 && fresh!=old);
    PURR_CHECK(purr_map_count(w.Box3D_Physics.owners)==count);
    for(int i=0;i<purr_list_count(w.Box3D_Physics.colliders);i++) {
        const Box3D_ShapeRecord *record=purr_list_at(w.Box3D_Physics.colliders,i,sizeof *record);
        PURR_CHECK(record->body!=old);
    }
    purr_world_free(&w);
}
PURR_TEST(box3d_static_surface_removal_allows_a_dynamic_body_in_the_same_step)
{
    purr_world w={0}; start(&w);
    const purr_entity entities[]={w.Objects.mesh,w.Objects.terrain};
    w.Request.removeMesh=w.Objects.mesh; w.Request.removeHeight=w.Objects.terrain;
    purr_world_tick(&w); // Apply the language's deferred component removals.
    for(int i=0;i<2;i++) {
        Box3D_Body body=purr_get_Box3D_Body(&w,entities[i]);
        body.type=Box3D_BodyType_Dynamic;
        purr_set_Box3D_Body(&w,entities[i],body);
    }
    purr_world_tick(&w);
    for(int i=0;i<2;i++) {
        const Box3D_Body body=purr_get_Box3D_Body(&w,entities[i]);
        PURR_CHECK(body.type==Box3D_BodyType_Dynamic);
    }
    purr_world_free(&w);
}

PURR_TEST(box3d_collision_masks_and_groups_affect_physics)
{
    purr_world w={0}; start(&w);
    for(int i=0;i<120;i++) purr_world_tick(&w);
    PURR_CHECK(fabsf(purr_get_Box3D_Body(&w,w.Objects.blocked).position.y-0.25f)<0.02f);
    PURR_CHECK(fabsf(purr_get_Box3D_Body(&w,w.Objects.grouped).position.y-0.25f)<0.02f);
    PURR_CHECK(purr_get_Box3D_Body(&w,w.Objects.passed).position.y<-10);
    PURR_CHECK(purr_get_Box3D_Body(&w,w.Objects.ungrouped).position.y<-10);
    purr_world_free(&w);
}

PURR_TEST(box3d_invalid_live_geometry_disables_and_can_be_repaired)
{
    for(int kind=0;kind<5;kind++) {
        purr_world w={0}; purr_local local={0}; start(&w);
        Box3D_HullCollider hull=purr_get_Box3D_HullCollider(&w,w.Objects.hull);
        if(kind==0) hull.scale.x=NAN;
        if(kind==1) hull.density=-1;
        if(kind==2) hull.offset.z=INFINITY;
        if(kind==3) hull.scale.y=0;
        if(kind==4) { purr_list_release(&hull.vertices,PURR_WHERE_Box3D_HullCollider); hull.vertices=(purr_list){0}; }
        purr_set_Box3D_HullCollider(&w,w.Objects.hull,hull);
        purr_world_tick(&w);
        PURR_CHECK(!probe(&w,&local)->hull);
        hull.scale=(purr_float3){1,1,1}; hull.offset=(purr_float3){0}; hull.density=1000;
        const purr_float3 points[]={{-1,0,-1},{1,0,-1},{0,0,1},{0,2,0}};
        const uint64_t mark=purr_scratch_mark();
        Box3D_HullCollider current=purr_get_Box3D_HullCollider(&w,w.Objects.hull);
        purr_list_release(&current.vertices,PURR_WHERE_Box3D_HullCollider);
        hull.vertices=purr_list_from(points,4,sizeof *points);
        purr_list_own(&hull.vertices,sizeof *points,PURR_WHERE_Box3D_HullCollider);
        purr_set_Box3D_HullCollider(&w,w.Objects.hull,hull);
        purr_scratch_reset(mark);
        purr_world_tick(&w);
        PURR_CHECK(probe(&w,&local)->hull);
        purr_world_free(&w); purr_local_free(&local);
    }
}
PURR_TEST(box3d_live_collider_edits_removal_and_retained_geometry)
{
    purr_world w={0}, saved={0}, decoded={0}; purr_local local={0}; start(&w);
    w.Request.capture=true;
    PURR_CHECK(probe(&w,&local)->savedHull);
    w.Request.capture=false;
    purr_world_copy(&saved,&w);
    Box3D_Box box=purr_get_Box3D_Box(&w,w.Objects.box);
    box.size.x=3;
    purr_set_Box3D_Box(&w,w.Objects.box,box);
    Box3D_HullCollider hull=purr_get_Box3D_HullCollider(&w,w.Objects.hull);
    hull.scale.y=0.5f;
    purr_set_Box3D_HullCollider(&w,w.Objects.hull,hull);
    purr_world_tick(&w);
    const Observed_local *o=probe(&w,&local);
    PURR_CHECK(o->box && o->hull && o->savedHull && o->historicalHull && o->historicalFraction<o->currentFraction);
    w.Request.removeBox=w.Objects.box;
    w.Request.removeBody=w.Objects.hull;
    purr_world_tick(&w); purr_world_tick(&w);
    o=probe(&w,&local);
    PURR_CHECK(!o->hull && !o->box && o->savedHull && o->historicalHull);
    const uint32_t size=purr_world_pack(&w,NULL,0);
    uint8_t *bytes=malloc(size); PURR_REQUIRE(bytes);
    PURR_REQUIRE(purr_world_pack(&w,bytes,size)==size);
    b3t_forget(); PURR_REQUIRE(purr_world_unpack(&decoded,bytes,size)); free(bytes);
    PURR_CHECK(purr_world_hash(&decoded)==purr_world_hash(&w));
    purr_world_tick(&decoded); purr_world_tick(&w);
    PURR_CHECK(purr_world_hash(&decoded)==purr_world_hash(&w));
    purr_world_copy(&w,&saved);
    PURR_CHECK(probe(&w,&local)->hull && !probe(&w,&local)->box);
    purr_world_free(&decoded); purr_world_free(&saved); purr_world_free(&w); purr_local_free(&local);
}
PURR_TEST(box3d_disabled_bodies_are_absent_from_live_and_detached_queries)
{
    purr_world w={0}; purr_local local={0}; start(&w);
    PURR_CHECK(probe(&w,&local)->controlled && probe(&w,&local)->historicalControlled);
    Box3D_BodySettings settings=purr_get_Box3D_BodySettings(&w,w.Objects.controlled);
    settings.enabled=false; purr_set_Box3D_BodySettings(&w,w.Objects.controlled,settings);
    purr_world_tick(&w);
    PURR_CHECK(!probe(&w,&local)->controlled && !probe(&w,&local)->historicalControlled);
    settings.enabled=true; purr_set_Box3D_BodySettings(&w,w.Objects.controlled,settings);
    purr_world_tick(&w);
    PURR_CHECK(probe(&w,&local)->controlled && probe(&w,&local)->historicalControlled);
    Box3D_Body body=purr_get_Box3D_Body(&w,w.Objects.controlled);
    body.rewind=true; purr_set_Box3D_Body(&w,w.Objects.controlled,body);
    purr_world_tick(&w); w.Request.time=(ViewTime){.tick=7,.alpha=1,.valid=true};
    settings.enabled=false; purr_set_Box3D_BodySettings(&w,w.Objects.controlled,settings);
    purr_world_tick(&w);
    PURR_CHECK(!probe(&w,&local)->controlled && probe(&w,&local)->historicalControlled);
    purr_world_free(&w); purr_local_free(&local);
}
PURR_TEST(box3d_height_compression_rejects_overflowing_ranges)
{
    purr_world w={0}; purr_local local={0}; start(&w);
    Box3D_HeightFieldCollider terrain=purr_get_Box3D_HeightFieldCollider(&w,w.Objects.terrain);
    terrain.minimumHeight=-3e38f; terrain.maximumHeight=3e38f; terrain.scale.y=1e-33f;
    purr_set_Box3D_HeightFieldCollider(&w,w.Objects.terrain,terrain);
    purr_world_tick(&w);
    PURR_CHECK(!probe(&w,&local)->terrain);
    terrain.minimumHeight=-1; terrain.maximumHeight=1; terrain.scale.y=1;
    purr_set_Box3D_HeightFieldCollider(&w,w.Objects.terrain,terrain);
    purr_world_tick(&w);
    PURR_CHECK(probe(&w,&local)->terrain);
    purr_world_free(&w); purr_local_free(&local);
}
PURR_TEST(box3d_complete_snapshot_replay)
{
    purr_world w={0}, saved={0}; start(&w); purr_world_copy(&saved,&w);
    uint64_t sequence=0;
    for (int i=0;i<100;i++) { purr_world_tick(&w); const uint64_t h=purr_world_hash(&w); sequence=purr_hash_more(sequence,&h,sizeof h); }
    PURR_CHECK(sequence==UINT64_C(0xf031e3e21a85e9a2));
    printf("  complete sequence: %016llx\n",(unsigned long long)sequence);
    for (int i=0;i<100;i++) purr_world_tick(&saved);
    PURR_CHECK(purr_world_hash(&saved)==purr_world_hash(&w));
    purr_world_free(&saved); purr_world_free(&w);
}

// A smooth hull of many points: a bowling pin turned on a lathe (ten rings of twelve and its tip) and a
// ball of 21 rings of 24. Box3D keeps 128 vertices, faces and edges at most, and a hull of 128
// vertices has hundreds of edges, so these were refused with only a log line. The cooker now keeps as
// many of the furthest points as fit (some 45), and the hull is close to the shape: the pin within 8% of
// its volume, the ball 86% of a sphere's (an icosahedron's 76%). A hull that fits at first is cooked as before.
PURR_TEST(box3d_smooth_hulls_are_cooked_within_the_limits)
{
    static const float pin[][2] = {{0, 1.016f}, {0.4f, 1.5f}, {1, 1.82f}, {2, 2.13f}, {3, 2.31f}, {4.5f, 2.383f}, {5.88f, 2.3f},
                                   {13.5f, 1.26f}, {14.3f, 1.06f}, {14.8f, 0.66f}};
    b3Vec3 points[600];
    int count = 0;
    for (int ring = 0; ring < 10; ring++) {
        for (int k = 0; k < 12; k++) {
            const float turn = (float)k * 6.2831853f / 12;
            points[count++] = (b3Vec3){cosf(turn) * pin[ring][1] * 0.0254f, pin[ring][0] * 0.0254f, sinf(turn) * pin[ring][1] * 0.0254f};
        }
    }
    points[count++] = (b3Vec3){0, 15 * 0.0254f, 0};
    b3HullData *lathe = b3CreateHull(points, count, B3_MAX_HULL_VERTICES);
    PURR_REQUIRE(lathe != NULL);
    printf("    a pin of %d points: %d vertices, %d faces, %d half edges, %.6f m3\n", count, lathe->vertexCount, lathe->faceCount,
           lathe->edgeCount, (double)lathe->volume);
    PURR_CHECK(lathe->vertexCount <= B3_MAX_HULL_VERTICES && lathe->faceCount <= B3_MAX_HULL_FACES && lathe->edgeCount <= 2 * B3_MAX_HULL_EDGES);
    // The twelve-sided hull of the whole outline, without the cooker's cap: 0.002619 cubic meters
    PURR_CHECK(fabsf(lathe->volume - 0.002619f) < 0.002619f * 0.08f);
    b3DestroyHull(lathe);

    count = 0;
    for (int ring = 0; ring <= 20; ring++) {
        const float tilt = (float)ring * 3.1415927f / 20;
        for (int k = 0; k < 24; k++) {
            const float turn = (float)k * 6.2831853f / 24;
            points[count++] = (b3Vec3){sinf(tilt) * cosf(turn), cosf(tilt), sinf(tilt) * sinf(turn)};
            if (ring == 0 || ring == 20) break;
        }
    }
    b3HullData *ball = b3CreateHull(points, count, B3_MAX_HULL_VERTICES);
    PURR_REQUIRE(ball != NULL);
    printf("    a ball of %d points: %d vertices, %d faces, %d half edges, %.4f of a sphere's volume\n", count, ball->vertexCount,
           ball->faceCount, ball->edgeCount, (double)(ball->volume / 4.18879f));
    PURR_CHECK(ball->vertexCount <= B3_MAX_HULL_VERTICES && ball->faceCount <= B3_MAX_HULL_FACES && ball->edgeCount <= 2 * B3_MAX_HULL_EDGES);
    PURR_CHECK(ball->volume > 4.18879f * 0.84f && ball->volume < 4.18879f);
    b3DestroyHull(ball);

    // Few enough points to fit: every one of them a vertex, as before
    const b3Vec3 tetrahedron[4] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    b3HullData *small = b3CreateHull(tetrahedron, 4, B3_MAX_HULL_VERTICES);
    PURR_REQUIRE(small != NULL);
    PURR_CHECK(small->vertexCount == 4 && small->faceCount == 4 && small->edgeCount == 12);
    b3DestroyHull(small);
}
