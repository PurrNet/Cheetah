#pragma once

// What a test's views show. A view draws nothing: the engine a game runs in shows it, and a view hands that engine
// what to show through C, or leaves it in local state. These functions are that C for the tests. Each call is
// written down, in the order the views made them, for the test to read after the frame.
//
// A fixture declares the ones its views call, and its test includes this file after game.h:
//
//     extern void ShowCircle(float2 center, float radius, Color color);
//     extern void ShowRect(float2 center, float2 size, Color color);
//     extern void ShowWireCircle(float2 center, float radius, Color color);
//     extern void ShowWireRect(float2 center, float2 size, Color color);
//     extern void ShowLine(float2 from, float2 to, Color color);
//     extern void ShowText(string text, float2 position, float size, Color color);
//     extern void ShowClear(Color color);
//     extern void ShowCamera(float2 center, float size);

#include <stdint.h>
#include <string.h>

typedef enum {
    SHOWN_CIRCLE,
    SHOWN_RECT,
    SHOWN_WIRE_CIRCLE,
    SHOWN_WIRE_RECT,
    SHOWN_LINE,
    SHOWN_TEXT,
    SHOWN_CLEAR,
    SHOWN_CAMERA,
} shown_kind;

typedef struct {
    shown_kind kind;
    purr_float2 a;    // A circle's or a rect's center, a line's start, a text's position, a camera's center
    purr_float2 b;    // A rect's size, a line's end. A circle's radius, a text's size and a camera's are its x
    purr_color color; // Nothing for a camera
    char text[96];    // A text's, cut to what fits
} shown_call;

#define SHOWN_MOST 4096u

static shown_call shown[SHOWN_MOST]; // The calls since shown_reset, the first SHOWN_MOST of them
static uint32_t shown_count;         // How many there were: past SHOWN_MOST when some were dropped

// Before a frame: nothing shown yet.
static inline void shown_reset(void)
{
    shown_count = 0;
}

static inline shown_call *shown_next(const shown_kind kind, const purr_float2 a, const purr_float2 b, const purr_color color)
{
    static shown_call dropped;
    shown_call *call = shown_count < SHOWN_MOST ? &shown[shown_count] : &dropped;
    shown_count++;
    *call = (shown_call){.kind = kind, .a = a, .b = b, .color = color};
    return call;
}

// How many calls of `kind` there were.
static inline uint32_t shown_of(const shown_kind kind)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < shown_count && i < SHOWN_MOST; i++) n += shown[i].kind == kind;
    return n;
}

// The first call of `kind` whose `a.x` is x, or NULL.
static inline const shown_call *shown_at(const shown_kind kind, const float x)
{
    for (uint32_t i = 0; i < shown_count && i < SHOWN_MOST; i++) {
        if (shown[i].kind == kind && shown[i].a.x == x) return &shown[i];
    }
    return NULL;
}

void ShowCircle(const purr_float2 center, const float radius, const purr_color color)
{
    shown_next(SHOWN_CIRCLE, center, (purr_float2){radius, 0.0f}, color);
}

void ShowRect(const purr_float2 center, const purr_float2 size, const purr_color color)
{
    shown_next(SHOWN_RECT, center, size, color);
}

void ShowWireCircle(const purr_float2 center, const float radius, const purr_color color)
{
    shown_next(SHOWN_WIRE_CIRCLE, center, (purr_float2){radius, 0.0f}, color);
}

void ShowWireRect(const purr_float2 center, const purr_float2 size, const purr_color color)
{
    shown_next(SHOWN_WIRE_RECT, center, size, color);
}

void ShowLine(const purr_float2 from, const purr_float2 to, const purr_color color)
{
    shown_next(SHOWN_LINE, from, to, color);
}

void ShowText(const char *text, const purr_float2 position, const float size, const purr_color color)
{
    shown_call *call = shown_next(SHOWN_TEXT, position, (purr_float2){size, 0.0f}, color);
    strncpy(call->text, text ? text : "", sizeof call->text - 1);
}

void ShowClear(const purr_color color)
{
    shown_next(SHOWN_CLEAR, (purr_float2){0.0f, 0.0f}, (purr_float2){0.0f, 0.0f}, color);
}

void ShowCamera(const purr_float2 center, const float size)
{
    shown_next(SHOWN_CAMERA, center, (purr_float2){size, 0.0f}, (purr_color){0.0f, 0.0f, 0.0f, 0.0f});
}
