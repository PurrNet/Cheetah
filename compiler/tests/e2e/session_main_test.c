#include <string.h>

#include "game.h"
#include "purr/session.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

static void frame(void)
{
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

PURR_TEST(session_start_with_no_scene_is_main_and_the_title_is_the_settings)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_world_tick(&world);
    PURR_CHECK(world.Tally.titleLength == 12);

    purr_session_request request = {0};
    purr_start start = {0};
    frame();
    const purr_str title = purr_text_read(&local.heap, local.Menu.title);
    PURR_CHECK(title.bytes == 12 && memcmp(title.ptr, "Session Main", 12) == 0);
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_START && start.value.Main.size == 30);

    frame();
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_START && start.value.Main.size == 40);
    PURR_CHECK(!purr_local_take_request(&local, &request, &start));

    // From functions: a function a function calls, a struct's method, the clipboard, and a local handler's
    frame();
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_OPEN && request.port == 7001 && local.Menu.hosted == 1);
    frame();
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_JOIN && strcmp(request.text, "K7QF2M") == 0);
    frame();
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_COPY && strcmp(request.text, "K7QF2M") == 0);
    purr_local_disconnected(&local, PURR_DISCONNECT_ENDED, "");
    frame();
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_START && start.value.Main.size == 30);
    PURR_CHECK(!purr_local_take_request(&local, &request, &start));

    purr_local_free(&local);
    purr_world_free(&world);
}
