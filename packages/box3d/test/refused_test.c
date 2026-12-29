#include <math.h>
#include <stdio.h>
#include <string.h>

#include "purr/debug.h"
#include "purr_test.h"
#include "refused.h"

// What the package says of what Box3D can't make: every line, in the order they come. A line is said once a process, by
// the first of the tests' worlds, so both tests hear
static char lines[32][512];
static int line_count;
static void heard(const int kind, const char *text, const char *file, const int line)
{
    (void)file;
    (void)line;
    if (kind != PURR_DEBUG_ERROR || strncmp(text, "purr: Box3D:", 12) != 0) return;
    if (line_count < 32) snprintf(lines[line_count], sizeof lines[0], "%s", text);
    line_count++;
}
static bool said(const char *line)
{
    for (int i = 0; i < line_count && i < 32; i++) {
        if (strcmp(lines[i], line) == 0) return true;
    }
    printf("  never said: %s\n", line);
    return false;
}

PURR_TEST(box3d_says_what_it_cant_make_once_and_names_its_entity)
{
    purr_debug_log_to(heard);
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    PURR_CHECK(said("purr: Box3D: the box of Crate at (1, 2, 3) collides with nothing: its size is -1. Set it to more than 0, and at most 1000000"));
    PURR_CHECK(said("purr: Box3D: the convex hull of Rock at (4, 0, 0) collides with nothing: its points are all on one plane or closer than Box3D "
                    "tells apart. Add one off that plane, or use a box"));
    PURR_CHECK(said("purr: Box3D: the mesh of Level at (6, 9, 0) collides with nothing: its body moves, and a mesh only collides on one that "
                    "doesn't. Make the body static, or give it a convex hull"));
    PURR_CHECK(said("purr: Box3D: the mesh of Island collides with nothing: it has no body. Give it a static one"));
    PURR_CHECK(said("purr: Box3D: the height field of Field at (8, 0, 0) collides with nothing: it's 2 by 2 and has 3 heights, not 4. Give it one for "
                    "each"));
    PURR_CHECK(said("purr: Box3D: the ball joint between Post at (20, 5, 0) and Door at (20, 4, 0) swings 90 degrees at most, where its limit is "
                    "171.887: the widest cone there is. Set the limit to 90 or less, or turn it off"));
    PURR_CHECK(said("purr: Box3D: the hinge between Post at (24, 5, 0) and Door at (24, 4, 0) holds nothing: its hertz is -1. Set it to 0 or more"));
    PURR_CHECK(said("purr: Box3D: the weld between Door at (26, 4, 0) and Door at (26, 4, 0) holds nothing: both of its ends are the same object. "
                    "Join two"));
    PURR_CHECK(said("purr: Box3D: the joint between Post and Loose holds nothing: its second end has no body. Give it one"));
    PURR_CHECK(line_count == 9);
    for (int i = 0; i < line_count && line_count != 9 && i < 32; i++) printf("  said: %s\n", lines[i]);

    // What has one meaning is held: a cone past 90 degrees, and limits given the other way around
    PURR_CHECK(purr_has_Box3D_Joint(&w, w.Objects.swing) && purr_get_Box3D_Joint(&w, w.Objects.swing).id != 0);
    PURR_CHECK(purr_has_Box3D_Joint(&w, w.Objects.crossed) && purr_get_Box3D_Joint(&w, w.Objects.crossed).id != 0);
    PURR_CHECK(!purr_has_Box3D_Joint(&w, w.Objects.hinge) && !purr_has_Box3D_Joint(&w, w.Objects.itself) && !purr_has_Box3D_Joint(&w, w.Objects.loose));

    // Changed to another wrong size, it's the same reason and says nothing more; and an end destroyed says nothing
    Box3D_Box box = purr_get_Box3D_Box(&w, w.Objects.crate);
    box.size.y = -3;
    purr_set_Box3D_Box(&w, w.Objects.crate, box);
    w.Request.destroy = w.Objects.gone;
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    PURR_CHECK(line_count == 9 && !purr_has_Box3D_Joint(&w, w.Objects.gone));
    // ...another reason is another line
    box.size.y = 1;
    box.friction = -1;
    purr_set_Box3D_Box(&w, w.Objects.crate, box);
    purr_world_tick(&w);
    PURR_CHECK(line_count == 10 && said("purr: Box3D: the box of Crate at (1, 2, 3) collides with nothing: its friction is -1. Set it to 0 or more"));
    // ...and put right, it's made
    box.friction = 0.5f;
    purr_set_Box3D_Box(&w, w.Objects.crate, box);
    const int32_t shapes = w.Box3D_Physics.shapes;
    purr_world_tick(&w);
    PURR_CHECK(line_count == 10 && w.Box3D_Physics.shapes == shapes + 1);
    purr_world_free(&w);
}

// Limits given the other way around hold the range they name
PURR_TEST(box3d_limits_given_the_other_way_around_hold_the_same_range)
{
    purr_debug_log_to(heard);
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    float least = 0, most = 0;
    for (int i = 0; i < 240; i++) {
        purr_world_tick(&w);
        const purr_entity door = purr_get_Box3D_Joint(&w, w.Objects.crossed).b;
        Box3D_Body body = purr_get_Box3D_Body(&w, door);
        const purr_float4 q = body.rotation.value;
        const float angle = 2 * atan2f(q.z, q.w);
        if (angle < least) least = angle;
        if (angle > most) most = angle;
        if (i % 60 == 0) {
            body.angularVelocity.z = i / 60 % 2 ? -8.0f : 8.0f;
            purr_set_Box3D_Body(&w, door, body);
        }
    }
    printf("  turned from %.3f to %.3f\n", (double)least, (double)most);
    PURR_CHECK(least > -0.3f && least < -0.2f && most > 0.45f && most < 0.55f);
    purr_world_free(&w);
}
