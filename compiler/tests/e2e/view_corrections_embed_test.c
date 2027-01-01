#include <string.h>

#include "game.h"
#include "purr/embed_game.h"
#include "purr/inspect.h"
#include "purr/layout.h"
#include "purr_test.h"

// view_corrections.purr built for another program (EMBED): the frame's packet, which Godot's and Unity's runners place
// their nodes from, has a [Position] or [Rotation] field corrected as views see it. A correction eases out over the
// frames after it rather than jumping to where the server put the body; an untagged field and a [Snap] one don't.

extern const purr_embed_game purr_game_embed;
extern const purr_layout purr_game_layout;

static purr_world before, previous, after, after_previous;
static purr_local local;
static purr_packet packet;
static purr_entity BODY;

static bool near(float a, float b) { return purr_abs_f(a - b) < 0.00002f; }

static void start(void)
{
    purr_local_init(&local);
    purr_world_init(&before, 1.0f / 60.0f);
    BODY = purr_entity_in_slot(&before.entities, 1);
    purr_world_copy(&previous, &before);
    purr_world_copy(&after, &before);
    purr_world_copy(&after_previous, &before);
}

static void scalar(purr_world *w, float value)
{
    Body b = purr_get_Body(w, BODY);
    b.state.pose.scalar = value;
    b.state.pose.planar = purr_f2(value, value + 1);
    b.state.pose.ordinary = value;
    b.state.immediate = b.state.pose;
    purr_set_Body(w, BODY, b);
    w->Camera.center = purr_f3(value, value + 1, value + 2);
}

static int32_t type_named(const char *name)
{
    for (uint32_t i = 0; i < purr_game_layout.type_count; i++) {
        if (strcmp(purr_game_layout.types[i].name, name) == 0) return (int32_t)i;
    }
    return -1;
}

// The packet's value of `type` (a component's for the entity BODY, or a singleton's), as the other program reads it
static bool read(const uint32_t kind, const char *name, void *out, const size_t size)
{
    const int32_t type = type_named(name);
    if (type < 0) return false;
    uint32_t at = 0;
    purr_packet_part part;
    while (purr_packet_next(packet.bytes, packet.size, &at, &part)) {
        if (part.kind != kind || part.type != (uint32_t)type) continue;
        if (part.stride != size) return false;
        for (uint32_t i = 0; i < part.count; i++) {
            if (kind == PURR_PACKET_COMPONENT
                && !purr_entity_equal(purr_packet_entity(packet.bytes, packet.size, part.rows[i], NULL), BODY)) continue;
            memcpy(out, part.values + (size_t)i * part.stride, size);
            return true;
        }
    }
    return false;
}

static void view(const purr_world *w, const purr_world *prev, const float alpha)
{
    purr_game_embed.view(w, prev, alpha, &local, 0, &packet);
}

PURR_TEST(the_packet_presents_a_correction_as_views_do_and_eases_it_out)
{
    start();
    // The frame drew the body at 12 (10 to 14, half way); the server's world puts it at 6 (4 to 8): six to ease out
    scalar(&previous, 10); scalar(&before, 14);
    scalar(&after_previous, 4); scalar(&after, 8);
    const purr_view_correction c = {.before = &before, .before_previous = &previous, .after = &after,
        .after_previous = &after_previous, .alpha = 0.5f};
    purr_local_correct(&local, &c);
    view(&after, &after_previous, 0.5f);
    Body body;
    Camera camera;
    PURR_REQUIRE(read(PURR_PACKET_COMPONENT, "Body", &body, sizeof body));
    PURR_REQUIRE(read(PURR_PACKET_SINGLETON, "Camera", &camera, sizeof camera));
    PURR_CHECK(body.state.pose.scalar == 12);                                       // Where the frame drew it
    PURR_CHECK(body.state.pose.planar.x == 12 && body.state.pose.planar.y == 13);
    PURR_CHECK(body.state.pose.ordinary == 6);                                      // Untagged: the blend alone
    PURR_CHECK(body.state.immediate.scalar == 8);                                   // [Snap]: the tick's
    PURR_CHECK(camera.center.x == 12 && camera.center.z == 14);                     // A singleton's too

    // 75 ms on, half the error is left: the body eases toward the server's place
    purr_local_age_views(&local, 0.075f, 0.075f);
    view(&after, &after_previous, 0.5f);
    PURR_REQUIRE(read(PURR_PACKET_COMPONENT, "Body", &body, sizeof body));
    PURR_CHECK(near(body.state.pose.scalar, 9));
    // ...and with no error left, it's where the server's world has it
    for (int i = 0; i < 40; i++) purr_local_age_views(&local, 0.075f, 0.075f);
    view(&after, &after_previous, 0.5f);
    PURR_REQUIRE(read(PURR_PACKET_COMPONENT, "Body", &body, sizeof body));
    PURR_CHECK(body.state.pose.scalar == 6);
    purr_packet_free(&packet);
    purr_local_free(&local);
}

PURR_TEST(verified_packet_blends_confirmed_ticks_without_borrowing_or_clearing_prediction_error)
{
    start();
    scalar(&previous, 10); scalar(&before, 14);
    scalar(&after_previous, 4); scalar(&after, 8);
    previous.Camera.angle = before.Camera.angle = 0.75f;
    const purr_view_correction c = {.before = &before, .before_previous = &previous, .after = &after,
        .after_previous = &after_previous, .alpha = 0.5f};
    purr_local_correct(&local, &c);

    // Reuse the two old worlds as the confirmed pair, with the same entity and snap counters.
    scalar(&previous, 0); scalar(&before, 2);
    previous.Camera.angle = 0.0f;
    before.Camera.angle = 0.5f;
    packet.verified = true;
    view(&before, &previous, 0.5f);
    Body body;
    Camera camera;
    PURR_REQUIRE(read(PURR_PACKET_COMPONENT, "Body", &body, sizeof body));
    PURR_REQUIRE(read(PURR_PACKET_SINGLETON, "Camera", &camera, sizeof camera));
    PURR_CHECK(body.state.pose.scalar == 1 && body.state.pose.ordinary == 1);
    PURR_CHECK(body.state.immediate.scalar == 2);
    PURR_CHECK(camera.center.x == 1 && near(camera.angle, 0.25f));

    packet.verified = false;
    view(&after, &after_previous, 0.5f);
    PURR_REQUIRE(read(PURR_PACKET_COMPONENT, "Body", &body, sizeof body));
    PURR_REQUIRE(read(PURR_PACKET_SINGLETON, "Camera", &camera, sizeof camera));
    PURR_CHECK(body.state.pose.scalar == 12 && body.state.pose.ordinary == 6);
    PURR_CHECK(camera.center.x == 12 && near(camera.angle, 0.75f));
    purr_packet_free(&packet);
    purr_local_free(&local);
}

PURR_TEST(the_packet_with_no_correction_is_the_exact_blend)
{
    start();
    scalar(&previous, 1); scalar(&before, 3);
    purr_world_copy(&after_previous, &previous); purr_world_copy(&after, &before);
    const purr_view_correction c = {.before = &before, .before_previous = &previous, .after = &after,
        .after_previous = &after_previous, .alpha = 0.333f};
    purr_local_correct(&local, &c);
    view(&after, &after_previous, 0.333f);
    Body body;
    PURR_REQUIRE(read(PURR_PACKET_COMPONENT, "Body", &body, sizeof body));
    PURR_CHECK(body.state.pose.scalar == purr_lerp_f(1, 3, 0.333f));
    PURR_CHECK(body.state.pose.ordinary == purr_lerp_f(1, 3, 0.333f));
    purr_packet_free(&packet);
    purr_local_free(&local);
}
