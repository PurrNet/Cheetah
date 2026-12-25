#include "game.h"
#include "purr_test.h"

static purr_local local;
static purr_views views;

static void frame(void)
{
    purr_frame(NULL, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views); // No match
}

PURR_TEST(scenes_switch_local_menu_stays_gone_in_a_match)
{
    purr_local_init(&local);
    PURR_CHECK(local.Frames.mains == 1);
    PURR_CHECK(purr_local_entity_count(&local) == 2); // Main and its button

    // A function's switch: the menu goes, with its button, and the lobby loads
    frame();
    PURR_CHECK(local.Frames.lobbies == 1 && local.Frames.seats == 4);
    PURR_CHECK(local.Frames.mains == 1);
    PURR_CHECK(purr_local_entity_count(&local) == 3); // The lobby and its two buttons
    frame();
    PURR_CHECK(purr_local_entity_count(&local) == 3);

    // In a match, the last local scene unloads and nothing comes back
    local.Session.state = PURR_SESSION_CONNECTED;
    frame();
    PURR_CHECK(purr_local_entity_count(&local) == 0);
    frame();
    PURR_CHECK(purr_local_entity_count(&local) == 0 && local.Frames.mains == 1);
    local.Session.state = PURR_SESSION_CONNECTING;
    frame();
    PURR_CHECK(purr_local_entity_count(&local) == 0 && local.Frames.mains == 1);

    // Offline, but with a match asked for: still gone
    local.Session.state = PURR_SESSION_OFFLINE;
    local.purr_request.kind = PURR_REQUEST_START;
    frame();
    PURR_CHECK(purr_local_entity_count(&local) == 0 && local.Frames.mains == 1);

    // Offline with nothing asked: the startup scene loads again
    local.purr_request = (purr_session_request){0};
    frame();
    PURR_CHECK(local.Frames.mains == 2);
    PURR_CHECK(purr_local_entity_count(&local) == 2);
}
