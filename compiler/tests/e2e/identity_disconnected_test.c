// Why this machine left a match, as a class of C#'s keeps it in [Local] static fields (compiler/csharp/tests/
// identity-disconnected, whose lowered Purr this is): its handler of Disconnected sets them with no match there, by a
// method it calls too, and the frame's packet has them for plain C# to read until the end of the next match, while what
// the class has of the match is in no packet once it's over.

#include <string.h>

#include "game.h"
#include "purr/embed_game.h"
#include "purr/inspect.h"
#include "purr/layout.h"
#include "purr_test.h"

extern const purr_embed_game purr_game_embed;
extern const purr_layout purr_game_layout;

static purr_world world;
static purr_local local;
static purr_views views;
static purr_packet packet;

static void frame(const purr_world *w)
{
    purr_devices devices = {0};
    purr_views_begin(&views, &devices);
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    purr_game_embed.view(w, NULL, 1.0f, &local, 0, &packet);
}

// The packet's value of the singleton or local fields `kind` of `name`, or false where it has none
static bool read(const uint32_t kind, const char *name, void *out, const size_t size)
{
    uint32_t at = 0;
    purr_packet_part part;
    while (purr_packet_next(packet.bytes, packet.size, &at, &part)) {
        if (part.kind != kind || strcmp(purr_game_layout.types[part.type].name, name) != 0) continue;
        if (part.count != 1 || part.stride != size) return false;
        memcpy(out, part.values, size);
        return true;
    }
    return false;
}

// What a menu's script reads of the class, with no match (`score` negative) or in one
static bool shows(const DisconnectReason reason, const char *why, const int left, const bool joined, const int score)
{
    LobbyStatics of;
    LobbyStatics_local own;
    if (read(PURR_PACKET_SINGLETON, "LobbyStatics", &of, sizeof of) != (score >= 0) || (score >= 0 && of.score != score)) return false;
    if (!read(PURR_PACKET_SINGLETON_LOCAL, "LobbyStatics local", &own, sizeof own)) return false;
    uint32_t length = 0;
    const uint8_t *text = purr_packet_text_of(packet.bytes, packet.size, own.why.at, &length);
    return own.reason == reason && own.left == left && own.joined == joined && length == strlen(why)
        && (length == 0 || (text && memcmp(text, why, length) == 0));
}

PURR_TEST(identity_disconnected_reason_is_kept_and_read_with_no_match)
{
    purr_local_init(&local);
    frame(NULL);
    PURR_CHECK(shows(0, "", 0, false, -1)); // No match yet: as they start

    // In a match, with what the class has of it
    purr_world_init(&world, 1.0f / 50.0f);
    purr_local_connected(&local);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    frame(&world);
    PURR_CHECK(shows(0, "", 0, true, 7));

    // Kicked: the reason, the text by the methods it's handed to, and nothing of the match's
    purr_local_disconnected(&local, PURR_DISCONNECT_KICKED, "Be nice");
    for (int i = 0; i < 3; i++) {
        frame(NULL);
        PURR_CHECK(shows(DisconnectReason_Kicked, "Kicked: Be nice", 1, false, -1));
    }

    // The next match clears the text as it's joined, and leaves another reason. What was kept went with the match it was
    // kept in, as every [Local] field does, so `left` counts from there
    purr_world_free(&world);
    purr_world_init(&world, 1.0f / 50.0f);
    purr_local_connected(&local);
    frame(&world);
    PURR_CHECK(shows(DisconnectReason_Kicked, "", 1, true, 3));
    purr_local_disconnected(&local, PURR_DISCONNECT_ENDED, NULL);
    frame(NULL);
    PURR_CHECK(shows(DisconnectReason_Ended, "", 1, false, -1));

    // A match refused, that this machine was never in: the reason all the same, and no match went to take what was kept
    purr_local_disconnected(&local, PURR_DISCONNECT_DENIED, "The room is full");
    frame(NULL);
    PURR_CHECK(shows(DisconnectReason_Denied, "The room is full", 2, false, -1));

    purr_world_free(&world);
    purr_local_free(&local);
}
