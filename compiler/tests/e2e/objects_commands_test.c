// What a player's command has of objects (objects_commands.purr): their values as it's sent, objects of the match's own once
// it's there, and nothing of a hidden player's for the others. And the object a Main that loads again starts with.
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

enum { SEES = 1 };

static purr_world world, other;
static purr_local local;
static purr_views views;

static purr_player_id player(const int p) { return purr_player_from_index(p); }

static Open open_of(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Open(w, e)) return purr_get_Open(w, e);
    }
    PURR_CHECK(false);
    return (Open){0};
}

// The command player `p` has sent by a frame of theirs, to free()
static uint8_t *sent(const int p, const int ask, const int many, uint32_t *size)
{
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, player(p), 0, false, false, "");
    local.UI.ask = ask;
    local.UI.many = many;
    purr_views_begin(&views, &(purr_devices){0});
    purr_frame(&world, NULL, 1.0f, &world, NULL, 1.0f, &local, &views);
    const uint8_t *data = purr_local_command(&local, 0, size);
    PURR_CHECK(data && *size > 0);
    uint8_t *copy = malloc(*size + 1u);
    if (data) memcpy(copy, data, *size);
    PURR_CHECK(purr_game_api.check_command(copy, *size, NULL));
    purr_local_free(&local);
    return copy;
}

static void begin(purr_world *w)
{
    purr_world_init(w, 0.05f);
    purr_world_tick(w);
    PURR_CHECK(open_of(w).read.first == 4); // The scene's own, changed after the entity had it
}

PURR_TEST(objects_commands_are_values_on_the_way)
{
    begin(&world);
    uint32_t size = 0;
    uint8_t *bytes = sent(0, 1, 0, &size);
    PURR_REQUIRE(purr_game_api.command(&world, player(0), 0, 1, bytes, size));
    purr_world_copy(&other, &world);
    for (int t = 0; t < 3; t++) {
        purr_world_tick(&world);
        purr_world_tick(&other);
        PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&other));
    }
    const Read read = open_of(&world).read;
    PURR_CHECK(read.last == 101101 && read.left == 17 && read.rest == 4125 && read.maybe == 12 && read.first == 101);
    free(bytes);
    purr_world_free(&world);
    purr_world_free(&other);
}

PURR_TEST(objects_commands_of_a_hidden_player_tell_nobody)
{
    begin(&world);
    begin(&other);
    uint32_t few = 0, many = 0, size = 0;
    uint8_t *give = sent(0, 1, 0, &size), *one = sent(SEES, 0, 1, &few), *six = sent(SEES, 0, 6, &many);
    for (int t = 1; t <= 4; t++) {
        PURR_CHECK(purr_game_api.command(&world, player(SEES), 0, (uint32_t)t, one, few));
        PURR_CHECK(purr_game_api.command(&other, player(SEES), 0, (uint32_t)t, six, many));
        PURR_CHECK(purr_game_api.command(&world, player(0), 0, (uint32_t)t, give, size));
        PURR_CHECK(purr_game_api.command(&other, player(0), 0, (uint32_t)t, give, size));
        purr_world_tick(&world);
        purr_world_tick(&other);
        PURR_CHECK(purr_world_hash(&world) != purr_world_hash(&other));
        for (int p = 0; p < 3; p += 2) {
            uint32_t a = 0, b = 0;
            uint8_t *had = purr_game_api.client_state(&world, player(p), &a), *has = purr_game_api.client_state(&other, player(p), &b);
            PURR_CHECK(a == b && memcmp(had, has, a) == 0);
            PURR_CHECK(purr_game_api.client_hash(&world, player(p)) == purr_game_api.client_hash(&other, player(p)));
            free(had);
            free(has);
        }
    }
    free(give);
    free(one);
    free(six);
    purr_world_free(&world);
    purr_world_free(&other);
}

PURR_TEST(objects_commands_main_starts_with_another)
{
    begin(&world);
    for (int t = 0; t < 22; t++) purr_world_tick(&world);
    int opens = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Open(&world, e)) continue;
        opens++;
        PURR_CHECK(e.birth > 20 && purr_get_Open(&world, e).read.first == 4); // One hit, not the last one's too
    }
    PURR_CHECK(opens == 1); // The last scene's went with it
    purr_world_free(&world);
}
