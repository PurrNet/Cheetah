#pragma once

#include <stdbool.h>

#include "purr/math.h"

// A rectangle: its corner and its size. Purr's `Rect` is the same.
typedef struct purr_rect {
    float x, y, width, height;
} purr_rect;

// rect.MoveInside(bounds): the rect moved, not resized, as little as it takes
// to be inside `bounds`: a popup kept on the screen. Where it's wider or
// taller than `bounds`, its left or top edge is at theirs. A number that
// isn't one counts as 0.
static inline float purr_rect_inside_axis(float at, float size, float from, float room)
{
    at = at == at ? at : 0.0f;
    size = size == size && size > 0.0f ? size : 0.0f;
    from = from == from ? from : 0.0f;
    room = room == room && room > 0.0f ? room : 0.0f;
    if (at + size > from + room) at = from + room - size;
    return at < from ? from : at;
}

static inline purr_rect purr_rect_move_inside(const purr_rect r, const purr_rect bounds)
{
    return (purr_rect){purr_rect_inside_axis(r.x, r.width, bounds.x, bounds.width),
                       purr_rect_inside_axis(r.y, r.height, bounds.y, bounds.height), r.width, r.height};
}

// rect.position, rect.size and rect.center: its top left corner, its width and height, and its middle.
static inline purr_float2 purr_rect_position(const purr_rect r) { return (purr_float2){r.x, r.y}; }
static inline purr_float2 purr_rect_size(const purr_rect r) { return (purr_float2){r.width, r.height}; }
static inline purr_float2 purr_rect_center(const purr_rect r)
{
    return (purr_float2){r.x + r.width * 0.5f, r.y + r.height * 0.5f};
}

// rect.Contains(point): whether the point is in it, its left and top edges in and its right and bottom ones
// out, as Unity's, so rects side by side share no point. A number that isn't one is in nothing.
static inline bool purr_rect_contains(const purr_rect r, const purr_float2 point)
{
    return point.x >= r.x && point.x < r.x + r.width && point.y >= r.y && point.y < r.y + r.height;
}

// rect.Inset(amount): the rect with every edge moved in by `amount`, out by one under 0, about the same
// middle. One too small for it is left with no width or height at its middle, never a negative one.
static inline purr_rect purr_rect_inset(const purr_rect r, const float amount)
{
    const float in = amount == amount ? amount : 0.0f;
    const float width = r.width - in * 2.0f > 0.0f ? r.width - in * 2.0f : 0.0f;
    const float height = r.height - in * 2.0f > 0.0f ? r.height - in * 2.0f : 0.0f;
    return (purr_rect){r.x + (r.width - width) * 0.5f, r.y + (r.height - height) * 0.5f, width, height};
}
