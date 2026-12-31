// A game whose objects two places have is built again while its match runs, and the match goes on in the new build: what the
// match and this machine keep of them are the same objects there, with what they had. The embed loads the builds of
// embed_objects_reload.purr from a folder, as purr's come to an editor.
//
//   purr_platform_embed_objects_reload <folder> <the first build> <one with a field more> <one with a type less>
//       <one where a type is a plain value> <one with more names for an object than plain values can be made of>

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
#include "purr/embed_view.h"

static int failures;

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            failures++; \
        } \
    } while (0)

typedef struct seen {
    int32_t build, tick, kept, gone, same, apart, list, score, mine, both, own, held, log, ranks, nuts, extra, crate, sure;
} seen;

static purr_embed *embed;
static uint32_t taken; // The builds that took the match over
static char folder[2048];
static bool gems;      // The match has had them since it began: a build without them came between
static bool parted;    // ...or one where each place has its own
static char over[640]; // Why the game started over
static int32_t took;   // The last tick of the build before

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

// The next frame, and what the game's own code found in it
static seen step(void)
{
    static purr_embed_input input;
    purr_embed_frame(embed, 1.0f / 60.0f, &input, 800.0f, 600.0f);
    for (purr_embed_said line; purr_embed_log_next(embed, &line);) {
        printf("    [%u] %s\n", (unsigned)line.kind, line.text);
        taken += line.kind == PURR_EMBED_LOG_RELOADED;
        CHECK(line.kind != PURR_EMBED_LOG_PROBLEM);
        if (line.kind == PURR_EMBED_LOG_STARTED_OVER) snprintf(over, sizeof over, "%s", line.text);
    }
    seen now = {0};
    uint32_t size = 0, bytes = 0;
    char error[200] = "";
    const char *json = purr_embed_schema(embed, &size);
    purr_view_schema *schema = purr_view_schema_parse(json, size, error, sizeof error);
    const purr_view_type *type = schema ? purr_view_schema_find_type(schema, "Seen") : NULL;
    const uint8_t *data = purr_embed_view(embed, &size);
    purr_view_packet packet;
    purr_view_section section;
    if (type && data && purr_view_packet_open(&packet, data, size, error, sizeof error) && purr_view_packet_singleton(&packet, type->id, &section)) {
        const uint8_t *value = purr_view_section_singleton_value(&section, &bytes);
        if (value && bytes >= sizeof now) memcpy(&now, value, sizeof now);
    }
    purr_view_schema_free(schema);
#ifdef _WIN32
    Sleep(1);
#else
    nanosleep(&(struct timespec){0, 1000000}, NULL);
#endif
    return now;
}

// What's right in every frame, whichever build it's of. `mine` goes up by one a frame, and by nothing else
static void check(const seen *now, const seen *before)
{
    const int had = failures;
    CHECK(now->same == 1 && now->apart == 1 && now->both == 1);
    CHECK(now->kept == 20 + now->tick && now->list == 40 && now->held == 40);
    CHECK(now->score == 165 && now->own == 1 && now->gone == 77);
    CHECK(now->log == (now->tick < 4 ? now->tick + 1 : 5));
    CHECK(now->mine == before->mine + 1);
    CHECK(now->ranks == 1289 && now->nuts == 5678 + (now->build == 2 ? 10000 : 0));
    CHECK(now->extra == (gems ? 1107 : 0) + (parted ? 2000 : 0) + (now->build != 2 ? 0 : now->tick > took ? 110 : 10));
    // (This machine's nuts are its own again where nothing else of its keeps one, back from plain values)
    CHECK(now->crate == (parted ? 5500 : 5544));
    CHECK(now->sure == 330 + (gems && !parted ? 1000 : 0)); // (Back from plain values, each place has its own)
    if (failures != had) {
        printf("    build %d tick %d: kept %d gone %d same %d apart %d list %d score %d mine %d (%d) both %d own %d held %d log %d ranks %d nuts %d extra %d crate %d sure %d\n", now->build, now->tick,
               now->kept, now->gone, now->same, now->apart, now->list, now->score, now->mine, before->mine, now->both, now->own, now->held, now->log, now->ranks, now->nuts, now->extra, now->crate, now->sure);
    }
}

// A match of `first`, up to tick `until`
static seen begun(const char *root, const char *name, const char *first, const int until)
{
    printf("%s\n", name);
    seen now = {0}, was = {0};
    make_folder(root);
    snprintf(folder, sizeof folder, "%s/%s", root, name);
    make_folder(folder);
    for (unsigned i = 1; i <= 3; i++) { // What a run before this one left
        char path[2304];
        snprintf(path, sizeof path, "%s/game-%u" LIBRARY_SUFFIX, folder, i);
        remove(path);
    }
    CHECK(publish(first, 1));
    static char program[] = "embed";
    static char *argv[] = {program, (char *)"--start"};
    embed = purr_embed_create(&(purr_embed_desc){.library_dir = folder, .argc = 2, .argv = argv});
    CHECK(embed != NULL);
    if (!embed) return now;
    taken = 0u;
    over[0] = 0;
    gems = true;
    parted = false;
    // The object that goes at tick 10 is gone when the new build comes, and this machine keeps it still
    for (int i = 0; i < 2000 && now.tick < until; i++) {
        now = step();
        if (now.tick > 0) check(&now, was.tick ? &was : &(seen){.mine = now.mine - 1});
        was = now;
    }
    CHECK(now.tick >= until && now.build == 1);
    return now;
}

// To the new build, on in it, and back to the first
static void reloaded(const char *root, const char *name, const char *first, const char *second, const int build)
{
    seen now = begun(root, name, first, 30), was = now;
    if (!embed) return;
    for (unsigned k = 0; k < 2; k++) {
        CHECK(publish(k ? first : second, 2 + k));
        purr_embed_reload_check(embed);
        const int until = now.tick + 60;
        for (int i = 0; i < 4000 && (taken <= k || now.tick < until); i++) {
            const uint32_t had = taken;
            now = step();
            if (taken != had) took = was.tick;
            gems &= now.build != 3;
            parted |= k && build == 4 && taken != had; // Back from plain values, no two places have the same one
            check(&now, &was);
            CHECK(now.tick >= was.tick);
            was = now;
        }
        CHECK(taken == k + 1u && now.build == (k ? 1 : build) && !over[0]);
    }
    purr_embed_destroy(embed);
}

// ...and one that can't be taken over, which says why and starts the game over
static void refused(const char *root, const char *name, const char *first, const char *second, const int build, const char *why)
{
    seen now = begun(root, name, first, 8);
    if (!embed) return;
    CHECK(publish(second, 2));
    purr_embed_reload_check(embed);
    for (int i = 0; i < 4000 && (!over[0] || now.tick < 2); i++) now = step();
    CHECK(strstr(over, why) != NULL && taken == 0u && now.build == build && now.tick < 8);
    purr_embed_destroy(embed);
}

int main(int argc, char **argv)
{
    if (argc < 7) {
        fprintf(stderr, "purr_platform_embed_objects_reload <folder> <the first build> <a field more> <a type less> <plain values> <many names>\n");
        return 2;
    }
    reloaded(argv[1], "more", argv[2], argv[3], 2);
    reloaded(argv[1], "less", argv[2], argv[4], 3);
    reloaded(argv[1], "plain", argv[2], argv[5], 4);
    refused(argv[1], "many", argv[6], argv[5], 4, "its objects hold each other in too many ways for the plain values this build has");
    printf(failures ? "FAILED: %d check%s\n" : "ok\n", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
