// What purr/share.h's events and words are as lines of text, between a match and its tool's program
#include <stdlib.h>
#include <string.h>

#include "share_told.h"

// ---- What the tool is told ----

const char *purr_share_next_line(purr_share *x)
{
    static char *line; // One match a program: until the next call
    free(line);
    line = NULL;
    const uint8_t *bytes = NULL;
    uint32_t size = 0;
    const purr_share_event event = purr_share_next(x, &bytes, &size);
    static const char *const names[] = {
        [PURR_SHARE_HOLD] = "hold", [PURR_SHARE_RELEASE] = "release", [PURR_SHARE_ASK] = "ask", [PURR_SHARE_BUILD] = "build",
        [PURR_SHARE_SWAP] = "swap", [PURR_SHARE_DROP] = "drop", [PURR_SHARE_NOTE] = "note", [PURR_SHARE_WARN] = "warn",
        [PURR_SHARE_RUNS] = "runs", [PURR_SHARE_SAID] = "said",
    };
    if (!event) return NULL;
    const char *name = names[event];
    const size_t head = strlen(name);
    line = malloc(head + 2u + (event == PURR_SHARE_BUILD ? size + 1u + purr_share_text_size(size) : size + 8u) + 1u);
    if (!line) return NULL;
    memcpy(line, name, head);
    char *out = line + head;
    *out = '\0';
    if (event == PURR_SHARE_BUILD) {
        *out++ = '\t';
        memcpy(out, bytes, PURR_SHARE_IDENTITY);
        out += PURR_SHARE_IDENTITY;
        *out++ = '\t';
        purr_share_put_text(out, bytes + PURR_SHARE_IDENTITY, size - PURR_SHARE_IDENTITY);
    } else if (event == PURR_SHARE_HOLD) {
        *out++ = '\t';
        memcpy(out, bytes, PURR_SHARE_IDENTITY);
        const char whose = (char)bytes[PURR_SHARE_IDENTITY];
        strcpy(out + PURR_SHARE_IDENTITY, whose == PURR_SHARE_ROOM ? "\troom" : whose == PURR_SHARE_HOST ? "\thost" : "\tguest");
    } else if (size) {
        *out++ = '\t';
        for (uint32_t i = 0; i < size; i++) *out++ = bytes[i] == '\n' ? '\v' : bytes[i] == '\t' || !bytes[i] || bytes[i] == '\r' ? ' ' : (char)bytes[i];
        *out = '\0';
    }
    return line;
}

// ---- What it says ----

// The rest of `line` after `name` and a tab, or at its end: NULL where it starts otherwise
static const char *after(const char *line, const char *name)
{
    const size_t size = strlen(name);
    if (strncmp(line, name, size) != 0) return NULL;
    return line[size] == '\t' ? line + size + 1u : line[size] ? NULL : line + size;
}

static bool is_identity(const char *text, const char end)
{
    for (uint32_t i = 0; i < PURR_SHARE_IDENTITY; i++)
        if (!((text[i] >= '0' && text[i] <= '9') || (text[i] >= 'a' && text[i] <= 'f'))) return false;
    return text[PURR_SHARE_IDENTITY] == end;
}

bool purr_share_take_line(purr_share *x, const char *line)
{
    const char *said = after(line, "say"), *rest;
    if (!said) return false;
    if (strcmp(said, "accept") == 0) purr_share_say(x, PURR_SHARE_ACCEPT, NULL, 0);
    else if (strcmp(said, "decline") == 0) purr_share_say(x, PURR_SHARE_DECLINE, NULL, 0);
    else if (strcmp(said, "applied") == 0) purr_share_say(x, PURR_SHARE_APPLIED, NULL, 0);
    else if ((rest = after(said, "failed")) != NULL) {
        purr_share_say(x, PURR_SHARE_FAILED, (const uint8_t *)rest, (uint32_t)strlen(rest));
    } else if ((rest = after(said, "ready")) != NULL) {
        if (!is_identity(rest, '\0')) return false;
        purr_share_say(x, PURR_SHARE_READY, (const uint8_t *)rest, PURR_SHARE_IDENTITY);
    } else if ((rest = after(said, "offer")) != NULL) {
        const uint32_t head = 2u * PURR_SHARE_IDENTITY;
        if (!is_identity(rest, '\t') || !is_identity(rest + PURR_SHARE_IDENTITY + 1u, '\t')) return false;
        uint32_t size = 0;
        uint8_t *edit = purr_share_bytes_after(rest + head + 2u, head, &size);
        if (!edit) return false;
        memcpy(edit, rest, PURR_SHARE_IDENTITY);
        memcpy(edit + PURR_SHARE_IDENTITY, rest + PURR_SHARE_IDENTITY + 1u, PURR_SHARE_IDENTITY);
        purr_share_tell(x, PURR_SHARE_SAID, purr_share_say(x, PURR_SHARE_OFFER, edit, head + size) ? "1" : "0", 1u);
        free(edit);
    } else {
        return false;
    }
    return true;
}
