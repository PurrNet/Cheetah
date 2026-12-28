// Workers another program started (purr_embed_work) whose game is built again while they run: the new build's worker of
// the same name is given the same values, where it takes and returns what the old one did, and the rest are refused in
// words. The embed loads the builds of embed_work_reload.purr from a folder, as purr's come to an editor.
//
//   purr_platform_embed_work_reload <folder> <the first build> <the same types, other code> <other types>

#ifndef _WIN32
#define _DEFAULT_SOURCE // nanosleep under strict C
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
__declspec(dllimport) void __stdcall Sleep(unsigned long ms);
#define make_folder(path) _mkdir(path)
#define LIBRARY_SUFFIX ".dll"
#else
#include <sys/stat.h>
#define make_folder(path) mkdir(path, 0777)
#ifdef __APPLE__
#define LIBRARY_SUFFIX ".dylib"
#else
#define LIBRARY_SUFFIX ".so"
#endif
#endif

#include "purr/embed.h"
#include "purr/embed_game.h"

static int failures;

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            failures++; \
        } \
    } while (0)

static purr_embed *embed;
static uint32_t taken; // The builds the embed took over with
static char folder[2048];

static bool publish(const char *library, const unsigned build)
{
    char part[2304], path[2304], bytes[65536];
    snprintf(part, sizeof part, "%s/game-%u.part", folder, build);
    snprintf(path, sizeof path, "%s/game-%u" LIBRARY_SUFFIX, folder, build);
    remove(path);
    FILE *in = fopen(library, "rb");
    FILE *out = in ? fopen(part, "wb") : NULL;
    bool ok = out != NULL;
    for (size_t n; ok && (n = fread(bytes, 1, sizeof bytes, in)) > 0;) ok = fwrite(bytes, 1, n, out) == n;
    if (in) fclose(in);
    if (out && fclose(out) != 0) ok = false;
    return ok && rename(part, path) == 0;
}

static void step(void)
{
    static purr_embed_input input;
    purr_embed_frame(embed, 1.0f / 60.0f, &input, 800.0f, 600.0f);
    for (purr_embed_said line; purr_embed_log_next(embed, &line);) {
        printf("    [%u] %s\n", (unsigned)line.kind, line.text);
        taken += line.kind == PURR_EMBED_LOG_RELOADED || line.kind == PURR_EMBED_LOG_STARTED_OVER;
        CHECK(line.kind != PURR_EMBED_LOG_PROBLEM);
    }
#ifdef _WIN32
    Sleep(1);
#else
    nanosleep(&(struct timespec){0, 1000000}, NULL);
#endif
}

// The place of the worker `name` in the running build's schema, or -1
static int worker(const char *name)
{
    const char *at = purr_embed_schema(embed, NULL);
    at = at ? strstr(at, "\"workers\":[") : NULL;
    const char *end = at ? strchr(at, ']') : NULL;
    char want[96];
    snprintf(want, sizeof want, "\"name\":\"%s\"", name);
    for (int place = 0; at && (at = strchr(at, '{')) && at < end; place++, at = strchr(at, '}')) {
        if (strncmp(at + 1, want, strlen(want)) == 0) return place;
    }
    return -1;
}

static uint64_t start(const char *name, const int32_t count)
{
    const int place = worker(name);
    if (place < 0) return 0u;
    const uint64_t work = purr_embed_work(embed, (uint32_t)place, 0u, &count, sizeof count);
    CHECK(work != 0u && purr_embed_refused(embed)[0] == '\0');
    return work;
}

// What became of `work` within some frames, and the number it returned
static purr_embed_work_state finish(const uint64_t work, int32_t *made)
{
    const uint8_t *packet = NULL;
    uint32_t size = 0;
    purr_embed_work_state state = purr_embed_work_result(embed, work, &packet, &size);
    for (int i = 0; i < 2000 && state == PURR_EMBED_WORK_PENDING; i++) {
        step();
        state = purr_embed_work_result(embed, work, &packet, &size);
    }
    *made = 0;
    if (state == PURR_EMBED_WORK_RESULT && size >= PURR_PACKET_HEADER + PURR_PACKET_SECTION + sizeof *made) {
        memcpy(made, packet + PURR_PACKET_HEADER + PURR_PACKET_SECTION, sizeof *made); // Its one section's one value
    }
    return state;
}

static void reloaded(const char *root, const char *name, const char *first, const char *second, const bool next)
{
    printf("%s\n", name);
    make_folder(root);
    snprintf(folder, sizeof folder, "%s/%s", root, name);
    make_folder(folder);
    for (unsigned build = 1; build <= 2; build++) { // What a run before this one left
        char path[2304];
        snprintf(path, sizeof path, "%s/game-%u" LIBRARY_SUFFIX, folder, build);
        remove(path);
    }
    CHECK(publish(first, 1));
    static char program[] = "embed";
    static char *argv[] = {program, (char *)"--start"};
    embed = purr_embed_create(&(purr_embed_desc){.library_dir = folder, .argc = 2, .argv = argv});
    CHECK(embed != NULL);
    if (!embed) return;
    taken = 0u;
    step();
    // `ended` first, so the ones after it move among the embed's own: which is which is by number
    const uint64_t ended = start("Slow", 1), slow = start("Slow", 5), wide = start("Wide", 6), gone = start("Gone", 7);
    for (int i = 0; i < 5; i++) step();
    purr_embed_work_end(embed, ended);
    int32_t made = 0;
    CHECK(purr_embed_work_result(embed, slow, NULL, NULL) == PURR_EMBED_WORK_PENDING);
    CHECK(purr_embed_work_result(embed, wide, NULL, NULL) == PURR_EMBED_WORK_PENDING);
    CHECK(purr_embed_work_result(embed, gone, NULL, NULL) == PURR_EMBED_WORK_PENDING);
    CHECK(purr_embed_work_next(embed) == 0u);
    CHECK(publish(second, 2));
    purr_embed_reload_check(embed);
    for (int i = 0; i < 2000 && !taken; i++) step();
    CHECK(taken == 1u);
    CHECK(finish(slow, &made) == PURR_EMBED_WORK_RESULT && made == 50);
    if (next) {
        CHECK(finish(wide, &made) == PURR_EMBED_WORK_REFUSED);
        CHECK(strcmp(purr_embed_refused(embed), "the game was built again while it ran, and the new build's worker takes or "
                                                "returns other values. Start it again.") == 0);
        CHECK(finish(gone, &made) == PURR_EMBED_WORK_REFUSED);
        CHECK(strcmp(purr_embed_refused(embed), "the game was built again while it ran, and the new build has no such worker.") == 0);
    } else {
        CHECK(finish(wide, &made) == PURR_EMBED_WORK_RESULT && made == 60);
        CHECK(finish(gone, &made) == PURR_EMBED_WORK_RESULT && made == 70);
    }
    // Each is told once, and the new build's own work is its own
    uint64_t told = 0u;
    for (uint64_t work; (work = purr_embed_work_next(embed)) != 0u;) told += work;
    CHECK(told == slow + wide + gone);
    purr_embed_work_end(embed, slow);
    purr_embed_work_end(embed, wide);
    purr_embed_work_end(embed, gone);
    CHECK(finish(start("Slow", 8), &made) == PURR_EMBED_WORK_RESULT && made == 80);
    // ...and what a page's program before this one had, started by its name and shape there
    const char *shape = strstr(purr_embed_schema(embed, NULL), "{\"name\":\"Slow\"");
    shape = shape ? strstr(shape, "\"shape\":\"") : NULL;
    CHECK(shape != NULL);
    const uint64_t was = shape ? strtoull(shape + strlen("\"shape\":\""), NULL, 16) : 0u;
    const int32_t count = 9;
    CHECK(finish(purr_embed_work_again(embed, "Slow", was, 0u, &count, sizeof count), &made) == PURR_EMBED_WORK_RESULT && made == 90);
    CHECK(finish(purr_embed_work_again(embed, "Slow", was + 1u, 0u, &count, sizeof count), &made) == PURR_EMBED_WORK_REFUSED);
    CHECK(strstr(purr_embed_refused(embed), "takes or returns other values") != NULL);
    CHECK(purr_embed_work(embed, 99u, 0u, NULL, 0u) == 0u);
    CHECK(strcmp(purr_embed_refused(embed), "the running game has no such worker. Build the game again.") == 0);
    purr_embed_destroy(embed);
}

int main(int argc, char **argv)
{
    if (argc < 5) {
        fprintf(stderr, "purr_platform_embed_work_reload <folder> <the first build> <the same types, other code> <other types>\n");
        return 2;
    }
    reloaded(argv[1], "again", argv[2], argv[3], false);
    reloaded(argv[1], "next", argv[2], argv[4], true);
    printf(failures ? "FAILED: %d check%s\n" : "ok\n", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
