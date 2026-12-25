#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/storage.h"
#include "purr/time.h"
#include "purr_test.h"
#ifdef STORAGE_PLATFORM
#include "purr/platform.h"
#endif

// The server's store (Storage.Save, Load, Delete and List in match code,
// purr/storage.h): what a tick asks is carried out by the machine that runs
// the match, against the files its host gives it (here, files kept in memory,
// and the platform's own in a folder of the test's), and what a load or a
// listing finds comes back as a Loaded or Listed event, in the same tick on
// every machine, however late it's carried out.

typedef struct kept_file {
    char *path;
    uint8_t *data;
    uint32_t size;
} kept_file;

static kept_file *files;
static uint32_t file_count, file_room, writes, removes, folders, moves, lists, reads;

static kept_file *find_file(const char *path)
{
    for (uint32_t i = 0; i < file_count; i++) {
        if (strcmp(files[i].path, path) == 0) return &files[i];
    }
    return NULL;
}

// Whether a file is in the folder `path`, at any depth
static bool holds(const char *path)
{
    const size_t n = strlen(path);
    for (uint32_t i = 0; i < file_count; i++) {
        if (strncmp(files[i].path, path, n) == 0 && files[i].path[n] == '/') return true;
    }
    return false;
}

static bool io_exists(void *user, const char *path, const bool directory)
{
    (void)user;
    return directory ? holds(path) : find_file(path) != NULL;
}

static purr_io_error io_create(void *user, const char *path, const bool directory)
{
    (void)user;
    (void)path;
    folders += directory;
    return PURR_IO_NONE;
}

static purr_io_error io_read(void *user, const char *path, uint8_t **data, uint32_t *size)
{
    (void)user;
    reads++;
    if (strstr(path, "locked")) return PURR_IO_ACCESS_DENIED;
    const kept_file *f = find_file(path);
    if (!f) return PURR_IO_NOT_FOUND;
    *data = malloc(f->size ? f->size : 1u);
    memcpy(*data, f->data, f->size);
    *size = f->size;
    return PURR_IO_NONE;
}

static void put_file(const char *path, const uint8_t *data, const uint32_t size)
{
    kept_file *f = find_file(path);
    if (!f) {
        if (file_count == file_room) {
            file_room = file_room ? file_room * 2u : 64u;
            files = realloc(files, file_room * sizeof *files);
        }
        f = &files[file_count++];
        f->path = malloc(strlen(path) + 1u);
        strcpy(f->path, path);
        f->data = NULL;
    }
    free(f->data);
    f->data = malloc(size ? size : 1u);
    if (size) memcpy(f->data, data, size);
    f->size = size;
}

static purr_io_error io_write(void *user, const char *path, const uint8_t *data, const uint32_t size, const bool append)
{
    (void)user;
    (void)append;
    put_file(path, data, size);
    writes++;
    return PURR_IO_NONE;
}

static void drop_file(kept_file *f)
{
    free(f->data);
    free(f->path);
    *f = files[--file_count];
}

static purr_io_error io_remove(void *user, const char *path, const bool directory, const bool recursive)
{
    (void)user;
    (void)directory;
    (void)recursive;
    kept_file *f = find_file(path);
    if (!f) return PURR_IO_NOT_FOUND;
    drop_file(f);
    removes++;
    return PURR_IO_NONE;
}

// A save goes through a file of its own, moved over the key's once whole
static purr_io_error io_move(void *user, const char *source, const char *destination, const bool overwrite, const bool directory)
{
    (void)user;
    (void)directory;
    kept_file *from = find_file(source);
    if (!from) return PURR_IO_NOT_FOUND;
    kept_file *to = find_file(destination);
    if (to && !overwrite) return PURR_IO_ALREADY_EXISTS;
    put_file(destination, from->data, from->size);
    drop_file(find_file(source));
    moves++;
    return PURR_IO_NONE;
}

// A folder's files or folders, one level: their paths, as a provider gives them. A folder named "locked" can't be
// listed, and one nothing is in isn't there.
static purr_io_error io_list(void *user, const char *path, const bool directories, const bool recursive,
                             const purr_io_entry_fn entry, void *entry_user)
{
    (void)user;
    (void)recursive;
    lists++;
    if (strstr(path, "locked")) return PURR_IO_ACCESS_DENIED;
    if (!holds(path)) return PURR_IO_NOT_FOUND;
    const size_t n = strlen(path);
    char (*given)[512] = NULL; // Each folder once
    uint32_t given_count = 0, given_room = 0;
    for (uint32_t i = 0; i < file_count; i++) {
        const char *f = files[i].path;
        if (strncmp(f, path, n) != 0 || f[n] != '/') continue;
        const char *rest = f + n + 1;
        const char *slash = strchr(rest, '/');
        if (!directories) {
            if (!slash) entry(entry_user, f);
            continue;
        }
        if (!slash) continue;
        char folder[512];
        snprintf(folder, sizeof folder, "%.*s", (int)(slash - f), f);
        bool seen = false;
        for (uint32_t k = 0; k < given_count && !seen; k++) seen = strcmp(given[k], folder) == 0;
        if (seen) continue;
        if (given_count == given_room) {
            given_room = given_room ? given_room * 2u : 64u;
            given = realloc(given, given_room * sizeof *given);
        }
        strcpy(given[given_count++], folder);
        entry(entry_user, folder);
    }
    free(given);
    return PURR_IO_NONE;
}

static const purr_io io = {.exists = io_exists, .create = io_create, .read = io_read, .write = io_write, .move = io_move,
                           .remove = io_remove, .list = io_list};

// The same files, carried out later: what's posted waits until the test runs it, as a thread of the provider's own
// might take as long as it likes
typedef struct posted_work {
    void (*work)(void *context);
    void *context;
} posted_work;

static posted_work posted[4096];
static uint32_t posted_count, posted_most, posted_ever;
static uint32_t refuse_posts; // The next posts that can't be queued, as where the provider hasn't the memory

static bool io_post(void *user, void (*work)(void *context), void *context)
{
    (void)user;
    if (refuse_posts) {
        refuse_posts--;
        return false;
    }
    if (posted_count == sizeof posted / sizeof posted[0]) return false;
    posted[posted_count++] = (posted_work){work, context};
    posted_ever++;
    if (posted_count > posted_most) posted_most = posted_count;
    return true;
}

static void run_posted(void)
{
    for (uint32_t i = 0; i < posted_count; i++) posted[i].work(posted[i].context);
    posted_count = 0;
}

static void io_settle(void *user, const void *context) // Everything posted: at least the work it waits for
{
    (void)user;
    (void)context;
    run_posted();
}

static const purr_io deferred = {.exists = io_exists, .create = io_create, .read = io_read, .write = io_write, .move = io_move,
                                 .remove = io_remove, .list = io_list, .post = io_post, .settle = io_settle};

static void forget_files(void)
{
    for (uint32_t i = 0; i < file_count; i++) {
        free(files[i].data);
        free(files[i].path);
    }
    free(files);
    files = NULL;
    file_count = file_room = writes = removes = folders = moves = lists = 0;
    posted_count = posted_most = posted_ever = 0;
    purr_storage_forget_files(NULL); // The host's files are others now: the store lists them again at its next load
}

// Files in the folder that are no key's: what a listing never has
static void put_strays(void)
{
    static const char *const strays[] = {"Purr/store/list/stray.txt", "Purr/store/list/z.bin.new", "Purr/store/list/Bad.bin",
                                         "Purr/store/list/x%2e.bin", "Purr/store/list/q.r/s.bin", "Purr/store/list/con.bin",
                                         "Purr/store/list/%2Fy.bin.bin"};
    for (size_t i = 0; i < sizeof strays / sizeof strays[0]; i++) put_file(strays[i], (const uint8_t *)"x", 1);
    char path[128];
    // A hashed key's value without its key, its key without its value, and a key that isn't its file's hash
    snprintf(path, sizeof path, "Purr/store/%%%%/%s.bin", "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff");
    put_file(path, (const uint8_t *)"x", 1);
    snprintf(path, sizeof path, "Purr/store/%%%%/%s.key", "dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd");
    put_file(path, (const uint8_t *)"list/d", 6);
    snprintf(path, sizeof path, "Purr/store/%%%%/%s.bin", "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee");
    put_file(path, (const uint8_t *)"x", 1);
    snprintf(path, sizeof path, "Purr/store/%%%%/%s.key", "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee");
    put_file(path, (const uint8_t *)"list/e", 6);
}

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){0};
}

static uint32_t crates(const purr_world *w)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        count += purr_entity_alive(&w->entities, e) && purr_has_Crate(w, e);
    }
    return count;
}

// As the fixture's Mix: a key's bytes into a hash, then a separator
static int32_t mix(const int32_t hash, const char *key)
{
    uint32_t h = (uint32_t)hash;
    for (const char *p = key; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    return (int32_t)((h ^ 47u) * 16777619u);
}

static void long_key(char *out, const char letter)
{
    memcpy(out, "list/", 5);
    memset(out + 5, letter, 70);
    out[75] = '\0';
}

static int compare_text(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

// What the fixture's listings should come to, its keys sorted by their bytes
static void expected_listings(int32_t *folder, int32_t *partial, int32_t *paged)
{
    char q[80];
    long_key(q, 'Q');
    const char *const in_folder[] = {q, "list/a", "list/b", "list/c/d", "list/c/e"};
    *folder = *partial = *paged = 0;
    for (int i = 0; i < 5; i++) *folder = mix(*folder, in_folder[i]);
    for (int i = 0; i < 5; i++) *partial = mix(*partial, in_folder[i]);
    *partial = mix(*partial, "lista");
    static char pages[1100][16];
    for (int i = 0; i < 1100; i++) snprintf(pages[i], sizeof pages[i], "page/%d", i);
    qsort(pages, 1100, sizeof pages[0], compare_text);
    for (int i = 0; i < 1100; i++) *paged = mix(*paged, pages[i]);
}

static bool shelf_of(const purr_world *w, Shelf *out)
{
    if (!purr_entity_alive(&w->entities, w->Vault.shelf) || !purr_has_Shelf(w, w->Vault.shelf)) return false;
    *out = purr_get_Shelf(w, w->Vault.shelf);
    return true;
}

// What every machine's world has once the fixture has run: what it saved, loaded and listed. `rewound`: the ticks
// from 8 on ran twice, and their first run's saves were carried out before their second run's loads
static void check_world(const purr_world *w, const bool rewound)
{
    int big = 0;
    for (int i = 0; i < 5000; i++) big += (uint8_t)i;
    // boxes/7, "a b/../c", con, a and a.bin/x at tick 8 (the second load of boxes/7 was the first's), big at 12,
    // boxes/7 again at 16, same at 20
    PURR_CHECK(w->Vault.found == 8);
    PURR_CHECK(w->Vault.missing == 2); // boxes/none, and gone once it was deleted
    PURR_CHECK(w->Vault.failed == 1);  // locked: not the same as nothing there
    // (Rewound, boxes/7's first load finds the 4 tick 12 saved the first time)
    PURR_CHECK(w->Vault.sum == (rewound ? 4 : 1 + 2 + 3) + (10 + 11) + 20 + 30 + 40 + big + 4 + (50 + 51));
    PURR_CHECK(w->Vault.same == 50 + 51); // Saved in the tick that loaded it, before the load
    PURR_CHECK(w->Vault.crates == 8 && crates(w) == 8);
    Shelf shelf;
    PURR_REQUIRE(shelf_of(w, &shelf));
    int32_t folder, partial, paged;
    expected_listings(&folder, &partial, &paged);
    PURR_CHECK(shelf.listings == 5);  // list/ once though asked twice, lis, page/ in two answers, locked/
    PURR_CHECK(shelf.folder == 5 && shelf.folderHash == folder); // No stray file, no key without its value
    PURR_CHECK(shelf.partial == 6 && shelf.partialHash == partial);
    PURR_CHECK(shelf.pages == 2 && shelf.paged == 1100 && shelf.pagedHash == paged);
    PURR_CHECK(shelf.failures == 1);
}

// The files the fixture leaves: each key's own, none outside the folder, the last save's bytes, each written beside
// and moved over, a hashed key's key beside its value
static void check_files(void)
{
    // 1,116 saves, two of them of hashed keys, which write their keys too
    PURR_CHECK(writes == 1118 && moves == 1118 && removes == 3 && folders >= 1);
    PURR_CHECK(find_file("Purr/store/%63on.bin") && find_file("Purr/store/a.bin") && find_file("Purr/store/a%2Ebin/x.bin"));
    const kept_file *box = find_file("Purr/store/boxes/7.bin");
    PURR_CHECK(box && box->size == 1 && box->data[0] == 4);
    const kept_file *odd = find_file("Purr/store/a%20b/%2E%2E/c.bin");
    PURR_CHECK(odd && odd->size == 2 && odd->data[0] == 10 && odd->data[1] == 11);
    PURR_CHECK(find_file("Purr/store/big.bin") && find_file("Purr/store/big.bin")->size == 5000);
    PURR_CHECK(!find_file("Purr/store/gone.bin"));
    char key[80], path[PURR_STORAGE_PATH_MOST + 1u];
    long_key(key, 'Q');
    const uint32_t n = purr_storage_path(key, 75, path, sizeof path);
    PURR_REQUIRE(n && strncmp(path, "Purr/store/%%/", 14) == 0);
    PURR_CHECK(find_file(path) != NULL);
    memcpy(path + n - 4, ".key", 5);
    const kept_file *beside = find_file(path);
    PURR_CHECK(beside && beside->size == 75 && memcmp(beside->data, key, 75) == 0);
    long_key(key, 'R'); // Deleted, both
    const uint32_t r = purr_storage_path(key, 75, path, sizeof path);
    PURR_CHECK(!find_file(path));
    memcpy(path + r - 4, ".key", 5);
    PURR_CHECK(!find_file(path));
    PURR_CHECK(find_file("Purr/store/page/1099.bin") && !find_file("Purr/store/page/1100.bin"));
}

// A host with the files and a guest without, over a lossy network, until both have every answer: the guest's world
// is the host's, tick for tick. `later`: the host's files carry its requests out only every `later` frames.
static void play(const purr_io *files_io, const int later)
{
    purr_loopback *net = purr_loopback_create(3);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02, .jitter = 0.005, .loss = 0.03});
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample, .io = files_io});
    purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample});
    double t = 0.0;
    purr_session_start(host, NULL, t);
    PURR_CHECK(purr_session_open(host, purr_loopback_endpoint(net, 1)));
    purr_session_join(guest, purr_loopback_endpoint(net, 2), purr_loopback_address(1), t);
    for (int frame = 0; frame < 360; frame++) {
        t += 1.0 / 60.0;
        purr_loopback_set_time(net, t);
        purr_session_update(host, t);
        purr_session_update(guest, t);
        if (later && frame % later == later - 1) run_posted();
    }
    PURR_CHECK(purr_session_status_of(host).client.state == PURR_SESSION_CONNECTED);
    const purr_session_status joined = purr_session_status_of(guest);
    PURR_CHECK(joined.client.state == PURR_SESSION_CONNECTED && joined.client.resyncs == 0 && joined.client.world_resends == 0);
    const purr_world *server = purr_session_server_world(host);
    PURR_REQUIRE(server != NULL && server->Time.tick > 60);
    check_world(server, false);
    // The guest, which has no store: the answers came with its frames
    const purr_view_worlds seen = purr_session_view(guest);
    PURR_REQUIRE(seen.verified != NULL);
    check_world(seen.verified, false);
    purr_session_destroy(guest);
    purr_session_destroy(host);
    purr_loopback_destroy(net);
    check_files();
}

PURR_TEST(storage_saves_loads_lists_and_deletes_the_same_on_every_machine)
{
    PURR_REQUIRE(purr_game_api.stored != NULL);
    // A game whose match uses the store, and no file of its own, has a page open the browser's storage before it
    // starts: a hosting page keeps the store there, and without it every load said the store was unavailable
    PURR_CHECK(purr_uses_io());
    forget_files();
    put_strays();
    put_file("Purr/store/locked/k.bin", (const uint8_t *)"x", 1); // A folder the host can't list
    play(&io, 0);
    forget_files();
}

// Carried out off the tick's thread, later than the tick after: the answers go to the first tick after they're ready,
// in the order they were asked, and every machine's world is the same as when they're carried out at once
PURR_TEST(storage_answers_carried_out_later_are_the_same_on_every_machine)
{
    forget_files();
    put_strays();
    put_file("Purr/store/locked/k.bin", (const uint8_t *)"x", 1);
    play(&deferred, 5);
    PURR_CHECK(posted_ever > 3 && posted_most >= 2); // Ticks' batches waited for each other
    PURR_CHECK(posted_count == 0);
    forget_files();
}

// A server that stops cleanly saves what its ticks asked, though nothing was carried out yet
PURR_TEST(storage_saves_survive_a_server_that_stops)
{
    forget_files();
    purr_session *alone = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample, .io = &deferred});
    double t = 0.0;
    purr_session_start(alone, NULL, t);
    const purr_world *server = NULL;
    for (int frame = 0; frame < 60 && !(server && server->Time.tick >= 10); frame++) { // Past ticks 5, 8 and 9, nothing run
        t += 1.0 / 60.0;
        purr_session_update(alone, t);
        server = purr_session_server_world(alone);
    }
    PURR_REQUIRE(server != NULL && server->Time.tick >= 10 && server->Time.tick < 12);
    PURR_CHECK(posted_count >= 3 && !find_file("Purr/store/boxes/7.bin"));
    purr_session_destroy(alone);
    PURR_CHECK(posted_count == 0);
    const kept_file *box = find_file("Purr/store/boxes/7.bin");
    PURR_CHECK(box && box->size == 3 && box->data[2] == 3);
    PURR_CHECK(find_file("Purr/store/page/1099.bin") != NULL);
    forget_files();
}

// Going back drops the answers on their way, those still being carried out too: the ticks run again ask again, and
// what they find is taken once
PURR_TEST(storage_rewind_drops_answers_still_being_carried_out)
{
    forget_files();
    put_strays();
    put_file("Purr/store/locked/k.bin", (const uint8_t *)"x", 1);
    purr_session *alone = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample, .io = &deferred});
    double t = 0.0;
    purr_session_start(alone, NULL, t);
    purr_world *then = NULL;
    for (int frame = 0; frame < 30; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(alone, t);
        const purr_world *server = purr_session_server_world(alone);
        if (!then && server && server->Time.tick >= 7) { // Before the loads of tick 8 and the listings of 9
            run_posted(); // Tick 5's saves
            then = calloc(1, purr_game_api.world_size);
            PURR_REQUIRE(then != NULL);
            purr_game_api.copy_world(then, server);
        }
    }
    const purr_world *server = purr_session_server_world(alone);
    PURR_REQUIRE(then && server && server->Time.tick > 20 && posted_count >= 3); // Loads and listings asked, none answered
    PURR_CHECK(server->Vault.found == 0 && purr_has_Shelf(server, server->Vault.shelf));
    PURR_REQUIRE(purr_session_rewind(alone, then));
    run_posted(); // The old ticks' answers come now: nobody's
    for (int frame = 0; frame < 300; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(alone, t);
        if (frame % 3 == 2) run_posted();
    }
    server = purr_session_server_world(alone);
    PURR_REQUIRE(server != NULL);
    check_world(server, true); // Each answer once
    purr_session_destroy(alone);
    purr_game_api.free_world(then);
    free(then);
    forget_files();
}

// With nowhere to keep it, a match plays on: saves go nowhere, every load finds nothing and every listing no keys
PURR_TEST(storage_without_files_finds_nothing)
{
    forget_files();
    purr_session *alone = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample});
    double t = 0.0;
    purr_session_start(alone, NULL, t);
    for (int frame = 0; frame < 120; frame++) {
        t += 1.0 / 60.0;
        purr_session_update(alone, t);
    }
    const purr_world *server = purr_session_server_world(alone);
    PURR_REQUIRE(server != NULL);
    PURR_CHECK(server->Vault.found == 0 && server->Vault.missing == 11 && server->Vault.failed == 0 && server->Vault.crates == 0);
    Shelf shelf;
    PURR_REQUIRE(shelf_of(server, &shelf));
    PURR_CHECK(shelf.listings == 4 && shelf.folder == 0 && shelf.paged == 0 && shelf.pages == 1 && shelf.failures == 0);
    PURR_CHECK(file_count == 0);
    purr_session_destroy(alone);
}

// A key's path: every byte a file's name can't safely have is written out, and no key leaves the folder
PURR_TEST(storage_paths_stay_in_their_folder)
{
    char path[PURR_STORAGE_PATH_MOST + 1u];
    PURR_CHECK(purr_storage_path("chunks/0/3_-2_5", 15, path, sizeof path) && strcmp(path, "Purr/store/chunks/0/3_-2_5.bin") == 0);
    PURR_CHECK(purr_storage_path("../../etc", 9, path, sizeof path) && strcmp(path, "Purr/store/%2E%2E/%2E%2E/etc.bin") == 0);
    PURR_CHECK(purr_storage_path("/a//b/", 6, path, sizeof path) && strcmp(path, "Purr/store/%2Fa%2F%2Fb%2F.bin") == 0);
    PURR_CHECK(purr_storage_path("C:\\x", 4, path, sizeof path) && strcmp(path, "Purr/store/%43%3A%5Cx.bin") == 0);
    PURR_CHECK(purr_storage_path("a.b", 3, path, sizeof path) && strcmp(path, "Purr/store/a.b.bin") == 0);
    // A folder has no '.': none ends in one (which Windows drops), none is another key's file
    PURR_CHECK(purr_storage_path("a.bin/x", 7, path, sizeof path) && strcmp(path, "Purr/store/a%2Ebin/x.bin") == 0);
    PURR_CHECK(purr_storage_path("a./b", 4, path, sizeof path) && strcmp(path, "Purr/store/a%2E/b.bin") == 0);
    // Windows devices, in any case, with an extension or as a folder
    PURR_CHECK(purr_storage_path("con", 3, path, sizeof path) && strcmp(path, "Purr/store/%63on.bin") == 0);
    PURR_CHECK(purr_storage_path("com1.x", 6, path, sizeof path) && strcmp(path, "Purr/store/%63om1.x.bin") == 0);
    PURR_CHECK(purr_storage_path("lpt9/a", 6, path, sizeof path) && strcmp(path, "Purr/store/%6Cpt9/a.bin") == 0);
    PURR_CHECK(purr_storage_path("console", 7, path, sizeof path) && strcmp(path, "Purr/store/console.bin") == 0);
    // A part too long for a file's name: the key's hash, in a folder no other key's path has
    char long_key_bytes[120];
    memset(long_key_bytes, 'Q', sizeof long_key_bytes); // Capitals: three bytes each written out, 360 in all
    PURR_CHECK(purr_storage_path(long_key_bytes, sizeof long_key_bytes, path, sizeof path) == 14u + 64u + 4u
               && strncmp(path, "Purr/store/%%/", 14) == 0);
    char other[PURR_STORAGE_PATH_MOST + 1u];
    long_key_bytes[0] = 'R';
    PURR_CHECK(purr_storage_path(long_key_bytes, sizeof long_key_bytes, other, sizeof other) && strcmp(path, other) != 0);
    PURR_CHECK(purr_storage_path(".", 1, path, sizeof path) && strcmp(path, "Purr/store/%2E.bin") == 0);
    PURR_CHECK(!purr_storage_path("", 0, path, sizeof path));
    char most[PURR_STORAGE_KEY_MOST + 1u];
    memset(most, '/', PURR_STORAGE_KEY_MOST);
    PURR_CHECK(purr_storage_path(most, PURR_STORAGE_KEY_MOST, path, sizeof path) == 11u + PURR_STORAGE_KEY_MOST * 3u + 4u);
    PURR_CHECK(!purr_storage_path(most, PURR_STORAGE_KEY_MOST + 1u, path, sizeof path));
}

// The other way: a key's file gives the key back, and a file that's no key's gives nothing
PURR_TEST(storage_paths_give_their_keys_back)
{
    static const char *const keys[] = {"chunks/0/3_-2_5", "../../etc", "/a//b/", "C:\\x", "a.b", "a.bin/x", "a./b", "con",
                                       "com1.x", "lpt9/a", "console", ".", "a", "a/", "//", "x y/z.w.v", "%41", "Ünïcödé/ключ",
                                       "a\nb", "zz/..", "-_.-"};
    char path[PURR_STORAGE_PATH_MOST + 1u], key[PURR_STORAGE_KEY_MOST];
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        const uint32_t n = (uint32_t)strlen(keys[i]);
        const uint32_t p = purr_storage_path(keys[i], n, path, sizeof path);
        PURR_CHECK(p != 0);
        const uint32_t k = purr_storage_key(path, p, key, sizeof key);
        PURR_CHECK(k == n && memcmp(key, keys[i], n) == 0);
    }
    char most[PURR_STORAGE_KEY_MOST];
    memset(most, '/', sizeof most); // Every byte written out: the longest path there is
    const uint32_t p = purr_storage_path(most, sizeof most, path, sizeof path);
    PURR_CHECK(p && purr_storage_key(path, p, key, sizeof key) == sizeof most);
    // Not a key's: another name, a save that stopped, small hex digits, capitals, a folder with a '.', a device's name
    // as it is, a '/' written out where it's a folder's, bytes that aren't UTF-8, a hashed key, nothing at all
    static const char *const strays[] = {"Purr/store/a.txt", "Purr/store/a.bin.new", "Purr/store/a%2e.bin", "Purr/store/A.bin", "Purr/store/q.r/s.bin",
                                         "Purr/store/con.bin", "Purr/store/a%2Fb.bin", "Purr/store/%FF.bin", "Purr/store/%C3.bin", "Purr/store/.bin",
                                         "Purr/store/%%/0123.bin", "Purr/store/a/.bin", "Purr/store//a.bin", "other/a.bin", "Purr/store/a%2",
                                         "Purr/store/a%4.bin", "Purr/store/a b.bin", "Purr/store/a.bin/x.bin", "Purr/store/%2E%2E.bin.bin"};
    for (size_t i = 0; i < sizeof strays / sizeof strays[0]; i++) {
        PURR_CHECK(purr_storage_key(strays[i], (uint32_t)strlen(strays[i]), key, sizeof key) == 0);
    }
    char hashed[200];
    memset(hashed, 'Q', 120);
    const uint32_t h = purr_storage_path(hashed, 120, path, sizeof path);
    PURR_CHECK(h && purr_storage_key(path, h, key, sizeof key) == 0); // Its file doesn't say what it is
}

// ---------------------------------------------------------------------------
// Listings, asked of the store straight

static int the_world; // Requests are a world's: any address will do
static uint8_t *answers[8];
static uint32_t answer_sizes[8], answer_count;

static void take_answer(void *user, uint8_t *message, const uint32_t size)
{
    (void)user;
    if (answer_count < 8) {
        answers[answer_count] = message;
        answer_sizes[answer_count++] = size;
    } else free(message);
}

static void forget_answers(void)
{
    for (uint32_t i = 0; i < answer_count; i++) free(answers[i]);
    answer_count = 0;
}

static purr_str text(const char *s)
{
    return (purr_str){s, (int32_t)strlen(s), (int32_t)strlen(s)};
}

static void save_key(purr_storage *store, const char *key)
{
    purr_storage_ask(&the_world, PURR_STORAGE_SAVE, text(key), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){0});
    (void)store;
}

static void list_keys(const char *prefix, const char *after)
{
    purr_storage_ask(&the_world, PURR_STORAGE_LIST, text(prefix), (purr_list){0}, text(after), PURR_STORAGE_TO_EVENT,
                     (purr_entity){7, 9});
}

// One listing, served now: its keys joined by spaces into `out`
static bool listed(const purr_io *files_io, purr_storage *store, const char *prefix, const char *after, char *out,
                   const size_t room, uint32_t *count, bool *more, bool *failed)
{
    list_keys(prefix, after);
    uint64_t next = 0;
    forget_answers();
    purr_storage_serve(store, files_io, &next, take_answer, NULL);
    purr_stored answer;
    if (answer_count != 1 || !purr_stored_read(answers[0], answer_sizes[0], &answer)) return false;
    if (answer.kind != PURR_STORAGE_LIST || answer.target.birth != 7 || answer.target.lineage != 9
        || answer.key_size != strlen(prefix) || memcmp(answer.key, prefix, answer.key_size) != 0
        || answer.after_size != strlen(after)) return false;
    *count = answer.count;
    *more = answer.more;
    *failed = answer.outcome == PURR_STORED_FAILED;
    size_t at = 0;
    out[0] = '\0';
    const char *key;
    uint32_t size, from = 0, seen = 0;
    while (purr_stored_next_key(&answer, &from, &key, &size)) {
        if (at + size + 2 < room) {
            at += (size_t)snprintf(out + at, room - at, "%s%.*s", at ? " " : "", (int)size, key);
        }
        seen++;
    }
    return seen == answer.count;
}

PURR_TEST(storage_lists_keys_by_prefix_in_order_and_in_pages)
{
    forget_files();
    purr_storage store = {0};
    purr_storage_bind(&the_world, &store);
    static const char *const keys[] = {"list/b", "list/a", "list/c/e", "list/c/d", "lista", "a//b", "a/c", "a/", "z",
                                       "deep/x/y/z", "deep/x/w", "deep/v", "con/x", "a.b/c"};
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) save_key(&store, keys[i]);
    char q[80];
    long_key(q, 'Q');
    save_key(&store, q);
    uint64_t next = 0;
    purr_storage_serve(&store, &io, &next, take_answer, NULL);
    put_strays();
    char got[4096];
    uint32_t count;
    bool more, failed;
    PURR_CHECK(listed(&io, &store, "list/", "", got, sizeof got, &count, &more, &failed) && !failed && !more && count == 5);
    char want[256];
    snprintf(want, sizeof want, "%s list/a list/b list/c/d list/c/e", q);
    PURR_CHECK(strcmp(got, want) == 0);
    // A part's start, and a prefix that ends in the middle of a folder's name
    PURR_CHECK(listed(&io, &store, "lis", "", got, sizeof got, &count, &more, &failed) && count == 6);
    PURR_CHECK(strstr(got, "list/c/e lista") != NULL);
    PURR_CHECK(listed(&io, &store, "list/c", "", got, sizeof got, &count, &more, &failed) && strcmp(got, "list/c/d list/c/e") == 0);
    PURR_CHECK(listed(&io, &store, "de", "", got, sizeof got, &count, &more, &failed) && strcmp(got, "deep/v deep/x/w deep/x/y/z") == 0);
    // A '/' that's no folder's: "a//b" and "a/" are files beside the folder "a", in "Purr/store"
    PURR_CHECK(listed(&io, &store, "a/", "", got, sizeof got, &count, &more, &failed) && strcmp(got, "a/ a//b a/c") == 0);
    PURR_CHECK(listed(&io, &store, "a//", "", got, sizeof got, &count, &more, &failed) && strcmp(got, "a//b") == 0);
    PURR_CHECK(listed(&io, &store, "con/", "", got, sizeof got, &count, &more, &failed) && strcmp(got, "con/x") == 0);
    PURR_CHECK(listed(&io, &store, "a.b/", "", got, sizeof got, &count, &more, &failed) && strcmp(got, "a.b/c") == 0);
    // After a key: those past it, whether it's one or not
    PURR_CHECK(listed(&io, &store, "list/", "list/b", got, sizeof got, &count, &more, &failed) && strcmp(got, "list/c/d list/c/e") == 0);
    PURR_CHECK(listed(&io, &store, "list/", "list/bb", got, sizeof got, &count, &more, &failed) && strcmp(got, "list/c/d list/c/e") == 0);
    PURR_CHECK(listed(&io, &store, "list/", "list/c", got, sizeof got, &count, &more, &failed) && strcmp(got, "list/c/d list/c/e") == 0);
    PURR_CHECK(listed(&io, &store, "list/", "m", got, sizeof got, &count, &more, &failed) && count == 0 && !more);
    PURR_CHECK(listed(&io, &store, "list/", "a", got, sizeof got, &count, &more, &failed) && count == 5);
    // Every key, and none
    PURR_CHECK(listed(&io, &store, "", "", got, sizeof got, &count, &more, &failed) && count == sizeof keys / sizeof keys[0] + 1u);
    PURR_CHECK(listed(&io, &store, "nothing/", "", got, sizeof got, &count, &more, &failed) && count == 0 && !failed);
    // Keys past an answer's 1,024: the first 1,024, then the rest after the last of them
    for (int i = 0; i < 1025; i++) {
        char key[32];
        snprintf(key, sizeof key, "page/%04d", i);
        save_key(&store, key);
    }
    purr_storage_serve(&store, &io, &next, take_answer, NULL);
    static char pages[PURR_STORAGE_LIST_MOST * 12u];
    PURR_CHECK(listed(&io, &store, "page/", "", pages, sizeof pages, &count, &more, &failed) && count == 1024 && more);
    PURR_CHECK(strncmp(pages, "page/0000 page/0001", 19) == 0 && strstr(pages, "page/1023") && !strstr(pages, "page/1024"));
    PURR_CHECK(listed(&io, &store, "page/", "page/1023", got, sizeof got, &count, &more, &failed) && count == 1 && !more
               && strcmp(got, "page/1024") == 0);
    PURR_CHECK(listed(&io, &store, "page/", "page/0000", pages, sizeof pages, &count, &more, &failed) && count == 1024 && !more);
    PURR_CHECK(listed(&io, &store, "page/10", "", got, sizeof got, &count, &more, &failed) && count == 25);
    // ...and in 1,100 folders, which a page walks only where they can hold one of its keys: those past the greatest it
    // has once it has enough, and before `after`, are left alone
    for (int i = 0; i < 1100; i++) {
        char key[32];
        snprintf(key, sizeof key, "f/%04d/k", i);
        save_key(&store, key);
    }
    purr_storage_serve(&store, &io, &next, take_answer, NULL);
    uint32_t walked = lists;
    PURR_CHECK(listed(&io, &store, "f/", "", pages, sizeof pages, &count, &more, &failed) && count == 1024 && more);
    PURR_CHECK(strncmp(pages, "f/0000/k f/0001/k", 17) == 0 && strstr(pages, "f/1023/k") && !strstr(pages, "f/1024/k"));
    PURR_CHECK(lists - walked < 2u * 1100u); // Not every folder: those past the 1,025th weren't
    walked = lists;
    PURR_CHECK(listed(&io, &store, "f/", "f/1023/k", got, sizeof got, &count, &more, &failed) && count == 76 && !more);
    PURR_CHECK(strncmp(got, "f/1024/k f/1025/k", 17) == 0 && strstr(got, "f/1099/k"));
    PURR_CHECK(lists - walked < 2u * 200u); // Those before it weren't either
    PURR_CHECK(listed(&io, &store, "f/05", "", got, sizeof got, &count, &more, &failed) && count == 100 && !more);
    // Asked twice in a tick: answered once
    list_keys("list/", "");
    list_keys("list/", "");
    list_keys("list/", "list/a");
    forget_answers();
    purr_storage_serve(&store, &io, &next, take_answer, NULL);
    PURR_CHECK(answer_count == 2);
    // A folder that can't be listed fails the listing where its keys could be among the answer's: no keys, not "more".
    // Where they'd all be past the answer's last, it doesn't, and the page after does
    put_file("Purr/store/locked/k.bin", (const uint8_t *)"x", 1);
    PURR_CHECK(listed(&io, &store, "locked/", "", got, sizeof got, &count, &more, &failed) && failed && count == 0 && !more);
    PURR_CHECK(listed(&io, &store, "", "", pages, sizeof pages, &count, &more, &failed) && !failed && count == 1024 && more);
    PURR_CHECK(listed(&io, &store, "", "lista", got, sizeof got, &count, &more, &failed) && failed && count == 0);
    PURR_CHECK(listed(&io, &store, "lo", "", got, sizeof got, &count, &more, &failed) && failed);
    PURR_CHECK(listed(&io, &store, "l", "", got, sizeof got, &count, &more, &failed) && failed); // Fewer than a page: it could hold one
    // No files at all: nothing kept, no keys; files that can't be listed: failed
    PURR_CHECK(listed(NULL, &store, "list/", "", got, sizeof got, &count, &more, &failed) && !failed && count == 0);
    const purr_io unlisted = {.exists = io_exists, .create = io_create, .read = io_read, .write = io_write};
    PURR_CHECK(listed(&unlisted, &store, "list/", "", got, sizeof got, &count, &more, &failed) && failed && count == 0);
    forget_answers();
    purr_storage_unbind(&the_world);
    purr_storage_free(&store);
    forget_files();
}

// An answer's bytes are checked before anything reads them
PURR_TEST(storage_answers_that_arent_are_refused)
{
    const uint8_t keys[] = {1, 'a', 2, 'b', 'c'};
    purr_stored made = {.kind = PURR_STORAGE_LIST, .outcome = PURR_STORED_FOUND, .key = "p", .key_size = 1, .after = "", .data = keys,
                        .data_size = sizeof keys, .count = 2, .more = true};
    uint32_t size = 0;
    uint8_t *message = purr_stored_message(&made, &size);
    purr_stored read;
    PURR_CHECK(purr_stored_read(message, size, &read) && read.count == 2 && read.more && read.kind == PURR_STORAGE_LIST);
    purr_stored cut;
    for (uint32_t n = 0; n < size; n++) PURR_CHECK(!purr_stored_read(message, n, &cut)); // Every part short of whole
    message[size - 1] = 0xFF; // A key that isn't UTF-8
    PURR_CHECK(!purr_stored_read(message, size, &cut));
    free(message);
    made.count = 3; // More keys than it has
    message = purr_stored_message(&made, &size);
    PURR_CHECK(!purr_stored_read(message, size, &cut));
    free(message);
    const purr_stored load = {.kind = PURR_STORAGE_LOAD, .to = PURR_STORAGE_TO_TASK, .outcome = PURR_STORED_FOUND, .key = "k",
                              .key_size = 1, .data = keys, .data_size = 3, .target = {11, 12}, .number = 5};
    message = purr_stored_message(&load, &size);
    PURR_CHECK(purr_stored_read(message, size, &read) && read.to == PURR_STORAGE_TO_TASK && read.target.birth == 11
               && read.number == 5 && read.data_size == 3);
    message[1] = 9; // No such kind
    PURR_CHECK(!purr_stored_read(message, size, &cut));
    free(message);
}

// A server's line: each tick's requests carried out after the last's, answers taken in the order they were asked,
// up to the first batch not yet carried out; a forgotten one's answers dropped, its saves done
// A tick that asks for a view's worth: each load once, in the order asked, whatever was asked between, cleared or
// taken from another tick's (the index a load is looked for in is made again where it isn't the requests')
PURR_TEST(storage_asks_a_views_worth_once_each)
{
    purr_storage store = {0};
    purr_storage_bind(&the_world, &store);
    char key[32];
    for (uint32_t round = 0; round < 2u; round++) {
        for (uint32_t i = 0; i < 3000u; i++) {
            snprintf(key, sizeof key, "c/%u", i);
            purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text(key), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT,
                             (purr_entity){i + 1u, 7});
            if (i % 500u == 0) save_key(&store, key); // Never looked for, and no load's place moves
        }
    }
    PURR_REQUIRE(store.count == 3000u + 12u);
    uint32_t loads = 0;
    bool ordered = true;
    for (uint32_t i = 0; i < store.count; i++) {
        const purr_storage_request *r = &store.items[i];
        if (r->kind != PURR_STORAGE_LOAD) continue;
        snprintf(key, sizeof key, "c/%u", loads);
        ordered = ordered && r->key_size == strlen(key) && memcmp(store.bytes + r->key, key, r->key_size) == 0
            && r->target.birth == loads + 1u;
        loads++;
    }
    PURR_CHECK(loads == 3000u && ordered);
    // The same key for another entity, for a task, and as a listing's prefix are each another request
    const uint32_t before = store.count;
    purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text("c/5"), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){6, 8});
    purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text("c/5"), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_TASK, (purr_entity){6, 7});
    purr_storage_ask(&the_world, PURR_STORAGE_LIST, text("c/5"), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){6, 7});
    purr_storage_ask(&the_world, PURR_STORAGE_LIST, text("c/5"), (purr_list){0}, text("c/50"), PURR_STORAGE_TO_EVENT, (purr_entity){6, 7});
    PURR_CHECK(store.count == before + 4u);
    purr_storage_ask(&the_world, PURR_STORAGE_LIST, text("c/5"), (purr_list){0}, text("c/50"), PURR_STORAGE_TO_EVENT, (purr_entity){6, 7});
    PURR_CHECK(store.count == before + 4u);
    // Cleared, nothing of the last tick is found; taken from another, everything of it is
    purr_storage_clear(&store);
    purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text("c/5"), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){6, 7});
    PURR_CHECK(store.count == 1u);
    purr_storage other = {0};
    purr_storage_take(&other, &store);
    purr_storage_bind(&the_world, &other);
    for (uint32_t i = 0; i < 100u; i++) {
        snprintf(key, sizeof key, "d/%u", i);
        purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text(key), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){6, 7});
    }
    purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text("c/5"), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){6, 7});
    purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text("d/99"), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){6, 7});
    PURR_CHECK(other.count == 101u);
    purr_storage_unbind(&the_world);
    purr_storage_free(&store);
    purr_storage_free(&other);
}

PURR_TEST(storage_line_keeps_the_order_requests_were_asked_in)
{
    forget_files();
    purr_storage store = {0};
    purr_storage_line line = {0};
    purr_storage_bind(&the_world, &store);
    save_key(&store, "k/1");
    list_keys("k/", "");
    purr_storage_send(&line, &store, &deferred, true); // Batch 1: a save and a listing
    purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text("k/1"), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_TASK, (purr_entity){3, 4});
    purr_storage_send(&line, &store, &deferred, true); // Batch 2: a load for a task
    save_key(&store, "k/2");
    purr_storage_send(&line, &store, &deferred, true); // Batch 3: a save, no answers
    PURR_CHECK(purr_storage_waiting(&line) == 3 && posted_count == 3);
    forget_answers();
    PURR_CHECK(purr_storage_receive(&line, take_answer, NULL) == 0); // Nothing carried out yet
    posted[1].work(posted[1].context); // The second first: its answer waits for the first's
    PURR_CHECK(purr_storage_receive(&line, take_answer, NULL) == 0);
    posted[0].work(posted[0].context);
    PURR_CHECK(purr_storage_receive(&line, take_answer, NULL) == 2 && purr_storage_waiting(&line) == 1);
    purr_stored a, b;
    PURR_REQUIRE(answer_count == 2 && purr_stored_read(answers[0], answer_sizes[0], &a) && purr_stored_read(answers[1], answer_sizes[1], &b));
    PURR_CHECK(a.kind == PURR_STORAGE_LIST && a.count == 1 && a.number == 0);
    // (Carried out before the save of batch 1 here, which the provider's own thread never does: so not found)
    PURR_CHECK(b.kind == PURR_STORAGE_LOAD && b.to == PURR_STORAGE_TO_TASK && b.target.birth == 3 && b.target.lineage == 4
               && b.outcome == PURR_STORED_MISSING && b.number == 1);
    posted_count = 0;
    posted[2].work(posted[2].context);
    PURR_CHECK(purr_storage_receive(&line, take_answer, NULL) == 0 && purr_storage_waiting(&line) == 0);
    // Forgotten: its answers dropped as they come, its save done
    list_keys("k/", "");
    save_key(&store, "k/3");
    purr_storage_send(&line, &store, &deferred, true);
    purr_storage_forget(&line);
    run_posted();
    forget_answers();
    PURR_CHECK(purr_storage_receive(&line, take_answer, NULL) == 0 && answer_count == 0 && find_file("Purr/store/k/3.bin"));
    // Finished with work still posted: it's done, and its answers freed
    save_key(&store, "k/4");
    list_keys("k/", "");
    purr_storage_send(&line, &store, &deferred, true);
    purr_storage_finish(&line);
    PURR_CHECK(posted_count == 0 && find_file("Purr/store/k/4.bin") && !line.first);
    // ...and with answers nobody takes, loads and listings aren't carried out
    purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text("k/1"), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){0});
    save_key(&store, "k/5");
    const uint32_t before = lists;
    purr_storage_send(&line, &store, &io, false);
    list_keys("k/", "");
    purr_storage_send(&line, &store, &io, false);
    PURR_CHECK(purr_storage_receive(&line, take_answer, NULL) == 0 && find_file("Purr/store/k/5.bin") && lists == before);
    purr_storage_finish(&line);
    purr_storage_unbind(&the_world);
    purr_storage_free(&store);
    forget_answers();
    forget_files();
}

// One load, served now: what it found
static uint8_t loaded(const purr_io *files_io, purr_storage *store, const char *key)
{
    purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text(key), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT,
                     (purr_entity){7, 9});
    uint64_t next = 0;
    forget_answers();
    purr_storage_serve(store, files_io, &next, take_answer, NULL);
    purr_stored answer;
    if (answer_count != 1 || !purr_stored_read(answers[0], answer_sizes[0], &answer)) return 255u;
    return answer.kind == PURR_STORAGE_LOAD && answer.key_size == strlen(key) ? answer.outcome : 255u;
}

static void asked(const purr_io *files_io, purr_storage *store, const uint32_t kind, const char *key)
{
    purr_storage_ask(&the_world, kind, text(key), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){0});
    uint64_t next = 0;
    forget_answers();
    purr_storage_serve(store, files_io, &next, take_answer, NULL);
}

// A load of a key no file was saved under asks the provider nothing once its files were listed, and every other
// load reads as before (purr/storage.h, The files a provider has)
PURR_TEST(storage_loads_of_keys_never_saved_read_nothing)
{
    forget_files();
    put_file("Purr/store/kept.bin", (const uint8_t *)"x", 1);
    put_file("Purr/store/deep/in/it.bin", (const uint8_t *)"y", 1);
    put_file("Purr/store/deep/Odd.bin", (const uint8_t *)"z", 1); // No key's file: listed all the same
    purr_storage store = {0};
    purr_storage_bind(&the_world, &store);
    uint64_t loads_before, unread_before;
    purr_storage_loads(&loads_before, &unread_before);
    reads = 0;
    PURR_CHECK(loaded(&io, &store, "kept") == PURR_STORED_FOUND && reads == 1);
    const uint32_t listed_once = lists;
    PURR_CHECK(listed_once >= 6u); // Purr/store, deep and deep/in: their files and their folders
    PURR_CHECK(loaded(&io, &store, "deep/in/it") == PURR_STORED_FOUND && reads == 2);
    char key[32];
    for (uint32_t i = 0; i < 200; i++) {
        snprintf(key, sizeof key, "never/%u", i);
        PURR_CHECK(loaded(&io, &store, key) == PURR_STORED_MISSING);
    }
    PURR_CHECK(loaded(&io, &store, "deep/in") == PURR_STORED_MISSING && loaded(&io, &store, "deep/in/its") == PURR_STORED_MISSING);
    PURR_CHECK(reads == 2 && lists == listed_once); // Nothing read, nothing listed again
    // A file whose name differs from a key's by its letters' case alone is read: some disks take one for the other
    PURR_CHECK(loaded(&io, &store, "deep/odd") == PURR_STORED_MISSING && reads == 3);
    // Saved through the store: read from then on, and its neighbours still aren't
    asked(&io, &store, PURR_STORAGE_SAVE, "never/7");
    PURR_CHECK(loaded(&io, &store, "never/7") == PURR_STORED_FOUND && reads == 4);
    PURR_CHECK(loaded(&io, &store, "never/8") == PURR_STORED_MISSING && reads == 4);
    // Deleted: read, and found gone
    asked(&io, &store, PURR_STORAGE_DELETE, "kept");
    PURR_CHECK(loaded(&io, &store, "kept") == PURR_STORED_MISSING && reads == 5);
    // A copy of the provider (a run with no window's, with no thread) is the same provider
    purr_io copy = io;
    copy.post = NULL;
    PURR_CHECK(loaded(&copy, &store, "never/9") == PURR_STORED_MISSING && loaded(&deferred, &store, "never/10") == PURR_STORED_MISSING);
    PURR_CHECK(loaded(&copy, &store, "never/7") == PURR_STORED_FOUND && reads == 6 && lists == listed_once);
    uint64_t loads, unread;
    purr_storage_loads(&loads, &unread);
    PURR_CHECK(loads - loads_before == 211u && unread - unread_before == 205u);
    // A file put there behind the store isn't found until the host says its files changed
    put_file("Purr/store/behind.bin", (const uint8_t *)"b", 1);
    PURR_CHECK(loaded(&io, &store, "behind") == PURR_STORED_MISSING && reads == 6);
    purr_storage_forget_files(&io);
    PURR_CHECK(loaded(&io, &store, "behind") == PURR_STORED_FOUND && reads == 7 && lists > listed_once);
    PURR_CHECK(loaded(&io, &store, "never/11") == PURR_STORED_MISSING && reads == 7);
    // A provider that can't list is read every time
    purr_io plain = io;
    plain.list = NULL;
    PURR_CHECK(loaded(&plain, &store, "never/12") == PURR_STORED_MISSING && reads == 8);
    PURR_CHECK(loaded(&plain, &store, "behind") == PURR_STORED_FOUND && reads == 9);
    // ...and so is one a folder of which can't be listed: what's in it isn't known
    forget_files();
    put_file("Purr/store/locked/k.bin", (const uint8_t *)"x", 1);
    put_file("Purr/store/here.bin", (const uint8_t *)"h", 1);
    reads = 0;
    PURR_CHECK(loaded(&io, &store, "nothing") == PURR_STORED_MISSING && reads == 1);
    PURR_CHECK(loaded(&io, &store, "nothing") == PURR_STORED_MISSING && reads == 2);
    PURR_CHECK(loaded(&io, &store, "here") == PURR_STORED_FOUND && loaded(&io, &store, "locked") == PURR_STORED_FAILED && reads == 4);
    purr_storage_unbind(&the_world);
    purr_storage_free(&store);
    forget_files();
}

// A tick whose only requests are listings of every key from the first has no bytes at all: its prefix and `after`
// are read as empty, not from a null pointer (UBSan's "applying zero offset to null pointer" before)
PURR_TEST(storage_lists_every_key_from_a_tick_with_no_bytes)
{
    forget_files();
    purr_storage store = {0};
    purr_storage_bind(&the_world, &store);
    save_key(&store, "every/a");
    save_key(&store, "every/b");
    uint64_t next = 0;
    purr_storage_serve(&store, &io, &next, take_answer, NULL);
    purr_storage_free(&store);
    purr_storage_bind(&the_world, &store);
    list_keys("", "");
    PURR_CHECK(store.count == 1 && store.bytes == NULL);
    forget_answers();
    purr_storage_serve(&store, &io, &next, take_answer, NULL);
    purr_stored answer;
    PURR_REQUIRE(answer_count == 1 && purr_stored_read(answers[0], answer_sizes[0], &answer));
    PURR_CHECK(answer.kind == PURR_STORAGE_LIST && answer.count == 2 && answer.key_size == 0 && answer.after_size == 0);
    // ...and on the line, which takes the tick's store as it is
    purr_storage_free(&store);
    purr_storage_bind(&the_world, &store);
    list_keys("", "");
    PURR_CHECK(store.bytes == NULL);
    purr_storage_line line = {0};
    purr_storage_send(&line, &store, &io, true);
    forget_answers();
    PURR_CHECK(purr_storage_receive(&line, take_answer, NULL) == 1);
    PURR_REQUIRE(answer_count == 1 && purr_stored_read(answers[0], answer_sizes[0], &answer));
    PURR_CHECK(answer.count == 2);
    purr_storage_finish(&line);
    forget_answers();
    purr_storage_unbind(&the_world);
    purr_storage_free(&store);
    forget_files();
}

// What no generated code asks is no request: no such kind, and a save or a delete for a task (which a frame that
// isn't one generated code made could say, from a checkpoint or another shard)
PURR_TEST(storage_asks_nothing_for_a_task_but_loads_and_listings)
{
    purr_storage store = {0};
    purr_storage_bind(&the_world, &store);
    const purr_list bytes = {0};
    purr_storage_ask(&the_world, PURR_STORAGE_SAVE, text("k"), bytes, (purr_str){0}, PURR_STORAGE_TO_TASK, (purr_entity){1, 2});
    purr_storage_ask(&the_world, PURR_STORAGE_DELETE, text("k"), bytes, (purr_str){0}, PURR_STORAGE_TO_TASK, (purr_entity){1, 2});
    purr_storage_ask(&the_world, 0, text("k"), bytes, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){0});
    purr_storage_ask(&the_world, 9, text("k"), bytes, (purr_str){0}, PURR_STORAGE_TO_TASK, (purr_entity){1, 2});
    PURR_CHECK(store.count == 0);
    purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text("k"), bytes, (purr_str){0}, PURR_STORAGE_TO_TASK, (purr_entity){1, 2});
    purr_storage_ask(&the_world, PURR_STORAGE_LIST, text("k"), bytes, (purr_str){0}, PURR_STORAGE_TO_TASK, (purr_entity){1, 3});
    purr_storage_ask(&the_world, PURR_STORAGE_SAVE, text("k"), bytes, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){0});
    PURR_CHECK(store.count == 3);
    // What the store refuses, an awaited load or listing fails by at once (purr_storage_takes)
    char longest[PURR_STORAGE_KEY_MOST + 2];
    memset(longest, 'x', sizeof longest);
    const purr_str most = {longest, (int32_t)PURR_STORAGE_KEY_MOST, (int32_t)PURR_STORAGE_KEY_MOST};
    const purr_str past = {longest, (int32_t)PURR_STORAGE_KEY_MOST + 1, (int32_t)PURR_STORAGE_KEY_MOST + 1};
    PURR_CHECK(purr_storage_takes(PURR_STORAGE_LOAD, most, (purr_str){0}) && purr_storage_takes(PURR_STORAGE_LIST, most, most));
    PURR_CHECK(purr_storage_takes(PURR_STORAGE_LIST, (purr_str){0}, (purr_str){0}));
    PURR_CHECK(!purr_storage_takes(PURR_STORAGE_LOAD, (purr_str){0}, (purr_str){0}) && !purr_storage_takes(PURR_STORAGE_LOAD, past, (purr_str){0}));
    PURR_CHECK(!purr_storage_takes(PURR_STORAGE_LIST, past, (purr_str){0}) && !purr_storage_takes(PURR_STORAGE_LIST, text("a/"), past));
    const uint32_t count = store.count;
    purr_storage_ask(&the_world, PURR_STORAGE_LOAD, past, bytes, (purr_str){0}, PURR_STORAGE_TO_TASK, (purr_entity){1, 4});
    purr_storage_ask(&the_world, PURR_STORAGE_LIST, text("a/"), bytes, past, PURR_STORAGE_TO_TASK, (purr_entity){1, 5});
    PURR_CHECK(store.count == count); // Refused as purr_storage_takes says
    purr_storage_unbind(&the_world);
    purr_storage_free(&store);
}

// A batch the provider can't queue still goes after the line's batches before it: they're carried out first, then
// it's queued again or, where that fails too, carried out at once. Before, it was carried out at once, ahead of them
PURR_TEST(storage_line_a_batch_that_cant_be_queued_goes_after_those_before_it)
{
    forget_files();
    purr_storage store = {0};
    purr_storage_line line = {0};
    purr_storage_bind(&the_world, &store);
    save_key(&store, "q/1");
    purr_storage_send(&line, &store, &deferred, true); // Queued, not yet carried out
    purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text("q/1"), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){0});
    refuse_posts = 1;
    purr_storage_send(&line, &store, &deferred, true); // Can't be queued, then can
    PURR_CHECK(find_file("Purr/store/q/1.bin") != NULL && posted_count == 1);
    run_posted();
    forget_answers();
    PURR_CHECK(purr_storage_receive(&line, take_answer, NULL) == 1);
    purr_stored answer;
    PURR_REQUIRE(answer_count == 1 && purr_stored_read(answers[0], answer_sizes[0], &answer));
    PURR_CHECK(answer.outcome == PURR_STORED_FOUND); // After the save before it
    // ...and where it can't be queued again either: carried out here, still after the save
    save_key(&store, "q/2");
    purr_storage_send(&line, &store, &deferred, true);
    purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text("q/2"), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){0});
    refuse_posts = 2;
    purr_storage_send(&line, &store, &deferred, true);
    PURR_CHECK(posted_count == 0 && refuse_posts == 0);
    forget_answers();
    PURR_CHECK(purr_storage_receive(&line, take_answer, NULL) == 1);
    PURR_REQUIRE(answer_count == 1 && purr_stored_read(answers[0], answer_sizes[0], &answer));
    PURR_CHECK(answer.outcome == PURR_STORED_FOUND);
    purr_storage_finish(&line);
    forget_answers();
    purr_storage_unbind(&the_world);
    purr_storage_free(&store);
    forget_files();
}

#ifdef STORAGE_PLATFORM
// The platform's own files, in a folder of the test's: what the standard hosts keep. Keys saved and listed from
// real folders, files a person put there that aren't keys', and requests carried out on the provider's own thread.
static const purr_io *platform_files(void)
{
    const purr_io *files_io = purr_platform_io_init("tests.purr.storage", "storage_files");
    if (files_io) (void)files_io->remove(files_io->user, "Purr", true, true); // What an earlier run left
    return files_io;
}

static void put_stray(const purr_io *files_io, const char *path)
{
    char folder[256];
    snprintf(folder, sizeof folder, "%s", path);
    char *slash = strrchr(folder, '/');
    if (slash) {
        *slash = '\0';
        (void)files_io->create(files_io->user, folder, true);
    }
    PURR_CHECK(files_io->write(files_io->user, path, (const uint8_t *)"x", 1, false) == PURR_IO_NONE);
}

PURR_TEST(storage_lists_the_platforms_files)
{
    const purr_io *files_io = platform_files();
    PURR_REQUIRE(files_io && files_io->post && files_io->settle && files_io->list);
    purr_storage store = {0};
    purr_storage_bind(&the_world, &store);
    static const char *const keys[] = {"list/b", "list/a", "list/c/e", "list/c/d", "lista", "a//b", "a/c", "con", "Big/Name"};
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) save_key(&store, keys[i]);
    char q[80];
    long_key(q, 'Q');
    save_key(&store, q);
    uint64_t next = 0;
    purr_storage_serve(&store, files_io, &next, take_answer, NULL);
    // A save that stopped, a file of another name, one in capitals, one in a folder with a '.', a hashed value alone
    put_stray(files_io, "Purr/store/list/z.bin.new");
    put_stray(files_io, "Purr/store/list/stray.txt");
    put_stray(files_io, "Purr/store/list/Bad.bin");
    put_stray(files_io, "Purr/store/list/q.r/s.bin");
    put_stray(files_io, "Purr/store/%%/ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff.bin");
    char got[4096], want[256];
    uint32_t count;
    bool more, failed;
    PURR_CHECK(listed(files_io, &store, "list/", "", got, sizeof got, &count, &more, &failed) && !failed && count == 5);
    snprintf(want, sizeof want, "%s list/a list/b list/c/d list/c/e", q);
    PURR_CHECK(strcmp(got, want) == 0);
    PURR_CHECK(listed(files_io, &store, "", "", got, sizeof got, &count, &more, &failed) && !failed && count == 10);
    PURR_CHECK(strncmp(got, "Big/Name a//b a/c con ", 22) == 0);
    PURR_CHECK(listed(files_io, &store, "list/", "list/a", got, sizeof got, &count, &more, &failed) && strcmp(got, "list/b list/c/d list/c/e") == 0);
    // Deleted: gone from the listing, its key file too
    purr_storage_ask(&the_world, PURR_STORAGE_DELETE, text(q), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){0});
    purr_storage_serve(&store, files_io, &next, take_answer, NULL);
    PURR_CHECK(listed(files_io, &store, "list/", "", got, sizeof got, &count, &more, &failed) && strcmp(got, "list/a list/b list/c/d list/c/e") == 0);
    // On the provider's thread: carried out in order, answered once each's done
    purr_storage_line line = {0};
    for (int i = 0; i < 20; i++) {
        char key[32];
        snprintf(key, sizeof key, "line/%02d", i);
        save_key(&store, key);
        purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text(key), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){0});
        purr_storage_send(&line, &store, files_io, true);
    }
    files_io->settle(files_io->user, NULL);
    forget_answers();
    uint32_t taken = 0;
    while (purr_storage_waiting(&line)) {
        taken += purr_storage_receive(&line, take_answer, NULL);
        for (uint32_t i = 0; i < answer_count; i++) {
            purr_stored a;
            PURR_CHECK(purr_stored_read(answers[i], answer_sizes[i], &a) && a.outcome == PURR_STORED_FOUND);
        }
        forget_answers();
    }
    PURR_CHECK(taken == 20);
    purr_storage_finish(&line);
    forget_answers();
    purr_storage_unbind(&the_world);
    purr_storage_free(&store);
    (void)files_io->remove(files_io->user, "Purr", true, true);
}

// Work another server posted after this line's batches, which takes as long as it likes: it waits for the test to
// let it go, or 5 seconds, which only a finish that waits for it lets pass
static uint32_t blocker_go, blocker_waited_out;

static void blocker(void *context)
{
    (void)context;
    const uint64_t until = purr_time_now_ns() + UINT64_C(5000000000);
    while (!__atomic_load_n(&blocker_go, __ATOMIC_ACQUIRE)) {
        if (purr_time_now_ns() > until) {
            __atomic_store_n(&blocker_waited_out, 1u, __ATOMIC_RELEASE);
            return;
        }
        purr_yield();
    }
}

// A server that stops waits for its own batches on the provider's thread, not for what other servers posted after
// them (before, it settled everything posted, and stalled the hosting loop on every match's disk work)
PURR_TEST(storage_finish_waits_for_its_own_batches_alone)
{
    const purr_io *files_io = platform_files();
    PURR_REQUIRE(files_io && files_io->post && files_io->settle);
    purr_storage store = {0};
    purr_storage_line line = {0};
    purr_storage_bind(&the_world, &store);
    save_key(&store, "mine/1");
    purr_storage_send(&line, &store, files_io, true);
    __atomic_store_n(&blocker_go, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&blocker_waited_out, 0u, __ATOMIC_RELEASE);
    PURR_REQUIRE(files_io->post(files_io->user, blocker, NULL));
    purr_storage_finish(&line);
    PURR_CHECK(!__atomic_load_n(&blocker_waited_out, __ATOMIC_ACQUIRE)); // Returned while the other work went on
    __atomic_store_n(&blocker_go, 1u, __ATOMIC_RELEASE);
    files_io->settle(files_io->user, NULL);
    PURR_CHECK(!__atomic_load_n(&blocker_waited_out, __ATOMIC_ACQUIRE));
    PURR_CHECK(files_io->exists(files_io->user, "Purr/store/mine/1.bin", false)); // Its own batch carried out
    purr_storage_unbind(&the_world);
    purr_storage_free(&store);
    (void)files_io->remove(files_io->user, "Purr", true, true);
}

// What a tick's end costs with many loads: carried out where it ends (as before) and handed to the provider's
// thread (as now), against the platform's files. Measured, not pinned: the test prints its numbers.
PURR_TEST(storage_measure_tick_end)
{
    const purr_io *files_io = platform_files();
    PURR_REQUIRE(files_io && files_io->post);
    purr_storage store = {0};
    purr_storage_bind(&the_world, &store);
    // 845 chunks saved, a view's worth, 300 bytes each (a List<byte> in the scratch area)
    const uint64_t mark = purr_scratch_mark();
    purr_list chunk = {0};
    purr_block *block = purr_scratch_block(300, "a chunk", &chunk.at);
    block->a = block->b = 300;
    memset(block + 1, 7, 300);
    for (int i = 0; i < 845; i++) {
        char key[32];
        snprintf(key, sizeof key, "chunks/0/%d_%d_%d", i % 13, i / 169, (i / 13) % 13);
        purr_storage_ask(&the_world, PURR_STORAGE_SAVE, text(key), chunk, (purr_str){0}, PURR_STORAGE_TO_EVENT, (purr_entity){0});
    }
    purr_scratch_reset(mark);
    uint64_t next = 0;
    purr_storage_serve(&store, files_io, &next, take_answer, NULL);
    double before_ms[3], after_ms[3], thread_ms[3];
    for (int round = 0; round < 3; round++) {
        // 845 loads of chunks there and 845 of chunks never saved, as a player's first view of fresh ground asks
        for (int pass = 0; pass < 2; pass++) {
            for (int i = 0; i < 1690; i++) {
                char key[32];
                snprintf(key, sizeof key, "chunks/%d/%d_%d_%d", i < 845 ? 0 : 1, i % 13, (i % 845) / 169, (i / 13) % 13);
                purr_storage_ask(&the_world, PURR_STORAGE_LOAD, text(key), (purr_list){0}, (purr_str){0}, PURR_STORAGE_TO_EVENT,
                                 (purr_entity){(uint64_t)i + 1u, 1});
            }
            forget_answers();
            const uint64_t began = purr_time_now_ns();
            if (pass == 0) {
                purr_storage_serve(&store, files_io, &next, take_answer, NULL);
                before_ms[round] = (double)(purr_time_now_ns() - began) / 1e6;
            } else {
                purr_storage_line line = {0};
                purr_storage_send(&line, &store, files_io, true);
                after_ms[round] = (double)(purr_time_now_ns() - began) / 1e6;
                files_io->settle(files_io->user, NULL);
                thread_ms[round] = (double)(purr_time_now_ns() - began) / 1e6;
                PURR_CHECK(purr_storage_receive(&line, take_answer, NULL) == 1690u);
                purr_storage_finish(&line);
            }
            forget_answers();
        }
    }
    printf("  tick_end with 1,690 loads (845 found): %.2f, %.2f, %.2f ms carried out there; %.3f, %.3f, %.3f ms handing "
           "them over (the provider's thread took %.2f, %.2f, %.2f ms)\n",
           before_ms[0], before_ms[1], before_ms[2], after_ms[0], after_ms[1], after_ms[2], thread_ms[0], thread_ms[1], thread_ms[2]);
    purr_storage_unbind(&the_world);
    purr_storage_free(&store);
    (void)files_io->remove(files_io->user, "Purr", true, true);
}
#endif
