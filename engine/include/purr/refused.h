#pragma once

#include <stdio.h>

#include "purr/debug.h"
#include "purr/rows.h"

// What a physics package says of a shape or a joint it can't make: an error, once for each reason and kind of entity
// (purr_debug_error_once), that names the entity as the game's developer knows it (its own components, and where it
// is), says the number that's wrong and how to put it right. The reason is worked out only where something was refused,
// so what's made pays nothing for it. Box2D's and Box3D's bridges use it alike. A parent the match can't give an entity
// is said the same way (purr_refused_parent, from the game's generated C).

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
    PURR_NUMBER_COUNT, // 1 to 1000, whole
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

// What a refused number may be, for "Set it to <...>"
static inline const char *purr_refused_may(const purr_refused_number *wrong)
{
    static const char *const may[] = {"a finite number", "0 or more", "more than 0", "a number within 1000000 of 0", "0 to 1000000",
                                      "more than 0, and at most 1000000", "0 to 1", "a number other than 0", "", "", "1 to 1000"};
    if (wrong->may == PURR_NUMBER_ANY && wrong->value - wrong->value == 0) return "a number within 1e+12 of 0"; // It's finite, and too large
    return may[wrong->may];
}

// A number as it reads on every platform: C's own words for one that isn't differ
static inline void purr_refused_value(char *out, const size_t size, const float value)
{
    if (value != value) snprintf(out, size, "NaN");
    else if (value - value != 0) snprintf(out, size, value > 0 ? "infinite" : "-infinite");
    else snprintf(out, size, "%g", (double)value);
}

// "its hertz is -1. Set it to 0 or more"
static inline void purr_refused_number_words(char *out, const size_t size, const purr_refused_number *wrong)
{
    if (wrong->may == PURR_NUMBER_TURN) {
        snprintf(out, size, "its %s is 0, 0, 0, 0, which isn't a rotation. Set it to an identity one", wrong->name);
    } else if (wrong->may == PURR_NUMBER_UNIT) {
        snprintf(out, size, "its %s isn't 1 long. Normalize it", wrong->name);
    } else {
        char value[32];
        purr_refused_value(value, sizeof value, wrong->value);
        snprintf(out, size, "its %s is %s. Set it to %s", wrong->name, value, purr_refused_may(wrong));
    }
}

// What code wrote into a body that it can't have: "purr: Box2D: the velocity of Car at (1, 2) is NaN, so it goes on as it
// went. Set it to a finite number". `instead` is what's done with the body, "so it ..."
static inline void purr_refused_body(const char *package, const char *words, const float *at, const int axes, const purr_refused_number *wrong,
                                     const char *instead)
{
    char who[256], key[512], value[32], text[1024];
    purr_refused_who(who, sizeof who, words, at, axes);
    purr_refused_value(value, sizeof value, wrong->value);
    snprintf(key, sizeof key, "%s body %s: %s", package, words ? words : "", wrong->name);
    snprintf(text, sizeof text, "purr: %s: the %s of %s is %s, %s. Set it to %s", package, wrong->name, who, value, instead, purr_refused_may(wrong));
    purr_debug_error_once(key, text);
}

// ...and into the world's own settings: "purr: Box2D: the gravity is NaN, so it stays as it was. Set it to a finite number"
static inline void purr_refused_world(const char *package, const purr_refused_number *wrong, const char *instead)
{
    char key[128], value[32], text[512];
    purr_refused_value(value, sizeof value, wrong->value);
    snprintf(key, sizeof key, "%s world: %s", package, wrong->name);
    snprintf(text, sizeof text, "purr: %s: the %s is %s, %s. Set it to %s", package, wrong->name, value, instead, purr_refused_may(wrong));
    purr_debug_error_once(key, text);
}

// A body a step could work no motion out for, with how many more there were in the same step: each stays where it was
static inline void purr_refused_lost(const char *package, const char *words, const float *at, const int axes, const int more)
{
    char who[256], key[512], others[64] = "", text[1024];
    purr_refused_who(who, sizeof who, words, at, axes);
    if (more > 0) snprintf(others, sizeof others, " and %d more", more);
    snprintf(key, sizeof key, "%s lost %s", package, words ? words : "");
    snprintf(text, sizeof text,
             "purr: %s: %s%s got a push too large to be a number, and stays where it was, at rest. Look for a joint whose two ends are very far "
             "apart, an impulse that's very large, or a mass that's almost 0",
             package, who, others);
    purr_debug_error_once(key, text);
}

// Why the match didn't give an entity the parent its code asked for (a SetParent, a Reparent or an attachment, in every
// engine)
enum {
    PURR_PARENT_OF_SCENE, // The child is a loaded scene's root
    PURR_PARENT_BELOW,    // The new parent is the child, or under it
    PURR_PARENT_NO_PLACE, // The child has no place to keep
    PURR_PARENT_FLAT,     // Its place in the world can't be kept under one with a scale of 0
};

// "purr: Shelf keeps the parent it had: Crate is under it. Move Crate out first", said once for each reason and pair of
// kinds. Both are there, and nothing in the match changed.
static inline void purr_refused_parent(const purr_entities *entities, const purr_entity child, const purr_entity parent, const int reason)
{
    const char *who = purr_entity_words(entities, child), *under = purr_entity_is_null(parent) ? "" : purr_entity_words(entities, parent);
    char key[512], why[640], text[1024];
    snprintf(key, sizeof key, "parent %d of %s: %s", reason, who, under);
    if (!under[0]) under = "the new parent";
    if (reason == PURR_PARENT_OF_SCENE) snprintf(why, sizeof why, "it's the root of a loaded scene, which can't be under another object");
    else if (reason == PURR_PARENT_BELOW && purr_entity_equal(child, parent)) snprintf(why, sizeof why, "an object can't be its own parent");
    else if (reason == PURR_PARENT_BELOW) snprintf(why, sizeof why, "%s is under it. Move %s out first", under, under);
    else if (reason == PURR_PARENT_NO_PLACE) snprintf(why, sizeof why, "it has no Transform, so there is no place in the world to keep. Keep the local place instead");
    else
        snprintf(why, sizeof why,
                 "%s, or something above it, has a scale of 0 or a place too large, so the object can't keep its place in the world under it. Give "
                 "it a scale other than 0, or keep the local place instead",
                 under);
    snprintf(text, sizeof text, "purr: %s keeps the parent it had: %s", who[0] ? who : "an object", why);
    purr_debug_error_once(key, text);
}

// Something the physics is sure of that isn't so: `condition`, one of its own assertions. The step or the query goes on
// with what it has, as in a build without them (purr build --distribution), where one that stopped would close the game,
// and the editor it's played in
static inline void purr_refused_fault(const char *package, const char *condition, const char *file, const int line)
{
    const char *name = file;
    for (const char *at = file; *at; at++) {
        if (*at == '/' || *at == '\\') name = at + 1;
    }
    char key[256], text[1024];
    snprintf(key, sizeof key, "%s fault %s:%d", package, name, line);
    snprintf(text, sizeof text,
             "purr: %s: a number got too large or too small to work with (%s, %s:%d), and the game goes on. Look for a body, a shape, a joint or a "
             "cast that's very large, very far away or almost 0 in size or mass. If there's none, please report it: "
             "https://github.com/PurrNet/Cheetah/issues",
             package, condition, name, line);
    purr_debug_error_once(key, text);
}
