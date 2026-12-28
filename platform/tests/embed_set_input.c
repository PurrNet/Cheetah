// The input another program sets (purr_embed_local_value by the schema's "input"): what the game's Sample starts from
// and may change, sent every tick until it's set again, with a bool set true between two ticks in the next one; kept over
// a checkpoint and for another build. And what else a program hands in for the player: presses between two frames, the camera.
// platform/tests/embed_set_input.purr is the game.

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

// How many frames' views saw the tab key go down, and up
static int seen_down, seen_up;

void Tapped(const bool down, const bool up)
{
    seen_down += down;
    seen_up += up;
}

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
static purr_embed *shown;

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

// As another program writes one: the value, then that no text follows
static bool set(purr_embed *e, const Pilot *pilot)
{
    uint8_t bytes[sizeof(Pilot) + 4u] = {0};
    memcpy(bytes, pilot, sizeof *pilot);
    return purr_embed_local_value(e, (uint32_t)purr_game_layout.match.input, 0, 0, bytes, (uint32_t)sizeof bytes);
}

static purr_embed *start(void)
{
    static char *argv[] = {program, (char *)"--start"};
    memset(&keys, 0, sizeof keys);
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
    shown = e;
    return e;
}

// Whether the program said it since the last time this asked
static bool said(const char *part)
{
    bool found = false;
    for (purr_embed_said line; purr_embed_log_next(shown, &line);) found = found || strstr(line.text, part);
    return found;
}

enum { TAB = 39 }; // After the letters, the digits, space, enter and escape, in purr_keyboard's order

// Pressed and let go between two frames, one frame after another: each is a press for a tick's sample and for views, with
// the frame's held bits empty each time. Then a key let go and pressed again between two frames, held in both
PURR_TEST(embed_a_press_between_two_frames_is_not_lost)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 10, 1.0f / 60.0f);
    seen_down = seen_up = 0;
    keys.gamepad = true;
    keys.keys_pressed[TAB / 8] = 1u << TAB % 8;
    keys.mouse_pressed = 1u << 1;
    keys.gamepad_pressed = 1u << 2;
    frames(e, 12, 1.5f / 60.0f); // A tick in each frame, two in some
    memset(&keys, 0, sizeof keys);
    keys.gamepad = true;
    frames(e, 10, 1.0f / 60.0f);
    Seen s = seen();
    printf("    12 taps, one in each frame: a tick had %d of the key's, %d of the mouse's, %d of the pad's; views %d down, %d up\n",
           (int)s.dashes, (int)s.clicks, (int)s.shots, seen_down, seen_up);
    PURR_CHECK(s.dashes == 12 && s.clicks == 12 && s.shots == 12);
    PURR_CHECK(seen_down == 12 && seen_up == 12);

    keys.keys[TAB / 8] = 1u << TAB % 8;
    frames(e, 6, 1.0f / 60.0f); // Held, with no word of the press: seen all the same
    PURR_CHECK(seen_down == 13 && seen_up == 12);
    frames(e, 6, 1.0f / 60.0f);
    const int32_t tabs = seen().tabs;
    for (int i = 0; i < 10; i++) { // What the match reads of the devices has each of these too: let go for a tick
        keys.keys_pressed[TAB / 8] = 1u << TAB % 8;
        frames(e, 1, 1.0f / 60.0f);
        memset(keys.keys_pressed, 0, sizeof keys.keys_pressed);
        frames(e, 4, 1.0f / 60.0f);
    }
    frames(e, 10, 1.0f / 60.0f);
    s = seen();
    printf("    held, and 10 times let go and pressed again between two frames: %d presses in the match\n", (int)(s.tabs - tabs));
    PURR_CHECK(s.dashes == 23 && s.tabs == tabs + 10 && seen_down == 23 && seen_up == 22);
    memset(&keys, 0, sizeof keys);
    frames(e, 10, 1.0f / 60.0f);
    PURR_CHECK(seen().dashes == 23 && seen().tabs == tabs + 10 && seen_down == 23 && seen_up == 23);

    // A pad that isn't there presses nothing
    keys.gamepad_pressed = 1u << 2;
    frames(e, 10, 1.0f / 60.0f);
    PURR_CHECK(seen().shots == 12);
    memset(&keys, 0, sizeof keys);
    purr_embed_destroy(e);
}

static bool about(const float got, const float want)
{
    return got - want < 1e-3f && want - got < 1e-3f;
}

// The camera another program says is in the ticks' input from the next frame on, and stays while it says none
PURR_TEST(embed_the_players_camera_is_in_every_input)
{
    purr_embed_player_camera(NULL, 1, 2, 3, 0, 0, 0, 60, 1, 0, 0, 0, false); // No game: nothing
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 10, 1.0f / 60.0f);
    PURR_CHECK(seen().camera.fieldOfView == 0.0f);
    purr_embed_player_camera(e, 1.5, -2.0, 3.25, 0.0, 90.0, 0.0002, 60.0f, 1.5f, 0.25f, 500.0f, 5.0f, false);
    frames(e, 20, 1.0f / 60.0f);
    PurrPlayerCamera c = seen().camera;
    PURR_CHECK(about(c.position.x, 1.5f) && about(c.position.y, -2.0f) && about(c.position.z, 3.25f));
    PURR_CHECK(about(c.rotation.value.y, 0.70710678f) && about(c.rotation.value.w, 0.70710678f));
    PURR_CHECK(c.rotation.value.z == 0.0f); // The roll was an engine's rounding of none
    PURR_CHECK(about(c.fieldOfView, 60.0f) && about(c.aspect, 1.5f) && about(c.nearClipPlane, 0.25f));
    PURR_CHECK(about(c.farClipPlane, 500.0f) && about(c.orthographicSize, 5.0f) && !c.orthographic);

    // Over a local state that is another one: a checkpoint starts the match anew
    uint32_t size = 0;
    purr_embed_checkpoint of;
    const uint8_t *saved = purr_embed_checkpoint_save_bytes(e, &size, &of);
    PURR_REQUIRE(saved != NULL);
    uint8_t *checkpoint = malloc(size);
    memcpy(checkpoint, saved, size);
    PURR_REQUIRE(purr_embed_checkpoint_load_bytes(e, checkpoint, size, &of));
    free(checkpoint);
    frames(e, 20, 1.0f / 60.0f);
    PURR_CHECK(about(seen().camera.position.x, 1.5f) && about(seen().camera.fieldOfView, 60.0f));
    purr_embed_destroy(e);
}

// The input set last is every tick's in a local state that never had it: after a checkpoint, and in another program, which
// a page's new build is (purr_embed_input_kept). One of another name isn't, which is said
PURR_TEST(embed_the_input_set_last_is_kept)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    uint32_t size = 1;
    PURR_CHECK(purr_embed_input_kept(e, &size) == NULL && size == 0u); // None was set
    Pilot pilot;
    memset(&pilot, 0, sizeof pilot);
    pilot.yaw = 40.0f;
    pilot.stance = Stance_Crouched;
    pilot.buttons.fire = true;
    PURR_CHECK(set(e, &pilot));
    frames(e, 20, 1.0f / 60.0f);
    PURR_CHECK(seen().yaw == 40.0f && seen().crouched == 1);

    purr_embed_checkpoint of;
    const uint8_t *saved = purr_embed_checkpoint_save_bytes(e, &size, &of);
    PURR_REQUIRE(saved != NULL);
    uint8_t *copy = malloc(size);
    memcpy(copy, saved, size);
    PURR_REQUIRE(purr_embed_checkpoint_load_bytes(e, copy, size, &of));
    free(copy);
    const int32_t fires = seen().fires;
    frames(e, 20, 1.0f / 60.0f);
    PURR_CHECK(seen().yaw == 40.0f && seen().crouched == 1 && seen().fires > fires + 10);

    saved = purr_embed_input_kept(e, &size);
    PURR_REQUIRE(saved != NULL);
    copy = malloc(size);
    memcpy(copy, saved, size);
    purr_embed_destroy(e);

    e = start();
    PURR_REQUIRE(e != NULL);
    PURR_CHECK(purr_embed_input_again(e, copy, size));
    uint32_t waiting = 0;
    saved = purr_embed_input_kept(e, &waiting); // Another build before this one had a frame
    PURR_CHECK(saved != NULL && waiting == size && memcmp(saved, copy, size) == 0);
    frames(e, 20, 1.0f / 60.0f);
    PURR_CHECK(seen().yaw == 40.0f && seen().crouched == 1 && seen().fires > 5);
    PURR_CHECK(!purr_embed_input_again(e, copy, size - 8u) && !purr_embed_input_again(e, copy, 8u));
    PURR_CHECK(!purr_embed_input_again(e, NULL, 0u));
    frames(e, 5, 1.0f / 60.0f);
    PURR_CHECK(seen().yaw == 40.0f); // Bytes that are none took nothing away

    // An input the page set since is the one that's kept
    PURR_CHECK(purr_embed_input_again(e, copy, size));
    pilot.yaw = 5.0f;
    PURR_CHECK(set(e, &pilot));
    frames(e, 10, 1.0f / 60.0f);
    PURR_CHECK(seen().yaw == 5.0f);
    purr_embed_destroy(e);

    // As a build whose input was called otherwise left it
    int renamed = 0;
    for (uint32_t i = 0; i + 6u <= size; i++) {
        if (memcmp(copy + i, "Pilot", 6) != 0) continue;
        memcpy(copy + i, "Pivot", 6);
        renamed++;
    }
    PURR_CHECK(renamed > 0);
    e = start();
    PURR_REQUIRE(e != NULL);
    const uint32_t kept = size;
    (void)said("");
    PURR_CHECK(purr_embed_input_again(e, copy, kept));
    frames(e, 1, 1.0f / 60.0f);
    PURR_CHECK(said("purr: Pivot is no longer this game's input, so the one that was set last is gone. Set the new one: Pilot"));
    frames(e, 20, 1.0f / 60.0f);
    PURR_CHECK(seen().yaw == 3.0f && seen().crouched == 0); // As Sample starts with none set
    PURR_CHECK(!said("no longer this game's input")); // Once
    free(copy);
    purr_embed_destroy(e);
}

// What moved adds up over every set between two samples, goes into one tick, and into none that's set again by itself:
// not after a checkpoint, and not in another build
PURR_TEST(embed_what_accumulates_is_in_one_tick)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 20, 1.0f / 60.0f);
    Pilot pilot;
    memset(&pilot, 0, sizeof pilot);
    pilot.yaw = 40.0f;
    pilot.look = purr_f2(0.5f, -0.25f);
    pilot.steps = 1;
    for (int i = 0; i < 60; i++) { // Many between two ticks
        PURR_CHECK(set(e, &pilot));
        frames(e, 1, 1.0f / 600.0f);
    }
    frames(e, 10, 1.0f / 60.0f);
    Seen s = seen();
    PURR_CHECK(s.looked.x == 30.0f && s.looked.y == -15.0f && s.stepped == 60 && s.yaw == 40.0f);
    PURR_CHECK(s.looks >= 5 && s.looks <= 8);

    // A bool is one tick's too, and set by itself in no other, though it's never set false
    pilot.nudged = true;
    PURR_CHECK(set(e, &pilot));
    pilot.nudged = false;
    PURR_CHECK(set(e, &pilot)); // Another before the tick, with none
    pilot.nudged = true;
    frames(e, 10, 1.0f / 60.0f);
    PURR_CHECK(seen().nudges == 1);
    PURR_CHECK(set(e, &pilot));
    frames(e, 10, 1.0f / 60.0f);
    PURR_CHECK(seen().nudges == 2);
    pilot.nudged = false;
    s = seen();

    // Three ticks or more in each frame: one of them has it
    for (int i = 0; i < 20; i++) {
        PURR_CHECK(set(e, &pilot));
        frames(e, 1, 3.0f / 60.0f);
    }
    frames(e, 10, 1.0f / 60.0f);
    Seen now = seen();
    PURR_CHECK(now.looked.x - s.looked.x == 10.0f && now.stepped - s.stepped == 20 && now.looks - s.looks == 20);

    // Twice before a frame, once with what's no number: that adds nothing and takes nothing away
    PURR_CHECK(set(e, &pilot));
    Pilot odd = pilot;
    const uint32_t nan = 0x7FC00000u;
    memcpy(&odd.look.x, &nan, sizeof nan);
    PURR_CHECK(set(e, &odd));
    frames(e, 10, 1.0f / 60.0f);
    s = seen();
    PURR_CHECK(s.looked.x - now.looked.x == 0.5f && s.looked.y - now.looked.y == -0.5f && s.stepped - now.stepped == 2);

    // The one that's kept has none of it: a match that goes on from a checkpoint turns no further than it had
    uint32_t size = 0;
    purr_embed_checkpoint of;
    const uint8_t *saved = purr_embed_checkpoint_save_bytes(e, &size, &of);
    PURR_REQUIRE(saved != NULL);
    uint8_t *copy = malloc(size);
    memcpy(copy, saved, size);
    PURR_CHECK(set(e, &pilot));
    PURR_REQUIRE(purr_embed_checkpoint_load_bytes(e, copy, size, &of));
    free(copy);
    frames(e, 20, 1.0f / 60.0f);
    now = seen();
    PURR_CHECK(now.looked.x == s.looked.x && now.stepped == s.stepped && now.nudges == s.nudges && now.yaw == 40.0f);

    // Nor has the one another build is given
    PURR_CHECK(set(e, &pilot));
    const uint8_t *kept = purr_embed_input_kept(e, &size);
    PURR_REQUIRE(kept != NULL);
    copy = malloc(size);
    memcpy(copy, kept, size);
    purr_embed_destroy(e);
    e = start();
    PURR_REQUIRE(e != NULL);
    PURR_CHECK(purr_embed_input_again(e, copy, size));
    free(copy);
    frames(e, 20, 1.0f / 60.0f);
    now = seen();
    PURR_CHECK(now.ticks > 0 && now.yaw == 40.0f && now.looked.x == 0.0f && now.stepped == 0);

    // What moved before a match is in none
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0u));
    frames(e, 5, 1.0f / 60.0f);
    PURR_CHECK(set(e, &pilot));
    frames(e, 2, 1.0f / 60.0f);
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, NULL, 0u));
    frames(e, 30, 1.0f / 60.0f);
    now = seen();
    PURR_CHECK(now.ticks > 0 && now.yaw == 40.0f && now.looked.x == 0.0f && now.stepped == 0);
    purr_embed_destroy(e);
}

PURR_TEST(embed_set_input_is_what_the_next_ticks_send)
{
    static char *argv[] = {program, (char *)"--start"};
    Pilot pilot;
    memset(&pilot, 0, sizeof pilot);
    PURR_CHECK(!set(NULL, &pilot)); // No game
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
    PURR_REQUIRE(e != NULL);
    shown = e;
    PURR_REQUIRE(purr_game_layout.match.input == type_named("Pilot"));
    static char schema[65536];
    PURR_REQUIRE(purr_game_embed.schema(schema, sizeof schema) < sizeof schema);
    char said[32];
    snprintf(said, sizeof said, "\"input\":%d", (int)purr_game_layout.match.input);
    PURR_CHECK(strstr(schema, said) != NULL);

    // The reader that C hosts share knows it, and writes one by its fields (godot/extension, unreal/native)
    purr_view_schema *view = purr_view_schema_parse(schema, strlen(schema), NULL, 0);
    PURR_REQUIRE(view != NULL);
    PURR_CHECK(view->input == purr_game_layout.match.input);
    purr_view_command_builder writing = {0};
    const uint8_t *written = NULL;
    uint32_t written_size = 0, seen_type = (uint32_t)type_named("Seen");
    PURR_CHECK(!purr_view_cmd_begin(&writing, view, seen_type)); // Not a command, nor the input
    PURR_REQUIRE(purr_view_cmd_begin(&writing, view, (uint32_t)view->input));
    PURR_CHECK(purr_view_cmd_set_f32(&writing, "yaw", 12.0f));
    PURR_REQUIRE(purr_view_cmd_finish(&writing, &written, &written_size) && written_size >= sizeof(Pilot));
    Pilot read;
    memcpy(&read, written, sizeof read);
    PURR_CHECK(read.yaw == 12.0f && read.sampled == 0 && !read.jump);

    // Which fields add up is in it too, for whoever sets the input
    int adding = 0;
    for (const char *at = schema; (at = strstr(at, ",\"accumulate\":true}")) != NULL; at++) adding++;
    PURR_CHECK(adding == 3 && purr_game_embed.accumulate_count == 3u);
    purr_view_cmd_free(&writing);
    purr_view_schema_free(view);

    // Nothing set: the fields' defaults, as ever
    frames(e, 20, 1.0f / 60.0f);
    PURR_CHECK(seen().ticks > 0 && seen().yaw == 3.0f && seen().doubled == 6.0f && seen().sampled == 1);

    // Set once: every tick from then on, with Sample run over it, each time from what was set
    pilot.yaw = 40.0f;
    pilot.stance = Stance_Crouched;
    pilot.sampled = 10;
    PURR_CHECK(set(e, &pilot));
    frames(e, 10, 1.0f / 60.0f);
    Seen s = seen();
    PURR_CHECK(s.yaw == 40.0f && s.doubled == 80.0f && s.sampled == 11 && s.crouched == 1 && s.jumps == 0);

    // Sample has the last word
    keys.keys[36 / 8] |= (uint8_t)(1u << 36 % 8); // space: after the 26 letters and 10 digits, in purr_keyboard's order
    frames(e, 5, 1.0f / 60.0f);
    PURR_CHECK(seen().yaw == -1.0f && seen().doubled == 80.0f);
    memset(&keys, 0, sizeof keys);
    frames(e, 5, 1.0f / 60.0f);
    PURR_CHECK(seen().yaw == 40.0f);

    // Set every frame of many between two ticks: a bool true in one of them is in one tick, in a struct and an array
    // too; what isn't a bool is as last set, and a bool? isn't kept
    for (int i = 0; i < 40; i++) {
        pilot.yaw = (float)i;
        pilot.jump = pilot.buttons.fire = pilot.buttons.slots.at[1] = i == 20;
        pilot.answer.ok = pilot.answer.value = i == 20;
        PURR_CHECK(set(e, &pilot));
        frames(e, 1, 1.0f / 600.0f);
    }
    frames(e, 5, 1.0f / 60.0f);
    s = seen();
    PURR_CHECK(s.jumps == 1 && s.fires == 1 && s.slots == 1 && s.yaw == 39.0f);
    PURR_CHECK(s.answers <= 1);

    // [Gather] fields of a local singleton, written every frame of many between two ticks: a tap in one of them is one
    // press, what was turned is added up and counted once, and a field with no [Gather] is as last written. Then a tick
    // or more a frame: a frame's turn is in one tick, never in two
    const uint32_t pad_type = (uint32_t)type_named("Pad");
    Seen start = seen();
    for (int i = 0; i < 60; i++) {
        const Pad pad = {.tapped = i == 20 || i == 45, .turned = {0.5f, -0.25f}, .notches = i % 2, .lean = (float)i};
        PURR_CHECK(purr_embed_local_value(e, pad_type, 0, 0, &pad, (uint32_t)sizeof pad));
        frames(e, 1, 1.0f / 600.0f);
    }
    Pad rest = {.lean = 59.0f};
    PURR_CHECK(purr_embed_local_value(e, pad_type, 0, 0, &rest, (uint32_t)sizeof rest));
    frames(e, 10, 1.0f / 60.0f);
    s = seen();
    PURR_CHECK(s.taps - start.taps == 2);
    PURR_CHECK(s.turned.x - start.turned.x == 30.0f && s.turned.y - start.turned.y == -15.0f);
    PURR_CHECK(s.notches - start.notches == 30 && s.lean == 59.0f);
    for (int i = 0; i < 20; i++) {
        const Pad pad = {.tapped = i >= 5 && i < 10, .turned = {1.0f, 0.0f}, .notches = 1};
        PURR_CHECK(purr_embed_local_value(e, pad_type, 0, 0, &pad, (uint32_t)sizeof pad));
        frames(e, 1, 3.0f / 60.0f);
    }
    PURR_CHECK(purr_embed_local_value(e, pad_type, 0, 0, &rest, (uint32_t)sizeof rest));
    frames(e, 10, 1.0f / 60.0f);
    s = seen();
    PURR_CHECK(s.taps - start.taps == 3 && s.turned.x - start.turned.x == 50.0f && s.notches - start.notches == 50);

    // A [Gather] bool set false and then true before a tick had it false is another press: false for a tick, then true
    const Pad held = {.tapped = true, .notches = 1, .lean = 59.0f};
    PURR_CHECK(purr_embed_local_value(e, pad_type, 0, 0, &held, (uint32_t)sizeof held));
    frames(e, 5, 1.0f / 60.0f);
    for (int i = 0; i < 10; i++) {
        PURR_CHECK(purr_embed_local_value(e, pad_type, 0, 0, &rest, (uint32_t)sizeof rest));
        PURR_CHECK(purr_embed_local_value(e, pad_type, 0, 0, &held, (uint32_t)sizeof held));
        if (i % 2) PURR_CHECK(purr_embed_local_value(e, pad_type, 0, 0, &rest, (uint32_t)sizeof rest)); // Let go again by the tick
        frames(e, 4, 1.0f / 60.0f);
        if (i % 2) PURR_CHECK(purr_embed_local_value(e, pad_type, 0, 0, &held, (uint32_t)sizeof held));
        frames(e, 4, 1.0f / 60.0f);
    }
    PURR_CHECK(purr_embed_local_value(e, pad_type, 0, 0, &rest, (uint32_t)sizeof rest));
    frames(e, 10, 1.0f / 60.0f);
    const Seen again = seen();
    PURR_CHECK(again.taps - s.taps == 16 && again.notches - s.notches == 16); // 1, then 10, five of them pressed after

    // Held: in every tick until it's set false
    pilot.jump = true;
    PURR_CHECK(set(e, &pilot));
    const Seen before = seen();
    frames(e, 10, 1.0f / 60.0f);
    s = seen();
    PURR_CHECK(s.jumps - before.jumps >= s.ticks - before.ticks - 2 && s.jumps - before.jumps >= 5);
    pilot.jump = false;
    PURR_CHECK(set(e, &pilot));
    frames(e, 5, 1.0f / 60.0f); // The press goes in what's left of the lead
    const int32_t jumps = seen().jumps;
    frames(e, 10, 1.0f / 60.0f);
    PURR_CHECK(seen().jumps == jumps);

    // A bool's byte that's no bool is false; too few bytes and another type set nothing
    const uint8_t seven = 7;
    Pilot odd = pilot;
    memcpy(&odd.jump, &seven, 1);
    PURR_CHECK(set(e, &odd));
    frames(e, 5, 1.0f / 60.0f);
    PURR_CHECK(seen().jumps == jumps);
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)purr_game_layout.match.input, 0, 0, &pilot, (uint32_t)sizeof pilot - 1u));
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)type_named("Buttons"), 0, 0, &pilot, (uint32_t)sizeof pilot));

    // A press from before a match isn't in the match that starts later; what's held, and the rest, is
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0u));
    frames(e, 5, 1.0f / 60.0f);
    pilot.yaw = 7.0f;
    pilot.jump = true;
    PURR_CHECK(set(e, &pilot));
    pilot.jump = false;
    pilot.buttons.fire = true;
    PURR_CHECK(set(e, &pilot));
    frames(e, 2, 1.0f / 60.0f);
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, NULL, 0u));
    frames(e, 30, 1.0f / 60.0f);
    s = seen();
    PURR_CHECK(s.ticks > 0 && s.yaw == 7.0f && s.jumps == 0 && s.fires > 0);
    purr_embed_destroy(e);
}
