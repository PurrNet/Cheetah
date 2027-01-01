#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <stddef.h>

#include "purr/color.h"
#include "purr/devices.h"
#include "purr/entity.h"
#include "purr/heap.h"
#include "purr/math.h"
#include "purr/player.h"
#include "purr/rect.h"

// Purr's `string`: text as a value. Generated code builds, joins, formats
// and compares it with the functions below.
//
// A purr_str is a view: where the text is, its length in bytes (UTF-8) and in
// characters (code points), which is what Purr's Length counts. Text that
// code makes (joining, formatting, Substring) goes in the scratch area, which
// the code that ran it clears once it's done: a system for each entity, a
// view, a handler. The byte after the text can always be read, and it's
// usually a NUL; purr_str_c gives C text either way.
//
// Everything here is deterministic: numbers become text through exact integer
// arithmetic, never printf, so the same value gives the same bytes on every
// platform. Nothing fails: the scratch area grows as it needs, so text of any
// size can be made; only running out of memory ends the program.

typedef struct purr_str {
    const char *ptr;
    int32_t bytes;
    int32_t chars;
} purr_str;

#define PURR_STR_EMPTY ((purr_str){"", 0, 0})

// The scratch area is a stack of bytes, one per thread, in pieces it adds as
// it needs (see purr_scratch_at). A piece is a whole number of slots of
// PURR_SCRATCH_BYTES, and the area starts with one; the first stays, and the
// others go when the area goes back to a mark from before them.
#define PURR_SCRATCH_SHIFT 20u
#define PURR_SCRATCH_BYTES (1u << PURR_SCRATCH_SHIFT)

// The scratch area: where it is now, and going back there, which frees
// everything made since. Generated code does both around every row of a
// system that makes text or lists, where nothing was made most of the time,
// so they're inline: only a reset that frees something calls
// purr_scratch_reset_to. purr_scratch_top is this thread's top of the area.
// A mark is an offset into the area: a uint64_t, as every offset is.
extern PURR_THREAD_LOCAL uint64_t purr_scratch_top;
// Counts the times this thread's area went back to a mark, which may let its
// memory go: a list cache of a scratch list holds while it's the same
// (purr/list.h, purr_list_cache)
extern PURR_THREAD_LOCAL uint32_t purr_scratch_moves;
void purr_scratch_reset_to(uint64_t mark);
static inline uint64_t purr_scratch_mark(void)
{
    return purr_scratch_top;
}
static inline void purr_scratch_reset(const uint64_t mark)
{
    if (mark < purr_scratch_top) purr_scratch_reset_to(mark);
}
// Whether a system runs here that makes its objects as its rows' own (purr/store.h, purr_stores_rows): what it makes in the
// area is there until the row is done
extern PURR_THREAD_LOCAL bool purr_scratch_rows;
// ...for the engine's code that calls the game's in between, as a sort does its comparison: `before` is the mark it first
// called that at. Where that made anything, one of the row's objects can have it, and all stays until the row is done.
static inline void purr_scratch_reset_called(const uint64_t mark, const uint64_t before)
{
    if (!purr_scratch_rows || purr_scratch_top == before) purr_scratch_reset(mark);
}
// Frees this thread's scratch area; the next text made allocates it again.
// For hot reloading, before a game's library is unloaded (purr/host.h).
void purr_scratch_free(void);

// A worker group can lend one allocation to an empty thread for the duration
// of a job. Nothing points into it between jobs, including the thread itself.
typedef struct purr_scratch_cache {
    char *memory;
    uint64_t slots;
} purr_scratch_cache;

void purr_scratch_borrow(purr_scratch_cache cache);
purr_scratch_cache purr_scratch_return(void);
// Lets go of this thread's spare piece (what the area kept of a piece it let
// go, for the next) if nothing took it for `idle_ns`, or at once for 0; says
// whether it still keeps one. The area does it itself now and then, as does a
// thread leaving a tick's work (purr/jobs.h), and purr_memory_wait.
bool purr_scratch_trim(uint64_t idle_ns);

// How numbers are written, as in C# format strings with the invariant culture:
// PURR_FORMAT('F', 2) is "F2", two decimals; 'N' puts a ',' between thousands
// too, 'P' is a percent ("12.5 %"), 'D' and 'X' are a whole number's. 0 is the
// default: the shortest text that reads back as the same float, or an int's
// digits. F, N, P and a pattern round as Unity's C# does: a float's first 15
// significant digits (7 of a float), a half up, then a half away from zero at
// the decimals; what rounds to 0 has no '-'.
#define PURR_FORMAT(letter, digits) ((int32_t)(letter) << 8 | (int32_t)(digits))
// A pattern of C#'s `0`, `#`, `.` and `,` ("#,##0.00", "00.000"): the integer
// digits it writes at least, whether it puts a ',' between thousands, the
// decimals it writes at least and at most, and the thousands it divides by
// (a ',' just before the point). Each count is under 64, `thousands` under 4.
#define PURR_PATTERN(least, grouped, least_decimals, decimals, thousands)                                   \
    ((int32_t)(thousands) << 29 | (int32_t)(grouped) << 28 | (int32_t)(least) << 22                          \
     | (int32_t)(least_decimals) << 16 | (int32_t)'#' << 8 | (int32_t)(decimals))

// Joining: `a` followed by the value. When `a` is the newest text in the
// scratch area, it grows in place, so a chain of joins copies once.
purr_str purr_str_add(purr_str a, purr_str b);
purr_str purr_str_add_cstr(purr_str a, const char *s);
purr_str purr_str_add_int(purr_str a, int32_t v, int32_t format);
purr_str purr_str_add_long(purr_str a, int64_t v, int32_t format);
purr_str purr_str_add_float(purr_str a, float v, int32_t format);
purr_str purr_str_add_double(purr_str a, double value, int32_t format);
purr_str purr_str_add_d2(purr_str a, purr_double2 value, int32_t format);
purr_str purr_str_add_d3(purr_str a, purr_double3 value, int32_t format);
purr_str purr_str_add_d4(purr_str a, purr_double4 value, int32_t format);
purr_str purr_str_add_bool(purr_str a, bool v);
purr_str purr_str_add_entity(purr_str a, purr_entity e, bool local);
purr_str purr_str_add_player(purr_str a, purr_player_id p);
purr_str purr_str_add_i2(purr_str a, purr_int2 v, int32_t format);
purr_str purr_str_add_i3(purr_str a, purr_int3 v, int32_t format);
purr_str purr_str_add_i4(purr_str a, purr_int4 v, int32_t format);
purr_str purr_str_add_f2(purr_str a, purr_float2 v, int32_t format);
purr_str purr_str_add_f3(purr_str a, purr_float3 v, int32_t format);
purr_str purr_str_add_f4(purr_str a, purr_float4 v, int32_t format);
purr_str purr_str_add_q(purr_str a, purr_quaternion v, int32_t format);
purr_str purr_str_add_color(purr_str a, purr_color v, int32_t format);
purr_str purr_str_add_rect(purr_str a, purr_rect v, int32_t format);

// Text read from C: `s` measured, not copied.
purr_str purr_str_from_cstr(const char *s);

// Text an extern function returned: a copy in the scratch area, since C may
// reuse its memory, and empty for NULL.
purr_str purr_str_copy_cstr(const char *s);

// Text for C: `s` itself when a NUL follows it, or a copy that ends in one.
const char *purr_str_c(purr_str s);

// Comparing and searching, byte by byte. Positions and lengths count
// characters; out of range, they're clamped, as Purr is forgiving.
bool purr_str_eq(purr_str a, purr_str b);
// Which of two texts comes first, as Purr's `a.CompareTo(b)`: -1, 0 or 1. Their bytes, compared as UTF-8 keeps
// them, then their lengths: a text that starts another comes before it. That is code point by code point, the
// same on every machine (.NET's ordinal goes by UTF-16 unit, and differs from it only in putting U+10000 and
// up before U+E000 to U+FFFF). Any bytes, UTF-8 or not; nothing is allocated.
int32_t purr_str_compare(purr_str a, purr_str b);
// Compared with ASCII's letters in capitals (`upper`) or small, with no copy made of either: what purr_str_compare and
// purr_str_eq give of purr_str_to_upper's (purr_str_to_lower's) copies of both. purrc writes them for
// `a.ToUpper().CompareTo(b.ToUpper())` and `a.ToUpper() == b.ToUpper()`, and purr_str_folds_to for a side alone,
// `a.ToUpper() == b`.
int32_t purr_str_compare_folded(purr_str a, purr_str b, bool upper);
bool purr_str_eq_folded(purr_str a, purr_str b);
bool purr_str_folds_to(purr_str a, purr_str b, bool upper);
// How a sort reads its texts (purr_list_sort_text): as they are, or with ASCII's letters in capitals or small
enum { PURR_FOLD_NONE = 0, PURR_FOLD_UPPER = 1, PURR_FOLD_LOWER = 2 };
// The first byte from `from` where the two differ, read so, or the shorter's length
int32_t purr_str_same_until(purr_str a, purr_str b, int32_t from, int fold);
// Eight bytes from `from`, read so, as a number that sorts as they do; zeros past the end
uint64_t purr_str_sort_bytes(purr_str a, int32_t from, int fold);
bool purr_str_contains(purr_str a, purr_str b);
bool purr_str_starts_with(purr_str a, purr_str b);
bool purr_str_ends_with(purr_str a, purr_str b);
int32_t purr_str_index_of(purr_str a, purr_str b); // -1 if it's not there
purr_str purr_str_substring(purr_str a, int32_t start, int32_t length);
purr_str purr_str_substring_from(purr_str a, int32_t start);
purr_str purr_str_to_upper(purr_str a); // ASCII letters only
purr_str purr_str_to_lower(purr_str a);
purr_str purr_str_trim(purr_str a);
purr_str purr_str_trim_start(purr_str a);
purr_str purr_str_trim_end(purr_str a);
// Where `b` is first from character `from` on, and where it last is, by `a`'s characters: -1 if it's not there
int32_t purr_str_index_of_from(purr_str a, purr_str b, int32_t from);
int32_t purr_str_last_index_of(purr_str a, purr_str b);
int32_t purr_str_last_index_of_char(purr_str a, int32_t c);
purr_str purr_str_insert(purr_str a, int32_t at, purr_str piece); // Before character `at`: at an end past either
purr_str purr_str_repeat(purr_str a, int32_t count); // "" for none
// At least `width` characters, the ones it lacks `fill`s before it or after it: as it is with '\0', which is none
purr_str purr_str_pad_left(purr_str a, int32_t width, int32_t fill);
purr_str purr_str_pad_right(purr_str a, int32_t width, int32_t fill);
purr_str purr_str_replace(purr_str a, purr_str from, purr_str to);

// Numbers out of text: `int.TryParse(text, out value)` and the like. True,
// with the number in `*value`, when the whole text is one: digits, with a `-`
// before them for a negative one, and for a float a point among them and an
// exponent after (`-12.5`, `.5`, `5.`, `1e-3`, `2.5E+10`). No spaces, no `+`
// before it, no hex, no words for infinity or NaN. False, with zero in
// `*value`, for anything else, and for a number the type doesn't hold: an int
// past its range, a float past the biggest one. A float is the one nearest
// the number, a tie going to the even one, worked out with exact integer
// arithmetic, never strtof: the same text gives the same bits on every
// platform, and what purr_str_add_float writes reads back as the float it
// was. Double parsing and formatting apply the same rules at binary64 precision.
bool purr_str_parse_int(purr_str text, int32_t *value);
bool purr_str_parse_long(purr_str text, int64_t *value);
bool purr_str_parse_float(purr_str text, float *value);
bool purr_str_parse_double(purr_str text, double *value);

// Whether `count` bytes are UTF-8 through and through: every one part of a
// character, in its shortest form, none half of a UTF-16 pair.
bool purr_utf8_valid(const char *bytes, int32_t count);

// ---------------------------------------------------------------------------
// Purr's `char`: one character, a Unicode code point, as an int32_t. 0 is no
// character: what reading past a text's ends gives, and what text shows as
// nothing. A character of text is a byte that starts one and the bytes that
// continue it, which is how a text's length counts them; bytes that are no
// character's UTF-8 read as U+FFFD.

// char(code): the character with that code point, or 0 for a number none has:
// under 0, past U+10FFFF, or half of a UTF-16 pair.
static inline int32_t purr_char_of(const int32_t code)
{
    return code < 0 || code > 0x10FFFF || (code >= 0xD800 && code < 0xE000) ? 0 : code;
}

// What the two below do for text that isn't a byte a character.
int32_t purr_str_char_wide(purr_str a, int32_t index);
int32_t purr_str_next_wide(purr_str a, int32_t *at);

// text[index]: the character there, counting characters, or 0 past either
// end. Text of a byte a character (its two counts say so) has it at that
// byte; any other is walked to it.
static inline int32_t purr_str_char(const purr_str a, const int32_t index)
{
    if (a.bytes == a.chars && (uint32_t)index < (uint32_t)a.bytes && (unsigned char)a.ptr[index] < 0x80u) return a.ptr[index];
    return purr_str_char_wide(a, index);
}

// foreach over text: the character that starts at byte `*at`, which moves to
// the one after it. 0 once the text is done.
static inline int32_t purr_str_next(const purr_str a, int32_t *at)
{
    const uint32_t from = (uint32_t)*at;
    if (a.bytes == a.chars && from < (uint32_t)a.bytes && (unsigned char)a.ptr[from] < 0x80u) {
        *at = (int32_t)from + 1;
        return a.ptr[from];
    }
    return purr_str_next_wide(a, at);
}

// Joining: `a` followed by the character, and nothing for 0. Quoted is how a
// value shows one inside it, 'a', with '\0' for 0.
purr_str purr_str_add_char(purr_str a, int32_t c);
purr_str purr_str_add_char_quoted(purr_str a, int32_t c);

// Text's members that take text, taking a character.
bool purr_str_contains_char(purr_str a, int32_t c);
bool purr_str_starts_with_char(purr_str a, int32_t c);
bool purr_str_ends_with_char(purr_str a, int32_t c);
int32_t purr_str_index_of_char(purr_str a, int32_t c); // -1 if it's not there
purr_str purr_str_replace_char(purr_str a, int32_t from, int32_t to);

// Counts the characters of UTF-8 text.
int32_t purr_utf8_chars(const char *bytes, int32_t count);

// A code point as UTF-8, into `out` (4 bytes at most); returns how many bytes,
// or 0 for what isn't a character.
int purr_utf8_encode(uint32_t c, char *out);

// What was typed, as text (`Devices.keyboard.text`): in the scratch area.
purr_str purr_str_typed(const purr_typed *typed);

// ---------------------------------------------------------------------------
// Text in fields: of components, singletons, structs and events.
//
// A purr_text is where a field's text is: in a world's heap, or in the
// scratch area, which the top two bits say. It holds no pointer, so a world
// is the same bytes on every machine.
//
// Text in memory that's part of a world (its components, singletons and
// command queue) is the world's own: it has a block in the world's heap,
// which goes back when the text changes or leaves the world. Text anywhere
// else, like a struct copied into a local, only borrows: it points at the
// heap text it was copied from, which stays until the running code is done,
// or at a copy in the scratch area. Generated code says which with `where`:
// the world whose memory the field is in (PURR_IN_MATCH or PURR_IN_LOCAL), or
// PURR_IN_SCRATCH for memory that's no world's. A function changing a `mut`
// struct gets its `where` along with it, so it works the same on a
// component's field and on a local.
//
// Heap text never changes once it's written: changing a field writes new text
// and releases the old, so a copy made before still reads the old text.

// A handle: a block's tagged offset, where the block is (PURR_IN_*) in its top
// two bits and its offset there in the rest. 0 is no block. The text, lists,
// maps, sets and grids of fields hold one each (`at`).
//
// A world has a heap for each owner of text and lists (purr/heap.h, A world's
// heaps), so a block in a world also says which: its heap's id, in the
// handle's low PURR_HEAP_ID_BITS, below the block's offset in that heap. A
// block starts at a multiple of 16, so its offset is kept from bit 8 up and a
// handle stays a few bytes as a varint. A `where` says the same: the world in
// its low two bits and the heap's id above them, so PURR_IN_MATCH alone is the
// match's own heap. An owner's heap is in runs (purr/heap.h, A heap in runs):
// a block also says which run's it is in, above its offset, and a `where`
// which run's heap blocks made there go in, above the id. So a handle is in a
// field's memory when its `where` is the field's but for the run
// (purr_handle_in): a run's rows have blocks made in other runs. The scratch
// area's handles have no id or run: their offset is all 62 bits.
typedef uint64_t purr_handle;
#define PURR_WHERE_SHIFT 62u
#define PURR_HANDLE_OFFSET ((UINT64_C(1) << PURR_WHERE_SHIFT) - 1u)
#define PURR_WHERE_WORLD 3u        // A `where`'s world: PURR_IN_*
#define PURR_WHERE_HEAP_SHIFT 2u   // ...and from here up, the id of its heap
#define PURR_HANDLE_BLOCK_SHIFT 8u // A world's handle: its block's offset from here up, and below it the id

// Where memory is, for `where` arguments, and in the top two bits of a
// block's tagged offset.
#define PURR_IN_MATCH 0u
#define PURR_IN_LOCAL 1u
#define PURR_IN_SCRATCH 2u
// The world the server has confirmed, beside the one a frame shows: only in a
// block's tagged offset, never a `where`, as nothing is written there. What a
// view takes `verified` is a copy whose text, lists, maps, sets and grids say
// so (purr_confirmed), and reading them goes to that world's heap.
#define PURR_IN_VERIFIED 3u

// A world's `where` for the heap with that id.
#define PURR_WHERE(world, id) ((uint32_t)(world) | (uint32_t)(id) << PURR_WHERE_HEAP_SHIFT)
// ...of an owner a system changes in runs: what this thread makes there goes
// in the heap of the run it is on (purr/heap.h), the owner's first outside runs.
#define PURR_WHERE_RUN(world, id) (PURR_WHERE(world, id) | purr_heap_run_where)
// A `where` without its run: whose memory, whichever run's heap.
#define PURR_WHERE_OWNER ((1u << PURR_WHERE_RUN_SHIFT) - 1u)

// Where a handle's block is (a world, its heap's id and the run, or
// PURR_IN_SCRATCH), the world alone, its offset there, and the handle of an
// offset there.
static inline uint32_t purr_handle_world(const purr_handle at)
{
    return (uint32_t)(at >> PURR_WHERE_SHIFT);
}
static inline uint32_t purr_handle_where(const purr_handle at)
{
    const uint32_t world = (uint32_t)(at >> PURR_WHERE_SHIFT);
    if (world == PURR_IN_SCRATCH) return world;
    // The run, moved from its place in a handle to its place in a `where` in one go
    return PURR_WHERE(world, (uint32_t)at & (PURR_HEAP_IDS - 1u))
         | ((uint32_t)(at >> (PURR_HANDLE_RUN_SHIFT - PURR_WHERE_RUN_SHIFT)) & (PURR_HEAP_RUNS - 1u) << PURR_WHERE_RUN_SHIFT);
}
static inline purr_handle purr_handle_offset(const purr_handle at)
{
    if ((uint32_t)(at >> PURR_WHERE_SHIFT) == PURR_IN_SCRATCH) return at & PURR_HANDLE_OFFSET;
    return (at & ((UINT64_C(1) << PURR_HANDLE_RUN_SHIFT) - 1u)) >> PURR_HEAP_ID_BITS << 4;
}
static inline purr_handle purr_handle_of(const uint32_t where, const purr_handle offset)
{
    const uint32_t world = where & PURR_WHERE_WORLD;
    if (world == PURR_IN_SCRATCH) return (purr_handle)world << PURR_WHERE_SHIFT | offset;
    return (purr_handle)world << PURR_WHERE_SHIFT | (purr_handle)(where >> PURR_WHERE_RUN_SHIFT & (PURR_HEAP_RUNS - 1u)) << PURR_HANDLE_RUN_SHIFT
         | offset << PURR_HANDLE_BLOCK_SHIFT | (where >> PURR_WHERE_HEAP_SHIFT & (PURR_HEAP_IDS - 1u));
}
// Whether a handle's block is in the memory `where` says: the same world and
// heap, whichever run's.
static inline bool purr_handle_in(const purr_handle at, const uint32_t where)
{
    return ((purr_handle_where(at) ^ where) & PURR_WHERE_OWNER) == 0;
}

typedef struct purr_text {
    purr_handle at; // 0: empty. Otherwise the block's offset, and where in the top two bits
} purr_text;

// The pack (purr/pack.h): a game's assets, in a region every world can name
// and none holds, in the top half of the scratch area's offsets. A handle into
// it says PURR_IN_SCRATCH with an offset from here on, which the scratch area
// itself never reaches.
#define PURR_PACK_BASE (UINT64_C(1) << 61)

static inline bool purr_pack_holds(const purr_handle at)
{
    return purr_handle_where(at) == PURR_IN_SCRATCH && purr_handle_offset(at) >= PURR_PACK_BASE;
}

// The heap a grid of the pack's cache names (purr_grid_cached_peek): one
// whose `moves` never changes, so the cache holds. Defined in pack.c.
extern purr_heap purr_pack_still;

// The heaps of the worlds generated code runs with: the match's (or NULL),
// and the local world's (or NULL).
void purr_text_use(purr_heaps *match_heap, purr_heaps *local_heap);

// The heap of the world the server has confirmed, for a frame's views to read
// (or NULL): the match's own where there's one world.
void purr_text_use_verified(const purr_heaps *verified_heap);
// This thread's heaps as they are, and those put back: around code that sets them to worlds of its own, on a thread
// that may be in the midst of others'. It's this copy of the engine's (purr/engine.h).
#define PURR_WORLD_HEAPS 4
void purr_text_keep(purr_heaps *kept[PURR_WORLD_HEAPS]);
void purr_text_put_back(purr_heaps *const kept[PURR_WORLD_HEAPS]);

// This thread's: the heaps purr_text_use set, by `where`, the scratch area,
// as the start of each of its slots (NULL where it has no piece; the table
// grows as the area does), and the pack's region as purr_pack_use last saw it
// (NULL for none). They're here for the functions below, which run for every
// element code reads or writes, so they inline.
extern PURR_THREAD_LOCAL purr_heaps *purr_world_heaps[PURR_WORLD_HEAPS];
extern PURR_THREAD_LOCAL char **purr_scratch_slots;
extern PURR_THREAD_LOCAL char *purr_pack_memory;

// The byte at an offset into the scratch area: its slot's start and the rest,
// or the pack's byte from PURR_PACK_BASE on. A piece is a run of whole slots
// in one allocation, so an offset in it is as far from its slot's start as
// from the piece's memory, and whatever is in one piece (a list's elements, a
// text's bytes) is side by side, as the pack's region is.
static inline char *purr_scratch_at(const uint64_t offset)
{
    if (offset >= PURR_PACK_BASE) return purr_pack_memory + (size_t)(offset - PURR_PACK_BASE);
    return purr_scratch_slots[offset >> PURR_SCRATCH_SHIFT] + (offset & (PURR_SCRATCH_BYTES - 1u));
}

// The heap of a `where` in the match or the local world, as purr_text_use set
// them: the one with its id. NULL for PURR_IN_SCRATCH.
static inline purr_heap *purr_heap_of(const uint32_t where)
{
    const uint32_t world = where & PURR_WHERE_WORLD;
    purr_heaps *heaps = world == PURR_IN_MATCH || world == PURR_IN_LOCAL ? purr_world_heaps[world] : NULL;
    return heaps ? purr_heaps_of(heaps, where >> PURR_WHERE_HEAP_SHIFT) : NULL;
}

// The heap a tagged offset's block is read from, by its `where`
// (purr_handle_where): a world's, the confirmed one's too, or NULL for the
// scratch area's. Only to read: what changes a block finds its heap with
// purr_heap_of, which the confirmed world's is never.
static inline const purr_heap *purr_heap_read(const uint32_t where)
{
    purr_heaps *heaps = purr_world_heaps[where & PURR_WHERE_WORLD];
    return heaps ? purr_heaps_of(heaps, where >> PURR_WHERE_HEAP_SHIFT) : NULL;
}

// The heap a handle's block is in among `heaps`, another world's than this
// thread's: for code handed a world to read.
static inline const purr_heap *purr_heaps_read(const purr_heaps *heaps, const purr_handle at)
{
    return purr_heaps_of((purr_heaps *)(uintptr_t)heaps, purr_handle_where(at) >> PURR_WHERE_HEAP_SHIFT);
}

// A tagged offset from a value copied out of the confirmed world, where it
// said the match, as that world's own does: the same block, read there.
static inline purr_handle purr_confirmed(const purr_handle at)
{
    return at && purr_handle_world(at) == PURR_IN_MATCH ? at | (purr_handle)PURR_IN_VERIFIED << PURR_WHERE_SHIFT : at;
}

// Reading: a view of the text, which lasts until the running code is done.
purr_str purr_text_view(purr_text t);

// A world's own text, read from outside, like a host reading a component.
purr_str purr_text_read(const purr_heaps *heaps, purr_text t);

// Writing a field: its own copy of `value` if the field is part of a world
// (the old text is released), or a borrowed one.
void purr_text_set(purr_text *field, purr_str value, uint32_t where);

// A value just copied into a world, such as a spawn's components going into
// the command queue: its borrowed text becomes the world's own copy.
void purr_text_own(purr_text *field, uint32_t where);
// Moves text directly from the currently-mounted heaps/scratch into a worker's
// private heap `dst`, tagged as `where`, without an intermediate scratch copy.
void purr_text_capture(purr_text *field, purr_heaps *dst, uint32_t where);
void purr_str_capture(purr_str *s, purr_heaps *dst, uint32_t where);

// A world's own text leaving it, as its entity goes: freed once the running
// code is done.
void purr_text_release(purr_text *field, uint32_t where);

// Text for a value being built, like a struct literal's field: a borrowed
// copy in the scratch area.
purr_text purr_text_temp(purr_str value);

// For purr/list.h, which keeps its blocks the way text does.

// Memory for code as it runs, of any size, 16-byte aligned: in the scratch
// area, freed once it goes back to a mark from before it.
void *purr_scratch_memory(size_t bytes);

// A block in the scratch area with room for `bytes` after its header, 16-byte
// aligned: its header, and `at` gets its tagged offset. `what` ("a list") is
// for the message when it can't be made: the area grows as it needs, so that's
// only when memory runs out, which ends the program.
purr_block *purr_scratch_block(uint64_t bytes, const char *what, purr_handle *at);

// A tagged offset's block, or NULL for 0: to read, and to change (a world's
// is made its own, apart from its snapshots: see purr/page.h).
static inline purr_block *purr_block_at(const purr_handle at)
{
    if (!at) return NULL;
    const purr_handle offset = purr_handle_offset(at);
    if (purr_handle_where(at) == PURR_IN_SCRATCH) return (purr_block *)(uintptr_t)purr_scratch_at(offset);
    const purr_heap *heap = purr_heap_read(purr_handle_where(at));
    return heap ? purr_heap_block(heap, offset) : NULL;
}

static inline purr_block *purr_block_write(const purr_handle at)
{
    if (!at) return NULL;
    const purr_handle offset = purr_handle_offset(at);
    if (purr_handle_where(at) == PURR_IN_SCRATCH) return (purr_block *)(uintptr_t)purr_scratch_at(offset);
    purr_heap *heap = purr_heap_of(purr_handle_where(at));
    return heap ? purr_heap_write(heap, offset) : NULL;
}

// A `mut string` parameter: the caller's text, a field's or a local's, which
// the function reads and changes.
typedef struct purr_textref {
    purr_text *field; // A field's text, or NULL
    purr_str *local;  // Or a local's
    uint32_t where;   // The field's: whose memory it's in
} purr_textref;

static inline purr_str purr_textref_get(const purr_textref r)
{
    return r.field ? purr_text_view(*r.field) : *r.local;
}

static inline void purr_textref_set(const purr_textref r, const purr_str value)
{
    if (r.field) purr_text_set(r.field, value, r.where);
    else *r.local = value;
}
