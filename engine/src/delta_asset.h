#pragma once

#include "asset_store.h"

// Heap-only framing. Ordinary ECS regions retain the existing delta format.
void purr_delta_asset_region(purr_delta_writer *d, const void *now, uint32_t size,
    const void *base, uint32_t base_size, bool same, const purr_asset_origin *origin);
purr_page *purr_delta_asset_page(purr_delta_reader *d, uint32_t size, uint32_t page_size,
    uint32_t refs, purr_page *base, uint32_t base_size, bool share, purr_asset_origin *origin);

// Raw XOR+stride+runs byte region without purr_delta_begin's header or hash.
void purr_delta_put_raw_bytes(purr_delta_writer *d, const uint8_t *now, uint32_t size,
    const uint8_t *base, uint32_t base_size, uint32_t stride);
bool purr_delta_get_raw_bytes(purr_reader *r, uint8_t *out, uint32_t size,
    const uint8_t *base, uint32_t base_size);
