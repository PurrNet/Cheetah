#include "authenticator.h"

#if !defined(__wasm__) && !defined(__ANDROID__)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "beside.h"

#define ASKED 128u      // Proofs with the program at once: the rest wait in the gate
#define LINE 8192u      // The longest line of its that's an answer
#define STUCK 45.0      // Seconds with proofs asked and nothing answered, after which it's started again
#define STARTING 300.0  // ...and before its first answer, as an engine of a big project takes a while to load
#define FIRST_WAIT 0.5  // ...and how long until it's started again, doubling up to the most
#define MOST_WAIT 30.0
#define STEADY 60.0     // One that ran this long starts again as if for the first time

#define NO_PROGRAM "The server can't check players right now. Try again in a minute."
#define BROKE "The server couldn't check this player. Try again." // purr_embed_check_answer has a player host's

struct authenticator {
    beside program;
    bool running, answered; // Since it was started
    double started, again, wait, heard;
    uint64_t asked[ASKED];
    uint32_t count;
    char *out;              // Written to it as it takes it
    size_t out_size, out_at, out_room;
    char line[LINE];
    uint32_t line_size;
};

static bool start(authenticator *a)
{
    char why[256] = "";
    if (!beside_start(&a->program, why, sizeof why)) {
        fprintf(stderr, "purr: can't start the authenticator '%s' (%s), so no one can join. Check that it exists and that "
                        "this user can run it\n", a->program.program, why);
        return false;
    }
    a->running = true;
    a->answered = false;
    a->out_size = a->out_at = 0;
    a->line_size = 0;
    a->started = a->heard = 0.0;
    return true;
}

// --- The lines

static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static void put(authenticator *a, const char *text, const size_t size)
{
    if (a->out_size + size > a->out_room) {
        size_t room = a->out_room ? a->out_room : 1u << 14;
        while (room < a->out_size + size) room *= 2u;
        char *grown = realloc(a->out, room);
        if (!grown) abort();
        a->out = grown;
        a->out_room = room;
    }
    memcpy(a->out + a->out_size, text, size);
    a->out_size += size;
}

static void ask(authenticator *a, const purr_gate_check *c)
{
    char head[48];
    put(a, head, (size_t)snprintf(head, sizeof head, "check %llu ", (unsigned long long)c->id));
    for (uint32_t i = 0; i < c->size; i += 3u) {
        const uint32_t left = c->size - i;
        const uint32_t v = (uint32_t)c->proof[i] << 16 | (left > 1u ? (uint32_t)c->proof[i + 1u] << 8 : 0u)
                         | (left > 2u ? (uint32_t)c->proof[i + 2u] : 0u);
        put(a, (const char[4]){digits[v >> 18], digits[v >> 12 & 63u], left > 1u ? digits[v >> 6 & 63u] : '=',
                               left > 2u ? digits[v & 63u] : '='}, 4);
    }
    put(a, "\n", 1);
    a->asked[a->count++] = c->id;
}

// Base64 read over itself: its bytes, or SIZE_MAX
static size_t decode(char *text)
{
    size_t n = 0, size = strlen(text);
    if (size % 4u) return SIZE_MAX;
    while (size && text[size - 1u] == '=') size--;
    uint32_t v = 0, bits = 0;
    for (size_t i = 0; i < size; i++) {
        const char *d = memchr(digits, text[i], 64);
        if (!d) return SIZE_MAX;
        v = (v << 6 | (uint32_t)(d - digits)) & 0xFFFFFFu;
        bits += 6u;
        if (bits < 8u) continue;
        bits -= 8u;
        text[n++] = (char)(v >> bits);
    }
    return n;
}

static bool answered(authenticator *a, purr_gate *gate)
{
    if (strncmp(a->line, BESIDE_ANSWER, sizeof BESIDE_ANSWER - 1u) != 0) return false;
    char *verb = a->line + sizeof BESIDE_ANSWER - 1u, *number = strchr(verb, ' ');
    if (strcmp(verb, BESIDE_READY) == 0) return true;
    if (!number) return false;
    *number++ = 0;
    char *end;
    const uint64_t id = strtoull(number, &end, 10);
    const bool accept = strcmp(verb, "accept") == 0, deny = strcmp(verb, "deny") == 0, fail = strcmp(verb, "fail") == 0;
    if (end == number || *end != ' ' || !(accept || deny || fail)) {
        verb[strlen(verb)] = ' ';
        return false;
    }
    char *text = end + 1;
    const size_t size = decode(text);
    uint32_t at = 0;
    while (at < a->count && a->asked[at] != id) at++;
    if (at == a->count) return true; // Asked of the one before it, which ended
    a->asked[at] = a->asked[--a->count];
    if (size == SIZE_MAX || (accept && !size)) {
        fprintf(stderr, "purr: the authenticator gave an invalid answer for check %llu, so the player was refused. Answer '" BESIDE_ANSWER
                        "accept <id> <account in base64>', '" BESIDE_ANSWER "deny <id> <message in base64>', or '" BESIDE_ANSWER
                        "fail <id> ' for a check that broke\n", (unsigned long long)id);
        purr_gate_answer(gate, id, NULL, 0, BROKE);
        return true;
    }
    if (fail) {
        purr_gate_answer(gate, id, NULL, 0, BROKE);
        return true;
    }
    if (!accept) text[size] = 0;
    purr_gate_answer(gate, id, accept ? text : NULL, accept ? (uint32_t)size : 0u, accept ? NULL : text);
    return true;
}

static void read_lines(authenticator *a, purr_gate *gate, const double now)
{
    char data[4096];
    for (size_t n; (n = beside_read(&a->program, data, sizeof data)) > 0;) {
        for (size_t i = 0; i < n; i++) {
            if (data[i] == '\r') continue;
            const bool end = data[i] == '\n';
            if (!end) a->line[a->line_size++] = data[i];
            if (!end && a->line_size < LINE - 1u) continue;
            a->line[a->line_size] = 0;
            a->line_size = 0;
            if (answered(a, gate)) {
                a->heard = now;
                a->answered = true;
            }
            else fprintf(stderr, "%s\n", a->line); // The game's own output
        }
    }
}

// --- Its turns

authenticator *authenticator_start(const char *command, const char *beside)
{
    authenticator *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    if (!beside_name(&a->program, command, beside, NULL)) {
        if (command) fputs("purr: --authenticator needs the command that checks players, with its arguments: "
                           "--authenticator \"node auth.js\"\n", stderr);
        else fprintf(stderr, "purr: %s doesn't name a program that checks players. Build the server again\n", beside);
        authenticator_stop(a);
        return NULL;
    }
    if (!start(a)) {
        authenticator_stop(a);
        return NULL;
    }
    return a;
}

void authenticator_update(authenticator *a, purr_gate *gate, const double now)
{
    if (a->running) {
        if (!a->started) a->started = a->heard = now;
        if (!a->count) a->heard = now;
        const bool over = beside_ended(&a->program), stuck = !over && now - a->heard > (a->answered ? STUCK : STARTING);
        read_lines(a, gate, now); // What it said before it ended is heard
        if (!over && !stuck) {
            purr_gate_check check;
            while (a->count < ASKED && purr_gate_next(gate, &check)) ask(a, &check);
            for (size_t n; a->out_at < a->out_size && (n = beside_write(&a->program, a->out + a->out_at, a->out_size - a->out_at)) > 0;) a->out_at += n;
            if (a->out_at == a->out_size) a->out_at = a->out_size = 0;
            return;
        }
        a->wait = now - a->started > STEADY || !a->wait ? FIRST_WAIT : a->wait * 2.0 < MOST_WAIT ? a->wait * 2.0 : MOST_WAIT;
        fprintf(stderr, "purr: the authenticator %s. It restarts in %g seconds, and no one can join until then. Its output above "
                        "says why\n", over ? "ended" : "stopped answering", a->wait);
        beside_forget(&a->program, stuck);
        a->running = false;
        a->again = now + a->wait;
        for (uint32_t i = 0; i < a->count; i++) purr_gate_answer(gate, a->asked[i], NULL, 0, NO_PROGRAM);
        a->count = 0;
    }
    purr_gate_check check;
    while (purr_gate_next(gate, &check)) purr_gate_answer(gate, check.id, NULL, 0, NO_PROGRAM);
    if (now >= a->again && !start(a)) {
        a->wait = a->wait * 2.0 < MOST_WAIT ? a->wait * 2.0 : MOST_WAIT;
        a->again = now + a->wait;
    }
}

void authenticator_stop(authenticator *a)
{
    if (!a) return;
    if (a->running) beside_stop(&a->program);
    beside_free(&a->program);
    if (a->out) memset(a->out, 0, a->out_room); // Players' proofs
    free(a->out);
    free(a);
}

#endif
