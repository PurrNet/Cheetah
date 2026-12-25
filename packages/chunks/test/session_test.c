#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// Chunks in a match played over a network (session.purr): a host, whose own player stands far off, and two guests,
// each sent only the chunks near their viewer and the trees in them. The host keeps the store, in memory here: a
// chunk nobody is near any more is saved as it goes, and loaded back when someone comes near again.

typedef struct kept_file {
    char *path;
    uint8_t *data;
    uint32_t size;
} kept_file;

static kept_file files[256];
static uint32_t file_count;

static kept_file *find_file(const char *path)
{
    for (uint32_t i = 0; i < file_count; i++) {
        if (strcmp(files[i].path, path) == 0) return &files[i];
    }
    return NULL;
}

static bool in_folder(const char *file, const char *folder)
{
    const size_t n = strlen(folder);
    return strncmp(file, folder, n) == 0 && file[n] == '/';
}

static bool io_exists(void *user, const char *path, const bool directory)
{
    (void)user;
    if (!directory) return find_file(path) != NULL;
    for (uint32_t i = 0; i < file_count; i++) {
        if (in_folder(files[i].path, path)) return true;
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
    memcpy(*data, f->data, f->size);
    *size = f->size;
    return PURR_IO_NONE;
}

static bool put_file(const char *path, const uint8_t *data, const uint32_t size)
{
    kept_file *f = find_file(path);
    if (!f) {
        if (file_count == 256) return false;
        f = &files[file_count++];
        f->path = malloc(strlen(path) + 1u);
        strcpy(f->path, path);
        f->data = NULL;
    }
    free(f->data);
    f->data = malloc(size ? size : 1u);
    if (size) memcpy(f->data, data, size);
    f->size = size;
    return true;
}

static purr_io_error io_write(void *user, const char *path, const uint8_t *data, const uint32_t size, const bool append)
{
    (void)user;
    (void)append;
    return put_file(path, data, size) ? PURR_IO_NONE : PURR_IO_OUT_OF_SPACE;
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
    return PURR_IO_NONE;
}

static purr_io_error io_move(void *user, const char *source, const char *destination, const bool overwrite, const bool directory)
{
    (void)user;
    (void)directory;
    kept_file *from = find_file(source);
    if (!from) return PURR_IO_NOT_FOUND;
    if (find_file(destination) && !overwrite) return PURR_IO_ALREADY_EXISTS;
    if (!put_file(destination, from->data, from->size)) return PURR_IO_OUT_OF_SPACE;
    drop_file(find_file(source));
    return PURR_IO_NONE;
}

// A folder's files, or its folders: one level, or all of them under it
static purr_io_error io_list(void *user, const char *path, const bool directories, const bool recursive,
                             const purr_io_entry_fn entry, void *entry_user)
{
    (void)user;
    if (!io_exists(NULL, path, true)) return PURR_IO_NOT_FOUND;
    const size_t n = strlen(path);
    char given[256][256];
    uint32_t given_count = 0;
    for (uint32_t i = 0; i < file_count; i++) {
        const char *f = files[i].path;
        if (!in_folder(f, path)) continue;
        for (const char *slash = strchr(f + n + 1, '/');; slash = strchr(slash + 1, '/')) {
            if (!directories) {
                if (!slash || recursive) entry(entry_user, f);
                break;
            }
            if (!slash) break;
            char folder[256];
            const int length = (int)(slash - f);
            if (length >= 256) return PURR_IO_FAILED;
            memcpy(folder, f, (size_t)length);
            folder[length] = 0;
            bool seen = false;
            for (uint32_t k = 0; k < given_count && !seen; k++) seen = strcmp(given[k], folder) == 0;
            if (!seen && given_count < 256) {
                strcpy(given[given_count++], folder);
                entry(entry_user, folder);
            }
            if (!recursive) break;
        }
    }
    return PURR_IO_NONE;
}

static const purr_io io = {.exists = io_exists, .create = io_create, .read = io_read, .write = io_write, .move = io_move,
                           .remove = io_remove, .list = io_list};

typedef struct sample_state {
    purr_float3 at;
    bool pulse;
} sample_state;

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)tick;
    sample_state *st = user;
    ((Place *)input)->at = st->at;
    ((Place *)input)->pulse = st->pulse;
    st->pulse = false;
}

typedef struct seen {
    int chunks;
    int far; // chunks more than one chunk from (x, z) on either
    int trees;
    int visited; // trees whose chunk was made more than once
} seen;

// What a machine's world holds, around the chunk (x, z)
static seen look(const purr_world *w, const int x, const int z)
{
    seen s = {0};
    for (uint32_t i = 0; w && i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e)) continue;
        if (purr_has_Tree(w, e)) {
            s.trees++;
            s.visited += purr_get_Tree(w, e).visits > 1;
        }
        if (!purr_has_Chunks_Chunk(w, e)) continue;
        const Chunks_Chunk c = purr_get_Chunks_Chunk(w, e);
        s.chunks++;
        s.far += abs(c.at.x - x) > 1 || abs(c.at.z - z) > 1;
    }
    return s;
}

typedef struct match {
    purr_loopback *net;
    purr_session *host, *a, *b;
    purr_local local_a, local_b;
    sample_state host_at, a_at, b_at;
    double t;
} match;

static void pump_local(purr_session *s, purr_local *local)
{
    purr_event_log *ev = purr_session_events(s);
    if (ev && ev->size) {
        purr_local_events(local, ev);
        purr_event_log_clear(ev);
    }
    const purr_world *w = purr_session_world(s);
    if (w) {
        purr_views views = {0};
        purr_frame(w, w, 1.0f, w, w, 1.0f, local, &views);
    }
}

static void frames(match *m, const int n)
{
    for (int i = 0; i < n; i++) {
        m->t += 1.0 / 60.0;
        purr_loopback_set_time(m->net, m->t);
        purr_session_update(m->host, m->t);
        purr_session_update(m->a, m->t);
        purr_session_update(m->b, m->t);
        pump_local(m->a, &m->local_a);
        pump_local(m->b, &m->local_b);
    }
}

static bool sees_walker_at(const purr_world *w, const float x)
{
    for (uint32_t i = 0; w && i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Badge(w, e)
            && purr_get_Transform(w, e).localPosition.x == x) return true;
    }
    return false;
}

// Same public motion, two projections. Walk requires Secret, which only the owner has.
// Separate corrections applied while stopped from the two input changes that prompted them.
static void trace_walk(match *m)
{
    frames(m, 150); // Let the return trip's repairs and burst window expire.
    const purr_client_status a = purr_session_status_of(m->a).client;
    const purr_client_status b = purr_session_status_of(m->b).client;
    m->b_at.at.x = 1001;
    frames(m, 12);
    m->b_at.at.x = 1002; // Still in chunk 62. No loading, unloading, pulse or storage.
    frames(m, 12);
    const purr_client_status moved = purr_session_status_of(m->a).client;
    frames(m, 90);
    const purr_client_status stopped = purr_session_status_of(m->a).client;
    frames(m, 60);
    const purr_client_status observer = purr_session_status_of(m->a).client;
    const purr_client_status owner = purr_session_status_of(m->b).client;
    printf("chunk walk repairs: owner=%u observer moving=%u stopped=%u settled=%u verified advance=%u/%u\n",
           owner.repairs - b.repairs, moved.repairs - a.repairs, stopped.repairs - moved.repairs,
           observer.repairs - stopped.repairs, owner.verified_tick - b.verified_tick, observer.verified_tick - a.verified_tick);
    PURR_CHECK(owner.verified_tick > b.verified_tick + 150u && observer.verified_tick > a.verified_tick + 150u);
    PURR_CHECK(owner.repairs == b.repairs && observer.repairs == stopped.repairs);
    PURR_CHECK(owner.resyncs == 0 && observer.resyncs == 0);
    PURR_CHECK(owner.world_resends == b.world_resends && observer.world_resends == a.world_resends);
    PURR_CHECK(sees_walker_at(purr_session_server_world(m->host), 1002));
    PURR_CHECK(sees_walker_at(purr_session_world(m->a), 1002) && sees_walker_at(purr_session_world(m->b), 1002));
}

PURR_TEST(chunks_in_a_session_each_guest_gets_only_its_chunks_saved_and_loaded_back)
{
    PURR_REQUIRE(purr_game_api.stored != NULL);
    // 16 m chunks: the host's player at chunk (300, 300), A at (0, 0), B at (62, 0)
    match m = {.host_at = {.at = {4800, 0, 4800}}, .a_at = {.at = {8, 0, 8}}, .b_at = {.at = {1000, 0, 8}}};
    purr_local_init(&m.local_a);
    purr_local_init(&m.local_b);
    m.net = purr_loopback_create(3);
    m.host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample, .user = &m.host_at, .io = &io});
    m.a = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample, .user = &m.a_at});
    m.b = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample, .user = &m.b_at});
    purr_session_events(m.a);
    purr_session_events(m.b);
    purr_session_start(m.host, NULL, m.t);
    PURR_REQUIRE(purr_session_open(m.host, purr_loopback_endpoint(m.net, 1)));
    purr_session_join(m.a, purr_loopback_endpoint(m.net, 2), purr_loopback_address(1), m.t);
    purr_session_join(m.b, purr_loopback_endpoint(m.net, 3), purr_loopback_address(1), m.t);
    frames(&m, 120);
    PURR_REQUIRE(purr_session_status_of(m.a).client.state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(purr_session_status_of(m.b).client.state == PURR_SESSION_CONNECTED);

    // Three players apart: the server has their 27 chunks and trees, each guest its own 9
    const purr_world *server = purr_session_server_world(m.host);
    seen all = look(server, 0, 0);
    PURR_CHECK(all.chunks == 27 && all.trees == 27 && server->Tally.loads == 27 && server->Tally.found == 0);
    seen a = look(purr_session_world(m.a), 0, 0), b = look(purr_session_world(m.b), 62, 0);
    PURR_CHECK(a.chunks == 9 && a.far == 0 && a.trees == 9);
    PURR_CHECK(b.chunks == 9 && b.far == 0 && b.trees == 9);
    // Targeted & [Shown] events on hidden chunks must never leak to the other guest
    PURR_CHECK(m.local_a.Heard.verifiedTreePing == 9 && m.local_a.Heard.verifiedShownTree == 9);
    PURR_CHECK(m.local_b.Heard.verifiedTreePing == 9 && m.local_b.Heard.verifiedShownTree == 9);

    // B walks over beside A (chunk 1, 0) AND triggers an input-driven GlobalPulse during active chunk repair_stream!
    m.b_at.at = (purr_float3){24, 0, 8};
    frames(&m, 3);
    m.b_at.pulse = true;
    frames(&m, 117);
    server = purr_session_server_world(m.host);
    all = look(server, 0, 0);
    PURR_CHECK(server->Tally.saves == 9 && server->Tally.loads == 30 && all.chunks == 21 && all.trees == 21);
    a = look(purr_session_world(m.a), 0, 0);
    b = look(purr_session_world(m.b), 1, 0);
    PURR_CHECK(a.chunks == 9 && a.far == 0 && b.chunks == 9 && b.far == 0 && b.trees == 9);
    PURR_CHECK(file_count == 9);
    // B must receive BOTH predicted AND verified GlobalPulse even during active chunk streaming / multi-tick repairs,
    // and A must hear B's GlobalPulse too (and only the 3 new shared trees for B, never A's 6 earlier trees)!
    PURR_CHECK(m.local_b.Heard.predictedPulse == 7 && m.local_b.Heard.verifiedPulse == 7);
    PURR_CHECK(m.local_a.Heard.verifiedPulse == 7);
    // Verified Changed<...> fires on remote clients for visible components (Badge) and NEVER leaks hidden components (Secret)!
    PURR_CHECK(m.local_b.Heard.verifiedVisibleChanges == 1 && m.local_b.Heard.verifiedSecretChanges == 1);
    PURR_CHECK(m.local_a.Heard.verifiedVisibleChanges == 1 && m.local_a.Heard.verifiedSecretChanges == 0);
    PURR_CHECK(m.local_b.Heard.verifiedTreePing == 12 && m.local_b.Heard.verifiedShownTree == 12);
    PURR_CHECK(m.local_a.Heard.verifiedTreePing == 9 && m.local_a.Heard.verifiedShownTree == 9);

    // ...and back: its nine come back from the store, their trees made a second time
    m.b_at.at = (purr_float3){1000, 0, 8};
    frames(&m, 120);
    server = purr_session_server_world(m.host);
    PURR_CHECK(server->Tally.found == 9 && server->Tally.saves == 12);
    b = look(purr_session_world(m.b), 62, 0);
    PURR_CHECK(b.chunks == 9 && b.far == 0 && b.trees == 9 && b.visited == 9);
    a = look(purr_session_world(m.a), 0, 0);
    PURR_CHECK(a.chunks == 9 && a.far == 0 && a.visited == 0);
    // B hears its 9 re-loaded trees (visits = 2 each -> +18), while A's stays at 9 (zero leakage!)
    PURR_CHECK(m.local_b.Heard.verifiedTreePing == 30 && m.local_b.Heard.verifiedShownTree == 30);
    PURR_CHECK(m.local_a.Heard.verifiedTreePing == 9 && m.local_a.Heard.verifiedShownTree == 9);
    const purr_session_status status = purr_session_status_of(m.b);
    PURR_CHECK(status.client.state == PURR_SESSION_CONNECTED && status.client.resyncs == 0);
    trace_walk(&m);

    purr_session_destroy(m.b);
    purr_session_destroy(m.a);
    purr_session_destroy(m.host);
    purr_local_free(&m.local_b);
    purr_local_free(&m.local_a);
    purr_loopback_destroy(m.net);
    while (file_count) drop_file(&files[0]);
}
