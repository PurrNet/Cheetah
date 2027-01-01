// The generated C cut into files. Two reasons, one cut:
// - a debug build (codegen_options.split_plumbing) compiles the game's own code, the functions whose lines are its .purr
//   files' (systems, views, handlers, functions, methods), as it was written, for its debugger, in <name>.c, and
//   everything else, the plumbing (copies, hashes, packing, serializing, queries' rows, dispatch, assets), as it does
//   the engine, in <name>_plumbing.c. clang can't optimize one function of a file compiled at -O0;
// - a big game's C is compiled in parts at once (split_code), and an edit compiles again the parts it changed.
//
// It works on the finished text, a top-level item at a time (generated C starts each at the start of a line). The text
// is read once: its items, then what each names (split_scan, on every thread). Then each function and variable is given
// a file, who names what is followed to its end (split_reach_names), and each file is written from the text, beside the
// others.
//
// Whose file:
// - a function's definition goes to one file. Its side is the code's when its lines are a .purr file's, but with
//   code_optimized, where the plumbing's has them all. In its side, a function of the game's code whose side is the
//   plumbing's goes by its source file, and with a system go its loops over rows and its tasks: clang inlines a class's
//   methods into each other and into the loop, as in one file, and an edit, which moves the lines after it in that file
//   alone, compiles one part. A package's files (split_packages) have parts of their own, which no edit of the game's
//   code compiles. Any other goes by its name's hash, so a name stays in its part whatever is added beside it. A game
//   as it ships has one side and goes by source files too, where the build asks how many parts there may be
//   (split_code_parts): its link optimizes the parts again that take a function from the one an edit changed, and with
//   every function put by its name's hash each part took one from every other, so an edit's link did them all;
// - what's to be inlined wherever it's called (PURR_INLINE_HELPER, PURR_INLINE_CODE, always_inline) goes to every file
//   that calls it;
// - a variable, one to a declaration, goes by its name's hash, on the plumbing's side, with three exceptions. A small `static const` one goes
//   to every file that names it, so its size and value stay known to the code reading it. A static one only the code's
//   side names goes to the code's. So do those codegen lists (`code_at`), which an edit of the code can change: the
//   game's table. A large constant, a table of rows, goes to its side's data file (<name>_data.c): most of a big
//   game's C is those, which an edit of its code leaves as they were;
// - everything else (directives, types, extern declarations) goes to every file, in the same order. A prototype goes to
//   the files that name it, and #line directives go with the functions they are about.
// A function or variable one file names and another defines takes external linkage (PURR_SPLIT: hidden), and the
// other files declare it where the definition was. Everything else keeps its linkage: `static` functions only their
// own file calls stay its own to inline. A static name that takes external linkage is renamed purr_split_<name> in
// every file, outside strings and comments: as a static it could share its name with a symbol of the program's, as
// purr_game_pack, the world's packing, does with the pack's bytes (`purrc --pack-c`). The code's side keeps the names
// the plumbing knows, which debuggers show.

typedef enum split_kind {
    SPLIT_BOTH,      // Comments, directives, types, prototypes: in every file
    SPLIT_FUNCTION,  // A function's definition
    SPLIT_VARIABLE,  // A variable's definition (or a tentative one)
} split_kind;

// A name an item writes, of those the text defines
typedef struct split_ref {
    uint32_t at;   // Where, in the text
    uint32_t name; // Its number (split_names)
} split_ref;

typedef struct split_item {
    size_t start, end; // [start, end) in the text
    size_t brace;      // A function's: where its body's { is
    size_t init;       // A variable's: where its = is, or its ;
    size_t name, name_len;
    const split_ref *refs; // The names it writes, in order (split_scan)
    int ref_count;
    int number;        // Its name's (split_names), or -1
    uint64_t source;   // A function whose lines are a file's of the game's code: that file's hash. 0: none's
    split_kind kind;
    bool code;     // ...and the file is a .purr
    bool lines;    // A function with a #line in it or in force where it starts: what follows it has its own again
    bool constant; // A variable whose object is const
    bool unsized;  // A variable declared with an empty [] bound (extern without size would break sizeof)
    bool is_static;
    bool inline_shared; // SPLIT_FUNCTION: a PURR_INLINE_HELPER or always_inline one, kept static inline in each file that uses it
    bool inline_code;   // SPLIT_FUNCTION: small pure PURR_INLINE_CODE kept static inline in calling split partitions
    bool prototype; // SPLIT_BOTH: a function's declaration, whose linkage may change
    bool define;    // SPLIT_BOTH: a #define (its name is the macro's), whose names a file using the macro uses
    bool line_dir;  // SPLIT_BOTH: a #line directive
    bool comment;   // SPLIT_BOTH: a standalone // or /* */ comment
    bool conditional;      // An #if, #else or #endif in it, which a file keeps of an item it leaves out
    bool conditional_head; // ...before its body or initializer
} split_item;

typedef VEC(split_item) split_item_list;

// The most files the C is cut into: both sides' parts, their data, and the source files' parts
#define SPLIT_MOST_FILES 128

// A set of the files
typedef struct split_files {
    uint64_t of[SPLIT_MOST_FILES / 64];
} split_files;

static bool split_files_has(const split_files s, const int file)
{
    return s.of[file / 64] >> (file % 64) & 1u;
}

static split_files split_files_one(const int file)
{
    split_files s = {{0}};
    s.of[file / 64] = UINT64_C(1) << (file % 64);
    return s;
}

// Adds `more` to `s`: true if that's new
static bool split_files_add(split_files *s, const split_files more)
{
    bool grew = false;
    for (int i = 0; i < SPLIT_MOST_FILES / 64; i++) {
        grew |= (more.of[i] & ~s->of[i]) != 0;
        s->of[i] |= more.of[i];
    }
    return grew;
}

static bool split_files_any(const split_files s)
{
    uint64_t any = 0;
    for (int i = 0; i < SPLIT_MOST_FILES / 64; i++) any |= s.of[i];
    return any != 0;
}

// Whether `s` has a file that isn't `file`
static bool split_files_other(split_files s, const int file)
{
    s.of[file / 64] &= ~(UINT64_C(1) << (file % 64));
    return split_files_any(s);
}

typedef struct split_name {
    const char *name;
    size_t len;
    uint64_t hash;
    bool function, variable;
    bool code;        // A function or variable of the code's side
    bool pinned;      // A variable codegen lists as the code's (code_at)
    bool shared;      // Kept local to each user (small static const or inline helper)
    bool is_static;   // Defined static (or with a macro meaning it)
    bool renamed;     // Written purr_split_<name> (above)
    bool field;       // Also a field's name somewhere: never renamed, as a struct declaring it would be
    bool data;        // A large constant, in its side's data file
    int file;         // The one that defines it, for what isn't shared
    split_files users; // The files that name it
    int first_item;   // split_prune: the first item defining it (+1, 0 for none), the rest through its next list
    bool reached;     // ...and whether what it keeps reaches it
} split_name;

// The names, numbered in the order they're met, and a hash set of their numbers (+1, 0 where empty)
typedef struct split_names {
    VEC(split_name) list;
    uint32_t *slots;
    size_t cap;
} split_names;

static uint64_t split_hash(const char *s, const size_t n)
{
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < n; i++) h = (h ^ (uint8_t)s[i]) * 0x100000001B3ull;
    return h;
}

// The number of a name whose hash is `h`, or -1
static int split_number(const split_names *t, const char *s, const size_t n, const uint64_t h)
{
    if (!t->cap) return -1;
    for (size_t i = (size_t)h & (t->cap - 1);; i = (i + 1) & (t->cap - 1)) {
        const uint32_t at = t->slots[i];
        if (!at) return -1;
        const split_name *e = &t->list.items[at - 1];
        if (e->hash == h && e->len == n && memcmp(e->name, s, n) == 0) return (int)at - 1;
    }
}

// The number of a name, added if it's new. A split_name's address lasts until the next is added.
static int split_add(split_names *t, const char *s, const size_t n)
{
    const uint64_t h = split_hash(s, n);
    const int found = split_number(t, s, n, h);
    if (found >= 0) return found;
    if (((size_t)t->list.count + 1) * 2 > t->cap) {
        const size_t cap = t->cap ? t->cap * 2 : 1024;
        t->slots = arena_alloc(cap * sizeof *t->slots);
        t->cap = cap;
        for (int i = 0; i < t->list.count; i++) {
            size_t k = (size_t)t->list.items[i].hash & (cap - 1);
            while (t->slots[k]) k = (k + 1) & (cap - 1);
            t->slots[k] = (uint32_t)i + 1;
        }
    }
    size_t i = (size_t)h & (t->cap - 1);
    while (t->slots[i]) i = (i + 1) & (t->cap - 1);
    vec_push(t->list, ((split_name){.name = s, .len = n, .hash = h}));
    t->slots[i] = (uint32_t)t->list.count;
    return t->list.count - 1;
}

static bool split_ident_start(const char c)
{
    return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static bool split_ident_char(const char c)
{
    return split_ident_start(c) || (c >= '0' && c <= '9');
}

// A run of numbers in a variable's initializer: digits, words that start with one (0x1f, 12u), and what's between
// numbers (commas, signs, points, blanks). A big game's C can hold such runs, megabytes each (a table
// as an array), and nothing in one names anything or opens or closes anything: what reads the text for names and
// braces goes past them. Those of the text being split, as offsets in it, in order.
typedef struct split_plain {
    size_t from, to;
} split_plain;

typedef VEC(split_plain) split_plain_list;

// Shorter runs aren't listed: reading them costs less than finding them
#define SPLIT_PLAIN_LISTED 4096

// Where the run of numbers starting at t[at] ends. A run with line ends in it ends at its last one, so whoever
// reads on sees what follows that line's end (a directive).
static size_t split_plain_end(const char *t, const size_t n, const size_t at)
{
    static const uint8_t classes[256] = {
        [' '] = 1, ['\t'] = 1, ['\n'] = 1, ['\r'] = 1, [','] = 1, ['-'] = 1, ['+'] = 1, ['.'] = 1,
        ['0'] = 2, ['1'] = 2, ['2'] = 2, ['3'] = 2, ['4'] = 2, ['5'] = 2, ['6'] = 2, ['7'] = 2, ['8'] = 2, ['9'] = 2,
        ['a'] = 3, ['b'] = 3, ['c'] = 3, ['d'] = 3, ['e'] = 3, ['f'] = 3, ['g'] = 3, ['h'] = 3, ['i'] = 3, ['j'] = 3,
        ['k'] = 3, ['l'] = 3, ['m'] = 3, ['n'] = 3, ['o'] = 3, ['p'] = 3, ['q'] = 3, ['r'] = 3, ['s'] = 3, ['t'] = 3,
        ['u'] = 3, ['v'] = 3, ['w'] = 3, ['x'] = 3, ['y'] = 3, ['z'] = 3,
        ['A'] = 3, ['B'] = 3, ['C'] = 3, ['D'] = 3, ['E'] = 3, ['F'] = 3, ['G'] = 3, ['H'] = 3, ['I'] = 3, ['J'] = 3,
        ['K'] = 3, ['L'] = 3, ['M'] = 3, ['N'] = 3, ['O'] = 3, ['P'] = 3, ['Q'] = 3, ['R'] = 3, ['S'] = 3, ['T'] = 3,
        ['U'] = 3, ['V'] = 3, ['W'] = 3, ['X'] = 3, ['Y'] = 3, ['Z'] = 3, ['_'] = 3,
    };
    size_t i = at;
    bool number = false; // In a word that started with a digit
    for (; i < n; i++) {
        const uint8_t c = classes[(uint8_t)t[i]];
        if (c == 1) number = false;
        else if (c == 2) number = true;
        else if (c != 3 || !number) break; // Something else, or a name
    }
    for (size_t k = i; k > at; k--) {
        if (t[k - 1] == '\n') return k - 1;
    }
    return i;
}

// The first listed run that ends after `at`: past the last of them for none
static const split_plain *split_plain_after(const split_plain_list *runs, const size_t at)
{
    int low = 0, high = runs->count;
    while (low < high) {
        const int mid = low + (high - low) / 2;
        if (runs->items[mid].to <= at) low = mid + 1;
        else high = mid;
    }
    return runs->items + low;
}

// The end of the line at `at` (its \n, or the text's end), following backslashes that continue it.
static size_t split_line_end(const char *t, const size_t n, size_t at)
{
    for (;;) {
        while (at < n && t[at] != '\n') at++;
        if (at < n && at > 0 && t[at - 1] == '\\') {
            at++;
            continue;
        }
        return at;
    }
}

// Whether the directive [at, end) is a #line. Then `source` gets the hash of the file of the game's code it names, and
// `purr` whether that's a .purr: 0 and false for the generated file itself (`self`) and for a text of purr's own
// (<purr-transform>), which are nobody's to read. The hash is of its name without its folder, so a project has the same
// parts wherever it is.
static bool split_line_source(const char *t, const size_t at, const size_t end, const char *self, uint64_t *source, bool *purr)
{
    size_t i = at + 1;
    while (i < end && (t[i] == ' ' || t[i] == '\t')) i++;
    if (end - i < 4 || memcmp(t + i, "line", 4) != 0) return false;
    *source = 0;
    *purr = false;
    size_t from = i + 4, to = end;
    while (from < end && t[from] != '"') from++;
    while (to > from && t[to - 1] != '"') to--;
    if (to < from + 3) return true; // A number alone, or no name
    from++;
    to--;
    if (t[from] == '<' || (self && strlen(self) == to - from && memcmp(t + from, self, to - from) == 0)) return true;
    *purr = to - from > 5 && memcmp(t + to - 5, ".purr", 5) == 0;
    for (size_t k = from; k < to; k++) {
        if (t[k] == '/' || t[k] == '\\') from = k + 1;
    }
    *source = split_hash(t + from, to - from) | 1u;
    return true;
}

// Whether the directive [at, end) opens, turns or closes a conditional: #if, #ifdef, #ifndef, #elif, #else, #endif
static bool split_conditional(const char *t, const size_t at, const size_t end)
{
    size_t w = at + 1;
    while (w < end && (t[w] == ' ' || t[w] == '\t')) w++;
    return (end - w >= 2 && (memcmp(t + w, "if", 2) == 0 || memcmp(t + w, "el", 2) == 0))
        || (end - w >= 5 && memcmp(t + w, "endif", 5) == 0);
}

// A copy of [from, to) with comments, strings, characters and directive lines as spaces, the same length, so
// offsets in it are the text's.
static char *split_clean(const char *t, const size_t from, const size_t to)
{
    char *c = arena_alloc(to - from + 1);
    memcpy(c, t + from, to - from);
    for (size_t i = 0; i < to - from;) {
        const bool line_start = i == 0 || c[i - 1] == '\n';
        if (line_start) {
            size_t k = i;
            while (k < to - from && (c[k] == ' ' || c[k] == '\t')) k++;
            if (k < to - from && c[k] == '#') {
                const size_t end = split_line_end(c, to - from, k);
                for (size_t m = k; m < end; m++) c[m] = ' ';
                i = end;
                continue;
            }
        }
        if (c[i] == '/' && i + 1 < to - from && c[i + 1] == '/') {
            while (i < to - from && c[i] != '\n') c[i++] = ' ';
        } else if (c[i] == '/' && i + 1 < to - from && c[i + 1] == '*') {
            while (i < to - from && !(c[i] == '*' && i + 1 < to - from && c[i + 1] == '/')) c[i++] = ' ';
            for (int m = 0; m < 2 && i < to - from; m++) c[i++] = ' ';
        } else if (c[i] == '"' || c[i] == '\'') {
            const char q = c[i++];
            while (i < to - from && c[i] != q && c[i] != '\n') {
                if (c[i] == '\\' && i + 1 < to - from) c[i++] = ' ';
                c[i++] = ' ';
            }
            if (i < to - from) i++;
        } else {
            i++;
        }
    }
    return c;
}

static bool split_word_is(const char *s, const size_t n, const char *word)
{
    return strlen(word) == n && memcmp(s, word, n) == 0;
}

// In the cleaned head c[0, n): whether it ends in a function's declarator, `name(...)` after any attributes, and
// where that name is.
static bool split_function_head(const char *c, size_t n, size_t *name, size_t *name_len)
{
    for (;;) {
        while (n > 0 && (c[n - 1] == ' ' || c[n - 1] == '\t' || c[n - 1] == '\n' || c[n - 1] == '\r')) n--;
        if (n == 0 || c[n - 1] != ')') return false;
        int depth = 0;
        size_t open = n;
        while (open > 0) {
            open--;
            if (c[open] == ')') depth++;
            else if (c[open] == '(' && --depth == 0) break;
        }
        if (depth != 0) return false;
        size_t e = open;
        while (e > 0 && (c[e - 1] == ' ' || c[e - 1] == '\t' || c[e - 1] == '\n' || c[e - 1] == '\r')) e--;
        size_t s = e;
        while (s > 0 && split_ident_char(c[s - 1])) s--;
        if (s == e || !split_ident_start(c[s])) return false;
        if (split_word_is(c + s, e - s, "__attribute__") || split_word_is(c + s, e - s, "__declspec")
            || split_word_is(c + s, e - s, "_Alignas") || split_word_is(c + s, e - s, "__asm__")
            || split_word_is(c + s, e - s, "asm")) {
            n = s;
            continue;
        }
        *name = s;
        *name_len = e - s;
        return true;
    }
}

static bool split_first_word_is(const char *c, const size_t n, const char *word)
{
    size_t i = 0;
    while (i < n && (c[i] == ' ' || c[i] == '\t' || c[i] == '\n' || c[i] == '\r')) i++;
    size_t e = i;
    while (e < n && split_ident_char(c[e])) e++;
    return split_word_is(c + i, e - i, word);
}

// Whether the cleaned declaration c[0, n) names `word` before position `before` at depth 0.
static bool split_has_word(const char *c, const size_t before, const char *word)
{
    const size_t len = strlen(word);
    for (size_t i = 0; i + len <= before; i++) {
        if ((i == 0 || !split_ident_char(c[i - 1])) && memcmp(c + i, word, len) == 0
            && (i + len == before || !split_ident_char(c[i + len])))
            return true;
    }
    return false;
}

// Whether a declaration's specifiers, c[0, before), make it static: `static`, or the generated C's macros meaning it.
static bool split_is_static(const char *c, const size_t before)
{
    static const char *const words[] = {"static", "PURR_HELPER", "PURR_INLINE_HELPER", "PURR_CODE", "PURR_INLINE_CODE", "PURR_ROWS", "PURR_SHARD_FN"};
    for (size_t k = 0; k < sizeof words / sizeof words[0]; k++) {
        if (split_has_word(c, before, words[k])) return true;
    }
    return false;
}

// A variable's declaration c[0, n), its = or ; at n: its name (the identifier before any [..] at the end) and
// whether the object is const (a const after its last *, or anywhere without one). False if it isn't one this
// understands.
static bool split_variable(const char *c, size_t n, size_t *name, size_t *name_len, bool *constant, bool *unsized)
{
    *unsized = false;
    for (;;) {
        while (n > 0 && (c[n - 1] == ' ' || c[n - 1] == '\t' || c[n - 1] == '\n' || c[n - 1] == '\r')) n--;
        if (n > 0 && c[n - 1] == ']') {
            const size_t close = n - 1;
            while (n > 0 && c[n - 1] != '[') n--;
            if (n == 0) return false;
            size_t k = n;
            while (k < close && (c[k] == ' ' || c[k] == '\t' || c[k] == '\n' || c[k] == '\r')) k++;
            if (k == close) *unsized = true;
            n--;
            continue;
        }
        if (n > 0 && c[n - 1] == ')') { // Attributes after the name
            int depth = 0;
            size_t open = n;
            while (open > 0) {
                open--;
                if (c[open] == ')') depth++;
                else if (c[open] == '(' && --depth == 0) break;
            }
            size_t s = open;
            while (s > 0 && split_ident_char(c[s - 1])) s--;
            if (!split_word_is(c + s, open - s, "__attribute__")) return false; // A function pointer, or a call
            n = s;
            continue;
        }
        break;
    }
    size_t s = n;
    while (s > 0 && split_ident_char(c[s - 1])) s--;
    if (s == n || !split_ident_start(c[s])) return false;
    *name = s;
    *name_len = n - s;
    // Its specifiers and pointers, outside a struct defined in them and attributes' parentheses: the object is const
    // with a const after its last *
    *constant = false;
    for (size_t i = 0; i < s; i++) {
        if (c[i] == '{' || c[i] == '(') {
            const char open = c[i], close = open == '{' ? '}' : ')';
            int depth = 0;
            for (; i < s; i++) {
                if (c[i] == open) depth++;
                else if (c[i] == close && --depth == 0) break;
            }
            if (depth != 0) return false;
        } else if (c[i] == '*') {
            *constant = false;
        } else if ((i == 0 || !split_ident_char(c[i - 1])) && i + 5 <= s && memcmp(c + i, "const", 5) == 0
                   && !split_ident_char(c[i + 5])) {
            *constant = true;
        }
    }
    return true;
}

// Why the last cut couldn't be made, and where: an offset in the text
static const char *split_why;
static size_t split_where;

static bool split_fail(const char *why, const size_t where)
{
    split_why = why;
    split_where = where;
    return false;
}

// The characters that mean something between items and in their heads, and (2) inside a body: the rest is gone past
static const uint8_t split_marks[256] = {
    ['\n'] = 3, ['"'] = 3, ['\''] = 3, ['/'] = 3, ['{'] = 3, ['}'] = 3, ['('] = 1, [')'] = 1, [';'] = 1, ['='] = 1,
};

// The items of `t`, whose own name in its #line directives is `self`, and with `plains` its long runs of numbers. False
// where it finds something it can't place.
static bool split_items(const char *t, const size_t n, const char *self, split_item_list *out, split_plain_list *plains)
{
    uint64_t source = 0; // The file the #line in force names, and whether that's a .purr (split_line_source)
    bool purr = false;
    size_t i = 0;
    while (i < n) {
        while (i < n && (t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\r')) i++;
        if (i >= n) break;
        const size_t start = i;
        if (t[i] == '#') {
            const size_t end = split_line_end(t, n, i);
            split_item item = {.start = start, .end = end, .number = -1, .kind = SPLIT_BOTH};
            item.line_dir = split_line_source(t, i, end, self, &source, &purr);
            if (end - i > 7 && memcmp(t + i, "#define", 7) == 0) { // And the macro's name
                size_t k = i + 7;
                while (k < end && (t[k] == ' ' || t[k] == '\t')) k++;
                item.name = k;
                while (k < end && split_ident_char(t[k])) k++;
                item.name_len = k - item.name;
                item.define = item.name_len > 0;
            }
            vec_push(*out, item);
            i = end;
            continue;
        }
        if (t[i] == '/' && i + 1 < n && t[i + 1] == '/') {
            while (i < n && t[i] != '\n') i++;
            vec_push(*out, ((split_item){.start = start, .end = i, .number = -1, .kind = SPLIT_BOTH, .comment = true}));
            continue;
        }
        if (t[i] == '/' && i + 1 < n && t[i + 1] == '*') {
            const char *close = strstr(t + i + 2, "*/");
            if (!close) return split_fail("a comment with no end", i);
            i = (size_t)(close - t) + 2;
            vec_push(*out, ((split_item){.start = start, .end = i, .number = -1, .kind = SPLIT_BOTH, .comment = true}));
            continue;
        }
        int depth = 0, parens = 0;
        size_t brace = 0, eq = 0; // Where its body starts, and a variable's initializer
        // What its code is of: the file in force where it starts, or the first its body names
        uint64_t of = source;
        bool of_purr = purr, lines = source != 0, conditional = false, conditional_head = false, done = false;
        while (i < n && !done) {
            const uint8_t marks = depth > 0 ? 2 : 1;
            while (i < n && !(split_marks[(uint8_t)t[i]] & marks)) i++;
            if (i >= n) break;
            const char ch = t[i];
            if (ch == '\n') {
                size_t k = i + 1;
                while (k < n && (t[k] == ' ' || t[k] == '\t')) k++;
                if (k < n && t[k] == '#') {
                    const size_t end = split_line_end(t, n, k);
                    uint64_t named;
                    bool named_purr;
                    if (split_line_source(t, k, end, self, &named, &named_purr)) {
                        lines = true;
                        if (!of) of = named;
                        of_purr |= named_purr;
                    } else if (split_conditional(t, k, end)) {
                        conditional = true;
                        conditional_head |= !brace && !eq;
                    }
                    i = end;
                    continue;
                }
                i++;
            } else if (ch == '"' || ch == '\'') {
                i++;
                while (i < n && t[i] != ch) {
                    if (t[i] == '\n') return split_fail("a string across lines", i);
                    if (t[i] == '\\') i++;
                    i++;
                }
                i++;
            } else if (ch == '/' && i + 1 < n && t[i + 1] == '/') {
                while (i < n && t[i] != '\n') i++;
            } else if (ch == '/' && i + 1 < n && t[i + 1] == '*') {
                const char *close = strstr(t + i + 2, "*/");
                if (!close) return split_fail("a comment with no end", i);
                i = (size_t)(close - t) + 2;
            } else if (ch == '(') {
                parens++;
                i++;
            } else if (ch == ')') {
                parens--;
                i++;
            } else if (ch == '{') {
                if (depth == 0 && !brace) brace = i;
                depth++;
                i++;
                if (eq) { // An initializer's numbers, which this would go through a character at a time, changing nothing
                    const size_t end = split_plain_end(t, n, i);
                    if (plains && end - i >= SPLIT_PLAIN_LISTED) vec_push(*plains, ((split_plain){i, end}));
                    i = end;
                }
            } else if (ch == '}') {
                depth--;
                i++;
                if (depth < 0) return split_fail("a } closing nothing", i);
                if (depth == 0 && parens == 0) {
                    const char *c = split_clean(t, start, brace);
                    size_t name, len;
                    if (!split_first_word_is(c, brace - start, "typedef") && split_function_head(c, brace - start, &name, &len)) {
                        vec_push(*out, ((split_item){.start = start, .end = i, .brace = brace, .name = start + name, .name_len = len,
                                                     .number = -1, .kind = SPLIT_FUNCTION, .source = of, .code = of_purr,
                                                     .lines = lines, .conditional = conditional, .conditional_head = conditional_head,
                                                     .is_static = split_is_static(c, name),
                                                     .inline_shared = split_has_word(c, name, "PURR_INLINE_HELPER")
                                                                      || split_has_word(c, name, "always_inline"),
                                                     .inline_code = split_has_word(c, name, "PURR_INLINE_CODE")}));
                        done = true;
                    }
                }
            } else if (ch == ';' && depth == 0 && parens == 0) {
                i++;
                const size_t end = i;
                // Its declaration, up to an initializer, which may be megabytes of a table
                const size_t head = eq ? eq : end - 1;
                const char *c = split_clean(t, start, head);
                const size_t len = head - start;
                size_t name, name_len;
                if (split_first_word_is(c, len, "typedef") || split_first_word_is(c, len, "extern")
                    || split_first_word_is(c, len, "_Static_assert")) {
                    vec_push(*out, ((split_item){.start = start, .end = end, .number = -1, .kind = SPLIT_BOTH}));
                } else if (!eq && split_function_head(c, len, &name, &name_len)) {
                    vec_push(*out, ((split_item){.start = start, .end = end, .name = start + name, .name_len = name_len,
                                                 .number = -1, .kind = SPLIT_BOTH, .prototype = true,
                                                 .conditional = conditional}));
                } else {
                    // A struct, union or enum declared alone has no declarator: its last word follows the keyword
                    // or the braces
                    bool tag = false;
                    if (!eq) {
                        size_t e = len;
                        while (e > 0 && (c[e - 1] == ' ' || c[e - 1] == '\t' || c[e - 1] == '\n' || c[e - 1] == '\r')) e--;
                        if (e > 0 && c[e - 1] == '}') tag = true;
                        size_t s = e;
                        while (s > 0 && split_ident_char(c[s - 1])) s--;
                        size_t p = s;
                        while (p > 0 && (c[p - 1] == ' ' || c[p - 1] == '\t' || c[p - 1] == '\n')) p--;
                        size_t w = p;
                        while (w > 0 && split_ident_char(c[w - 1])) w--;
                        if (s < e && (split_word_is(c + w, p - w, "struct") || split_word_is(c + w, p - w, "union")
                                      || split_word_is(c + w, p - w, "enum")))
                            tag = true;
                    }
                    bool constant = false, unsized = false;
                    if (tag) {
                        vec_push(*out, ((split_item){.start = start, .end = end, .number = -1, .kind = SPLIT_BOTH}));
                    } else if (split_variable(c, len, &name, &name_len, &constant, &unsized)) {
                        vec_push(*out, ((split_item){.start = start, .end = end, .init = head, .name = start + name,
                                                     .name_len = name_len, .number = -1, .kind = SPLIT_VARIABLE,
                                                     .constant = constant, .unsized = unsized, .conditional_head = conditional_head,
                                                     .is_static = split_is_static(c, name)}));
                    } else {
                        return split_fail("a declaration of no variable this follows", start);
                    }
                }
                done = true;
            } else {
                if (ch == '=' && depth == 0 && parens == 0 && !eq) eq = i;
                i++;
            }
        }
        if (!done) return split_fail("a declaration with no end", start);
    }
    return true;
}

// Carry member access across whitespace and comments. Looking back over raw bytes would
// mistake the period in `// Already destroyed.` for a dot before the next call.
static bool split_member_token(const char *t, const size_t from, const size_t i, const bool member)
{
    const char ch = t[i];
    if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') return member;
    return ch == '.' || (ch == '>' && i > from && t[i - 1] == '-');
}

// A run of the items, whose names one thread finds
typedef struct split_scan {
    const char *t;
    const split_plain_list *plains;
    const split_names *names;
    split_item *items;
    int count;
    VEC(split_ref) refs;
    VEC(uint32_t) fields; // The names found after a . or -> where who names what is asked: fields' names too
} split_scan;

// Finds the names the item writes, outside strings, comments and directives but a #define's.
static void split_scan_item(split_scan *s, split_item *it)
{
    const char *t = s->t;
    const size_t from = it->start, to = it->end;
    const split_plain *plain = split_plain_after(s->plains, from), *const plains = s->plains->items + s->plains->count;
    // What a type's members are called is no field written by code: only what names its users (split_reach_names)
    const bool uses = it->kind != SPLIT_BOTH || it->define;
    it->ref_count = s->refs.count; // Its first, until the thread's are all found
    bool member = false;
    for (size_t i = from; i < to;) {
        if (plain < plains && i >= plain->from) {
            if (i < plain->to) {
                i = plain->to;
                member = false;
            }
            plain++;
            continue;
        }
        const char ch = t[i];
        if (split_ident_start(ch)) {
            uint64_t h = 0xCBF29CE484222325ull;
            size_t e = i;
            for (; e < to && split_ident_char(t[e]); e++) h = (h ^ (uint8_t)t[e]) * 0x100000001B3ull;
            const int number = split_number(s->names, t + i, e - i, h);
            if (number >= 0) {
                if (!member) vec_push(s->refs, ((split_ref){(uint32_t)i, (uint32_t)number}));
                else if (uses) vec_push(s->fields, (uint32_t)number);
            }
            member = false;
            i = e;
        } else if (ch == '"' || ch == '\'') {
            member = false;
            i++;
            while (i < to && t[i] != ch) {
                if (t[i] == '\\') i++;
                i++;
            }
            i++;
        } else if (ch == '/' && i + 1 < to && t[i + 1] == '/') {
            while (i < to && t[i] != '\n') i++;
        } else if (ch == '/' && i + 1 < to && t[i + 1] == '*') {
            const char *close = strstr(t + i + 2, "*/");
            i = close ? (size_t)(close - t) + 2 : to;
        } else if (ch == '#' && (i == 0 || t[i - 1] == '\n') && !(to - i > 7 && memcmp(t + i, "#define", 7) == 0)) {
            i = split_line_end(t, to, i); // #line's file names no function
        } else if (ch >= '0' && ch <= '9') {
            member = false;
            while (i < to && split_ident_char(t[i])) i++;
        } else {
            member = split_member_token(t, from, i, member);
            i++;
        }
    }
}

static void split_scan_run(void *context, const uint32_t run)
{
    split_scan *s = &((split_scan *)context)[run];
    for (int i = 0; i < s->count; i++) split_scan_item(s, &s->items[i]);
    // The list stays where it is now
    for (int i = 0; i < s->count; i++) {
        split_item *it = &s->items[i];
        const int first = it->ref_count, end = i + 1 < s->count ? s->items[i + 1].ref_count : s->refs.count;
        it->refs = s->refs.items + first;
        it->ref_count = end - first;
    }
}

// Where a cut writes: text of its own, let go of once its file is written, as a big game's C is a hundred megabytes and
// the arena keeps what it's given.
typedef struct split_out {
    char *data;
    size_t len, cap;
} split_out;

static void split_write(split_out *o, const char *s, const size_t n)
{
    if (o->len + n + 1 > o->cap) {
        size_t cap = o->cap ? o->cap + o->cap / 2 : 4096;
        if (cap < o->len + n + 1) cap = o->len + n + 1;
        o->data = realloc(o->data, cap);
        if (!o->data) abort();
        o->cap = cap;
    }
    memcpy(o->data + o->len, s, n);
    o->len += n;
    o->data[o->len] = '\0';
}

static void split_put(split_out *o, const char *s)
{
    split_write(o, s, strlen(s));
}

// Larger static consts than this are the plumbing's alone (tables of rows), not copied.
// Explicitly sized lookup tables (like purr_comp_col_*[PURR_ARCHETYPE_COUNT]) keep their size
// in extern declarations and need not be duplicated into every partition that indexes them.
#define SPLIT_SHARED_CONST 16384
#define SPLIT_SHARED_SIZED 512

// The most parts each side's code is cut into (codegen_options.split_code_parts), and its source files'
#define SPLIT_MOST_PARTS 32
#define SPLIT_MOST_SOURCES 32
// ...and its packages': the first is every small file's, and a file of a package with this much C has its own
#define SPLIT_MOST_PACKAGES 24
#define SPLIT_PACKAGE_OWN (48u * 1024u)

// A file the C is cut into
typedef struct split_file {
    bool plumbing; // Compiled as the plumbing is
    bool in_parts; // ...and its side is in parts
    bool sources;  // Has functions of the game's own code: each has its #line, counted as they're written (write_pinned)
    bool whole;    // Its side's one file
    bool used;     // Owns a definition (or is a side's primary file)
    int part;      // Its number among its side's parts, or -1: its side's data
    int source;    // ...or among its source files' (1 on), or 0
    int package;   // ...or among its packages' (1 on), or 0
} split_file;

// A file nobody of the game edits, a package's or one purr wrote: its hash (split_line_source), the C that's of it,
// and its part
typedef struct split_package {
    uint64_t source;
    size_t size;
    int file;
} split_package;

typedef VEC(split_package) split_package_list;

// The text cut: what it is, and where each piece goes
typedef struct split_cut {
    const char *t;
    size_t n;
    split_item_list items;
    split_plain_list plains;
    split_names names;
    bool sided;     // The code's side is apart from the plumbing's (split_plumbing)
    bool optimized; // ...and none of the game's functions is on it (code_optimized)
    bool by_source; // The one side there is goes by source files too: a game as it ships, in parts (split_code_parts)
    split_file files[SPLIT_MOST_FILES];
    int file_count;
    split_package_list packages; // In the order of their hashes, so each keeps its number
    split_package_list wide;     // by_source: the source files with more C than a part should have (split_wide_sources)
    // Each side's: its first file, how many its names' hashes choose among, the first of its source files' and how
    // many those are, and its data's. 0 the code's (every one of an unsided text's), 1 the plumbing's
    struct {
        int first, levels, parts, sources_first, sources, data;
    } sides[2];
} split_cut;

// The part a name's hash chooses among 1 << levels. A side cut into twice as many has each part's names in two.
static int split_part_of(const uint64_t hash, const int levels)
{
    int part = 0;
    for (int k = 0; k < levels; k++) part = part * 2 + (int)(hash >> k & 1u);
    return part;
}

// Writes [from, to) of an item, its renamed names as purr_split_<name>.
static void split_copy(split_out *o, const split_cut *cut, const split_item *it, const size_t from, const size_t to)
{
    size_t at = from;
    for (int i = 0; i < it->ref_count; i++) {
        const split_ref r = it->refs[i];
        if (r.at < from) continue;
        if (r.at >= to) break;
        if (!cut->names.list.items[r.name].renamed) continue;
        split_write(o, cut->t + at, r.at - at);
        split_write(o, "purr_split_", 11);
        at = r.at;
    }
    split_write(o, cut->t + at, to - at);
}

// Writes item [from, to) with its linkage made external, as other files name it too: `static` (or the macro meaning it)
// in its specifiers, before its name, becomes PURR_SPLIT.
static void split_put_external(split_out *o, const split_cut *cut, const split_item *it, const size_t to)
{
    static const struct {
        const char *word, *as;
    } swaps[] = {{"static", "PURR_SPLIT"},
                 {"PURR_CODE", "PURR_SPLIT"},
                 {"PURR_INLINE_CODE", "PURR_SPLIT"},
                 {"PURR_HELPER", "PURR_SPLIT_HELPER"},
                 {"PURR_INLINE_HELPER", "PURR_SPLIT_HELPER"},
                 {"PURR_SHARD_FN", "PURR_SPLIT"},
                 {"PURR_ROWS", "PURR_SPLIT __attribute__((noinline))"},
                 {"inline", ""}};
    const size_t from = it->start, name_at = it->name;
    const char *c = split_clean(cut->t, from, name_at);
    size_t at = from;
    for (size_t i = 0; i < name_at - from;) {
        if (!split_ident_start(c[i]) || (i > 0 && split_ident_char(c[i - 1]))) {
            i++;
            continue;
        }
        size_t e = i;
        while (e < name_at - from && split_ident_char(c[e])) e++;
        for (size_t k = 0; k < sizeof swaps / sizeof swaps[0]; k++) {
            if (!split_word_is(c + i, e - i, swaps[k].word)) continue;
            split_copy(o, cut, it, at, from + i);
            split_put(o, swaps[k].as);
            at = from + e;
            break;
        }
        i = e;
    }
    split_copy(o, cut, it, at, to);
}

// A variable's declaration for a file that doesn't define it: `extern`, without its initializer.
static void split_put_extern(split_out *o, const split_cut *cut, const split_item *it)
{
    const char *t = cut->t;
    size_t end = it->init;
    while (end > it->start && (t[end - 1] == ' ' || t[end - 1] == '\t' || t[end - 1] == '\n')) end--;
    split_put(o, "extern ");
    split_put_external(o, cut, it, end);
    split_put(o, ";");
}

// Writes the conditional directives (#if, #else, #endif...) at the starts of the lines of t[from, to): what a file
// keeps of an item it leaves out, as an #endif in a function's head may close an #if before it.
static void split_put_conditionals(split_out *o, const char *t, const size_t from, const size_t to)
{
    for (size_t i = from; i < to; i++) {
        if (i != from && t[i - 1] != '\n') continue;
        size_t k = i;
        while (k < to && (t[k] == ' ' || t[k] == '\t')) k++;
        if (k >= to || t[k] != '#') continue;
        const size_t end = split_line_end(t, to, k);
        if (split_conditional(t, k, end)) {
            split_put(o, "\n");
            split_write(o, t + k, end - k);
            split_put(o, "\n");
        }
        i = end;
    }
}

static const char split_macros[] =
    "// This build's generated C is in several files: what one names of another's is linked by name, inside the game\n"
    "#if defined(_WIN32)\n#define PURR_SPLIT __attribute__((unused))\n#else\n"
    "#define PURR_SPLIT __attribute__((unused, visibility(\"hidden\")))\n#endif\n"
    "#ifdef PURR_DEBUG_PLUMBING\n#define PURR_SPLIT_HELPER PURR_SPLIT\n#else\n"
    "#define PURR_SPLIT_HELPER PURR_SPLIT __attribute__((nodebug))\n#endif\n\n";

// Where a small constant is: each file that names it has its own, and one nobody names stays in the file its name
// gives it. (An inline helper nobody names is in none.)
static split_files split_shared_in(const split_name *e)
{
    return split_files_any(e->users) ? e->users : split_files_one(e->file);
}

// The side a variable goes to, as far as who names it is known: the plumbing's, or the code's where codegen lists it as
// the code's or it's a static one the plumbing's files don't name.
static int split_variable_side(const split_cut *cut, const split_name *e)
{
    if (!cut->sided || e->pinned) return 0;
    if (!e->is_static || !split_files_any(e->users)) return 1;
    for (int f = 0; f < cut->file_count; f++) {
        if (cut->files[f].plumbing && split_files_has(e->users, f)) return 1;
    }
    return 0;
}

static int split_variable_file(const split_cut *cut, const split_name *e)
{
    const int side = split_variable_side(cut, e);
    if (e->data && cut->sides[side].data >= 0) return cut->sides[side].data;
    if (e->pinned || split_word_is(e->name, e->len, "purr_game_api")) return cut->sides[side].first;
    return cut->sides[side].first + split_part_of(e->hash, cut->sides[side].levels);
}

// The refs of an item from the place `from` on, named by the files `by`. True if one is new to a name.
static bool split_name_by(split_cut *cut, const split_item *it, const size_t from, const split_files by)
{
    bool grew = false;
    for (int i = it->ref_count - 1; i >= 0 && it->refs[i].at >= from; i--)
        grew |= split_files_add(&cut->names.list.items[it->refs[i].name].users, by);
    return grew;
}

// Who names what: a function's body is its file's, and a variable's initializer, a macro's body and a shared helper's
// are the files' that have the variable or the helper, or use the macro, which depends on who names them. Names only
// gain users, so this ends.
static void split_reach_names(split_cut *cut)
{
    split_name *names = cut->names.list.items;
    for (int i = 0; i < cut->items.count; i++) {
        const split_item *it = &cut->items.items[i];
        if (it->kind == SPLIT_FUNCTION && !names[it->number].shared)
            split_name_by(cut, it, it->start, split_files_one(names[it->number].file));
    }
    split_files all = {{0}};
    for (int f = 0; f < cut->file_count; f++) split_files_add(&all, split_files_one(f));
    for (bool grew = true; grew;) {
        grew = false;
        for (int i = 0; i < cut->items.count; i++) {
            const split_item *it = &cut->items.items[i];
            if (it->number < 0 || it->prototype || !it->ref_count) continue;
            const split_name *e = &names[it->number];
            if (it->define) { // A macro named as something else is: anyone's
                grew |= split_name_by(cut, it, it->name + it->name_len, e->function || e->variable ? all : e->users);
            } else if (it->kind == SPLIT_FUNCTION) {
                if (e->shared) grew |= split_name_by(cut, it, it->start, e->users);
            } else if (it->kind == SPLIT_VARIABLE) {
                grew |= split_name_by(cut, it, it->init,
                                      e->shared ? split_shared_in(e) : split_files_one(split_variable_file(cut, e)));
            }
        }
    }
}

static void split_put_unused(split_out *o, const char *t, const size_t start, const size_t end)
{
    static const char attr[] = "__attribute__((unused)) ";
    if (end - start < sizeof attr - 1 || memcmp(t + start, attr, sizeof attr - 1) != 0) split_put(o, attr);
}

// What goes before a function whose lines are a file's of the game's own code: the #line in force where it was. And
// after it, that what follows is no line of that file.
static void split_put_line(split_out *o, const char *t, const split_file *file, const split_item *it, const split_item *line)
{
    if (!it->lines || !line || !file->sources) return;
    split_write(o, t + line->start, line->end - line->start);
    split_put(o, "\n");
}

static void split_put_line_end(split_out *o, const char *self, const split_file *file, const split_item *it)
{
    if (!it->lines || !(file->sources || it->source)) return;
    split_put(o, "#line 1 \"");
    split_put(o, self);
    split_put(o, "\"\n");
}

// Writes the text's file `f` into `o`, with the #line directives naming the text itself as they are there: whoever
// writes the file counts them (write_pinned).
static void split_emit(const split_cut *cut, const int f, const char *self, split_out *o)
{
    const char *t = cut->t;
    const split_file *file = &cut->files[f];
    if (!file->used) {
        split_put(o, "// Generated by purrc: no definitions in this partition.\ntypedef int purr_empty_partition;\n");
        return;
    }
    bool *declared = arena_alloc(sizeof *declared * (size_t)(cut->names.list.count + 1)); // Variables of other files
    const split_item *line = NULL; // The #line in force, for the function it's about
    split_put(o, split_macros);
    for (int i = 0; i < cut->items.count; i++) {
        const split_item *it = &cut->items.items[i];
        const split_name *e = it->number < 0 || it->define ? NULL : &cut->names.list.items[it->number];
        if (it->line_dir) {
            line = it;
            continue;
        }
        if (it->kind == SPLIT_BOTH && !(e && e->function)) {
            // Standalone comments carry no code; a side in parts, and the plumbing, leave them out, so adding a
            // declaration doesn't dirty unrelated parts
            if (it->comment && (!file->whole || file->plumbing)) continue;
            // A prototype of what none of the files defines is only needed where it's named
            if (it->prototype && !file->whole && !(e && split_files_has(e->users, f))) {
                if (it->conditional) split_put_conditionals(o, t, it->start, it->end);
                continue;
            }
            split_copy(o, cut, it, it->start, it->end);
            split_put(o, "\n");
            continue;
        }
        const bool named = split_files_has(e->users, f);
        if (e->function && e->shared) {
            // Keep the declaration and body together in every file that calls this helper.
            if (named) {
                if (it->kind == SPLIT_FUNCTION) split_put_line(o, t, file, it, line);
                split_copy(o, cut, it, it->start, it->end);
                split_put(o, "\n");
                if (it->kind == SPLIT_FUNCTION) split_put_line_end(o, self, file, it);
            } else if (it->prototype ? it->conditional : it->conditional_head) {
                split_put_conditionals(o, t, it->start, it->prototype ? it->end : it->brace);
            }
            continue;
        }
        const bool own = e->file == f, external = split_files_other(e->users, e->file);
        if (it->kind == SPLIT_BOTH) { // A prototype of a function defined here
            if (own && !external) split_copy(o, cut, it, it->start, it->end);
            else if (own || named) split_put_external(o, cut, it, it->end);
            else if (it->conditional) split_put_conditionals(o, t, it->start, it->end); // A file that never names it doesn't declare it
            if (own || named) split_put(o, "\n");
        } else if (it->kind == SPLIT_FUNCTION) {
            if (own) {
                split_put_line(o, t, file, it, line);
                if (external) split_put_external(o, cut, it, it->end);
                else split_copy(o, cut, it, it->start, it->end);
                split_put(o, "\n");
                split_put_line_end(o, self, file, it);
            } else if (named) {
                size_t head = it->brace;
                while (head > it->start && (t[head - 1] == ' ' || t[head - 1] == '\t' || t[head - 1] == '\n')) head--;
                split_put_external(o, cut, it, head);
                split_put(o, "\n;\n"); // A trailing // comment in the signature must end first.
            } else if (it->conditional_head) {
                split_put_conditionals(o, t, it->start, it->brace);
            }
        } else if (e->shared ? split_files_has(split_shared_in(e), f) : own) {
            // Who names what is conservative: a shared initializer can move after it has already retained a constant
            // here. Keep those harmless copies warning-clean.
            if (e->shared) split_put_unused(o, t, it->start, it->end);
            if (!e->shared && external && it->is_static) split_put_external(o, cut, it, it->end);
            else split_copy(o, cut, it, it->start, it->end);
            split_put(o, "\n");
        } else if (named && !declared[it->number]) {
            split_put_extern(o, cut, it);
            split_put(o, "\n");
            declared[it->number] = true;
        } else if (it->conditional_head) {
            split_put_conditionals(o, t, it->start, it->init);
        }
    }
}

// Adds a side's files, for a side whose own definitions are `size` long (`data` of it large constants and `sources`
// functions that go by their source file), with `both` bytes of shared declarations.
static void split_side(split_cut *cut, const codegen_options *opts, const bool plumbing, const size_t size, const size_t both,
                       const size_t data, const size_t sources)
{
    const int side = cut->sided && plumbing;
    const bool in_parts = opts->split_code && (plumbing || !cut->sided || (opts->split_own_code && !cut->optimized))
                          && both + size >= opts->split_code_min_bytes;
    const size_t code = size > data + sources ? size - data - sources : 0;
    const int most = opts->split_code_parts ? opts->split_code_parts : 4;
    int levels = 0, by_source = 0;
    if (in_parts) {
        while ((2 << levels) <= most && (2 << levels) <= SPLIT_MOST_PARTS && code / (size_t)(2 << levels) >= opts->split_code_part_bytes)
            levels++;
        // The source files' parts are the ones an edit compiles, so they stay small for incremental rebuilds
        const size_t source_bytes = opts->split_code_part_bytes > 128u * 1024u ? 32u * 1024u : opts->split_code_part_bytes / 4;
        if (sources) by_source = 1;
        while (by_source && by_source * 2 <= most && by_source * 2 <= SPLIT_MOST_SOURCES
               && sources / (size_t)(by_source * 2) >= source_bytes)
            by_source *= 2;
    }
    const int first = cut->file_count, parts = 1 << levels;
    for (int i = 0; i < parts; i++) {
        cut->files[cut->file_count++] = (split_file){.plumbing = plumbing, .in_parts = in_parts, .whole = !in_parts, .part = i,
                                                     .sources = opts->line_directives && (!plumbing || (!in_parts && sources))};
    }
    const int sources_first = cut->file_count;
    for (int i = 0; i < by_source; i++) {
        cut->files[cut->file_count++] = (split_file){.plumbing = plumbing, .in_parts = true, .part = i, .source = i + 1,
                                                     .sources = opts->line_directives};
    }
    int data_file = -1;
    if (in_parts) {
        data_file = cut->file_count;
        cut->files[cut->file_count++] = (split_file){.plumbing = plumbing, .in_parts = true, .part = -1};
    }
    cut->sides[side].first = first;
    cut->sides[side].levels = levels;
    cut->sides[side].parts = parts;
    cut->sides[side].sources_first = sources_first;
    cut->sides[side].sources = by_source;
    cut->sides[side].data = data_file;
}

// What a generated function's name, purr_<what>_<whose>, says it's of (`whose`): "Move" of purr_system_Move and of its
// row loops, purr_rows_Move_0. False for a name of another form.
static bool split_of(const char *t, const split_item *it, const char **whose, size_t *len)
{
    const char *s = t + it->name;
    size_t at = 5;
    if (it->name_len < 7 || memcmp(s, "purr_", 5) != 0) return false;
    while (at < it->name_len && s[at] != '_') at++;
    if (at + 1 >= it->name_len) return false;
    *whose = s + at + 1;
    *len = it->name_len - at - 1;
    return true;
}

// The number in `of` of the function `whose` says, or of that before its last _ and digits (a row loop's), or -1
static int split_whose(const split_names *of, const char *whose, const size_t len)
{
    const int found = split_number(of, whose, len, split_hash(whose, len));
    size_t end = len;
    while (end && whose[end - 1] >= '0' && whose[end - 1] <= '9') end--;
    return found >= 0 || end == len || end < 2 || whose[end - 1] != '_' ? found : split_number(of, whose, end - 1, split_hash(whose, end - 1));
}

// Gives what's generated for one of the game's functions on the plumbing's side (a system's row loops, its tasks) that
// function's source file, where it has no line of its own.
static void split_own_sources(split_cut *cut)
{
    split_names of = {0};
    VEC(uint64_t) sources = {0};
    const char *whose;
    size_t len;
    for (int i = 0; i < cut->items.count; i++) {
        const split_item *it = &cut->items.items[i];
        if (it->kind != SPLIT_FUNCTION || !it->source || (it->code && cut->sided && !cut->optimized) || !split_of(cut->t, it, &whose, &len)) continue;
        if (split_add(&of, whose, len) == sources.count) vec_push(sources, it->source);
    }
    for (int i = 0; i < cut->items.count && sources.count; i++) {
        split_item *it = &cut->items.items[i];
        if (it->kind != SPLIT_FUNCTION || it->source || !split_of(cut->t, it, &whose, &len)) continue;
        int found = split_whose(&of, whose, len);
        const char *next = memchr(whose, '_', len);
        if (found < 0 && next) found = split_whose(&of, next + 1, len - (size_t)(next + 1 - whose)); // purr_predict_run_Move
        if (found >= 0) it->source = sources.items[found];
    }
}

// The package's file `source` is, or NULL
static split_package *split_package_of(const split_cut *cut, const uint64_t source)
{
    for (int i = 0; source && i < cut->packages.count; i++)
        if (cut->packages.items[i].source == source) return &cut->packages.items[i];
    return NULL;
}

// Adds the packages' parts. A file's number is its place among them all, whatever is in it, so that one that grows
// moves no other; one with little C shares the first, as a part costs the declarations it starts with.
static void split_packages(split_cut *cut, const codegen_options *opts)
{
    int shared = -1, owned = 1;
    for (int i = 0; i < cut->packages.count; i++) {
        split_package *p = &cut->packages.items[i];
        const bool own = p->size >= SPLIT_PACKAGE_OWN && owned < SPLIT_MOST_PACKAGES;
        if (!p->size || (!own && shared >= 0)) {
            p->file = shared;
            continue;
        }
        p->file = cut->file_count;
        if (own) owned++;
        else shared = p->file;
        cut->files[cut->file_count++] = (split_file){.plumbing = cut->sided, .in_parts = true, .part = i + 1, .package = own ? i + 2 : 1,
                                                     .sources = opts->line_directives};
    }
}

static int split_source_order(const void *a, const void *b)
{
    const uint64_t x = ((const split_package *)a)->source, y = ((const split_package *)b)->source;
    return (x > y) - (x < y);
}

// Finds the source files of the game with more C than a part should have: a whole game in one file would be one part,
// compiled and optimized on one thread. Their functions go by their names' hashes, in all of the parts.
static void split_wide_sources(split_cut *cut, const size_t part_bytes)
{
    split_package_list all = {0};
    for (int i = 0; i < cut->items.count; i++) {
        const split_item *it = &cut->items.items[i];
        if (it->kind != SPLIT_FUNCTION || !it->source || cut->names.list.items[it->number].shared || split_package_of(cut, it->source)) continue;
        vec_push(all, ((split_package){.source = it->source, .size = it->end - it->start}));
    }
    if (all.count) qsort(all.items, (size_t)all.count, sizeof *all.items, split_source_order);
    for (int i = 0; i < all.count;) {
        split_package one = all.items[i++];
        while (i < all.count && all.items[i].source == one.source) one.size += all.items[i++].size;
        if (one.size > part_bytes) vec_push(cut->wide, one);
    }
}

// Whether a function is put by the file its lines are of
static bool split_goes_by_source(const split_cut *cut, const split_item *it)
{
    for (int i = 0; i < cut->wide.count; i++) {
        if (cut->wide.items[i].source == it->source) return false;
    }
    return it->source != 0;
}

// Works out the cut of `c`, whose own name in its #line directives is `self`, with the variables starting at the
// `code_count` offsets `code_at` the code's and the `packages` its packages' files. False where it can't be cut
// (split_why).
static bool split_text(split_cut *cut, const sb *c, const char *self, const codegen_options *opts, const size_t *code_at, const int code_count,
                       const split_package_list packages)
{
    *cut = (split_cut){.t = c->data ? c->data : "", .n = c->len, .sided = opts->split_plumbing, .optimized = opts->code_optimized,
                       .by_source = !opts->split_plumbing && opts->split_code && opts->split_code_parts > 0, .packages = packages};
    const char *t = cut->t;
    split_why = NULL;
    if (c->len > UINT32_MAX) return split_fail("more than 4 GiB of it", 0);
    if (!split_items(t, c->len, self, &cut->items, &cut->plains)) return false;
    if (cut->sided || cut->by_source) split_own_sources(cut);
    for (int i = 0; i < cut->items.count; i++) {
        split_item *it = &cut->items.items[i];
        if (it->define || (it->kind != SPLIT_BOTH || it->prototype)) it->number = split_add(&cut->names, t + it->name, it->name_len);
        if (it->number < 0 || it->kind == SPLIT_BOTH) continue;
        split_name *e = &cut->names.list.items[it->number];
        if (it->kind == SPLIT_FUNCTION) {
            const bool code = cut->sided && !cut->optimized && it->code;
            if (e->variable) return split_fail("a function with a variable's name", it->start);
            if (e->function && e->code != code) return split_fail("a function defined as the game's code and as plumbing", it->start);
            const bool shared = it->is_static && (it->inline_shared || (it->inline_code && opts->split_code && !code));
            e->shared = e->function ? e->shared && shared : shared;
            e->function = true;
            e->code = code;
            e->is_static = e->is_static || it->is_static;
        } else {
            if (e->function) return split_fail("a variable with a function's name", it->start);
            for (int k = 0; k < code_count; k++) e->pinned = e->pinned || code_at[k] == it->start;
            const bool small = it->end - it->start <= (it->is_static && !it->unsized ? SPLIT_SHARED_SIZED : SPLIT_SHARED_CONST);
            const bool shared = it->is_static && it->constant && small;
            e->shared = (e->variable ? e->shared && shared : shared) && !e->pinned; // (The code's stay out of the plumbing)
            e->variable = true;
            e->is_static = e->is_static || it->is_static;
            e->data |= it->constant && !small;
        }
    }
    if (cut->by_source) split_wide_sources(cut, opts->split_code_part_bytes);
    // The sides' sizes, which say how many files each is cut into
    size_t both = 0, sizes[2] = {0}, data[2] = {0}, sources[2] = {0};
    for (int i = 0; i < cut->items.count; i++) {
        const split_item *it = &cut->items.items[i];
        const size_t size = it->end - it->start;
        const split_name *e = it->number < 0 ? NULL : &cut->names.list.items[it->number];
        if (it->kind == SPLIT_BOTH) {
            both += size;
            continue;
        }
        const int side = cut->sided && !e->code && !e->pinned;
        sizes[side] += size;
        if (it->kind == SPLIT_VARIABLE && e->data) data[side] += size;
        if ((side || cut->by_source) && it->kind == SPLIT_FUNCTION && split_goes_by_source(cut, it) && !e->shared) {
            sources[side] += size;
            split_package *package = split_package_of(cut, it->source);
            if (package) package->size += size;
        }
    }
    if (cut->sided) split_side(cut, opts, false, sizes[0], both, data[0], sources[0]);
    split_side(cut, opts, cut->sided, sizes[cut->sided], both, data[cut->sided], sources[cut->sided]);
    if (cut->sides[cut->sided].sources) split_packages(cut, opts);
    for (int i = 0; i < cut->items.count; i++) {
        const split_item *it = &cut->items.items[i];
        if (it->kind != SPLIT_FUNCTION) continue;
        split_name *e = &cut->names.list.items[it->number];
        const int side = cut->sided && !e->code;
        const split_package *package = side || cut->by_source ? split_package_of(cut, it->source) : NULL;
        if (package && package->file > 0) {
            e->file = package->file;
        } else if (cut->sides[side].sources && split_goes_by_source(cut, it)) {
            e->file = cut->sides[side].sources_first + (int)(it->source >> 1 & (uint64_t)(cut->sides[side].sources - 1));
        } else {
            // The schema's function has the types' hash, which is read from its side's first file (game_types_in)
            e->file = cut->sides[side].first;
            if (!split_word_is(e->name, e->len, "purr_embed_schema")) e->file += split_part_of(e->hash, cut->sides[side].levels);
        }
    }
    // What each item names, on every thread: a run of the items each, of about as much text
    enum { RUNS = 64 };
    split_scan runs[RUNS];
    int run_count = 0;
    for (int at = 0; at < cut->items.count;) {
        const int from = at;
        const size_t until = c->len / RUNS * (size_t)(run_count + 1);
        while (at < cut->items.count && (at == from || run_count == RUNS - 1 || cut->items.items[at].end <= until)) at++;
        runs[run_count++] = (split_scan){.t = t, .plains = &cut->plains, .names = &cut->names,
                                         .items = cut->items.items + from, .count = at - from};
    }
    build_threads_each((uint32_t)run_count, c->len < (1u << 18) ? 1u : 0u, split_scan_run, runs);
    for (int r = 0; r < run_count; r++) {
        for (int i = 0; i < runs[r].fields.count; i++) cut->names.list.items[runs[r].fields.items[i]].field = true;
    }
    for (int i = 0; i < cut->names.list.count; i++) {
        split_name *e = &cut->names.list.items[i];
        if (e->variable) e->file = split_variable_file(cut, e);
    }
    split_reach_names(cut);
    for (int f = 0; f < cut->file_count; f++) {
        const split_file *sf = &cut->files[f];
        cut->files[f].used = sf->part == 0 && !sf->source && !sf->package;
    }
    for (int i = 0; i < cut->names.list.count; i++) {
        split_name *e = &cut->names.list.items[i];
        if (!e->function && !e->variable) continue;
        if (e->variable) e->file = split_variable_file(cut, e);
        if (!e->shared || (e->variable && !split_files_any(e->users))) cut->files[e->file].used = true;
        if (!e->is_static || e->shared || e->field || !split_files_other(e->users, e->file)) continue;
        // (The game's code keeps its names where the plumbing knows them, which debuggers show)
        bool kept = false;
        for (int f = 0; f < cut->file_count && cut->sided && !cut->files[e->file].plumbing; f++)
            kept |= cut->files[f].plumbing && split_files_has(e->users, f);
        e->renamed = !kept;
    }
    return true;
}

// ---------------------------------------------------------------------------
// What a program uses of its generated C: build code's program (build_code.c) runs its main alone, which calls the
// roots' code and loads their assets, while the text has the whole game. split_prune keeps the functions and
// variables `root` reaches, through function bodies, variables' initializers and macros' bodies, and everything
// that defines no function or variable (types, prototypes, directives), so what's kept compiles as it did. A name
// counts wherever it's written outside strings, comments and #line, but after `.` or `->` (a field's).

typedef VEC(int) split_reach;

static void split_prune_uses(const char *t, const size_t from, const size_t to, split_names *names, split_reach *more)
{
    bool member = false;
    for (size_t i = from; i < to;) {
        const char ch = t[i];
        if (ch == '"' || ch == '\'') {
            member = false;
            i++;
            while (i < to && t[i] != ch) {
                if (t[i] == '\\') i++;
                i++;
            }
            i++;
        } else if (ch == '/' && i + 1 < to && t[i + 1] == '/') {
            while (i < to && t[i] != '\n') i++;
        } else if (ch == '/' && i + 1 < to && t[i + 1] == '*') {
            const char *close = strstr(t + i + 2, "*/");
            i = close ? (size_t)(close - t) + 2 : to;
        } else if (ch == '#' && (i == 0 || t[i - 1] == '\n') && !(to - i > 7 && memcmp(t + i, "#define", 7) == 0)) {
            i = split_line_end(t, to, i);
        } else if (split_ident_start(ch) && (i == 0 || !split_ident_char(t[i - 1]))) {
            size_t e = i;
            while (e < to && split_ident_char(t[e])) e++;
            const int number = split_number(names, t + i, e - i, split_hash(t + i, e - i));
            if (number >= 0 && !names->list.items[number].reached && !member) {
                names->list.items[number].reached = true;
                vec_push(*more, number);
            }
            member = false;
            i = e;
        } else if (ch >= '0' && ch <= '9') {
            member = false;
            while (i < to && split_ident_char(t[i])) i++;
        } else {
            member = split_member_token(t, from, i, member);
            i++;
        }
    }
}

// `c` with only what `root` reaches, into `out`. False, writing nothing, where it can't be cut.
static bool split_prune(const sb *c, const char *root, sb *out)
{
    const char *t = c->data ? c->data : "";
    split_item_list items = {0};
    split_why = NULL;
    if (!split_items(t, c->len, NULL, &items, NULL)) return false;
    // Each name's definitions: functions, variables and macros, in a list through `next`
    split_names names = {0};
    int *next = arena_alloc(sizeof(int) * (size_t)(items.count ? items.count : 1));
    for (int i = items.count - 1; i >= 0; i--) {
        split_item *it = &items.items[i];
        if (it->kind == SPLIT_BOTH && !it->define) continue;
        it->number = split_add(&names, t + it->name, it->name_len);
        split_name *e = &names.list.items[it->number];
        next[i] = e->first_item;
        e->first_item = i + 1;
    }
    split_reach more = {0};
    const int start = split_number(&names, root, strlen(root), split_hash(root, strlen(root)));
    if (start < 0) return split_fail("no function to start from", 0);
    names.list.items[start].reached = true;
    vec_push(more, start);
    while (more.count) {
        const int e = more.items[--more.count];
        for (int i = names.list.items[e].first_item; i; i = next[i - 1]) {
            const split_item *it = &items.items[i - 1];
            split_prune_uses(t, it->define ? it->name + it->name_len : it->start, it->end, &names, &more);
        }
    }
    // What's kept, in its order; what isn't keeps its conditional directives, which may open or close around it
    split_out o = {0};
    size_t at = 0;
    for (int i = 0; i < items.count; i++) {
        const split_item *it = &items.items[i];
        split_write(&o, t + at, it->start - at);
        at = it->end;
        if (it->number < 0 || it->define || names.list.items[it->number].reached) split_write(&o, t + it->start, it->end - it->start);
        else split_put_conditionals(&o, t, it->start, it->end);
    }
    split_write(&o, t + at, c->len - at);
    *out = (sb){.data = arena_alloc(o.len + 1), .len = o.len, .cap = o.len + 1, .line = 1};
    memcpy(out->data, o.data, o.len + 1);
    free(o.data);
    return true;
}
