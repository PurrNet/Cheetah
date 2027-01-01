#include "purr/text.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/list.h"
#include "purr/pack.h"
#include "purr/time.h"

// ---------------------------------------------------------------------------
// The scratch area: a stack of bytes, one per thread, in pieces (see
// purr/text.h).
//
// What's in it is addressed by offsets (purr_text, purr_list), so the area
// can't move what it holds, and it grows by adding a piece instead: memory of
// its own, a whole number of slots of PURR_SCRATCH_BYTES, which takes the
// offsets from the next slot's start, and is as big as what it's made for
// needs, so a list or a text of any size is in one piece, side by side. The
// table of slots grows as the pieces need it to. The offsets a piece skips at
// the end of the one before are never used. The area starts with a piece of one slot, which stays, as
// the area did when it was one allocation; the others go when the area goes
// back to a mark from before them, but the biggest of those let go at once is
// kept as a spare for the next piece (up to SPARE_SLOTS), so code that makes
// something big for each entity doesn't allocate it each time. A spare nothing
// took for SPARE_IDLE_NS goes too (purr_scratch_trim), so a thread that made
// something big once doesn't keep its memory from the rest. A piece made
// of the spare only takes the slots asked for, so where things go depends on
// what was made since the mark, never on what came and went before.

PURR_THREAD_LOCAL char **purr_scratch_slots;
PURR_THREAD_LOCAL char *purr_pack_memory; // Set by purr_pack_use (pack_load.c)
PURR_THREAD_LOCAL uint64_t purr_scratch_top;   // The top of the stack: an offset (purr/text.h)
PURR_THREAD_LOCAL bool purr_scratch_rows;
PURR_THREAD_LOCAL uint32_t purr_scratch_moves; // Resets to a mark so far (purr/text.h)
typedef struct scratch_piece {
    uint64_t start; // Its first offset: a slot's start
    uint64_t slots; // The slots it takes
    uint64_t room;  // The slots its memory has: as many or more
    char *memory;
} scratch_piece;

#define SPARE_SLOTS 64u // The biggest piece kept as a spare: 64 MiB
#define SPARE_IDLE_NS 1000000000u // A spare nothing took for this long goes: a second

// Grouped in one thread-local struct so scratch resets and growth pay one TLS
// lookup per call instead of one per field in shared-library builds.
typedef struct scratch_state {
    uint64_t end;         // Where the piece the top is in ends: no room past it
    uint64_t slot_room;   // The slots purr_scratch_slots has room for
    scratch_piece *pieces; // In order, the first at offset 0
    uint32_t piece_count;
    uint32_t piece_room;
    uint32_t empties;     // Times the area went back to empty with a spare, for purr_scratch_trim
    scratch_piece spare;  // Let go, kept for the next piece; `memory` NULL for none
    uint64_t spare_since; // When it was let go (purr_time_now_ns)
} scratch_state;

static PURR_THREAD_LOCAL scratch_state local_scratch;

bool purr_scratch_trim(const uint64_t idle_ns)
{
    scratch_state *const st = &local_scratch;
    if (!st->spare.memory) return false;
    if (idle_ns && purr_time_now_ns() - st->spare_since < idle_ns) return true;
    free(st->spare.memory);
    st->spare.memory = NULL;
    return false;
}

static void map_piece(scratch_state *const st, const scratch_piece *p, const bool mapped)
{
    const uint64_t first = p->start >> PURR_SCRATCH_SHIFT;
    if (mapped && first + p->slots > st->slot_room) { // Only this thread reads its table, so it can move
        uint64_t room = st->slot_room ? st->slot_room : 64u;
        while (room < first + p->slots) room *= 2u;
        if (room > SIZE_MAX / sizeof *purr_scratch_slots) purr_out_of_memory();
        purr_scratch_slots = purr_realloc(purr_scratch_slots, (size_t)st->slot_room * sizeof *purr_scratch_slots,
                                          (size_t)room * sizeof *purr_scratch_slots);
        memset(purr_scratch_slots + st->slot_room, 0, (size_t)(room - st->slot_room) * sizeof *purr_scratch_slots);
        st->slot_room = room;
    }
    for (uint64_t k = 0; k < p->slots; k++) {
        purr_scratch_slots[first + k] = mapped ? p->memory + ((size_t)k << PURR_SCRATCH_SHIFT) : NULL;
    }
}

#ifdef PURR_SCRATCH_CHECKS
// What was made since `mark` is another's from here on, or no memory at all: nothing may say that it read it still
static void overwrite_scratch(const uint64_t mark)
{
    for (uint32_t i = 0; i < local_scratch.piece_count; i++) {
        const scratch_piece *p = &local_scratch.pieces[i];
        const uint64_t from = mark > p->start ? mark - p->start : 0u, made = purr_scratch_top > p->start ? purr_scratch_top - p->start : 0u;
        const uint64_t end = made < p->slots << PURR_SCRATCH_SHIFT ? made : p->slots << PURR_SCRATCH_SHIFT;
        if (from < end) memset(p->memory + from, 0xA5, (size_t)(end - from));
    }
}
#endif

void purr_scratch_reset_to(const uint64_t mark)
{
    if (mark >= purr_scratch_top) return;
#ifdef PURR_SCRATCH_CHECKS
    overwrite_scratch(mark);
#endif
    purr_scratch_top = mark;
    purr_scratch_moves++; // Where a scratch list was may be another's, or no memory: a cache of one is out of date
    scratch_state *const st = &local_scratch;
    if (st->piece_count > 1 && st->pieces[st->piece_count - 1u].start >= mark) { // Pieces go: the biggest is the next spare
        free(st->spare.memory);
        st->spare.memory = NULL;
        while (st->piece_count > 1 && st->pieces[st->piece_count - 1u].start >= mark) {
            const scratch_piece p = st->pieces[--st->piece_count];
            map_piece(st, &p, false);
            if (p.room <= SPARE_SLOTS && (!st->spare.memory || p.room > st->spare.room)) {
                free(st->spare.memory);
                st->spare = p;
            } else {
                free(p.memory);
            }
        }
#ifndef PURR_REPLAY_REACTOR
        if (st->spare.memory) st->spare_since = purr_time_now_ns();
#endif
    } else if (!mark && st->spare.memory && ++st->empties % 256u == 0) { // Now and then, not at every row
#ifdef PURR_REPLAY_REACTOR
        purr_scratch_trim(0); // No wall clock. Reclaim at the periodic check.
#else
        purr_scratch_trim(SPARE_IDLE_NS);
#endif
    }
    const scratch_piece *top = &st->pieces[st->piece_count - 1u]; // Which the mark is in: the one after it started where it ends
    st->end = top->start + (top->slots << PURR_SCRATCH_SHIFT);
}

void purr_scratch_free(void)
{
    scratch_state *const st = &local_scratch;
    for (uint32_t i = 0; i < st->piece_count; i++) {
        map_piece(st, &st->pieces[i], false);
        free(st->pieces[i].memory);
    }
    free(st->pieces);
    st->pieces = NULL;
    st->piece_count = 0;
    st->piece_room = 0;
    free(st->spare.memory);
    st->spare.memory = NULL;
    free(purr_scratch_slots);
    purr_scratch_slots = NULL;
    purr_scratch_moves++;
    st->slot_room = 0;
    purr_scratch_top = 0;
    st->end = 0;
}

void purr_scratch_borrow(const purr_scratch_cache cache)
{
    scratch_state *const st = &local_scratch;
    st->spare = (scratch_piece){.memory = cache.memory, .room = cache.slots};
    st->spare_since = purr_time_now_ns();
}

purr_scratch_cache purr_scratch_return(void)
{
    purr_scratch_reset(0);
    // The first allocation can itself be a large list. Keep the larger of
    // it and the spare, subject to the same limit as the normal scratch area.
    scratch_state *const st = &local_scratch;
    scratch_piece *keep = &st->spare;
    if (st->piece_count && st->pieces[0].room <= SPARE_SLOTS && (!st->spare.memory || st->pieces[0].room > st->spare.room))
        keep = &st->pieces[0];
    const purr_scratch_cache cache = {keep->memory, keep->room};
    keep->memory = NULL;
    purr_scratch_free();
    return cache;
}

// Ends the program: `what` of `bytes` bytes can't go in the scratch area, as
// its offsets are used up, or there's no memory for it after `waited` ms
// (purr_memory_wait).
static _Noreturn void scratch_full(const char *what, const uint64_t bytes, const bool offsets, const uint32_t waited)
{
    char said[512];
    snprintf(said, sizeof said,
             "can't fit %s of %llu bytes in scratch memory, which already holds %llu bytes on this thread. Temporary text, lists "
             "and grids stay there until their system, view or handler ends",
             what, (unsigned long long)bytes, (unsigned long long)purr_scratch_top);
    if (!offsets) purr_memory_ran_out(said, waited);
    fprintf(stderr, "purr: out of memory: %s\n", said);
    abort();
}

// A piece with room for `bytes` bytes, from the slot after the top piece's
// last on, and the top of the stack moved to its start.
static void add_piece(scratch_state *const st, const uint64_t bytes, const char *what)
{
    const uint64_t start = st->end; // A slot's start: pieces are whole slots
    const uint64_t slots = (bytes + PURR_SCRATCH_BYTES - 1u) >> PURR_SCRATCH_SHIFT;
    // Memory runs out first: the pack (purr/pack.h) has the offsets from PURR_PACK_BASE on, and size_t is a
    // piece's size
    if (slots > (PURR_PACK_BASE - start) >> PURR_SCRATCH_SHIFT || slots > SIZE_MAX >> PURR_SCRATCH_SHIFT) {
        scratch_full(what, bytes, true, 0);
    }
    scratch_piece p = {start, slots, slots, NULL};
    if (st->spare.memory && st->spare.room >= slots) {
        p.room = st->spare.room;
        p.memory = st->spare.memory;
    } else {
        free(st->spare.memory);
        st->spare.memory = NULL;
        const size_t size = (size_t)slots << PURR_SCRATCH_SHIFT;
        uint32_t waited = 0; // Where the system has none for a moment, it waits for it
        while (!(p.memory = malloc(size))) if (!purr_memory_wait(size, &waited)) scratch_full(what, bytes, false, waited);
        purr_memory_waited(size, waited);
        purr_memory_sync(); // Before anything touches it (see purr/page.h)
    }
    st->spare.memory = NULL;
    if (st->piece_count == st->piece_room) {
        const uint32_t room = st->piece_room ? st->piece_room * 2u : 8u;
        st->pieces = purr_realloc(st->pieces, st->piece_room * sizeof *st->pieces, room * sizeof *st->pieces);
        st->piece_room = room;
    }
    st->pieces[st->piece_count++] = p;
    map_piece(st, &p, true);
    purr_scratch_top = p.start;
    st->end = p.start + (p.slots << PURR_SCRATCH_SHIFT);
}

// Room for `bytes` bytes (one at least), at an offset that's a multiple of
// `align` (a power of two): the offset. `what` is for when there's none.
static uint64_t scratch_take(const uint64_t bytes, const uint32_t align, const char *what)
{
    scratch_state *const st = &local_scratch;
    uint64_t at = (purr_scratch_top + align - 1u) & ~(uint64_t)(align - 1u);
    if (at > st->end || bytes > st->end - at) {
        add_piece(st, bytes, what); // Its start is a slot's: aligned
        at = purr_scratch_top;
    }
    purr_scratch_top = at + bytes;
    return at;
}

// Room for `bytes` bytes of text and a NUL.
static char *scratch_alloc(const uint32_t bytes)
{
    char *p = purr_scratch_at(scratch_take(bytes + 1u, 1u, "text"));
    p[bytes] = '\0';
    return p;
}

// Whether `a` is the newest text in the scratch area, so it can grow in place.
static bool at_top(const purr_str a)
{
    if (!purr_scratch_top) return false;
    const uintptr_t top = (uintptr_t)purr_scratch_at(purr_scratch_top - 1u) + 1u; // The byte after the last in use
    return (uintptr_t)a.ptr + (uintptr_t)a.bytes + 1u == top;
}

// Makes room for `more` bytes after `a`'s, in place when `a` is the newest
// text and its piece has the room, or in a copy, and returns where they go.
static char *grow(purr_str *a, const uint32_t more)
{
    if (at_top(*a) && more <= local_scratch.end - purr_scratch_top) {
        purr_scratch_top += more;
        char *p = (char *)(uintptr_t)a->ptr;
        p[(uint32_t)a->bytes + more] = '\0';
        return p + a->bytes;
    }
    char *p = scratch_alloc((uint32_t)a->bytes + more);
    memcpy(p, a->ptr, (size_t)a->bytes);
    a->ptr = p;
    return p + a->bytes;
}

// `a` followed by `count` bytes holding `chars` characters.
static purr_str append(purr_str a, const char *bytes, const int32_t count, const int32_t chars)
{
    if (count <= 0) return a;
    char *to = grow(&a, (uint32_t)count);
    memmove(to, bytes, (size_t)count);
    a.bytes += count;
    a.chars += chars;
    return a;
}

// A copy of `count` bytes in the scratch area.
static purr_str copy(const char *bytes, const int32_t count)
{
    return append(PURR_STR_EMPTY, bytes, count, purr_utf8_chars(bytes, count));
}

int32_t purr_utf8_chars(const char *bytes, const int32_t count)
{
    int32_t chars = 0;
    for (int32_t i = 0; i < count; i++) chars += ((unsigned char)bytes[i] & 0xC0u) != 0x80u;
    return chars;
}

int purr_utf8_encode(const uint32_t c, char *out)
{
    if (c < 0x80u) {
        out[0] = (char)c;
        return 1;
    }
    if (c < 0x800u) {
        out[0] = (char)(0xC0u | c >> 6);
        out[1] = (char)(0x80u | (c & 0x3Fu));
        return 2;
    }
    if (c < 0x10000u) {
        if (c >= 0xD800u && c < 0xE000u) return 0; // Half of a UTF-16 pair: not a character
        out[0] = (char)(0xE0u | c >> 12);
        out[1] = (char)(0x80u | (c >> 6 & 0x3Fu));
        out[2] = (char)(0x80u | (c & 0x3Fu));
        return 3;
    }
    if (c < 0x110000u) {
        out[0] = (char)(0xF0u | c >> 18);
        out[1] = (char)(0x80u | (c >> 12 & 0x3Fu));
        out[2] = (char)(0x80u | (c >> 6 & 0x3Fu));
        out[3] = (char)(0x80u | (c & 0x3Fu));
        return 4;
    }
    return 0;
}

purr_str purr_str_typed(const purr_typed *typed)
{
    char bytes[4 * PURR_TEXT_MAX];
    int32_t count = 0;
    int32_t chars = 0;
    for (uint32_t i = 0; i < typed->count && i < PURR_TEXT_MAX; i++) {
        const int n = purr_utf8_encode(typed->chars[i], bytes + count);
        count += n;
        chars += n > 0;
    }
    return append(PURR_STR_EMPTY, bytes, count, chars);
}

purr_str purr_str_from_cstr(const char *s)
{
    const int32_t bytes = (int32_t)strlen(s);
    return (purr_str){s, bytes, purr_utf8_chars(s, bytes)};
}

const char *purr_str_c(const purr_str s)
{
    return s.ptr[s.bytes] == '\0' ? s.ptr : copy(s.ptr, s.bytes).ptr;
}

purr_str purr_str_copy_cstr(const char *s)
{
    return s ? copy(s, (int32_t)strlen(s)) : PURR_STR_EMPTY;
}

purr_str purr_str_add(const purr_str a, const purr_str b)
{
    return append(a, b.ptr, b.bytes, b.chars);
}

purr_str purr_str_add_cstr(const purr_str a, const char *s)
{
    return purr_str_add(a, purr_str_from_cstr(s));
}

static purr_str add_ascii(const purr_str a, const char *s, const int32_t count)
{
    return append(a, s, count, count);
}

purr_str purr_str_add_bool(const purr_str a, const bool v)
{
    return v ? add_ascii(a, "true", 4) : add_ascii(a, "false", 5);
}

// ---------------------------------------------------------------------------
// Big integers, just enough to write floats exactly: a float is f * 2^e, and
// the digits of that are found by exact integer arithmetic, not float math.

#define BIG_WORDS 40

typedef struct big {
    int n;               // Words in use; the top one is nonzero
    uint32_t w[BIG_WORDS]; // Least significant first
} big;

static void big_set(big *b, const uint64_t v)
{
    b->w[0] = (uint32_t)v;
    b->w[1] = (uint32_t)(v >> 32);
    b->n = b->w[1] ? 2 : v != 0;
}

static void big_mul_small(big *b, const uint32_t m)
{
    uint64_t carry = 0;
    for (int i = 0; i < b->n; i++) {
        const uint64_t t = (uint64_t)b->w[i] * m + carry;
        b->w[i] = (uint32_t)t;
        carry = t >> 32;
    }
    if (carry && b->n < BIG_WORDS) b->w[b->n++] = (uint32_t)carry;
}

static void big_mul_pow10(big *b, int k)
{
    static const uint32_t powers[] = {1u, 10u, 100u, 1000u, 10000u, 100000u, 1000000u, 10000000u, 100000000u};
    for (; k >= 9; k -= 9) big_mul_small(b, 1000000000u);
    if (k > 0) big_mul_small(b, powers[k]);
}

static void big_shl(big *b, const int bits)
{
    if (b->n == 0 || bits <= 0) return;
    const int words = bits / 32;
    const int rest = bits % 32;
    int n = b->n + words + 1;
    if (n > BIG_WORDS) n = BIG_WORDS;
    for (int i = n - 1; i >= 0; i--) {
        const int from = i - words;
        const uint32_t high = from >= 0 && from < b->n ? b->w[from] : 0u;
        const uint32_t low = from - 1 >= 0 && from - 1 < b->n ? b->w[from - 1] : 0u;
        b->w[i] = rest ? (high << rest) | (low >> (32 - rest)) : high;
    }
    b->n = n;
    while (b->n > 0 && b->w[b->n - 1] == 0) b->n--;
}

static void big_shr(big *b, const int bits)
{
    const int words = bits / 32;
    const int rest = bits % 32;
    for (int i = 0; i < b->n; i++) {
        const int from = i + words;
        const uint32_t low = from < b->n ? b->w[from] : 0u;
        const uint32_t high = from + 1 < b->n ? b->w[from + 1] : 0u;
        b->w[i] = rest ? (low >> rest) | (high << (32 - rest)) : low;
    }
    b->n = b->n > words ? b->n - words : 0;
    while (b->n > 0 && b->w[b->n - 1] == 0) b->n--;
}

static bool big_bit(const big *b, const int i)
{
    return i / 32 < b->n && (b->w[i / 32] >> (i % 32) & 1u);
}

static int big_cmp(const big *a, const big *b)
{
    if (a->n != b->n) return a->n < b->n ? -1 : 1;
    for (int i = a->n - 1; i >= 0; i--) {
        if (a->w[i] != b->w[i]) return a->w[i] < b->w[i] ? -1 : 1;
    }
    return 0;
}

static void big_add(big *a, const big *b)
{
    uint64_t carry = 0;
    const int n = a->n > b->n ? a->n : b->n;
    for (int i = 0; i < n; i++) {
        const uint64_t t = (uint64_t)(i < a->n ? a->w[i] : 0u) + (i < b->n ? b->w[i] : 0u) + carry;
        a->w[i] = (uint32_t)t;
        carry = t >> 32;
    }
    a->n = n;
    if (carry && a->n < BIG_WORDS) a->w[a->n++] = (uint32_t)carry;
}

// a -= b, where a >= b.
static void big_sub(big *a, const big *b)
{
    int64_t borrow = 0;
    for (int i = 0; i < a->n; i++) {
        const int64_t t = (int64_t)a->w[i] - (i < b->n ? b->w[i] : 0u) - borrow;
        a->w[i] = (uint32_t)t;
        borrow = t < 0;
    }
    while (a->n > 0 && a->w[a->n - 1] == 0) a->n--;
}

// The decimal digits of `b`, most significant first. Returns how many.
static int big_digits(big b, char *out)
{
    char reversed[384];
    int n = 0;
    do {
        uint64_t rest = 0;
        for (int i = b.n - 1; i >= 0; i--) {
            const uint64_t t = rest << 32 | b.w[i];
            b.w[i] = (uint32_t)(t / 10u);
            rest = t % 10u;
        }
        while (b.n > 0 && b.w[b.n - 1] == 0) b.n--;
        reversed[n++] = (char)('0' + rest);
    } while (b.n > 0);
    for (int i = 0; i < n; i++) out[i] = reversed[n - 1 - i];
    return n;
}

// ---------------------------------------------------------------------------
// Numbers to text

// A float's parts: v = f * 2^e, f an integer.
typedef struct float_parts {
    bool negative;
    bool finite;
    bool nan;
    uint64_t f;
    int e;
    bool denormal;
    bool boundary; // The gap below this power of two is half the gap above.
} float_parts;

static float_parts split_float(const float v)
{
    uint32_t bits;
    memcpy(&bits, &v, sizeof bits);
    const uint32_t exponent = bits >> 23 & 0xFFu;
    const uint32_t fraction = bits & 0x7FFFFFu;
    float_parts p = {bits >> 31 != 0, exponent != 0xFFu, exponent == 0xFFu && fraction != 0, 0, 0, exponent == 0, false};
    if (exponent == 0) {
        p.f = fraction;
        p.e = -149;
    } else {
        p.f = fraction | 0x800000u;
        p.e = (int)exponent - 150;
    }
    p.boundary = p.f == 0x800000u && p.e > -149;
    return p;
}

static float_parts split_double(const double v)
{
    uint64_t bits;
    memcpy(&bits, &v, sizeof bits);
    const uint32_t exponent = (uint32_t)(bits >> 52) & 0x7FFu;
    const uint64_t fraction = bits & UINT64_C(0x000FFFFFFFFFFFFF);
    float_parts p = {bits >> 63 != 0, exponent != 0x7FFu, exponent == 0x7FFu && fraction != 0,
                     0, 0, exponent == 0, false};
    p.f = exponent ? fraction | UINT64_C(0x0010000000000000) : fraction;
    p.e = exponent ? (int)exponent - 1075 : -1074;
    p.boundary = p.f == UINT64_C(0x0010000000000000) && p.e > -1074;
    return p;
}

// F, N, P and a pattern, as C# writes them in Unity: with the formats below, by purr_str_compare
static int write_float_format(char *out, const float_parts *p, bool wide, int32_t format);
static int write_whole_format(char *out, uint64_t magnitude, bool negative, int32_t format);

// The fewest digits that read back as exactly `v`: Burger and Dybvig's
// free-format algorithm, "Printing Floating-Point Numbers Quickly and
// Accurately" (1996). Writes the digits and returns how many; `*point` is
// where the decimal point goes: v = 0.d1d2... * 10^point.
static int shortest_digits(const float_parts *p, char *digits, int *point)
{
    // The numbers that round to v are those between the midpoints to its
    // neighbours, (r - m-)/s and (r + m+)/s, and include them when f is even,
    // as IEEE rounding goes to even. Above a power of two, the gap below is
    // half the gap above.
    const bool even = (p->f & 1u) == 0;
    const bool boundary = p->boundary;
    big r, s, up, down;
    if (p->e >= 0) {
        big_set(&r, p->f);
        big_shl(&r, p->e + (boundary ? 2 : 1));
        big_set(&s, boundary ? 4u : 2u);
        big_set(&up, 1);
        big_shl(&up, p->e + (boundary ? 1 : 0));
        big_set(&down, 1);
        big_shl(&down, p->e);
    } else {
        big_set(&r, p->f);
        big_shl(&r, boundary ? 2 : 1);
        big_set(&s, 1);
        big_shl(&s, -p->e + (boundary ? 2 : 1));
        big_set(&up, boundary ? 2u : 1u);
        big_set(&down, 1);
    }

    // Scale by a power of ten so the first digit is the one after the point.
    int k = 0;
    for (;;) {
        big high = r;
        big_add(&high, &up);
        const int c = big_cmp(&high, &s);
        if (even ? c < 0 : c <= 0) break;
        big_mul_small(&s, 10);
        k++;
    }
    for (;;) {
        big high = r;
        big_add(&high, &up);
        big_mul_small(&high, 10);
        const int c = big_cmp(&high, &s);
        if (even ? c >= 0 : c > 0) break;
        big_mul_small(&r, 10);
        big_mul_small(&up, 10);
        big_mul_small(&down, 10);
        k--;
    }

    int n = 0;
    for (;;) {
        big_mul_small(&r, 10);
        big_mul_small(&up, 10);
        big_mul_small(&down, 10);
        int d = 0;
        while (big_cmp(&r, &s) >= 0) {
            big_sub(&r, &s);
            d++;
        }
        const int low_c = big_cmp(&r, &down);
        const bool low = even ? low_c <= 0 : low_c < 0;
        big high = r;
        big_add(&high, &up);
        const int high_c = big_cmp(&high, &s);
        const bool high_ok = even ? high_c >= 0 : high_c > 0;
        if (!low && !high_ok && n < 16) {
            digits[n++] = (char)('0' + d);
            continue;
        }
        if (low && !high_ok) {
            digits[n++] = (char)('0' + d);
        } else if (high_ok && !low) {
            digits[n++] = (char)('0' + d + 1);
        } else {
            // Both would read back as v: the closer one, and on a tie the even one.
            big twice = r;
            big_mul_small(&twice, 2);
            const int c = big_cmp(&twice, &s);
            digits[n++] = (char)('0' + (c < 0 || (c == 0 && d % 2 == 0) ? d : d + 1));
        }
        break;
    }
    *point = k;
    return n;
}

// The shortest text that reads back as `v`: plain from 1e-7 up to 1e21, like
// JavaScript, and with an exponent beyond ("1.5E+21").
static int write_shortest(char *out, const float_parts *p)
{
    int len = 0;
    if (p->f == 0) {
        out[len++] = '0';
        return len;
    }
    char digits[32];
    int point;
    const int n = shortest_digits(p, digits, &point);
    if (p->negative) out[len++] = '-';
    const int exponent = point - 1;
    if (exponent >= 21 || exponent <= -7) {
        out[len++] = digits[0];
        if (n > 1) {
            out[len++] = '.';
            memcpy(out + len, digits + 1, (size_t)(n - 1));
            len += n - 1;
        }
        out[len++] = 'E';
        out[len++] = exponent < 0 ? '-' : '+';
        char e[8];
        const int e_len = big_digits((big){1, {(uint32_t)(exponent < 0 ? -exponent : exponent)}}, e);
        memcpy(out + len, e, (size_t)e_len);
        return len + e_len;
    }
    if (point <= 0) {
        out[len++] = '0';
        out[len++] = '.';
        for (int i = point; i < 0; i++) out[len++] = '0';
        memcpy(out + len, digits, (size_t)n);
        return len + n;
    }
    if (point >= n) {
        memcpy(out + len, digits, (size_t)n);
        len += n;
        for (int i = n; i < point; i++) out[len++] = '0';
        return len;
    }
    memcpy(out + len, digits, (size_t)point);
    len += point;
    out[len++] = '.';
    memcpy(out + len, digits + point, (size_t)(n - point));
    return len + n - point;
}

static int write_float(char *out, const float v, const int32_t format)
{
    const float_parts p = split_float(v);
    if (p.nan) {
        memcpy(out, "NaN", 3);
        return 3;
    }
    if (!p.finite) {
        memcpy(out, p.negative ? "-Infinity" : "Infinity", p.negative ? 9 : 8);
        return p.negative ? 9 : 8;
    }
    const char letter = (char)(format >> 8);
    if ((letter | 0x20) == 'f' || (letter | 0x20) == 'n' || (letter | 0x20) == 'p' || letter == '#')
        return write_float_format(out, &p, false, format);
    return write_shortest(out, &p);
}

// An int in decimal (D: at least `digits` digits), hex (X: upper case, x:
// lower, two's complement for negatives), or with F's decimals, all zeros.
// An integer's digits with its format (PURR_FORMAT): `u` is its magnitude,
// `negative` its sign, and X writes `bits` of it as hex. N, P and a pattern
// are written below, by purr_str_compare.
static int write_integer(char *out, const uint64_t u0, const bool negative, const uint64_t bits, const int32_t format)
{
    const char letter = (char)(format >> 8);
    if ((letter | 0x20) == 'n' || (letter | 0x20) == 'p' || letter == '#') return write_whole_format(out, u0, negative, format);
    const int digits = format & 0xFF;
    int len = 0;
    char buf[24];
    int n = 0;
    if (letter == 'X' || letter == 'x') {
        const char *hex = letter == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
        uint64_t b = bits;
        do {
            buf[n++] = hex[b & 15u];
            b >>= 4;
        } while (b);
        for (int i = n; i < digits; i++) out[len++] = '0';
        for (int i = n - 1; i >= 0; i--) out[len++] = buf[i];
        return len;
    }
    uint64_t u = u0;
    do {
        buf[n++] = (char)('0' + u % 10u);
        u /= 10u;
    } while (u);
    if (negative) out[len++] = '-';
    if (letter == 'D' || letter == 'd') {
        for (int i = n; i < digits; i++) out[len++] = '0';
    }
    for (int i = n - 1; i >= 0; i--) out[len++] = buf[i];
    if ((letter == 'F' || letter == 'f') && digits > 0) {
        out[len++] = '.';
        for (int i = 0; i < digits; i++) out[len++] = '0';
    }
    return len;
}

static int write_int(char *out, const int32_t v, const int32_t format)
{
    // Negated as unsigned, so the lowest int works too.
    const uint32_t u = v < 0 ? 0u - (uint32_t)v : (uint32_t)v;
    return write_integer(out, u, v < 0, (uint32_t)v, format);
}

static int write_long(char *out, const int64_t v, const int32_t format)
{
    const uint64_t u = v < 0 ? 0ull - (uint64_t)v : (uint64_t)v;
    return write_integer(out, u, v < 0, (uint64_t)v, format);
}

// Room for any format's text (write_whole_format, write_float_format)
#define FORMATTED_ROOM 512

purr_str purr_str_add_int(const purr_str a, const int32_t v, const int32_t format)
{
    char buf[FORMATTED_ROOM];
    return add_ascii(a, buf, write_int(buf, v, format));
}

purr_str purr_str_add_long(const purr_str a, const int64_t v, const int32_t format)
{
    char buf[FORMATTED_ROOM];
    return add_ascii(a, buf, write_long(buf, v, format));
}

purr_str purr_str_add_float(const purr_str a, const float v, const int32_t format)
{
    char buf[FORMATTED_ROOM];
    return add_ascii(a, buf, write_float(buf, v, format));
}

purr_str purr_str_add_double(const purr_str a, const double v, const int32_t format)
{
    const float_parts p = split_double(v);
    if (p.nan) return add_ascii(a, "NaN", 3);
    if (!p.finite) return add_ascii(a, p.negative ? "-Infinity" : "Infinity", p.negative ? 9 : 8);
    char buf[FORMATTED_ROOM];
    const char letter = (char)(format >> 8);
    const bool formatted = (letter | 0x20) == 'f' || (letter | 0x20) == 'n' || (letter | 0x20) == 'p' || letter == '#';
    return add_ascii(a, buf, formatted ? write_float_format(buf, &p, true, format) : write_shortest(buf, &p));
}

purr_str purr_str_add_entity(purr_str a, const purr_entity e, const bool local)
{
    a = add_ascii(a, local ? "LocalEntity(" : "Entity(", local ? 12 : 7);
    if (purr_entity_is_null(e)) return add_ascii(a, "none)", 5);
    char identity[33];
    static const char hex[] = "0123456789abcdef";
    for (uint32_t i = 0; i < 16; i++) {
        identity[i] = hex[(e.birth >> ((15u - i) * 4u)) & 15u];
        identity[17u + i] = hex[(e.lineage >> ((15u - i) * 4u)) & 15u];
    }
    identity[16] = ':';
    a = add_ascii(a, identity, sizeof identity);
    return add_ascii(a, ")", 1);
}

purr_str purr_str_add_player(purr_str a, const purr_player_id p)
{
    a = add_ascii(a, "PlayerID(", 9);
    if (purr_player_is_null(p)) return add_ascii(a, "none)", 5);
    a = purr_str_add_int(a, (int32_t)(p.id - 1u), 0);
    return add_ascii(a, ")", 1);
}

// "(1, 2, 3)", each number written with `format`.
static purr_str add_floats(purr_str a, const char *open, const float *v, const int n, const int32_t format)
{
    a = purr_str_add_cstr(a, open);
    for (int i = 0; i < n; i++) {
        if (i) a = add_ascii(a, ", ", 2);
        a = purr_str_add_float(a, v[i], format);
    }
    return add_ascii(a, ")", 1);
}

static purr_str add_ints(purr_str a, const int32_t *v, const int n, const int32_t format)
{
    a = add_ascii(a, "(", 1);
    for (int i = 0; i < n; i++) {
        if (i) a = add_ascii(a, ", ", 2);
        a = purr_str_add_int(a, v[i], format);
    }
    return add_ascii(a, ")", 1);
}

purr_str purr_str_add_i2(const purr_str a, const purr_int2 v, const int32_t format)
{
    const int32_t c[2] = {v.x, v.y};
    return add_ints(a, c, 2, format);
}

purr_str purr_str_add_i3(const purr_str a, const purr_int3 v, const int32_t format)
{
    const int32_t c[3] = {v.x, v.y, v.z};
    return add_ints(a, c, 3, format);
}

purr_str purr_str_add_i4(const purr_str a, const purr_int4 v, const int32_t format)
{
    const int32_t c[4] = {v.x, v.y, v.z, v.w};
    return add_ints(a, c, 4, format);
}

purr_str purr_str_add_f2(const purr_str a, const purr_float2 v, const int32_t format)
{
    const float c[2] = {v.x, v.y};
    return add_floats(a, "(", c, 2, format);
}

purr_str purr_str_add_f3(const purr_str a, const purr_float3 v, const int32_t format)
{
    const float c[3] = {v.x, v.y, v.z};
    return add_floats(a, "(", c, 3, format);
}

purr_str purr_str_add_f4(const purr_str a, const purr_float4 v, const int32_t format)
{
    const float c[4] = {v.x, v.y, v.z, v.w};
    return add_floats(a, "(", c, 4, format);
}

purr_str purr_str_add_d2(purr_str a, const purr_double2 v, const int32_t format)
{
    a = add_ascii(a, "(", 1);
    a = purr_str_add_double(a, v.x, format);
    a = add_ascii(a, ", ", 2);
    a = purr_str_add_double(a, v.y, format);
    return add_ascii(a, ")", 1);
}

purr_str purr_str_add_d3(purr_str a, const purr_double3 v, const int32_t format)
{
    a = add_ascii(a, "(", 1);
    a = purr_str_add_double(a, v.x, format);
    a = add_ascii(a, ", ", 2);
    a = purr_str_add_double(a, v.y, format);
    a = add_ascii(a, ", ", 2);
    a = purr_str_add_double(a, v.z, format);
    return add_ascii(a, ")", 1);
}

purr_str purr_str_add_d4(purr_str a, const purr_double4 v, const int32_t format)
{
    a = add_ascii(a, "(", 1);
    a = purr_str_add_double(a, v.x, format);
    a = add_ascii(a, ", ", 2);
    a = purr_str_add_double(a, v.y, format);
    a = add_ascii(a, ", ", 2);
    a = purr_str_add_double(a, v.z, format);
    a = add_ascii(a, ", ", 2);
    a = purr_str_add_double(a, v.w, format);
    return add_ascii(a, ")", 1);
}

purr_str purr_str_add_q(const purr_str a, const purr_quaternion v, const int32_t format)
{
    const float c[4] = {v.value.x, v.value.y, v.value.z, v.value.w};
    return add_floats(a, "(", c, 4, format);
}

purr_str purr_str_add_color(const purr_str a, const purr_color v, const int32_t format)
{
    const float c[4] = {v.r, v.g, v.b, v.a};
    return add_floats(a, "RGBA(", c, 4, format);
}

purr_str purr_str_add_rect(purr_str a, const purr_rect v, const int32_t format)
{
    a = add_ascii(a, "(x:", 3);
    a = purr_str_add_float(a, v.x, format);
    a = add_ascii(a, ", y:", 4);
    a = purr_str_add_float(a, v.y, format);
    a = add_ascii(a, ", width:", 8);
    a = purr_str_add_float(a, v.width, format);
    a = add_ascii(a, ", height:", 9);
    a = purr_str_add_float(a, v.height, format);
    return add_ascii(a, ")", 1);
}

// ---------------------------------------------------------------------------
// Comparing and searching

bool purr_str_eq(const purr_str a, const purr_str b)
{
    return a.bytes == b.bytes && memcmp(a.ptr, b.ptr, (size_t)a.bytes) == 0;
}

// The bytes up to the shorter's length, as unsigned bytes (memcmp's own), then the lengths: one pass, in place.
// UTF-8's bytes keep its code points' order, whatever the bytes are (text from C or a file may be no UTF-8).
int32_t purr_str_compare(const purr_str a, const purr_str b)
{
    const int32_t shorter = a.bytes < b.bytes ? a.bytes : b.bytes;
    if (shorter > 0) {
        const int order = memcmp(a.ptr, b.ptr, (size_t)shorter);
        if (order != 0) return order < 0 ? -1 : 1;
    }
    return a.bytes < b.bytes ? -1 : a.bytes > b.bytes ? 1 : 0;
}

// An ASCII letter as a capital (a small letter), any other byte as it is
static unsigned fold(const char c, const bool upper)
{
    const unsigned byte = (unsigned char)c;
    return byte - (upper ? 'a' : 'A') < 26u ? byte ^ 0x20u : byte;
}

// The first place from `from` where the two differ once folded, or `bytes`: eight equal bytes at a time
static int32_t folded_until(const char *a, const char *b, const int32_t bytes, const bool upper)
{
    int32_t i = 0;
    while (i < bytes) {
        uint64_t x, y;
        while (bytes - i >= 8 && (memcpy(&x, a + i, 8), memcpy(&y, b + i, 8), x == y)) i += 8;
        const int32_t end = bytes - i < 8 ? bytes : i + 8;
        for (; i < end; i++) {
            if (a[i] != b[i] && fold(a[i], upper) != fold(b[i], upper)) return i;
        }
    }
    return bytes;
}

int32_t purr_str_same_until(const purr_str a, const purr_str b, const int32_t from, const int fold_as)
{
    const int32_t shorter = a.bytes < b.bytes ? a.bytes : b.bytes;
    if (from >= shorter) return shorter;
    if (fold_as != PURR_FOLD_NONE) return from + folded_until(a.ptr + from, b.ptr + from, shorter - from, fold_as == PURR_FOLD_UPPER);
    int32_t i = from;
    uint64_t x, y;
    while (shorter - i >= 8 && (memcpy(&x, a.ptr + i, 8), memcpy(&y, b.ptr + i, 8), x == y)) i += 8;
    while (i < shorter && a.ptr[i] == b.ptr[i]) i++;
    return i;
}

uint64_t purr_str_sort_bytes(const purr_str a, const int32_t from, const int fold_as)
{
    uint64_t key = 0;
    for (int32_t i = 0; i < 8; i++) {
        const char c = a.bytes - from > i ? a.ptr[from + i] : 0;
        key = key << 8 | (fold_as == PURR_FOLD_NONE ? (unsigned char)c : fold(c, fold_as == PURR_FOLD_UPPER));
    }
    return key;
}

int32_t purr_str_compare_folded(const purr_str a, const purr_str b, const bool upper)
{
    const int32_t shorter = a.bytes < b.bytes ? a.bytes : b.bytes;
    const int32_t at = folded_until(a.ptr, b.ptr, shorter, upper);
    if (at < shorter) return fold(a.ptr[at], upper) < fold(b.ptr[at], upper) ? -1 : 1;
    return a.bytes < b.bytes ? -1 : a.bytes > b.bytes ? 1 : 0;
}

bool purr_str_eq_folded(const purr_str a, const purr_str b)
{
    return a.bytes == b.bytes && folded_until(a.ptr, b.ptr, a.bytes, true) == a.bytes;
}

bool purr_str_folds_to(const purr_str a, const purr_str b, const bool upper)
{
    if (a.bytes != b.bytes) return false;
    for (int32_t i = 0; i < a.bytes; i++) {
        if (fold(a.ptr[i], upper) != (unsigned char)b.ptr[i]) return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// A number's format as C# writes it in Unity with the invariant culture: F, N and P, and a
// pattern of `0`, `#`, `.` and `,` (PURR_PATTERN), rounded as Unity's class library rounds (Mono's
// NumberFormatter), from the exact digits with integer arithmetic, never the platform's printf. Purr's own
// `{x:F2}` is the same rule.

// A number as decimal digits: 0.d * 10^scale, with no '0' at either end of `d` (none at all for zero).
typedef struct number_digits {
    char d[400];
    int count;
    int scale;
    bool negative;
} number_digits;

// What a cut left off, against half of the last place kept.
enum { CUT_NONE, CUT_UNDER, CUT_HALF, CUT_OVER };

// Whether bits 0 to `bits` - 1 of `b` are all 0.
static bool big_low_zero(const big *b, const int bits)
{
    const int words = bits / 32;
    for (int i = 0; i < words && i < b->n; i++) {
        if (b->w[i]) return false;
    }
    const int rest = bits % 32;
    return !(rest && words < b->n && (b->w[words] & ((1u << rest) - 1u)));
}

// |v| cut `places` (0 or more) after the point: the digits of floor(|v| * 10^places), and what the cut left off.
static int float_cut(const float_parts *p, const int places, number_digits *n)
{
    big x;
    big_set(&x, p->f);
    big_mul_pow10(&x, places);
    int cut = CUT_NONE;
    if (p->e > 0) {
        big_shl(&x, p->e);
    } else if (p->e < 0) {
        const int shift = -p->e;
        const bool half = big_bit(&x, shift - 1);
        const bool rest = !big_low_zero(&x, shift - 1);
        cut = half ? (rest ? CUT_OVER : CUT_HALF) : rest ? CUT_UNDER : CUT_NONE;
        big_shr(&x, shift);
    }
    n->count = x.n ? big_digits(x, n->d) : 0;
    n->scale = n->count - places;
    n->negative = p->negative;
    return cut;
}

// `n` rounded to `places` after the point (under 0, to tens and up), a half away from zero, `cut` saying what
// is past its digits already. Its '0's at the end are taken off.
static void round_digits(number_digits *n, const int places, const int cut)
{
    const int keep = n->scale + places;
    bool over = false, half = false;
    if (keep < 0) {
        n->count = 0; // The first place cut is a 0: under half
    } else if (keep >= n->count) {
        over = keep == n->count && cut == CUT_OVER;
        half = keep == n->count && cut == CUT_HALF;
    } else {
        bool rest = cut != CUT_NONE;
        for (int i = keep + 1; i < n->count && !rest; i++) rest = n->d[i] != '0';
        over = n->d[keep] > '5' || (n->d[keep] == '5' && rest);
        half = n->d[keep] == '5' && !rest;
        n->count = keep;
    }
    if (over || half) {
        int i = n->count - 1;
        while (i >= 0 && n->d[i] == '9') n->d[i--] = '0';
        if (i >= 0) {
            n->d[i]++;
        } else { // Every digit kept was a 9, or none was kept: one of the place above
            n->d[0] = '1';
            n->count = 1;
            n->scale++;
        }
    }
    while (n->count > 0 && n->d[n->count - 1] == '0') n->count--;
    if (n->count == 0) n->scale = 0;
}

// |v| as Unity's class library has it for any format: its first `significant` digits, a half up (15 of a
// double's, 7 of a float's). 123456789012344.5 is 123456789012345, and 1234564.5f is 1234565.
static void float_significant(const float_parts *p, const int significant, number_digits *n)
{
    // v is under 2^top, so it has about top * log10(2) digits before the point (1233 / 4096 is a hair under):
    // cut a digit or two past the last kept
    int top = p->e;
    for (uint64_t f = p->f; f; f >>= 1) top++;
    const int before = top >= 0 ? (top * 1233) >> 12 : -((-top * 1233) >> 12);
    const int places = significant - before + 1;
    const int cut = float_cut(p, places > 0 ? places : 0, n);
    if (n->count) round_digits(n, significant - n->scale, cut);
}

// The integer digits of `n`, at least `least` of them, with a ',' between thousands where `grouped`.
static int put_whole(char *out, const number_digits *n, const int least, const bool grouped)
{
    const int digits = n->scale > least ? n->scale : least;
    int len = 0;
    for (int i = 0; i < digits; i++) {
        const int at = n->scale - digits + i;
        out[len++] = at >= 0 && at < n->count ? n->d[at] : '0';
        const int after = digits - 1 - i;
        if (grouped && after > 0 && after % 3 == 0) out[len++] = ',';
    }
    return len;
}

// The point and `most` decimals of `n`, its '0's at the end left off down to `least`; nothing for none.
static int put_decimals(char *out, const number_digits *n, const int least, const int most)
{
    int places = most;
    while (places > least) {
        const int at = n->scale + places - 1;
        if (at >= 0 && at < n->count && n->d[at] != '0') break;
        places--;
    }
    if (places == 0) return 0;
    out[0] = '.';
    for (int i = 1; i <= places; i++) {
        const int at = n->scale + i - 1;
        out[i] = at >= 0 && at < n->count ? n->d[at] : '0';
    }
    return places + 1;
}

// F, N or P (`letter`, upper case) with `places` decimals, of `n` rounded to them (P's times 100 already):
// "-1,234.50", "12.5 %". What rounds to 0 has no '-' ("0.00" of -0.001, as Unity writes it).
static int put_standard(char *out, const number_digits *n, const char letter, const int places)
{
    int len = 0;
    if (n->negative && n->count) out[len++] = '-';
    len += put_whole(out + len, n, 1, letter != 'F');
    len += put_decimals(out + len, n, places, places);
    if (letter == 'P') {
        memcpy(out + len, " %", 2);
        len += 2;
    }
    return len;
}

// A pattern (PURR_PATTERN) of `n`: divided by the thousands it says, rounded to its decimals, a half away from
// zero, written with the digits it says, and a '-' where what is written isn't 0 ("0.00" of -0.001 is "0.00",
// "#.##" of it nothing).
static int put_pattern(char *out, number_digits *n, const int32_t format)
{
    const int most = format & 0xFF, least_decimals = format >> 16 & 63, least = format >> 22 & 63;
    if (n->count) {
        n->scale -= 3 * (format >> 29 & 3);
        round_digits(n, most, CUT_NONE);
    }
    const int sign = n->negative && n->count ? 1 : 0;
    int len = put_whole(out + sign, n, least, (format >> 28 & 1) != 0);
    len += put_decimals(out + sign + len, n, least_decimals, most);
    if (len == 0) return 0;
    if (sign) out[0] = '-';
    return sign + len;
}

// A whole number written with N, P or a pattern: `magnitude` and its sign. Returns the length in `out`, which
// has room for 512.
static int write_whole_format(char *out, const uint64_t magnitude, const bool negative, const int32_t format)
{
    number_digits n;
    n.count = 0;
    char reversed[24];
    for (uint64_t u = magnitude; u; u /= 10u) reversed[n.count++] = (char)('0' + u % 10u);
    for (int i = 0; i < n.count; i++) n.d[i] = reversed[n.count - 1 - i];
    n.scale = n.count;
    n.negative = negative && n.count > 0;
    while (n.count > 0 && n.d[n.count - 1] == '0') n.count--;
    const char letter = (char)(format >> 8);
    if (letter == '#') return put_pattern(out, &n, format);
    if ((letter | 0x20) == 'p' && n.count) n.scale += 2;
    return put_standard(out, &n, (char)(letter & ~0x20), format & 0xFF);
}

// A finite float (a double where `wide`) written with F, N, P or a pattern, from its first 15 digits (7 of a
// float). Returns the length in `out`, which has room for 512.
static int write_float_format(char *out, const float_parts *p, const bool wide, const int32_t format)
{
    number_digits n;
    const char letter = (char)(format >> 8);
    float_significant(p, wide ? 15 : 7, &n);
    if (letter == '#') return put_pattern(out, &n, format);
    const int places = format & 0xFF;
    if ((letter | 0x20) == 'p' && n.count) n.scale += 2; // P is 100 times
    round_digits(&n, places, CUT_NONE);
    return put_standard(out, &n, (char)(letter & ~0x20), places);
}

// A maximal suffix in either byte order gives one candidate split for the
// Two-Way search. `before` is the last byte before that suffix; -1 means none.
static int32_t search_split(const unsigned char *bytes, const int32_t count, const bool reverse, int32_t *period)
{
    int32_t before = -1;
    int32_t candidate = 0;
    int32_t step = 1;
    *period = 1;
    while (step < count - candidate) {
        const unsigned char a = bytes[candidate + step];
        const unsigned char b = bytes[before + step];
        if (a == b) {
            if (step == *period) {
                candidate += step;
                step = 1;
            } else step++;
        } else if (reverse ? a > b : a < b) {
            candidate += step;
            step = 1;
            *period = candidate - before;
        } else {
            before = candidate;
            candidate++;
            step = *period = 1;
        }
    }
    return before + 1;
}

// Long patterns use Crochemore and Perrin's Two-Way algorithm: compare the
// right half first, then the left backwards. A periodic pattern remembers
// what a shift leaves matched, so repeated prefixes still take linear time.
// All work stays inside the counted bytes and needs no allocation.
static int32_t find_long(const purr_str a, const purr_str b)
{
    const unsigned char *needle = (const unsigned char *)b.ptr;
    int32_t period, reverse_period;
    int32_t split = search_split(needle, b.bytes, false, &period);
    const int32_t reverse_split = search_split(needle, b.bytes, true, &reverse_period);
    if (reverse_split > split) {
        split = reverse_split;
        period = reverse_period;
    }
    const bool periodic = period <= b.bytes - split && memcmp(needle, needle + period, (size_t)split) == 0;
    if (!periodic) period = (split > b.bytes - split ? split : b.bytes - split) + 1;
    int32_t remembered = 0;
    const int32_t last = a.bytes - b.bytes;
    for (int64_t at = 0; at <= last;) {
        int32_t right = split > remembered ? split : remembered;
        while (right < b.bytes && b.ptr[right] == a.ptr[at + right]) right++;
        if (right < b.bytes) {
            at += right - split + 1;
            remembered = 0;
            continue;
        }
        int32_t left = split;
        while (left > remembered && b.ptr[left - 1] == a.ptr[at + left - 1]) left--;
        if (left <= remembered) return (int32_t)at;
        at += period;
        remembered = periodic ? b.bytes - period : 0;
    }
    return -1;
}

// The byte where `b` first appears in `a`, or -1. Short patterns avoid the
// setup above: skip to their first byte, then compare at most 31 bytes.
static int32_t find(const purr_str a, const purr_str b)
{
    if (b.bytes == 0) return 0;
    if (b.bytes > a.bytes) return -1;
    if (b.bytes >= 32) return find_long(a, b);
    const int32_t last = a.bytes - b.bytes;
    for (int32_t i = 0; i <= last; i++) {
        const char *p = memchr(a.ptr + i, (unsigned char)b.ptr[0], (size_t)(last - i) + 1u);
        if (!p) return -1;
        i = (int32_t)(p - a.ptr);
        if (b.bytes == 1 || memcmp(p, b.ptr, (size_t)b.bytes) == 0) return i;
    }
    return -1;
}

bool purr_str_contains(const purr_str a, const purr_str b)
{
    return find(a, b) >= 0;
}

bool purr_str_starts_with(const purr_str a, const purr_str b)
{
    return b.bytes <= a.bytes && memcmp(a.ptr, b.ptr, (size_t)b.bytes) == 0;
}

bool purr_str_ends_with(const purr_str a, const purr_str b)
{
    return b.bytes <= a.bytes && memcmp(a.ptr + a.bytes - b.bytes, b.ptr, (size_t)b.bytes) == 0;
}

int32_t purr_str_index_of(const purr_str a, const purr_str b)
{
    const int32_t at = find(a, b);
    return at < 0 ? -1 : purr_utf8_chars(a.ptr, at);
}

// The byte where character `index` starts (0 or more), or a.bytes past the
// end. Text of a byte a character has it at that byte, which its two counts
// say; any other is walked from its start, eight bytes at a time.
static int32_t byte_of_char(const purr_str a, const int32_t index)
{
    if (index >= a.chars) return a.bytes;
    if (a.bytes == a.chars) return index;
    const unsigned char *p = (const unsigned char *)a.ptr;
    int32_t i = 0;
    int32_t chars = 0;
    while (i + 8 <= a.bytes) {
        uint64_t word;
        memcpy(&word, p + i, 8);
        // The bytes of it that start a character: the ones that don't begin with the bits 10
        const int32_t starts = 8 - (int32_t)__builtin_popcountll((word >> 7 & ~(word >> 6)) & 0x0101010101010101ull);
        if (chars + starts > index) break; // It's in these eight
        chars += starts;
        i += 8;
    }
    for (; i < a.bytes; i++) {
        if ((p[i] & 0xC0u) != 0x80u) {
            if (chars == index) return i;
            chars++;
        }
    }
    return a.bytes;
}

// A piece of `a`, where it is: nothing is copied, so the byte after it is
// a's next, and a NUL only at a's end (purr_str_c copies then).
purr_str purr_str_substring(const purr_str a, int32_t start, int32_t length)
{
    if (start < 0) start = 0;
    if (start > a.chars) start = a.chars;
    if (length < 0) length = 0;
    if (length > a.chars - start) length = a.chars - start;
    const int32_t from = byte_of_char(a, start);
    const purr_str rest = {a.ptr + from, a.bytes - from, a.chars - start}; // The walk goes on from where it got to
    return (purr_str){rest.ptr, byte_of_char(rest, length), length};
}

// ---------------------------------------------------------------------------
// Characters

// How many bytes the character that starts at byte `from` has: that one and
// the ones that continue it.
static int32_t char_bytes(const purr_str a, const int32_t from)
{
    int32_t n = 1;
    while (from + n < a.bytes && ((unsigned char)a.ptr[from + n] & 0xC0u) == 0x80u) n++;
    return n;
}

// The code point of the `count` bytes at `p`, one character's: U+FFFD when
// they aren't a character's UTF-8 (a byte that starts none, too few or too
// many after it, a longer form than the shortest, half of a UTF-16 pair).
static int32_t decode(const unsigned char *p, const int32_t count)
{
    const uint32_t lead = p[0];
    uint32_t c;
    if (lead < 0x80u) return count == 1 ? (int32_t)lead : 0xFFFD;
    if (count == 2 && lead >= 0xC2u && lead < 0xE0u) c = (lead & 0x1Fu) << 6 | (p[1] & 0x3Fu);
    else if (count == 3 && lead >= 0xE0u && lead < 0xF0u) c = (lead & 0x0Fu) << 12 | (p[1] & 0x3Fu) << 6 | (p[2] & 0x3Fu);
    else if (count == 4 && lead >= 0xF0u && lead < 0xF5u) c = (lead & 0x07u) << 18 | (p[1] & 0x3Fu) << 12 | (p[2] & 0x3Fu) << 6 | (p[3] & 0x3Fu);
    else return 0xFFFD;
    if ((count == 3 && c < 0x800u) || (count == 4 && c < 0x10000u) || c > 0x10FFFFu || (c >= 0xD800u && c < 0xE000u)) return 0xFFFD;
    return (int32_t)c;
}

int32_t purr_str_char_wide(const purr_str a, const int32_t index)
{
    if (index < 0 || index >= a.chars) return 0;
    const int32_t from = byte_of_char(a, index);
    if (from >= a.bytes) return 0;
    return decode((const unsigned char *)a.ptr + from, char_bytes(a, from));
}

int32_t purr_str_next_wide(const purr_str a, int32_t *at)
{
    int32_t from = *at < 0 ? 0 : *at;
    // Bytes that continue no character, which only a text's start can have: its length counts none of them
    while (from < a.bytes && ((unsigned char)a.ptr[from] & 0xC0u) == 0x80u) from++;
    if (from >= a.bytes) {
        *at = a.bytes;
        return 0;
    }
    const int32_t n = char_bytes(a, from);
    *at = from + n;
    return decode((const unsigned char *)a.ptr + from, n);
}

// `c` as UTF-8 in `bytes` (4 at most), as text: empty for a number no
// character has.
static purr_str char_text(const int32_t c, char *bytes)
{
    const int n = c < 0 ? 0 : purr_utf8_encode((uint32_t)c, bytes);
    return (purr_str){bytes, n, n > 0};
}

purr_str purr_str_add_char(const purr_str a, const int32_t c)
{
    char bytes[4];
    if (c == 0) return a; // No character
    return purr_str_add(a, char_text(c, bytes));
}

purr_str purr_str_add_char_quoted(purr_str a, const int32_t c)
{
    char bytes[4];
    const purr_str text = char_text(c, bytes);
    a = add_ascii(a, "'", 1);
    a = c == 0 || text.bytes == 0 ? add_ascii(a, "\\0", 2) : purr_str_add(a, text);
    return add_ascii(a, "'", 1);
}

bool purr_str_contains_char(const purr_str a, const int32_t c)
{
    char bytes[4];
    const purr_str text = char_text(c, bytes);
    return text.bytes > 0 && find(a, text) >= 0;
}

bool purr_str_starts_with_char(const purr_str a, const int32_t c)
{
    char bytes[4];
    const purr_str text = char_text(c, bytes);
    return text.bytes > 0 && purr_str_starts_with(a, text);
}

bool purr_str_ends_with_char(const purr_str a, const int32_t c)
{
    char bytes[4];
    const purr_str text = char_text(c, bytes);
    return text.bytes > 0 && purr_str_ends_with(a, text);
}

int32_t purr_str_index_of_char(const purr_str a, const int32_t c)
{
    char bytes[4];
    const purr_str text = char_text(c, bytes);
    return text.bytes > 0 ? purr_str_index_of(a, text) : -1;
}

purr_str purr_str_replace_char(const purr_str a, const int32_t from, const int32_t to)
{
    char from_bytes[4];
    char to_bytes[4];
    // No character to put in its place takes each `from` out, as replacing with "" does
    return purr_str_replace(a, char_text(from, from_bytes), to == 0 ? PURR_STR_EMPTY : char_text(to, to_bytes));
}

purr_str purr_str_substring_from(const purr_str a, const int32_t start)
{
    return purr_str_substring(a, start, a.chars);
}

static purr_str map_ascii(const purr_str a, const bool upper)
{
    purr_str out = copy(a.ptr, a.bytes);
    char *p = (char *)(uintptr_t)out.ptr;
    for (int32_t i = 0; i < out.bytes; i++) {
        if (upper && p[i] >= 'a' && p[i] <= 'z') p[i] = (char)(p[i] - 'a' + 'A');
        if (!upper && p[i] >= 'A' && p[i] <= 'Z') p[i] = (char)(p[i] - 'A' + 'a');
    }
    return out;
}

purr_str purr_str_to_upper(const purr_str a)
{
    return map_ascii(a, true);
}

purr_str purr_str_to_lower(const purr_str a)
{
    return map_ascii(a, false);
}

static bool is_space(const char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

purr_str purr_str_trim(const purr_str a)
{
    int32_t from = 0;
    int32_t to = a.bytes;
    while (from < to && is_space(a.ptr[from])) from++;
    while (to > from && is_space(a.ptr[to - 1])) to--;
    if (to == a.bytes) return (purr_str){a.ptr + from, a.bytes - from, a.chars - from}; // Spaces are one byte each
    return copy(a.ptr + from, to - from);
}

purr_str purr_str_trim_start(const purr_str a)
{
    int32_t from = 0;
    while (from < a.bytes && is_space(a.ptr[from])) from++;
    return (purr_str){a.ptr + from, a.bytes - from, a.chars - from};
}

purr_str purr_str_trim_end(const purr_str a)
{
    int32_t to = a.bytes;
    while (to > 0 && is_space(a.ptr[to - 1])) to--;
    return (purr_str){a.ptr, to, a.chars - (a.bytes - to)};
}

int32_t purr_str_index_of_from(const purr_str a, const purr_str b, const int32_t from)
{
    const purr_str rest = purr_str_substring_from(a, from);
    const int32_t at = purr_str_index_of(rest, b);
    return at < 0 ? -1 : a.chars - rest.chars + at;
}

int32_t purr_str_last_index_of(const purr_str a, const purr_str b)
{
    for (int32_t at = a.bytes - b.bytes; at >= 0; at--)
        if (memcmp(a.ptr + at, b.ptr, (size_t)b.bytes) == 0) return purr_utf8_chars(a.ptr, at);
    return -1;
}

int32_t purr_str_last_index_of_char(const purr_str a, const int32_t c)
{
    char bytes[4];
    return c > 0 ? purr_str_last_index_of(a, char_text(c, bytes)) : -1;
}

// Room for text of `bytes` bytes, which a count of the game's own made: more than text holds ends the program, saying so
static char *room_for(const uint64_t bytes)
{
    if (bytes > INT32_MAX) scratch_full("text", bytes, true, 0);
    return scratch_alloc((uint32_t)bytes);
}

purr_str purr_str_insert(const purr_str a, const int32_t at, const purr_str piece)
{
    const purr_str before = purr_str_substring(a, 0, at);
    const uint64_t bytes = (uint64_t)a.bytes + (uint64_t)piece.bytes;
    char *to = room_for(bytes);
    memcpy(to, before.ptr, (size_t)before.bytes);
    memcpy(to + before.bytes, piece.ptr, (size_t)piece.bytes);
    memcpy(to + before.bytes + piece.bytes, a.ptr + before.bytes, (size_t)(a.bytes - before.bytes));
    return (purr_str){to, (int32_t)bytes, a.chars + piece.chars};
}

// `piece` over and over in the `bytes` bytes at `to`: what's there already is copied on, twice as much each time
static void fill(char *to, const purr_str piece, const uint64_t bytes)
{
    uint64_t have = (uint64_t)piece.bytes;
    memcpy(to, piece.ptr, (size_t)have);
    while (have < bytes) {
        const uint64_t more = have < bytes - have ? have : bytes - have;
        memcpy(to + have, to, (size_t)more);
        have += more;
    }
}

purr_str purr_str_repeat(const purr_str a, const int32_t count)
{
    if (count <= 0 || a.bytes == 0) return PURR_STR_EMPTY;
    const uint64_t bytes = (uint64_t)a.bytes * (uint64_t)count;
    char *to = room_for(bytes);
    fill(to, a, bytes);
    return (purr_str){to, (int32_t)bytes, a.chars * count};
}

static purr_str pad(const purr_str a, const int32_t width, const int32_t c, const bool left)
{
    char bytes[4];
    const purr_str one = char_text(c, bytes);
    if (width <= a.chars || c == 0 || one.bytes == 0) return a;
    const uint64_t more = ((uint64_t)width - (uint64_t)a.chars) * (uint64_t)one.bytes;
    char *to = room_for(more + (uint64_t)a.bytes);
    fill(left ? to : to + a.bytes, one, more);
    memcpy(left ? to + more : to, a.ptr, (size_t)a.bytes);
    return (purr_str){to, (int32_t)more + a.bytes, width};
}

purr_str purr_str_pad_left(const purr_str a, const int32_t width, const int32_t c)
{
    return pad(a, width, c, true);
}

purr_str purr_str_pad_right(const purr_str a, const int32_t width, const int32_t c)
{
    return pad(a, width, c, false);
}

purr_str purr_str_replace(const purr_str a, const purr_str from, const purr_str to)
{
    if (from.bytes == 0) return a;
    int32_t at = find(a, from);
    if (at < 0) return a;
    purr_str out = PURR_STR_EMPTY;
    int32_t i = 0;
    do {
        out = append(out, a.ptr + i, at - i, purr_utf8_chars(a.ptr + i, at - i));
        out = purr_str_add(out, to);
        i = at + from.bytes;
        at = find((purr_str){a.ptr + i, a.bytes - i, 0}, from);
        if (at >= 0) at += i;
    } while (at >= 0);
    return append(out, a.ptr + i, a.bytes - i, purr_utf8_chars(a.ptr + i, a.bytes - i));
}

// ---------------------------------------------------------------------------
// Text and lists (purr/list.h)

purr_list purr_str_to_bytes(const purr_str a)
{
    return purr_list_from(a.ptr, a.bytes, 1u);
}

bool purr_str_from_bytes(const purr_list bytes, purr_str *text)
{
    *text = PURR_STR_EMPTY;
    const int32_t count = purr_list_count(bytes);
    if (count <= 0) return true;
    char *to = scratch_alloc((uint32_t)count);
    if (purr_handle_where(bytes.at) == PURR_IN_SCRATCH) { // Side by side
        memcpy(to, purr_list_at(bytes, 0, 1u), (size_t)count);
    } else {
        for (int32_t i = 0; i < count; i++) {
            const char *b = purr_list_at(bytes, i, 1u);
            to[i] = b ? *b : '\0';
        }
    }
    if (!purr_utf8_valid(to, count)) return false;
    *text = (purr_str){to, count, purr_utf8_chars(to, count)};
    return true;
}

// As many pieces as a list of text holds in the scratch area's offsets: the
// last one is the rest of the text, whatever separators are in it.
#define SPLIT_MOST ((1 << 28) - 1)

purr_list purr_str_split(const purr_str a, const purr_str separator)
{
    return purr_str_split_kept(a, separator, true);
}

purr_list purr_str_split_kept(const purr_str a, const purr_str separator, const bool empties)
{
    int32_t pieces = 1;
    for (int32_t i = 0; separator.bytes > 0 && pieces < SPLIT_MOST;) {
        const int32_t at = find((purr_str){a.ptr + i, a.bytes - i, 0}, separator);
        if (at < 0) break;
        pieces++;
        i += at + separator.bytes;
    }
    purr_handle list;
    purr_block *b = purr_scratch_block((uint32_t)pieces * (uint32_t)sizeof(purr_text), "a list", &list);
    purr_text *texts = (purr_text *)(b + 1);
    b->b = (uint32_t)pieces;
    int32_t i = 0, count = 0;
    for (int32_t k = 0; k < pieces; k++) {
        const purr_str rest = {a.ptr + i, a.bytes - i, 0};
        const int32_t bytes = k + 1 < pieces ? find(rest, separator) : rest.bytes;
        if (empties || bytes > 0) texts[count++] = purr_text_temp((purr_str){rest.ptr, bytes, purr_utf8_chars(rest.ptr, bytes)});
        i += bytes + separator.bytes;
    }
    b->a = (uint32_t)count;
    return (purr_list){list};
}

purr_list purr_str_split_char(const purr_str a, const int32_t separator)
{
    return purr_str_split_char_kept(a, separator, true);
}

purr_list purr_str_split_char_kept(const purr_str a, const int32_t separator, const bool empties)
{
    char bytes[4];
    return purr_str_split_kept(a, separator ? char_text(separator, bytes) : PURR_STR_EMPTY, empties); // '\0' is no character
}

// ---------------------------------------------------------------------------
// Text in fields

#define TEXT_WHERE(at) purr_handle_where(at)
#define TEXT_OFFSET(at) purr_handle_offset(at)

PURR_THREAD_LOCAL purr_heaps *purr_world_heaps[PURR_WORLD_HEAPS]; // By a `where`'s world: the scratch area's stays NULL

void purr_text_use(purr_heaps *match_heap, purr_heaps *local_heap)
{
    purr_world_heaps[PURR_IN_MATCH] = match_heap;
    purr_world_heaps[PURR_IN_LOCAL] = local_heap;
}

void purr_text_use_verified(const purr_heaps *verified_heap)
{
    purr_world_heaps[PURR_IN_VERIFIED] = (purr_heaps *)(uintptr_t)verified_heap; // Read only (purr_heap_read)
}

void purr_text_keep(purr_heaps *kept[PURR_WORLD_HEAPS])
{
    memcpy(kept, purr_world_heaps, sizeof purr_world_heaps);
}

void purr_text_put_back(purr_heaps *const kept[PURR_WORLD_HEAPS])
{
    memcpy(purr_world_heaps, kept, sizeof purr_world_heaps);
}

static purr_str view_block(const purr_heap *heap, const uint64_t offset)
{
    const purr_block *b = purr_heap_block(heap, offset);
    return (purr_str){(const char *)(b + 1), (int32_t)b->a, (int32_t)b->b};
}

purr_str purr_text_read(const purr_heaps *heaps, const purr_text t)
{
    return t.at ? view_block(purr_heaps_read(heaps, t.at), TEXT_OFFSET(t.at)) : PURR_STR_EMPTY;
}

purr_str purr_text_view(const purr_text t)
{
    if (!t.at) return PURR_STR_EMPTY;
    const uint32_t where = TEXT_WHERE(t.at);
    const uint64_t offset = TEXT_OFFSET(t.at);
    if (where == PURR_IN_SCRATCH) {
        const purr_block *b = (const purr_block *)(uintptr_t)purr_scratch_at(offset);
        return (purr_str){(const char *)(b + 1), (int32_t)b->a, (int32_t)b->b};
    }
    const purr_heap *heap = purr_heap_read(where);
    return heap ? view_block(heap, offset) : PURR_STR_EMPTY;
}

purr_text purr_text_temp(const purr_str value)
{
    if (value.bytes == 0) return (purr_text){0};
    // A header, like a heap block's, at an 8-aligned offset (for its link), then the text and a NUL
    const uint64_t at = scratch_take((uint64_t)sizeof(purr_block) + (uint32_t)value.bytes + 1u, 8u, "text");
    purr_block *b = (purr_block *)(uintptr_t)purr_scratch_at(at);
    *b = (purr_block){0, (uint32_t)value.bytes, (uint32_t)value.chars};
    char *bytes = (char *)(b + 1);
    memcpy(bytes, value.ptr, (size_t)value.bytes);
    bytes[value.bytes] = '\0';
    return (purr_text){purr_handle_of(PURR_IN_SCRATCH, at)};
}

// A block in `heap` holding `value`, tagged as `where`'s.
static purr_handle heap_copy(purr_heap *heap, const uint32_t where, const purr_str value)
{
    const uint64_t block = purr_heap_alloc(heap, (uint32_t)value.bytes + 1u);
    purr_block *b = purr_heap_write(heap, block);
    b->a = (uint32_t)value.bytes;
    b->b = (uint32_t)value.chars;
    char *bytes = (char *)(b + 1);
    memcpy(bytes, value.ptr, (size_t)value.bytes);
    bytes[value.bytes] = '\0';
    return purr_handle_of(where, block);
}

void purr_text_set(purr_text *field, const purr_str value, const uint32_t where)
{
    purr_heap *heap = purr_heap_of(where);
    if (!heap) {
        *field = purr_text_temp(value);
        return;
    }
    // The new text first: `value` may be the old text itself.
    const purr_handle at = value.bytes > 0 ? heap_copy(heap, where, value) : 0u;
    purr_text_release(field, where);
    field->at = at;
}

void purr_text_own(purr_text *field, const uint32_t where)
{
    purr_heap *heap = purr_heap_of(where);
    if (!heap || !field->at) return;
    field->at = heap_copy(heap, where, purr_text_view(*field));
}

void purr_text_capture(purr_text *field, purr_heaps *dst, const uint32_t where)
{
    if (!dst || !field || !field->at) return;
    purr_heap *target = purr_heaps_of(dst, 0u);
    if (TEXT_WHERE(field->at) != PURR_IN_SCRATCH && purr_heap_of(TEXT_WHERE(field->at)) == target) return;
    const purr_str view = purr_text_view(*field);
    field->at = view.bytes > 0 ? heap_copy(target, where, view) : 0u;
}

void purr_str_capture(purr_str *s, purr_heaps *dst, const uint32_t where)
{
    if (!s) return;
    if (!dst || !s->bytes) {
        *s = PURR_STR_EMPTY;
        return;
    }
    purr_heap *target = purr_heaps_of(dst, 0u);
    const purr_handle at = heap_copy(target, where, *s);
    *s = view_block(target, TEXT_OFFSET(at));
}

void purr_text_release(purr_text *field, const uint32_t where)
{
    if (!purr_heap_of(where) || !field->at || !purr_handle_in(field->at, where)) return;
    // Its block's own heap: the one of the run it was made in (purr/heap.h, A heap in runs)
    purr_heap_release(purr_heap_of(TEXT_WHERE(field->at)), TEXT_OFFSET(field->at));
    field->at = 0;
}

// ---------------------------------------------------------------------------
// For purr/list.h

void *purr_scratch_memory(const size_t bytes)
{
    return purr_scratch_at(scratch_take(bytes ? (uint64_t)bytes : 1u, 16u, "memory"));
}

purr_block *purr_scratch_block(const uint64_t bytes, const char *what, purr_handle *at)
{
    const uint64_t offset = scratch_take((uint64_t)sizeof(purr_block) + bytes, 16u, what);
    purr_block *b = (purr_block *)(uintptr_t)purr_scratch_at(offset);
    *b = (purr_block){0, 0, 0};
    *at = purr_handle_of(PURR_IN_SCRATCH, offset);
    return b;
}
