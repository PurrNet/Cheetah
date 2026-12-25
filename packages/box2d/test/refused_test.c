#include <stdio.h>
#include <string.h>

#include "purr/debug.h"
#include "purr_test.h"
#include "refused.h"

// What the package says of what Box2D can't make: every line, in the order they come
static char lines[32][512];
static int line_count;
static void heard(const int kind, const char *text, const char *file, const int line)
{
    (void)file;
    (void)line;
    if (kind != PURR_DEBUG_ERROR || strncmp(text, "purr: Box2D:", 12) != 0) return;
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

PURR_TEST(box2d_says_what_it_cant_make_once_and_names_its_entity)
{
    purr_debug_log_to(heard);
    line_count = 0;
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    PURR_CHECK(said("purr: Box2D: the box of Crate at (1, 2) collides with nothing: its size is -1. Set it to more than 0, and at most 1000000"));
    PURR_CHECK(said("purr: Box2D: the circle of Coin at (3, 0) collides with nothing: its radius is 0. Set it to more than 0, and at most 1000000"));
    PURR_CHECK(said("purr: Box2D: the capsule of Pill at (4, 0) collides with nothing: its radius is -2. Set it to more than 0, and at most 1000000"));
    PURR_CHECK(said("purr: Box2D: the polygon of Rock at (5, 0) collides with nothing: its points are all on one line, or closer than Box2D tells "
                    "apart. Add one off that line, or use a segment"));
    PURR_CHECK(said("purr: Box2D: the segment of Wall at (6, 0) collides with nothing: its ends, a and b, are less than 0.005 apart. Move one away"));
    PURR_CHECK(said("purr: Box2D: the chain of Cave at (7, 0) collides with nothing: its points 1 and 2, at (1, 0), are less than 0.005 apart. Leave "
                    "one out"));
    PURR_CHECK(said("purr: Box2D: the chain of Slope at (8, 0) collides with nothing: its body is Dynamic, and a chain's has no inside to weigh. Make "
                    "the body Static or Kinematic, or use polygons"));
    PURR_CHECK(said("purr: Box2D: the polygon of Handle at (9, 1) collides with nothing: it has 2 points, and takes 3 to 8. Add them"));
    PURR_CHECK(said("purr: Box2D: the hinge between Post at (24, 5) and Door at (24, 4) holds nothing: its hertz is -1. Set it to 0 or more"));
    PURR_CHECK(said("purr: Box2D: the weld between Door at (26, 4) and Door at (26, 4) holds nothing: both of its ends are the same object. Join two"));
    PURR_CHECK(said("purr: Box2D: the joint between Post and Loose holds nothing: its second end has no body. Give it one"));
    PURR_CHECK(said("purr: Box2D: the polygon of Star at (12, 3) is larger than its points: it turns inward at point 2, (0.5, 0.5), and Box2D's are "
                    "convex, so that's filled. Split it into convex ones"));
    PURR_CHECK(line_count == 12);
    for (int i = 0; i < line_count && line_count != 12 && i < 32; i++) printf("  said: %s\n", lines[i]);

    // Limits given the other way around have one meaning, and are held
    PURR_CHECK(purr_has_Box2D_Joint(&w, w.Objects.crossed) && purr_get_Box2D_Joint(&w, w.Objects.crossed).id != 0);
    PURR_CHECK(!purr_has_Box2D_Joint(&w, w.Objects.hinge) && !purr_has_Box2D_Joint(&w, w.Objects.itself) && !purr_has_Box2D_Joint(&w, w.Objects.loose));

    // Changed to another wrong size, it's the same reason and says nothing more; and an end destroyed says nothing
    Box2D_Box box = purr_get_Box2D_Box(&w, w.Objects.crate);
    box.size.y = -3;
    purr_set_Box2D_Box(&w, w.Objects.crate, box);
    w.Request.destroy = w.Objects.gone;
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    PURR_CHECK(line_count == 12 && !purr_has_Box2D_Joint(&w, w.Objects.gone));
    // ...another reason is another line
    box.size.y = 1;
    box.friction = -1;
    purr_set_Box2D_Box(&w, w.Objects.crate, box);
    purr_world_tick(&w);
    PURR_CHECK(line_count == 13 && said("purr: Box2D: the box of Crate at (1, 2) collides with nothing: its friction is -1. Set it to 0 to 1000000"));
    // ...and put right, it's made
    box.friction = 0.5f;
    purr_set_Box2D_Box(&w, w.Objects.crate, box);
    const int32_t shapes = w.Box2D_Physics.shapes;
    purr_world_tick(&w);
    PURR_CHECK(line_count == 13 && w.Box2D_Physics.shapes == shapes + 1);
    purr_world_free(&w);
    purr_debug_log_to(NULL);
}
