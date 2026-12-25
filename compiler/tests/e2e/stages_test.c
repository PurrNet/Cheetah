#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

PURR_TEST(stages_systems_follow_phases_offsets_and_declaration_dependencies)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Scheduling_Trace.systems == 123456789);
    purr_world_free(&world);
}

PURR_TEST(stages_handlers_are_ordered_separately_for_each_event)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Scheduling_Trace.handlers == 12345);
    PURR_CHECK(world.Scheduling_Trace.otherHandlers == 1);
    purr_world_free(&world);
}

PURR_TEST(stages_after_a_view_phase_follows_every_entity_and_offset)
{
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Scheduling_FrameTrace.order == 12234);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Scheduling_FrameTrace.order == 12234);
    purr_local_free(&local);
    purr_world_free(&world);
}
