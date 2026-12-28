// The inputs another program sets, of a game that has two (purr_embed_local_value by a type of the schema's "inputs"):
// one is set without a word of the other, each keeps a press between two ticks for the next sample of its own, and each
// is kept over a checkpoint and for another build. platform/tests/embed_set_inputs.purr is the game.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/embed_view.h"
#include "purr/platform.h"
#include "purr/run.h"
#include "purr/session.h"
#include "purr_test.h"

static char program[] = "embed";
static purr_embed_input keys;
static purr_embed *shown;

static void frames(purr_embed *e, const int count, const float seconds)
{
    for (int i = 0; i < count; i++) purr_embed_frame(e, seconds, &keys, 800.0f, 600.0f);
}

static int32_t type_named(const char *name)
{
    for (uint32_t i = 0; i < purr_game_layout.type_count; i++) {
        if (strcmp(purr_game_layout.types[i].name, name) == 0) return (int32_t)i;
    }
    return -1;
}

// What the match's ticks saw, from the frame's view packet
static Seen seen(void)
{
    Seen s = {0};
    uint32_t size = 0, head[12];
    const uint8_t *p = purr_embed_view(shown, &size);
    PURR_CHECK(p != NULL);
    if (!p) return s;
    memcpy(head, p, sizeof head); // [9] its entities, [10] its sections
    uint32_t at = PURR_PACKET_HEADER + head[9] * PURR_PACKET_ENTITY;
    for (uint32_t i = 0; i < head[10]; i++) {
        at = (at + 7u) & ~7u;
        uint32_t section[5];
        memcpy(section, p + at, sizeof section); // Its kind, its type, its count, ..., its bytes
        if (section[0] == PURR_PACKET_SINGLETON && (int32_t)section[1] == type_named("Seen") && section[2] == 1u) {
            memcpy(&s, p + at + PURR_PACKET_SECTION, sizeof s);
        }
        at += PURR_PACKET_SECTION + section[4];
    }
    return s;
}

static bool set(purr_embed *e, const char *name, const void *value, const uint32_t size)
{
    uint8_t bytes[128] = {0}; // As another program writes one: the value, then that no text follows
    memcpy(bytes, value, size);
    return purr_embed_local_value(e, (uint32_t)type_named(name), 0, 0, bytes, size + 4u);
}

static bool drive(purr_embed *e, const Drive value) { return set(e, "Drive", &value, (uint32_t)sizeof value); }
static bool look(purr_embed *e, const Look value) { return set(e, "Look", &value, (uint32_t)sizeof value); }

static purr_embed *start(void)
{
    static char *argv[] = {program, (char *)"--start"};
    memset(&keys, 0, sizeof keys);
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
    shown = e;
    return e;
}

static bool said(const char *part)
{
    bool found = false;
    for (purr_embed_said line; purr_embed_log_next(shown, &line);) found = found || strstr(line.text, part);
    return found;
}

PURR_TEST(embed_the_schema_names_each_input)
{
    static char text[65536];
    PURR_REQUIRE(purr_game_embed.schema(text, sizeof text) < sizeof text);
    purr_view_schema *schema = purr_view_schema_parse(text, strlen(text), NULL, 0);
    PURR_REQUIRE(schema != NULL && schema->input_count == 2);
    const purr_view_type *driving = purr_view_schema_find_input(schema, "Drive"), *looking = purr_view_schema_find_input(schema, "Look");
    PURR_REQUIRE(driving != NULL && looking != NULL);
    PURR_CHECK((int32_t)driving->id == type_named("Drive") && (int32_t)looking->id == type_named("Look"));
    PURR_CHECK(purr_view_schema_find_input(schema, "Seen") == NULL && purr_view_schema_find_input(schema, "purr_inputs") == NULL);

    // The writer that C hosts share takes either, and not the whole that holds them
    purr_view_command_builder writing = {0};
    const uint8_t *written = NULL;
    uint32_t size = 0;
    PURR_CHECK(!purr_view_cmd_begin(&writing, schema, (uint32_t)schema->input));
    PURR_REQUIRE(purr_view_cmd_begin(&writing, schema, looking->id));
    PURR_CHECK(purr_view_cmd_set_f32(&writing, "yaw", 12.0f));
    PURR_REQUIRE(purr_view_cmd_finish(&writing, &written, &size) && size >= sizeof(Look));
    Look read;
    memcpy(&read, written, sizeof read);
    PURR_CHECK(read.yaw == 12.0f && !read.fire && read.sampled == 0);
    PURR_REQUIRE(purr_view_cmd_begin(&writing, schema, driving->id));
    PURR_REQUIRE(purr_view_cmd_finish(&writing, &written, &size) && size >= sizeof(Drive));
    purr_view_cmd_free(&writing);
    purr_view_schema_free(schema);
}

PURR_TEST(embed_each_input_is_set_on_its_own)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 20, 1.0f / 60.0f);
    Seen s = seen();
    PURR_CHECK(s.ticks > 0 && s.yaw == 3.0f && s.gear == 1 && s.driven == 1 && s.looked == 1); // None set: the defaults

    PURR_CHECK(look(e, (Look){.yaw = 40.0f, .sampled = 10}));
    frames(e, 10, 1.0f / 60.0f);
    s = seen();
    PURR_CHECK(s.yaw == 40.0f && s.looked == 11 && s.gear == 1 && s.driven == 1); // The other is as it was

    PURR_CHECK(drive(e, (Drive){.move = {1.0f, -2.0f}, .gear = 4, .sampled = 20}));
    frames(e, 10, 1.0f / 60.0f);
    s = seen();
    PURR_CHECK(s.move.x == 1.0f && s.move.y == -2.0f && s.gear == 4 && s.driven == 21 && s.yaw == 40.0f && s.looked == 11);

    // A press between two ticks, of each in turn while the other is set every frame: one tick has each
    const Seen before = s;
    for (int i = 0; i < 60; i++) {
        PURR_CHECK(look(e, (Look){.yaw = (float)i, .fire = i == 5 || i == 35, .slots = {{false, i == 25}}}));
        PURR_CHECK(drive(e, (Drive){.gear = i, .jump = i == 15}));
        frames(e, 1, 1.0f / 600.0f);
    }
    frames(e, 5, 1.0f / 60.0f);
    s = seen();
    PURR_CHECK(s.fires - before.fires == 2 && s.slots - before.slots == 1 && s.jumps - before.jumps == 1);
    PURR_CHECK(s.yaw == 59.0f && s.gear == 59);

    // What moved adds up while the other input is set, and goes into one tick
    const Seen still = s;
    for (int i = 0; i < 60; i++) {
        PURR_CHECK(drive(e, (Drive){.gear = 59}));
        PURR_CHECK(look(e, (Look){.yaw = 59.0f, .turn = {0.5f, -1.0f}}));
        frames(e, 1, i < 40 ? 1.0f / 600.0f : 3.0f / 60.0f);
    }
    frames(e, 10, 1.0f / 60.0f);
    s = seen();
    PURR_CHECK(still.turned.x == 0.0f && s.turned.x == 30.0f && s.turned.y == -60.0f);

    // Held in one, while the other is set and let go
    PURR_CHECK(drive(e, (Drive){.jump = true}));
    frames(e, 5, 1.0f / 60.0f);
    const Seen held = seen();
    for (int i = 0; i < 10; i++) {
        PURR_CHECK(look(e, (Look){.fire = i % 2 == 0}));
        frames(e, 2, 1.0f / 60.0f);
    }
    s = seen();
    PURR_CHECK(s.jumps - held.jumps == s.ticks - held.ticks && s.ticks - held.ticks >= 15);

    // Devices are each Sample's to read
    keys.keys[36 / 8] |= (uint8_t)(1u << 36 % 8); // space
    frames(e, 5, 1.0f / 60.0f);
    PURR_CHECK(seen().seats > 0);

    // Too few bytes, and the whole that holds the two, set nothing
    const Look none = {0};
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)type_named("Look"), 0, 0, &none, (uint32_t)sizeof none - 1u));
    static uint8_t whole[sizeof(purr_input) + 4u];
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)purr_game_layout.match.input, 0, 0, whole, (uint32_t)sizeof whole));
    purr_embed_destroy(e);
}

PURR_TEST(embed_each_input_set_last_is_kept)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    PURR_CHECK(look(e, (Look){.yaw = 40.0f, .fire = true}));
    PURR_CHECK(drive(e, (Drive){.gear = 5}));
    frames(e, 10, 1.0f / 60.0f);
    PURR_CHECK(look(e, (Look){.yaw = 40.0f, .fire = true, .turn = {2.0f, 0.0f}}));
    frames(e, 10, 1.0f / 60.0f);
    PURR_CHECK(seen().yaw == 40.0f && seen().gear == 5 && seen().turned.x == 2.0f);

    uint32_t size = 0;
    purr_embed_checkpoint of;
    const uint8_t *saved = purr_embed_checkpoint_save_bytes(e, &size, &of);
    PURR_REQUIRE(saved != NULL);
    uint8_t *checkpoint = malloc(size);
    memcpy(checkpoint, saved, size);
    const uint32_t checkpoint_size = size;
    PURR_REQUIRE(purr_embed_checkpoint_load_bytes(e, checkpoint, size, &of));
    const int32_t fires = seen().fires;
    frames(e, 20, 1.0f / 60.0f);
    PURR_CHECK(seen().yaw == 40.0f && seen().gear == 5 && seen().fires > fires + 10 && seen().turned.x == 2.0f);

    // One of them set before the first frame after it: the other is still as it was last set
    PURR_REQUIRE(purr_embed_checkpoint_load_bytes(e, checkpoint, checkpoint_size, &of));
    free(checkpoint);
    PURR_CHECK(look(e, (Look){.yaw = 8.0f}));
    frames(e, 20, 1.0f / 60.0f);
    PURR_CHECK(seen().yaw == 8.0f && seen().gear == 5);

    // For another program
    saved = purr_embed_input_kept(e, &size);
    PURR_REQUIRE(saved != NULL);
    uint8_t *copy = malloc(size);
    memcpy(copy, saved, size);
    purr_embed_destroy(e);
    e = start();
    PURR_REQUIRE(e != NULL);
    PURR_CHECK(purr_embed_input_again(e, copy, size));
    frames(e, 20, 1.0f / 60.0f);
    PURR_CHECK(seen().yaw == 8.0f && seen().gear == 5);
    PURR_CHECK(purr_embed_input_again(e, copy, size));
    PURR_CHECK(drive(e, (Drive){.gear = 2}));
    frames(e, 20, 1.0f / 60.0f);
    PURR_CHECK(seen().yaw == 8.0f && seen().gear == 2);
    PURR_CHECK(!purr_embed_input_again(e, copy, size - 8u) && !purr_embed_input_again(e, copy, 8u));
    purr_embed_destroy(e);

    // Of a build that called one of them otherwise: that one is gone, which is said once, and the other isn't
    int renamed = 0;
    for (uint32_t i = 0; i + 5u <= size; i++) {
        if (memcmp(copy + i, "Look", 5) != 0) continue;
        memcpy(copy + i, "Gaze", 5);
        renamed++;
    }
    PURR_CHECK(renamed > 0);
    e = start();
    PURR_REQUIRE(e != NULL);
    (void)said("");
    PURR_CHECK(purr_embed_input_again(e, copy, size));
    frames(e, 1, 1.0f / 60.0f);
    PURR_CHECK(said("purr: Gaze is no longer this game's input, so the one that was set last is gone. Set one it has, like Drive"));
    frames(e, 20, 1.0f / 60.0f);
    PURR_CHECK(seen().yaw == 3.0f && seen().gear == 5);
    PURR_CHECK(!said("no longer this game's input"));
    free(copy);
    purr_embed_destroy(e);
}
