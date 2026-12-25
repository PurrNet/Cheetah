#pragma once

// Pictures as PNG files' bytes, for the tests of the engine's PNG reader (purr/png.h) to read back. Only
// written, never read: 8 bits a channel, no alpha, no interlacing.

#include <stddef.h>
#include <stdint.h>

// The biggest picture it writes, each way.
#define PURR_PNG_MAX_SIDE 16384

// `width` by `height` pixels of 4 bytes each (red, green, blue, alpha), rows
// from the top, as a PNG file: `*size` bytes, which the caller frees. The
// picture is opaque: the alpha isn't written. NULL for a
// picture with no pixels, or with a side past PURR_PNG_MAX_SIDE.
uint8_t *purr_png_encode(const uint8_t *rgba, int width, int height, size_t *size);
