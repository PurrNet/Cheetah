#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

typedef struct files {
    uint8_t text[64], binary[64];
    uint32_t text_size, binary_size;
    int polls, writes, forgotten, begins;
    bool copy_overwrite, move_overwrite;
    bool active;
    purr_io_error flush_error;
} files;

static purr_io_error create(void *user, const char *path, bool directory)
{
    (void)user; (void)path; (void)directory;
    return PURR_IO_NONE;
}

static purr_io_error write_file(void *user, const char *path, const uint8_t *data, uint32_t size, bool append)
{
    files *f = user;
    const bool binary = strstr(path, ".bin") != NULL;
    uint8_t *out = binary ? f->binary : f->text;
    uint32_t *length = binary ? &f->binary_size : &f->text_size;
    if (!append) *length = 0;
    if (size > 64 - *length) return PURR_IO_OUT_OF_SPACE;
    memcpy(out + *length, data, size);
    *length += size;
    f->writes++;
    return PURR_IO_NONE;
}

static purr_io_error read_file(void *user, const char *path, uint8_t **data, uint32_t *size)
{
    files *f = user;
    if (strcmp(path, "missing") == 0) return PURR_IO_NOT_FOUND;
    const bool binary = strstr(path, ".bin") != NULL;
    *size = binary ? f->binary_size : f->text_size;
    *data = malloc(*size);
    if (*size) memcpy(*data, binary ? f->binary : f->text, *size);
    return PURR_IO_NONE;
}

static purr_io_error copy_file(void *user, const char *source, const char *destination, bool overwrite)
{
    (void)source; (void)destination;
    ((files *)user)->copy_overwrite = overwrite;
    return PURR_IO_NONE;
}

static purr_io_error move_file(void *user, const char *source, const char *destination, bool overwrite, bool directory)
{
    (void)source; (void)destination;
    if (!directory) ((files *)user)->move_overwrite = overwrite;
    return PURR_IO_NONE;
}

static purr_io_error remove_file(void *user, const char *path, bool directory, bool recursive)
{
    (void)user; (void)path; (void)directory; (void)recursive;
    return PURR_IO_NONE;
}

static purr_io_error list(void *user, const char *path, bool directories, bool recursive,
                          purr_io_entry_fn entry, void *entry_user)
{
    (void)user; (void)path; (void)recursive;
    if (!directories) {
        entry(entry_user, "saves/save.txt");
        entry(entry_user, "saves/save.bin");
    }
    return PURR_IO_NONE;
}

static uint32_t flush_begin(void *user)
{
    ((files *)user)->polls = 0;
    ((files *)user)->begins++;
    ((files *)user)->active = true;
    return 42;
}

static bool flush_poll(void *user, uint32_t ticket, purr_io_error *error)
{
    files *f = user;
    if (ticket != 42 || !f->active) { *error = PURR_IO_FAILED; return true; }
    if (++f->polls < 3) return false;
    *error = f->flush_error;
    f->active = false;
    return true;
}

static void flush_forget(void *user, uint32_t ticket)
{
    if (ticket == 42) { ((files *)user)->forgotten++; ((files *)user)->active = false; }
}

static purr_io provider(files *f)
{
    return (purr_io){.user = f, .persistent_data_path = "saves", .temporary_cache_path = "cache",
        .create = create, .read = read_file, .write = write_file, .copy = copy_file, .move = move_file,
        .remove = remove_file, .list = list, .flush_begin = flush_begin, .flush_poll = flush_poll,
        .flush_forget = flush_forget};
}

static bool text_is(purr_local *local, purr_text text, const char *want)
{
    const purr_str value = purr_text_read(&local->heap, text);
    return value.bytes == (int32_t)strlen(want) && memcmp(value.ptr, want, (size_t)value.bytes) == 0;
}

static void frame(purr_local *local)
{
    purr_views views = {0};
    purr_frame(NULL, NULL, 1, NULL, NULL, 1.0f, local, &views);
}

PURR_TEST(io_local_calls_and_async_flush)
{
    files f = {0};
    const purr_io io = provider(&f);
    purr_local local = {0};
    purr_local_set_io(&local, &io);
    purr_local_init(&local);
    PURR_CHECK(local.purr_io == &io);
    PURR_CHECK(purr_uses_io());
    PURR_CHECK(local.Results.wrote && local.Results.missing);
    PURR_CHECK(text_is(&local, local.Results.text, "h\xc3\xa9llo!"));
    PURR_CHECK(text_is(&local, local.Results.fileName, "save.txt"));
    PURR_CHECK(text_is(&local, local.Results.parent, "saves"));
    PURR_CHECK(text_is(&local, local.Results.extension, ".txt"));
    PURR_CHECK(purr_list_read_count(&local.heap, local.Results.bytes) == 3);
    purr_text_use(NULL, &local.heap);
    const uint8_t *last = purr_list_read(&local.heap, local.Results.bytes, 2, 1);
    PURR_CHECK(last && *last == 255);
    PURR_CHECK(purr_list_read_count(&local.heap, local.Results.paths) == 2);
    const purr_text *first = purr_list_read(&local.heap, local.Results.paths, 0, sizeof(purr_text));
    PURR_CHECK(first && text_is(&local, *first, "saves/save.bin"));
    PURR_CHECK(!f.copy_overwrite && f.move_overwrite);
    PURR_CHECK(local.Results.saved == 0);
    frame(&local);
    PURR_CHECK(local.Results.saved == 0);
    frame(&local);
    PURR_CHECK(local.Results.saved == 0);
    frame(&local);
    PURR_CHECK(local.Results.saved == 1 && local.Results.after == 17);
    PURR_CHECK(f.forgotten == 1);
    PURR_CHECK(strcmp(purr_game_api.app_id, "tests.purr.io") == 0);
    purr_local_free(&local);
    PURR_CHECK(local.purr_io == &io);
}

PURR_TEST(io_flush_failure_is_typed)
{
    files f = {.flush_error = PURR_IO_OUT_OF_SPACE};
    const purr_io io = provider(&f);
    purr_local local = {0};
    purr_local_set_io(&local, &io);
    purr_local_init(&local);
    frame(&local);
    frame(&local);
    frame(&local);
    PURR_CHECK(local.Results.saved == -IOError_OutOfSpace && local.Results.after == 17);
    purr_local_free(&local);
}

PURR_TEST(io_cancel_flush_releases_ticket)
{
    files f = {0};
    const purr_io io = provider(&f);
    purr_local local = {0};
    purr_local_set_io(&local, &io);
    purr_local_init(&local);
    PURR_CHECK(f.forgotten == 0);
    purr_local_free(&local);
    PURR_CHECK(f.forgotten == 1);
}

PURR_TEST(io_provider_is_not_saved_and_is_rebound_when_loading)
{
    files f = {0}, other = {0};
    const purr_io io = provider(&f), io2 = provider(&other);
    purr_local local = {0}, loaded = {0};
    purr_local_set_io(&local, &io);
    purr_local_init(&local);
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *data = malloc(size);
    PURR_CHECK(purr_local_pack(&local, data, size) == size);
    const purr_io *packed = (const purr_io *)(uintptr_t)1;
    memcpy(&packed, data + offsetof(purr_local, purr_io), sizeof packed);
    PURR_CHECK(packed == NULL);
    purr_local_set_io(&loaded, &io2);
    PURR_CHECK(purr_local_unpack(&loaded, data, size));
    PURR_CHECK(loaded.purr_io == &io2);
    frame(&loaded);
    frame(&loaded);
    frame(&loaded);
    frame(&loaded);
    PURR_CHECK(other.begins == 1 && loaded.Results.saved == 1);
    purr_local_free(&loaded);
    purr_local_free(&local);
    free(data);
}

PURR_TEST(io_restoring_in_place_restarts_a_canceled_flush)
{
    files f = {0};
    const purr_io io = provider(&f);
    purr_local local = {0};
    purr_local_set_io(&local, &io);
    purr_local_init(&local);
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *data = malloc(size);
    PURR_CHECK(purr_local_pack(&local, data, size) == size);
    PURR_CHECK(purr_local_unpack(&local, data, size));
    PURR_CHECK(f.forgotten == 1 && f.begins == 1);
    for (int i = 0; i < 4; i++) frame(&local);
    PURR_CHECK(f.begins == 2 && local.Results.saved == 1);
    purr_local_free(&local);
    free(data);
}

PURR_TEST(io_hot_reload_rebind_cancels_and_restarts_flush)
{
    files f = {0};
    const purr_io io = provider(&f);
    purr_local local = {0};
    purr_local_set_io(&local, &io);
    purr_local_init(&local);
    purr_local_rebind_resources(&local, true);
    PURR_CHECK(f.forgotten == 1 && f.begins == 1);
    for (int i = 0; i < 4; i++) frame(&local);
    PURR_CHECK(f.begins == 2 && local.Results.saved == 1);
    purr_local_free(&local);
}

PURR_TEST(io_failed_unpack_does_not_cancel_source_ticket)
{
    files f = {0};
    const purr_io io = provider(&f);
    purr_local local = {0}, loaded = {0};
    purr_local_set_io(&local, &io);
    purr_local_init(&local);
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *data = malloc(size);
    PURR_CHECK(purr_local_pack(&local, data, size) == size);
    purr_local_set_io(&loaded, &io);
    PURR_CHECK(!purr_local_unpack(&loaded, data, size - 1));
    PURR_CHECK(f.active && f.forgotten == 0);
    for (int i = 0; i < 4; i++) frame(&local);
    PURR_CHECK(local.Results.saved == 1);
    purr_local_free(&loaded);
    purr_local_free(&local);
    free(data);
}
