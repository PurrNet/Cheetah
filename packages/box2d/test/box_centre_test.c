// A body, a box and the world must find the centre of each box, wherever the body flies (box_centre.purr)

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "box_centre.h"
#include "purr_test.h"

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);

static purr_world w;

static void start(void)
{
    b2t_forget();
    b2t_check(true, true);
    purr_world_init(&w, 1.0f / 60.0f);
}

static void tick_to(const int tick)
{
    while (w.Seen.tick < tick) purr_world_tick(&w);
}

PURR_TEST(box2d_a_body_has_the_centre_of_each_of_its_boxes)
{
    start();
    tick_to(600);
    const Seen *s = &w.Seen;
    printf("    of %d centres, not in: the body %d, the box %d, the world %d\n", (int)s->asked, (int)s->bodyMissed, (int)s->blockMissed,
           (int)s->worldMissed);
    PURR_CHECK(s->asked >= 599 * 15);
    PURR_CHECK(s->bodyMissed == 0);
    PURR_CHECK(s->blockMissed == 0);
    PURR_CHECK(s->worldMissed == 0);
    purr_world_free(&w);
}
