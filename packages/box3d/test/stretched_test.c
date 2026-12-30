// A car moved to another place while its wheels stay (stretched.purr): the joints bring them together again, and whatever kind they are
// and however far it was, no place or speed is other than a number, none is thrown off, and the car is on its road again.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "stretched.h"
#include "purr_test.h"

static const char *const kinds[] = {"wheel", "slider", "hinge", "weld", "distance"};
enum { CARS = 25, WHEELS = 4, MOVED = 60, TICKS = 660 };

static Box3D_Body body(purr_world *w, const purr_list list, const int i)
{
    return purr_get_Box3D_Body(w, *(const purr_entity *)purr_list_at(list, i, sizeof(purr_entity)));
}

PURR_TEST(box3d_a_car_moved_without_its_wheels_gets_them_back)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    float fastest[CARS] = {0}, rested[CARS] = {0};
    bool numbers[CARS];
    for (int i = 0; i < CARS; i++) numbers[i] = true;
    for (int tick = 1; tick <= TICKS; tick++) {
        purr_world_tick(&w);
        for (int i = 0; i < CARS; i++) {
            const Box3D_Body b = body(&w, w.Cars.bodies, i);
            const float speed = sqrtf(b.velocity.x * b.velocity.x + b.velocity.y * b.velocity.y);
            if (!isfinite(b.position.x) || !isfinite(b.position.y) || !isfinite(speed)) numbers[i] = false;
            if (tick > MOVED && speed > fastest[i]) fastest[i] = speed;
            if (tick == MOVED - 1) rested[i] = b.position.x;
        }
    }
    for (int i = 0; i < CARS; i++) {
        const Box3D_Body b = body(&w, w.Cars.bodies, i);
        const float moved = *(const float *)purr_list_at(w.Cars.moves, i, sizeof(float));
        float apart = 0;
        for (int k = 0; k < WHEELS; k++) {
            const Box3D_Body wheel = body(&w, w.Cars.wheels, i * WHEELS + k);
            const float dx = wheel.position.x - b.position.x, dy = wheel.position.y - b.position.y, dz = wheel.position.z - b.position.z;
            const float far = sqrtf(dx * dx + dy * dy + dz * dz);
            if (!(far <= apart)) apart = far;
        }
        const float up = b.position.y - (float)i * 40;
        const bool right = numbers[i] && apart < 1.6f && up > 0.2f && up < 2.0f && fastest[i] < 20;
        if (!right || getenv("SAY"))
            printf("    %s, %g m: at %g and %g up, its wheels %g m off, %g m/s at most%s\n", kinds[i / 5], (double)moved, (double)(b.position.x - rested[i]), (double)up,
                (double)apart, (double)fastest[i], numbers[i] ? "" : ", not a number");
        PURR_CHECK(right);
    }
    purr_world_free(&w);
}
