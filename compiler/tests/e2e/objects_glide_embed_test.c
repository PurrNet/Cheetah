// objects_glide.purr built for another program (EMBED): what a frame's packet has of the objects a field holds is between the
// last two ticks, and in a list as the last tick left it, as the views of the same frame have it
#include "game.h"
#include "purr/embed_game.h"
#include "purr/layout.h"
#include "purr_test.h"

#include <string.h>

extern const purr_embed_game purr_game_embed;
extern const purr_layout purr_game_layout;

static purr_world was, now;
static purr_local local;
static purr_views views;
static purr_packet packet;

// A component as that program has it: a class's object is its value, a shared struct's its number
typedef struct plain_other { uint32_t part; } plain_other;
typedef struct plain_rider { uint32_t part, fixed, maybe, some, mounted; float angle, heat, charge; int32_t snaps; } plain_rider;

// The first `name` the packet has, into `out`
static void shown(const char *name, void *out, const uint32_t size)
{
    uint32_t type = 0, entities;
    while (type < purr_game_layout.type_count && strcmp(purr_game_layout.types[type].name, name) != 0) type++;
    memcpy(&entities, packet.bytes + 36, sizeof entities);
    for (uint32_t at = 48u + entities * 32u; (at = (at + 7u) & ~7u) + 24u <= packet.size;) {
        uint32_t head[6];
        memcpy(head, packet.bytes + at, sizeof head);
        if (head[0] == PURR_PACKET_COMPONENT && head[1] == type && head[2] && head[3] == size) {
            memcpy(out, packet.bytes + at + 24 + ((head[2] * 4u + 7u) & ~7u), size);
            return;
        }
        at += 24u + head[4];
    }
    PURR_CHECK(false);
}

PURR_TEST(objects_glide_in_the_packet_of_a_frame)
{
    purr_world_init(&now, 1.0f / 30.0f);
    purr_local_init(&local);
    purr_world_tick(&now);
    for (int tick = 2; tick < 7; tick++) {
        purr_world_copy(&was, &now);
        purr_world_tick(&now);
        purr_frame(&now, &was, 0.25f, &now, &was, 0.5f, &local, &views);
        purr_game_embed.view(&now, &was, 0.25f, &local, 0u, &packet);
        PURR_CHECK(!purr_gliding_stores[0]);
        plain_rider rider = {0};
        plain_other other = {0};
        shown("Rider", &rider, sizeof rider);
        shown("Other", &other, sizeof other);
        PURR_CHECK(rider.heat == local.Seen.heart && rider.heat == (tick == 6 ? 48.0f : 8.0f * (float)tick - 6.0f)); // (It jumps at 6)
        PURR_CHECK(rider.charge == 8.0f * (float)tick && rider.angle == local.Seen.angle);
        PURR_CHECK(other.part == 1u && rider.mounted == 1u && rider.part == (tick < 3 ? 1u : tick < 4 ? 2u : 4u));
    }
    purr_packet_free(&packet);
    purr_local_free(&local);
    purr_world_free(&was);
    purr_world_free(&now);
}
