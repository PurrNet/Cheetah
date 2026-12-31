// What Unity's bodies do as code moves what they're under by its Transform (6000.0, 2D and 3D alike), for each package's
// game (box2d/test/unity_carried.purr, box3d/test/unity_carried.purr): each goes along whatever kind it is, at the step after,
// keeps its speed, gets none by it and is awake. One under a body that only the physics moves stays where it is in the world.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "unity_carried.h"
#include "purr_test.h"

#if UNITY_GLUE_3D
typedef Box3D_Body BODY;
#define BODY_GET purr_get_Box3D_Body
#define NAME(what) box3d_in_unity_##what
#define TURNED(b) (2.0f * atan2f((b).rotation.value.z, (b).rotation.value.w))
#define SPIN(b) ((b).angularVelocity.z)
#else
typedef Box2D_Body BODY;
#define BODY_GET purr_get_Box2D_Body
#define NAME(what) box2d_in_unity_##what
#define TURNED(b) ((b).angle)
#define SPIN(b) ((b).spin)
#endif
#define NAMED_TEST(name) PURR_TEST(name)

static purr_world world;

NAMED_TEST(NAME(a_body_goes_with_the_object_its_under))
{
    static const char *const ways[] = {"placed", "turned", "sized", "moved from above", "put under another", "put under another where it is", "sped", "moved as code places the child",
                                       "moved, the child's since a while", "given the child"};
    static const char *const kinds[] = {"awake", "kinematic", "static", "off", "asleep", "joined", "moving", "deep", "under a body"};
    enum { ACTS_AT = 60, SEEN_AT = ACTS_AT + 1 };
    purr_world_init(&world, 1.0f / 60.0f);
    for (int tick = 0; tick < ACTS_AT; tick++) purr_world_tick(&world);
    const purr_list all = world.Families.all;
    PURR_REQUIRE(purr_list_count(all) > 150);
    for (int i = 0; i < purr_list_count(all); i++) {
        const Family *f = purr_list_at(all, i, sizeof *f);
        const BODY child = BODY_GET(&world, f->child);
        if (f->kind == Kind_Asleep) PURR_CHECK(child.asleep);
    }
    int wrong = 0;
    for (int tick = ACTS_AT; tick <= SEEN_AT; tick++) {
        purr_world_tick(&world);
        for (int i = 0; i < purr_list_count(world.Families.all); i++) {
            const Family *f = purr_list_at(world.Families.all, i, sizeof *f);
            const BODY child = BODY_GET(&world, f->child);
            const Transform own = purr_get_Transform(&world, f->child);
            // A parent that code gives holds from the end of its tick, and what's under it goes at the step after
            if (tick == ACTS_AT && (f->way == Way_Under || f->way == Way_Put)) continue;
            float x = f->from.x + 3, y = f->from.y, turn = 0;
            const float gone = f->kind == Kind_Moving ? (float)(tick + 1) / 60.0f : 0; // What its own speed took it
            if (f->way == Way_Place || f->way == Way_Given) x += 10;
            if (f->way == Way_Turn) x = f->from.x, y = f->from.y + 3, turn = 1.5707964f;
            if (f->way == Way_Scale) x += 3;
            if (f->way == Way_Above) y += 7;
            if (f->way == Way_Under) y += 50;
            if (f->way == Way_Own) y += 9;
            if (f->way == Way_Put) y += -50.0f * (float)f->kind - 50.0f - (f->body ? 25.0f : 0);
            float wide = 0; // How far off its own speed has it by then
            if (f->kind == Kind_Moving) {
                wide = 2.1f; // (it was up to a meter along as it was turned or sized)
                turn += 1.5f * gone;
            }
            // A hinge's body is pulled along by the one it's joined to, as in Unity
            if (f->kind == Kind_Joined && (f->way == Way_Speed || f->way == Way_Own || f->way == Way_Scale || f->way == Way_Put || f->way == Way_Given)) continue;
            // One the physics keeps in place whatever code says of its body
            if ((f->kind == Kind_Off || f->kind == Kind_Static || f->kind == Kind_Kinematic) && f->way == Way_Speed) continue;
            if (f->kind == Kind_Static && f->way == Way_Own) continue;
            const float off = hypotf(child.position.x - x, child.position.y - y), turned = remainderf(TURNED(child) - turn, 6.2831853f);
            const bool where = off <= 2e-3f + wide && fabsf(turned) < 2e-2f;
            const bool sped = f->kind == Kind_Moving ? fabsf(child.velocity.y - 1) < 1e-3f && fabsf(SPIN(child) - 1.5f) < 1e-3f : hypotf(child.velocity.x, child.velocity.y) < 1e-3f;
            const bool seen = tick < SEEN_AT || f->met || f->kind == Kind_Off;
            const bool woken = f->kind != Kind_Asleep || !child.asleep || f->way == Way_Speed || f->way == Way_UnderStays;
            if (where && sped && seen && woken) continue;
            if (wrong++ < 40) {
                printf("    %s%s, %s, tick %d: at %g %g turned %g, wanted %g %g turned %g; speed %g %g, %s, %s; its Transform's %g %g\n", kinds[f->kind],
                       f->body ? " under a body" : "", ways[f->way], tick, (double)child.position.x, (double)child.position.y, (double)TURNED(child), (double)x, (double)y,
                       (double)turn, (double)child.velocity.x, (double)child.velocity.y, f->met ? "met" : "not met", child.asleep ? "asleep" : "awake",
                       (double)own.localPosition.x, (double)own.localPosition.y);
            }
        }
    }
    printf("    %d families, %d of them not as Unity's\n", purr_list_count(world.Families.all), wrong);
    PURR_CHECK(wrong == 0);
    purr_world_free(&world);
}

NAMED_TEST(NAME(a_body_doesnt_creep_on_what_carries_it))
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int tick = 0; tick < 2000; tick++) purr_world_tick(&world);
    int rides = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Rides(&world, e)) continue;
        const float off = purr_get_Rides(&world, e).furthest;
        printf("    one went %g on it in 2000 ticks\n", (double)off);
        PURR_CHECK(off <= 1e-4f);
        rides++;
    }
    PURR_CHECK(rides == 3);
    purr_world_free(&world);
}
