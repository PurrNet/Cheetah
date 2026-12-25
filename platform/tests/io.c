#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "purr/platform.h"
#include "purr/storage.h"
#include "purr_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sched.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static purr_str text(const char *value) { return purr_str_from_cstr(value); }
static purr_str path(const purr_str root, const char *name) { return purr_path_combine(root, text(name)); }

static bool contents(const purr_io *io, const purr_str name, const char *expected)
{
    const purr_io_text_result read = purr_file_read_all_text(io, name);
    return read.ok && purr_str_eq(read.value, text(expected));
}

static purr_io_error finish_flush(const purr_io *io, const uint32_t ticket)
{
    purr_io_error error = PURR_IO_FAILED;
    while (!purr_storage_flush_poll(io, ticket, &error)) {
#ifdef _WIN32
        SwitchToThread();
#else
        sched_yield();
#endif
    }
    return error;
}

PURR_TEST(io_native_files_and_directories)
{
    const uint64_t mark = purr_scratch_mark();
    const purr_io *io = purr_platform_io_init("dev.purrnet.io.tests", NULL);
    PURR_REQUIRE(io && io->persistent_data_path[0] && io->temporary_cache_path[0]);
    char folder[80];
#ifdef _WIN32
    snprintf(folder, sizeof folder, "native-test-%lu", (unsigned long)GetCurrentProcessId());
#else
    snprintf(folder, sizeof folder, "native-test-%ld", (long)getpid());
#endif
    const purr_str root = path(purr_application_temporary_cache_path(io), folder);
    if (purr_directory_exists(io, root)) PURR_REQUIRE(purr_directory_delete(io, root, true).ok);
    PURR_REQUIRE(purr_directory_create_directory(io, path(root, "nested/deeper")).ok);
    PURR_CHECK(purr_directory_exists(io, root));
    PURR_CHECK(!purr_file_exists(io, root));
    const purr_str first = path(root, "z-Ã©ð.txt"), empty = path(root, "empty.txt");
    PURR_REQUIRE(purr_file_create(io, empty).ok);
    PURR_CHECK(contents(io, empty, ""));
    PURR_CHECK(!purr_file_read_all_text(io, path(root, "absent.txt")).ok);
    PURR_CHECK(purr_file_read_all_text(io, path(root, "absent.txt")).error == PURR_IO_NOT_FOUND);
    PURR_REQUIRE(purr_file_write_all_text(io, first, text("hello ð")).ok);
    PURR_CHECK(contents(io, first, "hello ð"));
    PURR_REQUIRE(purr_file_append_all_text(io, first, text("\nworld")).ok);
    PURR_CHECK(contents(io, first, "hello ð\nworld"));
    PURR_REQUIRE(purr_file_create(io, first).ok);
    PURR_CHECK(contents(io, first, ""));
    PURR_CHECK(purr_file_write_all_text(io, path(root, "missing/file"), text("no")).error == PURR_IO_NOT_FOUND);
    const purr_str copied = path(root, "copied.txt");
    PURR_REQUIRE(purr_file_write_all_text(io, first, text("source")).ok);
    PURR_REQUIRE(purr_file_copy(io, first, copied, false).ok);
    PURR_CHECK(contents(io, copied, "source"));
    PURR_CHECK(purr_file_copy(io, first, copied, false).error == PURR_IO_ALREADY_EXISTS);
    PURR_REQUIRE(purr_file_write_all_text(io, first, text("changed")).ok);
    PURR_REQUIRE(purr_file_copy(io, first, copied, true).ok);
    PURR_CHECK(contents(io, copied, "changed"));
    PURR_CHECK(!purr_file_copy(io, first, first, true).ok);
    PURR_CHECK(contents(io, first, "changed"));
    const purr_str moved = path(root, "moved.txt");
    PURR_REQUIRE(purr_file_move(io, copied, moved, false).ok);
    PURR_CHECK(!purr_file_exists(io, copied) && purr_file_exists(io, moved));
    PURR_REQUIRE(purr_file_write_all_text(io, first, text("move source")).ok);
    PURR_CHECK(purr_file_move(io, first, moved, false).error == PURR_IO_ALREADY_EXISTS);
    PURR_CHECK(contents(io, first, "move source") && contents(io, moved, "changed"));
    PURR_REQUIRE(purr_file_move(io, first, moved, true).ok);
    PURR_CHECK(!purr_file_exists(io, first) && contents(io, moved, "move source"));
    PURR_CHECK(purr_directory_delete(io, root, false).error == PURR_IO_DIRECTORY_NOT_EMPTY);
    PURR_CHECK(purr_directory_get_files(io, moved, false).error == PURR_IO_NOT_DIRECTORY);

    purr_list bytes = {0};
    for (int32_t i = 0; i < 50000; i++) *(uint8_t *)purr_list_add(&bytes, 1, PURR_IN_SCRATCH) = (uint8_t)(i * 7);
    const purr_str binary = path(root, "nested/deeper/a.bin");
    PURR_REQUIRE(purr_file_write_all_bytes(io, binary, bytes).ok);
    const purr_io_list_result read = purr_file_read_all_bytes(io, binary);
    PURR_REQUIRE(read.ok && purr_list_count(read.value) == 50000);
    for (int32_t i = 0; i < 50000; i++) PURR_CHECK(*(const uint8_t *)purr_list_at(read.value, i, 1) == (uint8_t)(i * 7));
    PURR_CHECK(purr_file_read_all_text(io, binary).error == PURR_IO_INVALID_DATA);
    purr_list invalid_utf8 = {0};
    *(uint8_t *)purr_list_add(&invalid_utf8, 1, PURR_IN_SCRATCH) = 0xC0;
    *(uint8_t *)purr_list_add(&invalid_utf8, 1, PURR_IN_SCRATCH) = 0x80;
    PURR_REQUIRE(purr_file_write_all_bytes(io, path(root, "invalid.bin"), invalid_utf8).ok);
    PURR_CHECK(purr_file_read_all_text(io, path(root, "invalid.bin")).error == PURR_IO_INVALID_DATA);
    const char nul_path[] = {'x', 0, 'y', 0};
    const purr_str bad = {nul_path, 3, 3};
    PURR_CHECK(purr_file_create(io, bad).error == PURR_IO_INVALID_PATH);
    PURR_CHECK(!purr_file_exists(io, bad));
    PURR_CHECK(purr_file_write_all_text(io, moved, (purr_str){"\xED\xA0\x80", 3, 1}).error == PURR_IO_INVALID_DATA);

    const purr_io_list_result files = purr_directory_get_files(io, root, false);
    PURR_REQUIRE(files.ok && purr_list_count(files.value) == 3);
    PURR_CHECK(purr_str_eq(purr_text_view(*(const purr_text *)purr_list_at(files.value, 0, sizeof(purr_text))), empty));
    const purr_io_list_result all = purr_directory_get_files(io, root, true);
    PURR_CHECK(all.ok && purr_list_count(all.value) == 4);
    const purr_io_list_result dirs = purr_directory_get_directories(io, root, true);
    PURR_CHECK(dirs.ok && purr_list_count(dirs.value) == 2);
    PURR_REQUIRE(purr_directory_move(io, path(root, "./nested"), path(root, "renamed")).ok);
    PURR_CHECK(purr_file_exists(io, path(root, "renamed/deeper/a.bin")));
    PURR_CHECK(purr_directory_move(io, path(root, "renamed"), root).error == PURR_IO_ALREADY_EXISTS);
    PURR_CHECK(purr_file_exists(io, path(root, "renamed/deeper/a.bin")) && purr_directory_exists(io, root));
    PURR_CHECK(purr_platform_io_init("dev.purrnet.io.tests", NULL) == io && purr_file_exists(io, moved));
    const uint32_t ticket = purr_storage_flush_begin(io);
    // Writes made while an earlier snapshot flushes stay dirty for the next
    // flush. Both tickets complete independently and carry their results.
    PURR_REQUIRE(purr_file_write_all_text(io, moved, text("after begin")).ok);
    const uint32_t later = purr_storage_flush_begin(io);
    PURR_CHECK(ticket && later && ticket != later);
    PURR_CHECK(finish_flush(io, ticket) == PURR_IO_NONE);
    PURR_CHECK(finish_flush(io, later) == PURR_IO_NONE);
    purr_storage_flush_forget(io, purr_storage_flush_begin(io));
    PURR_REQUIRE(purr_directory_delete(io, root, true).ok);
    PURR_CHECK(!purr_directory_exists(io, root));
    PURR_CHECK(purr_file_delete(io, moved).ok);
    PURR_CHECK(purr_directory_delete(io, root, true).error == PURR_IO_NOT_FOUND);
    purr_scratch_reset(mark);
}

PURR_TEST(io_native_data_directory_override)
{
    const uint64_t mark = purr_scratch_mark();
    const purr_io *io = purr_platform_io_init("dev.purrnet.io.tests", NULL);
    char folder[80];
#ifdef _WIN32
    snprintf(folder, sizeof folder, "data-directory-%lu", (unsigned long)GetCurrentProcessId());
#else
    snprintf(folder, sizeof folder, "data-directory-%ld", (long)getpid());
#endif
    const purr_str root = path(purr_application_temporary_cache_path(io), folder);
    PURR_REQUIRE(purr_directory_create_directory(io, root).ok);
    const purr_str first = path(root, "first/child");
    const purr_str second = path(root, "second");
    io = purr_platform_io_init("dev.purrnet.io.tests", purr_str_c(first));
    PURR_CHECK(purr_str_eq(purr_application_persistent_data_path(io), first));
    PURR_REQUIRE(purr_file_write_all_text(io, text("save.txt"), text("first")).ok);
    const uint32_t flush = purr_storage_flush_begin(io);
    PURR_CHECK(purr_platform_io_init("dev.purrnet.io.tests", purr_str_c(first)) == io);
    PURR_CHECK(finish_flush(io, flush) == PURR_IO_NONE); // Reload keeps pending storage work.
    PURR_CHECK(contents(io, path(first, "save.txt"), "first"));

    io = purr_platform_io_init("dev.purrnet.io.tests", purr_str_c(second));
    PURR_CHECK(!purr_file_exists(io, text("save.txt")));
    PURR_REQUIRE(purr_file_write_all_text(io, text("save.txt"), text("second")).ok);
    PURR_CHECK(contents(io, path(first, "save.txt"), "first"));
    PURR_CHECK(contents(io, path(second, "save.txt"), "second"));
    PURR_CHECK(finish_flush(io, purr_storage_flush_begin(io)) == PURR_IO_NONE);

    // An unusable override never falls back to the player's actual saves.
    io = purr_platform_io_init("dev.purrnet.io.tests", purr_str_c(path(second, "save.txt")));
    PURR_CHECK(!purr_file_write_all_text(io, text("must-not-exist.txt"), text("bad root")).ok);
    io = purr_platform_io_init("dev.purrnet.io.tests", purr_str_c(first));
    PURR_CHECK(contents(io, text("save.txt"), "first"));
    io = purr_platform_io_init("dev.purrnet.io.tests", NULL);
    PURR_CHECK(!purr_str_eq(purr_application_persistent_data_path(io), first));
    PURR_REQUIRE(purr_directory_delete(io, root, true).ok);
    purr_scratch_reset(mark);
}

// The engine's folder, Purr/ in the persistent root, with the store's files in it: the game's calls can't reach them
// however the path is written, its own files with names like it are its, and the store's are as the store left them.
PURR_TEST(io_native_engine_folder_is_the_engines)
{
    const uint64_t mark = purr_scratch_mark();
    const purr_io *io = purr_platform_io_init("dev.purrnet.io.tests", NULL);
    char folder[80];
#ifdef _WIN32
    snprintf(folder, sizeof folder, "engine-folder-%lu", (unsigned long)GetCurrentProcessId());
#else
    snprintf(folder, sizeof folder, "engine-folder-%ld", (long)getpid());
#endif
    const purr_str top = path(purr_application_temporary_cache_path(io), folder);
    if (purr_directory_exists(io, top)) PURR_REQUIRE(purr_directory_delete(io, top, true).ok);
    const purr_str root = path(top, "Game.Root");
    PURR_REQUIRE(purr_directory_create_directory(io, root).ok);
    io = purr_platform_io_init("dev.purrnet.io.tests", purr_str_c(root));
    PURR_REQUIRE(io && purr_str_eq(purr_application_persistent_data_path(io), root));
    // What the store keeps, through the provider as the store writes it
    PURR_REQUIRE(io->create(io->user, PURR_STORAGE_FOLDER "/chunks", true) == PURR_IO_NONE);
    PURR_REQUIRE(io->write(io->user, PURR_STORAGE_FOLDER "/chunks/k.bin", (const uint8_t *)"kept", 4, false) == PURR_IO_NONE);
    PURR_CHECK(io->exists(io->user, "Purr/store/chunks/k.bin", false));

    static const char *const refused[] = {
        "Purr/store/chunks/k.bin", "Purr\\store\\chunks\\k.bin", "PURR/Store/chunks/k.bin", "./Purr/./store/chunks/k.bin",
        "saves/../Purr/store/chunks/k.bin", "../Game.Root/Purr/store/chunks/k.bin", "../game.root/purr/store/chunks/k.bin",
        "Purr./store/chunks/k.bin", "Purr /store/chunks/k.bin",
    };
    for (size_t i = 0; i < sizeof refused / sizeof refused[0]; i++) {
        const purr_str name = text(refused[i]);
        PURR_CHECK(!purr_file_exists(io, name));
        PURR_CHECK(purr_file_read_all_text(io, name).error == PURR_IO_ACCESS_DENIED);
        PURR_CHECK(purr_file_read_all_bytes(io, name).error == PURR_IO_ACCESS_DENIED);
        PURR_CHECK(purr_file_write_all_text(io, name, text("game")).error == PURR_IO_ACCESS_DENIED);
        PURR_CHECK(purr_file_append_all_text(io, name, text("game")).error == PURR_IO_ACCESS_DENIED);
        PURR_CHECK(purr_file_create(io, name).error == PURR_IO_ACCESS_DENIED);
        PURR_CHECK(purr_file_delete(io, name).error == PURR_IO_ACCESS_DENIED);
        PURR_CHECK(purr_file_copy(io, name, text("copy.bin"), true).error == PURR_IO_ACCESS_DENIED);
        PURR_CHECK(purr_file_move(io, name, text("moved.bin"), true).error == PURR_IO_ACCESS_DENIED);
    }
    // Absolute: the root's own path, in another case, and a separator of the other kind
    const purr_str absolute = path(root, "Purr/store/chunks/k.bin");
    PURR_CHECK(purr_file_read_all_text(io, absolute).error == PURR_IO_ACCESS_DENIED);
    char shouted[512];
    snprintf(shouted, sizeof shouted, "%s", purr_str_c(absolute));
    for (char *c = shouted; *c; c++) {
        if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
        else if (*c == '/') *c = '\\';
    }
    PURR_CHECK(purr_file_read_all_bytes(io, text(shouted)).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_file_write_all_text(io, text("note.txt"), text("game")).ok);
    PURR_CHECK(purr_file_copy(io, text("note.txt"), text("Purr/store/chunks/k.bin"), true).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_file_move(io, text("note.txt"), text("purr\\store\\x.bin"), true).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_directory_create_directory(io, text("Purr/mine")).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(!purr_directory_exists(io, text("Purr")) && !purr_directory_exists(io, text("Purr/store")));
    PURR_CHECK(purr_directory_get_files(io, text("Purr"), true).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_directory_delete(io, text("Purr"), true).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_directory_delete(io, text("Purr/store/chunks"), true).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_directory_move(io, text("Purr/store"), text("taken")).error == PURR_IO_ACCESS_DENIED);
    // Nor the folders it's in, whose move or delete would take it along
    PURR_CHECK(purr_directory_delete(io, root, true).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_directory_delete(io, text("."), true).error == PURR_IO_ACCESS_DENIED);
    PURR_CHECK(purr_directory_move(io, root, path(top, "Moved")).error == PURR_IO_ACCESS_DENIED);

    // Names like it are the game's
    PURR_REQUIRE(purr_directory_create_directory(io, text("Purr2")).ok);
    PURR_CHECK(purr_file_write_all_text(io, text("Purr2/x.txt"), text("two")).ok && contents(io, text("Purr2/x.txt"), "two"));
    PURR_CHECK(purr_file_write_all_text(io, text("purr-notes.txt"), text("notes")).ok);
    PURR_REQUIRE(purr_directory_create_directory(io, text("saves/Purr")).ok);
    PURR_CHECK(purr_file_write_all_text(io, text("saves/Purr/slot.txt"), text("slot")).ok);
    PURR_CHECK(purr_directory_delete(io, text("saves"), true).ok);
    // A listing of the root names the engine's folder, and nothing in it
    const purr_io_list_result files = purr_directory_get_files(io, root, true);
    PURR_REQUIRE(files.ok && purr_list_count(files.value) == 3);
    for (int32_t i = 0; i < 3; i++) {
        const purr_str got = purr_text_view(*(const purr_text *)purr_list_at(files.value, i, sizeof(purr_text)));
        PURR_CHECK(!purr_io_engine_path(io, got, false));
    }
    const purr_io_list_result folders = purr_directory_get_directories(io, root, true);
    PURR_REQUIRE(folders.ok && purr_list_count(folders.value) == 2); // Purr, Purr2
    PURR_CHECK(purr_str_eq(purr_text_view(*(const purr_text *)purr_list_at(folders.value, 0, sizeof(purr_text))),
                           path(root, "Purr")));

    // The store's file is as the store left it
    uint8_t *data = NULL;
    uint32_t size = 0;
    PURR_CHECK(io->read(io->user, "Purr/store/chunks/k.bin", &data, &size) == PURR_IO_NONE && size == 4
               && memcmp(data, "kept", 4) == 0);
    free(data);
    PURR_CHECK(finish_flush(io, purr_storage_flush_begin(io)) == PURR_IO_NONE);
    io = purr_platform_io_init("dev.purrnet.io.tests", NULL);
    PURR_REQUIRE(purr_directory_delete(io, top, true).ok);
    purr_scratch_reset(mark);
}

PURR_TEST(io_path_helpers)
{
    const uint64_t mark = purr_scratch_mark();
    PURR_CHECK(purr_str_eq(purr_path_combine(text("a/b/"), text("c.txt")), text("a/b/c.txt")));
    PURR_CHECK(purr_str_eq(purr_path_combine(text("a"), text("/other")), text("/other")));
    PURR_CHECK(purr_str_eq(purr_path_combine(text("C:\\root"), text("next")), text("C:/root/next")));
    PURR_CHECK(purr_str_eq(purr_path_get_file_name(text("a\\b/c.txt")), text("c.txt")));
    PURR_CHECK(purr_str_eq(purr_path_get_directory_name(text("a/b.txt")), text("a")));
    PURR_CHECK(purr_str_eq(purr_path_get_directory_name(text("/file")), text("/")));
    PURR_CHECK(purr_str_eq(purr_path_get_directory_name(text("C:/file")), text("C:/")));
    PURR_CHECK(purr_str_eq(purr_path_get_directory_name(text("file")), text("")));
    PURR_CHECK(purr_str_eq(purr_path_get_directory_name(text("/")), text("")));
    PURR_CHECK(purr_str_eq(purr_path_get_directory_name(text("C:/")), text("")));
    PURR_CHECK(purr_path_get_file_name((purr_str){0}).bytes == 0);
    PURR_CHECK(purr_str_eq(purr_path_get_extension(text("a/b.tar.gz")), text(".gz")));
    PURR_CHECK(purr_str_eq(purr_path_get_extension(text("a.ext/b")), text("")));
    PURR_CHECK(purr_str_eq(purr_path_get_extension(text("file.")), text("")));
    purr_scratch_reset(mark);
}

#ifdef _WIN32
PURR_TEST(io_native_flush_failure_survives_a_forgotten_waiter)
{
    const uint64_t mark = purr_scratch_mark();
    const purr_io *io = purr_platform_io_init("dev.purrnet.io.tests", NULL);
    char name[80];
    snprintf(name, sizeof name, "locked-flush-%lu.txt", (unsigned long)GetCurrentProcessId());
    const purr_str file = path(purr_application_temporary_cache_path(io), name);
    PURR_REQUIRE(purr_file_write_all_text(io, file, text("retained")).ok);
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, purr_str_c(file), -1, NULL, 0);
    PURR_REQUIRE(count > 0);
    wchar_t *wide = purr_scratch_memory((size_t)count * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, purr_str_c(file), -1, wide, count);
    // Deny the flush worker's write handle while still allowing file reads.
    HANDLE held = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    PURR_REQUIRE(held != INVALID_HANDLE_VALUE);
    const uint32_t abandoned = purr_storage_flush_begin(io);
    purr_storage_flush_forget(io, abandoned);
    const uint32_t restored = purr_storage_flush_begin(io);
    PURR_CHECK(finish_flush(io, restored) == PURR_IO_ACCESS_DENIED);
    CloseHandle(held);
    PURR_CHECK(finish_flush(io, purr_storage_flush_begin(io)) == PURR_IO_NONE);
    PURR_CHECK(contents(io, file, "retained"));
    PURR_REQUIRE(purr_file_delete(io, file).ok);
    purr_scratch_reset(mark);
}
#endif

#ifndef _WIN32
PURR_TEST(io_recursive_delete_does_not_follow_directory_links)
{
    const uint64_t mark = purr_scratch_mark();
    const purr_io *io = purr_platform_io_init("dev.purrnet.io.tests", NULL);
    char folder[80];
    snprintf(folder, sizeof folder, "links-test-%ld", (long)getpid());
    const purr_str root = path(purr_application_temporary_cache_path(io), folder);
    if (purr_directory_exists(io, root)) PURR_REQUIRE(purr_directory_delete(io, root, true).ok);
    PURR_REQUIRE(purr_directory_create_directory(io, path(root, "outside")).ok);
    PURR_REQUIRE(purr_directory_create_directory(io, path(root, "inside")).ok);
    PURR_REQUIRE(purr_file_write_all_text(io, path(root, "outside/keep.txt"), text("keep")).ok);
    PURR_REQUIRE(symlink(purr_str_c(path(root, "outside")), purr_str_c(path(root, "inside/link"))) == 0);
    const purr_io_list_result files = purr_directory_get_files(io, path(root, "inside"), true);
    PURR_CHECK(files.ok && purr_list_count(files.value) == 0);
    PURR_REQUIRE(purr_directory_delete(io, path(root, "inside"), true).ok);
    PURR_CHECK(contents(io, path(root, "outside/keep.txt"), "keep"));
    PURR_REQUIRE(purr_directory_delete(io, root, true).ok);
    purr_scratch_reset(mark);
}

PURR_TEST(io_flush_only_opens_directories_that_changed)
{
    const uint64_t mark = purr_scratch_mark();
    const purr_io *io = purr_platform_io_init("dev.purrnet.io.tests", NULL);
    char folder[80];
    snprintf(folder, sizeof folder, "above-test-%ld", (long)getpid());
    const purr_str root = path(purr_application_temporary_cache_path(io), folder);
    if (purr_directory_exists(io, root)) PURR_REQUIRE(purr_directory_delete(io, root, true).ok);
    PURR_REQUIRE(purr_directory_create_directory(io, path(root, "above/own")).ok);
    PURR_REQUIRE(finish_flush(io, purr_storage_flush_begin(io)) == PURR_IO_NONE);
    // A directory to go through but not to open, as those above an app's own
    // folders can be (Android's /data). Making one below it changes nothing
    // in it, so the flush has no reason to open it.
    const purr_str above = path(root, "above");
    PURR_REQUIRE(chmod(purr_str_c(above), 0100) == 0);
    PURR_CHECK(purr_directory_create_directory(io, path(root, "above/own/made")).ok);
    PURR_CHECK(purr_file_write_all_text(io, path(root, "above/own/made/file.txt"), text("kept")).ok);
    PURR_CHECK(finish_flush(io, purr_storage_flush_begin(io)) == PURR_IO_NONE);
    PURR_REQUIRE(chmod(purr_str_c(above), 0700) == 0);
    PURR_CHECK(contents(io, path(root, "above/own/made/file.txt"), "kept"));
    PURR_REQUIRE(purr_directory_delete(io, root, true).ok);
    purr_scratch_reset(mark);
}
#endif
