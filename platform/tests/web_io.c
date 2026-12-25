// Browser saves cross a real page reload. The shell runs the phases and
// injects storage refusal/quota errors before the affected operations. It
// counts the transactions that write, and holds one up when asked.
#include <stdio.h>
#include <string.h>

#include "purr/platform.h"
#include "purr_web.h"

static const purr_io *io;
static const char *phase;
static uint32_t ticket, earlier;
static int failures, stage;

static purr_str text(const char *s) { return purr_str_from_cstr(s); }
static purr_str save_path(const char *name)
{
    return purr_path_combine(purr_application_persistent_data_path(io), text(name));
}
static void check(bool ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) failures++;
}
// The page counts the transactions that wrote files (purrWrites in
// web_io.html). A change queues a save of its own, and a flush in the same
// turn is another: the second has had its turn by the frame that finds the
// flush done, so one that wrote the same files again is in the count.
static void check_writes(const int expected, const char *what)
{
    char script[160];
    snprintf(script, sizeof script,
             "purrWrites === %d || (Purr.print(`${purrWrites} transactions wrote files, where %d should have`), false)",
             expected, expected);
    check(purr_web_eval(script), what);
}
static void read_saved(void)
{
    const purr_io_text_result saved = purr_file_read_all_text(io, save_path("saves/text.txt"));
    check(saved.ok && purr_str_eq(saved.value, text("saved \xC3\xA9\n")), "UTF-8 text survives a page reload");
    const purr_io_text_result empty = purr_file_read_all_text(io, save_path("saves/empty"));
    check(empty.ok && empty.value.bytes == 0, "empty files survive a page reload");
    const purr_io_list_result bytes = purr_file_read_all_bytes(io, save_path("saves/binary"));
    check(bytes.ok && purr_list_count(bytes.value) == 5, "binary files survive a page reload");
    const uint8_t expected[] = {0, 255, 128, 13, 10};
    for (int i = 0; bytes.ok && i < 5; i++) {
        const uint8_t *value = purr_list_at(bytes.value, i, 1);
        check(value && *value == expected[i], "binary bytes remain exact");
    }
    check(purr_directory_exists(io, save_path("saves/renamed")), "directory moves persist");
    check(!purr_file_exists(io, save_path("saves/moved")), "file deletion persists");
    const purr_io_text_result again = purr_file_read_all_text(io, save_path("saves/again"));
    check(again.ok && purr_str_eq(again.value, text("second")), "a file changed again while it was being saved is saved as it was left");
    const purr_io_text_result late = purr_file_read_all_text(io, save_path("saves/late"));
    check(late.ok && purr_str_eq(late.value, text("late")), "a file written while another was being saved is saved too");
}
static int frame(void *user, float seconds)
{
    (void)user, (void)seconds;
    purr_io_error error = PURR_IO_NONE;
    if (!strcmp(phase, "busy") && stage == 0) {
        // The first save's transaction was made before this frame, and the
        // page keeps it from finishing: what's written here is written while
        // it's on its way.
        check_writes(1, "a save is on its way");
        check(!purr_storage_flush_poll(io, ticket, &error), "a flush isn't done before its changes committed");
        check(purr_file_write_all_text(io, save_path("saves/again"), text("second")).ok, "change a file that's being saved");
        check(purr_file_write_all_text(io, save_path("saves/late"), text("late")).ok, "write another meanwhile");
        earlier = ticket;
        ticket = purr_storage_flush_begin(io);
        purr_web_eval("purrHold = false");
        stage++;
        return PURR_KEEP_RUNNING;
    }
    if (!purr_storage_flush_poll(io, ticket, &error)) return PURR_KEEP_RUNNING;
    purr_storage_flush_forget(io, ticket);
    if (!strcmp(phase, "busy")) {
        check(error == PURR_IO_NONE, "a flush made while a save was on its way finishes");
        purr_io_error first = PURR_IO_FAILED;
        check(purr_storage_flush_poll(io, earlier, &first) && first == PURR_IO_NONE, "the flush before it finished first");
        check_writes(2, "what changed meanwhile is one transaction more");
    } else if (!strcmp(phase, "denied") || !strcmp(phase, "read-denied")) {
        check(error == PURR_IO_ACCESS_DENIED || error == PURR_IO_STORAGE_UNAVAILABLE,
              "flush reports unavailable persistent storage");
    } else if (!strcmp(phase, "quota") && stage == 0) {
        check(error == PURR_IO_OUT_OF_SPACE, "flush reports quota failure");
        check(purr_file_read_all_text(io, save_path("retry")).ok, "failed commits retain the memory copy");
        purr_web_eval("IDBDatabase.prototype.transaction = window.ioTransaction");
        ticket = purr_storage_flush_begin(io);
        stage++;
        return PURR_KEEP_RUNNING;
    } else if (!strcmp(phase, "quota") && stage == 1) {
        check(error == PURR_IO_NONE, "a failed commit can be retried");
        check_writes(1, "the retry is one transaction");
        check(purr_file_delete(io, save_path("retry")).ok, "clean up the retry file");
        ticket = purr_storage_flush_begin(io);
        stage++;
        return PURR_KEEP_RUNNING;
    } else check(error == PURR_IO_NONE, "save changes finish committing");
    if (!strcmp(phase, "write") || !strcmp(phase, "read"))
        check_writes(1, "a flush after changes saves them in one transaction");
    else if (!strcmp(phase, "quota")) check_writes(2, "a flush after a change is one transaction more");
    else if (!strcmp(phase, "other")) check_writes(0, "a flush with nothing to save makes no transaction");
    return failures ? 1 : 0;
}
int main(int argc, char **argv)
{
    phase = argc > 1 ? argv[1] + 2 : "write";
    io = purr_platform_io_init(!strcmp(phase, "other") ? "dev.purrnet.io.other" : "dev.purrnet.io.test", NULL);
    if (!strcmp(phase, "write")) {
        check(purr_directory_create_directory(io, save_path("saves/sub")).ok, "create parent directories");
        check(purr_directory_create_directory(io, save_path("saves/sub")).ok, "directory creation is idempotent");
        check(purr_file_write_all_text(io, save_path("saves/text.txt"), text("saved ")).ok, "write a file");
        check(purr_file_append_all_text(io, save_path("saves/text.txt"), text("\xC3\xA9\n")).ok, "append UTF-8 text");
        check(purr_file_create(io, save_path("saves/empty")).ok, "create an empty file");
        purr_list bytes = {0};
        const uint8_t values[] = {0, 255, 128, 13, 10};
        for (int i = 0; i < 5; i++) *(uint8_t *)purr_list_add(&bytes, 1, PURR_IN_SCRATCH) = values[i];
        check(purr_file_write_all_bytes(io, text("saves/binary"), bytes).ok, "relative paths use the save directory");
        check(purr_file_read_all_text(io, save_path("saves/binary")).error == PURR_IO_INVALID_DATA,
              "binary contents are not silently decoded as text");
        check(purr_file_copy(io, save_path("saves/binary"), save_path("saves/copy"), false).ok, "copy a file");
        check(purr_file_copy(io, save_path("saves/binary"), save_path("saves/copy"), false).error == PURR_IO_ALREADY_EXISTS,
              "copy refuses overwriting by default");
        check(purr_file_move(io, save_path("saves/copy"), save_path("saves/moved"), false).ok, "move a file");
        check(purr_file_delete(io, save_path("saves/moved")).ok, "delete a file");
        check(purr_directory_move(io, save_path("saves/sub"), save_path("saves/renamed")).ok, "move a directory");
        const purr_io_list_result paths = purr_directory_get_files(io, save_path("saves"), false);
        check(paths.ok && purr_list_count(paths.value) == 3, "enumerate only files");
        if (paths.ok && purr_list_count(paths.value) == 3) {
            const purr_text *first = purr_list_at(paths.value, 0, sizeof(purr_text));
            check(first && purr_str_eq(purr_text_view(*first), save_path("saves/binary")), "enumeration returns sorted full paths");
        }
        check(purr_directory_delete(io, save_path("saves"), false).error == PURR_IO_DIRECTORY_NOT_EMPTY,
              "directory deletion requires explicit recursion");
        check(purr_file_write_all_text(io, save_path("../other-game/file"), text("x")).error == PURR_IO_ACCESS_DENIED,
              "paths cannot escape this game's virtual roots");
        // The engine's folder: the store's files, written as the store writes them, out of the game's reach
        check(io->create(io->user, "Purr/store", true) == PURR_IO_NONE
              && io->write(io->user, "Purr/store/k.bin", (const uint8_t *)"k", 1, false) == PURR_IO_NONE,
              "the store writes its files in Purr/store");
        static const char *const refused[] = {"Purr/store/k.bin", "purr\\STORE\\k.bin", "saves/../Purr/store/k.bin",
                                              "Purr./store/k.bin", "./PURR/store/k.bin"};
        for (int i = 0; i < 5; i++) {
            check(purr_file_read_all_bytes(io, text(refused[i])).error == PURR_IO_ACCESS_DENIED
                  && purr_file_write_all_text(io, text(refused[i]), text("x")).error == PURR_IO_ACCESS_DENIED
                  && !purr_file_exists(io, text(refused[i])),
                  "the game's file calls are refused in the engine's folder");
        }
        check(purr_file_read_all_text(io, save_path("Purr/store/k.bin")).error == PURR_IO_ACCESS_DENIED,
              "the engine's folder is refused by its absolute path too");
        check(purr_directory_delete(io, purr_application_persistent_data_path(io), true).error == PURR_IO_ACCESS_DENIED,
              "the folder the engine's is in can't be deleted");
        check(purr_file_write_all_text(io, text("Purr2.txt"), text("x")).ok && purr_file_write_all_text(io, text("purr-notes.txt"), text("x")).ok,
              "names like the engine's folder's are the game's");
        const purr_io_list_result root = purr_directory_get_files(io, purr_application_persistent_data_path(io), true);
        bool store_listed = false;
        for (int32_t i = 0; root.ok && i < purr_list_count(root.value); i++) {
            store_listed |= purr_io_engine_path(io, purr_text_view(*(const purr_text *)purr_list_at(root.value, i, sizeof(purr_text))), false);
        }
        check(root.ok && !store_listed, "a listing of the root leaves out the engine's files");
        check(purr_file_delete(io, text("Purr2.txt")).ok && purr_file_delete(io, text("purr-notes.txt")).ok
              && io->remove(io->user, "Purr", true, true) == PURR_IO_NONE, "clean up the engine folder's files");
        io = purr_platform_io_init("dev.purrnet.io.test", NULL);
        check(purr_file_exists(io, save_path("saves/text.txt")), "reinitializing for hot reload retains pending files");
    } else if (!strcmp(phase, "busy")) {
        purr_web_eval("purrHold = true");
        check(purr_file_write_all_text(io, save_path("saves/again"), text("first")).ok, "write a file whose save the page holds up");
    } else if (!strcmp(phase, "read")) {
        read_saved();
        check(purr_directory_delete(io, save_path("saves"), true).ok, "recursive directory deletion");
    } else if (!strcmp(phase, "other")) {
        check(purr_file_read_all_text(io, save_path("saves/text.txt")).error == PURR_IO_NOT_FOUND,
              "games on one origin have separate save locations");
    } else if (!strcmp(phase, "denied") || !strcmp(phase, "read-denied")) {
        const purr_io_void_result saved = purr_file_write_all_text(io, save_path("refused"), text("save"));
        check(!saved.ok && (saved.error == PURR_IO_ACCESS_DENIED || saved.error == PURR_IO_STORAGE_UNAVAILABLE),
              "unavailable persistence is reported as an error");
        const purr_str temporary = purr_path_combine(purr_application_temporary_cache_path(io), text("works"));
        check(purr_file_write_all_text(io, temporary, text("temp")).ok, "temporary files work when persistence is denied");
        check(purr_file_read_all_text(io, temporary).ok, "temporary files can be read");
    } else if (!strcmp(phase, "quota")) {
        purr_web_eval("{ window.ioTransaction = IDBDatabase.prototype.transaction;"
                      " IDBDatabase.prototype.transaction = function(names, mode, options) {"
                      " if (mode === 'readwrite') throw new DOMException('full', 'QuotaExceededError');"
                      " return window.ioTransaction.call(this, names, mode, options); }; }");
        check(purr_file_write_all_text(io, save_path("retry"), text("save")).ok, "writes are accepted before asynchronous persistence");
    }
    ticket = purr_storage_flush_begin(io);
    purr_platform_open_headless(&(purr_headless_desc){.width = 64, .height = 64});
    purr_platform_run(frame, NULL);
}
