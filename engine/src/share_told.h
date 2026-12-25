#pragma once

// Between share.c, share_lines.c and share_text.c
#include <stddef.h>

#include "purr/share.h"

// share.c's: one more thing the tool is told, after all that is already waiting
void purr_share_tell(purr_share *x, purr_share_event event, const void *bytes, uint32_t size);

// share_text.c's: how long bytes are as base64 with no NUL, them written there with one, and the bytes of such a text,
// to free(), after `room` bytes of space
size_t purr_share_text_size(uint32_t size);
void purr_share_put_text(char *out, const uint8_t *bytes, uint32_t size);
uint8_t *purr_share_bytes_after(const char *text, uint32_t room, uint32_t *size);
