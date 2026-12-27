// Unity's text assets, read as a tree of maps, sequences and scalars (unity_yaml.h).

#include "unity_yaml.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { YAML_CHUNK_MIN = 64 * 1024 };

struct yaml_chunk {
    yaml_chunk *next;
    size_t used, cap;
    unsigned char *data;
};

typedef struct yaml_arena {
    yaml_chunk *head;
    size_t total_bytes;
} yaml_arena;

typedef struct line {
    const char *text; // Where it starts
    int length;       // Without its line break
    int indent;       // Spaces before what it says
} line;

typedef struct reader {
    line *lines;
    int count;
    int at; // The next line
    yaml_arena *arena;
} reader;

static void *arena_alloc(yaml_arena *a, const size_t size, const size_t align)
{
    const size_t mask = align - 1u;
    yaml_chunk *c = a->head;
    size_t off = c ? (c->used + mask) & ~mask : 0;
    if (!c || off + size > c->cap) {
        // A small ScriptableObject can stay pinned until all of its rows are emitted.
        size_t cap = c ? YAML_CHUNK_MIN : 4096;
        if (cap < size) cap = size;
        c = malloc(sizeof *c + cap);
        if (!c) abort();
        c->next = a->head;
        c->used = 0;
        c->cap = cap;
        c->data = (unsigned char *)(c + 1);
        a->head = c;
        a->total_bytes += sizeof *c + cap;
        off = 0;
    }
    void *p = c->data + off;
    c->used = off + size;
    return p;
}

static void *arena_calloc(yaml_arena *a, const size_t size)
{
    void *p = arena_alloc(a, size ? size : 1, 8);
    memset(p, 0, size ? size : 1);
    return p;
}

static char *copy(yaml_arena *a, const char *text, const size_t n)
{
    char *out = arena_alloc(a, n + 1, 1);
    if (n) memcpy(out, text, n);
    out[n] = '\0';
    return out;
}

static yaml_node *scalar(yaml_arena *a, char *text)
{
    yaml_node *n = arena_calloc(a, sizeof *n);
    n->kind = YAML_SCALAR;
    n->text = text;
    return n;
}

static void add(yaml_arena *a, yaml_node *n, char *key, yaml_node *item)
{
    if (n->count == 0 || (n->count >= 4 && (n->count & (n->count - 1)) == 0)) {
        const size_t cap = n->count ? (size_t)n->count * 2 : 4;
        yaml_node **new_items = arena_alloc(a, sizeof *new_items * cap, 8);
        if (n->count) memcpy(new_items, n->items, sizeof *new_items * (size_t)n->count);
        n->items = new_items;
        if (n->kind == YAML_MAP) {
            char **new_keys = arena_alloc(a, sizeof *new_keys * cap, 8);
            if (n->count) memcpy(new_keys, n->keys, sizeof *new_keys * (size_t)n->count);
            n->keys = new_keys;
        }
    }
    if (n->kind == YAML_MAP) n->keys[n->count] = key;
    n->items[n->count++] = item;
}

static bool blank(const line *l)
{
    for (int i = l->indent; i < l->length; i++) {
        if (l->text[i] == '#') return true;
        if (l->text[i] != ' ' && l->text[i] != '\r') return false;
    }
    return true;
}

// The next line that says something, or NULL at the document's end.
static const line *peek(reader *r)
{
    while (r->at < r->count && blank(&r->lines[r->at])) r->at++;
    return r->at < r->count ? &r->lines[r->at] : NULL;
}

static bool is_item(const line *l)
{
    const char *t = l->text + l->indent;
    const int left = l->length - l->indent;
    return left >= 1 && t[0] == '-' && (left == 1 || t[1] == ' ');
}

// Where a map entry's `:` is in `t` (n characters), outside quotes and flow, or -1.
static int colon_of(const char *t, const int n)
{
    if (n > 0 && (t[0] == '\'' || t[0] == '"' || t[0] == '{' || t[0] == '[')) return -1;
    for (int i = 0; i < n; i++) {
        if (t[i] == ':' && (i + 1 == n || t[i + 1] == ' ')) return i;
    }
    return -1;
}

static int trimmed_length(const char *t, int n)
{
    while (n > 0 && (t[n - 1] == ' ' || t[n - 1] == '\r')) n--;
    return n;
}

// A flow value from `*t`: {a: b, ...}, [a, ...] or a scalar ending at `,`, `}` or `]`.
static yaml_node *flow(yaml_arena *a, const char **t, const char *end);

// A code point as UTF-8 into `out`, and how many bytes it took. None for 0, which no text holds.
static int utf8(char *out, const unsigned long c)
{
    if (c == 0 || c > 0x10FFFF) return 0;
    if (c < 0x80) {
        out[0] = (char)c;
        return 1;
    }
    if (c < 0x800) {
        out[0] = (char)(0xC0 | (c >> 6));
        out[1] = (char)(0x80 | (c & 0x3F));
        return 2;
    }
    if (c < 0x10000) {
        out[0] = (char)(0xE0 | (c >> 12));
        out[1] = (char)(0x80 | ((c >> 6) & 0x3F));
        out[2] = (char)(0x80 | (c & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | (c >> 18));
    out[1] = (char)(0x80 | ((c >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((c >> 6) & 0x3F));
    out[3] = (char)(0x80 | (c & 0x3F));
    return 4;
}

// A hex digit's number, or -1.
static int hex_digit(const char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

// The `digits` hex digits at `*t` as a number, standing after them; false where they aren't all there.
static bool hex_digits(const char **t, const char *end, const int digits, unsigned long *out)
{
    if (end - *t < digits) return false;
    unsigned long v = 0;
    for (int i = 0; i < digits; i++) {
        const int d = hex_digit((*t)[i]);
        if (d < 0) return false;
        v = v * 16 + (unsigned long)d;
    }
    *t += digits;
    *out = v;
    return true;
}

// What a double-quoted scalar's escape is, from the character after its `\\` at `*t`, into `out`: YAML's own, of which
// Unity writes \\xE9 and \\u2603 for what isn't ASCII (a character past U+FFFF as its two halves), \\n, \\t, \\" and \\\\.
// Stands after the escape, and gives how many bytes it took.
static int escape(const char **t, const char *end, char *out)
{
    static const struct { char e; unsigned long c; } named[] = {
        {'0', 0}, {'a', 7}, {'b', 8}, {'t', 9}, {'n', 10}, {'v', 11}, {'f', 12}, {'r', 13}, {'e', 27},
        {'N', 0x85}, {'_', 0xA0}, {'L', 0x2028}, {'P', 0x2029},
    };
    const char e = *(*t)++;
    const int digits = e == 'x' ? 2 : e == 'u' ? 4 : e == 'U' ? 8 : 0;
    unsigned long c = 0;
    if (digits) {
        const char *at = *t;
        if (!hex_digits(&at, end, digits, &c)) {
            out[0] = e; // Not an escape YAML has: the character, as it is
            return 1;
        }
        *t = at;
        // A character past U+FFFF as its two halves, the high one first
        unsigned long low = 0;
        if (c >= 0xD800 && c < 0xDC00 && end - at >= 6 && at[0] == '\\' && at[1] == 'u') {
            at += 2;
            if (hex_digits(&at, end, 4, &low) && low >= 0xDC00 && low < 0xE000) {
                c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
                *t = at;
            }
        }
        if (c >= 0xD800 && c < 0xE000) return 0; // Half a character alone is none
        return utf8(out, c);
    }
    for (size_t i = 0; i < sizeof named / sizeof named[0]; i++) {
        if (named[i].e == e) return utf8(out, named[i].c);
    }
    out[0] = e; // \\" \\\\ \\/ and a space, which are themselves
    return 1;
}

static char *flow_scalar(yaml_arena *a, const char **t, const char *end)
{
    while (*t < end && **t == ' ') (*t)++;
    if (*t < end && (**t == '\'' || **t == '"')) {
        const char quote = **t;
        (*t)++;
        const char *start = *t;
        const size_t max_len = (size_t)(end - start) * 2 + 1;
        char stack_buf[256];
        char *tmp = max_len <= sizeof stack_buf ? stack_buf : malloc(max_len);
        if (!tmp) abort();
        int n = 0;
        while (*t < end) {
            if (**t == quote) {
                if (quote == '\'' && *t + 1 < end && (*t)[1] == '\'') {
                    tmp[n++] = '\'';
                    *t += 2;
                    continue;
                }
                (*t)++;
                break;
            }
            if (quote == '"' && **t == '\\' && *t + 1 < end) {
                (*t)++;
                n += escape(t, end, tmp + n);
                continue;
            }
            tmp[n++] = *(*t)++;
        }
        char *out = copy(a, tmp, (size_t)n);
        if (tmp != stack_buf) free(tmp);
        return out;
    }
    const char *start = *t;
    while (*t < end && **t != ',' && **t != '}' && **t != ']') (*t)++;
    return copy(a, start, (size_t)trimmed_length(start, (int)(*t - start)));
}

// The letter Unity's later editors end a packed array's digits with (yaml_packed_letter), by the name its first 6000.6
// editors wrote of the same type, or 0 for a name that isn't one of a whole number's. These are the names 6000.6.12f1
// reads an array by (it takes `short` and `long long` for none); `char` is C++'s, one byte.
static char packed_letter_of(const char *type)
{
    static const struct { const char *type; char letter; } known[] = {
        {"UInt8", 'y'}, {"bool", 'y'}, {"char", 'y'}, {"SInt8", 'n'}, {"SInt16", 's'},
        {"UInt16", 't'}, {"int", 'i'}, {"unsigned int", 'u'}, {"SInt64", 'l'}, {"UInt64", 'q'},
    };
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) {
        if (strcmp(known[i].type, type) == 0) return known[i].letter;
    }
    return '\0';
}

// `n`, or the scalar the later editors write where it is a packed array as the first 6000.6 editors did:
// `{_typeName: unsigned int, _data: ffffffff}` is `ffffffffu`. So whatever reads an array reads one form of it.
static yaml_node *packed_as_scalar(yaml_arena *a, yaml_node *n)
{
    if (n->kind != YAML_MAP || n->count != 2) return n;
    const char *type = yaml_text(n, "_typeName", NULL), *data = yaml_text(n, "_data", NULL);
    if (!type || !data) return n;
    const size_t digits = strlen(data);
    const char letter = digits ? packed_letter_of(type) : '\0'; // An empty array is nothing at all, with no letter
    char *text = arena_alloc(a, digits + 2, 1);
    memcpy(text, data, digits);
    text[digits] = letter;
    text[digits + 1] = '\0';
    return scalar(a, text);
}

static yaml_node *flow(yaml_arena *a, const char **t, const char *end)
{
    while (*t < end && **t == ' ') (*t)++;
    if (*t < end && (**t == '{' || **t == '[')) {
        const bool map = **t == '{';
        const char close = map ? '}' : ']';
        (*t)++;
        yaml_node *n = arena_calloc(a, sizeof *n);
        n->kind = map ? YAML_MAP : YAML_SEQ;
        for (;;) {
            while (*t < end && **t == ' ') (*t)++;
            if (*t >= end) break;
            // A mismatched closer must also consume input. Otherwise a truncated
            // sequence can keep allocating empty scalars at the same byte.
            if (**t == '}' || **t == ']') {
                (*t)++;
                break;
            }
            char *key = NULL;
            if (map) {
                const char *start = *t;
                while (*t < end && **t != ':' && **t != ',' && **t != close) (*t)++;
                key = copy(a, start, (size_t)trimmed_length(start, (int)(*t - start)));
                if (*t < end && **t == ':') (*t)++;
            }
            add(a, n, key, flow(a, t, end));
            while (*t < end && **t == ' ') (*t)++;
            if (*t < end && **t == ',') (*t)++;
        }
        return packed_as_scalar(a, n);
    }
    return scalar(a, flow_scalar(a, t, end));
}

typedef enum quoted {
    QUOTED_OPEN,   // Its closing quote is on a later line
    QUOTED_CLOSED,
    QUOTED_JOINED, // Open, its line ending in the `\\` that joins the next line to it
} quoted;

// Where a quoted scalar stands at `end`, read on from `*at` (after its opening quote, or what was read of it before).
static quoted scan_quoted(const char quote, const char *t, size_t *at, const size_t end)
{
    while (*at < end) {
        const char c = t[(*at)++];
        if (c == quote) {
            if (quote == '\'' && *at < end && t[*at] == '\'') {
                (*at)++;
                continue;
            }
            return QUOTED_CLOSED;
        }
        if (quote == '"' && c == '\\') {
            if (*at == end) return QUOTED_JOINED;
            (*at)++;
        }
    }
    return QUOTED_OPEN;
}

// Whether a line says nothing at all: inside a quoted scalar a `#` is the text's own.
static bool says_nothing(const line *l)
{
    return trimmed_length(l->text + l->indent, l->length - l->indent) == 0;
}

// A value written after `key:` or `- ` on line `l` from `from`, and the lines that go on with it, which are
// further in than `indent`.
static yaml_node *inline_value(reader *r, const line *l, const int from, const int indent)
{
    const char *t = l->text + from;
    int n = trimmed_length(t, l->length - from);
    while (n > 0 && *t == ' ') {
        t++;
        n--;
    }
    const bool nested = n > 0 && (*t == '{' || *t == '[');
    // Fast path for the common single-line unquoted value (no continuation line further indented than `indent`)
    const char quote = n > 0 && (*t == '\'' || *t == '"') ? *t : '\0';
    if (!quote && (r->at >= r->count || blank(&r->lines[r->at]) || r->lines[r->at].indent <= indent)) {
        const char *at = t;
        return nested ? flow(r->arena, &at, t + n) : scalar(r->arena, copy(r->arena, t, (size_t)n));
    }
    // A value, which goes on over the lines further in than its key. A quoted one goes on to its closing quote, as
    // YAML folds it: a line break is a space, and one with empty lines after it is a line break of the text's for each
    // (Unity writes a text's "a\\nb" as `'a`, an empty line, `    b'`); a `\\` ending a double-quoted line joins the next
    // to it with nothing between.
    size_t capacity = (size_t)n + 1;
    char *joined = malloc(capacity);
    if (!joined) abort();
    if (n) memcpy(joined, t, (size_t)n);
    joined[n] = '\0';
    size_t size = (size_t)n;
    size_t scanned = 1;
    quoted state = quote ? scan_quoted(quote, joined, &scanned, size) : QUOTED_OPEN;
    while (r->at < r->count && state != QUOTED_CLOSED) {
        int at = r->at, breaks = 0;
        if (quote) {
            while (at < r->count && says_nothing(&r->lines[at])) {
                at++;
                breaks++;
            }
            if (at == r->count) break;
            // The quote that closes a text ending in a line break, which Unity writes alone at its line's start, further
            // out than the text's key (6000.0 and 6000.6: `'a`, an empty line, `'` for "a\\n")
            const line *last = &r->lines[at];
            const bool closes = last->length - last->indent > 0 && last->text[last->indent] == quote
                                && trimmed_length(last->text + last->indent, last->length - last->indent) == 1;
            if (last->indent <= indent && !closes) break; // No closing quote: what there is of it
        } else if (blank(&r->lines[at]) || r->lines[at].indent <= indent) {
            break;
        }
        const line *next = &r->lines[at];
        const char *u = next->text + next->indent;
        const int m = trimmed_length(u, next->length - next->indent);
        const size_t between = state == QUOTED_JOINED ? 0 : breaks ? (size_t)breaks : 1;
        if (size + between + (size_t)m + 1 > capacity) {
            capacity = (size + between + (size_t)m + 1) * 2;
            joined = realloc(joined, capacity);
            if (!joined) abort();
        }
        if (state == QUOTED_JOINED) {
            size--; // The `\\` itself
            scanned = size;
        } else {
            memset(joined + size, breaks ? '\n' : ' ', between);
            size += between;
        }
        memcpy(joined + size, u, (size_t)m);
        size += (size_t)m;
        r->at = at + 1;
        if (quote) state = scan_quoted(quote, joined, &scanned, size);
    }
    joined[size] = '\0';
    if (nested) {
        const char *at = joined;
        yaml_node *whole = flow(r->arena, &at, joined + size);
        free(joined);
        return whole;
    }
    char *result;
    if (size && (joined[0] == '\'' || joined[0] == '"')) {
        const char *at = joined;
        result = flow_scalar(r->arena, &at, joined + size);
    } else {
        result = copy(r->arena, joined, size);
    }
    free(joined);
    return scalar(r->arena, result);
}

static yaml_node *block(reader *r, int indent);

// The value after `key:` on line `l`: on the line, or the block under it.
static yaml_node *entry_value(reader *r, const line *l, const int colon, const int indent)
{
    const char *rest = l->text + colon + 1;
    if (trimmed_length(rest, l->length - colon - 1) > 0) {
        int spaces = 0;
        while (rest[spaces] == ' ') spaces++;
        if (colon + 1 + spaces < l->length && trimmed_length(rest + spaces, l->length - colon - 1 - spaces) > 0) {
            return inline_value(r, l, colon + 1, indent);
        }
    }
    const line *next = peek(r);
    if (next && (next->indent > indent || (next->indent == indent && is_item(next)))) return block(r, next->indent);
    return scalar(r->arena, copy(r->arena, "", 0));
}

static yaml_node *block(reader *r, const int indent)
{
    const line *first = peek(r);
    if (!first) return scalar(r->arena, copy(r->arena, "", 0));
    yaml_node *n = arena_calloc(r->arena, sizeof *n);
    if (is_item(first)) {
        n->kind = YAML_SEQ;
        const line *l;
        while ((l = peek(r)) && l->indent == indent && is_item(l)) {
            r->at++;
            const int content = l->indent + 2;
            const char *t = l->text + content;
            const int left = l->length > content ? l->length - content : 0;
            if (left >= 1 && t[0] == '-' && (left == 1 || t[1] == ' ')) {
                // A sequence as the item, its own first item on the dash's line (Unity's `- - {x: 0, y: 0}`, a list
                // of lists, as a PolygonCollider2D's paths are): the line read again from its second dash, an item
                // of the sequence whose items are that far in
                r->at--;
                r->lines[r->at].indent = content;
                add(r->arena, n, NULL, block(r, content));
                continue;
            }
            const int colon = colon_of(t, trimmed_length(t, left));
            if (colon >= 0) {
                // A map whose first entry is on the dash's line, the rest under it
                yaml_node *map = arena_calloc(r->arena, sizeof *map);
                map->kind = YAML_MAP;
                add(r->arena, map, copy(r->arena, t, (size_t)colon), entry_value(r, l, content + colon, content));
                const line *more;
                while ((more = peek(r)) && more->indent == content && !is_item(more)) {
                    r->at++;
                    const char *u = more->text + more->indent;
                    const int c = colon_of(u, trimmed_length(u, more->length - more->indent));
                    if (c < 0) continue;
                    add(r->arena, map, copy(r->arena, u, (size_t)c), entry_value(r, more, more->indent + c, content));
                }
                add(r->arena, n, NULL, map);
            } else {
                add(r->arena, n, NULL, left > 0 ? inline_value(r, l, content, indent) : block(r, indent + 2));
            }
        }
        return n;
    }
    n->kind = YAML_MAP;
    const line *l;
    while ((l = peek(r)) && l->indent == indent && !is_item(l)) {
        r->at++;
        const char *t = l->text + l->indent;
        const int colon = colon_of(t, trimmed_length(t, l->length - l->indent));
        if (colon < 0) continue;
        add(r->arena, n, copy(r->arena, t, (size_t)colon), entry_value(r, l, l->indent + colon, indent));
    }
    return n;
}

static uint32_t yaml_id_hash(const int64_t id)
{
    uint64_t x = (uint64_t)id;
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return (uint32_t)x;
}

bool yaml_read(const char *text, yaml_file *out)
{
    *out = (yaml_file){0};
    if (strncmp(text, "%YAML", 5) != 0) return false; // Binary, or not Unity's
    // The lines, each with its indent
    int capacity = 1024, count = 0;
    line *lines = malloc(sizeof *lines * (size_t)capacity);
    if (!lines) abort();
    const char *p = text;
    for (; *p;) {
        const char *end = strchr(p, '\n');
        const int length = end ? (int)(end - p) : (int)strlen(p);
        if (count == capacity) {
            capacity *= 2;
            lines = realloc(lines, sizeof *lines * (size_t)capacity);
            if (!lines) abort();
        }
        int indent = 0;
        while (indent < length && p[indent] == ' ') indent++;
        lines[count++] = (line){p, length, indent};
        p = end ? end + 1 : p + length;
    }
    yaml_arena arena = {0};
    // Each document from its `--- !u!` line to the next
    int doc_capacity = 0;
    for (int i = 0; i < count;) {
        if (strncmp(lines[i].text, "--- !u!", 7) != 0) {
            i++;
            continue;
        }
        yaml_document d = {0};
        char header[128];
        const int n = lines[i].length < (int)sizeof header - 1 ? lines[i].length : (int)sizeof header - 1;
        memcpy(header, lines[i].text, (size_t)n);
        header[n] = '\0';
        long long file_id = 0;
        sscanf(header, "--- !u!%d &%lld", &d.class_id, &file_id);
        d.file_id = (int64_t)file_id;
        d.stripped = strstr(header, " stripped") != NULL;
        int end = i + 1;
        while (end < count && strncmp(lines[end].text, "--- ", 4) != 0) end++;
        reader r = {lines + i + 1, end - i - 1, 0, &arena};
        yaml_node *top = block(&r, 0);
        if (top->kind == YAML_MAP && top->count >= 1) {
            d.type = top->keys[0];
            d.body = top->items[0];
        }
        if (out->count >= doc_capacity) {
            doc_capacity = doc_capacity ? doc_capacity * 2 : 64;
            out->documents = realloc(out->documents, sizeof *out->documents * (size_t)doc_capacity);
            if (!out->documents) abort();
        }
        out->documents[out->count++] = d;
        i = end;
    }
    free(lines);
    out->arena = arena.head;
    if (out->count > 0) {
        int cap = 16;
        while (cap < out->count * 2) cap *= 2;
        out->index = malloc(sizeof *out->index * (size_t)cap);
        if (!out->index) abort();
        for (int i = 0; i < cap; i++) out->index[i] = -1;
        out->index_capacity = cap;
        const uint32_t mask = (uint32_t)cap - 1u;
        for (int i = 0; i < out->count; i++) {
            uint32_t at = yaml_id_hash(out->documents[i].file_id) & mask;
            while (out->index[at] >= 0) {
                // Keep the first document with this file_id, matching linear scan
                if (out->documents[out->index[at]].file_id == out->documents[i].file_id) break;
                at = (at + 1u) & mask;
            }
            if (out->index[at] < 0) out->index[at] = i;
        }
    }
    out->approx_bytes = arena.total_bytes + (size_t)doc_capacity * sizeof(yaml_document)
                        + (size_t)out->index_capacity * sizeof(int);
    return true;
}

const yaml_document *yaml_find_document(const yaml_file *file, const int64_t file_id)
{
    if (!file || file->count == 0) return NULL;
    if (!file->index) {
        for (int i = 0; i < file->count; i++) {
            if (file->documents[i].file_id == file_id) return &file->documents[i];
        }
        return NULL;
    }
    const uint32_t mask = (uint32_t)file->index_capacity - 1u;
    for (uint32_t at = yaml_id_hash(file_id) & mask;; at = (at + 1u) & mask) {
        const int i = file->index[at];
        if (i < 0) return NULL;
        if (file->documents[i].file_id == file_id) return &file->documents[i];
    }
}

void yaml_free(yaml_file *file)
{
    for (yaml_chunk *c = file->arena; c;) {
        yaml_chunk *next = c->next;
        free(c);
        c = next;
    }
    free(file->documents);
    free(file->index);
    *file = (yaml_file){0};
}

const yaml_node *yaml_get(const yaml_node *map, const char *key)
{
    if (!map || map->kind != YAML_MAP) return NULL;
    for (int i = 0; i < map->count; i++) {
        if (map->keys[i] && strcmp(map->keys[i], key) == 0) return map->items[i];
    }
    return NULL;
}

const char *yaml_text(const yaml_node *map, const char *key, const char *otherwise)
{
    const yaml_node *n = yaml_get(map, key);
    return n && n->kind == YAML_SCALAR ? n->text : otherwise;
}

double yaml_number(const yaml_node *map, const char *key, const double otherwise)
{
    const char *t = yaml_text(map, key, NULL);
    if (!t || !*t) return otherwise;
    char *end = NULL;
    const double v = strtod(t, &end);
    return end != t ? v : otherwise;
}

int64_t yaml_reference(const yaml_node *node, char guid[33])
{
    guid[0] = '\0';
    if (!node || node->kind != YAML_MAP) return 0;
    const char *g = yaml_text(node, "guid", "");
    snprintf(guid, 33, "%s", g);
    const char *id = yaml_text(node, "fileID", "0");
    return (int64_t)strtoll(id, NULL, 10);
}

char yaml_packed_letter(const char *text)
{
    const size_t n = strlen(text);
    return n % 2 == 1 ? text[n - 1] : '\0';
}

// The bytes of one element of the type a packed array's letter names, or 0 for a letter Unity doesn't write.
static size_t packed_size(const char letter)
{
    switch (letter) {
        case 'y': case 'n': return 1;
        case 's': case 't': return 2;
        case 'i': case 'u': return 4;
        case 'l': case 'q': return 8;
        default: return 0;
    }
}

int64_t yaml_packed_count(const char *text, const size_t size)
{
    size_t n = strlen(text);
    const char letter = yaml_packed_letter(text);
    if (letter) {
        if (packed_size(letter) != size) return -1;
        n--;
    }
    if (n % (size * 2) != 0) return -1;
    for (size_t i = 0; i < n; i++) {
        if (hex_digit(text[i]) < 0) return -1;
    }
    return (int64_t)(n / (size * 2));
}

uint64_t yaml_packed_at(const char *text, const size_t size, const size_t i)
{
    const char *digits = text + i * size * 2;
    uint64_t v = 0;
    for (size_t b = 0; b < size; b++) {
        v |= (uint64_t)(hex_digit(digits[b * 2]) << 4 | hex_digit(digits[b * 2 + 1])) << (8 * b);
    }
    return v;
}
