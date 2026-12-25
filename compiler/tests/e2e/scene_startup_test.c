#include "game.h"
#include "purr_test.h"
#include "shown_test.h"

PURR_TEST(scene_startup_authored_root_and_normal_lifecycle)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 30.0f);
    PURR_CHECK(w.Time.tickRate == 30);
    PURR_CHECK(purr_world_entity_count(&w) == 2);
    PURR_CHECK(w.Probe.order == 12 && w.Probe.ready == 1);
    const purr_entity root = w.Probe.root;
    PURR_CHECK(purr_get_Number(&w, root).value == 1);
    const purr_entity child = purr_get_Root(&w, root).child;
    PURR_CHECK(purr_get_Number(&w, child).value == 2);
    purr_devices devices = {0};
    purr_button_set(&devices.keyboard.space, true);
    const purr_input input = purr_input_sample(&devices, NULL);
    purr_world_set_server_input(&w, input);
    purr_world_tick(&w);
    PURR_CHECK(w.Probe.steps == 1 && w.Probe.input == 1);
    PURR_CHECK(purr_get_Number(&w, root).value == 2);
    PURR_CHECK(purr_get_Number(&w, child).value == 3);
    purr_world_free(&w);
}

PURR_TEST(scene_startup_unmarked_views_and_session_default)
{
    purr_world w = {0}, restarted = {0};
    purr_local local = {0};
    purr_views views = {0};
    purr_world_init(&w, 1.0f / 30.0f);
    purr_local_init(&local);
    local.FrameProbe.request = 1;
    shown_reset();
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.FrameProbe.frames == 1 && local.FrameProbe.entities == 2);
    PURR_CHECK(shown_of(SHOWN_CIRCLE) == 1);
    PURR_REQUIRE(shown_of(SHOWN_CAMERA) == 1 && shown_at(SHOWN_CAMERA, 4.0f));
    PURR_CHECK(shown_at(SHOWN_CAMERA, 4.0f)->a.y == 5.0f);
    purr_session_request request = {0};
    purr_start start = {0};
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_START && start.scene >= 0);
    purr_world_start(&restarted, 1.0f / 30.0f, &start);
    PURR_CHECK(purr_world_entity_count(&restarted) == 1);
    local.FrameProbe.request = 2;
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_START && start.scene == -1);
    purr_world_start(&restarted, 1.0f / 30.0f, &start);
    PURR_CHECK(purr_world_entity_count(&restarted) == 2);
    PURR_CHECK(restarted.Probe.order == 12 && restarted.Probe.ready == 1);
    purr_local_free(&local);
    purr_world_free(&restarted);
    purr_world_free(&w);
}

PURR_TEST(scene_startup_empty_scene_fallback_reloads_authored_tree)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 30.0f);
    const purr_entity old = w.Probe.root;
    w.Probe.unload = true;
    purr_world_tick(&w);
    PURR_CHECK(!purr_entity_alive(&w.entities, old));
    PURR_CHECK(purr_world_entity_count(&w) == 2);
    PURR_CHECK(w.Probe.ready == 2 && w.Probe.order == 1212);
    PURR_CHECK(!purr_world_ended(&w));
    purr_world_free(&w);
}
