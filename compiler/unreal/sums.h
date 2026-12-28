#pragma once

// Unreal's own math that Purr's Math has no function for, or another rule for, and what FString
// does that Purr's string doesn't

#include "../src/common.h"

typedef struct unreal_sum {
    // What it's called on: "FMath", "FVector::" for a static of a vector's, "FVector." for a method of one
    const char *of, *name;
    // A letter a value: f a float, e a float or a double as it is one, v an FVector, w an FVector2D, x an FVector4, p an FIntPoint, k an FIntVector, q a rotation, n any number, t any number or vector, which
    // is what the t's after it are too. What follows a comma may be left out, and is then what `unsaid` has
    const char *takes, *unsaid;
    char gives; // ...in the same letters, b a bool, i an int32, j an int32 or of a double an int64, s an FString. n and t: the widest of those it took
    const char *form; // Purr, $0 its first value, $s what it's called on
} unreal_sum;

typedef struct unreal_sums {
    unsigned long long bits[4];
} unreal_sums;

const unreal_sum *unreal_sum_of(str of, str name);
// Marks in `written`, which has a flag for each, the functions `form` calls and those they call
void unreal_sum_need(const char *form, unreal_sums *written);
// The code of the nth function `written` marks, NULL past the last
const char *unreal_sum_code(const unreal_sums *written, int nth);
