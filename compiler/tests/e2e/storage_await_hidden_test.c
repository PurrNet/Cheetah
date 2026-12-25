#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/storage.h"
#include "purr_test.h"

// Match tasks that await the store in a game that hides state: the answers never go in players' frames, the server's
// run of each task goes on with its answer, and a player has what it changed through the state it may have. Files
// kept in memory, carried out when the test says.

typedef struct kept_file {
    char path[128];
    uint8_t data[64];
    uint32_t size;
} kept_file;

static kept_file files[64];
static uint32_t file_count;

static kept_file *find_file(const char *path)
{
    for (uint32_t i = 0; i < file_count; i++) {
        if (strcmp(files[i].path, path) == 0) return &files[i];
    }
    return NULL;
}

static bool io_exists(void *user, const char *path, const bool directory)
{
    (void)user;
    if (!directory) return find_file(path) != NULL;
    const size_t n = strlen(path);
    for (uint32_t i = 0; i < file_count; i++) {
        if (strncmp(files[i].path, path, n) == 0 && files[i].path[n] == '/') return true;
    }
    return false;
}

static purr_io_error io_create(void *user, const char *path, const bool directory)
{
    (void)user;
    (void)path;
    (void)directory;
    return PURR_IO_NONE;
}

static purr_io_error io_read(void *user, const char *path, uint8_t **data, uint32_t *size)
{
    (void)user;
    const kept_file *f = find_file(path);
    if (!f) return PURR_IO_NOT_FOUND;
    *data = malloc(f->size ? f->size : 1u);
    if (!*data) return PURR_IO_FAILED;
    memcpy(*data, f->data, f->size);
    *size = f->size;
    return PURR_IO_NONE;
}

static purr_io_error io_write(void *user, const char *path, const uint8_t *data, const uint32_t size, const bool append)
{
    (void)user;
    (void)append;
    kept_file *f = find_file(path);
    if (!f) {
        if (file_count == sizeof files / sizeof files[0] || strlen(path) >= sizeof f->path) return PURR_IO_FAILED;
        f = &files[file_count++];
        snprintf(f->path, sizeof f->path, "%s", path);
    }
    if (size > sizeof f->data) return PURR_IO_FAILED;
    if (size) memcpy(f->data, data, size);
    f->size = size;
    return PURR_IO_NONE;
}

static purr_io_error io_remove(void *user, const char *path, const bool directory, const bool recursive)
{
    (void)user;
    (void)directory;
    (void)recursive;
    kept_file *f = find_file(path);
    if (!f) return PURR_IO_NOT_FOUND;
    *f = files[--file_count];
    return PURR_IO_NONE;
}

static purr_io_error io_move(void *user, const char *source, const char *destination, const bool overwrite, const bool directory)
{
    (void)directory;
    const kept_file *from = find_file(source);
    if (!from) return PURR_IO_NOT_FOUND;
    if (find_file(destination) && !overwrite) return PURR_IO_ALREADY_EXISTS;
    const kept_file moved = *from;
    const purr_io_error error = io_write(user, destination, moved.data, moved.size, false);
    if (!error) (void)io_remove(user, source, false, false);
    return error;
}

// One level of a folder
static purr_io_error io_list(void *user, const char *path, const bool directories, const bool recursive,
                             const purr_io_entry_fn entry, void *entry_user)
{
    (void)user;
    (void)recursive;
    const size_t n = strlen(path);
    for (uint32_t i = 0; i < file_count; i++) {
        const char *f = files[i].path;
        if (strncmp(f, path, n) != 0 || f[n] != '/') continue;
        const char *slash = strchr(f + n + 1, '/');
        if (!directories && !slash) entry(entry_user, f);
        if (directories && slash) { // Each folder once: at the first file in it
            bool first = true;
            for (uint32_t k = 0; k < i && first; k++) {
                first = strncmp(files[k].path, f, (size_t)(slash - f + 1)) != 0;
            }
            if (!first) continue;
            char folder[128];
            snprintf(folder, sizeof folder, "%.*s", (int)(slash - f), f);
            entry(entry_user, folder);
        }
    }
    return PURR_IO_NONE;
}

typedef struct posted_work {
    void (*work)(void *context);
    void *context;
} posted_work;

static posted_work posted[1024];
static uint32_t posted_count;

static bool io_post(void *user, void (*work)(void *context), void *context)
{
    (void)user;
    if (posted_count == sizeof posted / sizeof posted[0]) return false;
    posted[posted_count++] = (posted_work){work, context};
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

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){0};
}

static void check_vault(const Vault *v)
{
    PURR_CHECK(v->found == 2 && v->missing == 1);
    PURR_CHECK(v->sum == 1 + 2 + 3 + 10 + 11);
    PURR_CHECK(v->listed == 2);
    PURR_CHECK(v->refused == 1);
}

PURR_TEST(storage_await_in_a_game_that_hides_state_reaches_players_through_its_state)
{
    PURR_REQUIRE(purr_game_api.stored != NULL && purr_game_api.stored_again != NULL && purr_game_api.client_state != NULL);
    file_count = posted_count = 0;
    purr_loopback *net = purr_loopback_create(3);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02, .jitter = 0.005, .loss = 0.03});
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample, .io = &deferred});
    purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample});
    double t = 0.0;
    purr_session_start(host, NULL, t);
    PURR_CHECK(purr_session_open(host, purr_loopback_endpoint(net, 1)));
    purr_session_join(guest, purr_loopback_endpoint(net, 2), purr_loopback_address(1), t);
    for (int frame = 0; frame < 300; frame++) {
        t += 1.0 / 60.0;
        purr_loopback_set_time(net, t);
        purr_session_update(host, t);
        purr_session_update(guest, t);
        if (frame % 4 == 3) run_posted(); // Answers a few ticks later, as a thread of the files' own gives them
    }
    const purr_world *server = purr_session_server_world(host);
    PURR_REQUIRE(server != NULL && server->Time.tick > 60);
    check_vault(&server->Vault);
    PURR_CHECK(find_file("Purr/store/hidden/a.bin") != NULL && find_file("Purr/store/hidden/b.bin") != NULL);
    // The guest, whose own runs of the tasks never went on: what the server's did is in the state it has
    const purr_session_status joined = purr_session_status_of(guest);
    PURR_CHECK(joined.client.state == PURR_SESSION_CONNECTED);
    const purr_view_worlds seen = purr_session_view(guest);
    PURR_REQUIRE(seen.verified != NULL);
    const purr_world *verified = seen.verified;
    check_vault(&verified->Vault);
    purr_session_destroy(guest);
    purr_session_destroy(host);
    purr_loopback_destroy(net);
}
