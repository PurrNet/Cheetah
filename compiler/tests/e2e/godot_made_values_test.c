// GDScript's colors from text or another color, turns between two directions and vectors by their order
// (godot/tests/lower/made_values.gd, lowered), run in a match: every answer is the one Godot gives for the same file,
// which godot/tests/lower_cases.gd holds made_values.answers to

#include "game.h"
#include <stdio.h>

#include "purr_test.h"

static purr_world w;

static const int expected[] = {
#include "../../../godot/tests/lower/made_values.answers"
};

PURR_TEST(godot_made_values_answers_as_godot)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    const int count = (int)(sizeof expected / sizeof expected[0]);
    PURR_CHECK(purr_list_count(w.Answers.said) == count);
    for (int i = 0; i < count && i < purr_list_count(w.Answers.said); i++)
    {
        const int said = *(const int *)purr_list_at(w.Answers.said, i, sizeof(int));
        if (said != expected[i]) printf("answer %d is %d, and Godot's is %d\n", i, said, expected[i]);
        PURR_CHECK(said == expected[i]);
    }
    purr_world_free(&w);
}
