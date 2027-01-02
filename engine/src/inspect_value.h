#pragma once

// The inside of purr/inspect.h: a value in a packet, by its shape

#include <stdbool.h>
#include <stdint.h>

#include "purr/inspect.h"

// A packet, and the types of what's in it
typedef struct purr_inspect_source {
    const purr_layout *layout;
    const purr_shapes *shapes;
    const uint8_t *packet;
    uint32_t size;
    struct purr_packet_pairs *met; // What the value being gone through had so far: its own functions'
} purr_inspect_source;

void purr_inspect_put(purr_writer *w, const char *format, ...) __attribute__((format(printf, 2, 3)));

// The value of shape `t` at `v` as JSON (purr_inspect_get says how each is written)
void purr_inspect_value(purr_writer *w, const purr_inspect_source *s, const purr_embed_shape *t, const uint8_t *v);

// Each field of layout type `type`, `"name":value`, after `*between`
void purr_inspect_fields(purr_writer *w, const purr_inspect_source *s, int32_t type, const uint8_t *v, const char **between);

// Whether `va` in packet `a` and `vb` in `b` are the same value, bit for bit, its text and containers by what they hold
bool purr_inspect_same(const purr_inspect_source *a, const purr_inspect_source *b, const purr_embed_shape *t, const uint8_t *va,
                       const uint8_t *vb);
