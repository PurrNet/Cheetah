// What `purr edits` stands between, for edits_test.mjs: a match with others in it, and purr.
//
//   edits_bench match <hosted or room> <players> <simulation>
//     A match in this program, each player's end of it as its game has it: the lines of purr/share.h, and what
//     purr_embed_edits_next and _take add to them, go to the test and come from it with the player's number and a tab in
//     front. Beside them the test hears `in <simulation>`, what the player's game runs from now on, and says `leave`,
//     `join`, and `swap <simulation>`, a page's next program in the last one's place. Four of its seconds are one.
//   edits_bench unity <folder> -o <folder> ..., edits_bench web <folder> -o <folder> ...
//     purr, whose build says what it is of, and what it was made of (built_of.h), and nothing more: its simulation is its sources' and --package's text, its
//     data what comes after the word `field` in them. ERROR in them has it say one. Where --hangs names a file that's
//     there, it starts another that says its number in <file>.other, and neither ends. Where --saves names one, somebody
//     saves a file while it builds, after it was read: the file's first line says which, and the rest is its text.
//   edits_bench has <file>
//     An IDE or a virus scanner, which has the file to itself until its input ends (Windows): it says so once it has.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <share.h>
#endif

// The hosted match's bench and the room's
#define CONSENSUS_TICKS 24000
#include "../../../tests/test_local_data.c"
#include "../../../tests/test_consensus_rebuild.c"

#include "built_of.h"
#include "folders.h"
#include "sys.h"

enum { PLAYERS = 4, SPEED = 4 };

void purr_test_register(const purr_test_case *tc) { (void)tc; }

void purr_test_fail(const char *file, const int line, const char *expr)
{
    fprintf(stderr, "%s:%d: check failed: %s\n", file, line, expr);
    exit(1);
}

// ---- The match ----

typedef struct seat {
    bool begun, here;
    bool swapped;                        // A page that went on in another build, and hasn't begun there
    purr_share *x;
    char runs[PURR_SHARE_IDENTITY + 1u]; // As its game does
    char folder[1024];                   // `from`
    unsigned taken;                      // The last library of it
    bool looks;
    char took[256];
    bool tells;                          // ...which it has to say
    const purr_game *game;
} seat;

static seat seats[PLAYERS];
static bool room_match;
static data_match hosted;
static uint32_t players;

static void out(uint32_t i, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void out(const uint32_t i, const char *format, ...)
{
    va_list values;
    va_start(values, format);
    printf("%u\t", (unsigned)i);
    vprintf(format, values);
    putchar('\n');
    fflush(stdout);
    va_end(values);
}

static const purr_game *game_of(const purr_game *like, const char *identity)
{
    purr_game *g = malloc(sizeof *g + 32);
    MUST(g && strlen(identity) >= PURR_SHARE_IDENTITY);
    uint8_t *simulation = (uint8_t *)(g + 1);
    for (uint32_t i = 0; i < 32u; i++) {
        unsigned byte;
        MUST(sscanf(identity + 2u * i, "%2x", &byte) == 1);
        simulation[i] = (uint8_t)byte;
    }
    *g = *like;
    g->simulation = simulation;
    return g;
}

static purr_session *session_of(const uint32_t i) { return room_match ? room.peers[i].s : hosted.session[i]; }

static void now_runs(const uint32_t i, const char *identity)
{
    snprintf(seats[i].runs, sizeof seats[i].runs, "%s", identity);
    out(i, "in\t%s", seats[i].runs);
}

// As the embed looks in the folder it takes builds from
static void look(const uint32_t i)
{
    seat *t = &seats[i];
    t->looks = false;
    char path[1200];
    for (;;) {
        snprintf(path, sizeof path, "%s/game-%u"
#if defined(_WIN32)
                 ".dll"
#elif defined(__APPLE__)
                 ".dylib"
#else
                 ".so"
#endif
                 , t->folder, t->taken + 1u);
        char *library = sys_read_file(path, NULL);
        if (!library) return;
        t->taken++;
        if (room_match) {
            room.peers[i].next = game_of(&first_game, library);
        } else {
            const char *why = strstr(library, "STARTS OVER");
            snprintf(t->took, sizeof t->took, "%s", why ? why : "");
            t->tells = true;
            now_runs(i, library);
        }
        free(library);
    }
}

static void heard_line(const uint32_t i, const char *line)
{
    seat *t = &seats[i];
    if (strncmp(line, "share\t", 6) == 0) {
        char machine[128];
        const char *answer = strchr(line + 6, '\t');
        MUST(answer);
        snprintf(machine, sizeof machine, "%.*s", (int)(answer - line - 6), line + 6);
        purr_share_free(t->x);
        t->x = purr_share_create(machine, (purr_share_answer)(answer[1] - '0'));
    } else if (strncmp(line, "say\t", 4) == 0) {
        if (!t->x) return;
        purr_share_update(t->x, session_of(i), room_match ? room.step / 60.0 : hosted.now);
        MUST(purr_share_take_line(t->x, line));
    } else if (strncmp(line, "from\t", 5) == 0) {
        snprintf(t->folder, sizeof t->folder, "%s", line + 5);
        t->taken = 0;
    } else if (strcmp(line, "look") == 0) {
        t->looks = true;
    } else if (strncmp(line, "swap\t", 5) == 0) {
        const purr_game *next = game_of(&data_game, line + 5);
        MUST(carry_on(&hosted, i, next));
        t->game = next;
        purr_share_free(t->x);
        t->x = NULL;
        t->begun = false;
        t->swapped = true;
        now_runs(i, line + 5);
    } else if (strcmp(line, "leave") == 0) {
        purr_session_leave(session_of(i));
    } else if (strcmp(line, "join") == 0) {
        if (!room_match) purr_session_join(hosted.session[i], data_end(&hosted, i), purr_loopback_address(1), hosted.now);
    } else {
        fprintf(stderr, "edits_bench: what is '%s'?\n", line);
        exit(1);
    }
}

static void frame(void)
{
    if (room_match) step_room();
    else data_run(&hosted, 1);
    for (uint32_t i = 0; i < players; i++) {
        seat *t = &seats[i];
        const purr_session *s = session_of(i);
        if (!s) continue;
        const purr_session_state state = purr_session_status_of(s).client.state;
        const bool in = state == PURR_SESSION_CONNECTED;
        if (in != t->here) out(i, in ? "here" : "gone");
        t->here = in;
        if (!t->begun && in) {
            t->begun = true;
            t->swapped = false;
            out(i, "begin");
        }
        if (t->swapped && state == PURR_SESSION_OFFLINE) { // It left before, which a page says by itself (edits-page.js, settled)
            t->swapped = false;
            out(i, "release");
        }
        if (!t->x) continue;
        purr_share_update(t->x, session_of(i), room_match ? room.step / 60.0 : hosted.now);
        if (t->folder[0] && t->looks) look(i);
        if (t->tells) out(i, "took\t%s", t->took);
        t->tells = false;
        const char *line;
        while ((line = purr_share_next_line(t->x)) != NULL) {
            if (strncmp(line, "drop\t", 5) == 0) room.peers[i].next = NULL;
            if (strncmp(line, "runs\t", 5) == 0) now_runs(i, line + 5);
            out(i, "%s", line);
        }
    }
}

static sys_gate *gate;
static char *typed;
static size_t typed_size;
static bool typed_ended;

static void read_lines(void *user)
{
    (void)user;
    char bytes[65536];
    int64_t got;
    while ((got = sys_read_input(bytes, sizeof bytes)) > 0) {
        sys_gate_lock(gate);
        typed = realloc(typed, typed_size + (size_t)got + 1u);
        MUST(typed);
        memcpy(typed + typed_size, bytes, (size_t)got);
        typed_size += (size_t)got;
        typed[typed_size] = '\0';
        sys_gate_unlock(gate);
    }
    sys_gate_lock(gate);
    typed_ended = true;
    sys_gate_unlock(gate);
}

static int match_command(char **argv)
{
    room_match = strcmp(argv[2], "room") == 0;
    players = (uint32_t)atoi(argv[3]);
    MUST(players >= 1u && players <= PLAYERS);
    const purr_game *first = game_of(room_match ? &first_game : &data_game, argv[4]);
    if (room_match) {
        for (uint32_t i = 0; i < players; i++) {
            enter(i, first, 1u + i, 0, 0, NULL, 0);
            room.peers[i].tool = true;
        }
        say_tools();
    } else {
        hosted.net = purr_loopback_create(5151);
        MUST(hosted.net);
        for (uint32_t i = 0; i < players; i++) hosted.session[i] = purr_session_create(&(purr_session_desc){.game = first});
        purr_session_start(hosted.session[0], NULL, 0);
        MUST(purr_session_open(hosted.session[0], data_end(&hosted, 0)));
        for (uint32_t i = 1; i < players; i++) purr_session_join(hosted.session[i], data_end(&hosted, i), purr_loopback_address(1), 0);
    }
    for (uint32_t i = 0; i < players; i++) snprintf(seats[i].runs, sizeof seats[i].runs, "%s", argv[4]);
    gate = sys_gate_new();
    MUST(sys_thread_start(read_lines, NULL));
    const int64_t began = sys_now_ms();
    int64_t frames = 0;
    const int rate = (room_match ? 60 : 100) * SPEED;
    for (;;) {
        sys_gate_lock(gate);
        char *lines = typed;
        const bool ended = typed_ended;
        char *rest = NULL;
        char *last = lines ? strrchr(lines, '\n') : NULL;
        if (last) { // Whole lines
            rest = malloc(strlen(last + 1) + 1u);
            MUST(rest);
            strcpy(rest, last + 1);
            typed = rest;
            typed_size = strlen(rest);
            last[0] = '\0';
        } else {
            lines = NULL;
        }
        sys_gate_unlock(gate);
        for (char *at = lines; at;) {
            char *end = strchr(at, '\n');
            if (end) *end = '\0';
            if (at[0]) {
                MUST(at[0] >= '0' && at[0] < '0' + PLAYERS && at[1] == '\t');
                heard_line((uint32_t)(at[0] - '0'), at + 2);
            }
            at = end ? end + 1 : NULL;
        }
        free(lines);
        if (ended) return 0;
        const int64_t due = (sys_now_ms() - began) * rate / 1000;
        if (due > frames + 20) frames = due - 20; // It was held up: time here goes on from now, and not all at once
        while (frames < due) {
            frame();
            frames++;
        }
        sys_sleep_ms(2);
    }
}

// ---- purr ----

typedef struct source {
    char *name, *text;
} source;

static source sources[256];
static int source_count;
static size_t root_size;

static void add_source(void *user, const char *path)
{
    (void)user;
    if (strncmp(path + root_size, "Library/Purr/edits/", 19) == 0) return; // The tool's own
    MUST(source_count < 256);
    char *text = sys_read_file(path, NULL);
    MUST(text);
    source *s = &sources[source_count++];
    s->name = malloc(strlen(path + root_size) + 1u);
    MUST(s->name);
    strcpy(s->name, path + root_size);
    s->text = text;
}

static int by_name(const void *a, const void *b)
{
    return strcmp(((const source *)a)->name, ((const source *)b)->name);
}

static void hex(const uint8_t *bytes, const uint32_t count, char *to)
{
    for (uint32_t i = 0; i < count; i++) snprintf(to + 2u * i, 3, "%02x", bytes[i]);
}

static void put(const char *folder, const char *name, const char *text)
{
    char *path = path_join(folder, name), *at = path_dir(path);
    MUST(sys_mkdirs(at) && sys_write_text(path, text));
    free(at);
    free(path);
}

static int build_command(const int argc, char **argv)
{
    const bool web = strcmp(argv[1], "web") == 0;
    const char *from = argv[2], *to = NULL, *package = NULL, *hangs = NULL, *saves = NULL;
    for (int i = 3; i + 1 < argc; i++) {
        if (strcmp(argv[i], "-o") == 0) to = argv[i + 1];
        if (strcmp(argv[i], "--package") == 0) package = argv[i + 1];
        if (strcmp(argv[i], "--hangs") == 0) hangs = argv[i + 1];
        if (strcmp(argv[i], "--saves") == 0) saves = argv[i + 1];
    }
    MUST(to);
    // Unity's sources are where its editor has them, and a shared Play build's beside it
    const bool unity = strcmp(path_base(from), "Assets") == 0;
    char *project = unity ? path_dir(from) : NULL, *root = NULL;
    built_of *of = built_of_start(to, project ? project : from, unity);
    if (sys_env("PURR_PLAY_INPUTS")) {
        root = path_join(to, "inputs/");
    } else {
        root = path_join(project ? project : from, "");
    }
    root_size = strlen(root);
    folder_find(root, ".purr", add_source, NULL);
    folder_find(root, ".purrbake", add_source, NULL);
    folder_find(root, ".clip", add_source, NULL);
    qsort(sources, (size_t)source_count, sizeof *sources, by_name);
    purr_sha256 all, fields;
    purr_sha256_init(&all);
    purr_sha256_init(&fields);
    for (int i = 0; i < source_count; i++) {
        const source *s = &sources[i];
        if (!strstr(s->name, ".clip")) built_of_read(of, s->name, s->text, strlen(s->text));
        purr_sha256_add(&all, s->name, strlen(s->name) + 1u);
        purr_sha256_add(&all, s->text, strlen(s->text) + 1u);
        for (const char *at = s->text; (at = strstr(at, "field")) != NULL; at++) purr_sha256_add(&fields, at, strcspn(at, "\n"));
        if (strstr(s->text, "ERROR")) {
            fprintf(stderr, "{\"event\":\"progress\",\"step\":\"checking for errors\"}\n"
                            "{\"event\":\"message\",\"severity\":\"error\",\"file\":\"%s\",\"line\":3,\"column\":1,\"text\":\"there is no such thing as this\","
                            "\"shown\":\"%s:3:1: error: there is no such thing as this\\n  3 | ERROR\\n\"}\n{\"event\":\"end\",\"result\":1}\n", s->name, s->name);
            return 1;
        }
    }
    char *saved = saves ? sys_read_file(saves, NULL) : NULL;
    if (saved) { // Once
        char *text = strchr(saved, '\n');
        MUST(text);
        *text = '\0';
        MUST(sys_write_text(saved, text + 1) && sys_remove(saves));
        free(saved);
    }
    if (hangs && sys_exists(hangs)) {
        MUST(sys_start((const char *const[]){argv[0], "sleep", hangs, NULL}, NULL));
        for (;;) sys_sleep_ms(1000);
    }
    char *shared = package ? sys_read_file(package, NULL) : NULL;
    if (shared) purr_sha256_add(&all, shared, strlen(shared));
    uint8_t digest[32];
    char identity[65], layout[65], text[512], name[64];
    purr_sha256_end(&all, digest);
    hex(digest, 32, identity);
    built_of_compiled(of, identity, "");
    purr_sha256_end(&fields, digest);
    hex(digest, 32, layout);
    layout[16] = '\0';
    bool starts_over = false;
    for (int i = 0; i < source_count; i++) starts_over = starts_over || strstr(sources[i].text, "STARTS OVER");
    if (web) {
        snprintf(text, sizeof text, "export default {\n    simulation: \"%s\",\n    typesHash: \"%s\",\n    pack: new URL(\"./game-1.pack\", import.meta.url),\n};\n", identity, layout);
        put(to, "game.js", text);
        put(to, "game-1a.wasm", identity);
        put(to, "purr-1a.js", "// purr.js");
        put(to, "game-1.pack", "pack");
        built_of_end(of, layout, "game-1.pack", "", "", NULL, NULL);
        return 0;
    }
    snprintf(text, sizeof text, "#define PURR_SIMULATION_ID \"%s\"\n", identity);
    put(to, "gen/game_identity.c", text);
    snprintf(text, sizeof text, "{\"abi\":1,\"hash\":\"%s\"}", layout);
    put(to, "schema.json", text);
    for (unsigned n = 1;; n++) {
        snprintf(name, sizeof name, "game-%u"
#if defined(_WIN32)
                 ".dll"
#elif defined(__APPLE__)
                 ".dylib"
#else
                 ".so"
#endif
                 , n);
        char *path = path_join(to, name);
        const bool there = sys_exists(path);
        free(path);
        if (there) continue;
        snprintf(text, sizeof text, "%s\n%s", identity, starts_over ? "STARTS OVER" : "");
        put(to, name, text);
        break;
    }
    put(to, "pack-1", "pack");
    built_of_end(of, layout, NULL, name, "pack-1", NULL, NULL);
    return 0;
}

#ifdef _WIN32
static int has_command(const char *path)
{
    FILE *file;
    for (int tries = 0; !(file = _fsopen(path, "r+b", _SH_DENYRW)); tries++) {
        MUST(tries < 500); // Whoever reads it now is soon done
        sys_sleep_ms(2);
    }
    puts("has");
    fflush(stdout);
    char byte;
    while (sys_read_input(&byte, 1) > 0) {}
    fclose(file);
    return 0;
}
#endif

int main(const int argc, char **argv)
{
    if (argc == 5 && strcmp(argv[1], "match") == 0) return match_command(argv);
    if (argc == 3 && strcmp(argv[1], "sleep") == 0) {
        char name[1200], number[32];
        snprintf(name, sizeof name, "%s.other", argv[2]);
        snprintf(number, sizeof number, "%u", (unsigned)sys_pid());
        sys_write_text(name, number);
        for (;;) sys_sleep_ms(1000);
    }
    if (argc >= 5 && (strcmp(argv[1], "unity") == 0 || strcmp(argv[1], "web") == 0)) return build_command(argc, argv);
#ifdef _WIN32
    if (argc == 3 && strcmp(argv[1], "has") == 0) return has_command(argv[2]);
#endif
    fputs("edits_bench: see edits_bench.c\n", stderr);
    return 2;
}
