#pragma once

#include <stdio.h>

#include "purr/debug.h"
#include "purr/rows.h"

// What a physics package says of a shape or a joint it can't make: an error, once for each reason and kind of entity
// (purr_debug_error_once), that names the entity as the game's developer knows it (its own components, and where it
// is), says the number that's wrong and how to put it right. The reason is worked out only where something was refused,
// so what's made pays nothing for it. Box2D's and Box3D's bridges use it alike.

// "Crate at (1, 2, 3)", or "an object at (1, 2, 3)" for an entity with no component of the game's own
static inline void purr_refused_who(char *out, const size_t size, const char *words, const float *at, const int axes)
{
    const char *who = words && words[0] ? words : "an object";
    if (!at) snprintf(out, size, "%s", who);
    else if (axes == 2) snprintf(out, size, "%s at (%g, %g)", who, (double)at[0], (double)at[1]);
    else snprintf(out, size, "%s at (%g, %g, %g)", who, (double)at[0], (double)at[1], (double)at[2]);
}

// "purr: Box3D: the convex hull of Crate at (1, 2, 3) collides with nothing: <why>". `reason` tells one reason from
// another whatever numbers `why` has.
static inline void purr_refused_shape(const char *package, const char *shape, const char *words, const float *at, const int axes,
                                      const char *reason, const char *why)
{
    char who[256], key[512], text[1024];
    purr_refused_who(who, sizeof who, words, at, axes);
    snprintf(key, sizeof key, "%s %s of %s: %s", package, shape, words ? words : "", reason);
    snprintf(text, sizeof text, "purr: %s: the %s of %s collides with nothing: %s", package, shape, who, why);
    purr_debug_error_once(key, text);
}

// "purr: Box3D: the hinge between Frame at (0, 1, 0) and Door at (1, 1, 0) <what>": what's wrong with it, said whole
static inline void purr_refused_joint(const char *package, const char *joint, const char *words_a, const float *a, const char *words_b,
                                      const float *b, const int axes, const char *reason, const char *what)
{
    char first[256], second[256], key[640], text[1200];
    purr_refused_who(first, sizeof first, words_a, a, axes);
    purr_refused_who(second, sizeof second, words_b, b, axes);
    snprintf(key, sizeof key, "%s %s of %s and %s: %s", package, joint, words_a ? words_a : "", words_b ? words_b : "", reason);
    snprintf(text, sizeof text, "purr: %s: the %s between %s and %s %s", package, joint, first, second, what);
    purr_debug_error_once(key, text);
}

// The number a shape or a joint was refused for: its field's name, what it was, and what it may be. `name` NULL where it
// wasn't a number
enum {
    PURR_NUMBER_ANY,   // Any that's finite
    PURR_NUMBER_LEAST, // 0 or more
    PURR_NUMBER_OVER,  // More than 0
    PURR_NUMBER_PLACE, // Within a million of 0: a place, in units
    PURR_NUMBER_SPAN,  // 0 to a million
    PURR_NUMBER_SIZE,  // More than 0, to a million
    PURR_NUMBER_SHARE, // 0 to 1
    PURR_NUMBER_SCALE, // Any but 0
    PURR_NUMBER_TURN,  // Of a rotation that's all 0
    PURR_NUMBER_UNIT,  // Of a direction that isn't 1 long
};
typedef struct purr_refused_number {
    const char *name;
    float value;
    int may;
} purr_refused_number;

// Whether a number is one its shape or joint takes: neither NaN nor infinite, within 1e12 of 0, and as `may` says. The
// first that isn't is left in `wrong`.
static inline bool purr_refused_check(purr_refused_number *wrong, const float v, const int may, const char *name)
{
    bool good = v >= -1e12f && v <= 1e12f;
    if (may == PURR_NUMBER_LEAST) good = good && v >= 0;
    else if (may == PURR_NUMBER_OVER) good = good && v > 0;
    else if (may == PURR_NUMBER_PLACE) good = v >= -1e6f && v <= 1e6f;
    else if (may == PURR_NUMBER_SPAN) good = v >= 0 && v <= 1e6f;
    else if (may == PURR_NUMBER_SIZE) good = v > 0 && v <= 1e6f;
    else if (may == PURR_NUMBER_SHARE) good = v >= 0 && v <= 1;
    else if (may == PURR_NUMBER_SCALE) good = good && v != 0;
    if (good) return true;
    *wrong = (purr_refused_number){name, v, may};
    return false;
}

// "its hertz is -1. Set it to 0 or more"
static inline void purr_refused_number_words(char *out, const size_t size, const purr_refused_number *wrong)
{
    static const char *const may[] = {"a finite number", "0 or more", "more than 0", "a number within 1000000 of 0", "0 to 1000000",
                                      "more than 0, and at most 1000000", "0 to 1", "a number other than 0"};
    if (wrong->may == PURR_NUMBER_TURN) {
        snprintf(out, size, "its %s is 0, 0, 0, 0, which isn't a rotation. Set it to an identity one", wrong->name);
    } else if (wrong->may == PURR_NUMBER_UNIT) {
        snprintf(out, size, "its %s isn't 1 long. Normalize it", wrong->name);
    } else {
        snprintf(out, size, "its %s is %g. Set it to %s", wrong->name, (double)wrong->value, may[wrong->may]);
    }
}
