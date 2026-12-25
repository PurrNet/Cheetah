#pragma once

#include <stdbool.h>

#include "purr/math.h"

// Purr's Color: red, green, blue and alpha from 0 to 1, as in Unity. Generated
// code uses the type and the constants below.

typedef struct purr_color {
    float r, g, b, a;
} purr_color;

// `a == b` in Purr: every channel, alpha too.
static inline bool purr_equal_color(const purr_color a, const purr_color b)
{
    return (a.r == b.r) & (a.g == b.g) & (a.b == b.b) & (a.a == b.a);
}

// Color.white and friends, with Unity's values.
#define PURR_COLOR_WHITE ((purr_color){1.0f, 1.0f, 1.0f, 1.0f})
#define PURR_COLOR_BLACK ((purr_color){0.0f, 0.0f, 0.0f, 1.0f})
#define PURR_COLOR_RED ((purr_color){1.0f, 0.0f, 0.0f, 1.0f})
#define PURR_COLOR_GREEN ((purr_color){0.0f, 1.0f, 0.0f, 1.0f})
#define PURR_COLOR_BLUE ((purr_color){0.0f, 0.0f, 1.0f, 1.0f})
#define PURR_COLOR_YELLOW ((purr_color){1.0f, 0.92156863f, 0.015686275f, 1.0f})
#define PURR_COLOR_CYAN ((purr_color){0.0f, 1.0f, 1.0f, 1.0f})
#define PURR_COLOR_MAGENTA ((purr_color){1.0f, 0.0f, 1.0f, 1.0f})
#define PURR_COLOR_GRAY ((purr_color){0.5f, 0.5f, 0.5f, 1.0f})
#define PURR_COLOR_CLEAR ((purr_color){0.0f, 0.0f, 0.0f, 0.0f})

// Color.none: no color, where one can be left out, like a shape's second
// color. It's no color to draw with: its alpha is under 0, and nothing shows.
#define PURR_COLOR_NONE ((purr_color){0.0f, 0.0f, 0.0f, -1.0f})

static inline bool purr_color_is_none(const purr_color c)
{
    return c.r == 0.0f && c.g == 0.0f && c.b == 0.0f && c.a == -1.0f;
}

// Purr's operators on colors: channel by channel, alpha too, and scaled by a
// number.
// color.WithAlpha(a): the color with that alpha, its red, green and blue as they are.
static inline purr_color purr_color_with_alpha(const purr_color c, const float alpha)
{
    return (purr_color){c.r, c.g, c.b, alpha};
}

// color.rgb: its red, green and blue as a float3.
static inline purr_float3 purr_color_rgb(const purr_color c) { return (purr_float3){c.r, c.g, c.b}; }

static inline purr_color purr_add_color(const purr_color a, const purr_color b)
{
    return (purr_color){a.r + b.r, a.g + b.g, a.b + b.b, a.a + b.a};
}

static inline purr_color purr_sub_color(const purr_color a, const purr_color b)
{
    return (purr_color){a.r - b.r, a.g - b.g, a.b - b.b, a.a - b.a};
}

static inline purr_color purr_mul_color(const purr_color a, const purr_color b)
{
    return (purr_color){a.r * b.r, a.g * b.g, a.b * b.b, a.a * b.a};
}

static inline purr_color purr_scale_color(const purr_color c, const float s)
{
    return (purr_color){c.r * s, c.g * s, c.b * s, c.a * s};
}

static inline purr_color purr_divs_color(const purr_color c, const float s)
{
    return (purr_color){c.r / s, c.g / s, c.b / s, c.a / s};
}

// Math's component-wise functions on colors: purr/math.h's on each channel,
// alpha too. A number beside a color is that number in every channel.
static inline purr_color purr_c_splat(const float s) { return (purr_color){s, s, s, s}; }

#define PURR_COLOR_MAP1(name)                                           \
    static inline purr_color purr_##name##_c(const purr_color a)        \
    {                                                                   \
        return (purr_color){purr_##name##_f(a.r), purr_##name##_f(a.g), \
                            purr_##name##_f(a.b), purr_##name##_f(a.a)}; \
    }

#define PURR_COLOR_MAP2(name)                                                         \
    static inline purr_color purr_##name##_c(const purr_color a, const purr_color b)  \
    {                                                                                 \
        return (purr_color){purr_##name##_f(a.r, b.r), purr_##name##_f(a.g, b.g),     \
                            purr_##name##_f(a.b, b.b), purr_##name##_f(a.a, b.a)};    \
    }

#define PURR_COLOR_MAP3(name)                                                                            \
    static inline purr_color purr_##name##_c(const purr_color a, const purr_color b, const purr_color c) \
    {                                                                                                    \
        return (purr_color){purr_##name##_f(a.r, b.r, c.r), purr_##name##_f(a.g, b.g, c.g),              \
                            purr_##name##_f(a.b, b.b, c.b), purr_##name##_f(a.a, b.a, c.a)};             \
    }

PURR_COLOR_MAP1(abs)
PURR_COLOR_MAP1(sign)
PURR_COLOR_MAP2(min)
PURR_COLOR_MAP2(max)
PURR_COLOR_MAP3(clamp)
PURR_COLOR_MAP1(floor)
PURR_COLOR_MAP1(ceil)
PURR_COLOR_MAP1(round)
PURR_COLOR_MAP1(trunc)
PURR_COLOR_MAP1(frac)
PURR_COLOR_MAP1(sqrt)
PURR_COLOR_MAP1(rsqrt)
PURR_COLOR_MAP1(saturate)
PURR_COLOR_MAP1(radians)
PURR_COLOR_MAP1(degrees)
PURR_COLOR_MAP1(sin)
PURR_COLOR_MAP1(cos)
PURR_COLOR_MAP1(tan)
PURR_COLOR_MAP1(asin)
PURR_COLOR_MAP1(acos)
PURR_COLOR_MAP1(atan)
PURR_COLOR_MAP2(atan2)
PURR_COLOR_MAP1(exp)
PURR_COLOR_MAP1(exp2)
PURR_COLOR_MAP1(log)
PURR_COLOR_MAP1(log2)
PURR_COLOR_MAP1(log10)
PURR_COLOR_MAP2(pow)
PURR_COLOR_MAP2(step)
PURR_COLOR_MAP3(lerp)
PURR_COLOR_MAP3(unlerp)
PURR_COLOR_MAP3(smoothstep)

#undef PURR_COLOR_MAP1
#undef PURR_COLOR_MAP2
#undef PURR_COLOR_MAP3

// Transfer RGB only: alpha is coverage, never display encoded.
static inline purr_color purr_tolinear_c(const purr_color c)
{
    return (purr_color){purr_tolinear_f(c.r), purr_tolinear_f(c.g), purr_tolinear_f(c.b), c.a};
}
static inline purr_color purr_todisplay_c(const purr_color c)
{
    return (purr_color){purr_todisplay_f(c.r), purr_todisplay_f(c.g), purr_todisplay_f(c.b), c.a};
}
