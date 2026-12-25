// Bytes as base64, and back (purr/share.h). By itself, for `purr edits`, which has no match in it
#include <stdlib.h>
#include <string.h>

#include "share_told.h"

static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

size_t purr_share_text_size(const uint32_t size) { return ((size_t)size + 2u) / 3u * 4u; }

void purr_share_put_text(char *out, const uint8_t *bytes, const uint32_t size)
{
    for (uint32_t i = 0; i < size; i += 3u) {
        const uint32_t left = size - i;
        const uint32_t three = (uint32_t)bytes[i] << 16 | (left > 1u ? (uint32_t)bytes[i + 1u] << 8 : 0u) | (left > 2u ? bytes[i + 2u] : 0u);
        *out++ = digits[three >> 18];
        *out++ = digits[three >> 12 & 63u];
        *out++ = left > 1u ? digits[three >> 6 & 63u] : '=';
        *out++ = left > 2u ? digits[three & 63u] : '=';
    }
    *out = '\0';
}

char *purr_share_text_of(const uint8_t *bytes, const uint32_t size)
{
    char *text = malloc(purr_share_text_size(size) + 1u);
    if (text) purr_share_put_text(text, bytes, size);
    return text;
}

static int digit_of(const char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    return c == '+' ? 62 : c == '/' ? 63 : -1;
}

uint8_t *purr_share_bytes_after(const char *text, const uint32_t room, uint32_t *size)
{
    size_t length = strlen(text);
    if (length % 4u || length > (size_t)PURR_SHARE_BYTES * 2u) return NULL;
    if (length && text[length - 1u] == '=') length--;
    if (length && text[length - 1u] == '=') length--;
    const size_t made = length * 3u / 4u;
    uint8_t *bytes = malloc(room + made + 1u);
    if (!bytes) return NULL;
    uint32_t held = 0, bits = 0;
    size_t at = room;
    for (size_t i = 0; i < length; i++) {
        const int digit = digit_of(text[i]);
        if (digit < 0) {
            free(bytes);
            return NULL;
        }
        held = held << 6 | (uint32_t)digit;
        bits += 6u;
        if (bits < 8u) continue;
        bits -= 8u;
        bytes[at++] = (uint8_t)(held >> bits);
    }
    *size = (uint32_t)(at - room);
    return bytes;
}

uint8_t *purr_share_bytes_of(const char *text, uint32_t *size) { return purr_share_bytes_after(text, 0u, size); }
