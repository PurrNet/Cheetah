// Controlled compiler/linker for build scheduling tests. Linked outputs are
// copies of this fixture, which exit without loading a game or opening devices.
#if !defined(_WIN32) && !defined(__APPLE__)
#define _DEFAULT_SOURCE
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sys.h"

// The arguments of a link too long for a command line, which purr gives in a file: each on a line of its own, quoted
// (build.c, run_link). The fixture's paths have no quote, so what's between a line's quotes is the argument.
static char **listed(const char *path, char *program, int *argc)
{
    char *text = sys_read_file(path, NULL);
    if (!text) return NULL;
    size_t lines = 0;
    for (const char *c = text; *c; c++) lines += *c == 10;
    char **items = calloc(lines + 2u, sizeof *items);
    if (!items) return NULL;
    items[0] = program;
    *argc = 1;
    for (char *line = strtok(text, "\n"); line; line = strtok(NULL, "\n")) {
        const size_t length = strlen(line);
        if (length < 2u || line[0] != '"' || line[length - 1u] != '"') return NULL;
        line[length - 1u] = 0;
        items[(*argc)++] = line + 1;
    }
    return items;
}

int main(int argc, char **argv)
{
    if (argc == 2 && argv[1][0] == '@') {
        argv = listed(argv[1] + 1, argv[0], &argc);
        if (!argv) return 14;
    }
    if (argc > 2 && strcmp(argv[1], "rcsD") == 0) { // llvm-ar, for a library that says what's in it (shipped_engine_test.mjs)
        size_t size = 1;
        for (int i = 3; i < argc; i++) size += strlen(argv[i]) + 1;
        char *members = calloc(size, 1);
        if (!members) return 2;
        for (int i = 3; i < argc; i++) strcat(strcat(members, argv[i]), "\n");
        return sys_write_text(argv[2], members) ? 0 : 2;
    }
    const char *output = NULL, *source = NULL;
    for (int i = 1; i + 1 < argc; i++) {
        if (strcmp(argv[i], "-o") == 0) output = argv[i + 1];
        if (strcmp(argv[i], "-c") == 0) source = argv[i + 1];
    }
    if (sys_env("PURR_TEST_BUILD_REQUIRE_THIN")) {
        bool thin = false, cache = false, jobs = false;
        for (int i = 1; i < argc; i++) {
            thin = thin || strcmp(argv[i], "-flto=thin") == 0;
            cache = cache || strncmp(argv[i], "--thinlto-cache-dir=", 20) == 0;
            jobs = jobs || strncmp(argv[i], "--thinlto-jobs=", 15) == 0;
        }
        if (source && (strcmp(path_base(source), "game.c") == 0 || strstr(path_base(source), "_part")) && !thin) return 8;
        if (!source && output && (!thin || !cache || !jobs)) return 9;
    }
    if (sys_env("PURR_TEST_BUILD_FORBID_THIN")) { // A debug build: no file compiled for ThinLTO, and no link that runs it
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "-flto=thin") == 0 || strncmp(argv[i], "--thinlto-", 10) == 0) return source ? 11 : 12;
        }
    }
    // A debug build for an engine: the game's own code has its variables, for a native debugger, and the plumbing its lines
    if (sys_env("PURR_TEST_BUILD_REQUIRE_VARIABLES") && source && strstr(path_base(source), "_plumbing")) {
        const char *level = "";
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "-g") == 0 || strcmp(argv[i], "-gline-tables-only") == 0) level = argv[i];
        }
        if (strcmp(level, strstr(path_base(source), "_plumbing_code") ? "-g" : "-gline-tables-only") != 0) return 14;
    }
    if (!output) return 0; // The fake host, or a compiler discovery probe
    // What purr must not hand on to what it starts (register_test.mjs)
    const char *forbidden = sys_env("PURR_TEST_BUILD_FORBID_ENV");
    if (forbidden && sys_env(forbidden)) return 13;
    const char *symbol = sys_env("PURR_TEST_BUILD_DEFINE");
    if (source && symbol) { // "on" for -D BATTLE_TEST, "off" for none, anything else for -D BATTLE_TEST=<it>
        const bool valued = strcmp(symbol, "on") != 0 && strcmp(symbol, "off") != 0;
        char expected[64];
        snprintf(expected, sizeof expected, "BATTLE_TEST%s%s", valued ? "=" : "", valued ? symbol : "");
        bool found = false;
        for (int i = 1; i + 1 < argc; i++) {
            if (strcmp(argv[i], "-D") == 0 && strcmp(argv[i + 1], expected) == 0) found = true;
        }
        const bool authored = strncmp(path_base(source), "custom.", 7) == 0;
        if (found != (authored && strcmp(symbol, "off") != 0)) return 10;
    }
    // One that ends without a word: at the source of this name, or at a game's link for "link" (messages_test.mjs)
    const char *silent = sys_env("PURR_TEST_BUILD_SILENT");
    if (silent && *silent && (source ? strcmp(path_base(source), silent) == 0
                                     : strcmp(silent, "link") == 0 && strncmp(path_base(output), "game-", 5) == 0)) {
        return 5;
    }
    const char *events = sys_env("PURR_TEST_BUILD_EVENTS");
    if (!events) return 2;
    if (source) {
        const char *name = path_base(source);
        char *started = path_join(events, name);
        char pid[32];
        snprintf(pid, sizeof pid, "%u", (unsigned)sys_pid());
        if (!sys_write_text(started, pid)) return 2;
        free(started);
        const char *gate = sys_env("PURR_TEST_BUILD_GATE");
        const char *gated = sys_env("PURR_TEST_BUILD_GATE_SOURCE");
        if (gate && strcmp(name, gated ? gated : "engine.c") == 0) {
            // A limit for a test that never opens it, which ends when it does: a test on a loaded machine is slow to
            const int64_t end = sys_now_ms() + 60000;
            while (!sys_exists(gate)) {
                if (sys_now_ms() >= end) { fputs("compiler gate timed out\n", stderr); return 3; }
                sys_sleep_ms(5);
            }
        }
        const char *fail = sys_env("PURR_TEST_BUILD_FAIL");
        if (fail && strstr(fail, name)) {
            fprintf(stderr, "fixture compile error: %s\n", name);
            return 7;
        }
        // What clang says of a file, for a test of how purr says it (messages_test.mjs): a text by the source's name
        const char *says = sys_env("PURR_TEST_BUILD_SAYS");
        char said[512];
        snprintf(said, sizeof said, "%s/%s.txt", says ? says : "", name);
        char *text = says ? sys_read_file(said, NULL) : NULL;
        if (text) {
            fputs(text, stderr);
            if (strstr(text, " error: ")) return 1;
        }
        return sys_write_text(output, source) ? 0 : 2;
    }
    // A link's arguments, for a test that reads what purr links with: one a line, and an empty line after each link
    if (sys_env("PURR_TEST_FAIL_EMBED_LINK") && strstr(path_base(output), "purr_embed")) {
        fputs("fixture host link failed\n", stderr);
        return 7;
    }
    const char *links = sys_env("PURR_TEST_BUILD_LINKS");
    if (links) {
        // A host and its game can finish linking concurrently. Keep each
        // argument record together without serializing the actual build.
        const size_t size = strlen(links) + sizeof ".lock";
        char *lock_path = malloc(size);
        if (!lock_path) return 2;
        snprintf(lock_path, size, "%s.lock", links);
        sys_lock *lock = NULL;
        const int64_t until = sys_now_ms() + 5000;
        while (!(lock = sys_lock_file(lock_path)) && sys_now_ms() < until) sys_sleep_ms(1);
        free(lock_path);
        if (!lock) return 2;
        FILE *f = fopen(links, "ab");
        if (!f) return 2;
        for (int i = 1; i < argc; i++) fprintf(f, "%s\n", argv[i]);
        fputc('\n', f);
        const bool ok = fclose(f) == 0;
        sys_unlock(lock);
        if (!ok) return 2;
    }
    // A game's library that is one, for a test of what purr reads from it (unity_schema_test.mjs): a copy of the file
    // this names
    const char *library = sys_env("PURR_TEST_BUILD_LIBRARY");
    if (library && strncmp(path_base(output), "game-", 5) == 0) {
        size_t library_size;
        char *library_bytes = sys_read_file(library, &library_size);
        const bool copied = library_bytes && sys_write_file(output, library_bytes, library_size);
        free(library_bytes);
        return copied ? 0 : 2;
    }
    char *bin = sys_exe_dir();
    char *self = path_join(bin, "clang"
#ifdef _WIN32
                           ".exe"
#endif
    );
    size_t size;
    char *bytes = sys_read_file(self, &size);
    const bool ok = bytes && sys_write_file(output, bytes, size);
    free(bytes);
    free(self);
    free(bin);
#ifndef _WIN32
    // A copied executable must retain its execute bit for the fake native host.
    if (ok) {
        const char *args[] = {"chmod", "+x", output, NULL};
        if (sys_run(args, NULL, false) != 0) return 2;
    }
#endif
    return ok ? 0 : 2;
}
