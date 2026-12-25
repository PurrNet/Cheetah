// The engine's folder in the persistent root (PURR_IO_ENGINE_FOLDER, purr/io.h): the game's File and Directory
// calls refuse it however the path is written, and a provider is never asked; names merely like it are the game's.

#include <string.h>

#include "purr/io.h"
#include "purr/storage.h"
#include "purr_test.h"

static purr_str text(const char *value) { return purr_str_from_cstr(value); }

static bool in(const purr_io *io, const char *path) { return purr_io_engine_path(io, text(path), false); }
static bool above(const purr_io *io, const char *path) { return purr_io_engine_path(io, text(path), true); }

PURR_TEST(io_engine_folder_paths_however_written)
{
    // As a native Windows provider gives its root: '/', with a drive
    const purr_io windows = {.persistent_data_path = "C:/Users/Me/AppData/LocalLow/com.studio.game"};
    PURR_CHECK(strcmp(PURR_STORAGE_FOLDER, "Purr/store") == 0);
    PURR_CHECK(in(&windows, "Purr"));
    PURR_CHECK(in(&windows, "Purr/"));
    PURR_CHECK(in(&windows, "Purr/store/chunks/0.bin"));
    PURR_CHECK(in(&windows, "Purr\\store\\chunks\\0.bin"));
    PURR_CHECK(in(&windows, "purr/STORE/x.bin"));
    PURR_CHECK(in(&windows, "PURR"));
    PURR_CHECK(in(&windows, "./Purr/./store"));
    PURR_CHECK(in(&windows, "saves//../Purr/x"));
    PURR_CHECK(in(&windows, "a/b/../../Purr/x"));
    PURR_CHECK(in(&windows, "../com.studio.game/Purr/store/x.bin")); // Out of the root and back in
    PURR_CHECK(in(&windows, "../COM.Studio.Game/purr/x"));
    PURR_CHECK(in(&windows, "Purr./x"));   // Windows drops a name's trailing dots and spaces
    PURR_CHECK(in(&windows, "Purr . /x"));
    PURR_CHECK(in(&windows, "Purr:stream")); // An NTFS stream of the folder
    PURR_CHECK(in(&windows, "Purr/.../x"));
    PURR_CHECK(in(&windows, "C:/Users/Me/AppData/LocalLow/com.studio.game/Purr/store/a.bin"));
    PURR_CHECK(in(&windows, "c:\\users\\me\\appdata\\locallow\\COM.STUDIO.GAME\\PURR\\store"));
    PURR_CHECK(in(&windows, "C:\\Users\\Me\\AppData\\LocalLow\\com.studio.game\\x\\..\\Purr"));
    PURR_CHECK(in(&windows, "\\\\?\\C:\\Users\\Me\\AppData\\LocalLow\\com.studio.game\\Purr\\store"));
    PURR_CHECK(in(&windows, "\\\\.\\C:\\Users\\Me\\AppData\\LocalLow\\com.studio.game\\Purr"));
    PURR_CHECK(in(&windows, "/Users/Me/AppData/LocalLow/com.studio.game/Purr/x")); // The process's drive
    PURR_CHECK(in(&windows, "Purr/store/../../Purr"));
    // The game's: other names, and a Purr folder that isn't the root's
    PURR_CHECK(!in(&windows, "Purr2/x.txt"));
    PURR_CHECK(!in(&windows, "purr-notes.txt"));
    PURR_CHECK(!in(&windows, "Purrd/x"));
    PURR_CHECK(!in(&windows, "Ti de/x"));
    PURR_CHECK(!in(&windows, ".Purr/x"));
    PURR_CHECK(!in(&windows, "saves/Purr/x"));
    PURR_CHECK(!in(&windows, "saves/Purr.txt"));
    PURR_CHECK(!in(&windows, "Purr/.."));
    PURR_CHECK(!in(&windows, "Purr/store/../../saves/a.txt"));
    PURR_CHECK(!in(&windows, "C:/Users/Me/AppData/LocalLow/other.game/Purr/x"));
    PURR_CHECK(!in(&windows, "D:/Purr/x"));
    PURR_CHECK(!in(&windows, "save.txt"));
    PURR_CHECK(!in(&windows, ""));
    // The folders it's in: a move or a delete of them takes it along
    PURR_CHECK(above(&windows, "."));
    PURR_CHECK(above(&windows, "Purr/.."));
    PURR_CHECK(above(&windows, "C:/Users/Me/AppData/LocalLow/com.studio.game"));
    PURR_CHECK(above(&windows, "C:/Users/Me/AppData/LocalLow/com.studio.game/"));
    PURR_CHECK(above(&windows, ".."));
    PURR_CHECK(above(&windows, "C:/Users"));
    PURR_CHECK(above(&windows, "C:/"));
    PURR_CHECK(above(&windows, "Purr/store"));
    PURR_CHECK(!above(&windows, "saves"));
    PURR_CHECK(!above(&windows, "C:/Users/Me/AppData/LocalLow/com.studio.game2"));
    PURR_CHECK(!above(&windows, "D:/"));

    // A system's without drives, and a page's virtual root
    const purr_io posix = {.persistent_data_path = "/home/me/.local/share/game"};
    PURR_CHECK(in(&posix, "Purr/store/x.bin") && in(&posix, "/home/me/.local/share/game/purr"));
    PURR_CHECK(in(&posix, "/home/me//./.local/share/game/x/../Purr/store"));
    PURR_CHECK(!in(&posix, "/home/me/.local/share/game2/Purr") && !in(&posix, "/Purr"));
    PURR_CHECK(above(&posix, "/") && above(&posix, "/home") && !above(&posix, "/home/other"));
    const purr_io page = {.persistent_data_path = "/persistent/dev.purrnet.game"};
    PURR_CHECK(in(&page, "Purr") && in(&page, "/persistent/dev.purrnet.game/PURR/store/k.bin") && !in(&page, "Purr2"));

    // No root: a relative path is still the root's, and an absolute one is nobody's
    const purr_io none = {0};
    PURR_CHECK(in(&none, "Purr/x") && !in(&none, "/Purr/x"));
    PURR_CHECK(!in(NULL, "/x") && in(NULL, "Purr"));
}

// A provider that counts what it was asked, and lists a root with the engine's folder in it.
static int asked;
static const char *const listed[] = {
    "/r/a.txt", "/r/Purr", "/r/Purr/store", "/r/Purr/store/k.bin", "/r/Purr2", "/r/Purr2/b.txt", "/r/purr-notes.txt",
};

static bool fake_exists(void *user, const char *path, const bool directory)
{
    (void)user, (void)path, (void)directory;
    asked++;
    return true;
}
static purr_io_error fake_create(void *user, const char *path, const bool directory)
{
    (void)user, (void)path, (void)directory;
    asked++;
    return PURR_IO_NONE;
}
static purr_io_error fake_read(void *user, const char *path, uint8_t **data, uint32_t *size)
{
    (void)user, (void)path;
    asked++;
    *data = NULL;
    *size = 0;
    return PURR_IO_NONE;
}
static purr_io_error fake_write(void *user, const char *path, const uint8_t *data, const uint32_t size, const bool append)
{
    (void)user, (void)path, (void)data, (void)size, (void)append;
    asked++;
    return PURR_IO_NONE;
}
static purr_io_error fake_copy(void *user, const char *source, const char *destination, const bool overwrite)
{
    (void)user, (void)source, (void)destination, (void)overwrite;
    asked++;
    return PURR_IO_NONE;
}
static purr_io_error fake_move(void *user, const char *source, const char *destination, const bool overwrite,
                               const bool directory)
{
    (void)user, (void)source, (void)destination, (void)overwrite, (void)directory;
    asked++;
    return PURR_IO_NONE;
}
static purr_io_error fake_remove(void *user, const char *path, const bool directory, const bool recursive)
{
    (void)user, (void)path, (void)directory, (void)recursive;
    asked++;
    return PURR_IO_NONE;
}
static purr_io_error fake_list(void *user, const char *path, const bool directories, const bool recursive,
                               const purr_io_entry_fn entry, void *entry_user)
{
    (void)user, (void)path, (void)directories, (void)recursive;
    asked++;
    for (size_t i = 0; i < sizeof listed / sizeof listed[0]; i++) entry(entry_user, listed[i]);
    return PURR_IO_NONE;
}

static bool lists(const purr_io_list_result r, const char *const *expected, const int32_t count)
{
    if (!r.ok || purr_list_count(r.value) != count) return false;
    for (int32_t i = 0; i < count; i++) {
        if (!purr_str_eq(purr_text_view(*(const purr_text *)purr_list_at(r.value, i, sizeof(purr_text))), text(expected[i]))) {
            return false;
        }
    }
    return true;
}

PURR_TEST(io_engine_folder_refused_to_the_games_calls)
{
    const uint64_t mark = purr_scratch_mark();
    const purr_io io = {.persistent_data_path = "/r", .exists = fake_exists, .create = fake_create, .read = fake_read,
                        .write = fake_write, .copy = fake_copy, .move = fake_move, .remove = fake_remove, .list = fake_list};
    const purr_io *p = &io;
    asked = 0;
    const purr_str store = text("Purr/store/k.bin"), mine = text("saves/a.txt");
    PURR_CHECK(!purr_file_exists(p, store) && !purr_directory_exists(p, text("purr")));
    PURR_CHECK(purr_file_create(p, store).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_file_read_all_text(p, store).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_file_read_all_bytes(p, text("Purr\\store\\k.bin")).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_file_write_all_text(p, text("/r/x/../PURR/store/k.bin"), text("x")).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_file_append_all_text(p, store, text("x")).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_file_write_all_bytes(p, store, (purr_list){0}).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_file_copy(p, store, mine, true).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_file_copy(p, mine, store, true).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_file_move(p, store, mine, true).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_file_move(p, mine, store, true).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_file_delete(p, store).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_directory_create_directory(p, text("Purr/mine")).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_directory_get_files(p, text("Purr"), true).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_directory_get_directories(p, text("purr/store"), false).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_directory_delete(p, text("Purr"), true).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_directory_move(p, text("Purr"), text("old")).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_directory_move(p, text("saves"), text("Purr/saves")).error == PURR_IO_ACCESS_DENIED);
    // The folders it's in: deleting or moving one would take the store along
    PURR_CHECK(purr_directory_delete(p, text("/r"), true).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_directory_delete(p, text("."), false).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_directory_move(p, text("/r"), text("/elsewhere")).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(asked == 0); // Not one reached the provider
    // An invalid path is still that first
    const char nul[] = {'P', 'u', 'r', 'r', 0, 'x'};
    PURR_CHECK(purr_file_create(p, (purr_str){nul, 6, 6}).error == PURR_IO_INVALID_PATH);

    // The game's own, similar names among them
    PURR_CHECK(purr_file_exists(p, mine) && purr_file_exists(p, text("Purr2/x")) && asked == 2);
    PURR_CHECK(purr_file_write_all_text(p, text("Purr2/x.txt"), text("x")).ok);
    PURR_CHECK(purr_file_write_all_text(p, text("purr-notes.txt"), text("x")).ok);
    PURR_CHECK(purr_file_write_all_text(p, text("saves/Purr/x.txt"), text("x")).ok);
    PURR_CHECK(purr_file_move(p, text("Purr2/x.txt"), text("Purrd.txt"), false).ok);
    PURR_CHECK(purr_directory_delete(p, text("saves"), true).ok && purr_directory_move(p, text("a"), text("b")).ok);
    PURR_CHECK(purr_file_delete(p, text("/r")).ok); // A file's delete can't take a folder along
    // A listing of the root has the engine's folder by its name, and nothing in it
    static const char *const kept[] = {"/r/Purr", "/r/Purr2", "/r/Purr2/b.txt", "/r/a.txt", "/r/purr-notes.txt"};
    PURR_CHECK(lists(purr_directory_get_files(p, text("/r"), true), kept, 5));
    PURR_CHECK(lists(purr_directory_get_files(p, text(""), true), NULL, 0) == false); // An empty path is invalid
    // One that isn't above it is as the provider gave it, sorted
    static const char *const all[] = {"/r/Purr", "/r/Purr/store", "/r/Purr/store/k.bin", "/r/Purr2", "/r/Purr2/b.txt",
                                      "/r/a.txt", "/r/purr-notes.txt"};
    PURR_CHECK(lists(purr_directory_get_files(p, text("saves"), false), all, 7));
    purr_scratch_reset(mark);
}
